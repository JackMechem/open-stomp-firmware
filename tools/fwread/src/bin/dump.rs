//! Read the pedal's entire 16 MB QSPI flash (0x60000000..0x61000000) over USB, read-only, using
//! the stock firmware's chunk-read command. One request at a time, each reply address-matched,
//! retried on timeout. Writes <out>. Strictly inside the flash window. Usage: dump <out.bin> [base]
//! base (hex): the app's read-buffer base. Default 0x20023b2c ("master": Dual Stomp, Lite); the Tiny Stomp runs
//! "jme3": 0x200230a8. A wrong base shifts every read, and the first one can land below flash and fault the pedal.
use std::io::Write;
use std::time::{Duration, Instant};

use open_stomp::device::{Config, Device, Status, Update};
use open_stomp::midi::{Cmd, Dir, Msg, frame};
use open_stomp::pack::{pack, unpack};
use open_stomp::Origin;

const FLASH: u32 = 0x6000_0000;
const SIZE: u32 = 0x0100_0000; // 16 MB
const STEP: u32 = 0x88; // 136 bytes/reply
fn req(off: u32, end_off: u32) -> Vec<u8> {
    let mut h = [0u8; 12];
    h[1] = 0; // slot 0 (read-only path; never erased)
    h[4..8].copy_from_slice(&off.to_le_bytes());
    h[8..12].copy_from_slice(&end_off.to_le_bytes()); // host "total": trims the final chunk
    frame(Cmd::UserAmp, Dir::Read, &pack(&h))
}

fn main() {
    let out = std::env::args().nth(1).expect("usage: dump <out.bin> [base]");
    let base = std::env::args()
        .nth(2)
        .map(|s| u32::from_str_radix(s.trim_start_matches("0x"), 16).expect("base: hex"))
        .unwrap_or(0x2002_3b2c);
    let start_off = FLASH.wrapping_sub(base);
    let end_off = start_off.wrapping_add(SIZE);
    eprintln!("base {base:#010x}");
    let dev = Device::spawn(Config { bluetooth: false, ..Config::default() });
    let mut connected = false;
    let t0 = Instant::now();
    while t0.elapsed() < Duration::from_secs(30) && !connected {
        if let Ok(u) = dev.recv_timeout(Duration::from_millis(200)) {
            match u {
                Update::Status(Status::Connected { port, .. }) => { eprintln!("connected: {port}"); connected = true; }
                Update::Info { text, error, .. } => eprintln!("{} {text}", if error {"!!"} else {"--"}),
                _ => {}
            }
        }
    }
    if !connected { eprintln!("no pedal over USB"); std::process::exit(2); }
    let s = Instant::now();
    while s.elapsed() < Duration::from_secs(3) { let _ = dev.recv_timeout(Duration::from_millis(100)); }

    let mut buf = vec![0u8; SIZE as usize];
    let total_chunks = SIZE.div_ceil(STEP);
    let start = Instant::now();
    let mut done = 0u32;
    for pos in (0..SIZE).step_by(STEP as usize) {
        let off = start_off.wrapping_add(pos);
        let want = STEP.min(SIZE - pos) as usize;
        let mut ok = false;
        for attempt in 0..6u32 {
            while dev.try_recv().is_ok() {}
            dev.send(req(off, end_off));
            let deadline = Instant::now() + Duration::from_millis(500);
            while Instant::now() < deadline {
                match dev.recv_timeout(Duration::from_millis(100)) {
                    Ok(Update::Message { origin: Origin::Pedal, bytes, .. }) => {
                        if let Msg::Nep { cmd, dir, payload } = Msg::parse(&bytes) {
                            if cmd == Cmd::UserAmp as u8 && dir == Dir::Reply as u8 {
                                let raw = unpack(&payload);
                                if raw.len() >= 12 + want {
                                    let roff = u32::from_le_bytes(raw[4..8].try_into().unwrap());
                                    if roff == off {
                                        buf[pos as usize..pos as usize + want].copy_from_slice(&raw[12..12 + want]);
                                        ok = true;
                                        break;
                                    }
                                }
                            }
                        }
                    }
                    Ok(_) => {}
                    Err(_) => break,
                }
            }
            if ok { break; }
            if attempt == 5 {
                eprintln!("\nFAILED at pos {pos:#010x} (flash {:#010x}) after 6 tries; aborting.", FLASH + pos);
                std::fs::write(format!("{out}.partial"), &buf).ok();
                std::process::exit(1);
            }
        }
        done += 1;
        if done % 2000 == 0 || done == total_chunks {
            let el = start.elapsed().as_secs_f32();
            let rate = done as f32 / el;
            let eta = (total_chunks - done) as f32 / rate.max(0.1);
            eprint!("\r{:>6}/{} chunks  {:>5.1}%  {:.0}/s  ETA {:.0}s   ",
                done, total_chunks, 100.0 * done as f32 / total_chunks as f32, rate, eta);
            std::io::stderr().flush().ok();
        }
    }
    eprintln!();
    std::fs::write(&out, &buf).expect("write");
    eprintln!("wrote {out} ({} bytes) in {:.0}s", buf.len(), start.elapsed().as_secs_f32());
}
