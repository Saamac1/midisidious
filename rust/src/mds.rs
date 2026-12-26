//! Soitin: äänet, rummut, arpeggio, MIDI-tapahtumat, master-kaiku ja kappaleen soitto
//! (midisidious.c: alloc_voice … mds_render). Siirretty C-versiosta e30f60a.
//!
//! Rakenne ja nimet seuraavat C-koodia funktio funktiolta, jotta C:n muutokset on helppo
//! tuoda tänne. Osoittimet ovat indeksejä: äänet `Mds::v`-listassa, wavetablet siirtyminä
//! taulukkoon ja kanavan soitin kopiona (`Mds::inst`).

use crate::inst::{Instrument, Song, ev, filter as mf, kit as mk, wave as mw};
use crate::math::*;
use crate::phys::{self, MODES, STRING_LEN};
use crate::wavetable::{self, WT_F0, WT_LEVELS, WT_N, WT_TABLES, Wavetables};
use std::sync::Arc;

/// Samanaikaiset äänet oletuksena (C: MDS_VOICES).
pub const VOICES: usize = 40;
/// Samanaikaiset kielet enintään (C: MDS_STRINGS), 8 kt kukin.
pub const STRINGS: usize = 32;
const ARP_NOTES: usize = 8;
const REVERB_MAX_RATE: i32 = 48000;
const RV_SIZE: usize = 27800;
const DRUM_GAIN: f32 = 4.0;

const W_SINE: u8 = 0;
const W_TRI: u8 = 1;
const W_SQUARE: u8 = 2;
const W_SAW: u8 = 3;
const W_NOISE: u8 = 4;
const W_TABLE: u8 = 5;
const W_MODAL: u8 = 6;
const W_STRING: u8 = 7;

const RETRIG_FADE: f32 = 0.005;
/// Hiljennetyn kanavan nousu kuuluviin (s): ei naksahda, mutta isku kuuluu heti.
const HEARD_RISE: f32 = 0.008;
pub(crate) const FILTER_STEP: u32 = 32;

#[derive(Clone, Copy, Default, Debug)]
pub(crate) struct Voice {
    pub(crate) active: u8,
    /// paljonko puuttuu täydestä tasosta (`set_heard`): 1 = hiljaa
    hush: f32,
    wave: u8,
    filtered: u8,
    pub(crate) perc: u8,
    pub(crate) gate: u8,
    held: u8,
    pub(crate) note: u8,
    pub(crate) ch: u8,
    f0: f32,
    f1: f32,
    fdur: f32,
    pub(crate) fbase: f32,
    lfo_rate: f32,
    lfo_depth: f32,
    ph: f32,
    pw: f32,
    pwm: f32,
    pwm_rate: f32,
    flt: Biquad,
    ph2: f32,
    det: f32,
    peak: f32,
    pub(crate) attack: f32,
    decay: f32,
    pub(crate) sustain: f32,
    release: f32,
    vel: f32,
    pub(crate) env: f32,
    k_dec: f32,
    k_rel: f32,
    pub(crate) stage: u8,
    ftype: u8,
    fc_base: f32,
    fc_env: f32,
    fc_dec: f32,
    q: f32,
    pm: f32,
    pm2: f32,
    pr: f32,
    psub: f32,
    sub: f32,
    drive: f32,
    dnorm: f32,
    ring: f32,
    sync: f32,
    sync_env: f32,
    sync_dec: f32,
    sync_r: f32,
    gl_oct: f32,
    glide: f32,
    transpose: i8,
    arp: u8,
    arp_note: u8,
    arp_rate: f32,
    trem: f32,
    trem_rate: f32,
    ring_mix: f32,
    comp: u8,
    framed: u8,
    fedge: u8,
    frames: u32,
    tq: f32,
    fm: u8,
    pfm: f32,
    fm_y1: f32,
    fm_y2: f32,
    fm_hz: f32,
    fm_ratio: f32,
    fm_base: f32,
    fm_envi: f32,
    fm_dec: f32,
    fm_fb: f32,
    fm_imax: f32,
    fm_i: f32,
    fc_expr: f32,
    vib_delay: f32,
    vib_tone: f32,
    lfo_ph: f32,
    p0: f32,
    pk_key: f32,
    pk_l2: f32,
    sw_f0: f32,
    sw_f1: f32,
    sw_l2: f32,
    wta: u32,
    wtb: u32,
    wtc: u32,
    wtd: u32,
    wga: f32,
    wgb: f32,
    wgc: f32,
    wgd: f32,
    wt_lf: f32,
    wt_m: f32,
    wt_sweep: u8,
    mod_rate: f32,
    mod_ph: f32,
    mod_a: f32,
    mod_b: f32,
    mod_val: f32,
    mod_morph: f32,
    mod_flt: f32,
    mod_shape: u8,
    mod_k: i32,
    noise: f32,
    wt_morph: f32,
    wt_menv: f32,
    wt_mdec: f32,
    wt1: u8,
    wt2: u8,
    retired: u8,
    scoop_oct: f32,
    scoop_t: f32,
    dr_cents: f32,
    dr_rate: f32,
    dr_a: f32,
    dr_b: f32,
    dr_mul: f32,
    dr_k: i32,
    // modaalisynteesi ja kielen koppa: y = c1·y1 + c2·y2 + g·heräte
    pub(crate) nmode: u8,
    pub(crate) material: u8,
    pub(crate) md_c1: [f32; MODES],
    pub(crate) md_c2: [f32; MODES],
    pub(crate) md_g: [f32; MODES],
    pub(crate) md_y1: [f32; MODES],
    pub(crate) md_y2: [f32; MODES],
    pub(crate) md_amp: [f32; MODES],
    pub(crate) md_tune: [f32; MODES],
    pub(crate) md_f: f32,
    pub(crate) md_t60: f32,
    pub(crate) ex_n: u32,
    pub(crate) ex_len: u32,
    pub(crate) ex_next: u32,
    pub(crate) ex_amp: f32,
    pub(crate) ex_noise: f32,
    pub(crate) nz: f32,
    pub(crate) creak: f32,
    pub(crate) creak_var: f32,
    pub(crate) creak_a: f32,
    pub(crate) creak_b: f32,
    /// kielen viivelinja 1.., 0 = ei linjaa
    line: u8,
    pub(crate) ks_pos: u32,
    pub(crate) ks_len: u32,
    pub(crate) ks_g: f32,
    pub(crate) ks_s: f32,
    pub(crate) ks_c: f32,
    pub(crate) ks_x1: f32,
    pub(crate) ks_ax: f32,
    pub(crate) ks_ay: f32,
    pub(crate) ks_damp: f32,
    pub(crate) ks_body: f32,
    pub(crate) ks_stiff: f32,
    pub(crate) ks_d: f32,
    pub(crate) ks_dx: [f32; 4],
    pub(crate) ks_dy: [f32; 4],
    pub(crate) gl: f32,
    pub(crate) gr: f32,
    pub(crate) n: u32,
    pub(crate) len: u32,
    rel_n: u32,
}

/// Master-kaiku (Freeverb).
struct Reverb {
    buf: Vec<f32>,
    off: [u32; 24],
    len: [u32; 24],
    pos: [u32; 24],
    filt: [f32; 16],
    fb: f32,
    damp: f32,
    wet: f32,
    hp: Biquad,
    silent: u32,
    on: u8,
}

/// MIDI-soitin (C: `Mds`). Ei säieturvallinen: yksi omistaja kerrallaan.
pub struct Mds {
    rate: i32,
    inv_rate: f32,
    rng: u32,
    pub(crate) v: Vec<Voice>,
    song: Option<Arc<Song>>,
    ev: usize,
    pos: u64,
    gain: f32,
    fade_step: f32,
    vol: [f32; 16],
    expr: [f32; 16],
    pan: [f32; 16],
    bend: [f32; 16],
    /// kanavan viritys tehosteille (`tune`), 1 = ei siirtoa
    tune: [f32; 16],
    /// kanavan uudet nuotit alkavat hiljaa (`set_heard`)
    muted: [bool; 16],
    /// ohjainten päälle (`set_vary`): ilmaisun ja kaikulähetyksen kerroin ja vireen suhde
    vary: [[f32; 3]; 16],
    pedal: [u8; 16],
    last_f: [f32; 16],
    arp_n: [u8; 16],
    arp_note: [[u8; ARP_NOTES]; 16],
    arp_down: [[u8; ARP_NOTES]; 16],
    shelf: [Biquad; 2],
    inst: [Instrument; 16],
    dvel: f32,
    dpan: f32,
    dnote: u8,
    dcomp: u8,
    rvcc: [f32; 16],
    rv: Reverb,
    /// kielten viivelinjat, STRING_LEN kukin
    lines: Vec<f32>,
    frame_len: f32,
    frame_acc: f32,
    wt: Arc<Wavetables>,
    looping: Option<u32>,
    /// Ulkoinen ääni jatkuu vielä (`hold`).
    held: bool,
    /// nuotteja ilman kappaletta (`note_on`)
    free: bool,
}

// ---- apufunktiot ----------------------------------------------------------------------
#[inline]
pub(crate) fn rnd(rng: &mut u32) -> f32 {
    let mut x = *rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *rng = x;
    (x >> 8) as f32 / 16777216.0
}

/// kerroin, jolla taso putoaa ENV_FLOOR:iin sec sekunnissa (0 = heti)
pub(crate) fn exp_coef(sec: f32, rate: i32) -> f32 {
    if sec > 0.0 {
        (ENV_FLOOR.ln() / (sec * rate as f32)).exp()
    } else {
        0.0
    }
}

/// isku: lineaarisesti ylös, eksponentiaalisesti alas
/// Rumpusettien jazz, brush ja pop taulukko: yksi rivi = yksi rummun osa (C: `KIT_PART`).
const KJ: u8 = 1;
const KB: u8 = 2;
const KP: u8 = 4;

struct KitPart {
    kits: u8,
    note: i32,
    wave: u8,
    ftype: u8,
    att: f32,
    dur: f32,
    vol: f32,
    hard: f32,
    f0: f32,
    f1: f32,
    fdur: f32,
    q: f32,
    bright: f32,
}

const fn kl(kits: u8, note: i32, wave: u8, ftype: u8, p: [f32; 9]) -> KitPart {
    KitPart {
        kits,
        note,
        wave,
        ftype,
        att: p[0],
        dur: p[1],
        vol: p[2],
        hard: p[3],
        f0: p[4],
        f1: p[5],
        fdur: p[6],
        q: p[7],
        bright: p[8],
    }
}

#[rustfmt::skip]
static KIT_PART: [KitPart; 116] = [
/*KIT*/
    // jazzbasso: pieni ja viritetty, soi, huopanuija
    kl(KJ | KB, 36, W_SINE, F_NONE, [0.002, 0.6, 0.992, 0.0, 105.0, 62.0, 0.07, 0.0, 0.0]),
    kl(KJ | KB, 36, W_SINE, F_NONE, [0.002, 0.22, 0.352, 0.5, 190.0, 125.0, 0.05, 0.0, 0.0]),
    kl(KJ | KB, 36, W_NOISE, F_LOW, [0.002, 0.035, 0.72, 0.6, 650.0, 0.0, 0.0, 0.7, 0.8]),
    // popbasso: tiukka, vaimennettu, naksahdus
    kl(KP, 36, W_SINE, F_NONE, [0.002, 0.34, 1.176, 0.0, 150.0, 50.0, 0.07, 0.0, 0.0]),
    kl(KP, 36, W_TRI, F_NONE, [0.002, 0.05, 0.616, 0.4, 420.0, 90.0, 0.02, 0.0, 0.0]),
    kl(KP, 36, W_NOISE, F_BAND, [0.002, 0.018, 1.008, 0.7, 3600.0, 0.0, 0.0, 1.0, 0.4]),
    // jazzvirveli: korkea vire, matto sihisee
    kl(KJ, 38, W_SINE, F_NONE, [0.002, 0.24, 0.34, 0.0, 228.0, 205.0, 0.03, 0.0, 0.0]),
    kl(KJ, 38, W_SINE, F_NONE, [0.002, 0.15, 0.2, 0.5, 392.0, 372.0, 0.03, 0.0, 0.0]),
    kl(KJ, 38, W_NOISE, F_BAND, [0.002, 0.26, 0.55, 0.3, 4200.0, 0.0, 0.0, 0.8, 0.5]),
    kl(KJ, 38, W_NOISE, F_HIGH, [0.002, 0.17, 0.24, 0.5, 7000.0, 0.0, 0.0, 0.7, 0.0]),
    // popvirveli: syvä runko, terävä isku, lyhyt huone
    kl(KP, 38, W_SINE, F_NONE, [0.002, 0.22, 0.55, 0.0, 205.0, 172.0, 0.04, 0.0, 0.0]),
    kl(KP, 38, W_SINE, F_NONE, [0.002, 0.12, 0.25, 0.5, 335.0, 310.0, 0.03, 0.0, 0.0]),
    kl(KP, 38, W_NOISE, F_HIGH, [0.002, 0.24, 0.42, 0.2, 2200.0, 0.0, 0.0, 0.7, 0.4]),
    kl(KP, 38, W_NOISE, F_BAND, [0.012, 0.42, 0.32, 0.0, 1700.0, 0.0, 0.0, 0.7, 0.0]),
    kl(KP, 38, W_NOISE, F_BAND, [0.002, 0.02, 0.7, 0.7, 3200.0, 0.0, 0.0, 0.9, 0.0]),
    // kanttilyönti: kehä soi
    kl(KJ, 40, W_SINE, F_NONE, [0.002, 0.2, 0.27, 0.0, 250.0, 225.0, 0.03, 0.0, 0.0]),
    kl(KJ, 40, W_SINE, F_NONE, [0.002, 0.13, 0.306, 0.4, 520.0, 500.0, 0.02, 0.0, 0.0]),
    kl(KJ, 40, W_SINE, F_NONE, [0.002, 0.05, 0.18, 0.6, 1480.0, 1440.0, 0.01, 0.0, 0.0]),
    kl(KJ, 40, W_NOISE, F_BAND, [0.002, 0.28, 0.54, 0.0, 4600.0, 0.0, 0.0, 0.8, 0.5]),
    // kanttilyönti
    kl(KP, 40, W_SINE, F_NONE, [0.002, 0.18, 0.45, 0.0, 235.0, 205.0, 0.03, 0.0, 0.0]),
    kl(KP, 40, W_SINE, F_NONE, [0.002, 0.12, 0.35, 0.4, 560.0, 530.0, 0.02, 0.0, 0.0]),
    kl(KP, 40, W_NOISE, F_HIGH, [0.002, 0.22, 0.5, 0.0, 2800.0, 0.0, 0.0, 0.7, 0.4]),
    kl(KP, 40, W_NOISE, F_BAND, [0.012, 0.4, 0.3, 0.0, 1900.0, 0.0, 0.0, 0.7, 0.0]),
    // vispilän napautus: pehmeä aluke, vähän runkoa
    kl(KB, 38, W_NOISE, F_BAND, [0.005, 0.13, 0.8, 0.3, 2600.0, 0.0, 0.0, 0.6, 0.7]),
    kl(KB, 38, W_NOISE, F_HIGH, [0.004, 0.09, 0.22, 0.5, 6500.0, 0.0, 0.0, 0.7, 0.0]),
    kl(KB, 38, W_SINE, F_NONE, [0.002, 0.12, 0.13, 0.6, 225.0, 205.0, 0.03, 0.0, 0.0]),
    // vispilän läimäys
    kl(KB, 39, W_NOISE, F_BAND, [0.003, 0.2, 0.95, 0.2, 2300.0, 0.0, 0.0, 0.6, 0.7]),
    kl(KB, 39, W_NOISE, F_HIGH, [0.002, 0.15, 0.35, 0.4, 6000.0, 0.0, 0.0, 0.7, 0.0]),
    kl(KB, 39, W_SINE, F_NONE, [0.002, 0.18, 0.24, 0.5, 222.0, 200.0, 0.03, 0.0, 0.0]),
    // vispilän pyöräytys: kohina nousee ja laskee
    kl(KB, 40, W_NOISE, F_BAND, [0.13, 0.7, 0.275, 0.0, 2900.0, 0.0, 0.0, 0.6, 0.4]),
    kl(KB, 40, W_NOISE, F_HIGH, [0.17, 0.55, 0.066, 0.0, 6500.0, 0.0, 0.0, 0.7, 0.0]),
    // kehälyönti: puu
    kl(KJ | KB | KP, 37, W_SINE, F_NONE, [0.002, 0.05, 0.32, 0.3, 1720.0, 1680.0, 0.01, 0.0, 0.0]),
    kl(KJ | KB | KP, 37, W_SINE, F_NONE, [0.002, 0.08, 0.28, 0.0, 840.0, 820.0, 0.01, 0.0, 0.0]),
    kl(KJ | KB | KP, 37, W_NOISE, F_BAND, [0.002, 0.03, 0.48, 0.5, 2600.0, 0.0, 0.0, 1.2, 0.0]),
    // taputus: kaksi kämmenparia
    kl(KJ | KP, 39, W_NOISE, F_BAND, [0.002, 0.2, 0.95, 0.0, 1250.0, 0.0, 0.0, 1.3, 0.0]),
    kl(KJ | KP, 39, W_NOISE, F_BAND, [0.014, 0.16, 0.8, 0.0, 1900.0, 0.0, 0.0, 1.4, 0.0]),
    kl(KJ | KP, 39, W_NOISE, F_HIGH, [0.002, 0.05, 0.2, 0.0, 3500.0, 0.0, 0.0, 0.7, 0.0]),
    // hi-hat kiinni
    kl(KJ | KB, 42, W_NOISE, F_HIGH, [0.002, 0.07, 0.34, 0.2, 7600.0, 0.0, 0.0, 0.7, 0.3]),
    kl(KJ | KB, 42, W_NOISE, F_BAND, [0.002, 0.05, 0.5, 0.4, 5200.0, 0.0, 0.0, 3.0, 0.0]),
    kl(KP, 42, W_NOISE, F_HIGH, [0.002, 0.06, 0.42, 0.2, 8200.0, 0.0, 0.0, 0.7, 0.3]),
    kl(KP, 42, W_NOISE, F_BAND, [0.002, 0.045, 0.6, 0.4, 6300.0, 0.0, 0.0, 4.0, 0.0]),
    // hi-hat jalalla: tsik
    kl(KJ | KB | KP, 44, W_NOISE, F_BAND, [0.002, 0.075, 0.8, 0.0, 3900.0, 0.0, 0.0, 1.6, 0.0]),
    kl(KJ | KB | KP, 44, W_NOISE, F_HIGH, [0.002, 0.055, 0.28, 0.0, 7800.0, 0.0, 0.0, 0.7, 0.0]),
    // hi-hat auki: kiinni lyönti tai jalka katkaisee
    kl(KJ | KB | KP, 46, W_NOISE, F_HIGH, [0.002, 0.75, 0.3, 0.0, 7200.0, 0.0, 0.0, 0.7, 0.3]),
    kl(KJ | KB | KP, 46, W_NOISE, F_BAND, [0.002, 0.6, 0.4, 0.0, 5200.0, 0.0, 0.0, 4.0, 0.0]),
    kl(KJ | KB | KP, 46, W_NOISE, F_BAND, [0.002, 0.45, 0.35, 0.0, 8300.0, 0.0, 0.0, 5.0, 0.0]),
    // ride: kapulan piste, metallin osasävelet, hiljainen matto
    kl(KJ | KP, 51, W_SINE, F_NONE, [0.002, 1.1, 0.062, 0.3, 2470.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KP, 51, W_SINE, F_NONE, [0.002, 0.8, 0.069, 0.4, 3610.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KP, 51, W_SINE, F_NONE, [0.002, 0.5, 0.062, 0.5, 5230.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KP, 51, W_NOISE, F_HIGH, [0.002, 0.045, 0.5, 0.5, 6000.0, 0.0, 0.0, 0.7, 0.4]),
    kl(KJ | KP, 51, W_NOISE, F_HIGH, [0.002, 1.5, 0.144, 0.0, 6800.0, 0.0, 0.0, 0.7, 0.4]),
    kl(KJ | KP, 51, W_NOISE, F_BAND, [0.002, 2.0, 0.2, 0.3, 4100.0, 0.0, 0.0, 4.0, 0.0]),
    // ride vispilällä: matto edellä
    kl(KB, 51, W_SINE, F_NONE, [0.002, 0.7, 0.033, 0.3, 2470.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KB, 51, W_NOISE, F_BAND, [0.004, 0.07, 0.65, 0.4, 4800.0, 0.0, 0.0, 0.7, 0.0]),
    kl(KB, 51, W_NOISE, F_HIGH, [0.002, 1.2, 0.169, 0.0, 6200.0, 0.0, 0.0, 0.7, 0.4]),
    kl(KB, 51, W_NOISE, F_BAND, [0.002, 1.6, 0.169, 0.0, 3900.0, 0.0, 0.0, 4.0, 0.0]),
    // toinen ride: tummempi, niitit
    kl(KJ, 59, W_SINE, F_NONE, [0.002, 1.4, 0.072, 0.3, 2090.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ, 59, W_SINE, F_NONE, [0.002, 0.9, 0.066, 0.4, 3170.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ, 59, W_NOISE, F_HIGH, [0.002, 0.04, 0.42, 0.5, 5200.0, 0.0, 0.0, 0.7, 0.0]),
    kl(KJ, 59, W_NOISE, F_HIGH, [0.002, 2.8, 0.18, 0.0, 7600.0, 0.0, 0.0, 0.7, 0.0]),
    kl(KJ, 59, W_NOISE, F_BAND, [0.002, 2.2, 0.24, 0.0, 3500.0, 0.0, 0.0, 4.0, 0.0]),
    // riden kupu
    kl(KJ | KB | KP, 53, W_SINE, F_NONE, [0.002, 1.6, 0.094, 0.0, 1180.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KB | KP, 53, W_SINE, F_NONE, [0.002, 1.2, 0.083, 0.2, 1985.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KB | KP, 53, W_SINE, F_NONE, [0.002, 0.9, 0.055, 0.3, 3140.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KB | KP, 53, W_NOISE, F_HIGH, [0.002, 1.0, 0.05, 0.0, 6500.0, 0.0, 0.0, 0.7, 0.0]),
    // symbaali: ohut, tumma
    kl(KJ | KB, 49, W_NOISE, F_HIGH, [0.002, 2.4, 0.3, 0.0, 4300.0, 0.0, 0.0, 0.7, 0.4]),
    kl(KJ | KB, 49, W_NOISE, F_BAND, [0.002, 2.0, 0.42, 0.0, 2700.0, 0.0, 0.0, 3.0, 0.0]),
    kl(KJ | KB, 49, W_NOISE, F_BAND, [0.002, 1.4, 0.38, 0.0, 4900.0, 0.0, 0.0, 4.0, 0.0]),
    kl(KJ | KB, 49, W_NOISE, F_BAND, [0.002, 0.12, 0.4, 0.6, 1800.0, 0.0, 0.0, 0.8, 0.0]),
    // symbaali: kirkas
    kl(KP, 49, W_NOISE, F_HIGH, [0.002, 2.6, 0.36, 0.0, 5200.0, 0.0, 0.0, 0.7, 0.4]),
    kl(KP, 49, W_NOISE, F_BAND, [0.002, 2.1, 0.36, 0.0, 3600.0, 0.0, 0.0, 3.0, 0.0]),
    kl(KP, 49, W_NOISE, F_BAND, [0.002, 1.5, 0.4, 0.0, 6400.0, 0.0, 0.0, 4.0, 0.0]),
    kl(KP, 49, W_NOISE, F_BAND, [0.002, 0.1, 0.45, 0.5, 2500.0, 0.0, 0.0, 0.8, 0.0]),
    // china: räikeä
    kl(KJ | KB | KP, 52, W_NOISE, F_HIGH, [0.002, 1.5, 0.256, 0.0, 3600.0, 0.0, 0.0, 0.7, 0.4]),
    kl(KJ | KB | KP, 52, W_NOISE, F_BAND, [0.002, 1.1, 0.56, 0.0, 2300.0, 0.0, 0.0, 2.5, 0.0]),
    kl(KJ | KB | KP, 52, W_NOISE, F_BAND, [0.002, 0.8, 0.4, 0.0, 4400.0, 0.0, 0.0, 3.0, 0.0]),
    // splash
    kl(KJ | KB | KP, 55, W_NOISE, F_HIGH, [0.002, 0.7, 0.34, 0.0, 6200.0, 0.0, 0.0, 0.7, 0.3]),
    kl(KJ | KB | KP, 55, W_NOISE, F_BAND, [0.002, 0.55, 0.5, 0.0, 5100.0, 0.0, 0.0, 3.0, 0.0]),
    // jazztomi: avoin, korkea vire
    kl(KJ | KB, 41, W_SINE, F_NONE, [0.002, 0.55, 0.62, 0.0, 108.0, 86.0, 0.1, 0.0, 0.0]),
    kl(KJ | KB, 41, W_SINE, F_NONE, [0.002, 0.25, 0.2, 0.5, 172.0, 150.0, 0.08, 0.0, 0.0]),
    kl(KJ | KB, 41, W_NOISE, F_BAND, [0.002, 0.03, 0.45, 0.6, 1700.0, 0.0, 0.0, 0.8, 0.0]),
    // poptomi: painuva sävel
    kl(KP, 41, W_SINE, F_NONE, [0.002, 0.5, 0.85, 0.0, 96.0, 60.0, 0.14, 0.0, 0.0]),
    kl(KP, 41, W_TRI, F_NONE, [0.002, 0.18, 0.25, 0.4, 165.0, 115.0, 0.08, 0.0, 0.0]),
    kl(KP, 41, W_NOISE, F_BAND, [0.002, 0.03, 0.7, 0.6, 2400.0, 0.0, 0.0, 0.8, 0.0]),
    // tamburiini
    kl(KJ | KB | KP, 54, W_NOISE, F_BAND, [0.002, 0.22, 0.7, 0.0, 7600.0, 0.0, 0.0, 4.0, 0.0]),
    kl(KJ | KB | KP, 54, W_NOISE, F_HIGH, [0.002, 0.16, 0.28, 0.0, 9000.0, 0.0, 0.0, 0.7, 0.0]),
    kl(KJ | KB | KP, 54, W_NOISE, F_BAND, [0.002, 0.05, 0.4, 0.5, 5200.0, 0.0, 0.0, 3.0, 0.0]),
    // lehmänkello
    kl(KJ | KB | KP, 56, W_SINE, F_NONE, [0.002, 0.32, 0.15, 0.0, 587.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KB | KP, 56, W_SINE, F_NONE, [0.002, 0.28, 0.15, 0.0, 845.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KB | KP, 56, W_NOISE, F_BAND, [0.002, 0.03, 0.3, 0.4, 2600.0, 0.0, 0.0, 1.5, 0.0]),
    // bongot
    kl(KJ | KB | KP, 60, W_SINE, F_NONE, [0.002, 0.16, 0.45, 0.0, 430.0, 395.0, 0.03, 0.0, 0.0]),
    kl(KJ | KB | KP, 60, W_SINE, F_NONE, [0.002, 0.08, 0.15, 0.4, 830.0, 790.0, 0.02, 0.0, 0.0]),
    kl(KJ | KB | KP, 60, W_NOISE, F_BAND, [0.002, 0.02, 0.3, 0.5, 2600.0, 0.0, 0.0, 1.0, 0.0]),
    // conga, vaimennettu
    kl(KJ | KB | KP, 62, W_SINE, F_NONE, [0.002, 0.07, 0.5, 0.0, 330.0, 310.0, 0.02, 0.0, 0.0]),
    kl(KJ | KB | KP, 62, W_NOISE, F_BAND, [0.002, 0.04, 0.6, 0.4, 1700.0, 0.0, 0.0, 1.0, 0.0]),
    // congat, avoin
    kl(KJ | KB | KP, 63, W_SINE, F_NONE, [0.002, 0.34, 0.51, 0.0, 262.0, 242.0, 0.04, 0.0, 0.0]),
    kl(KJ | KB | KP, 63, W_SINE, F_NONE, [0.002, 0.14, 0.136, 0.4, 480.0, 460.0, 0.03, 0.0, 0.0]),
    kl(KJ | KB | KP, 63, W_NOISE, F_BAND, [0.002, 0.025, 0.297, 0.5, 1500.0, 0.0, 0.0, 1.0, 0.0]),
    // timbalet
    kl(KJ | KB | KP, 65, W_SINE, F_NONE, [0.002, 0.3, 0.315, 0.0, 340.0, 318.0, 0.03, 0.0, 0.0]),
    kl(KJ | KB | KP, 65, W_SINE, F_NONE, [0.002, 0.25, 0.154, 0.0, 790.0, 770.0, 0.03, 0.0, 0.0]),
    kl(KJ | KB | KP, 65, W_NOISE, F_HIGH, [0.002, 0.05, 0.175, 0.4, 3500.0, 0.0, 0.0, 0.7, 0.0]),
    // agogo
    kl(KJ | KB | KP, 67, W_SINE, F_NONE, [0.002, 0.4, 0.165, 0.0, 900.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KB | KP, 67, W_SINE, F_NONE, [0.002, 0.3, 0.11, 0.0, 1385.0, 0.0, 0.0, 0.0, 0.0]),
    // cabasa
    kl(KJ | KB | KP, 69, W_NOISE, F_HIGH, [0.012, 0.07, 0.4, 0.0, 6500.0, 0.0, 0.0, 0.7, 0.0]),
    // marakassi
    kl(KJ | KB | KP, 70, W_NOISE, F_BAND, [0.008, 0.055, 0.8, 0.0, 6200.0, 0.0, 0.0, 1.5, 0.0]),
    // shaker
    kl(KJ | KB | KP, 82, W_NOISE, F_BAND, [0.018, 0.09, 0.7, 0.0, 7200.0, 0.0, 0.0, 1.3, 0.0]),
    // klaavit
    kl(KJ | KB | KP, 75, W_SINE, F_NONE, [0.002, 0.09, 0.325, 0.0, 2480.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KB | KP, 75, W_SINE, F_NONE, [0.002, 0.05, 0.078, 0.4, 4900.0, 0.0, 0.0, 0.0, 0.0]),
    // puupalikat
    kl(KJ | KB | KP, 76, W_SINE, F_NONE, [0.002, 0.09, 0.35, 0.0, 1080.0, 1050.0, 0.01, 0.0, 0.0]),
    kl(KJ | KB | KP, 76, W_SINE, F_NONE, [0.002, 0.05, 0.14, 0.0, 1890.0, 1850.0, 0.01, 0.0, 0.0]),
    kl(KJ | KB | KP, 76, W_NOISE, F_BAND, [0.002, 0.012, 0.21, 0.0, 3000.0, 0.0, 0.0, 1.0, 0.0]),
    // triangeli, vaimennettu
    kl(KJ | KB | KP, 80, W_SINE, F_NONE, [0.002, 0.14, 0.13, 0.0, 4180.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KB | KP, 80, W_SINE, F_NONE, [0.002, 0.1, 0.1, 0.0, 6720.0, 0.0, 0.0, 0.0, 0.0]),
    // triangeli
    kl(KJ | KB | KP, 81, W_SINE, F_NONE, [0.002, 1.8, 0.078, 0.0, 4180.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KB | KP, 81, W_SINE, F_NONE, [0.002, 1.5, 0.06, 0.0, 6720.0, 0.0, 0.0, 0.0, 0.0]),
    kl(KJ | KB | KP, 81, W_SINE, F_NONE, [0.002, 0.9, 0.036, 0.0, 9350.0, 0.0, 0.0, 0.0, 0.0]),
/*KIT*/
];

/// nuotti -> (taulukon rumpu, vire, paikka)
fn kit_note(note: i32) -> (i32, f32, f32) {
    match note {
        25 => (38, 1.0, 0.0),
        35 => (36, 0.92, 0.0),
        42 | 44 | 46 => (note, 1.0, -0.3),
        41 | 43 | 45 | 47 | 48 | 50 => (
            41,
            1.0 + 0.11 * (note - 41) as f32,
            0.4 - 0.08 * (note - 41) as f32,
        ),
        49 | 55 => (note, 1.0, -0.35),
        57 => (49, 0.88, 0.35),
        52 => (note, 1.0, 0.35),
        51 | 53 | 59 => (note, 1.0, 0.4),
        54 | 69 | 70 | 82 => (note, 1.0, 0.25),
        56 => (note, 1.0, 0.15),
        60 => (note, 1.0, -0.2),
        61 => (60, 0.72, -0.2),
        62 | 63 => (note, 1.0, -0.25),
        64 => (63, 0.78, -0.25),
        65 => (note, 1.0, 0.2),
        66 => (65, 0.74, 0.2),
        68 => (67, 0.75, 0.0),
        77 => (76, 0.78, 0.0),
        _ => (note, 1.0, 0.0),
    }
}

fn perc_level(v: &mut Voice, t: f32) -> f32 {
    if t < v.attack {
        let lo = if v.p0 > 0.0001 { v.p0 } else { 0.0001 };
        return lo + (v.peak - lo) * t / v.attack;
    }
    let k = (t - v.attack) / v.decay;
    if k >= 1.0 || v.peak <= 0.0 {
        return 0.0;
    }
    if v.pk_key != v.peak {
        v.pk_key = v.peak;
        v.pk_l2 = (0.0001 / v.peak).log2();
    }
    v.peak * exp2_fast(v.pk_l2 * k)
}

fn env_step(v: &mut Voice, t: f32, rate: i32) -> f32 {
    if v.perc != 0 {
        return perc_level(v, t);
    }
    if v.gate == 0 {
        v.env *= v.k_rel;
    } else if v.stage == 0 {
        v.env = if v.attack > 0.0 {
            v.env + 1.0 / (v.attack * rate as f32)
        } else {
            1.0
        };
        if v.env >= 1.0 {
            v.env = 1.0;
            v.stage = 1;
        }
    } else {
        v.env = v.sustain + (v.env - v.sustain) * v.k_dec;
    }
    v.env * v.vel
}

#[inline]
fn osc(wave: u8, p: f32, dt: f32, pw: f32) -> f32 {
    match wave {
        W_SINE => sin2pi(p),
        W_TRI => 1.0 - 4.0 * (p - 0.5).abs(),
        W_SQUARE => {
            let mut p2 = p + 1.0 - pw;
            if p2 >= 1.0 {
                p2 -= 1.0;
            }
            (if p < pw { 1.0 } else { -1.0 }) + blep(p, dt) - blep(p2, dt)
        }
        _ => 2.0 * p - 1.0 - blep(p, dt),
    }
}

/// vibrato -1..1: nousee nollasta täyteen ajassa vib_delay
#[inline]
fn vib_lfo(v: &Voice, t: f32) -> f32 {
    let mut s = sin2pi(v.lfo_rate * t + v.lfo_ph);
    if v.vib_delay > 0.0 && t < v.vib_delay {
        let r = t / v.vib_delay;
        s *= r * r;
    }
    s
}

/// hidas modulaatio-LFO: sini tai sujuva satunnainen, -1..1
fn mod_update(rng: &mut u32, v: &mut Voice, t: f32) {
    let mut u = v.mod_rate * t + v.mod_ph;
    if v.mod_shape == 0 {
        v.mod_val = sin2pi(u);
        return;
    }
    let k = u as i32;
    if k != v.mod_k {
        v.mod_k = k;
        v.mod_a = v.mod_b;
        v.mod_b = 2.0 * rnd(rng) - 1.0;
    }
    u -= k as f32;
    v.mod_val = v.mod_a + (v.mod_b - v.mod_a) * u * u * (3.0 - 2.0 * u);
}

fn filter_update(v: &mut Voice, expr: f32, rate: i32, t: f32) {
    const TYPE: [u8; 4] = [F_NONE, F_LOW, F_HIGH, F_BAND];
    let mut fc = v.fc_base;
    if v.fc_env != 0.0 && v.fc_dec > 0.0 && t < v.fc_dec {
        fc *= exp2_fast(v.fc_env * exp2_fast(LOG2_FLOOR * t / v.fc_dec));
    }
    if v.fc_expr > 0.0 {
        fc *= exp2_fast(v.fc_expr * (expr - 1.0));
    }
    if v.vib_tone > 0.0 && v.lfo_depth > 0.0 {
        fc *= exp2_fast(v.vib_tone * vib_lfo(v, t));
    }
    if v.mod_flt != 0.0 {
        fc *= exp2_fast(v.mod_flt * v.mod_val);
    }
    let (ty, q) = (TYPE[v.ftype as usize], v.q);
    biquad_set(&mut v.flt, ty, fc, q, rate);
}

/// vireen vaellus: satunnaisten pisteiden välillä pehmeästi
fn drift_update(rng: &mut u32, v: &mut Voice, t: f32) {
    let mut u = t * v.dr_rate;
    let k = u as i32;
    if k != v.dr_k {
        v.dr_k = k;
        v.dr_a = v.dr_b;
        v.dr_b = v.dr_cents * (2.0 * rnd(rng) - 1.0);
    }
    u -= k as f32;
    v.dr_mul = exp2_fast((v.dr_a + (v.dr_b - v.dr_a) * u * u * (3.0 - 2.0 * u)) / 1200.0);
}

/// FM-indeksi: perusindeksi + verho, rajattuna Carsonin säännöllä
fn fm_update(v: &mut Voice, t: f32) {
    let mut i = v.fm_base;
    if v.fm_envi != 0.0 && v.fm_dec > 0.0 && t < v.fm_dec {
        i += v.fm_envi * exp2_fast(LOG2_FLOOR * t / v.fm_dec);
    }
    v.fm_i = if i < 0.0 {
        0.0
    } else if i > v.fm_imax {
        v.fm_imax
    } else {
        i
    };
}

/// sävelen taso ja sekoitus (hitaat päivitykset)
fn wt_update(wt: &Wavetables, v: &mut Voice, f: f32, t: f32) {
    let mut u = 2.0 * ((if f > WT_F0 { f } else { WT_F0 }) / WT_F0).log2();
    let mut l = u as i32;
    if l > WT_LEVELS as i32 - 2 {
        l = WT_LEVELS as i32 - 2;
        u = l as f32 + 1.0;
    }
    v.wt_lf = u - l as f32;
    let mut mo = v.wt_morph;
    if v.wt_menv != 0.0 && v.wt_mdec > 0.0 && t < v.wt_mdec {
        mo += v.wt_menv * exp2_fast(LOG2_FLOOR * t / v.wt_mdec);
    }
    if v.mod_morph != 0.0 {
        mo += v.mod_morph * v.mod_val;
    }
    mo = if mo < 0.0 {
        0.0
    } else if mo > 1.0 {
        1.0
    } else {
        mo
    };
    let (mut a, mut b) = (v.wt1 as i32, v.wt2 as i32);
    if v.wt_sweep != 0 {
        let lo = a.min(b);
        let hi = a.max(b);
        let p = a as f32 + mo * (b - a) as f32;
        a = p as i32;
        if a >= hi {
            a = if hi > lo { hi - 1 } else { hi };
        }
        if a < lo {
            a = lo;
        }
        mo = p - a as f32;
        b = if a < hi { a + 1 } else { a };
        if mo > 1.0 {
            mo = 1.0;
        }
    }
    let (a, b, l) = (a as usize, b as usize, l as usize);
    v.wta = Wavetables::offset(a, l);
    v.wtb = Wavetables::offset(a, l + 1);
    v.wga = wt.g[a * WT_LEVELS + l];
    v.wgb = wt.g[a * WT_LEVELS + l + 1];
    v.wtc = Wavetables::offset(b, l);
    v.wtd = Wavetables::offset(b, l + 1);
    v.wgc = wt.g[b * WT_LEVELS + l];
    v.wgd = wt.g[b * WT_LEVELS + l + 1];
    v.wt_m = mo;
}

#[inline]
fn wt_read(tab: &[i16], o: u32, p: f32) -> f32 {
    let u = p * WT_N as f32;
    let mut i = u as i32;
    if i >= WT_N as i32 {
        i = WT_N as i32 - 1;
    }
    let j = o as usize + i as usize;
    tab[j] as f32 + (tab[j + 1] as i32 - tab[j] as i32) as f32 * (u - i as f32)
}

#[inline]
fn wt_osc(wt: &Wavetables, v: &Voice, p: f32) -> f32 {
    let a = wt_read(&wt.tab, v.wta, p) * v.wga;
    let b = wt_read(&wt.tab, v.wtb, p) * v.wgb;
    let mut x = a + (b - a) * v.wt_lf;
    if v.wt_m > 0.0 {
        let c = wt_read(&wt.tab, v.wtc, p) * v.wgc;
        let d = wt_read(&wt.tab, v.wtd, p) * v.wgd;
        x += (c + (d - c) * v.wt_lf - x) * v.wt_m;
    }
    x
}

/// yksi oskillaattori; off: FM:n vaihesiirto (kierroksia);
/// sync > 0: orja (sync × taajuus) nollautuu, kun isäntä pm kiertää
#[inline]
fn osc_run(
    wt: &Wavetables,
    v: &Voice,
    ph: &mut f32,
    pm: &mut f32,
    dt: f32,
    pw: f32,
    off: f32,
) -> f32 {
    if v.wave == W_TABLE && v.sync <= 0.0 {
        let x = wt_osc(wt, v, if off != 0.0 { frac(*ph + off) } else { *ph });
        *ph = advance(*ph, dt);
        return x;
    }
    if v.sync <= 0.0 {
        let x = osc(
            v.wave,
            if off != 0.0 { frac(*ph + off) } else { *ph },
            dt,
            pw,
        );
        *ph = advance(*ph, dt);
        return x;
    }
    let ds = dt * v.sync_r;
    let q = if off != 0.0 { frac(*ph + off) } else { *ph };
    let x = if v.wave == W_TABLE {
        wt_osc(wt, v, q)
    } else {
        osc(v.wave, q, ds, pw)
    };
    *pm += dt;
    if *pm >= 1.0 {
        *pm -= 1.0;
        *ph = *pm * v.sync_r;
        *ph -= ph.floor();
    } else {
        *ph = advance(*ph, ds);
    }
    x
}

/// Yhden äänen yksi näyte. `expr` on äänen kanavan ilmaisu (CC 11).
fn voice_sample(
    wt: &Wavetables,
    rng: &mut u32,
    rate: i32,
    inv_rate: f32,
    expr: f32,
    lines: &mut [f32],
    v: &mut Voice,
) -> f32 {
    let t = v.n as f32 * inv_rate;
    let mt = if v.framed != 0 { v.tq } else { t };
    if if v.framed != 0 {
        v.fedge != 0
    } else {
        v.n % FILTER_STEP == 0
    } {
        v.fedge = 0;
        if v.sync > 0.0 {
            v.sync_r = v.sync;
            if v.sync_env != 0.0 && v.sync_dec > 0.0 && mt < v.sync_dec {
                v.sync_r *= exp2_fast(v.sync_env * exp2_fast(LOG2_FLOOR * mt / v.sync_dec));
            }
            if v.sync_r < 1.0 {
                v.sync_r = 1.0;
            }
        }
        if v.mod_rate > 0.0 {
            mod_update(rng, v, mt);
        }
        if v.ftype != 0 {
            filter_update(v, expr, rate, mt);
        }
        if v.fm != 0 {
            fm_update(v, mt);
        }
        if v.dr_cents > 0.0 {
            drift_update(rng, v, mt);
        }
        if v.wave == W_TABLE {
            let f0 = v.f0;
            wt_update(wt, v, f0, mt);
        }
    }
    let mut f = v.f0;
    if v.dr_cents > 0.0 {
        f *= v.dr_mul;
    }
    if v.scoop_oct != 0.0 && mt < v.scoop_t {
        let r = 1.0 - mt / v.scoop_t;
        f *= exp2_fast(v.scoop_oct * r * r);
    }
    let mut x;
    if v.wave == W_NOISE {
        x = rnd(rng) * 2.0 - 1.0;
    } else if v.wave == W_MODAL {
        if v.lfo_depth > 0.0 {
            f += v.lfo_depth * vib_lfo(v, mt);
        }
        x = phys::modal_sample(rng, rate, inv_rate, v, f);
    } else if v.wave == W_STRING {
        if v.lfo_depth > 0.0 {
            f += v.lfo_depth * vib_lfo(v, mt);
        }
        let o = (v.line as usize - 1) * STRING_LEN;
        x = phys::string_sample(rate, &mut lines[o..o + STRING_LEN], v, f);
    } else {
        if v.perc != 0 && v.f1 > 0.0 {
            if v.sw_f0 != v.f0 || v.sw_f1 != v.f1 {
                v.sw_f0 = v.f0;
                v.sw_f1 = v.f1;
                v.sw_l2 = (v.f1 / v.f0).log2();
            }
            f = v.f0 * exp2_fast(v.sw_l2 * if mt < v.fdur { mt / v.fdur } else { 1.0 });
        }
        if v.lfo_depth > 0.0 {
            f += v.lfo_depth * vib_lfo(v, mt);
        }
        let mut pw = if v.pw > 0.0 { v.pw } else { 0.5 };
        if v.wave == W_SQUARE && v.pwm > 0.0 {
            let mut u = v.pwm_rate * mt;
            u -= u.floor();
            pw += v.pwm * (4.0 * (u - 0.5).abs() - 1.0);
            if pw < 0.02 {
                pw = 0.02;
            }
            if pw > 0.98 {
                pw = 0.98;
            }
        }
        let mut off = 0.0f32;
        if v.fm != 0 {
            let y = sin2pi(v.pfm + v.fm_fb * (v.fm_y1 + v.fm_y2) * (0.5 / (2.0 * PI)));
            v.fm_y2 = v.fm_y1;
            v.fm_y1 = y;
            let fm = if v.fm_hz > 0.0 {
                v.fm_hz
            } else {
                f * v.fm_ratio
            };
            v.pfm = advance(v.pfm, fm * inv_rate);
            off = v.fm_i * y * (1.0 / (2.0 * PI));
        }
        let (mut ph, mut pm) = (v.ph, v.pm);
        if v.det > 1.0 {
            let dt1 = f / v.det * inv_rate;
            let dt2 = f * v.det * inv_rate;
            let (mut ph2, mut pm2) = (v.ph2, v.pm2);
            let a = osc_run(wt, v, &mut ph, &mut pm, dt1, pw, off);
            let b = osc_run(wt, v, &mut ph2, &mut pm2, dt2, pw, off);
            x = (a + b) * 0.70711;
            v.ph2 = ph2;
            v.pm2 = pm2;
        } else {
            x = osc_run(wt, v, &mut ph, &mut pm, f * inv_rate, pw, off);
        }
        v.ph = ph;
        v.pm = pm;
    }
    if v.ring > 0.0 {
        let dr = f * v.ring * inv_rate;
        x *= 1.0 - v.ring_mix + v.ring_mix * osc(W_SQUARE, v.pr, dr, 0.5);
        v.pr = advance(v.pr, dr);
    }
    if v.sub > 0.0 {
        x += v.sub * sin2pi(v.psub);
        v.psub = advance(v.psub, f * 0.5 * inv_rate);
    }
    if v.noise > 0.0 {
        x += v.noise * (2.0 * rnd(rng) - 1.0);
    }
    if v.drive > 0.0 {
        x = tanh_fast(v.drive * x) * v.dnorm;
    }
    if v.filtered != 0 {
        x = biquad_run(&mut v.flt, x);
    }
    if v.trem > 0.0 {
        x *= 1.0 - v.trem * (0.5 + 0.5 * sin2pi(v.trem_rate * mt));
    }
    x * env_step(v, t, rate)
}

fn release(v: &mut Voice) {
    if v.gate == 0 {
        return;
    }
    v.gate = 0;
    v.held = 0;
    v.rel_n = v.n;
}

/// tasavoimainen panorointi: -1 vasen … 1 oikea
fn set_pan(v: &mut Voice, mut pan: f32) {
    if pan < -1.0 {
        pan = -1.0;
    }
    if pan > 1.0 {
        pan = 1.0;
    }
    let x = (pan + 1.0) * 0.5;
    v.gl = (x * PI / 2.0).cos() * 1.4142;
    v.gr = (x * PI / 2.0).sin() * 1.4142;
}

// ---- master-kaiku (Freeverb: Jezar, public domain) ------------------------------------
const RV_COMB: [i32; 8] = [1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617];
const RV_AP: [i32; 4] = [556, 441, 341, 225];
const RV_SPREAD: i32 = 23;
const RV_IN: f32 = 0.015;
const RV_WET: f32 = 3.0;

impl Reverb {
    fn new() -> Reverb {
        Reverb {
            buf: Vec::new(),
            off: [0; 24],
            len: [0; 24],
            pos: [0; 24],
            filt: [0.0; 16],
            fb: 0.0,
            damp: 0.0,
            wet: 0.0,
            hp: Biquad::default(),
            silent: 0,
            on: 0,
        }
    }

    fn init(&mut self, song: &Song, m_rate: i32) {
        self.on = 0;
        if song.reverb <= 0.0 || self.buf.is_empty() {
            return;
        }
        let rate = m_rate.min(REVERB_MAX_RATE);
        let mut o = 0u32;
        for i in 0..24 {
            let base = if i < 16 {
                RV_COMB[i & 7]
            } else {
                RV_AP[(i - 16) & 3]
            };
            let spread = if (8..16).contains(&i) || i >= 20 {
                RV_SPREAD
            } else {
                0
            };
            self.len[i] = ((base + spread) as f32 * rate as f32 / 44100.0) as u32;
            self.off[i] = o;
            self.pos[i] = 0;
            o += self.len[i];
        }
        if o as usize > RV_SIZE {
            return;
        }
        self.buf.fill(0.0);
        self.filt = [0.0; 16];
        self.fb = song.room * 0.28 + 0.7;
        self.damp = song.damping * 0.4;
        self.wet = song.reverb * RV_WET;
        biquad_set(&mut self.hp, F_HIGH, 200.0, 0.707, m_rate);
        self.hp.z1 = 0.0;
        self.hp.z2 = 0.0;
        self.silent = 0;
        self.on = 1;
    }

    #[inline]
    fn comb(&mut self, k: usize, x: f32) -> f32 {
        let i = (self.off[k] + self.pos[k]) as usize;
        let y = self.buf[i];
        self.filt[k] = undenorm(y * (1.0 - self.damp) + self.filt[k] * self.damp);
        self.buf[i] = x + self.filt[k] * self.fb;
        self.pos[k] += 1;
        if self.pos[k] >= self.len[k] {
            self.pos[k] = 0;
        }
        y
    }

    #[inline]
    fn allpass(&mut self, k: usize, x: f32) -> f32 {
        let i = (self.off[k] + self.pos[k]) as usize;
        let y = self.buf[i];
        self.buf[i] = undenorm(x + y * 0.5);
        self.pos[k] += 1;
        if self.pos[k] >= self.len[k] {
            self.pos[k] = 0;
        }
        y - x
    }

    /// lähetys (stereo) -> kaiku, lisätään l:ään ja r:ään
    fn run(&mut self, sl: f32, sr: f32, l: &mut f32, r: &mut f32) {
        let x = biquad_run(&mut self.hp, sl + sr) * RV_IN;
        let (mut ol, mut or) = (0.0f32, 0.0f32);
        for k in 0..8 {
            ol += self.comb(k, x);
        }
        for k in 8..16 {
            or += self.comb(k, x);
        }
        for k in 16..20 {
            ol = self.allpass(k, ol);
        }
        for k in 20..24 {
            or = self.allpass(k, or);
        }
        ol *= self.wet;
        or *= self.wet;
        if ol.abs() + or.abs() < 1e-6 && x.abs() < 1e-9 {
            self.silent += 1;
        } else {
            self.silent = 0;
        }
        *l += ol;
        *r += or;
    }
}

// ---- soitin -------------------------------------------------------------------------
impl Mds {
    /// Uusi soitin (C: `mds_init`): näytetaajuus (vähintään 8000) ja satunnaissiemen (0 = oletus).
    pub fn new(rate: i32, seed: u32) -> Mds {
        Mds::with_voices(rate, seed, VOICES)
    }

    /// Kuten `new`, mutta `voices` samanaikaista ääntä (C: `-DMDS_VOICES=…`).
    pub fn with_voices(rate: i32, seed: u32, voices: usize) -> Mds {
        let mut m = Mds::without_reverb(rate, seed, voices);
        m.rv.buf = vec![0.0; RV_SIZE];
        m
    }

    /// Soitin ilman master-kaikua (ei 110 kt:n puskuria): yksittäisille nuoteille (`note_on`)
    /// tai kappaleille, joiden `reverb` on 0.
    pub fn without_reverb(rate: i32, seed: u32, voices: usize) -> Mds {
        let rate = rate.max(8000);
        lut_init();
        Mds {
            rate,
            inv_rate: 1.0 / rate as f32,
            rng: if seed != 0 { seed } else { 0x2545F491 },
            v: vec![Voice::default(); voices.max(1)],
            song: None,
            ev: 0,
            pos: 0,
            gain: 0.0,
            fade_step: 0.0,
            vol: [0.0; 16],
            expr: [0.0; 16],
            pan: [0.0; 16],
            bend: [0.0; 16],
            tune: [1.0; 16],
            muted: [false; 16],
            vary: [[1.0; 3]; 16],
            pedal: [0; 16],
            last_f: [0.0; 16],
            arp_n: [0; 16],
            arp_note: [[0; ARP_NOTES]; 16],
            arp_down: [[0; ARP_NOTES]; 16],
            shelf: [Biquad::default(); 2],
            inst: [Instrument::default(); 16],
            dvel: 0.0,
            dpan: 0.0,
            dnote: 0,
            dcomp: 0,
            rvcc: [0.0; 16],
            rv: Reverb::new(),
            lines: vec![0.0; voices.clamp(1, STRINGS) * STRING_LEN],
            frame_len: 0.0,
            frame_acc: 0.0,
            wt: wavetable::tables(rate),
            looping: None,
            held: false,
            free: false,
        }
    }

    /// Rajaa samanaikaiset kielet (`wave = string`) muistin säästämiseksi: 8 kt kukin, oletus
    /// `STRINGS` tai äänten määrä. Kutsutaan ennen soittoa.
    pub fn with_strings(mut self, strings: usize) -> Mds {
        self.lines = vec![0.0; strings.clamp(1, 255) * STRING_LEN];
        self
    }

    pub fn rate(&self) -> i32 {
        self.rate
    }

    #[inline]
    fn rnd(&mut self) -> f32 {
        rnd(&mut self.rng)
    }

    fn alloc_voice(&mut self) -> usize {
        let rate = self.rate as f32;
        let mut best = 0usize;
        let mut best_rel = -1i32;
        let mut best_lvl = 0.0f32;
        for i in 0..self.v.len() {
            if self.v[i].active == 0 {
                best = i;
                break;
            }
            let best_n = self.v[best].n;
            let v = &mut self.v[i];
            // varastetaan ensin hiljaisin häipyvä ääni (irrotettu nuotti tai rumpu), sitten vanhin
            let rel = (v.perc != 0 || v.gate == 0) as i32;
            let lvl = if v.perc != 0 {
                perc_level(v, v.n as f32 / rate)
            } else {
                v.env * v.vel
            };
            if rel > best_rel
                || (rel != 0 && lvl < best_lvl)
                || (rel == 0 && rel == best_rel && v.n > best_n)
            {
                best = i;
                best_rel = rel;
                best_lvl = lvl;
            }
        }
        let v = &mut self.v[best];
        *v = Voice::default();
        v.active = 1;
        v.gl = 1.0;
        v.gr = 1.0;
        best
    }

    /// ruututila: modulaatiot etenevät ruuduittain nuotin alusta
    fn frame_start(&mut self, i: usize, ch: usize) {
        let framed = self.frame_len > 0.0 && self.inst[ch].frame_off == 0;
        let v = &mut self.v[i];
        v.framed = framed as u8;
        v.frames = 0;
        v.tq = 0.0;
        v.fedge = 1;
    }

    /// kuinka paljon kielestä on jäljellä
    fn voice_level(&self, v: &Voice) -> f32 {
        v.env * v.vel * exp2_fast(LOG2_FLOOR * v.n as f32 * self.inv_rate / v.md_t60)
    }

    /// Vapaa viivelinja (1..); jos linjat loppuvat, hiljaisin kieli antaa omansa.
    fn string_line(&mut self, own: usize) -> u8 {
        let lines = self.lines.len() / STRING_LEN;
        let mut used = [false; 256];
        let mut best = None;
        let mut lvl = 0.0f32;
        for (i, v) in self.v.iter().enumerate() {
            if i == own || v.active == 0 || v.line == 0 {
                continue;
            }
            used[v.line as usize] = true;
            let l = self.voice_level(v);
            if best.is_none() || l < lvl {
                best = Some(i);
                lvl = l;
            }
        }
        if let Some(k) = (1..=lines).find(|k| !used[*k]) {
            return k as u8;
        }
        let b = &mut self.v[best.unwrap_or(0)];
        b.active = 0;
        b.line
    }

    fn string_on(&mut self, i: usize, inn: &Instrument, vel: f32, t60: f32) {
        let line = self.string_line(i);
        let v = &mut self.v[i];
        v.line = line;
        let ch = v.ch as usize;
        let f = v.f0 * self.bend[ch] * self.tune[ch] * self.vary[ch][2];
        let o = (line as usize - 1) * STRING_LEN;
        phys::string_on(
            &mut self.rng,
            self.rate,
            self.inv_rate,
            &mut self.lines[o..o + STRING_LEN],
            v,
            inn,
            vel,
            t60,
            f,
        );
    }

    // ---- rummut ---------------------------------------------------------------------
    /// Rummun osa. Saman rummun sama osa soi jo: se lyödään uudelleen.
    #[allow(clippy::too_many_arguments)]
    fn drum_voice(
        &mut self,
        ch: usize,
        wave: u8,
        f0: f32,
        f1: f32,
        fdur: f32,
        dur: f32,
        vol: f32,
    ) -> usize {
        let (f0, f1) = (f0 * self.tune[ch], f1 * self.tune[ch]);
        let comp = self.dcomp as i32;
        self.dcomp = self.dcomp.wrapping_add(1);
        let rate = self.rate as f32;
        for i in 0..self.v.len() {
            let v = &mut self.v[i];
            if v.active == 0
                || v.perc == 0
                || v.ch as usize != ch
                || v.note != self.dnote
                || v.comp as i32 != comp
                || v.wave != wave
                // hiljainen isku ei jatka kuuluvaa
                || (self.muted[ch] && v.hush == 0.0)
            {
                continue;
            }
            let cur = perc_level(v, v.n as f32 / rate);
            v.peak = if vol > cur { vol } else { cur };
            v.p0 = cur;
            v.decay = dur;
            v.n = 0;
            self.frame_start(i, ch);
            let v = &mut self.v[i];
            v.len = v.n + (dur * rate + 0.5) as u32;
            v.f0 = f0;
            v.f1 = f1;
            v.fdur = fdur;
            return i;
        }
        let i = self.alloc_voice();
        self.v[i].note = self.dnote;
        self.v[i].comp = comp as u8;
        self.frame_start(i, ch);
        let pan = self.inst[ch].pan + self.pan[ch];
        let dpan = self.dpan;
        let v = &mut self.v[i];
        v.perc = 1;
        v.wave = wave;
        v.ch = ch as u8;
        v.peak = vol;
        v.attack = 0.002;
        v.decay = dur;
        set_pan(v, pan);
        if dpan > 0.0 {
            v.gl *= 1.0 - dpan;
        }
        if dpan < 0.0 {
            v.gr *= 1.0 + dpan;
        }
        v.len = ((0.002 + dur) * rate + 0.5) as u32;
        v.f0 = f0;
        v.f1 = f1;
        v.fdur = fdur;
        v.vel = 1.0;
        i
    }

    fn drum_noise(&mut self, ch: usize, dur: f32, vol: f32, ftype: u8, freq: f32, q: f32) {
        let i = self.drum_voice(ch, W_NOISE, 0.0, 0.0, 0.0, dur, vol);
        let rate = self.rate;
        let mut freq = freq * self.tune[ch];
        if self.tune[ch] != 1.0 {
            freq = freq.clamp(20.0, 0.45 * rate as f32);
        }
        let v = &mut self.v[i];
        v.filtered = 1;
        biquad_set(&mut v.flt, ftype, freq, q, rate);
    }

    /// patarumpu: perussävel ja kalvon osasävelet, lyönnin kohina
    fn timpani(&mut self, ch: usize, note: i32, vel: f32) {
        const RATIO: [f32; 5] = [1.0, 1.504, 1.742, 2.0, 2.245];
        const DUR: [f32; 5] = [2.2, 1.3, 0.9, 0.7, 0.5];
        const AMP: [f32; 5] = [0.7, 0.3, 0.15, 0.1, 0.06];
        let f = note_hz(note);
        let b = 0.2 + 0.8 * self.dvel;
        self.dpan = -0.1 + 0.03 * (note - 47) as f32;
        for k in 0..5 {
            let g = if k == 0 {
                1.0
            } else if k == 1 {
                b
            } else {
                b * b
            };
            self.drum_voice(
                ch,
                W_SINE,
                f * RATIO[k] * 1.015,
                f * RATIO[k],
                0.08,
                DUR[k],
                AMP[k] * vel * g,
            );
        }
        let i = self.drum_voice(ch, W_NOISE, 0.0, 0.0, 0.0, 0.03, 0.2 * vel * b);
        let (rate, dvel) = (self.rate, self.dvel);
        let v = &mut self.v[i];
        v.filtered = 1;
        biquad_set(&mut v.flt, F_LOW, 300.0 + 900.0 * dvel, 0.7, rate);
    }

    /// GS-orkesterisetti: true = käsitelty, false = vakiosetin ääni
    fn orchestra(&mut self, ch: usize, note: i32, vel: f32) -> bool {
        let dvel = self.dvel;
        match note {
            35 | 36 => {
                self.drum_voice(ch, W_SINE, 70.0, 48.0, 0.2, 1.6, 0.9 * vel);
                self.drum_voice(ch, W_SINE, 110.0, 80.0, 0.2, 0.7, 0.3 * vel);
                self.drum_noise(ch, 0.35, 0.3 * vel, F_LOW, 180.0 + 300.0 * dvel, 0.7);
                true
            }
            25 | 38 | 40 => {
                self.dpan = 0.12;
                self.drum_noise(ch, 0.2, 0.5 * vel, F_BAND, 3500.0 + 2000.0 * dvel, 0.9);
                self.drum_noise(ch, 0.12, 0.3 * vel, F_HIGH, 6000.0, 0.7);
                self.drum_voice(ch, W_SINE, 200.0, 185.0, 0.03, 0.09, 0.35 * vel);
                self.drum_voice(ch, W_SINE, 345.0, 330.0, 0.03, 0.06, 0.2 * vel);
                true
            }
            39 => {
                self.drum_noise(ch, 0.04, 0.5 * vel, F_BAND, 2500.0, 2.0);
                true
            }
            57 | 59 => {
                self.dpan = 0.45;
                self.drum_noise(ch, 3.0, 0.3 * vel, F_HIGH, 5000.0, 0.7);
                self.drum_noise(ch, 2.2, 0.3 * vel, F_BAND, 3150.0, 6.0);
                self.drum_noise(ch, 1.6, 0.25 * vel, F_BAND, 4730.0, 6.0);
                self.drum_noise(ch, 0.9, 0.2 * vel, F_BAND, 6900.0 + 2000.0 * dvel, 4.0);
                true
            }
            _ => {
                if (41..=53).contains(&note) {
                    self.timpani(ch, note, vel);
                    return true;
                }
                false
            }
        }
    }

    /// Setit jazz, brush ja pop: true = soitettu, false = vakiosetin ääni
    fn kit_drum(&mut self, ch: usize, note: i32, vel: f32, bit: u8) -> bool {
        let (mut base, mut tune, pan) = kit_note(note);
        if bit == KP && note == 59 {
            base = 51;
        }
        if bit == KB && note == 59 {
            base = 51;
            tune = 0.88;
        }
        let rate = self.rate as f32;
        if note == 42 || note == 44 {
            // avoin hi-hat sulkeutuu
            for v in self.v.iter_mut() {
                if v.active == 0 || v.perc == 0 || v.ch as usize != ch || v.note != 46 {
                    continue;
                }
                let lvl = perc_level(v, v.n as f32 / rate);
                v.peak = lvl;
                v.p0 = lvl;
                v.attack = 0.002;
                v.decay = 0.04;
                v.n = 0;
                v.len = (0.042 * rate + 0.5) as u32;
            }
        }
        self.dpan = pan;
        let dvel = self.dvel;
        let mut hit = false;
        for p in KIT_PART.iter() {
            if p.note != base || p.kits & bit == 0 {
                continue;
            }
            let vol = p.vol * vel * (1.0 - p.hard + p.hard * dvel);
            let f = p.f0 * tune;
            hit = true;
            let i = if p.wave == W_NOISE {
                let i = self.drum_voice(ch, W_NOISE, 0.0, 0.0, 0.0, p.dur, vol);
                let mut fq = f * (1.0 + p.bright * (dvel - 0.7)) * self.tune[ch];
                if self.tune[ch] != 1.0 {
                    fq = fq.clamp(20.0, 0.45 * rate);
                }
                let v = &mut self.v[i];
                v.filtered = 1;
                biquad_set(&mut v.flt, p.ftype, fq, p.q, self.rate);
                i
            } else {
                self.drum_voice(ch, p.wave, f, p.f1 * tune, p.fdur, p.dur, vol)
            };
            let v = &mut self.v[i];
            v.attack = p.att;
            v.len = ((p.att + p.dur) * rate + 0.5) as u32;
        }
        hit
    }

    fn drum(&mut self, ch: usize, mut note: i32, mut vel: f32, kit: u8) {
        if vel <= 0.0 {
            return;
        }
        vel *= DRUM_GAIN;
        self.dnote = note as u8;
        self.dcomp = 0;
        self.dpan = 0.0;
        if (mk::JAZZ..=mk::POP).contains(&kit) {
            if self.kit_drum(ch, note, vel, 1 << (kit - mk::JAZZ)) {
                return;
            }
            self.dpan = 0.0;
        }
        if kit == mk::ORCHESTRA {
            if self.orchestra(ch, note, vel) {
                return;
            }
            if note == 27 || note == 28 {
                note = 42;
            } else if note == 29 {
                note = 46;
            } else if note == 30 {
                note = 51;
            }
        }
        match note {
            35 | 36 => {
                self.drum_voice(ch, W_SINE, 170.0, 42.0, 0.11, 0.5, 1.0 * vel);
                self.drum_voice(ch, W_TRI, 400.0, 60.0, 0.025, 0.08, 0.6 * vel);
                self.drum_noise(ch, 0.012, 0.4 * vel, F_LOW, 4000.0, 0.7);
            }
            25 | 38 | 40 => {
                self.drum_noise(ch, 0.18, 0.7 * vel, F_HIGH, 900.0, 0.7);
                self.drum_voice(ch, W_TRI, 220.0, 160.0, 0.06, 0.09, 0.5 * vel);
            }
            37 | 39 => self.drum_noise(ch, 0.1, 0.6 * vel, F_BAND, 1500.0, 0.8),
            42 | 44 => {
                self.dpan = -0.3;
                self.drum_noise(ch, 0.05, 0.45 * vel, F_HIGH, 7000.0, 0.7);
            }
            46 => {
                self.dpan = -0.3;
                self.drum_noise(ch, 0.3, 0.4 * vel, F_HIGH, 7000.0, 0.7);
            }
            49 | 52 | 55 | 57 => {
                self.dpan = if note == 57 { 0.35 } else { -0.35 };
                self.drum_noise(ch, 1.2, 0.35 * vel, F_HIGH, 4000.0, 0.7);
                self.drum_noise(ch, 0.8, 0.2 * vel, F_BAND, 5200.0, 5.0);
            }
            51 | 53 | 59 => {
                self.dpan = 0.4;
                self.drum_noise(ch, 0.4, 0.25 * vel, F_HIGH, 7000.0, 0.7);
            }
            41 | 43 | 45 | 47 | 48 | 50 => {
                let f = 110.0 + (note - 41) as f32 * 18.0;
                self.dpan = 0.4 - 0.08 * (note - 41) as f32;
                self.drum_voice(ch, W_TRI, f, f * 0.6, 0.2, 0.25, 0.8 * vel);
            }
            _ => self.drum_noise(ch, 0.08, 0.4 * vel, F_BAND, 3000.0, 0.8),
        }
    }

    // ---- arpeggio ---------------------------------------------------------------------
    fn arp_voice(&self, ch: usize) -> Option<usize> {
        self.v
            .iter()
            .position(|v| v.active != 0 && v.arp != 0 && v.gate != 0 && v.ch as usize == ch)
    }

    fn arp_add(&mut self, ch: usize, note: i32) {
        let n = self.arp_n[ch] as usize;
        let mut k = 0;
        let nt = &mut self.arp_note[ch];
        let dn = &mut self.arp_down[ch];
        while k < n && (nt[k] as i32) < note {
            k += 1;
        }
        if k < n && nt[k] as i32 == note {
            dn[k] = 1;
            return;
        }
        if n >= ARP_NOTES {
            return;
        }
        nt.copy_within(k..n, k + 1);
        dn.copy_within(k..n, k + 1);
        nt[k] = note as u8;
        dn[k] = 1;
        self.arp_n[ch] = (n + 1) as u8;
    }

    /// poistaa nuotit, joiden kosketin on ylhäällä; tyhjä lista vapauttaa äänen
    fn arp_prune(&mut self, ch: usize) {
        let n = self.arp_n[ch] as usize;
        let mut w = 0;
        for k in 0..n {
            if self.arp_down[ch][k] != 0 {
                self.arp_note[ch][w] = self.arp_note[ch][k];
                self.arp_down[ch][w] = 1;
                w += 1;
            }
        }
        self.arp_n[ch] = w as u8;
        if w == 0
            && let Some(i) = self.arp_voice(ch)
        {
            release(&mut self.v[i]);
        }
    }

    fn arp_off(&mut self, ch: usize, note: i32) {
        for k in 0..self.arp_n[ch] as usize {
            if self.arp_note[ch][k] as i32 == note {
                self.arp_down[ch][k] = 0;
            }
        }
        if self.pedal[ch] == 0 {
            self.arp_prune(ch);
        }
    }

    // ---- MIDI-tapahtumat --------------------------------------------------------------
    /// unison: nuotti soi n äänellä, vireet tasaisesti ±unison_detune/2, paikat leveyden yli
    fn unison(&mut self, vi: usize, inn: &Instrument, pan: f32, vel: f32) {
        let n = if inn.unison > 7 { 7 } else { inn.unison } as i32;
        let g = 1.0 / (n as f32).sqrt();
        self.v[vi].vel *= g;
        let proto = self.v[vi];
        for u in 0..n {
            let w = if u > 0 {
                let w = self.alloc_voice();
                self.v[w] = proto;
                w
            } else {
                vi
            };
            let x = 2.0 * u as f32 / (n - 1) as f32 - 1.0;
            let r = (0.5 * inn.unison_detune * x / 1200.0).exp2();
            let wv = &mut self.v[w];
            if u > 0 {
                wv.line = 0;
            }
            wv.f0 *= r;
            wv.fbase *= r;
            wv.lfo_depth *= r;
            if wv.wave == W_STRING {
                let t60 = self.v[w].md_t60;
                self.string_on(w, inn, vel, t60);
            }
            let r1 = self.rnd();
            let wv = &mut self.v[w];
            wv.ph = r1;
            if wv.det > 1.0 {
                let r2 = rnd(&mut self.rng);
                self.v[w].ph2 = r2;
            }
            if self.v[w].dr_cents > 0.0 {
                let a = self.rnd();
                self.v[w].dr_rate = 0.6 + 0.8 * a;
                let c = self.v[w].dr_cents;
                let b = self.rnd();
                self.v[w].dr_a = c * (2.0 * b - 1.0);
                let d = self.rnd();
                self.v[w].dr_b = c * (2.0 * d - 1.0);
                drift_update(&mut self.rng, &mut self.v[w], 0.0);
            }
            if self.v[w].mod_rate > 0.0 {
                let a = self.rnd();
                self.v[w].mod_ph = a;
                let b = self.rnd();
                self.v[w].mod_a = 2.0 * b - 1.0;
                let c = self.rnd();
                self.v[w].mod_b = 2.0 * c - 1.0;
                mod_update(&mut self.rng, &mut self.v[w], 0.0);
            }
            set_pan(&mut self.v[w], pan + inn.unison_width * x);
        }
    }

    fn note_on_ch(&mut self, ch: usize, note: i32, velocity: i32) {
        let inn = self.inst[ch];
        let vel = velocity as f32 / 127.0;
        // decay_key lyhentää korkeita ja pidentää matalia (piano, kitara, harppu)
        let dec = if inn.decay_key > 0.0 {
            inn.decay * (261.63 / note_hz(note + inn.transpose)).powf(inn.decay_key)
        } else {
            inn.decay
        };
        if inn.wave == mw::DRUMS {
            self.dvel = vel;
            self.drum(ch, note, vel * inn.volume, inn.kit);
            return;
        }
        if inn.volume <= 0.0 {
            return;
        }
        if inn.arp > 0.0 {
            if self.arp_voice(ch).is_some() {
                self.arp_add(ch, note);
                return;
            }
            self.arp_n[ch] = 0;
            self.arp_add(ch, note);
        }
        let k_retrig = exp_coef(RETRIG_FADE, self.rate);
        for o in self.v.iter_mut() {
            if o.active == 0
                || o.perc != 0
                || o.ch as usize != ch
                || o.note as i32 != note
                || o.retired != 0
                // hiljainen nuotti ei katkaise kuuluvan loppua
                || (self.muted[ch] && o.hush == 0.0)
            {
                continue;
            }
            o.gate = 0;
            o.held = 0;
            o.retired = 1;
            o.rel_n = o.n;
            o.release = RETRIG_FADE;
            o.k_rel = k_retrig;
        }
        let i = self.alloc_voice();
        let rate = self.rate;
        const WAVE: [u8; 5] = [W_SQUARE, W_TRI, W_SAW, W_SINE, W_NOISE];
        {
            let v = &mut self.v[i];
            v.wave = WAVE[if inn.wave < mw::DRUMS {
                inn.wave as usize
            } else {
                0
            }];
            if inn.wave == mw::TABLE {
                v.wave = W_TABLE;
                v.wt1 = if (inn.table as usize) < WT_TABLES {
                    inn.table
                } else {
                    0
                };
                v.wt2 = if (inn.table2 as usize) < WT_TABLES {
                    inn.table2
                } else {
                    v.wt1
                };
                v.wt_morph = inn.morph;
                v.wt_menv = inn.morph_env;
                v.wt_mdec = inn.morph_decay;
                v.wt_sweep = inn.sweep;
            }
            if inn.wave == mw::MODAL {
                v.wave = W_MODAL;
            }
            if inn.wave == mw::STRING {
                v.wave = W_STRING;
            }
            v.pw = inn.pw;
            v.pwm = inn.pwm;
            v.pwm_rate = inn.pwm_rate;
            v.attack = inn.attack;
            v.decay = dec;
            v.sustain = inn.sustain;
            v.release = inn.release;
            if inn.vel_attack > 0.0 {
                v.attack *= 1.0 + inn.vel_attack * (1.0 - vel);
            }
            v.k_dec = exp_coef(dec, rate);
            v.k_rel = exp_coef(inn.release, rate);
            v.vel = vel * inn.volume;
            v.gate = 1;
            v.note = note as u8;
            v.ch = ch as u8;
            v.len = u32::MAX;
        }
        self.frame_start(i, ch);
        let last_f = self.last_f[ch];
        {
            let v = &mut self.v[i];
            v.transpose = inn.transpose as i8;
            v.fbase = note_hz(note + inn.transpose);
            v.f0 = v.fbase;
        }
        if inn.wave == mw::MODAL {
            let v = &mut self.v[i];
            phys::modal_on(&mut self.rng, rate, self.inv_rate, v, &inn, vel, dec);
        }
        if inn.wave == mw::STRING {
            self.string_on(i, &inn, vel, dec);
        }
        {
            let v = &mut self.v[i];
            if inn.arp > 0.0 {
                v.arp = 1;
                v.arp_note = note as u8;
                v.arp_rate = inn.arp;
            } else if inn.glide > 0.0 && last_f > 0.0 {
                v.glide = inn.glide;
                v.gl_oct = (last_f / v.fbase).log2();
            }
        }
        self.last_f[ch] = self.v[i].fbase;
        {
            let v = &mut self.v[i];
            if inn.wave < mw::MODAL {
                v.sub = inn.sub;
            }
            if inn.drive > 0.0 {
                v.drive = 1.0 + 9.0 * inn.drive;
                v.dnorm = 1.0 / tanh_fast(v.drive);
            }
            v.ring = inn.ring;
            v.ring_mix = inn.ring_mix;
            v.trem = inn.tremolo;
            v.trem_rate = inn.tremolo_rate;
            if inn.sync >= 1.0 {
                v.sync = inn.sync;
                v.sync_r = inn.sync;
                v.sync_env = inn.sync_env;
                v.sync_dec = inn.sync_decay;
            }
            if (inn.fm_index > 0.0 || inn.fm_env != 0.0 || inn.fm_vel > 0.0)
                && inn.wave != mw::NOISE
                && inn.wave < mw::MODAL
            {
                v.fm = 1;
                v.fm_ratio = if inn.fm_ratio > 0.0 {
                    inn.fm_ratio
                } else {
                    1.0
                };
                v.fm_hz = inn.fm_hz;
                v.fm_base = inn.fm_index + inn.fm_vel * vel;
                v.fm_envi = inn.fm_env;
                v.fm_dec = inn.fm_decay;
                v.fm_fb = 1.5 * inn.fm_feedback;
                let fm = if v.fm_hz > 0.0 {
                    v.fm_hz
                } else {
                    v.fm_ratio * v.fbase
                };
                let lim = (0.45 * rate as f32 - v.fbase) / fm - 1.0;
                v.fm_imax = if lim > 0.0 { lim } else { 0.0 };
                fm_update(v, 0.0);
            }
        }
        if inn.vib_cents > 0.0 {
            let mut vrate = inn.vib_rate;
            let mut cents = inn.vib_cents;
            if inn.vibrato_var > 0.0 {
                let a = self.rnd();
                vrate *= 1.0 + 0.15 * inn.vibrato_var * (2.0 * a - 1.0);
                let b = self.rnd();
                cents *= 1.0 + 0.3 * inn.vibrato_var * (2.0 * b - 1.0);
                let c = self.rnd();
                self.v[i].lfo_ph = c;
            }
            let v = &mut self.v[i];
            v.lfo_rate = vrate;
            v.lfo_depth = v.fbase * (2.0f32.powf(cents / 1200.0) - 1.0);
            v.vib_delay = inn.vibrato_delay;
            v.vib_tone = inn.vibrato_tone;
        }
        self.v[i].fc_expr = inn.filter_expr;
        if inn.mod_rate > 0.0 {
            {
                let v = &mut self.v[i];
                v.mod_rate = inn.mod_rate;
                v.mod_shape = inn.mod_shape;
                v.mod_morph = inn.morph_lfo;
                v.mod_flt = inn.filter_lfo;
            }
            let a = self.rnd();
            self.v[i].mod_ph = a;
            self.v[i].mod_k = 0;
            let b = self.rnd();
            self.v[i].mod_a = 2.0 * b - 1.0;
            let c = self.rnd();
            self.v[i].mod_b = 2.0 * c - 1.0;
            mod_update(&mut self.rng, &mut self.v[i], 0.0);
        }
        {
            let v = &mut self.v[i];
            if inn.wave < mw::MODAL {
                v.noise = inn.noise;
            }
            if inn.scoop > 0.0 && inn.wave != mw::NOISE {
                v.scoop_oct = -inn.scoop / 1200.0;
                v.scoop_t = if inn.scoop_time > 0.0 {
                    inn.scoop_time
                } else {
                    0.05
                };
            }
        }
        if inn.filter > mf::NONE && inn.filter <= mf::BAND {
            let expr = self.expr[ch] * self.vary[ch][0];
            let v = &mut self.v[i];
            v.filtered = 1;
            v.ftype = inn.filter;
            v.fc_base = inn.cutoff
                * (v.fbase / 261.63).powf(inn.filter_key)
                * (inn.filter_vel * vel).exp2();
            v.fc_env = inn.filter_env;
            v.fc_dec = inn.filter_decay;
            v.q = inn.resonance;
            filter_update(v, expr, rate, 0.0);
        } else if inn.wave == mw::NOISE {
            let v = &mut self.v[i];
            v.filtered = 1;
            let f = v.fbase * 4.0;
            biquad_set(&mut v.flt, F_BAND, f, 1.5, rate);
        }
        if inn.detune > 0.0 && inn.wave != mw::NOISE && inn.wave < mw::MODAL {
            self.v[i].det = 2.0f32.powf(inn.detune / 2400.0);
            let a = self.rnd();
            self.v[i].ph2 = a;
        }
        if inn.drift > 0.0 && inn.wave != mw::NOISE {
            self.v[i].dr_cents = inn.drift;
            let a = self.rnd();
            self.v[i].dr_rate = 0.6 + 0.8 * a;
            let b = self.rnd();
            self.v[i].dr_a = inn.drift * (2.0 * b - 1.0);
            let c = self.rnd();
            self.v[i].dr_b = inn.drift * (2.0 * c - 1.0);
            drift_update(&mut self.rng, &mut self.v[i], 0.0);
        }
        let mut pan = inn.pan + self.pan[ch];
        if inn.spread > 0.0 {
            let a = self.rnd();
            pan += inn.spread * (2.0 * a - 1.0);
        }
        set_pan(&mut self.v[i], pan);
        let proto = self.v[i];
        if inn.unison > 1 && proto.arp == 0 {
            self.unison(i, &inn, pan, vel);
        }
        if inn.octave > 0.0 && proto.wave == W_STRING && proto.arp == 0 {
            let w = self.alloc_voice();
            let v = &mut self.v[w];
            *v = proto;
            v.line = 0;
            v.f0 *= 2.0;
            v.fbase *= 2.0;
            v.lfo_depth *= 2.0;
            v.vel *= inn.octave;
            self.string_on(w, &inn, vel, 0.7 * dec);
        }
    }

    fn note_off_ch(&mut self, ch: usize, note: i32) {
        if self.arp_n[ch] != 0 {
            self.arp_off(ch, note);
        }
        let pedal = self.pedal[ch] != 0;
        for v in self.v.iter_mut() {
            if v.active == 0
                || v.perc != 0
                || v.arp != 0
                || v.gate == 0
                || v.ch as usize != ch
                || v.note as i32 != note
            {
                continue;
            }
            if pedal {
                v.held = 1;
            } else {
                release(v);
            }
        }
    }

    /// pedaali ylös: pedaalin varassa soivat nuotit vapautetaan
    fn pedal_up(&mut self, ch: usize) {
        self.pedal[ch] = 0;
        for v in self.v.iter_mut() {
            if v.active != 0 && v.ch as usize == ch && v.held != 0 {
                release(v);
            }
        }
        self.arp_prune(ch);
    }

    fn control(&mut self, ch: usize, cc: i32, val: i32) {
        match cc {
            7 => self.vol[ch] = val as f32 / 127.0,
            11 => self.expr[ch] = val as f32 / 127.0,
            10 => self.pan[ch] = (val as f32 - 64.0) / 64.0,
            91 => self.rvcc[ch] = val as f32 / 127.0,
            64 => {
                if val >= 64 {
                    self.pedal[ch] = 1;
                } else {
                    self.pedal_up(ch);
                }
            }
            120 => {
                for v in self.v.iter_mut() {
                    if v.active != 0 && v.ch as usize == ch {
                        v.active = 0;
                    }
                }
                self.arp_n[ch] = 0;
            }
            121 => {
                self.vol[ch] = 100.0 / 127.0;
                self.expr[ch] = 1.0;
                self.pan[ch] = 0.0;
                self.bend[ch] = 1.0;
                self.pedal_up(ch);
            }
            123 => {
                let pedal = self.pedal[ch] != 0;
                for v in self.v.iter_mut() {
                    if v.active == 0
                        || v.perc != 0
                        || v.arp != 0
                        || v.gate == 0
                        || v.ch as usize != ch
                    {
                        continue;
                    }
                    if pedal {
                        v.held = 1;
                    } else {
                        release(v);
                    }
                }
                for k in 0..self.arp_n[ch] as usize {
                    self.arp_down[ch][k] = 0;
                }
                if !pedal {
                    self.arp_prune(ch);
                }
            }
            _ => {}
        }
    }

    /// Aloittaa kappaleen alusta (`None` = hiljaisuus).
    pub fn play(&mut self, song: Option<Arc<Song>>) {
        for v in self.v.iter_mut() {
            v.active = 0;
        }
        self.song = None;
        self.ev = 0;
        self.pos = 0;
        self.fade_step = 0.0;
        self.looping = None;
        self.held = false;
        self.free = false;
        self.muted = [false; 16];
        self.vary = [[1.0; 3]; 16];
        let Some(song) = song else { return };
        if song.events.is_empty() && song.length_ms == 0 {
            return;
        }
        self.gain = 1.0;
        for c in 0..16 {
            self.vol[c] = 100.0 / 127.0;
            self.expr[c] = 1.0;
            self.pan[c] = 0.0;
            self.bend[c] = 1.0;
            self.tune[c] = 1.0;
            self.pedal[c] = 0;
            self.last_f[c] = 0.0;
            self.arp_n[c] = 0;
            self.inst[c] = song.inst[c];
            self.rvcc[c] = 1.0;
        }
        self.rv.init(&song, self.rate);
        self.frame_len = if song.frame_rate > 0.0 {
            self.rate as f32 / song.frame_rate
        } else {
            0.0
        };
        self.frame_acc = 0.0;
        self.shelf = [Biquad::default(); 2];
        if song.bass != 0.0 {
            lowshelf_set(&mut self.shelf[0], 100.0, song.bass, self.rate);
            self.shelf[1] = self.shelf[0];
        }
        self.song = Some(song);
    }

    /// Aloittaa kappaleen kohdasta `from_ms`: sitä edeltävät ohjaimet, taivutukset ja
    /// soitinvaihdot otetaan käyttöön, nuotit ohitetaan.
    pub fn play_from(&mut self, song: Option<Arc<Song>>, from_ms: u32) {
        self.play(song);
        let Some(song) = self.song.clone() else {
            return;
        };
        let until = from_ms as u64 * self.rate as u64;
        while self.ev < song.events.len() {
            let e = song.events[self.ev];
            if e.ms as u64 * self.rate as u64 >= until {
                break;
            }
            let ch = (e.ch & 15) as usize;
            match e.kind {
                ev::PROGRAM => {
                    if (e.a as usize) < song.prog.len() {
                        self.inst[ch] = song.prog[e.a as usize];
                    }
                }
                ev::CC => self.control(ch, e.a as i32, e.b as i32),
                ev::BEND => {
                    let x = ((e.b as i32) << 7 | e.a as i32) - 8192;
                    self.bend[ch] = 2.0f32.powf(x as f32 / 8192.0 * 2.0 / 12.0);
                }
                _ => {}
            }
            self.ev += 1;
        }
        self.pos = until / 1000;
    }

    /// Silmukka: kun kappale on soinut loppuun (`length_ms`), se jatkuu kohdasta `from_ms`.
    /// Soivat äänet ja kanavien tila jatkuvat. `None` lopettaa silmukan.
    pub fn set_loop(&mut self, from_ms: Option<u32>) {
        self.looping = from_ms;
    }

    /// Lopettaa nuottien lukemisen: soivat nuotit vapautuvat ja vaimenevat kuin ne olisi päästetty
    /// irti, rummut ja kaiku soivat loppuun, ja sitten kappale päättyy.
    pub fn release(&mut self) {
        if let Some(song) = &self.song {
            self.ev = song.events.len();
        }
        self.looping = None;
        self.held = false;
        self.pedal = Default::default();
        for v in self.v.iter_mut() {
            if v.active != 0 && v.perc == 0 && v.gate != 0 {
                v.held = 0;
                release(v);
            }
        }
    }

    /// Kuuluuko kanava (0..15). Hiljainen kanava soi eteenpäin, joten se tulee takaisin oikeasta
    /// kohdasta: myös silloin soivat nuotit nousevat kuuluviin (`HEARD_RISE`). Hiljennettäessä
    /// kuuluvat nuotit soivat loppuun, ja vasta uudet alkavat hiljaa. Uuden kappaleen kaikki
    /// kanavat kuuluvat.
    pub fn set_heard(&mut self, ch: u8, heard: bool) {
        self.muted[(ch & 15) as usize] = !heard;
    }

    /// Muuntelee kanavaa (0..15) kappaleen soidessa, ohjainten päälle: `expression` kertoo
    /// ilmaisun (voimakkuus ja `filter_expr`), `reverb` kaikulähetyksen, ja `semitones` siirtää
    /// virettä (ei rumpuja). Liu'uttaminen on kutsujan tehtävä. Uusi kappale alkaa ilman (1, 1, 0).
    pub fn set_vary(&mut self, ch: u8, expression: f32, reverb: f32, semitones: f32) {
        let tune = if semitones == 0.0 {
            1.0
        } else {
            (semitones / 12.0).exp2()
        };
        self.vary[(ch & 15) as usize] = [expression.max(0.0), reverb.max(0.0), tune];
    }

    /// fade_sec <= 0: heti, muuten liukuva hiljennys.
    pub fn stop(&mut self, fade_sec: f32) {
        if self.song.is_none() && !self.free {
            return;
        }
        if fade_sec <= 0.0 {
            self.song = None;
            self.free = false;
            for v in self.v.iter_mut() {
                v.active = 0;
            }
            return;
        }
        self.fade_step = self.gain / (fade_sec * self.rate as f32);
    }

    /// Soiko kappale tai `note_on`-nuotit.
    pub fn playing(&self) -> bool {
        self.song.is_some() || (self.free && self.voices() > 0)
    }

    /// Nuotteja ilman kappaletta: kanavat alkutilaan kuten kappaleen alussa.
    fn enter_free(&mut self) {
        if self.song.is_some() || self.free {
            return;
        }
        for v in self.v.iter_mut() {
            v.active = 0;
        }
        self.free = true;
        self.gain = 1.0;
        self.fade_step = 0.0;
        self.frame_len = 0.0;
        self.frame_acc = 0.0;
        self.rv.on = 0;
        for c in 0..16 {
            self.vol[c] = 100.0 / 127.0;
            self.expr[c] = 1.0;
            self.pan[c] = 0.0;
            self.bend[c] = 1.0;
            self.tune[c] = 1.0;
            self.pedal[c] = 0;
            self.last_f[c] = 0.0;
            self.arp_n[c] = 0;
            self.rvcc[c] = 1.0;
        }
    }

    /// Aloittaa vapaan soiton alusta: kappale ja äänet loppuvat, ja kanavien ohjaimet palaavat
    /// oletuksiin, joten niitä voi asettaa ennen ensimmäistä nuottia.
    pub fn start_free(&mut self) {
        self.play(None);
        self.enter_free();
    }

    /// Nuotti päälle kanavalla `ch` (0–15) soittimella `inst` ilman kappaletta, kuten MIDI:n
    /// soitinvaihto ja nuotti (rummut: `inst.wave == wave::DRUMS`, nuotti valitsee rummun).
    /// Kappaleen soidessa kanavat ovat yhteiset kappaleen kanssa.
    pub fn note_on(&mut self, ch: u8, inst: &Instrument, note: u8, velocity: u8) {
        self.enter_free();
        let ch = (ch & 15) as usize;
        self.inst[ch] = *inst;
        self.note_on_ch(ch, note.min(127) as i32, velocity.min(127) as i32);
    }

    /// Nuotti pois (pitopedaali pitää sen soimassa).
    pub fn note_off(&mut self, ch: u8, note: u8) {
        let ch = (ch & 15) as usize;
        if self.inst[ch].wave != mw::DRUMS {
            self.note_off_ch(ch, note as i32);
        }
    }

    /// Ohjausviesti (CC 7, 10, 11, 64, 91, 120, 121, 123).
    pub fn control_change(&mut self, ch: u8, cc: u8, value: u8) {
        self.control((ch & 15) as usize, cc as i32, value.min(127) as i32);
    }

    /// Taivutus, 14-bittinen arvo (8192 = keskellä, ±2 puolisävelaskelta).
    pub fn pitch_bend(&mut self, ch: u8, value: u16) {
        let x = value.min(16383) as i32 - 8192;
        self.bend[(ch & 15) as usize] = 2.0f32.powf(x as f32 / 8192.0 * 2.0 / 12.0);
    }

    /// Kanavan viritys puolisävelaskelina ilman taivutuksen ±2:n rajaa (tehosteiden liu'ut ja
    /// murtosävelet). Soivat nuotit seuraavat heti; rumpuun vaikuttaa lyöntihetken arvo.
    /// Kappaleen alku ja `start_free` palauttavat nollaan.
    pub fn tune(&mut self, ch: u8, semitones: f32) {
        self.tune[(ch & 15) as usize] = if semitones == 0.0 {
            1.0
        } else {
            (semitones.clamp(-96.0, 96.0) / 12.0).exp2()
        };
    }

    /// Soiko kanavalla vielä ääni (myös häipyvä)?
    pub fn channel_active(&self, ch: u8) -> bool {
        self.v.iter().any(|v| v.active != 0 && v.ch == (ch & 15))
    }

    /// Soiva kappale.
    pub fn song(&self) -> Option<&Arc<Song>> {
        self.song.as_ref()
    }

    /// Kohta kappaleessa näytteinä: seuraava [`Mds::sample`] soittaa sen. Silmukassa palaa taaksepäin.
    pub fn position(&self) -> u64 {
        self.pos
    }

    /// Kohta kappaleessa millisekunteina.
    pub fn position_ms(&self) -> u64 {
        self.pos * 1000 / self.rate as u64
    }

    /// Soivat äänet.
    pub fn voices(&self) -> usize {
        self.v.iter().filter(|v| v.active != 0).count()
    }

    /// tapahtumat tähän hetkeen asti
    fn tick(&mut self) {
        let Some(song) = self.song.clone() else {
            return;
        };
        while self.ev < song.events.len() {
            let e = song.events[self.ev];
            if e.ms as u64 * self.rate as u64 > self.pos * 1000 {
                break;
            }
            let ch = (e.ch & 15) as usize;
            match e.kind {
                ev::ON => self.note_on_ch(ch, e.a as i32, e.b as i32),
                ev::OFF => {
                    if self.inst[ch].wave != mw::DRUMS {
                        self.note_off_ch(ch, e.a as i32);
                    }
                }
                ev::PROGRAM => {
                    if (e.a as usize) < song.prog.len() {
                        self.inst[ch] = song.prog[e.a as usize];
                    }
                }
                ev::CC => self.control(ch, e.a as i32, e.b as i32),
                ev::BEND => {
                    let x = ((e.b as i32) << 7 | e.a as i32) - 8192;
                    self.bend[ch] = 2.0f32.powf(x as f32 / 8192.0 * 2.0 / 12.0);
                }
                _ => {}
            }
            self.ev += 1;
        }
        self.pos += 1;
        if self.fade_step > 0.0 {
            self.gain -= self.fade_step;
            if self.gain <= 0.0 {
                self.stop(0.0);
                return;
            }
        }
        if let Some(from) = self.looping
            && self.ev >= song.events.len()
            && self.pos * 1000 >= song.length_ms as u64 * self.rate as u64
        {
            self.pos = from as u64 * self.rate as u64 / 1000;
            self.ev = song
                .events
                .partition_point(|e| (e.ms as u64) * (self.rate as u64) < self.pos * 1000);
            return;
        }
        if self.ev >= song.events.len()
            && self.looping.is_none()
            && !self.held
            && self.voices() == 0
            && (self.rv.on == 0 || self.rv.silent > self.rate as u32 / 10)
        {
            self.song = None;
        }
    }

    /// Yksi stereonäyte: lisää arvon l:ään ja r:ään (kappaleen volume ja hiljennys mukana).
    /// Tyypillinen taso on noin ±10; skaalaa omalla kertoimella (esim. 0,1).
    pub fn sample(&mut self, l: &mut f32, r: &mut f32) {
        self.mix::<false>(l, r, &mut [[0.0; 2]; 16], [0.0; 2]);
    }

    /// Kuten `sample`, mutta kappaleessa soi mukana myös ulkoinen ääni `x`, esimerkiksi laulu:
    /// `x[0]` ja `x[1]` ovat vasen ja oikea samalla tasolla kuin ulostulo. Ääni saa kappaleen
    /// kaiun, voimakkuuden ja hiljennyksen. Mitä kohtaa seuraavaksi soitetaan, kertoo
    /// [`Mds::position`].
    pub fn sample_with(&mut self, l: &mut f32, r: &mut f32, x: [f32; 2]) {
        self.mix::<false>(l, r, &mut [[0.0; 2]; 16], x);
    }

    /// Pitää kappaleen käynnissä nuottien loputtua, kunnes `hold(false)`: ulkoinen ääni voi
    /// jatkua niitä pitempään. Uusi kappale alkaa ilman pitoa.
    pub fn hold(&mut self, on: bool) {
        self.held = on;
    }

    /// Kuten `sample`, mutta kanavat erikseen: lisää jokaisen kanavan stereonäytteen `out`-riville.
    /// Master-kaiku ja bassokorostus eivät ole mukana, joten kutsuja voi käsitellä kanavat itse.
    pub fn sample_channels(&mut self, out: &mut [[f32; 2]; 16]) {
        self.mix::<true>(&mut 0.0, &mut 0.0, out, [0.0; 2]);
    }

    #[inline]
    fn mix<const SPLIT: bool>(
        &mut self,
        l: &mut f32,
        r: &mut f32,
        out: &mut [[f32; 2]; 16],
        ext: [f32; 2],
    ) {
        let (frame_rate, bass, volume) = if self.song.is_some() {
            self.tick();
            match self.song.as_ref() {
                Some(s) => (s.frame_rate, s.bass, s.volume),
                None => return,
            }
        } else if self.free {
            if self.fade_step > 0.0 {
                self.gain -= self.fade_step;
                if self.gain <= 0.0 {
                    self.stop(0.0);
                    return;
                }
            }
            (0.0, 0.0, 1.0)
        } else {
            return;
        };
        let (mut ml, mut mr, mut sl, mut sr) = (ext[0], ext[1], ext[0], ext[1]);
        let mut edge = false;
        if self.frame_len > 0.0 {
            self.frame_acc += 1.0;
            if self.frame_acc >= self.frame_len {
                self.frame_acc -= self.frame_len;
                edge = true;
            }
        }
        let rate = self.rate;
        let inv_rate = self.inv_rate;
        let rv_on = self.rv.on != 0;
        let wt = &*self.wt;
        for v in self.v.iter_mut() {
            if v.active == 0 {
                continue;
            }
            let ch = v.ch as usize;
            // p0: jo soiva rumpu vaimennetaan, eikä se ala alusta
            if v.n == 0 && v.p0 == 0.0 && self.muted[ch] {
                v.hush = 1.0;
            } else if v.hush > 0.0 && !self.muted[ch] {
                v.hush = (v.hush - inv_rate / HEARD_RISE).max(0.0);
            }
            if edge && v.framed != 0 {
                v.frames += 1;
                v.tq = v.frames as f32 / frame_rate;
                v.fedge = 1;
            }
            if v.perc == 0 {
                if v.arp != 0 && v.gate != 0 && self.arp_n[ch] != 0 {
                    let an = self.arp_n[ch] as i32;
                    let slot = if v.framed != 0 {
                        let step = (frame_rate / v.arp_rate).round_ties_even() as i64;
                        ((v.frames / (if step < 1 { 1 } else { step }) as u32) % an as u32) as usize
                    } else {
                        ((v.n as f32 * inv_rate * v.arp_rate) as i32 % an) as usize
                    };
                    let nt = self.arp_note[ch][slot];
                    if nt != v.arp_note {
                        v.arp_note = nt;
                        v.fbase = note_hz(nt as i32 + v.transpose as i32);
                    }
                }
                v.f0 = v.fbase * self.bend[ch] * self.tune[ch] * self.vary[ch][2];
                if v.glide > 0.0 {
                    let tg = if v.framed != 0 {
                        v.tq
                    } else {
                        v.n as f32 * inv_rate
                    };
                    if tg < v.glide {
                        v.f0 *= exp2_fast(v.gl_oct * (1.0 - tg / v.glide));
                    } else {
                        v.glide = 0.0;
                    }
                }
                let t = v.n as f32 * inv_rate;
                if v.gate != 0 && v.sustain <= 0.0 && t >= v.attack + v.decay {
                    v.active = 0;
                    continue;
                }
                if v.gate == 0 && v.n.wrapping_sub(v.rel_n) as f32 >= v.release * rate as f32 {
                    v.active = 0;
                    continue;
                }
            }
            let expr = self.expr[ch] * self.vary[ch][0];
            let x = voice_sample(wt, &mut self.rng, rate, inv_rate, expr, &mut self.lines, v)
                * self.vol[ch]
                * expr
                * (1.0 - v.hush);
            if SPLIT {
                let g = self.gain * volume;
                out[ch][0] += x * v.gl * g;
                out[ch][1] += x * v.gr * g;
            } else {
                ml += x * v.gl;
                mr += x * v.gr;
            }
            if rv_on {
                let send = x * self.inst[ch].reverb * self.rvcc[ch] * self.vary[ch][1];
                sl += send * v.gl;
                sr += send * v.gr;
            }
            v.n = v.n.wrapping_add(1);
            if v.n >= v.len {
                v.active = 0;
            }
        }
        if SPLIT {
            return;
        }
        if rv_on {
            self.rv.run(sl, sr, &mut ml, &mut mr);
        }
        if bass != 0.0 {
            ml = biquad_run(&mut self.shelf[0], ml);
            mr = biquad_run(&mut self.shelf[1], mr);
        }
        let g = self.gain * volume;
        *l += ml * g;
        *r += mr * g;
    }

    /// `out.len() / 2` stereonäytettä lomitettuna (L, R, …) kertoimella level, leikattuna -1..1.
    pub fn render(&mut self, out: &mut [f32], level: f32) {
        for fr in out.as_chunks_mut::<2>().0 {
            let (mut l, mut r) = (0.0f32, 0.0f32);
            self.sample(&mut l, &mut r);
            l *= level;
            r *= level;
            fr[0] = l.clamp(-1.0, 1.0);
            fr[1] = r.clamp(-1.0, 1.0);
        }
    }
}
