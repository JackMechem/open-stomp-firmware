//! Live, read-only view of every GPIO pin's level, to map a unit's controls to pins without knowing its app's RAM
//! layout (the Tiny Stomp runs "jme3", whose variables `peek` doesn't know). Polls only the five GPIO ports' PSR
//! (pad status: a plain read, no side effects) through the same chunk-read command as `dump`, and prints every
//! change with the pin's pad name. Usage: pins [seconds] [base]   (default 120 s, base 0x20023b2c "master";
//! the Tiny Stomp: 0x200230a8). A pin that keeps toggling (an encoder turning, a scanned line) is printed once a
//! second at most, with the number of changes; its level is printed again once it has been still for a second.
use std::collections::HashMap;
use std::time::{Duration, Instant};

use open_stomp::device::{Config, Device, Status, Update};
use open_stomp::midi::{frame, Cmd, Dir, Msg};
use open_stomp::pack::{pack, unpack};
use open_stomp::Origin;

const PORTS: [(u32, &str); 5] =
    [(0x401B_8000, "GPIO1"), (0x401B_C000, "GPIO2"), (0x401C_0000, "GPIO3"), (0x401C_4000, "GPIO4"), (0x400C_0000, "GPIO5")];

/// The pad a GPIO pin comes out on (i.MX RT1040 / RT1050 family).
fn pad(port: usize, bit: u32) -> String {
    match port {
        0 if bit < 16 => format!("AD_B0_{bit:02}"),
        0 => format!("AD_B1_{:02}", bit - 16),
        1 if bit < 16 => format!("B0_{bit:02}"),
        1 => format!("B1_{:02}", bit - 16),
        2 if bit < 12 => format!("SD_B1_{bit:02}"),
        2 if bit < 18 => format!("SD_B0_{:02}", bit - 12),
        2 => format!("EMC_{}", bit + 14),
        3 => format!("EMC_{bit:02}"),
        _ => format!("SNVS {bit}"),
    }
}

fn read(dev: &Device, base: u32, target: u32, len: u32) -> Option<Vec<u8>> {
    assert!(PORTS.iter().any(|&(p, _)| target == p + 8) && len == 4, "GPIO PSR reads only");
    let off = target.wrapping_sub(base);
    let mut h = [0u8; 12];
    h[4..8].copy_from_slice(&off.to_le_bytes());
    h[8..12].copy_from_slice(&off.wrapping_add(len).to_le_bytes());
    let msg = frame(Cmd::UserAmp, Dir::Read, &pack(&h));
    for _ in 0..4 {
        while dev.try_recv().is_ok() {}
        dev.send(msg.clone());
        let deadline = Instant::now() + Duration::from_millis(300);
        while Instant::now() < deadline {
            if let Ok(Update::Message { origin: Origin::Pedal, bytes, .. }) = dev.recv_timeout(Duration::from_millis(50)) {
                if let Msg::Nep { cmd, dir, payload } = Msg::parse(&bytes) {
                    if cmd == Cmd::UserAmp as u8 && dir == Dir::Reply as u8 {
                        let raw = unpack(&payload);
                        if raw.len() >= 12 + len as usize && u32::from_le_bytes(raw[4..8].try_into().unwrap()) == off {
                            return Some(raw[12..12 + len as usize].to_vec());
                        }
                    }
                }
            }
        }
    }
    None
}

fn main() {
    let secs: u64 = std::env::args().nth(1).and_then(|s| s.parse().ok()).unwrap_or(120);
    let base = std::env::args()
        .nth(2)
        .map(|s| u32::from_str_radix(s.trim_start_matches("0x"), 16).expect("base: hex"))
        .unwrap_or(0x2002_3b2c);
    let dev = Device::spawn(Config { bluetooth: false, ..Config::default() });
    let t0 = Instant::now();
    let mut connected = false;
    while t0.elapsed() < Duration::from_secs(30) && !connected {
        if let Ok(Update::Status(Status::Connected { port, .. })) = dev.recv_timeout(Duration::from_millis(200)) {
            eprintln!("connected: {port}, base {base:#010x}");
            connected = true;
        }
    }
    if !connected {
        eprintln!("no pedal over USB");
        std::process::exit(2);
    }
    let s = Instant::now();
    while s.elapsed() < Duration::from_secs(3) {
        let _ = dev.recv_timeout(Duration::from_millis(100));
    }

    let mut last: [Option<u32>; 5] = [None; 5];
    let mut quiet: HashMap<(usize, u32), Instant> = HashMap::new(); // last print per pin, to rate-limit toggling pins
    let mut toggles: HashMap<(usize, u32), u32> = HashMap::new();
    let start = Instant::now();
    while start.elapsed() < Duration::from_secs(secs) {
        let t = start.elapsed().as_secs_f32();
        for (i, &(p, name)) in PORTS.iter().enumerate() {
            let Some(b) = read(&dev, base, p + 8, 4) else {
                println!("[{t:6.1}s] {name}: no reply");
                continue;
            };
            let v = u32::from_le_bytes(b[0..4].try_into().unwrap());
            match last[i] {
                None => println!("[{t:6.1}s] {name} PSR {v:#010x}"),
                Some(prev) if prev != v => {
                    for bit in 0..32 {
                        if (prev ^ v) >> bit & 1 == 1 {
                            *toggles.entry((i, bit)).or_default() += 1;
                            let due = quiet.get(&(i, bit)).is_none_or(|l| l.elapsed() >= Duration::from_secs(1));
                            if due {
                                let n = toggles.insert((i, bit), 0).unwrap_or(0);
                                let lvl = if v >> bit & 1 == 1 { "high" } else { "LOW" };
                                let more = if n > 1 { format!("  ({n} changes)") } else { String::new() };
                                println!("[{t:6.1}s] {name}_{bit:<2} {:9} -> {lvl}{more}", pad(i, bit));
                                quiet.insert((i, bit), Instant::now());
                            }
                        }
                    }
                }
                _ => {}
            }
            last[i] = Some(v);
        }
        // changes held back by the rate limit: print the level a pin settled at
        for (&(i, bit), n) in toggles.iter_mut() {
            if *n > 0 && quiet.get(&(i, bit)).is_some_and(|l| l.elapsed() >= Duration::from_secs(1)) {
                let lvl = if last[i].is_some_and(|v| v >> bit & 1 == 1) { "high" } else { "LOW" };
                println!("[{t:6.1}s] {}_{bit:<2} {:9} -> {lvl}  ({n} changes, settled)", PORTS[i].1, pad(i, bit));
                *n = 0;
                quiet.insert((i, bit), Instant::now());
            }
        }
    }
}
