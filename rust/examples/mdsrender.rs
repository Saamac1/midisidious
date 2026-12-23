//! mdsrender – MIDI-tiedosto WAV-tiedostoksi (kuten tools/render.py ja mdswav):
//!
//!     cargo run --release --example mdsrender -- KAPPALE.mid [-o ulos.wav] [--cfg oma.cfg]
//!         [--level 0.1] [--bank scifi] [--reverb R] [--room R] [--damping D]
//!         [--frame-rate HZ] [--frame-events]
//!
//! Asetukset luetaan MIDIn vierestä (KAPPALE.mid.cfg), ellei --cfg anna muuta.

use midisidious::{Banks, Mds, SongOptions, load_song};
use std::io::Write;
use std::sync::Arc;

fn fail(msg: &str) -> ! {
    eprintln!("mdsrender: {msg}");
    std::process::exit(1);
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let mut midi = None;
    let mut out = None;
    let mut cfg = None;
    let mut level = 0.1f32;
    let mut opt = SongOptions::default();
    let mut i = 0;
    let num = |s: Option<&String>, what: &str| -> f64 {
        s.and_then(|s| s.parse().ok())
            .unwrap_or_else(|| fail(&format!("{what} tarvitsee luvun")))
    };
    while i < args.len() {
        let a = args[i].as_str();
        let next = args.get(i + 1);
        match a {
            "-o" => {
                out = next.cloned();
                i += 1;
            }
            "--cfg" => {
                cfg = next.cloned();
                i += 1;
            }
            "--level" => {
                level = num(next, a) as f32;
                i += 1;
            }
            "--bank" => {
                opt.bank = next.cloned();
                i += 1;
            }
            "--reverb" => {
                opt.reverb = Some(num(next, a));
                i += 1;
            }
            "--room" => {
                opt.room = Some(num(next, a));
                i += 1;
            }
            "--damping" => {
                opt.damping = Some(num(next, a));
                i += 1;
            }
            "--frame-rate" => {
                opt.frame_rate = Some(num(next, a));
                i += 1;
            }
            "--frame-events" => opt.frame_events = true,
            _ if midi.is_none() && !a.starts_with('-') => midi = Some(a.to_string()),
            _ => fail(&format!("tuntematon argumentti {a}")),
        }
        i += 1;
    }
    let Some(midi) = midi else {
        fail("käyttö: mdsrender KAPPALE.mid [-o ulos.wav] [--cfg oma.cfg] [--level 0.1] …")
    };
    let data = std::fs::read(&midi).unwrap_or_else(|e| fail(&format!("{midi}: {e}")));
    let cfg_path = cfg.clone().unwrap_or_else(|| {
        let (new, old) = (format!("{midi}.cfg"), format!("{midi}.himmeli.cfg"));
        if !std::path::Path::new(&new).is_file() && std::path::Path::new(&old).is_file() {
            eprintln!("mdsrender: varoitus: {old} on vanha nimi, uusi on {new}");
            return old;
        }
        new
    });
    let cfg_text = match std::fs::read_to_string(&cfg_path) {
        Ok(t) => Some(t),
        Err(_) if cfg.is_none() => None,
        Err(e) => fail(&format!("{cfg_path}: {e}")),
    };
    let song = load_song(&midi, &data, cfg_text.as_deref(), &Banks::builtin(), &opt)
        .unwrap_or_else(|e| fail(&e));
    let out = out.unwrap_or_else(|| {
        let base = midi.strip_suffix(".mid").unwrap_or(&midi);
        format!("{base}.wav")
    });
    let rate = 44100;
    let mut m = Mds::new(rate, 1);
    m.play(Some(Arc::new(song)));
    let mut pcm: Vec<u8> = Vec::new();
    let mut buf = vec![0.0f32; 4096 * 2];
    let (mut frames, mut clipped, mut sum, mut peak) = (0i64, 0i64, 0f64, 0f32);
    while m.playing() && frames < rate as i64 * 600 {
        m.render(&mut buf, level);
        for &x in &buf {
            peak = peak.max(x.abs());
            if x.abs() >= 0.999 {
                clipped += 1;
            }
            sum += x as f64 * x as f64;
            let s = (x * 32767.0).round_ties_even() as i32 as i16;
            pcm.extend_from_slice(&s.to_le_bytes());
        }
        frames += 4096;
    }
    let mut f = std::fs::File::create(&out).unwrap_or_else(|e| fail(&format!("{out}: {e}")));
    let len = pcm.len() as u32;
    let mut h = Vec::new();
    h.extend_from_slice(b"RIFF");
    h.extend_from_slice(&(36 + len).to_le_bytes());
    h.extend_from_slice(b"WAVEfmt ");
    h.extend_from_slice(&16u32.to_le_bytes());
    h.extend_from_slice(&1u16.to_le_bytes());
    h.extend_from_slice(&2u16.to_le_bytes());
    h.extend_from_slice(&(rate as u32).to_le_bytes());
    h.extend_from_slice(&(rate as u32 * 4).to_le_bytes());
    h.extend_from_slice(&4u16.to_le_bytes());
    h.extend_from_slice(&16u16.to_le_bytes());
    h.extend_from_slice(b"data");
    h.extend_from_slice(&len.to_le_bytes());
    f.write_all(&h)
        .and_then(|_| f.write_all(&pcm))
        .unwrap_or_else(|e| fail(&format!("{out}: {e}")));
    println!(
        "{out}: {:.1} s, huippu {peak:.2}, rms {:.3}, leikkautuneita näytteitä {clipped}",
        frames as f64 / rate as f64,
        (sum / (frames as f64 * 2.0)).sqrt()
    );
}
