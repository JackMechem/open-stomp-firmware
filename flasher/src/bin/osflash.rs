//! osflash: the Rust safety check on the command line (stage 1: offline only).
//!
//!     osflash check FILE --backup BACKUP [--json]
//!     osflash restore-file --backup BACKUP -o OUT      an update that puts the backup's firmware back
//!     osflash info                                     ask a pedal in update mode for its loader version (Linux)
//!     osflash flash FILE --backup BACKUP   check, then flash (asks you to type FLASH; Linux)
//!
//! `check` exits 0 when the file is safe to flash on the pedal the backup was read from, 1 when it isn't.

use std::process::exit;

use open_stomp_flash::dfu::{self, DfuFile};
use open_stomp_flash::gate::{self, Kind};
use open_stomp_flash::crc32;
use open_stomp_flash::usb;

fn usage() -> ! {
    eprintln!(
        "usage: osflash check FILE --backup BACKUP [--json]\n       osflash restore-file --backup BACKUP -o OUT\n       \
         osflash info\n       osflash flash FILE --backup BACKUP"
    );
    exit(2)
}

#[cfg(target_os = "linux")]
fn open_port() -> usb::hidraw::Port {
    let devs = usb::hidraw::find();
    match devs.as_slice() {
        [] => {
            eprintln!("No pedal in update mode (USB 9527:c157). Power it on with both footswitches held.");
            exit(2)
        }
        [one] => usb::hidraw::Port::open(one).unwrap_or_else(|e| {
            if e.kind() == std::io::ErrorKind::PermissionDenied {
                eprintln!("{}", usb::hidraw::PERMISSION);
            } else {
                eprintln!("{}: {e}", one.display());
            }
            exit(2)
        }),
        _ => {
            eprintln!("More than one pedal in update mode: connect just one.");
            exit(2)
        }
    }
}

#[cfg(not(target_os = "linux"))]
fn open_port() -> std::convert::Infallible {
    eprintln!("osflash talks USB on Linux only for now (the Manager does it on every system).");
    exit(2)
}

fn read(path: &str) -> Vec<u8> {
    std::fs::read(path).unwrap_or_else(|e| {
        eprintln!("{path}: {e}");
        exit(2)
    })
}

fn json_str(s: &str) -> String {
    let mut o = String::from("\"");
    for c in s.chars() {
        match c {
            '"' => o.push_str("\\\""),
            '\\' => o.push_str("\\\\"),
            '\n' => o.push_str("\\n"),
            c if (c as u32) < 0x20 => o.push_str(&format!("\\u{:04x}", c as u32)),
            c => o.push(c),
        }
    }
    o.push('"');
    o
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let opt = |name: &str| args.iter().position(|a| a == name).map(|i| args.get(i + 1).cloned().unwrap_or_else(|| usage()));
    let Some(cmd) = args.first() else { usage() };
    if cmd == "info" {
        let mut port = open_port();
        match usb::query(&mut port) {
            Ok(Some(v)) => println!("update loader answered: {v:?}"),
            Ok(None) => println!("a pedal in update mode is there, but it did not answer the version query"),
            Err(e) => println!("USB error: {e}"),
        }
        return;
    }
    let backup = read(&opt("--backup").unwrap_or_else(|| usage()));
    match cmd.as_str() {
        "restore-file" => {
            let out = opt("-o").unwrap_or_else(|| usage());
            if backup.len() != dfu::FLASH_SIZE {
                eprintln!("the backup is {} bytes, not 16 MB", backup.len());
                exit(2);
            }
            std::fs::write(&out, dfu::restore_file(&backup)).unwrap_or_else(|e| {
                eprintln!("{out}: {e}");
                exit(2)
            });
            println!("wrote {out}");
        }
        "flash" => {
            let file = args.get(1).filter(|a| !a.starts_with("--")).unwrap_or_else(|| usage());
            let f = DfuFile::parse(read(file)).unwrap_or_else(|e| {
                eprintln!("{file}: {e}");
                exit(1)
            });
            let ok = match usb::approve(&f, &backup) {
                Ok(ok) => ok,
                Err(v) => {
                    println!("*** FAIL: DO NOT FLASH ***");
                    for x in &v.failures {
                        println!("  - {x}");
                    }
                    exit(1)
                }
            };
            for n in &ok.verdict.notes {
                println!("note:    {n}");
            }
            println!("PASS: safe to flash.");
            let mut port = open_port();
            match usb::query(&mut port) {
                Ok(Some(v)) => println!("pedal answered: {v:?}"),
                _ => println!("pedal answered: (no reply)"),
            }
            println!("\nUse a direct USB cable, and don't touch the pedal until this says done.");
            print!("Type FLASH to write this file to the pedal: ");
            std::io::Write::flush(&mut std::io::stdout()).ok();
            let mut line = String::new();
            std::io::stdin().read_line(&mut line).ok();
            if line.trim() != "FLASH" {
                println!("Not flashed.");
                exit(1);
            }
            let r = usb::flash(&mut port, &ok, &mut |d, t| {
                print!("\r  record {d}/{t}  {:5.1}%", 100.0 * d as f64 / t as f64);
                std::io::Write::flush(&mut std::io::stdout()).ok();
            });
            match r {
                Ok(t) => println!("\n\nDone in {}s. The pedal shows the update as finished; power-cycle it normally.", t.as_secs()),
                Err(s) => {
                    println!("\n\n*** FLASH STOPPED at record {}/{}: {}\n{}", s.at + 1, s.total, s.error, usb::RECOVERY);
                    exit(1)
                }
            }
        }
        "check" => {
            let file = args.get(1).filter(|a| !a.starts_with("--")).unwrap_or_else(|| usage());
            let json = args.iter().any(|a| a == "--json");
            let v = match DfuFile::parse(read(file)) {
                Ok(f) => gate::check(&f, &backup),
                Err(e) => {
                    if json {
                        println!("{{\"ok\":false,\"kind\":\"Unknown\",\"failures\":[{}],\"notes\":[],\"predicted_crc32\":null}}", json_str(&e));
                    } else {
                        println!("*** FAIL: DO NOT FLASH ***\n  - {e}");
                    }
                    exit(1)
                }
            };
            if json {
                let list = |l: &[String]| l.iter().map(|s| json_str(s)).collect::<Vec<_>>().join(",");
                println!(
                    "{{\"ok\":{},\"kind\":\"{:?}\",\"failures\":[{}],\"notes\":[{}],\"version\":{},\"predicted_crc32\":{}}}",
                    v.ok,
                    v.kind,
                    list(&v.failures),
                    list(&v.notes),
                    v.version.as_deref().map(json_str).unwrap_or("null".into()),
                    if v.predicted.is_empty() { "null".into() } else { crc32(&v.predicted).to_string() }
                );
            } else {
                for n in &v.notes {
                    println!("note:    {n}");
                }
                println!("\nWhat changes on the pedal:");
                for (a, b, name) in &v.changes {
                    println!("  {a:#010x}..{b:#010x}  {name}");
                }
                if v.ok {
                    println!("\nPASS ({}): safe to flash.", match v.kind {
                        Kind::OpenStomp => "Open Stomp update",
                        Kind::Official => "official update file",
                        Kind::Restore => "restore from this backup",
                        Kind::Unknown => "?",
                    });
                } else {
                    println!("\n*** FAIL: DO NOT FLASH ***");
                    for x in &v.failures {
                        println!("  - {x}");
                    }
                }
            }
            exit(if v.ok { 0 } else { 1 })
        }
        _ => usage(),
    }
}
