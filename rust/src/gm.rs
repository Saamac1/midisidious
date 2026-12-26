//! General MIDI -pankki SID-tyyliin (tools/mid2c.py: GM_PROGRAM, GM_HYBRID, GM_FAMILY, GM_TONE,
//! default_instrument). Siirretty C-version työkaluista e30f60a: arvot ovat samat kuin
//! Python-taulukoissa, ja ne pyöristetään soittimeksi kuten mid2c.py:n C-data (`cfg::c_inst`).

use crate::cfg::{Map, V};
use std::sync::OnceLock;

pub(crate) const DRUM_CH: usize = 9;
const ORCHESTRA_KIT: i32 = 48;
const JAZZ_KIT: i32 = 32;
const BRUSH_KIT: i32 = 40;

/// Rakentaa asetuskartan: ensin pohjat järjestyksessä, sitten avaimet.
macro_rules! t {
    ($($base:expr),* ; $($k:ident = $v:expr),* $(,)?) => {{
        #[allow(unused_mut)]
        let mut m: Map = Map::new();
        $( for (k, v) in $base.iter() { m.insert(*k, v.clone()); } )*
        $( m.insert(stringify!($k), V::from($v)); )*
        m
    }};
}

fn pluck() -> Map {
    t!(; attack = 0.002, sustain = 0, vibrato = 0, detune = 0)
}
fn reed() -> Map {
    t!(; wave = "pulse25", pwm = 0.05, pwm_rate = 0.5, vibrato = 8, filter_key = 0.5,
       filter_expr = 2, vel_attack = 2, vibrato_delay = 0.3, vibrato_var = 0.6)
}
fn brass() -> Map {
    t!(; wave = "saw", resonance = 0.8, detune = 2, filter_env = 0.8, filter_decay = 0.3, filter_vel = 1,
       filter_expr = 1.5, vel_attack = 1.5, vibrato_delay = 0.4, vibrato_var = 0.5)
}
fn organ() -> Map {
    t!(; wave = "table", vibrato = 0, pwm = 0, cutoff = 5000, resonance = 0.707, filter_env = 0, filter_vel = 0,
       filter_key = 0)
}
fn choir() -> Map {
    t!(; wave = "table", pwm = 0, attack = 0.2, release = 0.4, vibrato = 9, vibrato_delay = 0.35, vibrato_var = 0.8,
       drift = 6, spread = 0.5, detune = 8, cutoff = 4000, resonance = 0.707, filter_env = 0, filter_vel = 0.3,
       filter_key = 0, filter_expr = 1)
}
fn bowed() -> Map {
    t!(; filter_expr = 2.5, vel_attack = 3, vibrato_var = 0.8)
}
/// FM:n perään loiva alipäästö ilman verhoa
fn soft(cutoff: f64, key: f64) -> Map {
    t!(; filter = "low", cutoff = cutoff, resonance = 0.707, filter_key = key, filter_env = 0, filter_vel = 0)
}
fn with(base: Map, more: Map) -> Map {
    let mut m = base;
    for (k, v) in more {
        m.insert(k, v);
    }
    m
}

/// näpätty kieli (Karplus–Strong)
fn string() -> Map {
    t!(; wave = "string", attack = 0, vibrato = 0, detune = 0, sub = 0, drive = 0, filter = "none", filter_env = 0, filter_vel = 0, noise = 0.06, scatter = 0.15)
}
/// modaalisynteesi
fn modal() -> Map {
    t!(; wave = "modal", attack = 0, vibrato = 0, detune = 0, sub = 0, filter = "none", filter_env = 0, filter_vel = 0)
}

/// Flyygeli: huopavasara, kaksi kieltä; basso soi pitkään, diskantti lyhyesti. Vain, kun pankki
/// tai asetukset eivät valitse aaltoa: muuten pohjana on `gm_program`in SID-flyygeli.
fn piano() -> Map {
    t!(string(); sustain = 1, decay = 7, decay_key = 0.6, release = 0.14, volume = 0.83, noise = 0.02,
       scatter = 0.05, strike = 0.13, hardness = 0.6, damp = 0.5, stiff = 0.15, body = 0.2,
       unison = 2, unison_detune = 2, unison_width = 0.35,
       filter = "low", cutoff = 800, resonance = 0.707, filter_key = 0.4, filter_vel = 4)
}

fn gm_program() -> Vec<(i32, Map)> {
    let mut g: Vec<(i32, Map)> = vec![
        // piano
        (
            0,
            t!(; wave = "saw", detune = 3, filter = "low", cutoff = 1200, resonance = 0.707,
               filter_key = 0.5, filter_env = 1.5, filter_decay = 0.4, filter_vel = 1, volume = 1.4),
        ),
        (1, t!(; cutoff = 3500)),
        (2, t!(; detune = 6)),
        (3, t!(; detune = 25)),
        (
            4,
            t!(soft(3000.0, 0.5); wave = "fm", decay = 1.0, sustain = 0.25, release = 0.3,
               tremolo = 0.15, tremolo_rate = 4, fm_index = 0.35, fm_env = 2, fm_decay = 0.5, fm_vel = 1.3),
        ),
        (
            5,
            t!(soft(3500.0, 0.5); wave = "fm", detune = 8, decay = 1.0, sustain = 0.3, release = 0.3, volume = 1.6,
               fm_index = 0.7, fm_env = 2.7, fm_decay = 0.3, fm_vel = 2),
        ),
        // cembalo: 8' ja 4', jäykät kielet
        (
            6,
            t!(string(); noise = 0.3, decay = 2.2, release = 0.06, strike = 0.13, hardness = 0.95, damp = 0.5, body = 0.45, stiff = 0.4, octave = 0.45, volume = 0.78),
        ),
        (
            7,
            t!(; wave = "pulse12", decay = 0.3, sustain = 0.2, cutoff = 1500, resonance = 3,
               filter_env = 2.5, filter_decay = 0.12, filter_vel = 1.5),
        ),
        // kellot ja mallet-soittimet
        (
            8,
            t!(soft(7000.0, 0.0); wave = "fm", fm_ratio = 4, fm_index = 0.2, fm_env = 1.3, fm_decay = 0.3, decay = 0.8,
               release = 0.4),
        ),
        // kellopeli
        (
            9,
            t!(modal(); material = "bar", decay = 2, release = 1.2, strike = 0.3, hardness = 0.75, scatter = 0.05, volume = 0.95),
        ),
        (10, t!(; ring = 3, ring_mix = 0.2, decay = 0.9)),
        (
            11,
            t!(soft(5000.0, 0.0); wave = "fm", fm_ratio = 4, fm_index = 0.2, fm_env = 1, fm_decay = 0.4,
                decay = 1.8, release = 0.6, tremolo = 0.35, tremolo_rate = 5.5),
        ),
        // marimba
        (
            12,
            t!(modal(); material = "wood", decay = 0.9, release = 0.5, strike = 0.4, hardness = 0.45, scatter = 0.1, volume = 0.55),
        ),
        (13, t!(; ring = 3, ring_mix = 0.15, decay = 0.25)),
        (
            14,
            t!(soft(5000.0, 0.0); wave = "fm", fm_ratio = 3.5, fm_index = 1.3, fm_env = 2, fm_decay = 2, decay = 3.0,
                release = 1.0),
        ),
        (
            15,
            t!(; wave = "pulse12", decay = 0.8, filter = "low", cutoff = 3000, filter_env = 1.5,
                filter_decay = 0.2, detune = 10),
        ),
        // urut wavetablella
        (16, t!(organ(); table = "drawbar", sub = 0.5, volume = 0.98)),
        (
            17,
            t!(organ(); table = "drawbar", table2 = "principal", morph_env = 1, morph_decay = 0.3, sub = 0.4,
                volume = 0.81),
        ),
        (
            18,
            t!(organ(); table = "drawbar", drive = 0.4, sub = 0.4, detune = 6, tremolo = 0.2,
                tremolo_rate = 6, volume = 0.62),
        ),
        (
            19,
            t!(organ(); table = "plenum", sub = 0.6, detune = 3, attack = 0.06, release = 0.5,
                reverb = 0.8, volume = 0.8),
        ),
        (
            20,
            t!(with(organ(), t!(; cutoff = 4000)); table = "reed", detune = 5, volume = 1.31),
        ),
        (
            21,
            t!(; wave = "pulse25", detune = 18, attack = 0.03, cutoff = 2500),
        ),
        (
            22,
            t!(; wave = "pulse12", vibrato = 15, attack = 0.03, cutoff = 2500, filter_vel = 1, detune = 0),
        ),
        (23, t!(; wave = "pulse25", detune = 14)),
        // kitarat
        // nailonkitara
        (
            24,
            t!(string(); decay = 2.6, release = 0.08, strike = 0.2, hardness = 0.7, damp = 0.55, body = 0.7, volume = 0.86),
        ),
        (25, t!(; cutoff = 2500, detune = 5)),
        (26, t!(; cutoff = 900, filter_env = 1)),
        (27, t!(; decay = 0.6, cutoff = 2000, filter_env = 1.5)),
        (
            28,
            t!(; decay = 0.12, sustain = 0, cutoff = 800, filter_decay = 0.05),
        ),
        (
            29,
            t!(; wave = "saw", drive = 0.7, decay = 0.3, sustain = 0.7, cutoff = 3000, filter_env = 0,
                resonance = 1.2, detune = 6),
        ),
        // distortion
        (
            30,
            t!(string(); drive = 0.9, filter = "low", decay = 5, release = 0.06, strike = 0.12, hardness = 0.9, damp = 0.25, cutoff = 3500, resonance = 0.8, filter_key = 0, volume = 0.76),
        ),
        (
            31,
            t!(; wave = "sine", decay = 1.0, sustain = 0, filter = "none"),
        ),
        // bassot
        // kontrabasso (jazz)
        (
            32,
            t!(string(); decay = 1.6, release = 0.1, strike = 0.25, hardness = 0.45, damp = 0.75, body = 0.6, volume = 1.1),
        ),
        // sormibasso
        (
            33,
            t!(string(); decay = 2.5, release = 0.06, strike = 0.15, hardness = 0.6, damp = 0.6, volume = 1.75),
        ),
        // plektrabasso
        (
            34,
            t!(string(); decay = 2.5, release = 0.06, strike = 0.1, hardness = 0.85, damp = 0.45, volume = 1.17),
        ),
        (35, t!(; sub = 0.3, glide = 0.06, vibrato = 8, drive = 0.25)),
        (
            36,
            t!(; wave = "pulse12", filter = "low", cutoff = 600, resonance = 3, filter_env = 3,
                filter_decay = 0.07, filter_vel = 1.5, sub = 0.3, drive = 0.3, decay = 0.25, sustain = 0.3),
        ),
        (
            37,
            t!(; wave = "pulse25", filter = "low", cutoff = 600, resonance = 3, filter_env = 3,
                filter_decay = 0.07, filter_vel = 1.5, sub = 0.3, drive = 0.3, decay = 0.25, sustain = 0.3),
        ),
        (
            38,
            t!(; wave = "saw", filter = "low", cutoff = 250, resonance = 4, filter_key = 0.5,
                filter_env = 3.5, filter_decay = 0.18, filter_vel = 1, sub = 0.5, drive = 0.4),
        ),
        (
            39,
            t!(soft(1500.0, 0.5); wave = "fm", fm_index = 0.7, fm_env = 2.7, fm_decay = 0.15,
                fm_feedback = 0.2, fm_vel = 1.3, sub = 0.3, glide = 0.03, volume = 1.3),
        ),
        // jouset
        (
            40,
            t!(bowed(); vibrato = 14, cutoff = 2500, vibrato_delay = 0.45, vibrato_tone = 0.7,
                scoop = 15, drift = 3, spread = 0.15),
        ),
        (
            41,
            t!(bowed(); cutoff = 2000, vibrato_delay = 0.5, vibrato_tone = 0.6,
                scoop = 12, drift = 3, spread = 0.15),
        ),
        (
            42,
            t!(bowed(); cutoff = 1500, sub = 0.2, vibrato_delay = 0.55, vibrato_tone = 0.55,
                scoop = 10, drift = 3, spread = 0.15),
        ),
        (
            43,
            t!(bowed(); cutoff = 900, sub = 0.4, drive = 0.2, vibrato_delay = 0.65, vibrato_tone = 0.35,
                scoop = 8, drift = 3, spread = 0.15),
        ),
        (
            44,
            t!(bowed(); tremolo = 0.6, tremolo_rate = 9, vibrato_delay = 0.45, vibrato_tone = 0.35,
                scoop = 6, drift = 4, spread = 0.4),
        ),
        (
            45,
            t!(pluck(); decay = 0.3, release = 0.1, filter_env = 1.5, filter_decay = 0.15),
        ),
        // harppu
        (
            46,
            t!(string(); decay = 4.5, release = 0.8, strike = 0.3, hardness = 0.7, damp = 0.34, body = 0.15, volume = 0.42),
        ),
        (
            47,
            t!(pluck(); wave = "triangle", decay = 0.8, release = 0.3, filter = "none", sub = 0.3),
        ),
        // yhtyeet ja kuorot
        (
            48,
            t!(bowed(); vibrato_delay = 0.65, vibrato_tone = 0.45, scoop = 6, drift = 5, spread = 0.6),
        ),
        (
            49,
            t!(bowed(); attack = 0.25, vibrato_delay = 0.65, vibrato_tone = 0.45, scoop = 6,
                drift = 5, spread = 0.6),
        ),
        (
            50,
            t!(; detune = 16, cutoff = 2500, filter_env = 1, filter_decay = 0.5),
        ),
        (
            51,
            t!(; wave = "pulse25", pwm = 0.2, pwm_rate = 0.6, detune = 10),
        ),
        (52, t!(choir(); table = "a", volume = 0.96)),
        (
            53,
            t!(choir(); table = "o", table2 = "u", morph = 0.4, volume = 0.66),
        ),
        (
            54,
            t!(with(choir(), t!(; vibrato_delay = 0.2, drift = 2, spread = 0.3)); table = "a",
                table2 = "u", morph_env = 1, morph_decay = 0.8, volume = 1.11),
        ),
        (
            55,
            t!(; wave = "saw", attack = 0.002, decay = 0.4, sustain = 0, release = 0.2, sync = 2,
                sync_env = 2, sync_decay = 0.15, drive = 0.5, sub = 0.4, detune = 15),
        ),
        // vasket
        (56, t!(brass(); cutoff = 1300, volume = 1.15)),
        (57, t!(brass(); cutoff = 800, sub = 0.2, volume = 1.07)),
        (
            58,
            t!(brass(); cutoff = 450, sub = 0.4, drive = 0.15, volume = 0.74),
        ),
        (
            59,
            t!(with(brass(), t!(; wave = "pulse25", resonance = 1.5, filter_env = 0.5));
                cutoff = 1200, volume = 0.7),
        ),
        (
            60,
            t!(with(brass(), t!(; filter_env = 0.6)); cutoff = 550, attack = 0.05, volume = 1.03),
        ),
        (
            61,
            t!(soft(2500.0, 0.5); wave = "fm", detune = 12, fm_index = 1.7, fm_env = -1.3,
                fm_decay = 0.08, fm_feedback = 0.25, fm_vel = 1),
        ),
        (
            62,
            t!(; wave = "saw", detune = 10, cutoff = 700, resonance = 2, filter_env = 3,
                filter_decay = 0.3, filter_vel = 1),
        ),
        (
            63,
            t!(; wave = "pulse25", pwm = 0.2, pwm_rate = 0.7, cutoff = 900, resonance = 1.5,
                filter_env = 2, filter_decay = 0.4),
        ),
        // ruokopuhaltimet
        (
            64,
            t!(; pwm = 0.08, pwm_rate = 0.6, vibrato = 10, cutoff = 2500),
        ),
        (
            65,
            t!(; pwm = 0.08, pwm_rate = 0.6, vibrato = 10, cutoff = 2000),
        ),
        (
            66,
            t!(; pwm = 0.08, pwm_rate = 0.6, vibrato = 10, cutoff = 1500),
        ),
        (
            67,
            t!(; pwm = 0.08, pwm_rate = 0.6, vibrato = 8, cutoff = 1000, sub = 0.3),
        ),
        (68, t!(reed(); cutoff = 2200, resonance = 0.9)),
        (69, t!(reed(); cutoff = 1500, resonance = 0.8)),
        (70, t!(; cutoff = 900, sub = 0.3)),
        (71, t!(; wave = "square", cutoff = 1800, vibrato = 0)),
        // huilut
        (72, t!(; vibrato = 10, attack = 0.02)),
        (74, t!(; vibrato = 4)),
        (75, t!(; attack = 0.06, vibrato = 10)),
        (76, t!(; wave = "sine", vibrato = 6)),
        (77, t!(; vibrato = 18)),
        (78, t!(; wave = "sine", vibrato = 16)),
        (79, t!(; wave = "sine", vibrato = 8)),
        // leadit
        (
            81,
            t!(; wave = "saw", pwm = 0, sync = 1.8, sync_env = 1.5, sync_decay = 0.3, detune = 6),
        ),
        (82, t!(; vibrato = 20, pwm = 0)),
        (
            83,
            t!(; wave = "pulse12", filter_env = 3, filter_decay = 0.05),
        ),
        (84, t!(; wave = "saw", pwm = 0, drive = 0.6)),
        (
            85,
            t!(; wave = "table", table = "a", table2 = "e", morph = 0.3, pwm = 0, vibrato = 14,
                vibrato_delay = 0.15, vibrato_var = 0.5, cutoff = 6000, resonance = 0.707, filter_env = 0,
                volume = 1.25),
        ),
        (86, t!(; wave = "saw", pwm = 0, ring = 1.5, ring_mix = 0.5)),
        (87, t!(; wave = "saw", pwm = 0, sub = 0.6, drive = 0.4)),
        // padit
        (88, t!(; wave = "triangle", ring = 3, ring_mix = 0.2)),
        (89, t!(; cutoff = 800, detune = 16)),
        (
            90,
            t!(; wave = "pulse25", pwm = 0.25, pwm_rate = 0.5, detune = 10, filter_env = 1,
                filter_decay = 0.5),
        ),
        (
            91,
            t!(; wave = "pulse25", pwm = 0.3, pwm_rate = 0.3, cutoff = 1000),
        ),
        (92, t!(; cutoff = 1500, attack = 0.4)),
        (93, t!(; wave = "pulse25", ring = 2.5, ring_mix = 0.5)),
        (
            94,
            t!(; wave = "triangle", detune = 20, ring = 4, ring_mix = 0.15),
        ),
        (
            95,
            t!(; cutoff = 400, resonance = 3, filter_env = 4, filter_decay = 2.5),
        ),
        // efektit
        (
            96,
            t!(; wave = "sine", ring = 5.5, ring_mix = 0.4, decay = 1.0, sustain = 0),
        ),
        (
            97,
            t!(; wave = "saw", detune = 20, attack = 0.4, filter = "low", cutoff = 1000),
        ),
        (
            98,
            t!(soft(6000.0, 0.0); wave = "fm", fm_ratio = 3.5, fm_index = 1.3, fm_env = 1.3, fm_decay = 1, decay = 1.5,
                sustain = 0.1),
        ),
        (
            99,
            t!(; wave = "pulse25", pwm = 0.3, pwm_rate = 0.4, detune = 12),
        ),
        (
            100,
            t!(; wave = "saw", sync = 2, filter = "low", cutoff = 5000),
        ),
        (101, t!(; ring = 1.33, attack = 0.5)),
        (
            102,
            t!(; wave = "triangle", tremolo = 0.5, tremolo_rate = 3),
        ),
        (
            103,
            t!(; wave = "pulse25", sync = 3, sync_env = 2, sync_decay = 1.0),
        ),
        // kansansoittimet
        (
            104,
            t!(; wave = "pulse12", filter = "low", cutoff = 2500, resonance = 4, filter_env = 1.5,
                 filter_decay = 0.3, detune = 8),
        ),
        (105, t!(; wave = "pulse12", decay = 0.25, sustain = 0)),
        (
            106,
            t!(; wave = "pulse12", decay = 0.2, sustain = 0, filter = "low", cutoff = 2000, resonance = 2),
        ),
        (107, t!(; decay = 0.6, sustain = 0)),
        (
            108,
            t!(; wave = "sine", ring = 3, ring_mix = 0.25, decay = 0.4, sustain = 0),
        ),
        (
            109,
            t!(; wave = "pulse12", decay = 0.1, sustain = 0.9, detune = 10, sub = 0.3),
        ),
        (
            110,
            t!(bowed(); wave = "saw", attack = 0.05, decay = 0.2, sustain = 0.7, vibrato = 16,
                 filter = "low", cutoff = 2500, detune = 6, vibrato_delay = 0.45, vibrato_tone = 0.7, scoop = 15,
                 drift = 3, spread = 0.15),
        ),
        (
            111,
            t!(; wave = "pulse12", decay = 0.2, sustain = 0.7, vibrato = 14, filter = "low", cutoff = 3000),
        ),
        // lyömäsoittimet
        (
            112,
            t!(soft(7000.0, 0.0); wave = "fm", fm_ratio = 5.4, fm_index = 1, fm_env = 1.3, fm_decay = 0.4, decay = 0.6),
        ),
        (113, t!(; ring = 2.5, ring_mix = 0.4, decay = 0.3)),
        (114, t!(; ring = 2.9, ring_mix = 0.3, decay = 0.5)),
        (
            115,
            t!(; wave = "pulse12", decay = 0.05, filter = "band", cutoff = 1500, resonance = 2),
        ),
        (
            116,
            t!(; decay = 0.6, sub = 0.6, drive = 0.3, filter = "low", cutoff = 300),
        ),
        (
            117,
            t!(; decay = 0.4, sub = 0.3, filter = "low", cutoff = 800, filter_env = 2, filter_decay = 0.1),
        ),
        (
            118,
            t!(; wave = "sine", decay = 0.3, sub = 0.5, drive = 0.5),
        ),
        (
            119,
            t!(; wave = "noise", attack = 1.0, decay = 0.05, sustain = 0, release = 0.05,
                 filter = "high", cutoff = 3000),
        ),
        // ääniefektit
        (
            122,
            t!(; attack = 1.0, decay = 1.0, sustain = 0.6, release = 1.0),
        ),
        (
            123,
            t!(; wave = "sine", vibrato = 200, vibrato_rate = 12, decay = 0.2, sustain = 0.5),
        ),
        (
            124,
            t!(; wave = "square", ring = 1.25, sustain = 1, decay = 0),
        ),
        (
            125,
            t!(; sustain = 1, decay = 0, tremolo = 0.8, tremolo_rate = 12),
        ),
    ];
    // SID + FM -hybridit: runko SID-aallolla, isku tai liike FM:llä
    let hammer = t!(; fm_ratio = 1, fm_env = 1.2, fm_decay = 0.08);
    let pluck_fm = t!(; fm_ratio = 2, fm_env = 1.2, fm_decay = 0.05);
    let bass_fm = t!(; fm_ratio = 1, fm_env = 3, fm_decay = 0.05);
    let brass_fm = t!(; fm_vel = 0.8, fm_env = -0.5, fm_decay = 0.15);
    let mut hybrid: Vec<(i32, Map)> = vec![
        (0, hammer),
        (7, with(pluck_fm.clone(), t!(; fm_env = 2, fm_decay = 0.04))),
        (26, pluck_fm.clone()),
        (25, with(pluck_fm.clone(), t!(; fm_ratio = 3))),
        (28, with(pluck_fm.clone(), t!(; fm_decay = 0.03))),
        (35, bass_fm.clone()),
    ];
    for p in [36, 37] {
        hybrid.push((
            p,
            with(
                bass_fm.clone(),
                t!(; fm_ratio = 3, fm_env = 3, fm_decay = 0.03),
            ),
        ));
    }
    for p in [56, 57, 60] {
        hybrid.push((p, brass_fm.clone()));
    }
    hybrid.push((
        84,
        t!(; fm_vel = 1.5, fm_feedback = 0.15, fm_env = 1.5, fm_decay = 0.1),
    ));
    for (p, kw) in hybrid {
        match g.iter_mut().find(|(q, _)| *q == p) {
            Some((_, m)) => {
                for (k, v) in kw {
                    m.insert(k, v);
                }
            }
            None => g.push((p, kw)),
        }
    }
    g
}

/// General MIDI -ryhmä (soitin // 8): aalto, attack, decay, sustain, release, volume, vibrato
const GM_FAMILY: [(&str, f64, f64, f64, f64, f64, f64); 16] = [
    ("pulse25", 0.005, 0.35, 0.35, 0.2, 0.8, 0.0),
    ("triangle", 0.002, 0.4, 0.0, 0.2, 0.9, 0.0),
    ("square", 0.01, 0.1, 0.8, 0.08, 0.6, 0.0),
    ("pulse25", 0.003, 0.25, 0.3, 0.15, 0.8, 0.0),
    ("triangle", 0.005, 0.2, 0.75, 0.08, 1.0, 0.0),
    ("saw", 0.08, 0.3, 0.7, 0.3, 0.5, 12.0),
    ("saw", 0.06, 0.3, 0.7, 0.3, 0.5, 10.0),
    ("square", 0.03, 0.2, 0.7, 0.1, 0.6, 8.0),
    ("pulse25", 0.03, 0.2, 0.7, 0.1, 0.6, 10.0),
    ("triangle", 0.04, 0.2, 0.8, 0.12, 0.9, 14.0),
    ("square", 0.005, 0.2, 0.7, 0.1, 0.55, 12.0),
    ("saw", 0.3, 0.5, 0.7, 0.5, 0.4, 6.0),
    ("pulse12", 0.02, 0.3, 0.5, 0.3, 0.5, 0.0),
    ("pulse25", 0.003, 0.3, 0.3, 0.2, 0.8, 0.0),
    ("triangle", 0.002, 0.2, 0.0, 0.1, 0.9, 0.0),
    ("noise", 0.01, 0.3, 0.0, 0.2, 0.4, 0.0),
];

/// GM-ryhmän sointi: suodatin, rajataajuus, Q, seuranta, verho (okt), verhon kesto, voimakkuus (okt), detune
type Tone = (&'static str, f64, f64, f64, f64, f64, f64, f64);
const NO_FILTER: Tone = ("none", 5000.0, 0.707, 0.0, 0.0, 0.3, 0.0, 0.0);
const GM_TONE: [Tone; 16] = [
    ("low", 2500.0, 0.7, 0.5, 1.5, 0.4, 1.0, 0.0),
    NO_FILTER,
    ("low", 3000.0, 0.7, 0.5, 0.0, 0.3, 0.0, 6.0),
    ("low", 2000.0, 1.0, 0.5, 2.0, 0.25, 1.0, 0.0),
    NO_FILTER,
    ("low", 1800.0, 0.7, 0.7, 0.5, 0.3, 1.0, 10.0),
    ("low", 1500.0, 0.7, 0.7, 0.0, 0.3, 1.0, 12.0),
    ("low", 1200.0, 1.2, 0.7, 1.5, 0.25, 1.5, 6.0),
    ("low", 2500.0, 0.8, 0.5, 0.5, 0.2, 1.0, 0.0),
    NO_FILTER,
    ("low", 4000.0, 1.5, 0.5, 1.0, 0.3, 0.5, 8.0),
    ("low", 1200.0, 1.0, 0.5, 0.0, 0.3, 1.0, 14.0),
    NO_FILTER,
    NO_FILTER,
    NO_FILTER,
    NO_FILTER,
];

fn tone(m: &mut Map, t: Tone) {
    m.insert("filter", V::from(t.0));
    m.insert("cutoff", V::N(t.1));
    m.insert("resonance", V::N(t.2));
    m.insert("filter_key", V::N(t.3));
    m.insert("filter_env", V::N(t.4));
    m.insert("filter_decay", V::N(t.5));
    m.insert("filter_vel", V::N(t.6));
    m.insert("detune", V::N(t.7));
}

fn sid_default(m: &mut Map) {
    for (k, v) in [
        ("sub", 0.0),
        ("drive", 0.0),
        ("ring", 0.0),
        ("sync", 0.0),
        ("sync_env", 0.0),
        ("sync_decay", 0.3),
    ] {
        m.insert(k, V::N(v));
    }
    m.insert("arp", V::N(0.0));
    m.insert("glide", V::N(0.0));
}

fn extra_default(m: &mut Map) {
    m.insert("tremolo", V::N(0.0));
    m.insert("tremolo_rate", V::N(5.0));
    m.insert("ring_mix", V::N(1.0));
    m.insert("frame", V::N(1.0));
}

fn tail_defaults(m: &mut Map) {
    for (k, v) in [
        ("fm_ratio", 1.0),
        ("fm_index", 0.0),
        ("fm_env", 0.0),
        ("fm_decay", 0.5),
        ("fm_vel", 0.0),
        ("fm_feedback", 0.0),
        ("filter_expr", 0.0),
        ("vel_attack", 0.0),
        ("vibrato_delay", 0.0),
        ("vibrato_var", 0.0),
        ("vibrato_tone", 0.0),
        ("scoop", 0.0),
        ("scoop_time", 0.05),
        ("drift", 0.0),
        ("spread", 0.0),
    ] {
        m.insert(k, V::N(v));
    }
    m.insert("table", V::from("a"));
    m.insert("table2", V::from("none"));
    m.insert("morph", V::N(0.0));
    m.insert("morph_env", V::N(0.0));
    m.insert("morph_decay", V::N(0.5));
    m.insert("sweep", V::N(0.0));
    m.insert("mod_rate", V::N(0.0));
    m.insert("mod_shape", V::from("sine"));
    m.insert("morph_lfo", V::N(0.0));
    m.insert("filter_lfo", V::N(0.0));
    m.insert("unison", V::N(1.0));
    m.insert("unison_detune", V::N(0.0));
    m.insert("unison_width", V::N(0.0));
    m.insert("noise", V::N(0.0));
    m.insert("material", V::from("bell"));
    for (k, v) in [
        ("strike", 0.3),
        ("hardness", 0.6),
        ("scatter", 0.0),
        ("creak", 0.0),
        ("creak_var", 0.5),
        ("damp", 0.5),
        ("body", 0.0),
        ("stiff", 0.0),
        ("octave", 0.0),
        ("fm_hz", 0.0),
        ("decay_key", 0.0),
    ] {
        m.insert(k, V::N(v));
    }
}

fn programs() -> &'static Vec<(i32, Map)> {
    static P: OnceLock<Vec<(i32, Map)>> = OnceLock::new();
    P.get_or_init(gm_program)
}

/// Kanavan (`drums` = rumpukanava) GM-oletussoitin soittimella `program` (0–127, `None` = ei soitinvaihtoa).
pub(crate) fn default_instrument(program: Option<i32>, drums: bool, sid_piano: bool) -> Map {
    let mut m = Map::new();
    if drums {
        for (k, v) in [
            ("attack", 0.0),
            ("decay", 0.0),
            ("sustain", 0.0),
            ("release", 0.0),
            ("volume", 1.0),
            ("pan", 0.0),
        ] {
            m.insert(k, V::N(v));
        }
        m.insert("wave", V::from("drums"));
        m.insert("transpose", V::N(0.0));
        m.insert("vibrato", V::N(0.0));
        m.insert("vibrato_rate", V::N(5.5));
        m.insert("pwm", V::N(0.0));
        m.insert("pwm_rate", V::N(0.0));
        tone(&mut m, NO_FILTER);
        sid_default(&mut m);
        m.insert(
            "kit",
            V::from(match program {
                Some(ORCHESTRA_KIT) => "orchestra",
                Some(JAZZ_KIT) => "jazz",
                Some(BRUSH_KIT) => "brush",
                _ => "standard",
            }),
        );
        extra_default(&mut m);
        m.insert("reverb", V::N(0.25));
        tail_defaults(&mut m);
        return m;
    }
    let p = program.unwrap_or(0);
    let fam = (p / 8) as usize;
    let (w, a, d, s, r, vol, vib) = GM_FAMILY[fam];
    let lead = fam == 10;
    m.insert("wave", V::from(w));
    m.insert("attack", V::N(a));
    m.insert("decay", V::N(d));
    m.insert("sustain", V::N(s));
    m.insert("release", V::N(r));
    m.insert("volume", V::N(vol));
    m.insert("pan", V::N(0.0));
    m.insert("transpose", V::N(0.0));
    m.insert("vibrato", V::N(vib));
    m.insert("vibrato_rate", V::N(5.5));
    m.insert("pwm", V::N(if lead { 0.15 } else { 0.0 }));
    m.insert("pwm_rate", V::N(if lead { 0.8 } else { 0.0 }));
    tone(&mut m, GM_TONE[fam]);
    sid_default(&mut m);
    m.insert("drive", V::N(if fam == 4 { 0.35 } else { 0.0 }));
    m.insert("kit", V::from("standard"));
    extra_default(&mut m);
    let reverb = match fam {
        4 => 0.2,
        6 => 0.65,
        11 => 0.75,
        _ => 0.5,
    };
    m.insert("reverb", V::N(reverb));
    tail_defaults(&mut m);
    if p == 0 && !sid_piano {
        m.extend(piano());
    } else if let Some((_, kw)) = programs().iter().find(|(q, _)| *q == p) {
        for (k, v) in kw {
            m.insert(k, v.clone());
        }
    }
    m
}
