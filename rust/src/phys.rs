//! Modaalisynteesi ja näpätyt kielet (midisidious.c: MATERIAL … string_sample).

use crate::inst::{Instrument, material};
use crate::math::*;
use crate::mds::{FILTER_STEP, Voice, exp_coef, rnd};

/// Värähtelyjä ääntä kohti enintään (C: MDS_MODES).
pub(crate) const MODES: usize = 12;
/// Kielen viivelinjan pituus (C: MDS_STRING_LEN).
pub(crate) const STRING_LEN: usize = 2048;

struct Material {
    n: usize,
    ratio: [f32; MODES],
    t60: [f32; MODES],
    amp: [f32; MODES],
}

const fn mat<const N: usize>(ratio: [f32; N], t60: [f32; N], amp: [f32; N]) -> Material {
    let mut m = Material {
        n: N,
        ratio: [0.0; MODES],
        t60: [0.0; MODES],
        amp: [0.0; MODES],
    };
    let mut i = 0;
    while i < N {
        m.ratio[i] = ratio[i];
        m.t60[i] = t60[i];
        m.amp[i] = amp[i];
        i += 1;
    }
    m
}

static MATERIAL: [Material; material::COUNT] = [
    // kello: humina oktaavia alempana, pieni terssi, kvintti, oktaavi
    mat(
        [
            0.5, 1.0, 1.183, 1.506, 2.0, 2.514, 2.662, 3.011, 4.166, 5.433, 6.796, 8.215,
        ],
        [
            1.0, 0.6, 0.45, 0.35, 0.4, 0.18, 0.15, 0.13, 0.09, 0.07, 0.05, 0.04,
        ],
        [0.5, 0.8, 0.9, 0.4, 1.0, 0.3, 0.3, 0.5, 0.4, 0.3, 0.2, 0.12],
    ),
    // metallitanko, päät vapaina: kellopeli, triangeli
    mat(
        [1.0, 2.757, 5.404, 8.933, 13.34, 18.64],
        [1.0, 0.6, 0.35, 0.2, 0.12, 0.08],
        [1.0, 0.7, 0.5, 0.35, 0.25, 0.15],
    ),
    // kolikko: ohut kiekko, värähtelyt lähekkäisinä pareina (epäpyöreys -> huojunta)
    mat(
        [
            1.0, 1.006, 1.73, 1.742, 2.33, 3.91, 3.932, 4.11, 6.30, 6.36, 8.6, 10.1,
        ],
        [
            1.0, 0.9, 0.7, 0.65, 0.5, 0.4, 0.38, 0.35, 0.22, 0.2, 0.14, 0.1,
        ],
        [0.8, 0.7, 1.0, 0.8, 0.6, 0.7, 0.6, 0.5, 0.4, 0.4, 0.3, 0.2],
    ),
    // terä: ohut karkaistu teräs, paino ylävärähtelyissä, jotka myös soivat pitkään
    mat(
        [
            1.0, 1.52, 2.757, 3.06, 4.61, 5.404, 6.17, 7.31, 8.93, 9.30, 11.2, 13.34,
        ],
        [
            0.7, 0.75, 1.0, 0.9, 0.95, 0.85, 0.8, 0.7, 0.65, 0.6, 0.5, 0.4,
        ],
        [0.12, 0.2, 0.5, 0.5, 0.9, 0.9, 1.0, 0.9, 0.9, 0.8, 0.8, 0.7],
    ),
    // viritetty puulaatta: marimba
    mat(
        [1.0, 3.93, 9.24, 15.4],
        [1.0, 0.3, 0.12, 0.07],
        [1.0, 0.5, 0.3, 0.15],
    ),
    // lautakappale: ovi, arkku, laatikko
    mat(
        [1.0, 1.42, 1.78, 2.31, 2.9, 3.63, 4.4, 5.35, 6.7, 8.2],
        [1.0, 0.8, 0.75, 0.6, 0.5, 0.4, 0.35, 0.28, 0.2, 0.16],
        [1.0, 0.8, 0.9, 0.6, 0.7, 0.5, 0.5, 0.4, 0.3, 0.25],
    ),
    // lasi: maljan reunavärähtelyt
    mat(
        [1.0, 1.003, 2.32, 2.33, 4.25, 6.63, 9.38, 12.2],
        [1.0, 0.9, 0.6, 0.55, 0.35, 0.2, 0.12, 0.08],
        [1.0, 0.5, 0.7, 0.4, 0.5, 0.35, 0.25, 0.15],
    ),
    // kivi: tiheä ja vaimea
    mat(
        [1.0, 1.35, 1.92, 2.43, 3.1, 3.9, 5.2, 6.6, 8.4],
        [1.0, 0.9, 0.8, 0.7, 0.55, 0.45, 0.35, 0.28, 0.2],
        [0.7, 0.8, 1.0, 0.8, 0.8, 0.6, 0.5, 0.4, 0.3],
    ),
];

/// kertoimet säveltaajuudelle f; soinnin tila säilyy, joten taivutus toimii kesken soinnin
fn modal_tune(rate: i32, inv_rate: f32, v: &mut Voice, f: f32) {
    let mt = &MATERIAL[v.material as usize];
    v.md_f = f;
    for i in 0..v.nmode as usize {
        let fi = f * mt.ratio[i] * v.md_tune[i];
        if fi > 0.45 * rate as f32 {
            v.md_c1[i] = 0.0;
            v.md_c2[i] = 0.0;
            v.md_g[i] = 0.0;
            continue;
        }
        let w = 2.0 * PI * fi * inv_rate;
        let r = exp_coef(v.md_t60 * mt.t60[i], rate);
        v.md_c1[i] = 2.0 * r * w.cos();
        v.md_c2[i] = -r * r;
        v.md_g[i] = v.md_amp[i] * w.sin();
    }
}

/// Iskun on herätettävä värähtelyjä vähintään näin paljon (ks. `modal_on`)
const CONTACT_MIN: f32 = 0.4;

/// Hann-pulssin (kosketus) voimakkuus taajuudella f
fn contact_level(f: f32, sec: f32) -> f32 {
    let x = f * sec;
    if x < 0.01 {
        return 1.0;
    }
    if (x - 1.0).abs() < 0.01 {
        return 0.5;
    }
    ((PI * x).sin() / (PI * x * (1.0 - x * x))).abs()
}

pub(crate) fn modal_on(
    rng: &mut u32,
    rate: i32,
    inv_rate: f32,
    v: &mut Voice,
    inn: &Instrument,
    vel: f32,
    t60: f32,
) {
    v.material = if (inn.material as usize) < material::COUNT {
        inn.material
    } else {
        0
    };
    let mt = &MATERIAL[v.material as usize];
    let mut pos = inn.strike;
    let mut h = inn.hardness + 0.3 * (vel - 0.7);
    if inn.scatter > 0.0 {
        pos += 0.2 * inn.scatter * (rnd(rng) - 0.5);
    }
    if pos < 0.02 {
        pos = 0.02;
    }
    if pos > 0.5 {
        pos = 0.5;
    }
    if h < 0.0 {
        h = 0.0;
    }
    if h > 1.0 {
        h = 1.0;
    }
    let mut sec = 0.008 * 0.0125f32.powf(h);
    let mut sum = 0.0f32;
    v.nmode = mt.n as u8;
    v.md_t60 = if t60 > 0.005 { t60 } else { 0.005 };
    for i in 0..mt.n {
        let f = v.fbase * mt.ratio[i];
        v.md_tune[i] = 1.0;
        v.md_amp[i] = mt.amp[i] * (PI * (i + 1) as f32 * pos).sin().abs();
        if inn.scatter > 0.0 {
            v.md_tune[i] += 0.02 * inn.scatter * (rnd(rng) - 0.5);
            v.md_amp[i] *= 1.0 + inn.scatter * (rnd(rng) - 0.5);
        }
        if f < 0.45 * rate as f32 {
            sum += v.md_amp[i] * contact_level(f, sec);
        }
    }
    // Pehmeä nuija ei herätä korkeaa säveltä: tason tasaus vahvistaisi silloin itse iskun
    // pamaukseksi. Kosketus lyhenee, kunnes värähtelyt heräävät.
    while sum < CONTACT_MIN && sec > 0.0001 {
        sec *= 0.9;
        sum = 0.0;
        for i in 0..mt.n {
            let f = v.fbase * mt.ratio[i];
            if f < 0.45 * rate as f32 {
                sum += v.md_amp[i] * contact_level(f, sec);
            }
        }
    }
    if sum < 0.02 {
        sum = 0.02;
    }
    for a in &mut v.md_amp[..mt.n] {
        *a *= 1.5 / sum;
    }
    let f = v.fbase;
    modal_tune(rate, inv_rate, v, f);
    v.ex_len = (sec * rate as f32) as u32;
    if v.ex_len < 2 {
        v.ex_len = 2;
    }
    v.ex_amp = 1.0;
    v.ex_noise = inn.noise;
    v.nz = inn.noise;
    v.creak = inn.creak;
    v.creak_var = inn.creak_var;
    v.sustain = 1.0;
    v.stage = 0;
    if v.creak <= 0.0 {
        v.attack = 0.0;
        v.len = ((v.md_t60 + 0.02) * rate as f32) as u32;
    }
}

/// hankauksen seuraava nykäys: nopeus vaeltaa, väli ja voima vaihtelevat
fn creak_next(rng: &mut u32, rate: i32, v: &mut Voice) {
    let var = v.creak_var;
    if rnd(rng) < 0.08 {
        v.creak_b = var * (2.4 * rnd(rng) - 1.2);
    }
    v.creak_a += 0.12 * (v.creak_b - v.creak_a);
    let gap = rate as f32 / (v.creak * v.creak_a.exp2()) * (1.0 + 0.5 * var * (rnd(rng) - 0.5));
    v.ex_next = v.n + if gap < 2.0 { 2 } else { gap as u32 };
    v.ex_n = 0;
    v.ex_amp = (1.0 - 0.7 * var * rnd(rng)) * (-0.5 * v.creak_a).exp2();
    v.nz = v.ex_noise * v.ex_amp;
}

pub(crate) fn modal_sample(rng: &mut u32, rate: i32, inv_rate: f32, v: &mut Voice, f: f32) -> f32 {
    if v.n % FILTER_STEP == 0 && (f - v.md_f).abs() > 1e-5 * f {
        modal_tune(rate, inv_rate, v, f);
    }
    if v.creak > 0.0 && v.gate != 0 && v.n >= v.ex_next {
        creak_next(rng, rate, v);
    }
    let (mut x, mut y) = (0.0f32, 0.0f32);
    if v.ex_n < v.ex_len {
        x = v.ex_amp * (1.0 - (2.0 * PI * (v.ex_n as f32 + 0.5) / v.ex_len as f32).cos())
            / v.ex_len as f32;
        v.ex_n += 1;
    }
    for i in 0..v.nmode as usize {
        let o = v.md_c1[i] * v.md_y1[i] + v.md_c2[i] * v.md_y2[i] + v.md_g[i] * x;
        v.md_y2[i] = v.md_y1[i];
        v.md_y1[i] = undenorm(o);
        y += o;
    }
    if v.nz > 1e-4 {
        y += v.nz * (2.0 * rnd(rng) - 1.0);
        v.nz *= 1.0 - 350.0 * inv_rate;
    }
    y
}

// ---- kieli: laajennettu Karplus–Strong --------------------------------------------------

/// silmukan pituus ja vaimennus säveltaajuudelle f (perussävel -60 dB ajassa md_t60)
fn string_tune(irate: i32, v: &mut Voice, f: f32) {
    let rate = irate as f32;
    let w = 2.0 * PI * f / rate;
    let l60 = ENV_FLOOR.ln();
    let mut a = 0.0f32;
    v.md_f = f;
    let fh = if 4000.0 > 2.0 * f { 4000.0 } else { 2.0 * f };
    if fh < 0.4 * rate && v.ks_damp > 0.0 {
        let th = v.md_t60 * 0.02f32.powf(v.ks_damp);
        let q = (2.0 * l60 / f * (1.0 / th - 1.0 / v.md_t60)).exp();
        let ch = 1.0 - (2.0 * PI * fh / rate).cos();
        let c0 = 1.0 - w.cos();
        a = (1.0 - q) / (2.0 * (ch - q * c0));
        if a.is_nan() || a <= 0.0 {
            a = 0.0;
        }
        if a > 0.25 {
            a = 0.25;
        }
    }
    v.ks_s = 0.5 * (1.0 - (1.0 - 4.0 * a).sqrt());
    v.ks_g = (l60 / (f * v.md_t60)).exp() / (1.0 - 2.0 * a * (1.0 - w.cos())).sqrt();
    if v.ks_g > 0.99999 {
        v.ks_g = 0.99999;
    }
    let mut d = rate / f - (v.ks_s * w.sin()).atan2(1.0 - v.ks_s + v.ks_s * w.cos()) / w;
    v.ks_d = 0.0;
    if v.ks_stiff > 0.0 {
        let lim = 0.1 * d;
        let mut p = 0.75 * v.ks_stiff;
        if lim < 1.05 {
            p = 0.0;
        } else if (1.0 + p) / (1.0 - p) > lim {
            p = (lim - 1.0) / (lim + 1.0);
        }
        if p > 0.0 {
            v.ks_d = -p;
            d -= 4.0 * (w + 2.0 * (p * w.sin()).atan2(1.0 - p * w.cos())) / w;
        }
    }
    if d > (STRING_LEN - 2) as f32 {
        d = (STRING_LEN - 2) as f32;
    }
    if d < 2.5 {
        d = 2.5;
    }
    let mut fr = d - v.ks_len as f32;
    if v.ks_len == 0 || fr < 0.2 || fr > 1.6 {
        v.ks_len = (d - 0.4) as u32;
        fr = d - v.ks_len as f32;
    }
    v.ks_c = ((1.0 - fr) * w * 0.5).sin() / ((1.0 + fr) * w * 0.5).sin();
}

/// Näppäys linjaan `b` (varattu äänelle `v`); f on soiva taajuus taivutuksineen.
pub(crate) fn string_on(
    rng: &mut u32,
    rate: i32,
    inv_rate: f32,
    b: &mut [f32],
    v: &mut Voice,
    inn: &Instrument,
    vel: f32,
    t60: f32,
    f: f32,
) {
    const BODY: [[f32; 3]; 4] = [
        [104.0, 0.16, 1.6],
        [206.0, 0.13, 1.8],
        [392.0, 0.09, 1.2],
        [910.0, 0.05, 0.9],
    ];
    b.fill(0.0);
    v.md_t60 = if t60 > 0.02 { t60 } else { 0.02 };
    v.ks_damp = inn.damp;
    v.ks_body = inn.body;
    v.ks_stiff = inn.stiff;
    v.ks_dx = [0.0; 4];
    v.ks_dy = [0.0; 4];
    v.ks_len = 0;
    v.ks_x1 = 0.0;
    v.ks_ax = 0.0;
    v.ks_ay = 0.0;
    string_tune(rate, v, f);
    let n = v.ks_len as usize;
    let mut pos = inn.strike;
    let mut h = inn.hardness + 0.4 * (vel - 0.7);
    let nz = inn.noise;
    if inn.scatter > 0.0 {
        pos += 0.2 * inn.scatter * (rnd(rng) - 0.5);
    }
    if pos < 0.03 {
        pos = 0.03;
    }
    if pos > 0.5 {
        pos = 0.5;
    }
    if h < 0.0 {
        h = 0.0;
    }
    if h > 1.0 {
        h = 1.0;
    }
    let (mut mean, mut lo) = (0.0f32, 0.0f32);
    let k = 1.0 - (-2.0 * PI * 700.0 * (4.5 * h).exp2() * inv_rate).exp();
    for (i, o) in b[..n].iter_mut().enumerate() {
        let edge = pos * n as f32 - i as f32;
        let p = if edge >= 1.0 {
            1.0
        } else if edge > 0.0 {
            edge
        } else {
            0.0
        };
        *o = (1.0 - nz) * (p - pos)
            + if nz > 0.0 {
                nz * 0.6 * (2.0 * rnd(rng) - 1.0)
            } else {
                0.0
            };
        mean += *o;
    }
    mean /= n as f32;
    for r in 0..2 {
        for o in b[..n].iter_mut() {
            lo += k * (*o - mean - lo);
            if r == 1 {
                *o = lo;
            }
        }
    }
    let (mut sq, mut pk) = (0.0f32, 0.0f32);
    for o in &b[..n] {
        sq += o * o;
        if o.abs() > pk {
            pk = o.abs();
        }
    }
    let mut g = 0.5 / (sq / n as f32 + 1e-12).sqrt();
    if g * pk > 1.5 {
        g = 1.5 / pk;
    }
    for o in &mut b[..n] {
        *o *= g;
    }
    v.ks_pos = n as u32;
    v.nmode = if v.ks_body > 0.0 { 4 } else { 0 };
    for i in 0..v.nmode as usize {
        let w = 2.0 * PI * BODY[i][0] * inv_rate;
        let r = exp_coef(BODY[i][1], rate);
        v.md_c1[i] = 2.0 * r * w.cos();
        v.md_c2[i] = -r * r;
        v.md_g[i] = v.ks_body * BODY[i][2] * 2.0 * (1.0 - r) * w.sin();
        v.md_y1[i] = 0.0;
        v.md_y2[i] = 0.0;
    }
    v.sustain = 1.0;
    v.len = ((v.md_t60 + 0.02) * rate as f32) as u32;
}

pub(crate) fn string_sample(rate: i32, b: &mut [f32], v: &mut Voice, f: f32) -> f32 {
    if v.n % FILTER_STEP == 0 && (f - v.md_f).abs() > 1e-5 * f {
        string_tune(rate, v, f);
    }
    const MASK: usize = STRING_LEN - 1;
    let x = b[v.ks_pos.wrapping_sub(v.ks_len) as usize & MASK];
    let mut lp = v.ks_g * ((1.0 - v.ks_s) * x + v.ks_s * v.ks_x1);
    v.ks_x1 = x;
    if v.ks_d < 0.0 {
        for i in 0..4 {
            let o = v.ks_d * (lp - v.ks_dy[i]) + v.ks_dx[i];
            v.ks_dx[i] = lp;
            lp = undenorm(o);
            v.ks_dy[i] = lp;
        }
    }
    let y = v.ks_c * (lp - v.ks_ay) + v.ks_ax;
    v.ks_ax = lp;
    v.ks_ay = undenorm(y);
    b[v.ks_pos as usize & MASK] = v.ks_ay;
    v.ks_pos = (v.ks_pos + 1) & MASK as u32;
    let mut out = x;
    for i in 0..v.nmode as usize {
        let o = v.md_c1[i] * v.md_y1[i] + v.md_c2[i] * v.md_y2[i] + v.md_g[i] * x;
        v.md_y2[i] = v.md_y1[i];
        v.md_y1[i] = undenorm(o);
        out += o;
    }
    out
}
