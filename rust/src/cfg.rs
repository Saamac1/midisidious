//! Asetukset ja kappaleen muunnos (tools/mid2c.py: read_settings, make_instrument, convert, c_inst).
//! Siirretty C-version työkaluista e30f60a.
//!
//! `KAPPALE.mid.cfg` on INI-tiedosto (osiot `[song]`, `[DEFAULT]`, `[program P]`, `[N]`,
//! `[N program P]`); äänipankeissa vain `[DEFAULT]` ja `[program P]`. Soittimen arvot
//! pyöristetään kuten mid2c.py:n C-data (`%.3f` …), jotta sointi on sama kuin C-versiossa.

use crate::gm::{DRUM_CH, default_instrument};
use crate::inst::{Event, Instrument, Song, ev};
use crate::smf::{self, Raw};
use std::collections::BTreeMap;

/// Asetuksen arvo: luku tai sana.
#[derive(Clone, Debug, PartialEq)]
pub(crate) enum V {
    N(f64),
    S(String),
}

impl From<f64> for V {
    fn from(x: f64) -> V {
        V::N(x)
    }
}
impl From<i32> for V {
    fn from(x: i32) -> V {
        V::N(x as f64)
    }
}
impl From<&str> for V {
    fn from(x: &str) -> V {
        V::S(x.to_string())
    }
}

impl V {
    fn n(&self) -> f64 {
        match self {
            V::N(x) => *x,
            V::S(_) => 0.0,
        }
    }
    fn s(&self) -> &str {
        match self {
            V::S(s) => s,
            V::N(_) => "",
        }
    }
}

pub(crate) type Map = BTreeMap<&'static str, V>;

const WAVES: [(&str, u8, f64); 13] = [
    ("pulse50", 0, 0.5),
    ("square", 0, 0.5),
    ("pulse25", 0, 0.25),
    ("pulse12", 0, 0.125),
    ("triangle", 1, 0.5),
    ("saw", 2, 0.5),
    ("sine", 3, 0.5),
    ("noise", 4, 0.5),
    ("drums", 5, 0.5),
    ("fm", 3, 0.5),
    ("table", 6, 0.5),
    ("modal", 7, 0.5),
    ("string", 8, 0.5),
];
const TABLES: [&str; 34] = [
    "a",
    "e",
    "i",
    "o",
    "u",
    "principal",
    "flute",
    "plenum",
    "drawbar",
    "reed",
    "digi1",
    "digi2",
    "digi3",
    "digi4",
    "digi5",
    "digi6",
    "metal1",
    "metal2",
    "metal3",
    "metal4",
    "metal5",
    "metal6",
    "glass1",
    "glass2",
    "glass3",
    "glass4",
    "glass5",
    "glass6",
    "pulse1",
    "pulse2",
    "pulse3",
    "pulse4",
    "pulse5",
    "pulse6",
];
const SERIES: [(&str, &str, &str); 5] = [
    ("vocal", "a", "u"),
    ("digi", "digi1", "digi6"),
    ("metal", "metal1", "metal6"),
    ("glass", "glass1", "glass6"),
    ("pulse", "pulse1", "pulse6"),
];
const MATERIALS: [&str; 8] = [
    "bell", "bar", "coin", "blade", "wood", "plank", "glass", "stone",
];
const MOD_SHAPES: [&str; 2] = ["sine", "random"];
const FILTERS: [&str; 4] = ["none", "low", "high", "band"];
const KITS: [&str; 5] = ["standard", "orchestra", "jazz", "brush", "pop"];

const FLOAT_KEYS: &[(&str, f64, f64)] = &[
    ("attack", 0.0, 10.0),
    ("decay", 0.0, 10.0),
    ("sustain", 0.0, 1.0),
    ("release", 0.0, 10.0),
    ("volume", 0.0, 4.0),
    ("pan", -1.0, 1.0),
    ("vibrato", 0.0, 200.0),
    ("vibrato_rate", 0.0, 30.0),
    ("pwm", 0.0, 0.45),
    ("pwm_rate", 0.0, 20.0),
    ("cutoff", 20.0, 20000.0),
    ("resonance", 0.5, 10.0),
    ("filter_key", 0.0, 1.0),
    ("filter_env", -8.0, 8.0),
    ("filter_decay", 0.0, 10.0),
    ("filter_vel", 0.0, 4.0),
    ("detune", 0.0, 100.0),
    ("sub", 0.0, 1.0),
    ("drive", 0.0, 1.0),
    ("ring", 0.0, 16.0),
    ("sync", 0.0, 16.0),
    ("sync_env", -4.0, 4.0),
    ("sync_decay", 0.0, 10.0),
    ("arp", 0.0, 60.0),
    ("glide", 0.0, 5.0),
    ("tremolo", 0.0, 1.0),
    ("tremolo_rate", 0.0, 30.0),
    ("ring_mix", 0.0, 1.0),
    ("reverb", 0.0, 1.0),
    ("frame", 0.0, 1.0),
    ("fm_ratio", 0.0625, 32.0),
    ("fm_index", 0.0, 20.0),
    ("fm_env", -20.0, 20.0),
    ("fm_decay", 0.0, 10.0),
    ("fm_vel", 0.0, 10.0),
    ("fm_feedback", 0.0, 1.0),
    ("filter_expr", 0.0, 4.0),
    ("vel_attack", 0.0, 4.0),
    ("vibrato_delay", 0.0, 5.0),
    ("vibrato_var", 0.0, 1.0),
    ("vibrato_tone", 0.0, 4.0),
    ("scoop", 0.0, 100.0),
    ("scoop_time", 0.0, 1.0),
    ("drift", 0.0, 50.0),
    ("spread", 0.0, 1.0),
    ("morph", 0.0, 1.0),
    ("morph_env", -1.0, 1.0),
    ("morph_decay", 0.0, 10.0),
    ("sweep", 0.0, 1.0),
    ("mod_rate", 0.0, 20.0),
    ("morph_lfo", -1.0, 1.0),
    ("filter_lfo", -4.0, 4.0),
    ("unison_detune", 0.0, 100.0),
    ("unison_width", 0.0, 1.0),
    ("noise", 0.0, 1.0),
    ("strike", 0.0, 0.5),
    ("hardness", 0.0, 1.0),
    ("scatter", 0.0, 1.0),
    ("creak", 0.0, 2000.0),
    ("creak_var", 0.0, 1.0),
    ("damp", 0.0, 1.0),
    ("body", 0.0, 1.0),
    ("stiff", 0.0, 1.0),
    ("octave", 0.0, 1.0),
    ("fm_hz", 0.0, 8000.0),
    ("decay_key", 0.0, 2.0),
    // INT_KEYS
    ("transpose", -48.0, 48.0),
    ("unison", 1.0, 7.0),
];
const WORD_KEYS: [&str; 8] = [
    "wave",
    "filter",
    "kit",
    "table",
    "table2",
    "mod_shape",
    "bank",
    "material",
];
const INT_KEYS: [&str; 2] = ["transpose", "unison"];
const SONG_FLOAT_KEYS: [(&str, f64, f64); 7] = [
    ("volume", 0.0, 4.0),
    ("bass", -12.0, 12.0),
    ("reverb", 0.0, 1.0),
    ("room", 0.0, 1.0),
    ("damping", 0.0, 1.0),
    ("frame_rate", 0.0, 400.0),
    ("frame_events", 0.0, 1.0),
];
const MIN_FRAME_RATE: f64 = 10.0;
const SWITCH_KEYS: [&str; 3] = ["frame", "frame_events", "sweep"];
const KEEP_CC: [u8; 8] = [7, 10, 11, 64, 91, 120, 121, 123];
const MAX_PROG: usize = 256;

/// Avaimen pysyvä nimi (Map-avaimeksi), jos asetus on olemassa.
fn key_name(k: &str) -> Option<&'static str> {
    FLOAT_KEYS
        .iter()
        .map(|e| e.0)
        .chain(WORD_KEYS.iter().copied())
        .chain(SONG_FLOAT_KEYS.iter().map(|e| e.0))
        .find(|n| *n == k)
}

fn channel_key(k: &str) -> bool {
    FLOAT_KEYS.iter().any(|e| e.0 == k) || WORD_KEYS.contains(&k)
}

/// Kappaleen asetukset ([song]).
#[derive(Clone, Debug)]
pub(crate) struct SongSettings {
    pub volume: f64,
    pub bass: f64,
    pub reverb: f64,
    pub room: f64,
    pub damping: f64,
    pub frame_rate: f64,
    pub frame_events: f64,
    pub bank: Option<String>,
}

impl Default for SongSettings {
    fn default() -> Self {
        SongSettings {
            volume: 1.0,
            bass: 0.0,
            reverb: 0.0,
            room: 0.7,
            damping: 0.5,
            frame_rate: 0.0,
            frame_events: 0.0,
            bank: None,
        }
    }
}

impl SongSettings {
    fn set(&mut self, k: &str, v: &V) {
        match k {
            "volume" => self.volume = v.n(),
            "bass" => self.bass = v.n(),
            "reverb" => self.reverb = v.n(),
            "room" => self.room = v.n(),
            "damping" => self.damping = v.n(),
            "frame_rate" => self.frame_rate = v.n(),
            "frame_events" => self.frame_events = v.n(),
            "bank" => self.bank = Some(v.s().to_string()),
            _ => {}
        }
    }
}

/// Osio: `DEFAULT` tai (kanava 1–16, soitin 1–128).
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub(crate) enum Sec {
    Default,
    Key(Option<i32>, Option<i32>),
}

pub(crate) type Sections = BTreeMap<Sec, Map>;

/// '3' -> (3, None), 'program 49' -> (None, 49), '3 program 49' -> (3, 49); muuten None.
fn section_key(sec: &str) -> Option<(Option<i32>, Option<i32>)> {
    let digits = |s: &str| !s.is_empty() && s.bytes().all(|b| b.is_ascii_digit());
    let num = |s: &str| s.parse::<i64>().ok().map(|n| n.min(i32::MAX as i64) as i32);
    // (\d+ +)?program +(\d+) | \d+
    let (ch, prog) = if digits(sec) {
        (num(sec), None)
    } else {
        let p = sec.find("program")?;
        let (head, rest) = (&sec[..p], &sec[p + "program".len()..]);
        let ch = if head.is_empty() {
            None
        } else {
            if !head.ends_with(' ') || !digits(head.trim_end_matches(' ')) {
                return None;
            }
            num(head.trim_end_matches(' '))
        };
        if !rest.starts_with(' ') || !digits(rest.trim_start_matches(' ')) {
            return None;
        }
        (ch, num(rest.trim_start_matches(' ')))
    };
    if ch.is_some_and(|c| !(1..=16).contains(&c)) || prog.is_some_and(|p| !(1..=128).contains(&p)) {
        return None;
    }
    Some((ch, prog))
}

/// INI-tiedoston osiot riveineen: [(osio, rivi, [(avain, arvo, rivi)])], kuten configparser
/// (`#` ja `;` kommentit, myös rivin lopussa välilyönnin jälkeen; avaimet pienillä kirjaimilla).
fn read_ini(
    path: &str,
    text: &str,
) -> Result<Vec<(String, usize, Vec<(String, String, usize)>)>, String> {
    let mut out: Vec<(String, usize, Vec<(String, String, usize)>)> = Vec::new();
    for (n, raw) in text.lines().enumerate() {
        let line_no = n + 1;
        let t = raw.trim();
        if t.is_empty() || t.starts_with('#') || t.starts_with(';') {
            continue;
        }
        // rivin lopun kommentti: # tai ; välilyönnin jälkeen
        let mut cut = raw.len();
        let b = raw.as_bytes();
        for i in 1..b.len() {
            if (b[i] == b'#' || b[i] == b';') && b[i - 1].is_ascii_whitespace() {
                cut = i;
                break;
            }
        }
        let body = &raw[..cut];
        if raw.starts_with([' ', '\t']) && !out.is_empty() {
            return Err(format!(
                "{path}:{line_no}: sisennetty rivi (jatkorivejä ei tueta)"
            ));
        }
        let s = body.trim();
        if s.starts_with('[') {
            let Some(end) = s.rfind(']') else {
                return Err(format!("{path}:{line_no}: osion otsikosta puuttuu ]"));
            };
            let name = s[1..end].to_string();
            if name.is_empty() {
                return Err(format!("{path}:{line_no}: tyhjä osion nimi"));
            }
            if let Some((_, first, _)) = out.iter().find(|(s, _, _)| *s == name) {
                return Err(format!(
                    "{path}:{line_no}: osio [{name}] on jo rivillä {first}"
                ));
            }
            out.push((name, line_no, Vec::new()));
            continue;
        }
        let Some(sec) = out.last_mut() else {
            return Err(format!("{path}:{line_no}: asetus ennen ensimmäistä osiota"));
        };
        let Some(p) = s.find(['=', ':']) else {
            return Err(format!("{path}:{line_no}: rivillä ei ole = -merkkiä: {s}"));
        };
        let key = s[..p].trim().to_lowercase();
        let value = s[p + 1..].trim().to_string();
        if key.is_empty() {
            return Err(format!("{path}:{line_no}: avain puuttuu"));
        }
        if let Some((_, _, first)) = sec.2.iter().find(|(k, _, _)| *k == key) {
            return Err(format!(
                "{path}:{line_no}: [{}] {key} on jo rivillä {first}",
                sec.0
            ));
        }
        sec.2.push((key, value, line_no));
    }
    Ok(out)
}

/// Äänipankit ja niiden lähteet.
pub struct Banks {
    banks: BTreeMap<String, String>,
}

impl Default for Banks {
    fn default() -> Self {
        Banks::builtin()
    }
}

impl Banks {
    /// Mukana tulevat pankit (tools/banks/*.cfg).
    pub fn builtin() -> Banks {
        let mut b = Banks::empty();
        b.add("gm", include_str!("../../tools/banks/gm.cfg"));
        b.add("scifi", include_str!("../../tools/banks/scifi.cfg"));
        b.add("fantasy", include_str!("../../tools/banks/fantasy.cfg"));
        b.add("chiptune", include_str!("../../tools/banks/chiptune.cfg"));
        b.add("popjazz", include_str!("../../tools/banks/popjazz.cfg"));
        b
    }

    pub fn empty() -> Banks {
        Banks {
            banks: BTreeMap::new(),
        }
    }

    /// Lisää tai korvaa pankin `name` (INI-teksti).
    pub fn add(&mut self, name: &str, text: &str) {
        self.banks.insert(name.to_string(), text.to_string());
    }

    pub fn names(&self) -> Vec<&str> {
        self.banks.keys().map(|s| s.as_str()).collect()
    }

    fn has(&self, name: &str) -> bool {
        self.banks.contains_key(name)
    }
}

fn find<'a, const N: usize>(names: &[&'a str; N], raw: &str) -> Option<&'a str> {
    names.iter().copied().find(|n| *n == raw)
}

fn parse_value(path: &str, sec: &str, key: &str, raw: &str, banks: &Banks) -> Result<V, String> {
    let bad = |what: &str, list: String| {
        Err(format!(
            "{path}: [{sec}] tuntematon {key} = {raw} (on: {list}){what}"
        ))
    };
    match key {
        "wave" => {
            return if WAVES.iter().any(|w| w.0 == raw) {
                Ok(V::from(raw))
            } else {
                bad("", WAVES.iter().map(|w| w.0).collect::<Vec<_>>().join(", "))
            };
        }
        "kit" => {
            return if find(&KITS, raw).is_some() {
                Ok(V::from(raw))
            } else {
                bad("", KITS.join(", "))
            };
        }
        "bank" => {
            return if banks.has(raw) {
                Ok(V::from(raw))
            } else {
                let n = banks.names().join(", ");
                bad("", if n.is_empty() { "-".into() } else { n })
            };
        }
        "mod_shape" => {
            return if find(&MOD_SHAPES, raw).is_some() {
                Ok(V::from(raw))
            } else {
                bad("", MOD_SHAPES.join(", "))
            };
        }
        "material" => {
            return if find(&MATERIALS, raw).is_some() {
                Ok(V::from(raw))
            } else {
                bad("", MATERIALS.join(", "))
            };
        }
        "table" | "table2" => {
            let mut names: Vec<&str> = TABLES.to_vec();
            if key == "table" {
                names.extend(SERIES.iter().map(|s| s.0));
            } else {
                names.push("none");
            }
            return if names.contains(&raw) {
                Ok(V::from(raw))
            } else {
                bad("", names.join(", "))
            };
        }
        "filter" => {
            return if find(&FILTERS, raw).is_some() {
                Ok(V::from(raw))
            } else {
                bad("", FILTERS.join(", "))
            };
        }
        _ => {}
    }
    let range = if sec == "song" {
        SONG_FLOAT_KEYS
            .iter()
            .find(|e| e.0 == key)
            .map(|e| (e.1, e.2))
    } else {
        FLOAT_KEYS.iter().find(|e| e.0 == key).map(|e| (e.1, e.2))
    };
    let (lo, hi) = range.unwrap_or((0.0, 0.0));
    let v = if INT_KEYS.contains(&key) {
        raw.parse::<i64>().map(|i| i as f64).ok()
    } else {
        raw.parse::<f64>().ok().filter(|x| !x.is_nan())
    };
    let Some(v) = v else {
        return Err(format!("{path}: [{sec}] virheellinen {key} = {raw}"));
    };
    let num = |x: f64| {
        if x.fract() == 0.0 && x.abs() < 1e15 {
            format!("{x:.1}")
        } else {
            format!("{x}")
        }
    };
    if !(lo <= v && v <= hi) {
        let (lo, hi) = if INT_KEYS.contains(&key) {
            (format!("{lo}"), format!("{hi}"))
        } else {
            (num(lo), num(hi))
        };
        return Err(format!(
            "{path}: [{sec}] {key} = {raw} ei ole välillä {lo}–{hi}"
        ));
    }
    if SWITCH_KEYS.contains(&key) && v != 0.0 && v != 1.0 {
        return Err(format!("{path}: [{sec}] {key} = {raw}: 0 tai 1"));
    }
    if key == "frame_rate" && 0.0 < v && v < MIN_FRAME_RATE {
        return Err(format!(
            "{path}: [{sec}] frame_rate = {raw}: 0 (ei) tai 10–400"
        ));
    }
    if key == "sync" && 0.0 < v && v < 1.0 {
        return Err(format!("{path}: [{sec}] sync = {raw}: 0 (ei) tai 1–16"));
    }
    Ok(V::N(v))
}

/// Lukee asetustiedoston: (kappaleen asetukset, osiot).
pub(crate) fn read_settings(
    path: &str,
    text: Option<&str>,
    bank: bool,
    banks: &Banks,
) -> Result<(SongSettings, Sections), String> {
    let mut song = SongSettings::default();
    let mut sections = Sections::new();
    let Some(text) = text else {
        return Ok((song, sections));
    };
    apply(
        path,
        read_ini(path, text)?,
        bank,
        banks,
        &mut song,
        &mut sections,
    )?;
    if song.frame_events != 0.0 && song.frame_rate == 0.0 {
        return Err(format!(
            "{path}: [song] frame_events tarvitsee ruututilan (frame_rate)"
        ));
    }
    Ok((song, sections))
}

/// Osiot asetuksiin; myöhempi arvo voittaa (ensin tiedosto, sitten `SongOptions::sections`).
fn apply(
    path: &str,
    list: Vec<(String, usize, Vec<(String, String, usize)>)>,
    bank: bool,
    banks: &Banks,
    song: &mut SongSettings,
    sections: &mut Sections,
) -> Result<(), String> {
    for (sec, line, items) in list {
        let key = section_key(&sec);
        let drum_sec = key == Some((Some(DRUM_CH as i32 + 1), None));
        if bank && !(sec == "DEFAULT" || drum_sec || key.is_some_and(|k| k.0.is_none())) {
            return Err(format!(
                "{path}:{line}: pankissa vain [DEFAULT], [program P] ja [10], ei [{sec}]"
            ));
        }
        if bank && drum_sec && items.iter().any(|(k, _, _)| k != "kit") {
            return Err(format!("{path}:{line}: pankin [10]-osiossa vain kit"));
        }
        let song_sec = sec == "song";
        if !song_sec && sec != "DEFAULT" && key.is_none() {
            return Err(format!(
                "{path}:{line}: tuntematon osio [{sec}] (kanavat 1–16, program 1–128, KANAVA program P, DEFAULT tai song)"
            ));
        }
        for (k, _, kl) in &items {
            if bank && k == "bank" {
                return Err(format!("{path}:{kl}: [{sec}] pankki ei voi valita pankkia"));
            }
            if k == "bank" && !song_sec && sec != "DEFAULT" && key.is_some_and(|k| k.1.is_some()) {
                return Err(format!(
                    "{path}:{kl}: [{sec}] bank valitaan [song]-, [DEFAULT]- tai [N]-osiossa"
                ));
            }
            let allowed = if song_sec {
                SONG_FLOAT_KEYS.iter().any(|e| e.0 == k) || k == "bank"
            } else {
                channel_key(k)
            };
            if !allowed {
                return Err(format!("{path}:{kl}: [{sec}] tuntematon asetus {k}"));
            }
        }
        let mut values = Map::new();
        for (k, raw, kl) in &items {
            let v = parse_value(path, &sec, k, raw, banks).map_err(|e| with_line(e, path, *kl))?;
            values.insert(key_name(k).unwrap_or("?"), v);
        }
        if song_sec {
            for (k, v) in &values {
                song.set(k, v);
            }
        } else {
            let s = if sec == "DEFAULT" {
                Sec::Default
            } else {
                let (c, p) = key.unwrap_or_default();
                Sec::Key(c, p)
            };
            sections.entry(s).or_default().extend(values);
        }
    }
    Ok(())
}

/// "polku: …" -> "polku:rivi: …"
fn with_line(e: String, path: &str, line: usize) -> String {
    match e.strip_prefix(&format!("{path}: ")) {
        Some(rest) => format!("{path}:{line}: {rest}"),
        None => e,
    }
}

/// Lukee ja välimuistittaa äänipankit.
struct BankCache<'a> {
    banks: &'a Banks,
    read: BTreeMap<String, Sections>,
}

impl BankCache<'_> {
    fn get(&mut self, name: &str) -> Result<&Sections, String> {
        if !self.read.contains_key(name) {
            let text = self.banks.banks.get(name).map(|s| s.as_str());
            let (_, s) = read_settings(&format!("{name}.cfg"), text, true, self.banks)?;
            self.read.insert(name.to_string(), s);
        }
        Ok(&self.read[name])
    }
}

/// Kanavan ch (0–15) soitin soittimella program (0–127 tai None): GM-oletus, äänipankki ja asetukset.
/// `drums`: onko rumpukanava.
fn make_instrument(
    ch: usize,
    drums: bool,
    program: Option<i32>,
    sections: &Sections,
    bank: Option<&str>,
    cache: &mut BankCache,
) -> Result<Map, String> {
    let p = program.unwrap_or(0) + 1;
    let get_bank = |s: Sec| {
        sections
            .get(&s)
            .and_then(|m| m.get("bank"))
            .map(|v| v.s().to_string())
    };
    let mut order = Vec::new();
    if !drums {
        order.push(Sec::Default);
        order.push(Sec::Key(None, Some(p)));
    }
    order.push(Sec::Key(Some(ch as i32 + 1), None));
    order.push(Sec::Key(Some(ch as i32 + 1), Some(p)));
    // pankki tai asetukset valitsevat aallon: flyygelin pohjana SID-flyygeli kuten ennen
    let mut sid_piano = order
        .iter()
        .any(|s| sections.get(s).is_some_and(|m| m.contains_key("wave")));
    if !drums {
        let bank = get_bank(Sec::Key(Some(ch as i32 + 1), None))
            .or_else(|| get_bank(Sec::Default))
            .or(bank.map(|s| s.to_string()));
        if let Some(bank) = bank {
            sid_piano |= cache.get(&bank)?.contains_key(&Sec::Key(None, Some(p)));
        }
    }
    let mut inst = default_instrument(program, drums, sid_piano);
    // näppäyksen kohina: vain kielelle ja kappaleelle, ei jos aalto vaihtuu
    let plucked = |m: &Map| matches!(m.get("wave").map(|v| v.s()), Some("string" | "modal"));
    let noise = if plucked(&inst) {
        inst.remove("noise")
    } else {
        None
    };
    if !drums {
        let bank = get_bank(Sec::Key(Some(ch as i32 + 1), None))
            .or_else(|| get_bank(Sec::Default))
            .or(bank.map(|s| s.to_string()));
        if let Some(bank) = bank {
            let b = cache.get(&bank)?;
            if let Some(prog) = b.get(&Sec::Key(None, Some(p))) {
                if let Some(d) = b.get(&Sec::Default) {
                    inst.extend(d.iter().map(|(k, v)| (*k, v.clone())));
                }
                inst.extend(prog.iter().map(|(k, v)| (*k, v.clone())));
            }
        }
    } else if inst.get("kit").is_some_and(|v| v.s() == "standard") {
        // kappale ei valitse settiä soittimella: pankin setti
        let kit = Sec::Key(Some(DRUM_CH as i32 + 1), None);
        if let Some(bank) =
            get_bank(Sec::Key(Some(ch as i32 + 1), None)).or(bank.map(|s| s.to_string()))
            && let Some(m) = cache.get(&bank)?.get(&kit)
        {
            inst.extend(m.iter().map(|(k, v)| (*k, v.clone())));
        }
    }
    for s in order {
        if let Some(m) = sections.get(&s) {
            inst.extend(m.iter().map(|(k, v)| (*k, v.clone())));
        }
    }
    inst.remove("bank");
    if !inst.contains_key("noise") {
        let n = noise.filter(|_| plucked(&inst)).unwrap_or(V::N(0.0));
        inst.insert("noise", n);
    }
    Ok(inst)
}

/// Yksi soitin ilman kappaletta (tehosteisiin): GM-soitin `program` (0–127; `None` on 0) tai
/// rumpusetti (`drums`), sen päälle äänipankki `bank` ja asetukset `keys` samoilla avaimilla ja
/// rajoilla kuin `.mid.cfg`:n kanavaosiossa. `path` ja `line` ovat virheisiin.
pub fn instrument(
    program: Option<u8>,
    drums: bool,
    bank: Option<&str>,
    keys: &[(String, String)],
    banks: &Banks,
    path: &str,
    line: usize,
) -> Result<Instrument, String> {
    let ch = if drums { DRUM_CH } else { 0 };
    let program = program.map(|p| (p as i32).min(127));
    let mut song = SongSettings::default();
    let mut sections = Sections::new();
    let kv = keys
        .iter()
        .map(|(k, v)| (k.to_lowercase(), v.clone(), line))
        .collect();
    let sec = (ch + 1).to_string();
    apply(
        path,
        vec![(sec, line, kv)],
        false,
        banks,
        &mut song,
        &mut sections,
    )?;
    if let Some(b) = bank
        && !banks.banks.contains_key(b)
    {
        return Err(format!("{path}:{line}: tuntematon äänipankki {b}"));
    }
    let mut cache = BankCache {
        banks,
        read: BTreeMap::new(),
    };
    let map = make_instrument(ch, drums, program, &sections, bank, &mut cache)?;
    Ok(c_inst(&map))
}

/// `%.Nf`-pyöristys ja C:n float-literaali, kuten mid2c.py:n C-data.
fn q(x: f64, decimals: usize) -> f32 {
    format!("{x:.decimals$}").parse::<f32>().unwrap_or(0.0)
}

fn index<const N: usize>(names: &[&str; N], name: &str) -> u8 {
    names.iter().position(|n| *n == name).unwrap_or(0) as u8
}

/// Soitin asetuksista (mid2c.py: c_inst + tables).
pub(crate) fn c_inst(i: &Map) -> Instrument {
    let n = |k: &str| i.get(k).map(|v| v.n()).unwrap_or(0.0);
    let s = |k: &str| i.get(k).map(|v| v.s().to_string()).unwrap_or_default();
    let wave = s("wave");
    let (w, pw) = WAVES
        .iter()
        .find(|e| e.0 == wave)
        .map(|e| (e.1, e.2))
        .unwrap_or((0, 0.5));
    let table = s("table");
    let series = SERIES.iter().find(|e| e.0 == table);
    let (t1, t2) = match series {
        Some((_, a, b)) => (index(&TABLES, a), index(&TABLES, b)),
        None => {
            let t2 = s("table2");
            (
                index(&TABLES, &table),
                index(&TABLES, if t2 != "none" { &t2 } else { &table }),
            )
        }
    };
    let frame = i.get("frame").map(|v| v.n()).unwrap_or(1.0);
    Instrument {
        wave: w,
        pw: q(pw, 3),
        attack: q(n("attack"), 4),
        decay: q(n("decay"), 4),
        sustain: q(n("sustain"), 3),
        release: q(n("release"), 4),
        volume: q(n("volume"), 3),
        pan: q(n("pan"), 3),
        vib_rate: q(n("vibrato_rate"), 2),
        vib_cents: q(n("vibrato"), 1),
        transpose: n("transpose") as i32,
        pwm: q(n("pwm"), 3),
        pwm_rate: q(n("pwm_rate"), 2),
        filter: index(&FILTERS, &s("filter")),
        cutoff: q(n("cutoff"), 1),
        resonance: q(n("resonance"), 3),
        filter_key: q(n("filter_key"), 3),
        filter_env: q(n("filter_env"), 3),
        filter_decay: q(n("filter_decay"), 4),
        filter_vel: q(n("filter_vel"), 3),
        detune: q(n("detune"), 2),
        sub: q(n("sub"), 3),
        drive: q(n("drive"), 3),
        ring: q(n("ring"), 3),
        sync: q(n("sync"), 3),
        sync_env: q(n("sync_env"), 3),
        sync_decay: q(n("sync_decay"), 4),
        arp: q(n("arp"), 2),
        glide: q(n("glide"), 4),
        kit: index(&KITS, &s("kit")),
        tremolo: q(n("tremolo"), 3),
        tremolo_rate: q(n("tremolo_rate"), 2),
        ring_mix: q(n("ring_mix"), 3),
        reverb: q(n("reverb"), 3),
        frame_off: if frame != 0.0 { 0 } else { 1 },
        fm_ratio: q(n("fm_ratio"), 4),
        fm_index: q(n("fm_index"), 3),
        fm_env: q(n("fm_env"), 3),
        fm_decay: q(n("fm_decay"), 4),
        fm_vel: q(n("fm_vel"), 3),
        fm_feedback: q(n("fm_feedback"), 3),
        filter_expr: q(n("filter_expr"), 3),
        vel_attack: q(n("vel_attack"), 3),
        vibrato_delay: q(n("vibrato_delay"), 3),
        vibrato_var: q(n("vibrato_var"), 3),
        vibrato_tone: q(n("vibrato_tone"), 3),
        scoop: q(n("scoop"), 2),
        scoop_time: q(n("scoop_time"), 3),
        drift: q(n("drift"), 2),
        spread: q(n("spread"), 3),
        table: t1,
        table2: t2,
        morph: q(n("morph"), 3),
        morph_env: q(n("morph_env"), 3),
        morph_decay: q(n("morph_decay"), 3),
        sweep: if series.is_some() {
            1
        } else {
            n("sweep") as u8
        },
        mod_rate: q(n("mod_rate"), 3),
        mod_shape: index(&MOD_SHAPES, &s("mod_shape")),
        morph_lfo: q(n("morph_lfo"), 3),
        filter_lfo: q(n("filter_lfo"), 3),
        unison: n("unison") as u8,
        unison_detune: q(n("unison_detune"), 2),
        unison_width: q(n("unison_width"), 3),
        noise: q(n("noise"), 3),
        material: index(&MATERIALS, &s("material")),
        strike: q(n("strike"), 3),
        hardness: q(n("hardness"), 3),
        scatter: q(n("scatter"), 3),
        creak: q(n("creak"), 2),
        creak_var: q(n("creak_var"), 3),
        damp: q(n("damp"), 3),
        body: q(n("body"), 3),
        stiff: q(n("stiff"), 3),
        octave: q(n("octave"), 3),
        fm_hz: q(n("fm_hz"), 2),
        decay_key: q(n("decay_key"), 3),
    }
}

/// [song]-asetukset, jotka korvaavat tiedoston arvot (kuten `render.py --reverb …`).
#[derive(Clone, Debug, Default)]
pub struct SongOptions {
    pub reverb: Option<f64>,
    pub room: Option<f64>,
    pub damping: Option<f64>,
    pub frame_rate: Option<f64>,
    pub frame_events: bool,
    pub bank: Option<String>,
    /// Osiot tiedoston perään, kuten tiedostossa: (`"song"`, `"DEFAULT"`, `"3"`, `"program 49"`
    /// tai `"3 program 49"`, rivinumero, [(avain, arvo)]). Niiden arvot voittavat tiedoston.
    pub sections: Vec<(String, usize, Vec<(String, String)>)>,
    /// Tiedosto, jossa `sections` on kirjoitettu (virheisiin); oletus on asetustiedoston nimi.
    pub sections_file: Option<String>,
    /// Vaiennettavat (raita, kanava) -parit, 0-pohjaiset: esimerkiksi laulun melodia, jonka joku
    /// muu laulaa. Kappaleen pituus, ohjaimet ja soitinvaihdot säilyvät.
    pub mute: Vec<(usize, u8)>,
}

impl SongOptions {
    fn apply(
        &self,
        path: &str,
        song: &mut SongSettings,
        sections: &mut Sections,
        banks: &Banks,
    ) -> Result<(), String> {
        let list = self
            .sections
            .iter()
            .map(|(s, line, kv)| {
                let kv = kv
                    .iter()
                    .map(|(k, v)| (k.to_lowercase(), v.clone(), *line))
                    .collect();
                (s.clone(), *line, kv)
            })
            .collect();
        let spath = self.sections_file.as_deref().unwrap_or(path);
        apply(spath, list, false, banks, song, sections)?;
        let mut set = |k: &str, raw: String| -> Result<(), String> {
            let v = parse_value(path, "song", k, &raw, banks)?;
            song.set(k, &v);
            Ok(())
        };
        if let Some(x) = self.reverb {
            set("reverb", x.to_string())?;
        }
        if let Some(x) = self.room {
            set("room", x.to_string())?;
        }
        if let Some(x) = self.damping {
            set("damping", x.to_string())?;
        }
        if let Some(x) = self.frame_rate {
            set("frame_rate", x.to_string())?;
        }
        if self.frame_events {
            set("frame_events", "1".into())?;
        }
        if let Some(b) = &self.bank {
            set("bank", b.clone())?;
        }
        if song.frame_events != 0.0 && song.frame_rate == 0.0 {
            return Err(format!(
                "{path}: [song] frame_events tarvitsee ruututilan (frame_rate)"
            ));
        }
        Ok(())
    }
}

/// Pyöristys kuten Pythonin round(): puolikkaat parilliseen.
fn round_ms(x: f64) -> i64 {
    x.round_ties_even() as i64
}

/// Muuntaa MIDI-tiedoston kappaleeksi (mid2c.py: convert). `name` on tiedoston nimi virheisiin
/// ja kappaleen nimeen (pääte `.mid` pois), `cfg` sen `.mid.cfg`-tiedoston sisältö.
pub fn load_song(
    name: &str,
    mid: &[u8],
    cfg: Option<&str>,
    banks: &Banks,
    options: &SongOptions,
) -> Result<Song, String> {
    let (div, mut events) = smf::parse_midi(mid, name)?;
    for (_, track, _, e) in &mut events {
        if let Raw::Midi(kind @ (0x80 | 0x90), ch, ..) = e {
            if options.mute.contains(&(*track, *ch)) {
                *kind = 0xA0; // ei soi, mutta pitää kappaleen mitan
            }
        }
    }
    let (beats, bars_end, tempo) = smf::beats(div, &events);
    let tracks = smf::tracks(&events);
    let (drums, timed) = smf::drum_channels(smf::ticks_to_ms(div, &events)?);
    let mut programs: BTreeMap<u8, u8> = BTreeMap::new();
    for (_, e) in &timed {
        if let Raw::Midi(0xC0, ch, a, _) = e {
            programs.entry(*ch).or_insert(*a);
        }
    }
    let cfg_name = format!("{name}.cfg");
    let (mut settings, mut sections) = read_settings(&cfg_name, cfg, false, banks)?;
    options.apply(&cfg_name, &mut settings, &mut sections, banks)?;
    let bank = settings.bank.clone();
    let mut cache = BankCache {
        banks,
        read: BTreeMap::new(),
    };
    let prog_of = |ch: u8, programs: &BTreeMap<u8, u8>| programs.get(&ch).map(|p| *p as i32);
    let mut insts = [Instrument::default(); 16];
    for (ch, slot) in insts.iter_mut().enumerate() {
        *slot = c_inst(&make_instrument(
            ch,
            drums[ch],
            prog_of(ch as u8, &programs),
            &sections,
            bank.as_deref(),
            &mut cache,
        )?);
    }
    let mut prog: Vec<Instrument> = Vec::new();
    let mut current = programs.clone();
    // samalla hetkellä: pois ennen päälle
    let order = |kind: u8| match kind {
        0x80 => 0,
        0xB0 => 1,
        0xE0 => 2,
        0xC0 => 3,
        _ => 4,
    };
    let frame_ms = if settings.frame_rate != 0.0 && settings.frame_events != 0.0 {
        1000.0 / settings.frame_rate
    } else {
        0.0
    };
    let mut framed: BTreeMap<(u8, Option<i32>), bool> = BTreeMap::new();
    let mut note_on_at: BTreeMap<(u8, u8), f64> = BTreeMap::new();
    let mut out: Vec<(i64, i32, u8, u8, u8, u8)> = Vec::new();
    let mut loop_ms = None;
    for (raw_ms, e) in &timed {
        let (kind, ch, a, b) = match e {
            Raw::Midi(k, c, a, b) => (*k, *c, *a, *b),
            Raw::Marker(text) => {
                if loop_ms.is_none() && text.trim().eq_ignore_ascii_case("loop") {
                    loop_ms = Some(round_ms(*raw_ms).max(0) as u32);
                }
                continue;
            }
            _ => continue,
        };
        let mut ms = *raw_ms;
        if frame_ms != 0.0 {
            let key = (ch, prog_of(ch, &current));
            let on = match framed.get(&key) {
                Some(on) => *on,
                None => {
                    let m = make_instrument(
                        ch as usize,
                        drums[ch as usize],
                        key.1,
                        &sections,
                        bank.as_deref(),
                        &mut cache,
                    )?;
                    let on = m.get("frame").map(|v| v.n()).unwrap_or(1.0) != 0.0;
                    framed.insert(key, on);
                    on
                }
            };
            if on {
                ms = (raw_ms / frame_ms - 1e-9).ceil() * frame_ms;
                if kind == 0x90 {
                    note_on_at.insert((ch, a), ms);
                } else if kind == 0x80 && ms <= note_on_at.get(&(ch, a)).copied().unwrap_or(-1.0) {
                    ms = note_on_at[&(ch, a)] + frame_ms;
                }
            }
        }
        match kind {
            0x80 => out.push((round_ms(ms), order(kind), ev::OFF, ch, a, b)),
            0x90 => out.push((round_ms(ms), order(kind), ev::ON, ch, a, b)),
            0xB0 if KEEP_CC.contains(&a) => out.push((round_ms(ms), order(kind), ev::CC, ch, a, b)),
            0xE0 => out.push((round_ms(ms), order(kind), ev::BEND, ch, a, b)),
            0xC0 if current.get(&ch) != Some(&a) => {
                current.insert(ch, a);
                let inst = c_inst(&make_instrument(
                    ch as usize,
                    drums[ch as usize],
                    Some(a as i32),
                    &sections,
                    bank.as_deref(),
                    &mut cache,
                )?);
                let idx = match prog.iter().position(|p| *p == inst) {
                    Some(i) => i,
                    None => {
                        if prog.len() >= MAX_PROG {
                            return Err(format!(
                                "{name}: yli {MAX_PROG} eri soitinta soitinvaihdoissa"
                            ));
                        }
                        prog.push(inst);
                        prog.len() - 1
                    }
                };
                out.push((round_ms(ms), order(kind), ev::PROGRAM, ch, idx as u8, 0));
            }
            _ => {}
        }
    }
    out.sort_by_key(|e| (e.0, e.1));
    if options.mute.is_empty() && !out.iter().any(|e| e.2 == ev::ON) {
        return Err(format!("{name}: kappaleessa ei ole yhtään nuottia"));
    }
    let length = timed
        .iter()
        .map(|(ms, _)| round_ms(*ms))
        .chain(out.iter().map(|e| e.0))
        .max()
        .unwrap_or(0);
    let base = name.rsplit(['/', '\\']).next().unwrap_or(name);
    let song_name = if base.to_lowercase().ends_with(".mid") {
        base[..base.len() - 4].to_string()
    } else {
        match base.rfind('.') {
            Some(p) if p > 0 => base[..p].to_string(),
            _ => base.to_string(),
        }
    };
    Ok(Song {
        name: song_name,
        events: out
            .iter()
            .map(|e| Event {
                ms: e.0.max(0) as u32,
                kind: e.2,
                ch: e.3,
                a: e.4,
                b: e.5,
            })
            .collect(),
        length_ms: length.max(0) as u32,
        volume: q(settings.volume, 3),
        inst: insts,
        bass: q(settings.bass, 2),
        prog,
        reverb: q(settings.reverb, 3),
        room: q(settings.room, 3),
        damping: q(settings.damping, 3),
        frame_rate: q(settings.frame_rate, 1),
        loop_ms,
        beats,
        bars_end,
        tempo,
        bank,
        tracks,
    })
}
