//! ONE read-only probe of the pedal's flash over USB, to validate the chunk-read message layout.
//! Sends a single SysEx read for 0x88 bytes at flash 0x60040000 and compares the reply to the
//! known bytes in image.bin. Sends nothing else. No sweep. Read-only (proven in firmware).
use std::time::{Duration, Instant};

use open_stomp::device::{Config, Device, Status, Update};
use open_stomp::midi::{Dir, Msg, frame, Cmd};
use open_stomp::pack::{pack, unpack};
use open_stomp::Origin;

const BASE: u32 = 0x2002_3b2c; // staging buffer the handler reads from (app1 "master")
const TARGET: u32 = 0x6004_0000; // start of the firmware image == image.bin[0]
const CHUNK: u32 = 0x88;

fn read_msg(target: u32) -> Vec<u8> {
    let offset = target.wrapping_sub(BASE);
    let total = offset + CHUNK;
    let mut hdr = [0u8; 12];
    hdr[0] = 0; // status
    hdr[1] = 0; // slot 0 (valid; only read, never erased on this path)
    hdr[2] = 0; // sub-command 0 = read sample
    hdr[4..8].copy_from_slice(&offset.to_le_bytes());
    hdr[8..12].copy_from_slice(&total.to_le_bytes());
    frame(Cmd::UserAmp, Dir::Read, &pack(&hdr))
}

fn main() {
    // the stock firmware image these bytes are compared with (SORAN's: not in the repository)
    let path = std::env::args().nth(1).unwrap_or_else(|| "images/image.bin".into());
    let img = std::fs::read(&path).unwrap_or_else(|e| panic!("{path}: {e} (give the stock image's path)"));
    let want = &img[..CHUNK as usize];

    let dev = Device::spawn(Config { bluetooth: false, ..Config::default() });
    let mut connected = false;
    let mut syncing = false;
    let mut synced = false;
    let t0 = Instant::now();
    // connect + let the normal handshake finish so no other 0x58 traffic is in flight
    while t0.elapsed() < Duration::from_secs(30) && !(connected && synced) {
        if let Ok(u) = dev.recv_timeout(Duration::from_millis(200)) {
            match u {
                Update::Status(Status::Connected { port, .. }) => {
                    println!("connected: {port}");
                    connected = true;
                }
                Update::Sync { done, total } => {
                    if total > 0 { syncing = done < total; }
                    if syncing && total > 0 && done >= total { synced = true; }
                    if !syncing && connected && done == 0 && total == 0 && t0.elapsed() > Duration::from_secs(2) {
                        synced = true;
                    }
                }
                Update::Info { text, error, .. } => println!("{} {text}", if error {"!!"} else {"--"}),
                _ => {}
            }
        }
    }
    if !connected {
        eprintln!("no pedal over USB (is it on, USB-connected, Wireless off, other apps closed?)");
        std::process::exit(2);
    }
    // drain anything still arriving
    let end = Instant::now() + Duration::from_millis(600);
    while Instant::now() < end { let _ = dev.recv_timeout(Duration::from_millis(50)); }

    let want_off = TARGET.wrapping_sub(BASE);
    println!("sending ONE read: target {TARGET:#010x} (offset {want_off:#010x}), {CHUNK} bytes");
    dev.send(read_msg(TARGET));

    let deadline = Instant::now() + Duration::from_secs(3);
    let mut got: Option<Vec<u8>> = None;
    while Instant::now() < deadline && got.is_none() {
        if let Ok(Update::Message { origin: Origin::Pedal, bytes, .. }) =
            dev.recv_timeout(Duration::from_millis(100))
        {
            if let Msg::Nep { cmd, dir, payload } = Msg::parse(&bytes) {
                if cmd == Cmd::UserAmp as u8 && dir == Dir::Reply as u8 {
                    let raw = unpack(&payload);
                    if raw.len() >= 12 {
                        let off = u32::from_le_bytes(raw[4..8].try_into().unwrap());
                        if off == want_off {
                            got = Some(raw[12..].to_vec());
                        } else {
                            println!("(ignored a 0x58 reply with offset {off:#010x})");
                        }
                    }
                }
            }
        }
    }
    match got {
        None => {
            println!("NO MATCHING REPLY. The pedal sent nothing we recognised for this offset.");
            println!("This is a safe outcome: nothing was written. We stop and investigate.");
            std::process::exit(1);
        }
        Some(data) => {
            let n = data.len().min(want.len());
            let ok = n > 0 && data[..n] == want[..n];
            println!("reply data {} bytes; compared {n}", data.len());
            println!("got : {}", hex(&data[..n.min(32)]));
            println!("want: {}", hex(&want[..n.min(32)]));
            println!("{}", if ok { "MATCH — layout confirmed, read reaches flash, content correct." }
                           else { "NO MATCH — we read something, but not the expected bytes. STOP; investigate offline." });
        }
    }
}

fn hex(b: &[u8]) -> String {
    b.iter().map(|x| format!("{x:02X}")).collect::<Vec<_>>().join(" ")
}
