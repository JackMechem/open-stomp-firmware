//! cargo run --release --example unbacked FILE...: the no-backup check of each file for both models.
use open_stomp_flash::{dfu::DfuFile, gate};
fn main() {
    for p in std::env::args().skip(1) {
        let f = DfuFile::parse(std::fs::read(&p).unwrap()).unwrap();
        for (boot, m) in [(0x6004_0000, "Dual/Lite"), (0x6008_0000, "Tiny")] {
            let v = gate::check_unbacked(&f, boot);
            println!("{p:40} {m:9} {} {:?} {}", if v.ok { "PASS" } else { "FAIL" }, v.kind, v.failures.first().map_or("", |s| s));
        }
    }
}
