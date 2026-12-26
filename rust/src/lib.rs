//! midisidious – MIDI-kappaleet chiptune-äänillä, ohjelmallisesti (Rust-versio).
//!
//! Tämä on saman repon C-version (`src/midisidious.c`, `tools/mid2c.py`) siirto Rustiin.
//! Ääni lasketaan samoin kuin C:ssä, ja kappaleet luetaan suoraan MIDI- ja
//! `.mid.cfg`-tiedostoista (C-versiossa ne muunnetaan käännösvaiheessa C-dataksi).
//! Ei riippuvuuksia, ei säikeitä eikä tiedostojärjestelmää; soiton aikana ei varata muistia.
//!
//! ```no_run
//! use midisidious::{Banks, Mds, SongOptions, load_song};
//! use std::sync::Arc;
//! let mid = std::fs::read("songs/merimies.mid").unwrap();
//! let cfg = std::fs::read_to_string("songs/merimies.mid.cfg").ok();
//! let song = load_song("merimies.mid", &mid, cfg.as_deref(), &Banks::builtin(), &SongOptions::default()).unwrap();
//! let mut m = Mds::new(44100, 1);
//! m.play(Some(Arc::new(song)));
//! let mut buf = vec![0.0f32; 2 * 4096];
//! while m.playing() {
//!     m.render(&mut buf, 0.1);
//! }
//! ```
//!
//! Siirretty C-versiosta: d78e251 (ks. README.md).

// Vakiot ja laskut ovat samat kuin C:ssä (3.14159265358979f, 1.41421f …), jotta tulos pysyy samana.
#![allow(
    clippy::approx_constant,
    clippy::excessive_precision,
    clippy::manual_clamp,
    clippy::manual_is_multiple_of,
    clippy::manual_range_contains,
    clippy::needless_range_loop,
    clippy::type_complexity,
    clippy::too_many_arguments
)]

mod cfg;
mod gm;
mod inst;
mod math;
mod mds;
mod phys;
mod smf;
mod wavetable;

pub use cfg::{Banks, SongOptions, instrument, load_song};
pub use inst::{Event, Instrument, Song, ev, filter, kit, material, wave};
pub use mds::{Mds, STRINGS, VOICES};
pub use smf::{Beat, Track};

/// C-version commit, josta tämä on siirretty.
pub const PORTED_FROM: &str = "d78e251";
