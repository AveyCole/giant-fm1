//! Giant FM-1: the FM-1 emulator as a cartridge. The machine (fm1-soc's, its hot code compiled to the host's own
//! instructions) runs on a thread of its own, a little ahead of the game's audio: its 44.1 kHz frames go into a
//! ring the game's `cart_render` takes from. The panel's keys, encoders and MASTER reach it through a queue, in
//! order; its screen and LEDs come back about 30 times a second. What the firmware writes to its flash is saved
//! as the sectors that differ from the package's.
//!
//! Before `cart_boot`, `cart_package` names the package to run.

use fm1_soc::{machine, Action};
use std::collections::VecDeque;
use std::ffi::{c_char, CStr};
use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};
use std::sync::{mpsc, Mutex, OnceLock};
use std::time::{Duration, Instant};

const RATE: i32 = 44_100;
const LEAD: usize = 3_072;          // frames kept ready ahead of the game (~70 ms)
const W: usize = 240;
const KEY_MIN_MS: u64 = 60;         // a key stays down (or up) at least this long on the machine's clock

enum Cmd { Key(u8, bool), Vel(u8), Enc(u8, i32), Pot(u16), Save(String, mpsc::Sender<()>), Quit }

struct State {
    tx: Mutex<Option<mpsc::Sender<Cmd>>>,
    ring: Mutex<VecDeque<i16>>,
    screen: Mutex<Vec<u16>>,
    shown: Mutex<Vec<u16>>,
    leds: Mutex<[f32; 41]>,
    halt: Mutex<Option<String>>,
    speed: AtomicU32,   // f32 bits: emulated time over the time spent, the last second
    running: AtomicBool,
    pkg: Mutex<Option<Vec<u8>>>,
    thread: Mutex<Option<std::thread::JoinHandle<()>>>,
    btns: AtomicU32,
    keys: AtomicU32,
    jit: AtomicU32,   // 0 not known yet, 1 compiling, 2 interpreted (the system refused the code memory)
}

fn st() -> &'static State {
    static S: OnceLock<State> = OnceLock::new();
    S.get_or_init(|| State {
        tx: Mutex::new(None), ring: Mutex::new(VecDeque::with_capacity(LEAD * 4)), screen: Mutex::new(vec![0; W * W]),
        shown: Mutex::new(vec![0; W * W]), leds: Mutex::new([0.0; 41]), halt: Mutex::new(None),
        speed: AtomicU32::new(0), running: AtomicBool::new(false), pkg: Mutex::new(None), thread: Mutex::new(None),
        btns: AtomicU32::new(0), keys: AtomicU32::new(0), jit: AtomicU32::new(0),
    })
}

fn send(c: Cmd) {
    if let Some(tx) = st().tx.lock().unwrap().as_ref() {
        let _ = tx.send(c);
    }
}

fn caught<T>(f: impl FnOnce() -> Result<T, String> + std::panic::UnwindSafe) -> Result<T, String> {
    std::panic::catch_unwind(f).unwrap_or_else(|p| {
        let said = p.downcast_ref::<&str>().map(|s| s.to_string()).or_else(|| p.downcast_ref::<String>().cloned());
        Err(format!("the emulator failed ({})", said.as_deref().unwrap_or("a panic")))
    })
}

// ---- the save file: "FWSV", then each changed sector: its offset, its 4096 bytes
fn read_save(path: &str) -> Vec<(u32, Vec<u8>)> {
    let Ok(b) = std::fs::read(path) else { return vec![] };
    if b.len() < 4 || &b[..4] != b"FWSV" { return vec![]; }
    let mut v = vec![];
    let mut i = 4;
    while i + 4 + machine::SECTOR <= b.len() {
        let at = u32::from_le_bytes([b[i], b[i + 1], b[i + 2], b[i + 3]]);
        v.push((at, b[i + 4..i + 4 + machine::SECTOR].to_vec()));
        i += 4 + machine::SECTOR;
    }
    v
}
fn write_save(path: &str, sectors: &[(u32, Vec<u8>)]) {
    let mut b = b"FWSV".to_vec();
    for (at, d) in sectors { b.extend_from_slice(&at.to_le_bytes()); b.extend_from_slice(d); }
    let tmp = format!("{path}.tmp");
    if std::fs::write(&tmp, &b).is_ok() { let _ = std::fs::rename(&tmp, path); }
}

struct Machine { m: machine::Machine, key_free: [u64; 64], key_last: [bool; 64] }

impl Machine {
    fn boot(pkg: &[u8], sectors: &[(u32, Vec<u8>)]) -> Result<Machine, String> {
        caught(std::panic::AssertUnwindSafe(|| {
            let stock = fm1_soc::stock_from_package(pkg, None)?;
            let james = stock.xip.windows(7).any(|w| w.eq_ignore_ascii_case(b"jamesos"));
            let opts = machine::Options { mhz: std::env::var("FM1_MHZ").ok().and_then(|v| v.parse().ok()).unwrap_or(240), jit: std::env::var_os("FM1_NO_JIT").is_none(), lcd_timed: false, sfc: false, ..Default::default() };
            let mut m = machine::Machine::from_stock(stock, &opts);
            if james { m.soc.boot_clock_396(); }
            let s: Vec<(u32, &[u8])> = sectors.iter().map(|(a, d)| (*a, &d[..])).collect();
            if m.restore_sectors(&s).is_err() { /* (a save of another build: start clean) */ }
            Ok(Machine { m, key_free: [0; 64], key_last: [false; 64] })
        }))
    }
    // a key held at least KEY_MIN_MS on the machine's clock, so a quick tap still reaches the firmware's polling
    fn key(&mut self, id: u8, down: bool) {
        let p = &mut self.m.soc.periph;
        let (i, now, hold) = (id as usize, p.cycles, p.cycle_of_ms(KEY_MIN_MS));
        if i >= 64 || down == self.key_last[i] { return; }
        let at = self.key_free[i].max(now);
        self.key_last[i] = down;
        self.key_free[i] = at + hold;
        if at > now { p.schedule(at, Action::Key { id, down }); } else { p.apply(&Action::Key { id, down }); }
    }
}

/// This thread onto the fastest core (the one with the highest top clock): on a Quest 2 the emulator runs half as
/// fast again there as wherever the scheduler puts it.
#[cfg(target_os = "android")]
fn to_fastest_core() {
    extern "C" { fn sched_setaffinity(pid: i32, size: usize, mask: *const u64) -> i32; }
    let mut best = (0u64, -1i32);
    for c in 0..16 {
        let f = std::fs::read_to_string(format!("/sys/devices/system/cpu/cpu{c}/cpufreq/cpuinfo_max_freq"));
        if let Some(f) = f.ok().and_then(|v| v.trim().parse::<u64>().ok()) { if f > best.0 { best = (f, c); } }
    }
    if best.1 >= 0 {
        let mask: u64 = 1 << best.1;
        unsafe { sched_setaffinity(0, 8, &mask); }
    }
}
#[cfg(not(target_os = "android"))]
fn to_fastest_core() {}

fn run_thread(pkg: Vec<u8>, save: String, rx: mpsc::Receiver<Cmd>) {
    to_fastest_core();
    let s = st();
    let sectors = read_save(&save);
    let mut m = match Machine::boot(&pkg, &sectors) {
        Ok(m) => m,
        Err(e) => { *s.halt.lock().unwrap() = Some(format!("did not start: {e}")); return; }
    };
    let mut halted = false;
    let (mut last_view, mut speed_t, mut busy, mut speed_ms) = (Instant::now(), Instant::now(), Duration::ZERO, 0u64);
    let mut last_save = Instant::now();
    let mut saved = sectors;
    loop {
        while let Ok(c) = rx.try_recv() {
            match c {
                Cmd::Quit => {
                    let now = m.m.changed_sectors();
                    if now != saved { write_save(&save, &now); }
                    return;
                }
                Cmd::Save(p, done) => { write_save(&p, &m.m.changed_sectors()); let _ = done.send(()); }
                Cmd::Key(id, down) => m.key(id, down),
                Cmd::Vel(v) => m.m.soc.periph.apply(&Action::KeyVel { vel: v.clamp(1, 127) }),
                Cmd::Enc(e, n) => m.m.soc.periph.apply(&Action::Enc { enc: e, clicks: n }),
                Cmd::Pot(v) => m.m.soc.periph.apply(&Action::Adc { ch: 4, value: v.min(1023) }),
            }
        }
        let fill = s.ring.lock().unwrap().len() / 2;
        if halted || fill >= LEAD {
            std::thread::sleep(Duration::from_micros(if halted { 5000 } else { 700 }));
        } else {
            let t0 = Instant::now();
            let ran = caught(std::panic::AssertUnwindSafe(|| m.m.run(20_000)));
            busy += t0.elapsed();
            if let Err(e) = ran {
                *s.halt.lock().unwrap() = Some(format!("stopped: {e}"));
                halted = true;
            }
            let a = std::mem::take(&mut m.m.soc.periph.audio);
            let mut r = s.ring.lock().unwrap();
            r.extend(a.iter().copied());
            let cap = LEAD * 2 * 3;
            while r.len() > cap { r.pop_front(); }
        }
        if last_view.elapsed() >= Duration::from_millis(30) {
            last_view = Instant::now();
            s.screen.lock().unwrap().copy_from_slice(&m.m.soc.lcd.fb);
            *s.leds.lock().unwrap() = m.m.soc.periph.led_shown();
            s.jit.store(if m.m.cpu.jit_on { 1 } else { 2 }, Ordering::Relaxed);
            if speed_t.elapsed() >= Duration::from_secs(1) {
                let ms = m.m.soc.periph.ms();
                if speed_ms > 0 && busy > Duration::ZERO {
                    let sp = ms.saturating_sub(speed_ms) as f32 / busy.as_secs_f32() / 1000.0;
                    s.speed.store(sp.to_bits(), Ordering::Relaxed);
                }
                (speed_t, speed_ms, busy) = (Instant::now(), ms.max(1), Duration::ZERO);
            }
        }
        if last_save.elapsed() >= Duration::from_secs(5) {   // (what the firmware saved, kept as it goes)
            last_save = Instant::now();
            if !m.m.soc.flash.busy() {
                let now = m.m.changed_sectors();
                if now != saved { write_save(&save, &now); saved = now; }
            }
        }
    }
}

fn cstr(p: *const c_char) -> Option<String> {
    if p.is_null() { return None; }
    unsafe { CStr::from_ptr(p) }.to_str().ok().map(|s| s.to_owned())
}

/// The package (.fwsc) the next `cart_boot` runs: 0 if it was read.
#[no_mangle]
pub extern "C" fn cart_package(path: *const c_char) -> i32 {
    let Some(p) = cstr(path) else { return -1 };
    match std::fs::read(&p) {
        Ok(b) => { *st().pkg.lock().unwrap() = Some(b); 0 }
        Err(_) => -1,
    }
}
#[no_mangle]
pub extern "C" fn cart_rate() -> i32 { RATE }
#[no_mangle]
pub extern "C" fn cart_boot(save: *const c_char) {
    let s = st();
    cart_halt_machine();
    let Some(pkg) = s.pkg.lock().unwrap().clone() else { *s.halt.lock().unwrap() = Some("no package".into()); return };
    let save = cstr(save).unwrap_or_default();
    *s.halt.lock().unwrap() = None;
    s.ring.lock().unwrap().clear();
    s.speed.store(0, Ordering::Relaxed);
    s.btns.store(0, Ordering::Relaxed);
    s.keys.store(0, Ordering::Relaxed);
    let (tx, rx) = mpsc::channel();
    *s.tx.lock().unwrap() = Some(tx);
    s.running.store(true, Ordering::Relaxed);
    let h = std::thread::Builder::new().name("fm1-emu".into()).stack_size(8 << 20)
        .spawn(move || run_thread(pkg, save, rx)).ok();
    *s.thread.lock().unwrap() = h;
}
/// Stop the machine (its flash saved to the file it booted with).
#[no_mangle]
pub extern "C" fn cart_halt_machine() {
    let s = st();
    if let Some(tx) = s.tx.lock().unwrap().take() { let _ = tx.send(Cmd::Quit); }
    if let Some(h) = s.thread.lock().unwrap().take() { let _ = h.join(); }
    s.running.store(false, Ordering::Relaxed);
}
#[no_mangle]
pub extern "C" fn cart_save(path: *const c_char) {
    let Some(p) = cstr(path) else { return };
    let (tx, rx) = mpsc::channel();
    send(Cmd::Save(p, tx));
    let _ = rx.recv_timeout(Duration::from_millis(500));
}
#[no_mangle]
pub extern "C" fn cart_render(out: *mut i16, frames: i32) {
    if out.is_null() || frames <= 0 { return; }
    let out = unsafe { std::slice::from_raw_parts_mut(out, frames as usize * 2) };
    let mut r = st().ring.lock().unwrap();
    let n = out.len().min(r.len());
    for (o, v) in out.iter_mut().zip(r.drain(..n)) { *o = v; }
    for o in out[n..].iter_mut() { *o = 0; }   // (the machine fell behind: a gap)
}
// buttons by the FM-1's labels (cart_api.h: FX .. REC = bits 0..11, OCT- 12, OCT+ 13) to the matrix's ids
fn btn_id(bit: u32) -> u8 { if bit < 12 { bit as u8 + 2 } else { bit as u8 - 12 } }
#[no_mangle]
pub extern "C" fn cart_buttons(labels: u32) {
    let old = st().btns.swap(labels, Ordering::Relaxed);
    for b in 0..14 { if (old ^ labels) >> b & 1 != 0 { send(Cmd::Key(btn_id(b), labels >> b & 1 != 0)); } }
}
#[no_mangle]
pub extern "C" fn cart_key_vel(_key: i32, vel: i32) { send(Cmd::Vel(vel.clamp(1, 127) as u8)); }
#[no_mangle]
pub extern "C" fn cart_keys(mask: u32) {
    let old = st().keys.swap(mask, Ordering::Relaxed);
    for k in 0..27 { if (old ^ mask) >> k & 1 != 0 { send(Cmd::Key(14 + k as u8, mask >> k & 1 != 0)); } }
}
// encoders by role (0 SELECT, 1 ALGORITHM, 2 PRESETS, 3..6 KNOB 1-4) to the matrix's
#[no_mangle]
pub extern "C" fn cart_enc(role: i32, n: i32) {
    let e = match role { 0 => 0, 1 => 1, 2 => 6, 3..=6 => role as u8 - 1, _ => return };
    send(Cmd::Enc(e, n));
}
#[no_mangle]
pub extern "C" fn cart_master(v: u32) { send(Cmd::Pot(v.min(1023) as u16)); }
#[no_mangle]
pub extern "C" fn cart_screen() -> *const u16 {
    let s = st();
    let src = s.screen.lock().unwrap();
    let mut dst = s.shown.lock().unwrap();
    for (d, v) in dst.iter_mut().zip(src.iter()) { *d = v.swap_bytes(); }   // (the panel's order: high byte first)
    dst.as_ptr()
}
fn leds() -> [f32; 41] { *st().leds.lock().unwrap() }
#[no_mangle]
pub extern "C" fn cart_lit_buttons() -> u32 {
    let l = leds();
    let mut b = 0;
    for bit in 0..14 { if l[btn_id(bit) as usize] > 0.35 { b |= 1 << bit; } }
    if l[12] > 0.35 { b |= 1 << 14; }   // (PLAY's LED is green)
    b
}
#[no_mangle]
pub extern "C" fn cart_dim_buttons() -> u32 {
    let l = leds();
    let mut b = 0;
    for bit in 0..14 { let v = l[btn_id(bit) as usize]; if v > 0.02 && v <= 0.35 { b |= 1 << bit; } }
    b
}
#[no_mangle]
pub extern "C" fn cart_lit_keys() -> u32 {
    let l = leds();
    (0..27).filter(|&k| l[14 + k] > 0.35).fold(0, |a, k| a | 1 << k)
}
#[no_mangle]
pub extern "C" fn cart_dim_keys() -> u32 {
    let l = leds();
    (0..27).filter(|&k| l[14 + k] > 0.02 && l[14 + k] <= 0.35).fold(0, |a, k| a | 1 << k)
}
/// How fast the machine could run (emulated time over the time it took, the last second; 0: not yet measured).
#[no_mangle]
pub extern "C" fn cart_speed() -> f32 { f32::from_bits(st().speed.load(Ordering::Relaxed)) }
/// Why the machine stopped (NUL-terminated, into buf), or 0 if it runs.
#[no_mangle]
pub extern "C" fn cart_halted(buf: *mut c_char, n: i32) -> i32 {
    let h = st().halt.lock().unwrap().clone();
    let Some(h) = h else { return 0 };
    if !buf.is_null() && n > 0 {
        let b = h.as_bytes();
        let k = b.len().min(n as usize - 1);
        unsafe { std::ptr::copy_nonoverlapping(b.as_ptr(), buf as *mut u8, k); *buf.add(k) = 0; }
    }
    1
}
/// Whether hot code runs compiled (1), interpreted (2), or not known yet (0).
#[no_mangle]
pub extern "C" fn cart_jit() -> i32 { st().jit.load(Ordering::Relaxed) as i32 }
