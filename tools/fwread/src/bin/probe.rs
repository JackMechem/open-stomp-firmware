//! Diagnose a pedal the chunk read fails on: connect (the normal stock handshake), print every message the pedal
//! sends (its version and product replies included), then send ONE read request for 0x88 bytes at flash 0x60000000
//! (the same read-only request as `dump`, slot 0, the sample-read path) and print any reply raw. Optionally a
//! different staging-buffer base (hex) as the first argument; `hello` instead: the handshake only, no read request
//! (a unit whose firmware is not known: the read can make an unknown firmware fault, as the Tiny Stomp did). Read-only.
//! `intended`: the handshake, then ONE in-bounds read (offset 0: the staging buffer itself, RAM under any base).
//! `<base> <target>` (hex): read 0x88 bytes at `target` assuming `base`, e.g. to test which base a unit runs.
use std::time::{Duration, Instant};

use open_stomp::device::{Config, Device, Status, Update};
use open_stomp::midi::{frame, Cmd, Dir, Msg};
use open_stomp::pack::{pack, unpack};
use open_stomp::Origin;

const FLASH: u32 = 0x6000_0000;
const CHUNK: u32 = 0x88;

fn hex(b: &[u8]) -> String {
    b.iter().map(|x| format!("{x:02x}")).collect::<Vec<_>>().join(" ")
}

fn main() {
    let arg = |i| std::env::args().nth(i);
    let hexarg = |s: String| u32::from_str_radix(s.trim_start_matches("0x"), 16).expect("hex");
    let hello = arg(1).as_deref() == Some("hello");
    let intended = arg(1).as_deref() == Some("intended");
    let base = arg(1).filter(|_| !hello && !intended).map(hexarg).unwrap_or(0x2002_3b2c);
    let target = arg(2).map(hexarg).unwrap_or(FLASH);
    let dev = Device::spawn(Config { bluetooth: false, ..Config::default() });
    let t0 = Instant::now();
    let mut connected = false;
    // the handshake: everything, for 8 s after connecting
    while t0.elapsed() < Duration::from_secs(30) {
        if connected && t0.elapsed() > Duration::from_secs(8) {
            break;
        }
        if let Ok(u) = dev.recv_timeout(Duration::from_millis(200)) {
            match u {
                Update::Status(Status::Connected { port, .. }) => {
                    println!("connected: {port}");
                    connected = true;
                }
                Update::Info { text, error, .. } => println!("{} {text}", if error { "!!" } else { "--" }),
                Update::Message { origin: Origin::Pedal, bytes, .. } => match Msg::parse(&bytes) {
                    Msg::Short { kind, payload } => {
                        println!("pedal short {kind:02x}: {} | {:?}", hex(&payload), String::from_utf8_lossy(&payload))
                    }
                    Msg::Nep { cmd, dir, payload } => {
                        let raw = unpack(&payload);
                        println!("pedal nep cmd {cmd:02x} dir {dir:02x} ({} B): {}", raw.len(), hex(&raw[..raw.len().min(48)]))
                    }
                    Msg::Notify { what, payload } => println!("pedal notify {what:02x}: {}", hex(&payload[..payload.len().min(32)])),
                    m => println!("pedal {m:?}"),
                },
                Update::Message { .. } => {}
                Update::Sync { done, total } => println!("sync {done}/{total}"),
                _ => {}
            }
        }
    }
    if !connected {
        eprintln!("no pedal over USB");
        std::process::exit(2);
    }
    if hello {
        println!("hello only: no read request sent");
        return;
    }
    let off = if intended { 0 } else { target.wrapping_sub(base) };
    let mut h = [0u8; 12];
    h[4..8].copy_from_slice(&off.to_le_bytes());
    h[8..12].copy_from_slice(&off.wrapping_add(CHUNK).to_le_bytes());
    if intended {
        println!("sending ONE in-bounds read: slot 0, offset 0, {CHUNK} bytes (the staging buffer)");
    } else {
        println!("sending ONE read: base {base:#010x}, target {:#010x} (offset {off:#010x}), {CHUNK} bytes", base.wrapping_add(off));
    }
    dev.send(frame(Cmd::UserAmp, Dir::Read, &pack(&h)));
    let deadline = Instant::now() + Duration::from_secs(3);
    let mut any = false;
    while Instant::now() < deadline {
        if let Ok(Update::Message { origin: Origin::Pedal, bytes, .. }) = dev.recv_timeout(Duration::from_millis(100)) {
            any = true;
            match Msg::parse(&bytes) {
                Msg::Nep { cmd, dir, payload } => {
                    let raw = unpack(&payload);
                    println!("reply nep cmd {cmd:02x} dir {dir:02x} ({} B): {}", raw.len(), hex(&raw))
                }
                m => println!("reply {m:?}"),
            }
        }
    }
    if !any {
        println!("no reply within 3 s");
    }
}
