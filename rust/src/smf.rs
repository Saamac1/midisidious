//! SMF-lukija (tools/mid2c.py: read_vlq, read_track, parse_midi, ticks_to_ms).
//! Siirretty C-version työkaluista e30f60a. Lisäksi luetaan merkit (meta 0x06), tahtilaji
//! (0x58) ja raidan loppu (0x2F) tahtikarttaa varten.

use crate::gm::DRUM_CH;

/// Raidan tapahtuma: tempo (µs neljännekselle), merkki (teksti) tai kanavaviesti.
#[derive(Clone, Debug, PartialEq)]
pub(crate) enum Raw {
    Tempo(u32),
    /// Tahtilaji: osoittaja ja nimittäjä (4 = neljännes)
    Meter(u8, u32),
    /// Raidan loppu: kertoo tauon, joka jatkuu viimeisen nuotin jälkeen
    End,
    Marker(String),
    /// Raidan nimi
    Name(String),
    /// Rolandin GS-SysEx: kanava rummuiksi tai pois (USE FOR RHYTHM PART)
    GsDrums(u8, bool),
    GsReset,
    /// (tila & 0xF0, kanava, a, b); nuotti päälle voimakkuudella 0 on jo 0x80
    Midi(u8, u8, u8, u8),
}

/// Ajastettu tapahtuma: (tick, raita, järjestys, tapahtuma)
pub(crate) type Timed = (u64, usize, usize, Raw);

fn read_vlq(data: &[u8], mut i: usize, where_: &str) -> Result<(u64, usize), String> {
    let mut v = 0u64;
    for _ in 0..4 {
        if i >= data.len() {
            return Err(format!("{where_}: tiedosto loppui kesken"));
        }
        let b = data[i];
        i += 1;
        v = (v << 7) | (b & 0x7F) as u64;
        if b & 0x80 == 0 {
            return Ok((v, i));
        }
    }
    Err(format!("{where_}: liian pitkä vaihtuvanmittainen luku"))
}

/// Rolandin GS-SysEx ilman F0:aa (mid2c.py: gs_event). Tarkistussummaa ei vaadita: vanhoissa
/// tiedostoissa se on usein väärin.
fn gs_event(body: &[u8]) -> Option<Raw> {
    let [0x41, _, 0x42, 0x12, 0x40, hi, lo, value, ..] = *body else {
        return None;
    };
    if (hi, lo) == (0x00, 0x7F) {
        return Some(Raw::GsReset);
    }
    if hi & 0xF0 == 0x10 && lo == 0x15 && value <= 2 {
        // lohko 0 = kanava 10, 1–9 = 1–9, A–F = 11–16
        let ch = match hi & 0x0F {
            0 => DRUM_CH as u8,
            b @ 1..=9 => b - 1,
            b => b,
        };
        return Some(Raw::GsDrums(ch, value > 0));
    }
    None
}

/// Rumpukanavat ja muut tapahtumat (mid2c.py: drum_channels): kanavan tila sen ensimmäisen
/// nuotin hetkellä, muuten lopussa.
pub(crate) fn drum_channels(timed: Vec<(f64, Raw)>) -> ([bool; 16], Vec<(f64, Raw)>) {
    let gm: [bool; 16] = std::array::from_fn(|c| c == DRUM_CH);
    let (mut now, mut fixed) = (gm, [None; 16]);
    let mut out = Vec::with_capacity(timed.len());
    for (ms, ev) in timed {
        match ev {
            Raw::GsReset => now = gm,
            Raw::GsDrums(ch, on) => now[ch as usize] = on,
            _ => {
                if let Raw::Midi(0x90, ch, ..) = ev {
                    fixed[ch as usize].get_or_insert(now[ch as usize]);
                }
                out.push((ms, ev));
            }
        }
    }
    (std::array::from_fn(|c| fixed[c].unwrap_or(now[c])), out)
}

fn read_track(data: &[u8], where_: &str) -> Result<Vec<(u64, usize, Raw)>, String> {
    let mut out = Vec::new();
    let (mut i, mut tick, mut status, mut seq) = (0usize, 0u64, None::<u8>, 0usize);
    while i < data.len() {
        let (dt, j) = read_vlq(data, i, where_)?;
        i = j;
        tick += dt;
        if i >= data.len() {
            return Err(format!("{where_}: tapahtuma puuttuu"));
        }
        let b = data[i];
        if b == 0xFF {
            if i + 1 >= data.len() {
                return Err(format!("{where_}: meta-tapahtuma katkesi"));
            }
            let mtype = data[i + 1];
            let (ln, j) = read_vlq(data, i + 2, where_)?;
            i = j;
            let end = (i + ln as usize).min(data.len());
            let body = &data[i..end];
            i += ln as usize;
            if mtype == 0x51 && ln == 3 && body.len() == 3 {
                out.push((
                    tick,
                    seq,
                    Raw::Tempo(((body[0] as u32) << 16) | ((body[1] as u32) << 8) | body[2] as u32),
                ));
                seq += 1;
            } else if mtype == 0x06 {
                out.push((
                    tick,
                    seq,
                    Raw::Marker(String::from_utf8_lossy(body).into_owned()),
                ));
                seq += 1;
            } else if mtype == 0x03 {
                out.push((
                    tick,
                    seq,
                    Raw::Name(String::from_utf8_lossy(body).trim().to_string()),
                ));
                seq += 1;
            } else if mtype == 0x58 && body.len() >= 2 && body[0] > 0 && body[1] <= 6 {
                out.push((tick, seq, Raw::Meter(body[0], 1 << body[1])));
                seq += 1;
            } else if mtype == 0x2F {
                out.push((tick, seq, Raw::End));
                break;
            }
            continue;
        }
        if b == 0xF0 || b == 0xF7 {
            let (ln, j) = read_vlq(data, i + 1, where_)?;
            let end = (j + ln as usize).min(data.len());
            if b == 0xF0
                && let Some(gs) = gs_event(&data[j..end])
            {
                out.push((tick, seq, gs));
                seq += 1;
            }
            i = j + ln as usize;
            continue;
        }
        if b & 0x80 != 0 {
            status = Some(b);
            i += 1;
        } else if status.is_none() {
            return Err(format!("{where_}: data ilman tilatavua"));
        }
        let st = status.unwrap_or(0);
        let (mut kind, ch) = (st & 0xF0, st & 0x0F);
        let n = if kind == 0xC0 || kind == 0xD0 { 1 } else { 2 };
        if i + n > data.len() {
            return Err(format!("{where_}: tapahtuma katkesi"));
        }
        let a = data[i];
        let bb = if n == 2 { data[i + 1] } else { 0 };
        i += n;
        if kind == 0x90 && bb == 0 {
            kind = 0x80;
        }
        out.push((tick, seq, Raw::Midi(kind, ch, a, bb)));
        seq += 1;
    }
    Ok(out)
}

/// (tickejä neljännekselle, tapahtumat aikajärjestyksessä)
pub(crate) fn parse_midi(data: &[u8], name: &str) -> Result<(u16, Vec<Timed>), String> {
    if data.len() < 14 || &data[..4] != b"MThd" {
        return Err(format!("{name}: ei MIDI-tiedosto (MThd puuttuu)"));
    }
    let be32 =
        |p: usize| u32::from_be_bytes([data[p], data[p + 1], data[p + 2], data[p + 3]]) as usize;
    let be16 = |p: usize| u16::from_be_bytes([data[p], data[p + 1]]);
    let hlen = be32(4);
    let (fmt, ntrk, div) = (be16(8), be16(10), be16(12));
    if fmt != 0 && fmt != 1 {
        return Err(format!(
            "{name}: MIDI-muoto {fmt} ei ole tuettu (0 ja 1 ovat)"
        ));
    }
    let mut pos = 8 + hlen;
    let mut events = Vec::new();
    for t in 0..ntrk as usize {
        let where_ = format!("{name}: raita {}", t + 1);
        if data.len() < pos + 8 || &data[pos..pos + 4] != b"MTrk" {
            return Err(format!("{where_}: MTrk puuttuu"));
        }
        let ln = be32(pos + 4);
        let start = pos + 8;
        if data.len() < start + ln {
            return Err(format!("{where_}: raita on lyhyempi kuin otsikko kertoo"));
        }
        for (tick, seq, ev) in read_track(&data[start..start + ln], &where_)? {
            events.push((tick, t, seq, ev));
        }
        pos = start + ln;
    }
    events.sort_by_key(|e| (e.0, e.1, e.2));
    Ok((div, events))
}

/// Raita, jolla on nuotteja: nimi ja kanavat, joilla se soi.
#[derive(Clone, Debug, PartialEq)]
pub struct Track {
    pub name: String,
    /// bitti kanavaa kohti: 1 << 9 on kanava 10
    pub channels: u16,
}

/// Kappaleen raidat, joilla on nuotteja, tiedoston järjestyksessä.
pub(crate) fn tracks(events: &[Timed]) -> Vec<Track> {
    let mut all: std::collections::BTreeMap<usize, Track> = Default::default();
    for (_, t, _, e) in events {
        let track = all.entry(*t).or_insert(Track {
            name: String::new(),
            channels: 0,
        });
        match e {
            Raw::Name(n) if track.name.is_empty() => track.name.clone_from(n),
            Raw::Midi(0x90, ch, ..) => track.channels |= 1 << ch,
            _ => {}
        }
    }
    all.into_values().filter(|t| t.channels != 0).collect()
}

/// Ei soita mitään eikä pidennä kappaletta: tahtikartan ja raitojen tiedot.
fn silent(e: &Raw) -> bool {
    matches!(e, Raw::Tempo(_) | Raw::Meter(..) | Raw::End | Raw::Name(_))
}

/// Tempokartta: tickit -> millisekunnit. Palauttaa [(ms, tapahtuma)] ilman tempoja.
pub(crate) fn ticks_to_ms(div: u16, events: &[Timed]) -> Result<Vec<(f64, Raw)>, String> {
    if div & 0x8000 != 0 {
        let fps = 256 - (div >> 8) as i64;
        let per_tick = 1000.0 / (fps * (div & 0xFF) as i64) as f64;
        return Ok(events
            .iter()
            .filter(|e| !silent(&e.3))
            .map(|e| (e.0 as f64 * per_tick, e.3.clone()))
            .collect());
    }
    if div == 0 {
        return Err("tickejä neljännekselle 0".into());
    }
    let (mut tempo, mut last_tick, mut ms) = (500000u64, 0u64, 0.0f64);
    let mut out = Vec::new();
    for (tick, _, _, ev) in events {
        ms += ((tick - last_tick) * tempo) as f64 / 1000.0 / div as f64;
        last_tick = *tick;
        if let Raw::Tempo(t) = ev {
            tempo = *t as u64;
        } else if !silent(ev) {
            out.push((ms, ev.clone()));
        }
    }
    Ok(out)
}

/// Isku ja se, alkaako siitä tahti.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Beat {
    pub ms: f64,
    pub bar: bool,
}

/// Tahtikartta: (iskut, loppu ms, alkutempo). Tahdit alkavat merkistä `start` (sitä ennen on
/// kohotahti), muuten alusta. Loppu on tahtiviiva: vajaa viimeinen tahti täydentyy tauolla. Ilman
/// tahtilajia tahti on 4/4. SMPTE-aikaisella tiedostolla ei ole iskuja.
pub(crate) fn beats(div: u16, events: &[Timed]) -> (Vec<Beat>, f64, f32) {
    let first = events.iter().find_map(|e| match e.3 {
        Raw::Tempo(t) if t > 0 => Some(t),
        _ => None,
    });
    let bpm = 60e6 / first.unwrap_or(500_000) as f32;
    if div == 0 || div & 0x8000 != 0 {
        return (vec![], 0.0, bpm);
    }
    let div = div as u64;
    let start = events
        .iter()
        .find(|e| matches!(&e.3, Raw::Marker(t) if t.trim().eq_ignore_ascii_case("start")))
        .map_or(0, |e| e.0);
    // nuotti saa yltää 32-osan tahtiviivan yli
    let last = events.iter().map(|e| e.0).max().unwrap_or(0);
    let last = last.saturating_sub(div / 8).max(start);
    // tickit -> ms tempojen mukaan
    let tempos: Vec<(u64, u64)> = events
        .iter()
        .filter_map(|e| match e.3 {
            Raw::Tempo(t) => Some((e.0, t as u64)),
            _ => None,
        })
        .collect();
    let (mut k, mut from, mut tempo, mut ms) = (0, 0u64, 500_000u64, 0.0f64);
    let mut time = |tick: u64| {
        while k < tempos.len() && tempos[k].0 <= tick {
            ms += ((tempos[k].0 - from) * tempo) as f64 / 1000.0 / div as f64;
            (from, tempo) = tempos[k];
            k += 1;
        }
        ms + ((tick - from) * tempo) as f64 / 1000.0 / div as f64
    };
    let meters: Vec<(u64, u8, u32)> = events
        .iter()
        .filter_map(|e| match e.3 {
            Raw::Meter(n, d) => Some((e.0, n, d)),
            _ => None,
        })
        .collect();
    let mut meter = (4u8, 4u32);
    let (mut m, mut out, mut tick) = (0, Vec::new(), start);
    loop {
        while m < meters.len() && meters[m].0 <= tick {
            meter = (meters[m].1, meters[m].2);
            m += 1;
        }
        // 6/8, 9/8 ja 12/8: isku on kolme kahdeksasosaa
        let (n, unit) = (meter.0 as u64, (div * 4 / meter.1 as u64).max(1));
        let (n, beat) = if n > 3 && n % 3 == 0 && meter.1 >= 8 {
            (n / 3, unit * 3)
        } else {
            (n, unit)
        };
        let mut end = tick + n * beat;
        // uusi tahtilaji alkaa aina uudesta tahdista
        if m < meters.len() && meters[m].0 < end {
            end = meters[m].0;
        }
        for i in 0..n {
            let at = tick + i * beat;
            if at < end {
                out.push(Beat {
                    ms: time(at),
                    bar: i == 0,
                });
            }
        }
        tick = end;
        if tick >= last {
            return (out, time(tick), bpm);
        }
    }
}
