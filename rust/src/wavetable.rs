//! Wavetable: kuoron vokaalit, urkurekisterit ja PPG-sarjat (midisidious.c: wt_harm, wt_build).
//! Siirretty C-versiosta e30f60a. Aallot lasketaan kerran näytetaajuutta kohden.

use crate::math::PI;
use std::sync::{Arc, Mutex};

pub const WT_TABLES: usize = 34;
pub const WT_LEVELS: usize = 16;
pub const WT_N: usize = 256;
pub(crate) const WT_F0: f32 = 27.5;

/// Taulukot: `tab[(w * WT_LEVELS + l) * (WT_N + 1) + i]` ja tason kerroin `g[w * WT_LEVELS + l]`.
pub(crate) struct Wavetables {
    pub(crate) tab: Vec<i16>,
    pub(crate) g: Vec<f32>,
}

impl Wavetables {
    #[inline]
    pub(crate) fn offset(w: usize, l: usize) -> u32 {
        ((w * WT_LEVELS + l) * (WT_N + 1)) as u32
    }
}

const FORMANT: [[[f32; 3]; 5]; 5] = [
    [
        [800.0, 80.0, 1.0],
        [1150.0, 90.0, 0.63],
        [2800.0, 120.0, 0.1],
        [3500.0, 130.0, 0.016],
        [4950.0, 140.0, 0.001],
    ],
    [
        [400.0, 60.0, 1.0],
        [1600.0, 80.0, 0.063],
        [2700.0, 120.0, 0.032],
        [3300.0, 150.0, 0.018],
        [4950.0, 200.0, 0.001],
    ],
    [
        [350.0, 50.0, 1.0],
        [1700.0, 100.0, 0.1],
        [2700.0, 120.0, 0.032],
        [3700.0, 150.0, 0.016],
        [4950.0, 200.0, 0.001],
    ],
    [
        [450.0, 70.0, 1.0],
        [800.0, 80.0, 0.355],
        [2830.0, 100.0, 0.158],
        [3500.0, 130.0, 0.04],
        [4950.0, 135.0, 0.002],
    ],
    [
        [325.0, 50.0, 1.0],
        [700.0, 60.0, 0.25],
        [2530.0, 170.0, 0.035],
        [3500.0, 180.0, 0.01],
        [4950.0, 200.0, 0.001],
    ],
];
const PRINCIPAL: [f32; 17] = [
    0.0, 1.0, 0.55, 0.35, 0.25, 0.15, 0.12, 0.06, 0.07, 0.03, 0.04, 0.015, 0.02, 0.01, 0.01, 0.005,
    0.01,
];
const FLUTE: [f32; 17] = [
    0.0, 1.0, 0.05, 0.18, 0.02, 0.05, 0.0, 0.02, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
];
const DRAWBAR: [f32; 17] = [
    0.0, 1.0, 0.8, 0.7, 0.6, 0.0, 0.25, 0.0, 0.2, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
];

/// osasävelen k voimakkuus aallossa w, kun perustaajuus on f
fn wt_harm(w: usize, k: i32, f: f32) -> f32 {
    if w < 5 {
        let x = k as f32 * f;
        let mut a = 0.02f32;
        for fm in &FORMANT[w] {
            let d = (x - fm[0]) / (0.5 * fm[1]);
            a += fm[2] / (1.0 + d * d);
        }
        return a / (k as f32).sqrt();
    }
    match w {
        5 => return if k <= 16 { PRINCIPAL[k as usize] } else { 0.0 },
        6 => return if k <= 16 { FLUTE[k as usize] } else { 0.0 },
        7 => {
            const M: [i32; 6] = [1, 2, 3, 4, 6, 8];
            const G: [f32; 6] = [1.0, 0.8, 0.5, 0.6, 0.4, 0.35];
            let mut a = 0.0f32;
            for j in 0..6 {
                if k % M[j] == 0 && k / M[j] <= 16 {
                    a += G[j] * PRINCIPAL[(k / M[j]) as usize];
                }
            }
            return a;
        }
        8 => return if k <= 16 { DRAWBAR[k as usize] } else { 0.0 },
        9 => return if k <= 40 { (k as f32).powf(-0.7) } else { 0.0 },
        _ => {}
    }
    let s = ((w - 10) % 6) as i32;
    let kf = k as f32;
    match (w - 10) / 6 {
        0 => {
            let d = (kf.log2() - 1.1 * s as f32) / 0.7;
            (-d * d).exp() + if k == 1 { 0.25 } else { 0.0 }
        }
        1 => {
            const P: [i32; 15] = [1, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59];
            let b = 3.0 * (s as f32).exp2();
            for &p in &P {
                if p == k {
                    return if k == 1 {
                        1.0
                    } else {
                        1.0 / (1.0 + (kf / b) * (kf / b))
                    };
                }
            }
            0.0
        }
        2 => {
            if k & 1 != 0 {
                kf.powf(-(2.0 - 0.3 * s as f32))
            } else {
                0.0
            }
        }
        _ => {
            const D: [f32; 6] = [0.5, 0.35, 0.25, 0.15, 0.09, 0.05];
            (PI * kf * D[s as usize]).sin().abs() / kf
        }
    }
}

fn wt_build(rate: i32) -> Wavetables {
    let mut tab = vec![0i16; WT_TABLES * WT_LEVELS * (WT_N + 1)];
    let mut gs = vec![0f32; WT_TABLES * WT_LEVELS];
    for w in 0..WT_TABLES {
        for l in 0..WT_LEVELS {
            let f = WT_F0 * (0.5 * l as f32).exp2();
            let mut t = [0f32; WT_N];
            let mut kmax = (0.45 * rate as f32 / (f * 1.41421)) as i32;
            if kmax > WT_N as i32 / 2 - 1 {
                kmax = WT_N as i32 / 2 - 1;
            }
            for k in 1..=kmax {
                let a = wt_harm(w, k, f);
                if a <= 0.0 {
                    continue;
                }
                let ph = PI * (k * k) as f32 / 64.0;
                for (i, ti) in t.iter_mut().enumerate() {
                    *ti += a * (2.0 * PI * (k * i as i32) as f32 / WT_N as f32 + ph).sin();
                }
            }
            let mut e = 0f64;
            for &x in &t {
                e += x as f64 * x as f64;
            }
            let g = if e > 0.0 {
                (0.55 / (e / WT_N as f64).sqrt()) as f32
            } else {
                0.0
            };
            let mut pk = 0f32;
            for x in t.iter_mut() {
                *x *= g;
                if x.abs() > pk {
                    pk = x.abs();
                }
            }
            let q = if pk > 0.0 { 32767.0 / pk } else { 0.0 };
            let o = Wavetables::offset(w, l) as usize;
            for i in 0..WT_N {
                tab[o + i] = (t[i] * q).round_ties_even() as i16;
            }
            tab[o + WT_N] = tab[o];
            gs[w * WT_LEVELS + l] = pk / 32767.0;
        }
    }
    Wavetables { tab, g: gs }
}

static CACHE: Mutex<Vec<(i32, Arc<Wavetables>)>> = Mutex::new(Vec::new());

/// Näytetaajuuden aallot (lasketaan ensimmäisellä kutsulla, sitten jaetaan).
pub(crate) fn tables(rate: i32) -> Arc<Wavetables> {
    let mut c = CACHE.lock().unwrap_or_else(|e| e.into_inner());
    if let Some((_, t)) = c.iter().find(|(r, _)| *r == rate) {
        return t.clone();
    }
    let t = Arc::new(wt_build(rate));
    c.push((rate, t.clone()));
    t
}
