//! A behavioural model of the pedal's update loader, m_dfu (its receive path, FUN_0000ca50 / cad2 / cc3a; the Python
//! twin is tools/nuxdfu.py `MdfuSim`, verified on hardware 2026-12-06: a 16 MB read-back matched its prediction).
//! Fed the exact reports a flasher sends, it turns a copy of the pedal's flash into what the flash will hold after.

use crate::dfu::*;

pub struct Sim {
    pub flash: Vec<u8>,
    rec: [u8; REC],
    have_info: bool,
    offset: usize,
    /// 2: finished (the last record came, or the info record was refused).
    pub status: u8,
    /// The version the info record carries (m_dfu writes its first 9 bytes into the version page).
    pub version: Vec<u8>,
    /// Anything a correct file would never cause.
    pub log: Vec<String>,
    pub erased: Vec<(u32, usize)>,
    pub unerased_writes: usize,
}

impl Sim {
    pub fn new(flash: &[u8]) -> Sim {
        assert_eq!(flash.len(), FLASH_SIZE);
        Sim {
            flash: flash.to_vec(),
            rec: [0; REC],
            have_info: false,
            offset: 0,
            status: 0,
            version: Vec::new(),
            log: Vec::new(),
            erased: Vec::new(),
            unerased_writes: 0,
        }
    }

    fn erase(&mut self, addr: u32, size: usize) {
        let a = off(addr);
        if a + size > FLASH_SIZE {
            self.log.push(format!("erase past the end of flash at {addr:#x}"));
            return;
        }
        self.flash[a..a + size].fill(0xFF);
        self.erased.push((addr, size));
    }

    fn program(&mut self, addr: u32, data: &[u8]) {
        let a = off(addr);
        if a + data.len() > FLASH_SIZE {
            self.log.push(format!("write past the end of flash at {addr:#x}"));
            return;
        }
        let cur = &mut self.flash[a..a + data.len()];
        if cur.iter().any(|&x| x != 0xFF) {
            self.unerased_writes += 1;
            // NOR programming can only clear bits
            for (c, d) in cur.iter_mut().zip(data) {
                *c &= d;
            }
        } else {
            cur.copy_from_slice(data);
        }
    }

    pub fn feed(&mut self, report: &[u8; REPORT]) {
        if report[0] != 0x01 {
            return;
        }
        let seq = report[1] as usize;
        if seq >= NREP {
            self.log.push(format!("report sequence number {seq}"));
            return;
        }
        self.rec[seq * CHUNK..(seq + 1) * CHUNK].copy_from_slice(&report[4..4 + CHUNK]);
        if seq == NREP - 1 {
            let r = self.rec;
            self.record(&r);
        }
    }

    fn record(&mut self, r: &[u8; REC]) {
        let kind = u16::from_be_bytes([r[2], r[3]]);
        let block = u32::from_be_bytes(r[0xC..0x10].try_into().unwrap());
        let payload = &r[HDR..];
        if kind == T_INFO {
            let model: Vec<u8> = payload[..MODEL.len()].iter().map(|x| !x).collect();
            if model != MODEL {
                self.status = 2;
                self.log.push(format!("info record refused: model {:?}", String::from_utf8_lossy(&model)));
                return;
            }
            self.version = payload[8..20].iter().map(|x| !x).collect();
            self.have_info = true;
            return;
        }
        if !(2..=4).contains(&kind) || !self.have_info {
            self.log.push(format!("record type {kind} ignored (info seen: {})", self.have_info));
            return;
        }
        if kind == T_CONFIG {
            // modelled so a bad file shows in the prediction; the gate refuses these anyway
            if block == 0 {
                self.erase(CONFIG, 0x1000);
                self.offset = 0;
            } else if self.offset & 0xFFF == 0 {
                self.erase(CONFIG + self.offset as u32, 0x1000);
            }
            self.program(CONFIG + self.offset as u32, payload);
            if block != LAST_BLOCK {
                self.offset += DATA;
            }
            return;
        }
        if kind == T_IMAGE {
            if block == 0 {
                self.erase(APP_BASE, 0x10000);
                self.offset = 0;
            } else if self.offset & 0xFFFF == 0 {
                self.erase(APP_BASE + self.offset as u32, 0x10000);
            }
            self.program(APP_BASE + self.offset as u32, payload);
            self.offset += DATA;
            if block == LAST_BLOCK {
                self.erase(VERSION, 0x1000);
                let mut v = self.version.clone();
                v.resize(9, 0);
                v.truncate(9);
                self.program(VERSION, &v);
                self.status = 2;
            }
        }
        // (type 3: accepted and ignored, as m_dfu does)
    }
}

/// Replay every report of `f` against `flash`.
pub fn simulate(f: &DfuFile, flash: &[u8]) -> Sim {
    let mut s = Sim::new(flash);
    for r in &f.records {
        for rep in reports(&r.raw) {
            s.feed(&rep);
        }
    }
    s
}
