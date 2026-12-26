//! Soitin ja kappale (midisidious.h: MusicInstrument, MusicSong, MusicEvent).
//! Siirretty C-versiosta e30f60a.

use crate::smf::{Beat, Track};

/// Soittimen aalto (MUS_*).
pub mod wave {
    pub const PULSE: u8 = 0;
    pub const TRIANGLE: u8 = 1;
    pub const SAW: u8 = 2;
    pub const SINE: u8 = 3;
    pub const NOISE: u8 = 4;
    pub const DRUMS: u8 = 5;
    pub const TABLE: u8 = 6;
    pub const MODAL: u8 = 7;
    pub const STRING: u8 = 8;
}

/// Modaalisynteesin materiaali (MUS_MAT_*).
pub mod material {
    pub const BELL: u8 = 0;
    pub const BAR: u8 = 1;
    pub const COIN: u8 = 2;
    pub const BLADE: u8 = 3;
    pub const WOOD: u8 = 4;
    pub const PLANK: u8 = 5;
    pub const GLASS: u8 = 6;
    pub const STONE: u8 = 7;
    /// Materiaalien määrä.
    pub const COUNT: usize = 8;
}

/// Soittimen suodatin (MUS_FILTER_*).
pub mod filter {
    pub const NONE: u8 = 0;
    pub const LOW: u8 = 1;
    pub const HIGH: u8 = 2;
    pub const BAND: u8 = 3;
}

/// Rumpusetti (MUS_KIT_*).
pub mod kit {
    pub const STANDARD: u8 = 0;
    pub const ORCHESTRA: u8 = 1;
    pub const JAZZ: u8 = 2;
    pub const BRUSH: u8 = 3;
    pub const POP: u8 = 4;
}

/// Tapahtuman laji (MEV_*).
pub mod ev {
    pub const OFF: u8 = 0;
    pub const ON: u8 = 1;
    pub const CC: u8 = 2;
    pub const BEND: u8 = 3;
    pub const PROGRAM: u8 = 4;
}

/// Kappaleen tapahtuma: ON/OFF: a = nuotti, b = voimakkuus; CC: a = ohjain, b = arvo;
/// BEND: a, b = 14-bittinen arvo (lsb, msb); PROGRAM: a = indeksi `Song::prog`-listaan.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Event {
    pub ms: u32,
    pub kind: u8,
    pub ch: u8,
    pub a: u8,
    pub b: u8,
}

/// Soitin. Kentät ja niiden merkitys ovat samat kuin C:n `MusicInstrument`issa.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Instrument {
    pub wave: u8,
    pub pw: f32,
    pub attack: f32,
    pub decay: f32,
    pub sustain: f32,
    pub release: f32,
    pub volume: f32,
    pub pan: f32,
    pub vib_rate: f32,
    pub vib_cents: f32,
    pub transpose: i32,
    pub pwm: f32,
    pub pwm_rate: f32,
    pub filter: u8,
    pub cutoff: f32,
    pub resonance: f32,
    pub filter_key: f32,
    pub filter_env: f32,
    pub filter_decay: f32,
    pub filter_vel: f32,
    pub detune: f32,
    pub sub: f32,
    pub drive: f32,
    pub ring: f32,
    pub sync: f32,
    pub sync_env: f32,
    pub sync_decay: f32,
    pub arp: f32,
    pub glide: f32,
    pub kit: u8,
    pub tremolo: f32,
    pub tremolo_rate: f32,
    pub ring_mix: f32,
    pub reverb: f32,
    pub frame_off: u8,
    pub fm_ratio: f32,
    pub fm_index: f32,
    pub fm_env: f32,
    pub fm_decay: f32,
    pub fm_vel: f32,
    pub fm_feedback: f32,
    pub filter_expr: f32,
    pub vel_attack: f32,
    pub vibrato_delay: f32,
    pub vibrato_var: f32,
    pub vibrato_tone: f32,
    pub scoop: f32,
    pub scoop_time: f32,
    pub drift: f32,
    pub spread: f32,
    pub table: u8,
    pub table2: u8,
    pub morph: f32,
    pub morph_env: f32,
    pub morph_decay: f32,
    pub sweep: u8,
    pub mod_rate: f32,
    pub mod_shape: u8,
    pub morph_lfo: f32,
    pub filter_lfo: f32,
    pub unison: u8,
    pub unison_detune: f32,
    pub unison_width: f32,
    pub noise: f32,
    pub material: u8,
    pub strike: f32,
    pub hardness: f32,
    pub scatter: f32,
    pub creak: f32,
    pub creak_var: f32,
    pub damp: f32,
    pub body: f32,
    pub stiff: f32,
    pub octave: f32,
    /// Hz: FM-modulaattorin kiinteä taajuus, ohittaa `fm_ratio`n; 0 = seuraa säveltä
    pub fm_hz: f32,
    /// 0..2: decay lyhenee korkeilla ja pitenee matalilla sävelillä (1 = puolittuu oktaavissa,
    /// C4 = `decay`)
    pub decay_key: f32,
}

impl Instrument {
    /// Soitin väliltä `self`…`to`: jokainen eroava luku arvotaan erikseen (`draw` antaa 0–1),
    /// joten tehosteen jokainen soitto saa oman sointinsa. Aalto, suodatin ja muut valinnat
    /// ovat `self`:n. `draw` kutsutaan vain eroaville luvuille.
    pub fn between(&self, to: &Instrument, mut draw: impl FnMut() -> f32) -> Instrument {
        let mut i = *self;
        macro_rules! lerp {
            ($($f:ident)*) => {$(
                if self.$f != to.$f {
                    i.$f = self.$f + (to.$f - self.$f) * draw();
                }
            )*};
        }
        lerp!(
            pw attack decay sustain release volume pan
            vib_rate vib_cents pwm pwm_rate cutoff resonance filter_key
            filter_env filter_decay filter_vel detune sub drive ring
            sync sync_env sync_decay arp glide tremolo tremolo_rate
            ring_mix reverb fm_ratio fm_index fm_env fm_decay fm_vel
            fm_feedback filter_expr vel_attack vibrato_delay vibrato_var vibrato_tone scoop
            scoop_time drift spread morph morph_env morph_decay mod_rate
            morph_lfo filter_lfo unison_detune unison_width noise
            strike hardness scatter creak creak_var damp body stiff octave fm_hz
            decay_key
        );
        if self.transpose != to.transpose {
            let d = (to.transpose - self.transpose) as f32;
            i.transpose = self.transpose + (d * draw()).round() as i32;
        }
        if self.unison != to.unison {
            let d = to.unison as f32 - self.unison as f32;
            i.unison = (self.unison as f32 + d * draw()).round() as u8;
        }
        i
    }
}

/// Kappale: tapahtumat ja soittimet.
#[derive(Clone, Debug, Default)]
pub struct Song {
    pub name: String,
    pub events: Vec<Event>,
    pub length_ms: u32,
    pub volume: f32,
    /// MIDI-kanavittain kappaleen alussa
    pub inst: [Instrument; 16],
    /// dB: alataajuuksien korostus (low shelf, 100 Hz), 0 = ei
    pub bass: f32,
    /// soitinvaihtojen (`ev::PROGRAM`) soittimet
    pub prog: Vec<Instrument>,
    /// 0..1: master-kaiun määrä (0 = pois)
    pub reverb: f32,
    pub room: f32,
    pub damping: f32,
    /// Hz: ruututila (0 = pois)
    pub frame_rate: f32,
    /// ms: silmukan alku `loop`-merkistä (MIDI marker), jos kappaleessa on sellainen
    pub loop_ms: Option<u32>,
    /// Iskut järjestyksessä. Ensimmäinen on ensimmäisen täyden tahdin alku: 0 tai `start`-merkki,
    /// jota edeltää kohotahti. Tyhjä, jos tiedostossa ei ole tahteja (SMPTE-aika).
    pub beats: Vec<Beat>,
    /// ms: tahtiviiva, johon kappale päättyy. Vajaa viimeinen tahti täydentyy tauolla, ja raidan
    /// loppu voi pidentää kappaletta tahdeilla, joissa ei soi mitään.
    pub bars_end: f64,
    /// Iskua (neljännestä) minuutissa kappaleen alussa
    pub tempo: f32,
    /// Kappaleen äänipankki asetuksista (`bank`), jos se on valittu
    pub bank: Option<String>,
    /// Raidat, joilla on nuotteja, ja niiden kanavat (`Mds::set_heard` ja `Mds::set_vary`)
    pub tracks: Vec<Track>,
}
