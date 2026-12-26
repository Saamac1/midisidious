//! Vertailu C-versioon: sama MIDI ja samat asetukset tools/render.py:llä (mid2c.py + midisidious.c)
//! ja tällä cratella. Tällä koneella tulos on tavu tavulta sama (sama libm); muualla sallitaan
//! pieni ero. Testi ohitetaan, jos python3:a tai C-kääntäjää ei ole.

use midisidious::{Banks, Mds, SongOptions, load_song};
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::Arc;

const ROOT: &str = concat!(env!("CARGO_MANIFEST_DIR"), "/..");

fn tools_available() -> bool {
    let ok = |c: &str, a: &str| {
        Command::new(c)
            .arg(a)
            .output()
            .map(|o| o.status.success())
            .unwrap_or(false)
    };
    ok("python3", "--version") && ok(&std::env::var("CC").unwrap_or("cc".into()), "--version")
}

fn tmp(name: &str) -> PathBuf {
    let d = Path::new(env!("CARGO_TARGET_TMPDIR")).join("vs_c");
    std::fs::create_dir_all(&d).unwrap();
    d.join(name)
}

/// 16-bittinen PCM kuten mdswav: taso 0,1, 4096 näytteen lohkot, enintään 600 s.
fn render_rust(mid: &Path, cfg: Option<&Path>, opt: &SongOptions) -> Vec<i16> {
    let data = std::fs::read(mid).unwrap();
    let cfg_path = cfg
        .map(|p| p.to_path_buf())
        .unwrap_or_else(|| PathBuf::from(format!("{}.cfg", mid.display())));
    let text = std::fs::read_to_string(cfg_path).ok();
    let name = mid.to_string_lossy();
    let song = load_song(&name, &data, text.as_deref(), &Banks::builtin(), opt).unwrap();
    let mut m = Mds::new(44100, 1);
    m.play(Some(Arc::new(song)));
    let mut out = Vec::new();
    let mut buf = vec![0.0f32; 4096 * 2];
    let mut frames = 0i64;
    while m.playing() && frames < 44100 * 600 {
        m.render(&mut buf, 0.1);
        out.extend(
            buf.iter()
                .map(|x| (x * 32767.0).round_ties_even() as i32 as i16),
        );
        frames += 4096;
    }
    out
}

fn render_c(mid: &Path, cfg: Option<&Path>, args: &[&str], tag: &str) -> Vec<i16> {
    let wav = tmp(&format!("{tag}-c.wav"));
    let mut cmd = Command::new("python3");
    cmd.arg(format!("{ROOT}/tools/render.py"))
        .arg(mid)
        .arg("-o")
        .arg(&wav);
    if let Some(c) = cfg {
        cmd.arg("--cfg").arg(c);
    }
    cmd.args(args);
    let o = cmd.output().unwrap();
    assert!(
        o.status.success(),
        "render.py: {}{}",
        String::from_utf8_lossy(&o.stdout),
        String::from_utf8_lossy(&o.stderr)
    );
    let bytes = std::fs::read(&wav).unwrap();
    bytes[44..]
        .as_chunks::<2>()
        .0
        .iter()
        .map(|b| i16::from_le_bytes(*b))
        .collect()
}

fn compare(tag: &str, mid: &Path, cfg: Option<&Path>, args: &[&str], opt: SongOptions) {
    let c = render_c(mid, cfg, args, tag);
    let r = render_rust(mid, cfg, &opt);
    assert_eq!(
        c.len(),
        r.len(),
        "{tag}: pituus eroaa (C {} / Rust {})",
        c.len(),
        r.len()
    );
    let diff = c.iter().zip(&r).filter(|(a, b)| a != b).count();
    let max = c
        .iter()
        .zip(&r)
        .map(|(a, b)| (*a as i32 - *b as i32).abs())
        .max()
        .unwrap_or(0);
    let rms = (c.iter().map(|x| (*x as f64).powi(2)).sum::<f64>() / c.len().max(1) as f64).sqrt();
    eprintln!(
        "{tag}: {} näytettä, rms {rms:.0}, eroja {diff}, suurin ero {max}",
        c.len()
    );
    assert!(rms > 50.0, "{tag}: hiljaista");
    if cfg!(all(target_os = "macos", target_arch = "x86_64")) {
        assert_eq!(diff, 0, "{tag}: Rust ja C eroavat");
    } else {
        assert!(max <= 64, "{tag}: suurin ero {max}");
    }
}

// ---- MIDI-tiedoston teko -----------------------------------------------------------------
fn vlq(mut n: u32, out: &mut Vec<u8>) {
    let mut b = vec![(n & 0x7F) as u8];
    n >>= 7;
    while n > 0 {
        b.push((n & 0x7F) as u8 | 0x80);
        n >>= 7;
    }
    b.reverse();
    out.extend(b);
}

/// Raita absoluuttisista tikeistä: [(tick, tavut)]
fn track(mut evs: Vec<(u32, Vec<u8>)>) -> Vec<u8> {
    evs.sort_by_key(|e| e.0);
    let mut body = Vec::new();
    let mut last = 0;
    for (t, b) in evs {
        vlq(t - last, &mut body);
        body.extend(b);
        last = t;
    }
    body.extend([0, 0xFF, 0x2F, 0]);
    let mut out = b"MTrk".to_vec();
    out.extend((body.len() as u32).to_be_bytes());
    out.extend(body);
    out
}

fn smf(tracks: Vec<Vec<u8>>, div: u16) -> Vec<u8> {
    let mut out = b"MThd".to_vec();
    out.extend(6u32.to_be_bytes());
    out.extend(1u16.to_be_bytes());
    out.extend((tracks.len() as u16).to_be_bytes());
    out.extend(div.to_be_bytes());
    for t in tracks {
        out.extend(t);
    }
    out
}

/// Kaikki GM-soittimet 15 kanavalla soitinvaihtoineen, rummut molemmilla seteillä,
/// ohjaimet (7, 10, 11, 64, 91, 120, 121, 123), taivutus ja tempomuutokset.
fn test_song() -> Vec<u8> {
    const Q: u32 = 480; // tikkejä neljännekselle
    let mut tracks = vec![track(vec![
        (0, vec![0xFF, 0x51, 3, 0x07, 0xA1, 0x20]),      // 120 bpm
        (8 * Q, vec![0xFF, 0x51, 3, 0x06, 0x1A, 0x80]),  // 150 bpm
        (14 * Q, vec![0xFF, 0x51, 3, 0x09, 0x27, 0xC0]), // 100 bpm
    ])];
    let chans: Vec<u8> = (0..16).filter(|c| *c != 9).collect();
    for (k, &ch) in chans.iter().enumerate() {
        let mut ev = Vec::new();
        let mut t = 0;
        let mut prog = k as u32;
        let mut step = 0;
        while prog < 128 {
            ev.push((t, vec![0xC0 | ch, prog as u8]));
            let base = 36 + ((prog * 7 + k as u32 * 5) % 48) as u8;
            let vel = 40 + ((prog * 13) % 87) as u8;
            // sointu ja melodia: kaksi nuottia yhtä aikaa, sitten kolmas ja sama nuotti uudestaan
            ev.push((t, vec![0x90 | ch, base, vel]));
            ev.push((t + 10, vec![0x90 | ch, base + 7, vel / 2 + 20]));
            ev.push((t + Q / 2, vec![0x80 | ch, base, 0]));
            ev.push((t + Q / 2, vec![0x90 | ch, base + 12, vel]));
            ev.push((t + 3 * Q / 4, vec![0x90 | ch, base + 12, 0])); // nuotti pois voimakkuudella 0
            ev.push((t + 3 * Q / 4 + 5, vec![0x90 | ch, base + 12, 100])); // sama nuotti uudelleen
            ev.push((t + Q, vec![0x80 | ch, base + 7, 64]));
            ev.push((t + Q + Q / 3, vec![0x80 | ch, base + 12, 64]));
            match step % 6 {
                0 => {
                    ev.push((t + 50, vec![0xB0 | ch, 64, 127])); // pedaali
                    ev.push((t + Q + Q / 2, vec![0xB0 | ch, 64, 0]));
                }
                1 => {
                    for i in 0..8 {
                        let v = (i * 1100).min(16383);
                        ev.push((
                            t + i * 40,
                            vec![0xE0 | ch, (v & 0x7F) as u8, (v >> 7) as u8],
                        ));
                    }
                    ev.push((t + Q, vec![0xE0 | ch, 0, 64]));
                }
                2 => {
                    for i in 0..6 {
                        ev.push((t + i * 60, vec![0xB0 | ch, 11, (127 - i * 20) as u8]));
                        ev.push((t + i * 60 + 5, vec![0xB0 | ch, 10, (i * 25) as u8]));
                    }
                }
                3 => {
                    ev.push((t, vec![0xB0 | ch, 7, 70]));
                    ev.push((t, vec![0xB0 | ch, 91, 20]));
                    ev.push((t + Q + 100, vec![0xB0 | ch, 121, 0]));
                }
                4 => {
                    ev.push((t + 30, vec![0xB0 | ch, 64, 100]));
                    ev.push((t + Q + 20, vec![0xB0 | ch, 123, 0]));
                    ev.push((t + Q + 200, vec![0xB0 | ch, 64, 0]));
                }
                _ => {
                    ev.push((t + Q + 300, vec![0xB0 | ch, 120, 0]));
                    ev.push((t + 40, vec![0xB0 | ch, 1, 64])); // ei käytössä: ohitetaan
                    ev.push((t + 60, vec![0xD0 | ch, 30])); // kanavapaine: ohitetaan
                }
            }
            t += 2 * Q;
            prog += chans.len() as u32;
            step += 1;
        }
        tracks.push(track(ev));
    }
    // rummut: vakiosetti, orkesterisetti (49) ja takaisin; pärinä ja yhtäaikaiset lyönnit
    let mut ev = Vec::new();
    let mut t = 0;
    for (kit, prog) in [(0, 0u8), (1, 48), (2, 25), (3, 32), (4, 40)] {
        ev.push((t, vec![0xC9, prog]));
        for n in 25..=82u8 {
            ev.push((t, vec![0x99, n, 60 + (n * 3) % 67]));
            ev.push((t + 30, vec![0x89, n, 0]));
            t += Q / 8;
        }
        for i in 0..16 {
            ev.push((t + i * 20, vec![0x99, 38, 50 + i as u8 * 4]));
        }
        t += Q;
        let _ = kit;
    }
    tracks.push(track(ev));
    smf(tracks, Q as u16)
}

const CFG_A: &str = "# testiasetukset
[song]
volume = 0.9
bass = 4
reverb = 0.25
room = 0.8
damping = 0.4

[DEFAULT]
release = 0.15   ; rivin lopun kommentti

[program 49]
attack = 0.2

[1]
arp = 20

[2]
wave = saw
glide = 0.08
sync = 2
sync_env = 2
sync_decay = 0.3

[3]
wave = table
table = digi
morph = 0.3
unison = 5
unison_detune = 20
unison_width = 0.8
mod_rate = 0.3
mod_shape = random
morph_lfo = 0.3
filter_lfo = 0.4
frame = 0

[4]
ring = 1.5
ring_mix = 0.4
tremolo = 0.3
bank = scifi

[5]
wave = noise

[6 program 41]
wave = fm
fm_index = 1.5
fm_feedback = 0.3
scoop = 20
drift = 6
spread = 0.5

[7]
wave = table
table = vocal
morph_env = 0.5
noise = 0.2
vibrato = 20
vibrato_delay = 0.2
vibrato_var = 0.5
vibrato_tone = 0.4

[8]
wave = modal
material = blade
strike = 0.2
hardness = 0.9
scatter = 0.6
noise = 0.2
decay = 1.2
vibrato = 10

[9]
wave = modal
material = plank
creak = 60
creak_var = 0.8
decay = 0.05
noise = 0.02

[11]
wave = string
decay = 2
damp = 0.4
body = 0.6
stiff = 0.5
octave = 0.4
noise = 0.2
scatter = 0.5
unison = 2
unison_detune = 6
vibrato = 15
drive = 0.4

[12]
wave = string
glide = 0.1
drift = 8
decay = 1

[10]
kit = orchestra
volume = 1.2
";

fn song_file() -> PathBuf {
    let p = tmp("testi.mid");
    std::fs::write(&p, test_song()).unwrap();
    p
}

fn cfg_file() -> PathBuf {
    let p = tmp("testi-a.cfg");
    std::fs::write(&p, CFG_A).unwrap();
    p
}

#[test]
fn merimies_is_the_same() {
    if !tools_available() {
        return;
    }
    compare(
        "merimies",
        &Path::new(ROOT).join("songs/merimies.mid"),
        None,
        &[],
        SongOptions::default(),
    );
}

#[test]
fn gm_bank_is_the_same() {
    if !tools_available() {
        return;
    }
    compare("gm", &song_file(), None, &[], SongOptions::default());
}

#[test]
fn scifi_bank_and_reverb_are_the_same() {
    if !tools_available() {
        return;
    }
    let opt = SongOptions {
        bank: Some("scifi".into()),
        reverb: Some(0.3),
        ..Default::default()
    };
    compare(
        "scifi",
        &song_file(),
        None,
        &["--bank", "scifi", "--reverb", "0.3"],
        opt,
    );
}

#[test]
fn fantasy_chiptune_and_popjazz_banks_are_the_same() {
    if !tools_available() {
        return;
    }
    for bank in ["fantasy", "chiptune", "popjazz"] {
        let opt = SongOptions {
            bank: Some(bank.into()),
            ..Default::default()
        };
        compare(bank, &song_file(), None, &["--bank", bank], opt);
    }
}

#[test]
fn settings_are_the_same() {
    if !tools_available() {
        return;
    }
    compare(
        "cfg",
        &song_file(),
        Some(&cfg_file()),
        &[],
        SongOptions::default(),
    );
}

/// Kiinteä FM-modulaattori: sini, liukuva saha ja Carsonin raja
#[test]
fn fixed_modulator_is_the_same() {
    if !tools_available() {
        return;
    }
    let cfg = tmp("testi-fm-hz.cfg");
    let text = "[1]\nwave = fm\nfm_index = 2\nfm_hz = 180\n\
                [2]\nwave = saw\nglide = 0.2\nfm_index = 1\nfm_hz = 47.5\n\
                [3]\nwave = fm\nfm_env = 20\nfm_decay = 0.04\nfm_hz = 8000\n";
    std::fs::write(&cfg, text).unwrap();
    compare(
        "fm-hz",
        &song_file(),
        Some(&cfg),
        &[],
        SongOptions::default(),
    );
}

/// Pehmeä nuija ja korkeat sävelet: kosketus lyhenee samoin kummassakin
#[test]
fn soft_mallet_is_the_same() {
    if !tools_available() {
        return;
    }
    let cfg = tmp("testi-nuija.cfg");
    let text = "[1]\nwave = modal\nmaterial = wood\nhardness = 0.2\ntranspose = 24\n\
                [2]\nwave = modal\nmaterial = blade\nhardness = 0.1\nscatter = 0.5\ntranspose = 12\n";
    std::fs::write(&cfg, text).unwrap();
    compare(
        "nuija",
        &song_file(),
        Some(&cfg),
        &[],
        SongOptions::default(),
    );
}

/// decay_key kielellä, kappaleella ja ADSR:llä; ylhäällä flyygeli ilman asetuksia
#[test]
fn decay_key_is_the_same() {
    if !tools_available() {
        return;
    }
    let cfg = tmp("testi-decay-key.cfg");
    let text = "[1]\nwave = string\ndecay = 3\ndecay_key = 0.7\noctave = 0.3\nunison = 2\n\
                [2]\nwave = modal\nmaterial = bar\ndecay_key = 1\n\
                [3]\nwave = saw\nsustain = 0.1\ndecay_key = 0.5\n[4]\nrelease = 0.4\n";
    std::fs::write(&cfg, text).unwrap();
    compare(
        "decay-key",
        &song_file(),
        Some(&cfg),
        &[],
        SongOptions::default(),
    );
}

#[test]
fn pop_kit_is_the_same() {
    if !tools_available() {
        return;
    }
    let cfg = tmp("testi-pop.cfg");
    std::fs::write(&cfg, "[10]\nkit = pop\n").unwrap();
    compare(
        "pop",
        &song_file(),
        Some(&cfg),
        &[],
        SongOptions::default(),
    );
}

#[test]
fn frame_mode_is_the_same() {
    if !tools_available() {
        return;
    }
    let opt = SongOptions {
        frame_rate: Some(50.0),
        frame_events: true,
        ..Default::default()
    };
    compare(
        "ruutu",
        &song_file(),
        Some(&cfg_file()),
        &["--frame-rate", "50", "--frame-events"],
        opt,
    );
}

/// GS-komennot: kanava 11 rummuiksi (väärä tarkistussumma), kanava 10 tavalliseksi, nollaus lopussa.
#[test]
fn gs_drum_channels_are_the_same() {
    if !tools_available() {
        return;
    }
    let gs = |hi: u8, lo: u8, v: u8| {
        vec![
            0xF0, 10, 0x41, 0x10, 0x42, 0x12, 0x40, hi, lo, v, 0x4F, 0xF7,
        ]
    };
    let mut ev = vec![
        (0, gs(0x00, 0x7F, 0)),
        (1, gs(0x1A, 0x15, 2)),
        (1, gs(0x10, 0x15, 0)),
        (2, vec![0xCA, 0]),
        (1900, vec![0xCA, 48]),
        (4000, gs(0x00, 0x7F, 0)),
    ];
    for (k, n) in [42u8, 44, 38, 36, 45, 57].into_iter().enumerate() {
        let t = 10 + 480 * k as u32;
        for ch in [9u8, 10] {
            ev.push((t, vec![0x90 | ch, n, 100]));
            ev.push((t + 200, vec![0x80 | ch, n, 0]));
        }
    }
    let data = smf(vec![track(ev)], 480);
    let song = load_song(
        "gs.mid",
        &data,
        None,
        &Banks::builtin(),
        &SongOptions::default(),
    )
    .unwrap();
    assert_eq!(song.inst[10].wave, midisidious::wave::DRUMS);
    assert_ne!(song.inst[9].wave, midisidious::wave::DRUMS);
    let mid = tmp("gs.mid");
    std::fs::write(&mid, data).unwrap();
    compare("gs", &mid, None, &[], SongOptions::default());
}
