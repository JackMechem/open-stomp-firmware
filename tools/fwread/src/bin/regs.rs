//! Read-only snapshot of configuration registers while the STOCK app runs, through the same
//! chunk-read command as `dump`. Only an explicit allow-list of plain config registers (no FIFOs,
//! no read-to-clear status) is read. Output: `addr value` lines, one 32-bit word each.
//! Usage: regs <out.txt> [display|audio|usb|flexspi|pins] [base]
//! base (hex): the app's read-buffer base, default 0x20023b2c ("master"); the Tiny Stomp ("jme3"): 0x200230a8.
use std::io::Write;
use std::time::{Duration, Instant};

use open_stomp::device::{Config, Device, Status, Update};
use open_stomp::midi::{Cmd, Dir, Msg, frame};
use open_stomp::pack::{pack, unpack};
use open_stomp::Origin;


/// (start, length in bytes, name). Every range is config registers only.
const DISPLAY: &[(u32, u32, &str)] = &[
    (0x402F_0000, 0x0098, "SEMC MCR..IPCR2"),
    (0x401F_8014, 0x00A8, "IOMUXC SW_MUX_CTL GPIO_EMC_00..41"),
    (0x401F_8204, 0x00A8, "IOMUXC SW_PAD_CTL GPIO_EMC_00..41"),
    (0x400F_C014, 0x0008, "CCM CBCDR, CBCMR"),
    (0x400D_8030, 0x0004, "CCM_ANALOG PLL_SYS"),
    (0x400D_8100, 0x0004, "CCM_ANALOG PFD_528"),
];

/// Audio bring-up. SAI: everything except the receive data registers (RDR, 0xA0..0xAC), whose
/// reads pop the FIFO.
const AUDIO: &[(u32, u32, &str)] = &[
    (0x4038_4000, 0x0020, "SAI1 VERID..TCR5"), (0x4038_4040, 0x0010, "SAI1 TFR0..3"),
    (0x4038_4060, 0x0004, "SAI1 TMR"), (0x4038_4088, 0x0018, "SAI1 RCSR..RCR5"),
    (0x4038_40C0, 0x0010, "SAI1 RFR0..3"), (0x4038_40E0, 0x0004, "SAI1 RMR"),
    (0x4038_8000, 0x0020, "SAI2 VERID..TCR5"), (0x4038_8060, 0x0004, "SAI2 TMR"),
    (0x4038_8088, 0x0018, "SAI2 RCSR..RCR5"), (0x4038_80E0, 0x0004, "SAI2 RMR"),
    (0x4038_C000, 0x0020, "SAI3 VERID..TCR5"), (0x4038_C040, 0x0010, "SAI3 TFR0..3"),
    (0x4038_C060, 0x0004, "SAI3 TMR"), (0x4038_C088, 0x0018, "SAI3 RCSR..RCR5"),
    (0x4038_C0C0, 0x0010, "SAI3 RFR0..3"), (0x4038_C0E0, 0x0004, "SAI3 RMR"),
    (0x400F_C000, 0x0084, "CCM CCR..CCGR6"),
    (0x400D_8070, 0x0004, "CCM_ANALOG PLL_AUDIO"), (0x400D_8080, 0x0004, "PLL_AUDIO_NUM"),
    (0x400D_8090, 0x0004, "PLL_AUDIO_DENOM"), (0x400D_8170, 0x0004, "CCM_ANALOG MISC2"),
    (0x400A_C000, 0x0050, "IOMUXC_GPR GPR0..19"),
    (0x401F_8014, 0x06EC, "IOMUXC SW_MUX/SW_PAD/SELECT_INPUT"),
    (0x401B_8000, 0x000C, "GPIO1 DR GDIR PSR"), (0x401B_C000, 0x000C, "GPIO2 DR GDIR PSR"),
    (0x401C_0000, 0x000C, "GPIO3 DR GDIR PSR"),
];

/// Pin map: every pin's mux / pad / select-input setting, GPR, and each GPIO port's DR GDIR PSR (no ISR: kept to
/// the three plain registers).
const PINS: &[(u32, u32, &str)] = &[
    (0x401F_8014, 0x06EC, "IOMUXC SW_MUX/SW_PAD/SELECT_INPUT"),
    (0x400A_C000, 0x0050, "IOMUXC_GPR GPR0..19"),
    (0x401B_8000, 0x000C, "GPIO1 DR GDIR PSR"), (0x401B_C000, 0x000C, "GPIO2 DR GDIR PSR"),
    (0x401C_0000, 0x000C, "GPIO3 DR GDIR PSR"), (0x401C_4000, 0x000C, "GPIO4 DR GDIR PSR"),
    (0x400C_0000, 0x000C, "GPIO5 DR GDIR PSR"),
];

/// USB bring-up comparison: controller (read-only status registers clear on write, not read),
/// PHY, PLL_USB1, USB analog block, PMU 3P0 regulator, clock gates.
const USB: &[(u32, u32, &str)] = &[
    (0x402E_0000, 0x0010, "USB1 ID..HWTXBUF"), (0x402E_0080, 0x0004, "USB1 GPTIMER/SBUSCFG area"),
    (0x402E_0090, 0x0004, "USB1 SBUSCFG"), (0x402E_0100, 0x0008, "USB1 CAPLENGTH/HCIVERSION, HCSPARAMS"),
    (0x402E_0120, 0x0008, "USB1 DCIVERSION, DCCPARAMS"),
    (0x402E_0140, 0x0020, "USB1 USBCMD USBSTS USBINTR FRINDEX . DEVICEADDR ENDPTLISTADDR ."),
    (0x402E_0160, 0x0008, "USB1 BURSTSIZE TXFILLTUNING"), (0x402E_0178, 0x0008, "USB1 ENDPTNAK ENDPTNAKEN"),
    (0x402E_0180, 0x0008, "USB1 CONFIGFLAG PORTSC1"), (0x402E_01A4, 0x0008, "USB1 OTGSC USBMODE"),
    (0x402E_01AC, 0x0014, "USB1 ENDPTSETUPSTAT PRIME FLUSH STAT COMPLETE"),
    (0x402E_01C0, 0x0020, "USB1 ENDPTCTRL0..7"),
    (0x400D_9000, 0x0080, "USBPHY1 PWD..CTRL..STATUS"), (0x400D_9080, 0x0004, "USBPHY1 USB1_VBUS_DETECT?"),
    (0x400D_8010, 0x0004, "CCM_ANALOG PLL_USB1"), (0x400D_8120, 0x0004, "PMU REG_3P0"),
    (0x400D_81A0, 0x0040, "USB_ANALOG USB1 VBUS_DETECT..CHRG_DETECT..MISC"),
    (0x400D_8260, 0x0010, "USB_ANALOG DIGPROG etc"),
    (0x400F_C068, 0x001C, "CCM CCGR0..6"),
    (0x400A_C000, 0x0050, "IOMUXC_GPR GPR0..19"),
];

/// Flash controller as the stock app runs it: config, status, LUT. The RX/TX FIFO data windows
/// (0x100..0x1FF) are left out: reading RFDR pops the IP receive FIFO.
const FLEXSPI: &[(u32, u32, &str)] = &[
    (0x402A_8000, 0x00A0, "FLEXSPI MCR0..FLSHCR4"), (0x402A_80A0, 0x0008, "FLEXSPI IPCR0 IPCR1"),
    (0x402A_80B8, 0x0008, "FLEXSPI IPRXFCR IPTXFCR"), (0x402A_80C0, 0x0008, "FLEXSPI DLLACR DLLBCR"),
    (0x402A_80E0, 0x0018, "FLEXSPI STS0..IPTXFSTS"), (0x402A_8200, 0x0100, "FLEXSPI LUT0..63"),
    (0x400F_C014, 0x0010, "CCM CBCDR CBCMR CSCMR1 CSCMR2"), (0x400F_C024, 0x0008, "CCM CSCDR1 CS1CDR"),
    (0x400D_8100, 0x0004, "CCM_ANALOG PFD_528"), (0x400D_80F0, 0x0004, "CCM_ANALOG PFD_480"),
];

fn read(dev: &Device, base: u32, target: u32, len: u32) -> Option<Vec<u8>> {
    let off = target.wrapping_sub(base);
    let mut h = [0u8; 12];
    h[4..8].copy_from_slice(&off.to_le_bytes());
    h[8..12].copy_from_slice(&off.wrapping_add(len).to_le_bytes());
    let msg = frame(Cmd::UserAmp, Dir::Read, &pack(&h));
    for _ in 0..4 {
        while dev.try_recv().is_ok() {}
        dev.send(msg.clone());
        let deadline = Instant::now() + Duration::from_millis(400);
        while Instant::now() < deadline {
            if let Ok(Update::Message { origin: Origin::Pedal, bytes, .. }) =
                dev.recv_timeout(Duration::from_millis(50))
            {
                if let Msg::Nep { cmd, dir, payload } = Msg::parse(&bytes) {
                    if cmd == Cmd::UserAmp as u8 && dir == Dir::Reply as u8 {
                        let raw = unpack(&payload);
                        if raw.len() >= 12 + len as usize
                            && u32::from_le_bytes(raw[4..8].try_into().unwrap()) == off
                        {
                            return Some(raw[12..12 + len as usize].to_vec());
                        }
                    }
                }
            }
        }
    }
    None
}

fn main() {
    let out = std::env::args().nth(1).expect("usage: regs <out.txt> [display|audio|usb|flexspi|pins] [base]");
    let base = std::env::args()
        .nth(3)
        .map(|s| u32::from_str_radix(s.trim_start_matches("0x"), 16).expect("base: hex"))
        .unwrap_or(0x2002_3b2c);
    let set = match std::env::args().nth(2).as_deref() {
        Some("audio") => AUDIO,
        Some("usb") => USB,
        Some("flexspi") => FLEXSPI,
        Some("pins") => PINS,
        None | Some("display") => DISPLAY,
        Some(x) => { eprintln!("unknown set {x}"); std::process::exit(2) }
    };
    let dev = Device::spawn(Config { bluetooth: false, ..Config::default() });
    let t0 = Instant::now();
    let mut connected = false;
    while t0.elapsed() < Duration::from_secs(30) && !connected {
        if let Ok(Update::Status(Status::Connected { port, .. })) = dev.recv_timeout(Duration::from_millis(200)) {
            eprintln!("connected: {port}");
            connected = true;
        }
    }
    if !connected { eprintln!("no pedal over USB"); std::process::exit(2); }
    let s = Instant::now();
    while s.elapsed() < Duration::from_secs(3) { let _ = dev.recv_timeout(Duration::from_millis(100)); }

    eprintln!("base {base:#010x}");
    let mut f = std::fs::File::create(&out).expect("create");
    for &(start, len, name) in set {
        writeln!(f, "# {name}").unwrap();
        let mut pos = 0;
        while pos < len {
            let n = (len - pos).min(0x88);
            match read(&dev, base, start + pos, n) {
                Some(b) => {
                    for (i, w) in b.chunks(4).enumerate() {
                        let v = u32::from_le_bytes(w.try_into().unwrap());
                        writeln!(f, "{:#010x} {:#010x}", start + pos + 4 * i as u32, v).unwrap();
                    }
                }
                None => { eprintln!("no reply for {:#x}", start + pos); std::process::exit(1); }
            }
            pos += n;
        }
    }
    eprintln!("wrote {out}");
}
