//! Live, read-only view of the stock app's input and light state, to map physical controls to pins.
//!
//! Polls two RAM areas of app "master" through the same chunk-read command as `dump`:
//!   * key debounce shift registers: 0x2000fc2c+0xa8 + 2*i (keys 0..15, pin table at master 0x2fc9c)
//!     and 0x2000fc2c+0x98 (key 16 = GPIO2_20, the extra input the boot program checks);
//!   * the light bitmask at 0x2001d0b0 (14 lights, pin table at master 0x2eff4);
//!   * the three ADC readings (master FUN_0000e56e: ADC_ETC trigger 0's chain, 8-bit) at 0x2001a1e0 / e4 / e8, and the
//!     two values FUN_0000e3c8 / FUN_0000e3ea store at 0x2001a214 / 0x2001a218 (to find the expression pedal).
//! Prints every change. Reads DTCM only (0x20000000..0x20040000), never peripherals or flash.
//! Usage: peek [seconds]   (default 120)
use std::time::{Duration, Instant};

use open_stomp::device::{Config, Device, Status, Update};
use open_stomp::midi::{Cmd, Dir, Msg, frame};
use open_stomp::pack::{pack, unpack};
use open_stomp::Origin;

const BASE: u32 = 0x2002_3b2c;
const STEP: u32 = 0x88;
const KEYS: u32 = 0x2000_fc2c + 0x98; // key16 at +0, keys 0..15 at +0x10
const LEDS: u32 = 0x2001_d0b0;
const ADC: u32 = 0x2001_a1e0;                               // +0, +4, +8: the chain's results; +0x34, +0x38: two more

const KEY_PINS: [&str; 17] = [
    "GPIO2_24", "GPIO1_20", "GPIO1_19", "GPIO3_26", "GPIO2_1", "GPIO2_2", "GPIO2_0", "GPIO2_25",
    "GPIO2_22", "GPIO1_18", "GPIO2_31", "GPIO2_21", "GPIO1_22", "GPIO1_16", "GPIO2_30", "GPIO1_15",
    "GPIO2_20",
];
const LED_PINS: [&str; 14] = [
    "GPIO2_23", "GPIO1_21", "GPIO2_27", "GPIO3_17", "GPIO1_17", "GPIO1_11", "GPIO2_14", "GPIO2_26",
    "GPIO2_3", "GPIO3_25", "GPIO2_9", "GPIO2_11", "GPIO2_7", "GPIO2_4",
];

fn req(target: u32) -> (u32, Vec<u8>) {
    assert!((0x2000_0000..0x2004_0000 - STEP).contains(&target), "DTCM reads only");
    let off = target.wrapping_sub(BASE);
    let mut h = [0u8; 12];
    h[4..8].copy_from_slice(&off.to_le_bytes());
    h[8..12].copy_from_slice(&off.wrapping_add(STEP).to_le_bytes());
    (off, frame(Cmd::UserAmp, Dir::Read, &pack(&h)))
}

fn read(dev: &Device, target: u32) -> Option<Vec<u8>> {
    let (off, msg) = req(target);
    for _ in 0..4 {
        while dev.try_recv().is_ok() {}
        dev.send(msg.clone());
        let deadline = Instant::now() + Duration::from_millis(300);
        while Instant::now() < deadline {
            if let Ok(Update::Message { origin: Origin::Pedal, bytes, .. }) =
                dev.recv_timeout(Duration::from_millis(50))
            {
                if let Msg::Nep { cmd, dir, payload } = Msg::parse(&bytes) {
                    if cmd == Cmd::UserAmp as u8 && dir == Dir::Reply as u8 {
                        let raw = unpack(&payload);
                        if raw.len() >= 12 + STEP as usize
                            && u32::from_le_bytes(raw[4..8].try_into().unwrap()) == off
                        {
                            return Some(raw[12..12 + STEP as usize].to_vec());
                        }
                    }
                }
            }
        }
    }
    None
}

fn key_word(b: &[u8], i: usize) -> u16 {
    let o = if i == 16 { 0 } else { 0x10 + 2 * i };
    u16::from_le_bytes([b[o], b[o + 1]])
}

fn level(w: u16) -> &'static str {
    match w { 0xffff => "high", 0x0000 => "LOW", _ => "bouncing" }
}

fn main() {
    let secs: u64 = std::env::args().nth(1).and_then(|s| s.parse().ok()).unwrap_or(120);
    let dev = Device::spawn(Config { bluetooth: false, ..Config::default() });
    let t0 = Instant::now();
    let mut connected = false;
    while t0.elapsed() < Duration::from_secs(30) && !connected {
        if let Ok(Update::Status(Status::Connected { port, .. })) = dev.recv_timeout(Duration::from_millis(200)) {
            eprintln!("connected: {port}");
            connected = true;
        }
    }
    if !connected { eprintln!("no pedal over USB"); std::process::exit(2); }
    let s = Instant::now();
    while s.elapsed() < Duration::from_secs(3) { let _ = dev.recv_timeout(Duration::from_millis(100)); }

    let mut last_keys: Option<Vec<u16>> = None;
    let mut last_led: Option<u32> = None;
    let mut last_adc: Option<[u32; 5]> = None;
    let start = Instant::now();
    while start.elapsed() < Duration::from_secs(secs) {
        let t = start.elapsed().as_secs_f32();
        if let Some(b) = read(&dev, KEYS) {
            let keys: Vec<u16> = (0..17).map(|i| key_word(&b, i)).collect();
            match &last_keys {
                None => {
                    for (i, w) in keys.iter().enumerate() {
                        println!("[{t:6.1}s] key {i:2} {:8} {:8} {w:#06x}", KEY_PINS[i], level(*w));
                    }
                }
                Some(prev) => {
                    for i in 0..17 {
                        if level(keys[i]) != level(prev[i]) && level(keys[i]) != "bouncing" {
                            println!("[{t:6.1}s] key {i:2} {:8} -> {}", KEY_PINS[i], level(keys[i]));
                        }
                    }
                }
            }
            last_keys = Some(keys);
        }
        if let Some(b) = read(&dev, ADC) {
            let w = |o: usize| u32::from_le_bytes(b[o..o + 4].try_into().unwrap());
            let a = [w(0), w(4), w(8), w(0x34), w(0x38)];
            let moved = match last_adc {
                None => true,
                Some(p) => (0..5).any(|i| (a[i] as i64 - p[i] as i64).abs() >= if i < 3 { 3 } else { 48 }),
            };
            if moved {
                println!("[{t:6.1}s] adc  {:3} {:3} {:3}   raw {:5} {:5}", a[0], a[1], a[2], a[3], a[4]);
                last_adc = Some(a);
            }
        }
        if let Some(b) = read(&dev, LEDS) {
            let m = u32::from_le_bytes(b[0..4].try_into().unwrap());
            if last_led != Some(m) {
                let on: Vec<String> = (0..14).filter(|i| m >> i & 1 == 1).map(|i| format!("{i}:{}", LED_PINS[i])).collect();
                println!("[{t:6.1}s] lights {m:#06x}  on: {}", on.join(" "));
                last_led = Some(m);
            }
        }
    }
}
