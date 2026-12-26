//! Rajapinta: soitto, hiljennys, silmukka, yksittäiset nuotit ja asetusten virheet.

use midisidious::{
    Banks, Event, Instrument, Mds, Song, SongOptions, ev, instrument, load_song, material, wave,
};
use std::sync::Arc;

fn inst(w: u8) -> Instrument {
    Instrument {
        wave: w,
        pw: 0.25,
        attack: 0.005,
        decay: 0.1,
        sustain: 0.6,
        release: 0.05,
        volume: 1.0,
        ..Default::default()
    }
}

/// tests/test_mds.c: test_song (C4, A4, bassorumpu, pedaali)
fn test_song() -> Song {
    let e = |ms, kind, ch, a, b| Event { ms, kind, ch, a, b };
    let mut s = Song {
        name: "testi".into(),
        events: vec![
            e(0, ev::ON, 0, 60, 100),
            e(0, ev::ON, 9, 36, 100),
            e(0, ev::CC, 0, 64, 127),
            e(100, ev::ON, 1, 69, 90),
            e(200, ev::OFF, 0, 60, 0),
            e(220, ev::OFF, 1, 69, 0),
            e(400, ev::CC, 0, 64, 0),
        ],
        length_ms: 400,
        volume: 1.0,
        ..Default::default()
    };
    for c in 0..16 {
        s.inst[c] = inst(if c == 9 { wave::DRUMS } else { wave::PULSE });
    }
    s.inst[1].wave = wave::TRIANGLE;
    s.inst[1].vib_cents = 20.0;
    s.inst[1].vib_rate = 5.0;
    s
}

fn run(m: &mut Mds, frames: usize) -> f32 {
    let mut buf = vec![0.0; frames * 2];
    m.render(&mut buf, 0.1);
    buf.iter().fold(0.0f32, |a, x| a.max(x.abs()))
}

#[test]
fn a_song_plays_and_ends_by_itself() {
    let mut m = Mds::new(44100, 21);
    run(&mut m, 4410);
    assert!(!m.playing());
    m.play(Some(Arc::new(test_song())));
    assert!(m.playing());
    run(&mut m, 441 * 5);
    assert_eq!(m.voices(), 3);
    run(&mut m, 441 * 14);
    assert_eq!(m.voices(), 3);
    run(&mut m, 441 * 13);
    assert_eq!(m.voices(), 2, "pedaali pitää nuotin, rummun runko soi");
    run(&mut m, 441 * 10);
    assert_eq!(m.voices(), 2);
    run(&mut m, 441 * 15);
    assert_eq!(m.voices(), 0);
    run(&mut m, 10);
    assert!(!m.playing());
}

#[test]
fn stop_fades_out() {
    let mut m = Mds::new(44100, 1);
    m.play(Some(Arc::new(test_song())));
    run(&mut m, 441);
    m.stop(0.05);
    assert!(m.playing());
    run(&mut m, 441 * 6);
    assert!(!m.playing());
    m.play(Some(Arc::new(test_song())));
    m.stop(0.0);
    assert!(!m.playing());
}

#[test]
fn a_looped_song_goes_on() {
    let mut m = Mds::new(44100, 1);
    m.play(Some(Arc::new(test_song())));
    m.set_loop(Some(0));
    run(&mut m, 44100 * 2);
    assert!(m.playing());
    assert!(m.position_ms() < 500, "kohta {} ms", m.position_ms());
    assert!(run(&mut m, 4410) > 0.01);
    m.set_loop(None);
    run(&mut m, 44100);
    assert!(!m.playing());
}

#[test]
fn notes_play_without_a_song() {
    let mut m = Mds::without_reverb(44100, 1, 8);
    assert!(!m.playing());
    let lead = inst(wave::SAW);
    m.note_on(0, &lead, 72, 100);
    m.note_on(1, &inst(wave::DRUMS), 38, 110);
    assert!(m.playing());
    assert!(run(&mut m, 2205) > 0.01);
    m.note_off(0, 72);
    run(&mut m, 44100);
    assert_eq!(m.voices(), 0);
    assert!(!m.playing());
    // kappale ja nuotit eivät sotkeudu: play() lopettaa nuotit
    m.note_on(0, &lead, 60, 100);
    m.play(None);
    assert!(!m.playing());
}

#[test]
fn a_gm_instrument_comes_from_a_one_note_song() {
    // pieni MIDI: soitin 9 (kellopeli) kanavalla 1
    let mut mid = b"MThd\0\0\0\x06\0\0\0\x01\x01\xe0MTrk".to_vec();
    let body = [
        0u8, 0xC0, 9, 0, 0x90, 72, 100, 0x83, 0x60, 0x80, 72, 0, 0, 0xFF, 0x2F, 0,
    ];
    mid.extend((body.len() as u32).to_be_bytes());
    mid.extend(body);
    let s = load_song(
        "kello.mid",
        &mid,
        None,
        &Banks::builtin(),
        &SongOptions::default(),
    )
    .unwrap();
    assert_eq!(s.name, "kello");
    assert_eq!(s.inst[0].wave, wave::MODAL, "kellopeli on metallitanko");
    assert_eq!(s.inst[0].material, material::BAR);
    assert_eq!(s.events.len(), 2);
    assert_eq!(s.events[1].ms, 500);
}

fn one_note() -> Vec<u8> {
    let mut mid = b"MThd\0\0\0\x06\0\0\0\x01\x01\xe0MTrk".to_vec();
    let body = [
        0u8, 0xFF, 0x06, 4, b'l', b'o', b'o', b'p', 0, 0x90, 60, 100, 0x83, 0x60, 0x80, 60, 0, 0,
        0xFF, 0x2F, 0,
    ];
    mid.extend((body.len() as u32).to_be_bytes());
    mid.extend(body);
    mid
}

#[test]
fn a_loop_marker_is_read() {
    let s = load_song(
        "a.mid",
        &one_note(),
        None,
        &Banks::builtin(),
        &SongOptions::default(),
    )
    .unwrap();
    assert_eq!(s.loop_ms, Some(0));
}

#[test]
fn settings_errors_tell_the_line() {
    let banks = Banks::builtin();
    let load = |cfg: &str| {
        load_song(
            "a.mid",
            &one_note(),
            Some(cfg),
            &banks,
            &SongOptions::default(),
        )
    };
    let e = load("[1]\nwave = saw\ncutoff = 5\n").unwrap_err();
    assert_eq!(e, "a.mid.cfg:3: [1] cutoff = 5 ei ole välillä 20.0–20000.0");
    let e = load("[song]\nbank = ei\n").unwrap_err();
    assert!(
        e.starts_with(
            "a.mid.cfg:2: [song] tuntematon bank = ei (on: chiptune, fantasy, gm, popjazz, scifi)"
        ),
        "{e}"
    );
    let e = load("[17]\n").unwrap_err();
    assert!(e.contains("tuntematon osio [17]"), "{e}");
    let e = load("[1]\nwave = saw\nwave = sine\n").unwrap_err();
    assert!(e.contains(":3: [1] wave on jo rivillä 2"), "{e}");
    let e = load("[1]\nleveys = 3\n").unwrap_err();
    assert!(e.contains(":2: [1] tuntematon asetus leveys"), "{e}");
    let e = load("[1 program 3]\nbank = scifi\n").unwrap_err();
    assert!(e.contains("bank valitaan"), "{e}");
    let e = load("[song]\nframe_events = 1\n").unwrap_err();
    assert!(e.contains("frame_events tarvitsee ruututilan"), "{e}");
    assert!(
        load("[1]\nsync = 0.5\n")
            .unwrap_err()
            .contains("0 (ei) tai 1–16")
    );
    assert!(load("[3 program 49]\nattack = 1 # kommentti\n").is_ok());
}

#[test]
fn a_broken_midi_is_an_error() {
    let banks = Banks::builtin();
    let opt = SongOptions::default();
    assert!(
        load_song("x.mid", b"RIFF", None, &banks, &opt)
            .unwrap_err()
            .contains("MThd puuttuu")
    );
    let mut mid = one_note();
    mid.truncate(mid.len() - 6);
    assert!(
        load_song("x.mid", &mid, None, &banks, &opt)
            .unwrap_err()
            .contains("raita 1")
    );
}

#[test]
fn a_song_starts_from_a_point() {
    let mut m = Mds::new(44100, 1);
    m.play_from(Some(Arc::new(test_song())), 150);
    assert_eq!(m.position_ms(), 150);
    run(&mut m, 441);
    assert_eq!(m.voices(), 0, "nuotit ennen kohtaa ohitetaan");
    m.play_from(Some(Arc::new(test_song())), 100);
    run(&mut m, 441);
    assert_eq!(m.voices(), 1, "A4 alkaa kohdassa 100 ms");
}

#[test]
fn sections_after_the_file_win() {
    let banks = Banks::builtin();
    let opt = SongOptions {
        sections: vec![
            (
                "1".into(),
                7,
                vec![
                    ("wave".into(), "saw".into()),
                    ("Volume".into(), "0.5".into()),
                ],
            ),
            ("song".into(), 8, vec![("reverb".into(), "0.3".into())]),
        ],
        ..Default::default()
    };
    let s = load_song(
        "a.mid",
        &one_note(),
        Some("[1]\nwave = sine\nattack = 0.5\n"),
        &banks,
        &opt,
    )
    .unwrap();
    assert_eq!(s.inst[0].wave, wave::SAW);
    assert_eq!(s.inst[0].attack, 0.5);
    assert_eq!(s.inst[0].volume, 0.5);
    assert_eq!(s.reverb, 0.3);
    let bad = SongOptions {
        sections: vec![("1".into(), 9, vec![("leveys".into(), "2".into())])],
        ..Default::default()
    };
    let e = load_song("a.mid", &one_note(), None, &banks, &bad).unwrap_err();
    assert!(e.contains(":9: [1] tuntematon asetus leveys"), "{e}");
}

#[test]
fn an_instrument_without_a_song() {
    let banks = Banks::builtin();
    let gm = midisidious::instrument(Some(9), false, None, &[], &banks, "x", 1).unwrap();
    assert_eq!(gm.wave, wave::MODAL, "glockenspiel is a metal bar");
    let old =
        midisidious::instrument(Some(9), false, Some("chiptune"), &[], &banks, "x", 1).unwrap();
    assert_eq!(old.wave, wave::SINE, "the FM glockenspiel lives on");
    let harp = midisidious::instrument(Some(46), false, None, &[], &banks, "x", 1).unwrap();
    assert!(harp.wave == wave::STRING && harp.noise > 0.0);
    let keys = [("wave".to_string(), "triangle".to_string())];
    let tri = midisidious::instrument(Some(46), false, None, &keys, &banks, "x", 1).unwrap();
    assert_eq!(tri.noise, 0.0, "a pluck's noise stays with the string");
    let keys = [
        ("wave".to_string(), "saw".to_string()),
        ("release".into(), "1.5".into()),
    ];
    let mine = midisidious::instrument(Some(9), false, None, &keys, &banks, "x", 1).unwrap();
    assert_eq!((mine.wave, mine.release), (wave::SAW, 1.5));
    let scifi =
        midisidious::instrument(Some(0), false, Some("scifi"), &[], &banks, "x", 1).unwrap();
    assert_ne!(
        scifi,
        midisidious::instrument(Some(0), false, None, &[], &banks, "x", 1).unwrap()
    );
    let kit = [("kit".to_string(), "orchestra".to_string())];
    let drums = midisidious::instrument(None, true, None, &kit, &banks, "x", 1).unwrap();
    assert_eq!(drums.wave, wave::DRUMS);
    let e = midisidious::instrument(
        None,
        false,
        None,
        &[("cutoff".into(), "5".into())],
        &banks,
        "g.rlml",
        7,
    );
    assert!(e.unwrap_err().starts_with("g.rlml:7: [1] cutoff = 5"));
    let e = midisidious::instrument(None, false, Some("ei"), &[], &banks, "g.rlml", 7);
    assert!(e.unwrap_err().contains("tuntematon äänipankki ei"));
}

/// Yhden kanavan perustaajuus nollakohdista.
fn hz(x: &[f32], rate: f32) -> f32 {
    let up = x.windows(2).filter(|w| w[0] <= 0.0 && w[1] > 0.0).count();
    up as f32 * rate / x.len() as f32
}

#[test]
fn tune_goes_beyond_the_bend_range() {
    let keys = [
        ("wave", "sine"),
        ("fm_index", "0"),
        ("fm_env", "0"),
        ("fm_vel", "0"),
    ]
    .map(|(k, v)| (k.to_string(), v.to_string()));
    let sine = instrument(Some(80), false, None, &keys, &Banks::builtin(), "t", 1).unwrap();
    let mut m = Mds::without_reverb(44100, 1, 8);
    m.start_free();
    m.tune(0, 12.0);
    m.note_on(0, &sine, 69, 100);
    let take = |m: &mut Mds| -> Vec<f32> {
        (0..22050)
            .map(|_| {
                let mut c = [[0.0; 2]; 16];
                m.sample_channels(&mut c);
                assert_eq!(c[1], [0.0; 2]);
                c[0][0]
            })
            .collect()
    };
    let a = hz(&take(&mut m), 44100.0);
    m.tune(0, -12.0);
    let b = hz(&take(&mut m), 44100.0);
    assert!(
        (a - 880.0).abs() < 12.0 && (b - 220.0).abs() < 8.0,
        "{a} {b}"
    );
    assert!(m.channel_active(0) && !m.channel_active(1));
    m.note_off(0, 69);
    take(&mut m);
    take(&mut m);
    m.start_free();
    assert!(!m.channel_active(0));
}

#[test]
fn channels_sum_to_the_mix() {
    let b = Banks::builtin();
    let i = instrument(Some(48), false, None, &[], &b, "t", 1).unwrap();
    let d = instrument(None, true, None, &[], &b, "t", 1).unwrap();
    let make = || {
        let mut m = Mds::without_reverb(44100, 5, 8);
        m.note_on(0, &i, 60, 100);
        m.note_on(3, &d, 38, 100);
        m
    };
    let (mut a, mut c) = (make(), make());
    for _ in 0..4410 {
        let (mut l, mut r) = (0.0, 0.0);
        a.sample(&mut l, &mut r);
        let mut o = [[0.0f32; 2]; 16];
        c.sample_channels(&mut o);
        let s: f32 = o.iter().map(|x| x[0]).sum();
        assert!((s - l).abs() < 1e-5, "{s} {l}");
    }
}

#[test]
fn between_draws_only_what_differs() {
    let b = Banks::builtin();
    let k = |v: &str| [("release".to_string(), v.to_string())];
    let lo = instrument(Some(9), false, None, &k("0.2"), &b, "t", 1).unwrap();
    let hi = instrument(Some(9), false, None, &k("0.6"), &b, "t", 1).unwrap();
    let mut n = 0;
    let m = lo.between(&hi, || {
        n += 1;
        0.5
    });
    assert_eq!(n, 1);
    assert!((m.release - 0.4).abs() < 1e-6 && m.wave == lo.wave && m.decay == lo.decay);
}

/// Kielet: vähän linjoja riittää (hiljaisin väistyy), ja syvä viritys pysyy vakaana.
#[test]
fn strings_share_their_lines() {
    let banks = Banks::builtin();
    let harp = instrument(Some(46), false, None, &[], &banks, "x", 1).unwrap();
    let mut m = Mds::without_reverb(44100, 3, 12).with_strings(4);
    for n in 0..10 {
        m.note_on(0, &harp, 50 + n, 100);
        m.sample(&mut 0.0, &mut 0.0);
    }
    assert_eq!(m.voices(), 4);
    m.start_free();
    m.note_on(0, &harp, 84, 100);
    let mut peak = 0.0f32;
    for i in 0..44100 {
        m.tune(0, -48.0 * i as f32 / 44100.0);
        let (mut l, mut r) = (0.0, 0.0);
        m.sample(&mut l, &mut r);
        assert!(l.is_finite() && r.is_finite());
        peak = peak.max(l.abs());
    }
    assert!(peak > 0.05 && peak < 3.0, "{peak}");
}

#[test]
fn a_muted_track_keeps_the_songs_length() {
    let load = |mute: Vec<(usize, u8)>| {
        let opt = SongOptions {
            mute,
            ..Default::default()
        };
        load_song("a.mid", &one_note(), None, &Banks::builtin(), &opt).unwrap()
    };
    assert_eq!(
        load(vec![(0, 1), (1, 0)]).events.len(),
        2,
        "muu raita tai kanava"
    );
    let s = load(vec![(0, 0)]);
    assert!(s.events.is_empty());
    assert_eq!(s.length_ms, 500);
}

/// Ulkoinen ääni soi kappaleessa, pitää sen käynnissä ja hiljenee sen mukana.
#[test]
fn an_outside_voice_goes_with_the_song() {
    let mut m = Mds::new(44100, 21);
    m.play(Some(Arc::new(test_song())));
    m.hold(true);
    run(&mut m, 44100);
    assert!(m.playing(), "pidetty");
    assert_eq!(m.position(), 44100);
    let one = |m: &mut Mds| {
        let (mut l, mut r) = (0.0, 0.0);
        m.sample_with(&mut l, &mut r, [1.0, 0.5]);
        (l, r)
    };
    assert_eq!(one(&mut m), (1.0, 0.5));
    m.stop(1.0);
    run(&mut m, 22050);
    let (l, _) = one(&mut m);
    assert!((l - 0.5).abs() < 0.01, "{l}");
    m.play(Some(Arc::new(test_song())));
    m.hold(true);
    run(&mut m, 44100);
    m.hold(false);
    run(&mut m, 10);
    assert!(!m.playing());
}

#[test]
fn a_loop_goes_on_over_silence_at_its_end() {
    let mut song = test_song();
    song.length_ms = 2000;
    let mut m = Mds::new(44100, 21);
    m.play(Some(Arc::new(song)));
    m.set_loop(Some(0));
    run(&mut m, 44100 * 2 + 4410);
    assert!(m.playing());
    assert_eq!(m.position_ms(), 100);
}

#[test]
fn a_bank_picks_the_kit_unless_the_song_does() {
    use midisidious::kit;
    let banks = Banks::builtin();
    let get = |prog, bank, set: Option<&str>| {
        let keys: Vec<_> = set
            .iter()
            .map(|k| ("kit".to_string(), k.to_string()))
            .collect();
        midisidious::instrument(prog, true, bank, &keys, &banks, "x", 1)
            .unwrap()
            .kit
    };
    assert_eq!(get(None, Some("popjazz"), None), kit::POP);
    assert_eq!(get(Some(0), Some("popjazz"), None), kit::POP);
    assert_eq!(get(Some(32), Some("popjazz"), None), kit::JAZZ);
    assert_eq!(get(Some(40), Some("popjazz"), None), kit::BRUSH);
    assert_eq!(get(None, Some("popjazz"), Some("standard")), kit::STANDARD);
    assert_eq!(get(None, Some("scifi"), None), kit::STANDARD);
}

#[test]
fn the_gm_bank_has_a_name() {
    let mut mid = one_note();
    let note = [0, 0x90, 60, 100];
    let at = mid.windows(4).position(|w| w == note).unwrap();
    mid.splice(at..at, [0, 0xC0, 48]); // ennen nuottia: soitinvaihto 49 (jousisto)
    let len = (mid.len() - 22) as u32;
    mid[18..22].copy_from_slice(&len.to_be_bytes());
    let banks = Banks::builtin();
    let load = |cfg| {
        load_song("a.mid", &mid, cfg, &banks, &SongOptions::default())
            .unwrap()
            .inst[0]
    };
    let gm = load(None);
    assert_ne!(load(Some("[song]\nbank = scifi\n")), gm);
    assert_eq!(load(Some("[song]\nbank = gm\n")), gm);
    assert_eq!(load(Some("[song]\nbank = scifi\n[1]\nbank = gm\n")), gm);
}

/// Yhden raidan MIDI-tiedosto, 480 tickiä neljänneksellä: (delta, tavut).
fn midi(events: &[(u32, &[u8])]) -> Vec<u8> {
    let mut t = vec![];
    for (dt, e) in events {
        for k in [21, 14, 7] {
            if dt >> k != 0 {
                t.push((dt >> k) as u8 & 0x7F | 0x80);
            }
        }
        t.push(*dt as u8 & 0x7F);
        t.extend_from_slice(e);
    }
    let mut m = b"MThd\0\0\0\x06\0\0\0\x01\x01\xe0MTrk".to_vec();
    m.extend((t.len() as u32).to_be_bytes());
    m.extend(t);
    m
}

const ON: &[u8] = &[0x90, 60, 100];
const OFF: &[u8] = &[0x80, 60, 0];
const END: &[u8] = &[0xFF, 0x2F, 0];

fn bars(mid: &[u8]) -> (Vec<f64>, Vec<f64>, f64, f32) {
    let s = load_song(
        "a.mid",
        mid,
        None,
        &Banks::builtin(),
        &SongOptions::default(),
    )
    .unwrap();
    let round = |x: f64| (x * 1000.0).round() / 1000.0;
    (
        s.beats
            .iter()
            .filter(|b| b.bar)
            .map(|b| round(b.ms))
            .collect(),
        s.beats.iter().map(|b| round(b.ms)).collect(),
        round(s.bars_end),
        s.tempo,
    )
}

#[test]
fn a_song_knows_its_bars() {
    // 4/4 tempossa 120: vajaa toinen tahti täydentyy
    let (bar, beat, end, tempo) = bars(&midi(&[(0, ON), (2400, OFF), (0, END)]));
    assert_eq!(bar, [0.0, 2000.0]);
    assert_eq!(beat.len(), 8);
    assert_eq!((end, tempo), (4000.0, 120.0));
    // nuotti yltää hiukan tahtiviivan yli: tahteja on yhä yksi
    assert_eq!(bars(&midi(&[(0, ON), (1930, OFF), (0, END)])).2, 2000.0);
    // raidan loppu tuo tyhjän tahdin
    assert_eq!(bars(&midi(&[(0, ON), (480, OFF), (3360, END)])).2, 4000.0);
}

#[test]
fn meters_and_tempos_shape_the_bars() {
    // 3/4 tempossa 60; tempo 120 toisen tahdin puolivälissä; 6/8 kolmannesta tahdista
    let m = midi(&[
        (0, &[0xFF, 0x58, 4, 3, 2, 24, 8]),
        (0, &[0xFF, 0x51, 3, 0x0F, 0x42, 0x40]),
        (0, ON),
        (1440 + 720, &[0xFF, 0x51, 3, 0x07, 0xA1, 0x20]),
        (720, &[0xFF, 0x58, 4, 6, 3, 24, 8]),
        (1440, OFF),
        (0, END),
    ]);
    let (bar, beat, end, tempo) = bars(&m);
    assert_eq!(bar, [0.0, 3000.0, 5250.0]);
    assert_eq!(
        beat,
        [0.0, 1000.0, 2000.0, 3000.0, 4000.0, 4750.0, 5250.0, 6000.0]
    );
    assert_eq!((end, tempo), (6750.0, 60.0));
}

#[test]
fn a_pickup_comes_before_the_first_bar() {
    let m = midi(&[
        (0, ON),
        (480, OFF),
        (0, b"\xFF\x06\x05start"),
        (0, ON),
        (1920, OFF),
        (0, END),
    ]);
    let (bar, _, end, _) = bars(&m);
    assert_eq!((bar, end), (vec![500.0], 2500.0));
}

/// Vapautus lopettaa nuotit mutta ei katkaise niitä.
#[test]
fn a_released_song_rings_out() {
    let mut m = Mds::new(44100, 21);
    m.play(Some(Arc::new(test_song())));
    m.hold(true);
    run(&mut m, 2205);
    m.release();
    assert!(run(&mut m, 441) > 0.0, "nuotti vaimenee");
    run(&mut m, 44100);
    assert!(!m.playing());
    assert!(m.position() < 44100, "loppuja tapahtumia ei odoteta");
}

/// Hiljainen kanava soi eteenpäin ja palaa oikeasta kohdasta. Hiljennettäessä soivat nuotit
/// soivat loppuun.
#[test]
fn a_channel_goes_silent_and_comes_back() {
    let play = |heard: bool| {
        let mut m = Mds::new(44100, 21);
        m.play(Some(Arc::new(test_song())));
        (0..16).for_each(|c| m.set_heard(c, heard));
        m
    };
    let sample = |m: &mut Mds| {
        let (mut l, mut r) = (0.0, 0.0);
        m.sample(&mut l, &mut r);
        l
    };
    let mut full = play(true);
    let mut mute = play(false);
    assert!(run(&mut full, 4410) > 0.0);
    assert_eq!(run(&mut mute, 4410), 0.0);
    assert_eq!(mute.position(), full.position());
    (0..16).for_each(|c| mute.set_heard(c, true));
    for k in 0..4410 {
        let (a, b) = (sample(&mut full), sample(&mut mute));
        assert!(k < 441 || a == b, "{k}: {a} {b}");
    }
    // soiva nuotti ei muutu, kun kanava hiljenee
    (0..16).for_each(|c| mute.set_heard(c, false));
    for k in 0..441 {
        assert_eq!(sample(&mut full), sample(&mut mute), "{k}");
    }
    // uuden kappaleen kanavat kuuluvat
    mute.play(Some(Arc::new(test_song())));
    assert!(run(&mut mute, 4410) > 0.0);
}

#[test]
fn a_song_knows_its_tracks() {
    let track = |name: &str, body: &[u8]| {
        let mut t = vec![0, 0xFF, 3, name.len() as u8];
        t.extend(name.as_bytes());
        t.extend(body);
        t.extend([0, 0xFF, 0x2F, 0]);
        let mut m = b"MTrk".to_vec();
        m.extend((t.len() as u32).to_be_bytes());
        m.extend(t);
        m
    };
    let mut mid = b"MThd\0\0\0\x06\0\x01\0\x03\x01\xe0".to_vec();
    mid.extend(track("Nimi", &[]));
    mid.extend(track("Luuttu", &[0, 0x92, 60, 90, 96, 0x82, 60, 0]));
    mid.extend(track(
        "Rummut",
        &[0, 0x99, 36, 90, 0, 0x93, 40, 90, 96, 0x83, 40, 0],
    ));
    let s = load_song(
        "a.mid",
        &mid,
        None,
        &Banks::builtin(),
        &SongOptions::default(),
    )
    .unwrap();
    let t: Vec<_> = s.tracks.iter().map(|t| (&t.name[..], t.channels)).collect();
    assert_eq!(t, [("Luuttu", 1 << 2), ("Rummut", 1 << 9 | 1 << 3)]);
}

/// `set_vary` on sama kuin ohjaimet kappaleessa: ilmaisu CC 11, kaiku CC 91 ja vire taivutus.
#[test]
fn a_song_varies_like_its_controllers() {
    let mid = |cc: &[u8]| {
        let mut t = vec![0, 0xFF, 3, 1, b'A', 0, 0xC0, 40];
        t.extend(cc);
        t.extend([0, 0x90, 60, 100, 0x83, 0x60, 0x80, 60, 0, 0, 0xFF, 0x2F, 0]);
        let mut m = b"MThd\0\0\0\x06\0\0\0\x01\x01\xe0MTrk".to_vec();
        m.extend((t.len() as u32).to_be_bytes());
        m.extend(t);
        let opt = SongOptions {
            bank: Some("fantasy".into()),
            reverb: Some(0.5),
            ..Default::default()
        };
        load_song("a.mid", &m, None, &Banks::builtin(), &opt).unwrap()
    };
    let render = |song: Song, vary: Option<(f32, f32, f32)>| {
        let mut m = Mds::new(44100, 21);
        m.play(Some(Arc::new(song)));
        if let Some((e, r, s)) = vary {
            m.set_vary(0, e, r, s);
        }
        let mut out = vec![0.0f32; 44100];
        m.render(&mut out, 1.0);
        out
    };
    let plain = render(mid(&[]), None);
    assert_eq!(mid(&[]).bank.as_deref(), Some("fantasy"));
    assert_eq!(plain, render(mid(&[]), Some((1.0, 1.0, 0.0))));
    let bend = 4096u16 + 8192;
    let bend = [0, 0xE0, (bend & 127) as u8, (bend >> 7) as u8];
    for (cc, vary) in [
        (&[0, 0xB0, 11, 64][..], (64.0 / 127.0, 1.0, 0.0)),
        (&[0, 0xB0, 91, 32][..], (1.0, 32.0 / 127.0, 0.0)),
        (&bend[..], (1.0, 1.0, 1.0)),
    ] {
        let (a, b) = (render(mid(cc), None), render(mid(&[]), Some(vary)));
        assert_ne!(a, plain);
        let off = a
            .iter()
            .zip(&b)
            .fold(0.0f32, |m, (a, b)| m.max((a - b).abs()));
        assert!(off < 1e-3, "{vary:?}: {off}");
    }
}
