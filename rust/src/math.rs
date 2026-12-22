//! Apufunktiot ja nopea matematiikka (midisidious.c: rnd … note_hz).
//! Siirretty C-versiosta e30f60a. Laskujärjestys on sama kuin C:ssä, jotta tulos pysyy
//! samana (sama libm: sinf, powf, exp2f … ovat järjestelmän omat).

use std::sync::OnceLock;

pub(crate) const PI: f32 = 3.14159265358979;

pub(crate) const F_NONE: u8 = 0;
pub(crate) const F_LOW: u8 = 1;
pub(crate) const F_HIGH: u8 = 2;
pub(crate) const F_BAND: u8 = 3;

pub(crate) fn undenorm(x: f32) -> f32 {
    if x.abs() < 1e-15 { 0.0 } else { x }
}

// ---- nopea matematiikka (MDS_FAST_MATH = 1) -------------------------------------------
const LUT_N: usize = 1024;
const TANH_MAX: f32 = 6.0;
/// log2(ENV_FLOOR): powf(ENV_FLOOR, k) = exp2(LOG2_FLOOR · k)
pub(crate) const LOG2_FLOOR: f32 = -9.9657843;

pub(crate) const ENV_FLOOR: f32 = 0.001;

struct Lut {
    sin: [f32; LUT_N + 1],
    tanh: [f32; LUT_N + 1],
    exp2: [f32; LUT_N + 1],
}

static LUT: OnceLock<Box<Lut>> = OnceLock::new();

fn lut() -> &'static Lut {
    LUT.get_or_init(|| {
        let mut l = Box::new(Lut {
            sin: [0.0; LUT_N + 1],
            tanh: [0.0; LUT_N + 1],
            exp2: [0.0; LUT_N + 1],
        });
        for i in 0..=LUT_N {
            let u = i as f64 / LUT_N as f64;
            l.sin[i] = (6.283185307179586 * u).sin() as f32;
            l.tanh[i] = (TANH_MAX as f64 * (2.0 * u - 1.0)).tanh() as f32;
            l.exp2[i] = u.exp2() as f32;
        }
        l
    })
}

/// Rakentaa taulukot etukäteen (Mds::new), ettei äänisäie tee sitä.
pub(crate) fn lut_init() {
    lut();
}

#[inline]
fn lut_read(t: &[f32; LUT_N + 1], u: f32) -> f32 {
    let mut i = u as i32;
    if i >= LUT_N as i32 {
        i = LUT_N as i32 - 1;
    }
    let i = i as usize;
    t[i] + (t[i + 1] - t[i]) * (u - i as f32)
}

/// sin(2π p), p kierroksina
#[inline]
pub(crate) fn sin2pi(mut p: f32) -> f32 {
    p -= (p as i32) as f32;
    if p < 0.0 {
        p += 1.0;
    }
    lut_read(&lut().sin, p * LUT_N as f32)
}

#[inline]
pub(crate) fn tanh_fast(x: f32) -> f32 {
    let l = lut();
    if x >= TANH_MAX {
        return l.tanh[LUT_N];
    }
    if x <= -TANH_MAX {
        return l.tanh[0];
    }
    lut_read(&l.tanh, (x + TANH_MAX) * (LUT_N as f32 / (2.0 * TANH_MAX)))
}

#[inline]
pub(crate) fn exp2_fast(mut x: f32) -> f32 {
    if x < -126.0 {
        return 0.0;
    }
    if x > 127.0 {
        x = 127.0;
    }
    let mut i = x as i32;
    if i as f32 > x {
        i -= 1;
    }
    let e = f32::from_bits(((i + 127) as u32) << 23);
    lut_read(&lut().exp2, (x - i as f32) * LUT_N as f32) * e
}

// ---- suotimet ------------------------------------------------------------------------
#[derive(Clone, Copy, Default, Debug)]
pub struct Biquad {
    pub(crate) b0: f32,
    pub(crate) b1: f32,
    pub(crate) b2: f32,
    pub(crate) a1: f32,
    pub(crate) a2: f32,
    pub(crate) z1: f32,
    pub(crate) z2: f32,
}

pub(crate) fn biquad_set(b: &mut Biquad, kind: u8, mut f: f32, mut q: f32, rate: i32) {
    if f < 10.0 {
        f = 10.0;
    }
    if f > 0.45 * rate as f32 {
        f = 0.45 * rate as f32;
    }
    if q < 0.1 {
        q = 0.1;
    }
    let w = 2.0 * PI * f / rate as f32;
    let c = w.cos();
    let al = w.sin() / (2.0 * q);
    let a0 = 1.0 + al;
    let (b0, b1, b2) = match kind {
        F_LOW => {
            let b0 = (1.0 - c) / 2.0;
            (b0, 1.0 - c, b0)
        }
        F_HIGH => {
            let b0 = (1.0 + c) / 2.0;
            (b0, -(1.0 + c), b0)
        }
        _ => (al, 0.0, -al),
    };
    b.b0 = b0 / a0;
    b.b1 = b1 / a0;
    b.b2 = b2 / a0;
    b.a1 = -2.0 * c / a0;
    b.a2 = (1.0 - al) / a0;
}

/// RBJ low shelf, S = 1
pub(crate) fn lowshelf_set(b: &mut Biquad, f: f32, db: f32, rate: i32) {
    let a = 10.0f32.powf(db / 40.0);
    let w = 2.0 * PI * f / rate as f32;
    let c = w.cos();
    let al = w.sin() / 2.0 * 1.41421;
    let sa = 2.0 * a.sqrt() * al;
    let a0 = (a + 1.0) + (a - 1.0) * c + sa;
    b.b0 = a * ((a + 1.0) - (a - 1.0) * c + sa) / a0;
    b.b1 = 2.0 * a * ((a - 1.0) - (a + 1.0) * c) / a0;
    b.b2 = a * ((a + 1.0) - (a - 1.0) * c - sa) / a0;
    b.a1 = -2.0 * ((a - 1.0) + (a + 1.0) * c) / a0;
    b.a2 = ((a + 1.0) + (a - 1.0) * c - sa) / a0;
    b.z1 = 0.0;
    b.z2 = 0.0;
}

#[inline]
pub(crate) fn biquad_run(b: &mut Biquad, x: f32) -> f32 {
    let y = b.b0 * x + b.z1;
    b.z1 = undenorm(b.b1 * x - b.a1 * y + b.z2);
    b.z2 = undenorm(b.b2 * x - b.a2 * y);
    y
}

/// PolyBLEP: vähemmän laskostumista
#[inline]
pub(crate) fn blep(mut t: f32, dt: f32) -> f32 {
    if t < dt {
        t /= dt;
        return t + t - t * t - 1.0;
    }
    if t > 1.0 - dt {
        t = (t - 1.0) / dt;
        return t * t + t + t + 1.0;
    }
    0.0
}

pub(crate) fn note_hz(n: i32) -> f32 {
    440.0 * 2.0f32.powf((n - 69) as f32 / 12.0)
}

#[inline]
pub(crate) fn frac(x: f32) -> f32 {
    x - x.floor()
}

#[inline]
pub(crate) fn advance(mut ph: f32, dt: f32) -> f32 {
    ph += dt;
    if ph >= 1.0 {
        ph -= 1.0;
        if ph >= 1.0 {
            ph -= ph.floor();
        }
    } else if ph < 0.0 {
        ph -= ph.floor();
    }
    ph
}
