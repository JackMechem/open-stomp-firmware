//! Update mode (both footswitches held at power-on): the update loader, a USB HID device 9527:C157 without report IDs.
//! Each 64-byte output report goes as a 65-byte write starting with report ID 0 (the OS strips it).
//! `V` + 63 zeros asks the loader for its version; the reply's bytes 3..11 hold it (tools/stompflash.py `info`).
//!
//! [`flash`] takes an [`Approved`] file: only [`approve`] makes one, and only for a file that passed every check
//! against this pedal's backup. Nothing else in this crate sends a record.

use std::time::{Duration, Instant};

use crate::dfu::{DfuFile, REPORT, reports};
use crate::gate::{self, Verdict};

/// A file that passed [`gate::check`] for one pedal's backup.
pub struct Approved<'a> {
    file: &'a DfuFile,
    pub verdict: Verdict,
}

impl Approved<'_> {
    pub fn file(&self) -> &DfuFile {
        self.file
    }
}

/// The only way to an [`Approved`]: the whole check, passed.
pub fn approve<'a>(file: &'a DfuFile, backup: &[u8]) -> Result<Approved<'a>, Box<Verdict>> {
    let verdict = gate::check(file, backup);
    if verdict.ok { Ok(Approved { file, verdict }) } else { Err(Box::new(verdict)) }
}

/// The same for a pedal nobody backed up ([`gate::check_unbacked`]: Open Stomp updates and SORAN's official file
/// only, for the model chosen).
pub fn approve_unbacked(file: &DfuFile, boot: u32) -> Result<Approved<'_>, Box<Verdict>> {
    let verdict = gate::check_unbacked(file, boot);
    if verdict.ok { Ok(Approved { file, verdict }) } else { Err(Box::new(verdict)) }
}

/// An open update-mode device.
pub trait UpdatePort {
    fn write_report(&mut self, report: &[u8; REPORT]) -> std::io::Result<()>;
    /// One input report, or None after `timeout`.
    fn read_report(&mut self, timeout: Duration) -> std::io::Result<Option<Vec<u8>>>;
}

/// The loader's version text ("20201210" on every unit seen), or None if it doesn't answer.
pub fn query(port: &mut dyn UpdatePort) -> std::io::Result<Option<String>> {
    while port.read_report(Duration::from_millis(50))?.is_some() {}
    let mut q = [0u8; REPORT];
    q[0] = b'V';
    port.write_report(&q)?;
    Ok(port.read_report(Duration::from_millis(500))?.map(|r| {
        let t = r.get(3..11).unwrap_or_default();
        String::from_utf8_lossy(t.split(|&b| b == 0).next().unwrap_or_default()).into_owned()
    }))
}

#[derive(Debug)]
pub struct Stopped {
    /// Records fully sent before the error (0-based index of the one that failed).
    pub at: usize,
    pub total: usize,
    pub error: std::io::Error,
}

/// What to tell the user when a flash stops part way.
pub const RECOVERY: &str = "The update did not finish. Do not just turn the pedal on: power it on with BOTH footswitches \
held, so it starts in update mode instead of the half-written firmware, then flash again (or restore the backup). \
Update mode lives below 0x60040000, which an update never writes, so it should still work.";

/// Send every record of an approved file. `progress(done, total)` after each 64 records and at the end.
pub fn flash(port: &mut dyn UpdatePort, ok: &Approved, progress: &mut dyn FnMut(usize, usize)) -> Result<Duration, Stopped> {
    let recs = &ok.file.records;
    let total = recs.len();
    let t0 = Instant::now();
    while let Ok(Some(_)) = port.read_report(Duration::from_millis(20)) {}
    for (i, r) in recs.iter().enumerate() {
        for rep in reports(&r.raw) {
            port.write_report(&rep).map_err(|error| Stopped { at: i, total, error })?;
        }
        if i % 64 == 0 || i + 1 == total {
            progress(i + 1, total);
        }
    }
    Ok(t0.elapsed())
}

/// The model as a port: tests flash through [`flash`] into it and compare with the prediction.
impl UpdatePort for crate::sim::Sim {
    fn write_report(&mut self, report: &[u8; REPORT]) -> std::io::Result<()> {
        self.feed(report);
        Ok(())
    }
    fn read_report(&mut self, _: Duration) -> std::io::Result<Option<Vec<u8>>> {
        Ok(None)
    }
}

#[cfg(target_os = "linux")]
pub mod hidraw {
    //! Linux: the kernel's hidraw driver, found through sysfs (no libudev).
    use std::fs::{File, OpenOptions};
    use std::io::{Read, Write};
    use std::os::fd::AsRawFd;
    use std::path::PathBuf;
    use std::time::Duration;

    use super::UpdatePort;
    use crate::dfu::{PID, REPORT, VID};

    /// Update-mode devices present now.
    pub fn find() -> Vec<PathBuf> {
        let want = format!("HID_ID=0003:{:08X}:{:08X}", VID, PID);
        let mut out: Vec<PathBuf> = std::fs::read_dir("/sys/class/hidraw")
            .into_iter()
            .flatten()
            .flatten()
            .filter(|d| {
                std::fs::read_to_string(d.path().join("device/uevent")).is_ok_and(|u| u.to_uppercase().lines().any(|l| l == want))
            })
            .map(|d| PathBuf::from("/dev").join(d.file_name()))
            .collect();
        out.sort();
        out
    }

    pub struct Port(File);

    /// What to do when /dev/hidrawN can't be opened for lack of permission.
    pub const PERMISSION: &str = "No permission for the pedal's update-mode device. Add a udev rule, e.g. \
/etc/udev/rules.d/70-open-stomp.rules: SUBSYSTEM==\"hidraw\", ATTRS{idVendor}==\"9527\", ATTRS{idProduct}==\"c157\", \
TAG+=\"uaccess\" (NixOS: services.udev.extraRules), then unplug and replug the pedal.";

    impl Port {
        pub fn open(path: &PathBuf) -> std::io::Result<Port> {
            OpenOptions::new().read(true).write(true).open(path).map(Port)
        }
    }

    unsafe extern "C" {
        fn poll(fds: *mut PollFd, nfds: std::ffi::c_ulong, timeout: i32) -> i32;
    }
    #[repr(C)]
    struct PollFd {
        fd: i32,
        events: i16,
        revents: i16,
    }

    impl UpdatePort for Port {
        fn write_report(&mut self, report: &[u8; REPORT]) -> std::io::Result<()> {
            let mut b = [0u8; REPORT + 1];
            b[1..].copy_from_slice(report);
            let n = self.0.write(&b)?;
            if n != b.len() {
                return Err(std::io::Error::other(format!("short write ({n} bytes)")));
            }
            Ok(())
        }
        fn read_report(&mut self, timeout: Duration) -> std::io::Result<Option<Vec<u8>>> {
            let mut p = PollFd { fd: self.0.as_raw_fd(), events: 1, revents: 0 };
            // SAFETY: one valid pollfd for an fd this File owns.
            let r = unsafe { poll(&mut p, 1, timeout.as_millis().min(i32::MAX as u128) as i32) };
            if r < 0 {
                return Err(std::io::Error::last_os_error());
            }
            if r == 0 || p.revents & 1 == 0 {
                return Ok(None);
            }
            let mut b = vec![0u8; 64];
            let n = self.0.read(&mut b)?;
            b.truncate(n);
            Ok(Some(b))
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::dfu::{self, FLASH_SIZE};
    use crate::sim::Sim;

    #[test]
    fn what_flash_sends_is_what_the_check_predicted() {
        // a restore file on a synthetic unit: the simplest file that passes
        let mut f = vec![0xFFu8; FLASH_SIZE];
        f[0x2000..0x2004].copy_from_slice(&0x6004_0000u32.to_le_bytes());
        for (at, v) in [(0x40000, 0x2002_0000u32), (0x40004, 0x201)] {
            f[at..at + 4].copy_from_slice(&v.to_le_bytes());
        }
        for (i, b) in f.iter_mut().enumerate().take(0xC0000).skip(0x40008) {
            *b = (i * 7) as u8;
        }
        let file = DfuFile::parse(dfu::restore_file(&f)).unwrap();
        let ok = approve(&file, &f).unwrap_or_else(|v| panic!("{:?}", v.failures));
        let mut pedal = Sim::new(&f);
        let mut last = (0, 0);
        flash(&mut pedal, &ok, &mut |d, t| last = (d, t)).unwrap();
        assert_eq!(last, (file.records.len(), file.records.len()));
        assert!(pedal.flash == ok.verdict.predicted);
        assert_eq!(pedal.status, 2);
    }

    #[test]
    fn a_failing_file_cannot_be_approved() {
        let f = vec![0xFFu8; FLASH_SIZE]; // (no boot program: an unknown unit)
        let file = DfuFile::parse(dfu::restore_file(&f)).unwrap();
        assert!(approve(&file, &f).is_err());
    }
}
