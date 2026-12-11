//! The safety check: everything that stands between an update file and the pedal (tools/nuxdfu.py `gate` is the
//! reference; tests/test_flash_parity.py runs both on the same cases and compares the verdicts and predictions).
//!
//! The file is replayed through the update-loader model against the pedal's backup, and the predicted flash is
//! checked. Below 0x60040000 (boot program, unit config, update loader) nothing may change but the version page
//! m_dfu always rewrites; the loader's staged copy must stay identical to the loader; the app the boot program will
//! copy must have sane vectors. Then the file must be one of three things, or it is refused:
//!
//! * an Open Stomp update (`mkupdate.py solo`, build 68 on: one file for every model): its app in both app slots and
//!   its resources, made for each other, in the window 0x60040000..0x60100000, and nothing outside that window
//!   changes;
//! * SORAN's official update file (V1.1.1), recognised by its SHA-256 ([`OFFICIAL_SHA256`]): nothing else passes as it;
//! * a restore of this pedal's backup (`dfu::restore_file`): the predicted flash equals the backup, and no record goes
//!   past 0x60EE0000 (`RESTORE_END`: Open Stomp's own data above stays). It rewrites the staged update loader copy
//!   with the same bytes, as SORAN's file does (the brick-trap check above holds for it as for any file).
//!
//! Every image record's header must also be exactly what `dfu::build_file` writes (the official file's are too).
//!
//! Unlike the Python gate, the old selector layouts (`mkupdate.py install` / `dev`) are refused.

use crate::crc32;
use crate::dfu::*;
use crate::sha256::{hex, sha256};
use crate::sim::{Sim, simulate};

/// SHA-256 of SORAN's official update file, JME-EN_V1.1.1 (16,168,609 bytes): the only file that passes as Official.
pub const OFFICIAL_SHA256: &str = "fda9d54bd168554bf69b2a7b5a02830dc69b0ac4993e7daababc5d7dfbdcd31a";

const OSFW: u32 = 0x5746_534F;
const OSRS: u32 = 0x5352_534F;

/// What a file that passes is.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    OpenStomp,
    Official,
    Restore,
    /// Refused before it could be told (or none of the three).
    Unknown,
}

pub struct Verdict {
    pub ok: bool,
    pub kind: Kind,
    pub failures: Vec<String>,
    pub notes: Vec<String>,
    /// The Open Stomp version the app carries ("0.9.0 build 65"), when it does.
    pub version: Option<String>,
    /// Where this unit's boot program copies the app from (0x60040000: Dual Stomp / Lite; 0x60080000: Tiny Stomp).
    pub boot: Option<u32>,
    /// The flash as it will be afterwards.
    pub predicted: Vec<u8>,
    /// What changes, by named region.
    pub changes: Vec<(u32, u32, &'static str)>,
}

/// Named flash regions, for reports.
pub const REGIONS: [(u32, u32, &str); 15] = [
    (0x6000_0000, 0x6001_0000, "boot program"),
    (0x6001_0000, 0x6002_0000, "unit config"),
    (0x6002_0000, 0x6003_E000, "update loader"),
    (0x6003_E000, 0x6004_0000, "version page"),
    (0x6004_0000, 0x6008_0000, "app slot 'master' (the Dual Stomp / Lite start it)"),
    (0x6008_0000, 0x600A_F162, "app slot 'jme3' (the Tiny Stomp starts it)"),
    (0x600A_F162, 0x600C_0000, "DSP / data tables"),
    (0x600C_0000, 0x6010_0000, "DSP / data tables (Open Stomp: its fonts)"),
    (0x6010_0000, 0x6014_0000, "DSP / data tables"),
    (0x6014_0000, 0x6018_0000, "factory presets"),
    (0x6018_0000, 0x6019_0000, "staged update loader"),
    (0x6019_0000, 0x60E4_0000, "tables / built-in data"),
    (0x60E4_0000, 0x60EC_0000, "user IR slots"),
    (0x60EC_0000, 0x60EE_0000, "user NAM slots"),
    (0x60EE_0000, 0x6100_0000, "unused tail"),
];

/// Changed ranges, merged per 4 KB and per region.
pub fn diff_regions(before: &[u8], after: &[u8]) -> Vec<(u32, u32, &'static str)> {
    let mut out = Vec::new();
    for (a, b, name) in REGIONS {
        let (lo, hi) = (off(a), off(b));
        if before[lo..hi] == after[lo..hi] {
            continue;
        }
        let mut first = None;
        let mut last = 0;
        let mut s = lo;
        while s < hi {
            let e = (s + 0x1000).min(hi);
            if before[s..e] != after[s..e] {
                first.get_or_insert(s);
                last = e;
            }
            s += 0x1000;
        }
        if let Some(f) = first {
            out.push((FLASH_BASE + f as u32, FLASH_BASE + last as u32, name));
        }
    }
    out
}

/// Where this unit's boot program copies the app from, from the literals in its code (0x60002000..0x60010000): the
/// Dual Stomp / Lite build holds 0x60040000, the Tiny Stomp's 0x60080000 (analysis/boot/README.md). None: neither or
/// both (an unknown unit).
pub fn boot_source(backup: &[u8]) -> Option<u32> {
    let mut have = [false; 2];
    for o in (0x2000..0x10000).step_by(4) {
        match u32_le(backup, o) {
            x if x == APP_BASE => have[0] = true,
            x if x == APP_BASE + 0x40000 => have[1] = true,
            _ => {}
        }
    }
    match have {
        [true, false] => Some(APP_BASE),
        [false, true] => Some(APP_BASE + 0x40000),
        _ => None,
    }
}

/// The version an Open Stomp app carries in its vector table (firmware/include/rt.h, build 63 on): word 10 =
/// MAJOR << 16 | MINOR << 8 | PATCH, word 13 = the build number. Older apps hold the fault handler there: None.
pub fn app_version(img: &[u8]) -> Option<String> {
    if img.len() < 56 {
        return None;
    }
    let (w10, w11, w13) = (u32_le(img, 40), u32_le(img, 44), u32_le(img, 52));
    if (w10 == w11 && w11 == w13) || w10 >> 24 != 0 {
        return None;
    }
    Some(format!("{}.{}.{} build {w13}", w10 >> 16, w10 >> 8 & 0xFF, w10 & 0xFF))
}

fn vectors_ok(img: &[u8], len: usize) -> bool {
    let (sp, rst) = (u32_le(img, 0), u32_le(img, 4));
    DTCM.0 < sp && sp <= DTCM.1 && sp % 8 == 0 && rst & 1 == 1 && (0x40..len as u32).contains(&(rst & !1))
}

fn all_ff(b: &[u8]) -> bool {
    b.iter().all(|&x| x == 0xFF)
}

/// The Open Stomp checks (Python `check_solo`), build 68 layout (one file for every model): the app at 0x60040000 and
/// the same 256 KB again at 0x60080000, its header (size, CRC) within the 0x3F000-byte copy and the rest of the slot
/// erased; at 0x600C0000 its resources, made for this very app (magic "OSRS", size, CRC, the app's CRC); nothing
/// changes outside the window but the version page. Files from before build 68 (one per model) are refused. Returns
/// the app's version.
fn check_solo(p: &[u8], backup: &[u8], fail: &mut Vec<String>, notes: &mut Vec<String>) -> Option<String> {
    let (lo, hi) = (off(WINDOW.0), off(WINDOW.1));
    let (s2, r0) = (off(SLOT2), off(RES_AT));
    if p[lo..s2] != p[s2..r0] {
        fail.push(
            "not the one-file-for-every-model layout: the two app slots differ (an Open Stomp file made for one model, \
             build 67 or older, or a damaged one): use build 68 or newer"
                .into(),
        );
        return None;
    }
    let size = u32_le(p, lo + 32) as usize;
    let crc = u32_le(p, lo + 36);
    let mut version = None;
    if !(0x100..=APP_COPY).contains(&size) {
        fail.push(format!("the Open Stomp app's size {size:#x} is not within the boot program's {APP_COPY:#x}-byte copy"));
    } else {
        let mut img = p[lo..lo + size].to_vec();
        img[36..40].fill(0);
        if crc32(&img) != crc || !vectors_ok(&img, size) {
            fail.push("the Open Stomp app's CRC or vectors are invalid".into());
        } else {
            notes.push(format!("Open Stomp app ({size} bytes) at {APP_BASE:#x} and {SLOT2:#x}: every model's boot program copies one"));
            version = app_version(&img);
            notes.push(format!("Open Stomp version: {}", version.as_deref().unwrap_or("none recorded (before build 63)")));
        }
    }
    if !all_ff(&p[lo + APP_COPY..s2]) {
        fail.push(format!("data in the app slot past the boot program's {APP_COPY:#x}-byte copy"));
    }
    let (magic, rsize, rcrc, rapp) = (u32_le(p, r0), u32_le(p, r0 + 4) as usize, u32_le(p, r0 + 8), u32_le(p, r0 + 12));
    let body_ok = (16..=hi - r0).contains(&rsize) && {
        let mut body = p[r0..r0 + rsize].to_vec();
        body[8..12].fill(0);
        crc32(&body) == rcrc
    };
    if magic != OSRS || !body_ok {
        fail.push(format!("no valid resource area (fonts) at {RES_AT:#x}: header / CRC"));
    } else if rapp != crc {
        fail.push(format!("the resource area at {RES_AT:#x} was made for another app build (app CRC differs)"));
    } else if !all_ff(&p[r0 + rsize..hi]) {
        fail.push(format!("the resource area at {RES_AT:#x} has data past its size"));
    } else {
        notes.push(format!("resources (fonts): {rsize} bytes at {RES_AT:#x}, made for this app, CRC holds"));
    }
    let vs = off(VERSION);
    for (x, y) in [(0, vs), (vs + 0x1000, lo), (hi, backup.len())] {
        if let Some(i) = (x..y).find(|&i| p[i] != backup[i]) {
            fail.push(format!("the update changes flash outside 0x60040000..0x60100000 (at {:#x})", FLASH_BASE as usize + i));
        }
    }
    if fail.is_empty() {    // (as the Python gate: only when nothing failed at all)
        notes.push("invariant: nothing outside 0x60040000..0x60100000 changes (version page aside)".into());
    }
    version
}

/// Every check between `f` and a pedal whose flash backup is `backup`. `ok == false`: do not flash.
pub fn check(f: &DfuFile, backup: &[u8]) -> Verdict {
    let mut fail: Vec<String> = Vec::new();
    let mut notes: Vec<String> = Vec::new();
    let refused = |why: String| Verdict {
        ok: false,
        kind: Kind::Unknown,
        failures: vec![why],
        notes: Vec::new(),
        version: None,
        boot: None,
        predicted: Vec::new(),
        changes: Vec::new(),
    };
    if backup.len() != FLASH_SIZE {
        return refused(format!("the backup is {} bytes, not a whole 16 MB flash", backup.len()));
    }
    let h = f.header_fields();
    if h.format != 2 {
        fail.push(format!("container format {} (the updater only streams format 2)", h.format));
    }
    if (h.vid, h.pid) != (VID, PID) {
        fail.push(format!("target USB id {:04x}:{:04x}, expected {VID:04x}:{PID:04x}", h.vid, h.pid));
    }
    if h.file_size as usize != f.buf.len() {
        fail.push(format!("header file size {} != actual {}", h.file_size, f.buf.len()));
    }
    if f.section(b"BINA").is_some_and(|s| s.size % REC != 0) {
        fail.push("the BINA section is not a whole number of 0x21C-byte records".into());
    }
    let recs = &f.records;
    match recs.first() {
        Some(r) if r.kind == T_INFO => {
            if f.info_model() != MODEL {
                fail.push(format!("info record model {:?} != \"AE-100X\" (the update loader would refuse it)", String::from_utf8_lossy(&f.info_model())));
            }
        }
        _ => fail.push("record 0 is not the info record".into()),
    }
    if recs.first().is_some_and(|r| r.raw != info_record()) {
        fail.push("the info record differs from the official one (it sets the version string the loader writes)".into());
    }
    if let Some(r) = recs.iter().skip(1).find(|r| r.kind != T_IMAGE) {
        let n = recs.iter().skip(1).filter(|r| r.kind != T_IMAGE).count();
        fail.push(format!("{n} non-image record(s), first #{} type {} (type 2 overwrites the unit config and can run into the update loader)", r.index, r.kind));
    }
    let blocks: Vec<u32> = recs.iter().skip(1).map(|r| r.block).collect();
    if let Some((&last, rest)) = blocks.split_last()
        && (last != LAST_BLOCK || rest.iter().enumerate().any(|(i, &b)| b != i as u32))
    {
        fail.push("image block numbers are not 0, 1, 2, ... ending in 0xFFFFFFFF".into());
    }
    let n = blocks.len();
    if let Some(r) = recs.iter().skip(1).enumerate().find(|&(k, r)| {
        let last = k + 1 == n;
        let mut h = [0u8; HDR];
        h[0] = if last { 100 } else { (1 + (k + 1) * 99 / n) as u8 };
        h[2..4].copy_from_slice(&T_IMAGE.to_be_bytes());
        h[0xC..0x10].copy_from_slice(&(if last { LAST_BLOCK } else { k as u32 }).to_be_bytes());
        r.raw[..HDR] != h
    }) {
        fail.push(format!("image record #{} has a header other than the standard one", r.1.index));
    }
    let end = APP_BASE as usize + blocks.len() * DATA;
    if end > FLASH_BASE as usize + FLASH_SIZE {
        fail.push(format!("the image runs past the end of flash ({end:#x})"));
    }

    let boot = boot_source(backup);
    match boot {
        None => fail.push("this unit's boot program copies the app from neither 0x60040000 nor 0x60080000: unknown unit".into()),
        Some(b) if b != APP_BASE => notes.push(format!("this unit's boot program copies the app from {b:#x} (Tiny Stomp layout)")),
        _ => {}
    }
    let at = boot.unwrap_or(APP_BASE);

    let sim: Sim = simulate(f, backup);
    let p = sim.flash;
    if sim.status != 2 || !sim.log.is_empty() {
        fail.push(format!("the update-loader model did not finish cleanly: status {}, {:?}", sim.status, &sim.log[..sim.log.len().min(3)]));
    }
    if sim.unerased_writes != 0 {
        fail.push(format!("{} writes would hit unerased flash", sim.unerased_writes));
    }
    let vs = off(VERSION);
    if p[..vs] != backup[..vs] {
        fail.push("the update would change the boot program, unit config or update loader".into());
    }
    if !all_ff(&p[vs + 0x100..vs + 0x1000]) {
        fail.push("unexpected data in the version page".into());
    }
    if p[off(LOADER)..off(LOADER) + LOADER_LEN] != p[off(STAGING)..off(STAGING) + LOADER_LEN] {
        fail.push("BRICK TRAP: the staged update-loader copy would differ from the loader; stock firmware would copy it over the loader on the next start".into());
    }
    let (sp, reset) = (u32_le(&p, off(at)), u32_le(&p, off(at) + 4));
    if !(DTCM.0 < sp && sp <= DTCM.1 && sp % 8 == 0) {
        fail.push(format!("the app's initial stack pointer {sp:#x} is not in DTCM"));
    }
    if !(reset & 1 == 1 && (0x40..APP_COPY as u32).contains(&(reset & !1))) {
        fail.push(format!("the app's reset vector {reset:#x} is not a Thumb address inside the copied 0x3F000 bytes"));
    }

    let mut kind = Kind::Unknown;
    let mut version = None;
    if [APP_BASE, SLOT2].iter().any(|&a| u32_le(&p, off(a) + 28) == OSFW) {
        kind = Kind::OpenStomp;
        version = check_solo(&p, backup, &mut fail, &mut notes);
    } else if hex(&sha256(&f.buf)) == OFFICIAL_SHA256 {
        kind = Kind::Official;
        notes.push("SORAN's official update file V1.1.1 (SHA-256 matches)".into());
        staged_note(recs.len(), &mut notes);
    } else if p[..vs] == backup[..vs] && p[vs + 0x1000..] == backup[vs + 0x1000..] {
        // (the prediction is made on the backup, so "equal to the backup" says nothing about Open Stomp's own area on
        // the pedal now: a restore must not reach it)
        if end > RESTORE_END as usize {
            fail.push(format!("a restore that writes past {RESTORE_END:#x}, into Open Stomp's own data (only stock's part may be restored)"));
        } else {
            kind = Kind::Restore;
            notes.push("a restore: afterwards the flash is exactly the backup up to 0x60ee0000 (version page aside)".into());
            staged_note(recs.len(), &mut notes);
        }
    } else {
        fail.push("not an Open Stomp update, not SORAN's official update file, and not a restore of this pedal's backup".into());
    }
    let v: Vec<u8> = sim.version.iter().take(9).copied().take_while(|&b| b != 0).collect();
    notes.push(format!("version string the update loader will write: {:?}", String::from_utf8_lossy(&v)));
    let changes = diff_regions(backup, &p);
    let ok = fail.is_empty();
    Verdict { ok, kind: if ok { kind } else { Kind::Unknown }, failures: fail, notes, version, boot, predicted: p, changes }
}

/// Which records rewrite the staged loader copy: if the flash dies inside these, the next power-on must be into update
/// mode, never into the app (stock firmware would copy a half-written loader over the real one).
fn staged_note(records: usize, notes: &mut Vec<String>) {
    let s0 = off(STAGING) / DATA - off(APP_BASE) / DATA + 1;
    let s1 = (s0 + 0x10000 / DATA).min(records);
    if s0 < records {
        notes.push(format!("staged-loader window: records {s0}..{s1} of {records}"));
    }
}

/// A flash that stands in for a pedal nobody backed up: erased, but a boot program naming `boot`, and (for SORAN's
/// official file) the update loader that file carries, installed. That is the assumption SORAN's own updater makes.
fn stand_in(f: &DfuFile, boot: u32) -> Vec<u8> {
    let mut s = vec![0xFFu8; FLASH_SIZE];
    s[0x2000..0x2004].copy_from_slice(&boot.to_le_bytes());
    if hex(&sha256(&f.buf)) == OFFICIAL_SHA256 {
        let img = f.image();
        let at = off(STAGING) - off(APP_BASE);
        if img.len() >= at + LOADER_LEN {
            s[off(LOADER)..off(LOADER) + LOADER_LEN].copy_from_slice(&img[at..at + LOADER_LEN]);
        }
    }
    s
}

/// The check when the user skipped the backup: against the model they chose (`boot`: 0x60040000 Dual Stomp / Lite,
/// 0x60080000 Tiny Stomp) instead of the pedal's own flash. Only an Open Stomp update (which writes nothing outside
/// 0x60040000..0x60100000 and suits every model) or SORAN's official file (by its SHA-256, every model) can pass;
/// never a restore. `predicted` and `changes` are left empty: there is no flash to predict.
pub fn check_unbacked(f: &DfuFile, boot: u32) -> Verdict {
    let mut v = if boot == APP_BASE || boot == APP_BASE + 0x40000 {
        check(f, &stand_in(f, boot))
    } else {
        Verdict {
            ok: false,
            kind: Kind::Unknown,
            failures: vec![format!("{boot:#x} is not where any of these pedals starts its app")],
            notes: Vec::new(),
            version: None,
            boot: None,
            predicted: Vec::new(),
            changes: Vec::new(),
        }
    };
    if v.ok && !matches!(v.kind, Kind::OpenStomp | Kind::Official) {
        v.ok = false;
        v.kind = Kind::Unknown;
        v.failures.push("without a backup only an Open Stomp update or SORAN's official update file can be installed".into());
    }
    v.notes.insert(0, "NO BACKUP: checked against the pedal model chosen, not against this pedal's own flash".into());
    v.predicted = Vec::new();
    v.changes = Vec::new();
    v
}

#[cfg(test)]
#[allow(clippy::type_complexity)]
mod tests {
    //! Self-contained cases on a synthetic flash (the real backups and files: tests/test_flash_parity.py).
    use super::*;

    /// A 16 MB flash: a boot program naming `boot`, a loader with a matching staged copy, and something in the app
    /// slot and the resource slot (so changes show).
    fn unit(boot: u32) -> Vec<u8> {
        let mut f = vec![0xFFu8; FLASH_SIZE];
        f[0x2000..0x2004].copy_from_slice(&boot.to_le_bytes());
        for i in 0..LOADER_LEN {
            let b = (i * 7 + 3) as u8;
            f[off(LOADER) + i] = b;
            f[off(STAGING) + i] = b;
        }
        f[off(APP_BASE)..off(APP_BASE) + 0x80000].fill(0x5A);
        // a stock-like app with sane vectors in both slots
        for at in [APP_BASE, APP_BASE + 0x40000] {
            put(&mut f, off(at), 0x2002_0000);
            put(&mut f, off(at) + 4, 0x201);
        }
        f
    }

    fn put(b: &mut [u8], at: usize, v: u32) {
        b[at..at + 4].copy_from_slice(&v.to_le_bytes());
    }

    /// An Open Stomp app of `size` bytes and resources made for it (firmware/Makefile's layout).
    fn app_and_res(size: usize) -> (Vec<u8>, Vec<u8>) {
        let mut app: Vec<u8> = (0..size).map(|i| (i * 13) as u8).collect();
        put(&mut app, 0, 0x2002_0000);
        put(&mut app, 4, 0x101);
        put(&mut app, 28, OSFW);
        put(&mut app, 32, size as u32);
        put(&mut app, 36, 0);
        put(&mut app, 40, 0x0000_0900); // 0.9.0
        put(&mut app, 44, 0x0000_0123);
        put(&mut app, 52, 65);
        let crc = crc32(&app);
        put(&mut app, 36, crc);
        let rsize = 0x3000;
        let mut res: Vec<u8> = (0..rsize).map(|i| (i * 31) as u8).collect();
        put(&mut res, 0, OSRS);
        put(&mut res, 4, rsize as u32);
        put(&mut res, 8, 0);
        put(&mut res, 12, crc);
        let rcrc = crc32(&res);
        put(&mut res, 8, rcrc);
        (app, res)
    }

    /// The 768 KB window as `mkupdate.py solo` lays it out (build 68 on): the app in both slots, the fonts after.
    fn solo_image() -> Vec<u8> {
        let (app, res) = app_and_res(0x8000);
        let mut w = vec![0xFFu8; 0xC0000];
        w[..app.len()].copy_from_slice(&app);
        w[0x40000..0x40000 + app.len()].copy_from_slice(&app);
        w[0x80000..0x80000 + res.len()].copy_from_slice(&res);
        w
    }

    /// The 512 KB window of the files before build 68, one per model (`tiny`: the old `--tiny`).
    fn old_image(tiny: bool) -> Vec<u8> {
        let (app, res) = app_and_res(0x8000);
        let mut w = vec![0xFFu8; 0x80000];
        let (a, r) = if tiny { (0x40000, 0) } else { (0, 0x40000) };
        w[a..a + app.len()].copy_from_slice(&app);
        w[r..r + res.len()].copy_from_slice(&res);
        w
    }

    fn file(image: &[u8]) -> DfuFile {
        DfuFile::parse(build_file(image, &notes_text("test"))).unwrap()
    }

    fn check_on(image: &[u8], boot: u32) -> Verdict {
        check(&file(image), &unit(boot))
    }

    #[test]
    fn one_open_stomp_file_passes_on_every_model_and_old_ones_on_none() {
        for boot in [APP_BASE, SLOT2] {
            let v = check_on(&solo_image(), boot);
            assert!(v.ok, "{boot:#x}: {:?}", v.failures);
            assert_eq!(v.kind, Kind::OpenStomp);
            assert_eq!(v.version.as_deref(), Some("0.9.0 build 65"));
            // the app the boot program copies is the app, on both
            assert_eq!(v.predicted[off(APP_BASE)..off(SLOT2)], v.predicted[off(SLOT2)..off(RES_AT)]);
            // the files of build 67 and before, either model's: refused, saying why
            for tiny in [false, true] {
                let v = check_on(&old_image(tiny), boot);
                assert!(!v.ok && v.failures.iter().any(|f| f.contains("build 67 or older")), "{:?}", v.failures);
            }
        }
    }

    #[test]
    fn unknown_units_are_refused() {
        let mut u = unit(APP_BASE);
        u[0x3000..0x3004].copy_from_slice(&(APP_BASE + 0x40000).to_le_bytes());
        assert_eq!(boot_source(&u), None);
        let v = check(&file(&solo_image()), &u);
        assert!(!v.ok && v.failures.iter().any(|f| f.contains("unknown unit")));
        assert!(!check(&file(&solo_image()), &u[..0x10000]).ok);
    }

    #[test]
    fn every_broken_open_stomp_file_is_refused() {
        let good = solo_image();
        // (app damage in both slots alike, so the app checks themselves are what refuses it)
        let both = |w: &mut Vec<u8>, e: &dyn Fn(&mut [u8])| {
            e(&mut w[..0x40000]);
            e(&mut w[0x40000..0x80000]);
        };
        let cases: Vec<(&str, Box<dyn Fn(&mut Vec<u8>)>)> = vec![
            ("app byte", Box::new(move |w| both(w, &|s| s[0x200] ^= 1))),
            ("one slot's app byte", Box::new(|w| w[0x40200] ^= 1)),
            ("data past the copy", Box::new(move |w| both(w, &|s| s[0x3F010] = 0))),
            ("resource byte", Box::new(|w| w[0x80100] ^= 1)),
            ("resources for another app", Box::new(|w| w[0x8000C] ^= 1)),
            ("no resources", Box::new(|w| w[0x80000..0xC0000].fill(0xFF))),
            ("data past the resources", Box::new(|w| w[0x83010] = 0)),
            ("reset vector outside the copy", Box::new(move |w| both(w, &|s| s[4..8].copy_from_slice(&0x6004_0001u32.to_le_bytes())))),
            ("stack pointer outside DTCM", Box::new(move |w| both(w, &|s| s[..4].copy_from_slice(&0x8100_0000u32.to_le_bytes())))),
            ("app size past the copy", Box::new(move |w| both(w, &|s| s[32..36].copy_from_slice(&0x40000u32.to_le_bytes())))),
        ];
        for (name, f) in cases {
            let mut w = good.clone();
            f(&mut w);
            for boot in [APP_BASE, SLOT2] {
                assert!(!check_on(&w, boot).ok, "{name} passed ({boot:#x})");
            }
        }
        // past the window: refused
        let mut w = good.clone();
        w.resize(0xC0000 + DATA, 0x11);
        assert!(!check_on(&w, APP_BASE).ok, "a block past the window passed");
    }

    fn rewrite(f: &DfuFile, edit: impl Fn(&mut Vec<u8>, usize)) -> DfuFile {
        let mut b = f.buf.clone();
        let bina = f.section(b"BINA").unwrap().off;
        edit(&mut b, bina);
        DfuFile::parse(b).unwrap()
    }

    #[test]
    fn container_and_record_damage_is_refused() {
        let f = file(&solo_image());
        let u = unit(APP_BASE);
        assert!(check(&f, &u).ok);
        let cases: Vec<(&str, Box<dyn Fn(&mut Vec<u8>, usize)>)> = vec![
            ("format", Box::new(|b, _| b[7] = 1)),
            ("usb id", Box::new(|b, _| b[0x10] = 0x28)),
            ("model", Box::new(|b, bi| b[bi + HDR] ^= 0xFF)),
            ("info version", Box::new(|b, bi| b[bi + HDR + 8] = 0)),
            ("type-2 record", Box::new(|b, bi| b[bi + 5 * REC + 3] = 2)),
            ("block skipped", Box::new(|b, bi| b[bi + 10 * REC + 0xF] = 0x55)),
            ("no last block", Box::new(|b, bi| {
                let total = u32_le(b, 0x224 + 12 + 4) as usize / REC; // (table entry 1: BINA)
                let at = bi + (total - 1) * REC + 0xC;
                b[at..at + 4].copy_from_slice(&[0; 4]);
            })),
        ];
        for (name, e) in cases {
            assert!(!check(&rewrite(&f, e), &u).ok, "{name} passed");
        }
    }

    #[test]
    fn the_staged_loader_trap_is_caught() {
        // an image long enough to reach 0x60180000 and change the staged loader copy
        let mut w = solo_image();
        w.resize(off(STAGING) - off(APP_BASE) + 0x200, 0xFF);
        let mut u = unit(APP_BASE);
        u[off(APP_BASE) + 0x80000..off(STAGING)].fill(0xFF);
        let v = check(&file(&w), &u);
        assert!(!v.ok && v.failures.iter().any(|f| f.contains("BRICK TRAP")), "{:?}", v.failures);
    }

    #[test]
    fn restores_pass_on_their_own_unit_only() {
        let u = unit(APP_BASE);
        let r = DfuFile::parse(restore_file(&u)).unwrap();
        let v = check(&r, &u);
        assert!(v.ok && v.kind == Kind::Restore, "{:?}", v.failures);
        assert!(v.notes.iter().any(|n| n.starts_with("staged-loader window")), "{:?}", v.notes);
        assert_eq!(r.records.len() - 1, (RESTORE_END - APP_BASE) as usize / DATA);
        let mut other = u.clone();
        other[off(APP_BASE) + 0x60000] = 0x11;
        assert!(!check(&r, &other).ok);
        // a byte in stock's data area (where Open Stomp keeps NAM slots 11..) differs: not this backup
        let mut other = u.clone();
        other[off(0x6030_0000)] ^= 1;
        assert!(!check(&r, &other).ok);
        // a backup whose staged loader copy isn't the loader: its restore is refused (the brick trap)
        let mut bad = u.clone();
        bad[off(STAGING) + 5] ^= 1;
        let v = check(&DfuFile::parse(restore_file(&bad)).unwrap(), &bad);
        assert!(!v.ok && v.failures.iter().any(|f| f.contains("BRICK TRAP")), "{:?}", v.failures);
        // a restore that reaches Open Stomp's own area: refused, though the flash would equal the backup
        let long = file(&u[off(APP_BASE)..off(RESTORE_END) + DATA]);
        let v = check(&long, &u);
        assert!(!v.ok && v.failures.iter().any(|f| f.contains("past 0x60ee0000")), "{:?}", v.failures);
    }

    #[test]
    fn nothing_else_passes_as_the_official_file() {
        // a file that would be "official" if the name were trusted: it rewrites 0x60040000.. 0x60200000 (through the
        // staged loader copy) with what is there already but the DSP tables zeroed
        let mut u = unit(APP_BASE);
        u[off(APP_BASE) + 0x80000..off(STAGING)].fill(0x33);
        let mut img = u[off(APP_BASE)..off(STAGING) + 0x10000].to_vec();
        img[0x40000..0x100000].fill(0);
        let v = check(&file(&img), &u);
        assert!(!v.ok && v.kind == Kind::Unknown, "{:?}", v.failures);
        // the same reach putting back exactly the backup: a restore (a shorter one than restore_file makes)
        let whole = file(&u[off(APP_BASE)..off(STAGING) + 0x10000]);
        let v = check(&whole, &u);
        assert!(v.ok && v.kind == Kind::Restore, "{:?}", v.failures);
    }

    #[test]
    fn without_a_backup_only_open_stomp_and_official_files_pass() {
        for boot in [APP_BASE, SLOT2] {
            let v = check_unbacked(&file(&solo_image()), boot);
            assert!(v.ok && v.kind == Kind::OpenStomp && v.predicted.is_empty(), "{:?}", v.failures);
            // the old one-model files: refused on either
            assert!(!check_unbacked(&file(&old_image(boot == SLOT2)), boot).ok);
        }
        // a damaged one, a restore-like file, a nonsense model: refused
        let mut w = solo_image();
        w[0x200] ^= 1;
        assert!(!check_unbacked(&file(&w), APP_BASE).ok);
        let u = unit(APP_BASE);
        let r = DfuFile::parse(restore_file(&u)).unwrap();
        assert!(!check_unbacked(&r, APP_BASE).ok);
        let erased = file(&vec![0xFFu8; 0x80000]);
        assert!(!check_unbacked(&erased, APP_BASE).ok);
        assert!(!check_unbacked(&file(&solo_image()), 0x6000_0000).ok);
    }

    #[test]
    fn non_standard_record_headers_are_refused() {
        let f = file(&solo_image());
        let u = unit(APP_BASE);
        for at in [0usize, 1, 4, 0x10, 0x1B] {
            let g = rewrite(&f, |b, bi| b[bi + 7 * REC + at] ^= 0x40);
            assert!(!check(&g, &u).ok, "header byte {at:#x} changed, passed");
        }
    }

    #[test]
    fn a_tiny_stomp_on_open_stomp_takes_the_same_build_again_and_its_restore() {
        let f = file(&solo_image());
        let v = check(&f, &unit(SLOT2));
        assert!(v.ok, "{:?}", v.failures);
        let after = v.predicted;
        let again = check(&f, &after);
        assert!(again.ok, "{:?}", again.failures);
        let r = check(&DfuFile::parse(restore_file(&after)).unwrap(), &after);
        assert!(r.ok, "{:?}", r.failures);
    }

    #[test]
    fn reports_carry_the_record_in_nine_pieces() {
        let rec: Vec<u8> = (0..REC).map(|i| i as u8).collect();
        let reps: Vec<_> = reports(&rec).collect();
        assert_eq!(reps.len(), NREP);
        let mut back = Vec::new();
        for (i, r) in reps.iter().enumerate() {
            assert_eq!(&r[..4], &[1, i as u8, 0, 0]);
            back.extend_from_slice(&r[4..]);
        }
        assert_eq!(back, rec);
    }

    #[test]
    fn crc_matches_zlib() {
        assert_eq!(crc32(b"123456789"), 0xCBF4_3926);
    }
}
