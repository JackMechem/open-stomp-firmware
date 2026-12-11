//! Open Stomp flasher: the update file, a model of the pedal's update loader, and the safety check every file must
//! pass before it is sent (the Manager's installer).
//!
//! The Python tools in `tools/` (nuxdfu.py, stompflash.py, mkupdate.py) are the reference this follows;
//! `tests/test_flash_parity.py` runs both on the same files and backups and compares verdicts and predictions.

#[cfg(feature = "backup")]
pub mod backup;
pub mod dfu;
pub mod gate;
pub mod sha256;
pub mod sim;
pub mod usb;

const fn crc_table() -> [u32; 256] {
    let mut t = [0u32; 256];
    let mut i = 0;
    while i < 256 {
        let mut c = i as u32;
        let mut k = 0;
        while k < 8 {
            c = if c & 1 != 0 { 0xEDB8_8320 ^ (c >> 1) } else { c >> 1 };
            k += 1;
        }
        t[i] = c;
        i += 1;
    }
    t
}
static CRC: [u32; 256] = crc_table();

/// CRC-32 (IEEE, as zlib.crc32).
pub fn crc32(data: &[u8]) -> u32 {
    let mut c = !0u32;
    for &b in data {
        c = CRC[((c ^ b as u32) & 0xFF) as usize] ^ (c >> 8);
    }
    !c
}
