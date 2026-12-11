//! The "NUX DFU" update file and the USB reports that carry it (tools/nuxdfu.py is the reference this follows).
//!
//! * The container: a 0x3BC-byte header (magic, format 2, total size, USB id, name / brand / version strings, a table
//!   of three sections: TEXT, BINA, EXTR), then the sections. Only BINA reaches the pedal.
//! * BINA: 0x21C-byte records, a 0x1C header (byte 0: progress %, bytes 2..4: type, big-endian: 1 info, 2 config,
//!   4 image; bytes 0xC..0x10: block, big-endian: 0, 1, 2, ... and 0xFFFFFFFF for the last) and 0x200 data bytes.
//! * Over USB each record is 9 HID output reports of 64 bytes: 01, seq 0..8, 00, 00, then 60 bytes of the record.
//!   The update loader (m_dfu) has no report IDs; report 8 completes a record.
//!
//! Our files are built from constants: nothing of SORAN's file is copied (see `info_record` and `container`).

pub const VID: u16 = 0x9527;
pub const PID: u16 = 0xC157;
pub const REC: usize = 0x21C;
pub const HDR: usize = 0x1C;
pub const DATA: usize = 0x200;
pub const CHUNK: usize = 60;
pub const NREP: usize = 9;
pub const REPORT: usize = 64;
pub const T_INFO: u16 = 1;
pub const T_CONFIG: u16 = 2;
pub const T_IMAGE: u16 = 4;
pub const LAST_BLOCK: u32 = 0xFFFF_FFFF;
pub const MODEL: &[u8] = b"AE-100X";

/// The container our files are written in: identifiers only. With the official file's own TEXT and EXTR these
/// rebuild it byte for byte (tests/test_gate.py checks the Python twin of this; `tests` below checks this one
/// against the Python output).
pub const HEADER_LEN: usize = 0x3BC;
pub const FILE_NAME: &[u8] = b"JME STOMPBOX DFU";
pub const FILE_BRAND: &[u8] = b"SORAN";
pub const FILE_VERSION: &[u8] = b"V1.1.0.x";
pub const FILE_HDR_0C: u32 = 2;
pub const INFO_VERSION: &[u8] = b"V1.1.0.x";
pub const INFO_EXTRA: [(usize, u8); 2] = [(25, 0x16), (26, 0x1F)];
pub const EXTR_LEN: usize = 0x100;

pub const FLASH_BASE: u32 = 0x6000_0000;
pub const FLASH_SIZE: usize = 0x100_0000;
/// Type-4 data lands here; the Dual Stomp / Lite's boot program copies the app from here.
pub const APP_BASE: u32 = 0x6004_0000;
/// What the boot program copies into ITCM, and the most an app can be.
pub const APP_COPY: usize = 0x3F000;
/// The installed update loader (m_dfu) and its staged copy (which a stock app copies over the loader if they differ).
pub const LOADER: u32 = 0x6002_0000;
pub const STAGING: u32 = 0x6018_0000;
pub const LOADER_LEN: usize = 0xFB58;
/// The per-unit config ("BOOT JME=n"); only type-2 records write it.
pub const CONFIG: u32 = 0x6001_0000;
/// The version page m_dfu rewrites at the end of every update.
pub const VERSION: u32 = 0x6003_E000;
pub const DTCM: (u32, u32) = (0x2000_0000, 0x2004_0000);
/// An Open Stomp update owns 0x60040000..0x60100000 (build 68 on: one file for every model): the app at 0x60040000
/// and again at 0x60080000 (each model's boot program copies one), then its resources (fonts) at 0x600C0000.
pub const WINDOW: (u32, u32) = (APP_BASE, APP_BASE + 0xC0000);
/// The second app slot (the Tiny Stomp boots it), and where the resources start.
pub const SLOT2: u32 = APP_BASE + 0x40000;
pub const RES_AT: u32 = APP_BASE + 0x80000;
/// A restore puts back everything the stock firmware uses, 0x60040000..0x60EE0000 (its app, tables, built-in data,
/// presets, the staged update loader and its user NAM / IR slots): where Open Stomp keeps NAM slots 11..100 and presets
/// 21..100 too. Open Stomp's own area above (slots 1..10, presets 1..20, settings; stock never reads it) stays.
pub const RESTORE_END: u32 = 0x60EE_0000;

/// Flash offset (from 0x60000000) of an address.
pub const fn off(addr: u32) -> usize {
    (addr - FLASH_BASE) as usize
}

pub fn u32_le(b: &[u8], at: usize) -> u32 {
    u32::from_le_bytes(b[at..at + 4].try_into().unwrap())
}

fn u32_be(b: &[u8], at: usize) -> u32 {
    u32::from_be_bytes(b[at..at + 4].try_into().unwrap())
}

#[derive(Clone, Debug)]
pub struct Record {
    pub index: usize,
    pub progress: u8,
    pub kind: u16,
    pub block: u32,
    pub raw: Vec<u8>,
}

impl Record {
    pub fn data(&self) -> &[u8] {
        &self.raw[HDR..]
    }
}

#[derive(Clone, Debug)]
pub struct Section {
    pub name: [u8; 4],
    pub off: usize,
    pub size: usize,
}

/// A parsed update file.
#[derive(Clone, Debug)]
pub struct DfuFile {
    pub buf: Vec<u8>,
    pub sections: Vec<Section>,
    pub records: Vec<Record>,
}

pub struct HeaderFields {
    pub format: u8,
    pub file_size: u32,
    pub vid: u16,
    pub pid: u16,
}

impl DfuFile {
    pub fn parse(buf: Vec<u8>) -> Result<DfuFile, String> {
        if buf.len() < HEADER_LEN || &buf[..7] != b"NUX DFU" {
            return Err("not an update file (no \"NUX DFU\" header)".into());
        }
        let sections: Vec<Section> = (0..3)
            .map(|i| {
                let at = 0x224 + i * 12;
                Section { name: buf[at..at + 4].try_into().unwrap(), size: u32_le(&buf, at + 4) as usize, off: u32_le(&buf, at + 8) as usize }
            })
            .collect();
        let (off, size) = {
            let b = sections.iter().rev().find(|s| &s.name == b"BINA").ok_or("no BINA section")?;
            (b.off, b.size)
        };
        if off.checked_add(size).is_none_or(|end| end > buf.len()) {
            return Err("the BINA section runs past the end of the file".into());
        }
        let records = (0..size / REC)
            .map(|k| {
                let raw = buf[off + k * REC..off + (k + 1) * REC].to_vec();
                Record { index: k, progress: raw[0], kind: u16::from_be_bytes([raw[2], raw[3]]), block: u32_be(&raw, 0xC), raw }
            })
            .collect();
        Ok(DfuFile { buf, sections, records })
    }

    pub fn section(&self, name: &[u8; 4]) -> Option<&Section> {
        self.sections.iter().rev().find(|s| &s.name == name)
    }

    pub fn header_fields(&self) -> HeaderFields {
        let b = &self.buf;
        HeaderFields {
            format: b[7],
            file_size: u32_le(b, 8),
            vid: u16::from_le_bytes([b[0x10], b[0x11]]),
            pid: u16::from_le_bytes([b[0x12], b[0x13]]),
        }
    }

    /// The model the info record names (m_dfu reads it inverted).
    pub fn info_model(&self) -> Vec<u8> {
        self.records.first().map(|r| r.data()[..MODEL.len()].iter().map(|x| !x).collect()).unwrap_or_default()
    }

    /// The image the type-4 records carry, as it lands from 0x60040000 up.
    pub fn image(&self) -> Vec<u8> {
        self.records.iter().skip(1).flat_map(|r| r.data().iter().copied()).collect()
    }
}

/// The type-1 record every file starts with (stored inverted: m_dfu reads !byte).
pub fn info_record() -> Vec<u8> {
    let mut plain = [0xFFu8; DATA];
    plain[..MODEL.len()].copy_from_slice(MODEL);
    plain[8..8 + INFO_VERSION.len()].copy_from_slice(INFO_VERSION);
    for (i, v) in INFO_EXTRA {
        plain[i] = v;
    }
    let mut r = vec![0u8; HDR];
    r[0] = 1;
    r[2..4].copy_from_slice(&T_INFO.to_be_bytes());
    r.extend(plain.iter().map(|x| !x));
    r
}

/// A whole file around the BINA records. Sections in file order BINA, TEXT, EXTR; table order TEXT, BINA, EXTR.
pub fn container(bina: &[u8], text: &[u8], extr: &[u8]) -> Vec<u8> {
    let mut h = vec![0u8; HEADER_LEN];
    h[..8].copy_from_slice(b"NUX DFU\x02");
    let toff = HEADER_LEN + bina.len();
    let eoff = toff + text.len();
    let total = eoff + extr.len();
    h[8..12].copy_from_slice(&(total as u32).to_le_bytes());
    h[12..16].copy_from_slice(&FILE_HDR_0C.to_le_bytes());
    h[16..18].copy_from_slice(&VID.to_le_bytes());
    h[18..20].copy_from_slice(&PID.to_le_bytes());
    h[0x14..0x14 + FILE_NAME.len()].copy_from_slice(FILE_NAME);
    h[0x114..0x114 + FILE_BRAND.len()].copy_from_slice(FILE_BRAND);
    h[0x214..0x214 + FILE_VERSION.len()].copy_from_slice(FILE_VERSION);
    for (i, (name, size, at)) in [(b"TEXT", text.len(), toff), (b"BINA", bina.len(), HEADER_LEN), (b"EXTR", extr.len(), eoff)].into_iter().enumerate() {
        let t = 0x224 + i * 12;
        h[t..t + 4].copy_from_slice(name);
        h[t + 4..t + 8].copy_from_slice(&(size as u32).to_le_bytes());
        h[t + 8..t + 12].copy_from_slice(&(at as u32).to_le_bytes());
    }
    let mut out = h;
    out.extend_from_slice(bina);
    out.extend_from_slice(text);
    out.extend_from_slice(extr);
    debug_assert_eq!(out.len(), total);
    out
}

/// A complete update file: the info record, then `image` (from 0x60040000, a whole number of 0x200 blocks) as
/// type-4 records (tools/mkupdate.py `build_file`). `text`: the release notes an updater app shows.
pub fn build_file(image: &[u8], text: &[u8]) -> Vec<u8> {
    assert!(!image.is_empty() && image.len().is_multiple_of(DATA));
    let n = image.len() / DATA;
    let mut bina = info_record();
    for k in 0..n {
        let last = k == n - 1;
        let mut h = [0u8; HDR];
        h[0] = if last { 100 } else { (1 + (k + 1) * 99 / n) as u8 };
        h[2..4].copy_from_slice(&T_IMAGE.to_be_bytes());
        h[0xC..0x10].copy_from_slice(&(if last { LAST_BLOCK } else { k as u32 }).to_be_bytes());
        bina.extend_from_slice(&h);
        bina.extend_from_slice(&image[k * DATA..(k + 1) * DATA]);
    }
    container(&bina, text, &[0u8; EXTR_LEN])
}

/// Release notes in the official TEXT layout ("[en]...[/en]", CRLF line ends).
pub fn notes_text(body: &str) -> Vec<u8> {
    format!("[en]{}[/en]\r\n\r\n", body.replace("\r\n", "\n").replace('\n', "\r\n")).into_bytes()
}

/// An update that puts back exactly what `backup` holds in 0x60040000..[`RESTORE_END`]: "return to stock" from the
/// pedal's own backup, complete (like SORAN's file, it rewrites the staged update loader copy on the way: the same
/// "if it stops, start in update mode" applies), no official file needed.
pub fn restore_file(backup: &[u8]) -> Vec<u8> {
    build_file(
        &backup[off(APP_BASE)..off(RESTORE_END)],
        &notes_text("Restores this pedal's own firmware from its backup (made by the Open Stomp Manager)."),
    )
}

/// The 9 HID output reports (64 bytes, no report ID) that carry one record.
pub fn reports(record: &[u8]) -> impl Iterator<Item = [u8; REPORT]> + '_ {
    assert_eq!(record.len(), REC);
    (0..NREP).map(move |seq| {
        let mut r = [0u8; REPORT];
        r[0] = 1;
        r[1] = seq as u8;
        r[4..].copy_from_slice(&record[seq * CHUNK..(seq + 1) * CHUNK]);
        r
    })
}
