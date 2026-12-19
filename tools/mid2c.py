#!/usr/bin/env python3
"""
mid2c – muuntaa MIDI-tiedostot (Standard MIDI File, muoto 0 ja 1)
midisidious-soittimen dataksi (C).

    python3 tools/mid2c.py -o build/gen/music_data.c [--header music.h] songs/*.mid

--header: polku, jolla generoitu tiedosto ottaa mukaan music.h:n (oletus music.h).

MIDIstä otetaan nuotit, ohjaimet (7 voimakkuus, 10 panorointi, 11 ilmaisu,
64 pitopedaali, 120/123 kaikki pois) ja taivutus. Tempomuutokset
lasketaan valmiiksi: tapahtumien aika on millisekunteina. SysEx ja muut
meta-tapahtumat ohitetaan. Kappaleen nimi on tiedostonimi ilman päätettä.

Soittimet ovat kanavittain. Oletus tulee kanavan ensimmäisestä soitinvaihdosta
(General MIDI -ryhmä), kanava 10 on rummut. Oletukset voi korvata tiedostossa
KAPPALE.mid.himmeli.cfg (INI):

    [song]
    volume = 0.8           # koko kappaleen voimakkuus
    [1]                    # MIDI-kanava 1–16
    wave = pulse25         # pulse50 (= square), pulse25, pulse12, triangle,
                           # saw, sine, noise, drums
    attack = 0.01          # sekunteja
    decay = 0.2
    sustain = 0.6          # taso 0–1
    release = 0.1
    volume = 1.0
    pan = -0.3             # -1 vasen … 1 oikea
    transpose = -12        # puolisävelaskelia
    vibrato = 15           # senttejä
    vibrato_rate = 5.5     # Hz
    pwm = 0.1              # pulssinleveyden vaihtelu ± (vain pulse-aallot), SID-tyyliin
    pwm_rate = 0.8         # Hz
    filter = low           # none, low, high, band
    cutoff = 1500          # rajataajuus, Hz (C4:llä, jos filter_key > 0)
    resonance = 1.2        # Q, 0.5–10 (0.707 = ei korostusta)
    filter_key = 0.5       # 0–1: rajataajuus seuraa sävelkorkeutta
    filter_env = 2         # oktaaveja: rajataajuus nuotin alussa, laskee cutoffiin …
    filter_decay = 0.3     # … tässä ajassa (s)
    filter_vel = 1         # oktaaveja lisää täydellä voimakkuudella
    detune = 10            # senttejä: kaksi oskillaattoria ±5 senttiä
    sub = 0.5              # 0–1: siniaalto oktaavia alempana
    drive = 0.4            # 0–1: saturaatio, yläsävelet bassoon
    ring = 1.5             # rengasmodulaatio: kantti 1,5 × sävel (0 = ei)
    sync = 2               # hard sync: orjaoskillaattori 2 × sävel (0 = ei, muuten 1–16) …
    sync_env = 2           # … alussa 2 oktaavia korkeammalla, laskee syncin …
    sync_decay = 0.3       # … tässä ajassa (s)
    arp = 20               # Hz: kanavan soinnut arpeggiona yhdellä äänellä (0 = ei)
    glide = 0.08           # s: liuku kanavan edellisestä nuotista

[song]-osion bass = 4 korostaa koko kappaleen alataajuuksia (dB, low shelf 100 Hz).
Soitinvaihdot kesken kappaleen säilyvät: jokaisella kanavan ja soittimen
yhdistelmällä on oma soitin. Osiot pienimmästä tärkeimpään:

    [DEFAULT]              # kaikki kanavat paitsi rummut
    [program 49]           # GM-soitin 1–128 (tässä String Ensemble 1), kaikilla kanavilla
    [3]                    # kanava 3, kaikki sen soittimet
    [3 program 49]         # kanava 3 soittimella 49

Rumpukanavalla 10 soitin valitsee setin: 49 (GS Orchestra) = orkesterisetti
(patarummut 41–53), muut = vakiosetti; kit = standard / orchestra vaihtaa.
[DEFAULT] ja [program P] eivät koske rumpukanavaa.

[DEFAULT] koskee kaikkia kanavia paitsi rumpukanavaa 10. Tuntematon osio tai avain on virhe.
Vain Pythonin vakiokirjasto.
"""
import argparse
import configparser
import os
import re
import struct
import sys

import lz

CFG_SUFFIX = ".himmeli.cfg"
DRUM_CH = 9

WAVES = {"pulse50": (0, .5), "square": (0, .5), "pulse25": (0, .25), "pulse12": (0, .125),
         "triangle": (1, .5), "saw": (2, .5), "sine": (3, .5), "noise": (4, .5), "drums": (5, .5)}
WAVE_C = ["MUS_PULSE", "MUS_TRIANGLE", "MUS_SAW", "MUS_SINE", "MUS_NOISE", "MUS_DRUMS"]
FILTER_C = ["MUS_FILTER_NONE", "MUS_FILTER_LOW", "MUS_FILTER_HIGH", "MUS_FILTER_BAND"]
FLOAT_KEYS = {"attack": (0, 10), "decay": (0, 10), "sustain": (0, 1), "release": (0, 10),
              "volume": (0, 4), "pan": (-1, 1), "vibrato": (0, 200), "vibrato_rate": (0, 30),
              "pwm": (0, .45), "pwm_rate": (0, 20), "cutoff": (20, 20000), "resonance": (.5, 10),
              "filter_key": (0, 1), "filter_env": (-8, 8), "filter_decay": (0, 10), "filter_vel": (0, 4),
              "detune": (0, 100), "sub": (0, 1), "drive": (0, 1), "ring": (0, 16), "sync": (0, 16),
              "sync_env": (-4, 4), "sync_decay": (0, 10), "arp": (0, 60), "glide": (0, 5)}
SONG_FLOAT_KEYS = {"volume": (0, 4), "bass": (-12, 12)}
SID_KEYS = ("sub", "drive", "ring", "sync", "sync_env", "sync_decay", "arp", "glide")
SID_DEFAULT = dict(zip(SID_KEYS, (0, 0, 0, 0, 0, .3, 0, 0)))
FILTERS = ["none", "low", "high", "band"]                 # MUS_FILTER_* järjestyksessä
INT_KEYS = {"transpose": (-48, 48)}
CHANNEL_KEYS = set(FLOAT_KEYS) | set(INT_KEYS) | {"wave", "filter", "kit"}
KITS = ["standard", "orchestra"]                           # MUS_KIT_* järjestyksessä
KIT_C = ["MUS_KIT_STANDARD", "MUS_KIT_ORCHESTRA"]
ORCHESTRA_KIT = 48                                         # GS: rumpukanavan soitin 48 (1-pohjaisesti 49)
MAX_PROG = 256
SONG_KEYS = {"volume", "bass"}
KEEP_CC = {7, 10, 11, 64, 120, 121, 123}

# soitinkohtaiset poikkeukset GM-ryhmän oletuksiin (soitin 0–127): jousiryhmässä on näppäiltyjä ja lyötyjä
PROGRAM_TONE = {
    45: {"attack": .002, "decay": .3, "sustain": 0, "release": .1, "vibrato": 0, "detune": 0,   # pizzicato
         "filter_env": 1.5, "filter_decay": .15},
    46: {"wave": "triangle", "attack": .002, "decay": 1.2, "sustain": 0, "release": .3,        # harppu
         "vibrato": 0, "detune": 0, "filter": "none"},
    47: {"wave": "triangle", "attack": .002, "decay": .8, "sustain": 0, "release": .3,         # patarummut
         "vibrato": 0, "detune": 0, "filter": "none"},
}

# General MIDI -ryhmä (soitin // 8) -> chiptune-ääni
GM_FAMILY = [
    # aalto      a      d     s    r     vol  vib
    ("pulse25",  .005, .35, .35, .2,  .8,  0),    # piano
    ("triangle", .002, .4,  0,   .2,  .9,  0),    # kellot, marimba
    ("square",   .01,  .1,  .8,  .08, .6,  0),    # urut
    ("pulse25",  .003, .25, .3,  .15, .8,  0),    # kitara
    ("triangle", .005, .2,  .75, .08, 1.0, 0),    # basso
    ("saw",      .08,  .3,  .7,  .3,  .5,  12),   # jouset
    ("saw",      .06,  .3,  .7,  .3,  .5,  10),   # yhtye, kuoro
    ("square",   .03,  .2,  .7,  .1,  .6,  8),    # vaskipuhaltimet
    ("pulse25",  .03,  .2,  .7,  .1,  .6,  10),   # ruoko
    ("triangle", .04,  .2,  .8,  .12, .9,  14),   # huilut, pillit
    ("square",   .005, .2,  .7,  .1,  .55, 12),   # lead
    ("saw",      .3,   .5,  .7,  .5,  .4,  6),    # pad
    ("pulse12",  .02,  .3,  .5,  .3,  .5,  0),    # efektit
    ("pulse25",  .003, .3,  .3,  .2,  .8,  0),    # kansansoittimet
    ("triangle", .002, .2,  0,   .1,  .9,  0),    # lyömäsoittimet
    ("noise",    .01,  .3,  0,   .2,  .4,  0),    # ääniefektit
]

# GM-ryhmän sointi: suodatin, rajataajuus, Q, seuranta, verho (okt), verhon kesto, voimakkuus (okt), detune
NO_FILTER = ("none", 5000, .707, 0, 0, .3, 0, 0)
GM_TONE = [
    ("low", 2500, .7,  .5, 1.5, .4,  1.0, 0),       # piano: kirkas isku, tummuu
    NO_FILTER,                                      # kellot, marimba
    ("low", 3000, .7,  .5, 0,   .3,  0,   6),       # urut: leveä, ei verhoa
    ("low", 2000, 1.0, .5, 2.0, .25, 1.0, 0),       # kitara: näppäys
    NO_FILTER,                                      # basso (kolmio on jo pehmeä)
    ("low", 1800, .7,  .7, .5,  .3,  1.0, 10),      # jouset: leveä, voimakkuus kirkastaa
    ("low", 1500, .7,  .7, 0,   .3,  1.0, 12),      # yhtye, kuoro
    ("low", 1200, 1.2, .7, 1.5, .25, 1.5, 6),       # vaskipuhaltimet: "bwaap"
    ("low", 2500, .8,  .5, .5,  .2,  1.0, 0),       # ruoko
    NO_FILTER,                                      # huilut, pillit
    ("low", 4000, 1.5, .5, 1.0, .3,  .5,  8),       # lead
    ("low", 1200, 1.0, .5, 0,   .3,  1.0, 14),      # pad
    NO_FILTER,                                      # efektit
    NO_FILTER,                                      # kansansoittimet
    NO_FILTER,                                      # lyömäsoittimet
    NO_FILTER,                                      # ääniefektit
]
TONE_KEYS = ("filter", "cutoff", "resonance", "filter_key", "filter_env", "filter_decay", "filter_vel", "detune")


class MidiError(Exception):
    pass


def default_instrument(program, ch):
    if ch == DRUM_CH:
        return {"wave": "drums", "attack": 0, "decay": 0, "sustain": 0, "release": 0,
                "volume": 1.0, "pan": 0.0, "transpose": 0, "vibrato": 0, "vibrato_rate": 5.5,
                "pwm": 0, "pwm_rate": 0, **dict(zip(TONE_KEYS, NO_FILTER)), **SID_DEFAULT,
                "kit": "orchestra" if program == ORCHESTRA_KIT else "standard"}
    w, a, d, s, r, vol, vib = GM_FAMILY[(program or 0) // 8]
    lead = (program or 0) // 8 == 10
    return {"wave": w, "attack": a, "decay": d, "sustain": s, "release": r, "volume": vol,
            "pan": 0.0, "transpose": 0, "vibrato": vib, "vibrato_rate": 5.5,
            "pwm": .15 if lead else 0, "pwm_rate": .8 if lead else 0,
            **dict(zip(TONE_KEYS, GM_TONE[(program or 0) // 8])),
            **SID_DEFAULT, "drive": .35 if (program or 0) // 8 == 4 else 0,   # basso: saturaatio
            "kit": "standard", **PROGRAM_TONE.get(program or 0, {})}


# ---- SMF-lukija -------------------------------------------------------------
def read_vlq(data, i, where):
    v = 0
    for _ in range(4):
        if i >= len(data):
            raise MidiError(where + ": tiedosto loppui kesken")
        b = data[i]
        i += 1
        v = (v << 7) | (b & 0x7F)
        if not b & 0x80:
            return v, i
    raise MidiError(where + ": liian pitkä vaihtuvanmittainen luku")


def read_track(data, where):
    """Palauttaa [(tick, järjestys, tapahtuma)], tapahtuma = ('tempo', us) tai (tyyppi, kanava, a, b)."""
    out, i, tick, status, seq = [], 0, 0, None, 0
    while i < len(data):
        dt, i = read_vlq(data, i, where)
        tick += dt
        if i >= len(data):
            raise MidiError(where + ": tapahtuma puuttuu")
        b = data[i]
        if b == 0xFF:                                   # meta
            if i + 1 >= len(data):
                raise MidiError(where + ": meta-tapahtuma katkesi")
            mtype = data[i + 1]
            ln, i = read_vlq(data, i + 2, where)
            body = data[i:i + ln]
            i += ln
            if mtype == 0x51 and ln == 3:
                out.append((tick, seq, ("tempo", (body[0] << 16) | (body[1] << 8) | body[2])))
                seq += 1
            elif mtype == 0x2F:
                break
            continue
        if b in (0xF0, 0xF7):                           # SysEx
            ln, i = read_vlq(data, i + 1, where)
            i += ln
            continue
        if b & 0x80:
            status = b
            i += 1
        elif status is None:
            raise MidiError(where + ": data ilman tilatavua")
        kind, ch = status & 0xF0, status & 0x0F
        n = 1 if kind in (0xC0, 0xD0) else 2
        if i + n > len(data):
            raise MidiError(where + ": tapahtuma katkesi")
        a = data[i]
        bb = data[i + 1] if n == 2 else 0
        i += n
        if kind == 0x90 and bb == 0:
            kind = 0x80
        out.append((tick, seq, (kind, ch, a, bb)))
        seq += 1
    return out


def parse_midi(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"MThd" or len(data) < 14:
        raise MidiError(path + ": ei MIDI-tiedosto (MThd puuttuu)")
    hlen = struct.unpack(">I", data[4:8])[0]
    fmt, ntrk, div = struct.unpack(">HHH", data[8:14])
    if fmt not in (0, 1):
        raise MidiError("%s: MIDI-muoto %d ei ole tuettu (0 ja 1 ovat)" % (path, fmt))
    pos = 8 + hlen
    events = []
    for t in range(ntrk):
        where = "%s: raita %d" % (path, t + 1)
        if data[pos:pos + 4] != b"MTrk":
            raise MidiError(where + ": MTrk puuttuu")
        ln = struct.unpack(">I", data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + ln]
        if len(body) < ln:
            raise MidiError(where + ": raita on lyhyempi kuin otsikko kertoo")
        events += [(tick, t, seq, ev) for tick, seq, ev in read_track(body, where)]
        pos += 8 + ln
    events.sort(key=lambda e: (e[0], e[1], e[2]))
    return div, events


def ticks_to_ms(div, events):
    """Tempokartta: tickit -> millisekunnit. Palauttaa [(ms, tapahtuma)] ilman tempoja."""
    if div & 0x8000:                                    # SMPTE: kehyksiä/s × tickiä/kehys
        fps = 256 - (div >> 8)
        per_tick = 1000.0 / (fps * (div & 0xFF))
        return [(e[0] * per_tick, e[3]) for e in events if e[3][0] != "tempo"]
    if div == 0:
        raise MidiError("tickejä neljännekselle 0")
    tempo, last_tick, ms, out = 500000, 0, 0.0, []
    for tick, _, _, ev in events:
        ms += (tick - last_tick) * tempo / 1000.0 / div
        last_tick = tick
        if ev[0] == "tempo":
            tempo = ev[1]
        else:
            out.append((ms, ev))
    return out


# ---- asetukset --------------------------------------------------------------
def cfg_path(mid_path):
    return mid_path + CFG_SUFFIX


def parse_value(path, sec, key, raw):
    if key == "wave":
        if raw not in WAVES:
            raise MidiError("%s: [%s] tuntematon wave = %s (on: %s)" % (path, sec, raw, ", ".join(WAVES)))
        return raw
    if key == "kit":
        if raw not in KITS:
            raise MidiError("%s: [%s] tuntematon kit = %s (on: %s)" % (path, sec, raw, ", ".join(KITS)))
        return raw
    if key == "filter":
        if raw not in FILTERS:
            raise MidiError("%s: [%s] tuntematon filter = %s (on: %s)" % (path, sec, raw, ", ".join(FILTERS)))
        return raw
    lo, hi = (SONG_FLOAT_KEYS[key] if sec == "song" else FLOAT_KEYS.get(key)) or INT_KEYS[key]
    try:
        v = int(raw) if key in INT_KEYS else float(raw)
    except ValueError:
        raise MidiError("%s: [%s] virheellinen %s = %s" % (path, sec, key, raw))
    if not lo <= v <= hi:
        raise MidiError("%s: [%s] %s = %s ei ole välillä %s–%s" % (path, sec, key, raw, lo, hi))
    if key == "sync" and 0 < v < 1:
        raise MidiError("%s: [%s] sync = %s: 0 (ei) tai 1–16" % (path, sec, raw))
    return v


SECTION_RE = re.compile(r"(?:(\d+) +)?program +(\d+)|(\d+)")


def section_key(sec):
    """'3' -> (3, None), 'program 49' -> (None, 49), '3 program 49' -> (3, 49); muuten None."""
    m = SECTION_RE.fullmatch(sec)
    if not m:
        return None
    ch = m.group(1) or m.group(3)
    prog = m.group(2)
    ch = int(ch) if ch is not None else None
    prog = int(prog) if prog is not None else None
    if (ch is not None and not 1 <= ch <= 16) or (prog is not None and not 1 <= prog <= 128):
        return None
    return ch, prog


def read_settings(path):
    """Lukee asetustiedoston: (kappaleen asetukset, {osio: {avain: arvo}})."""
    song = {"volume": 1.0, "bass": 0.0}
    sections = {}
    if not os.path.exists(path):
        return song, sections
    # [DEFAULT] luetaan tavallisena osiona, jotta tiedetään, mitä kukin osio itse asettaa
    cp = configparser.ConfigParser(inline_comment_prefixes=("#", ";"), interpolation=None,
                                   default_section="\x00")
    try:
        with open(path, encoding="utf-8") as f:
            cp.read_file(f)
    except configparser.Error as e:
        raise MidiError("%s: %s" % (path, str(e).splitlines()[0]))
    for sec in cp.sections():
        if sec == "song":
            allowed = SONG_KEYS
        elif sec == "DEFAULT":
            allowed = CHANNEL_KEYS
        elif section_key(sec):
            allowed = CHANNEL_KEYS
        else:
            raise MidiError("%s: tuntematon osio [%s] (kanavat 1–16, program 1–128, "
                            "KANAVA program P, DEFAULT tai song)" % (path, sec))
        for key in cp[sec]:
            if key not in allowed:
                raise MidiError("%s: [%s] tuntematon asetus %s" % (path, sec, key))
        values = {key: parse_value(path, sec, key, raw) for key, raw in cp[sec].items()}
        if sec == "song":
            song.update(values)
        else:
            sections[sec if sec == "DEFAULT" else section_key(sec)] = values
    return song, sections


def make_instrument(ch, program, sections):
    """Kanavan ch (0–15) soitin soittimella program (0–127 tai None): GM-oletus ja asetukset."""
    inst = default_instrument(program, ch)
    p = (program or 0) + 1
    order = ([] if ch == DRUM_CH else ["DEFAULT", (None, p)]) + [(ch + 1, None), (ch + 1, p)]
    for sec in order:
        inst.update(sections.get(sec, {}))
    return inst


def convert(path):
    div, events = parse_midi(path)
    timed = ticks_to_ms(div, events)
    programs = {}
    for _, ev in timed:
        if ev[0] == 0xC0 and ev[1] not in programs:
            programs[ev[1]] = ev[2]
    settings, sections = read_settings(cfg_path(path))
    insts = [make_instrument(ch, programs.get(ch), sections) for ch in range(16)]
    prog, prog_index, current = [], {}, dict(programs)     # soitinvaihtojen soittimet, samat kerran
    out = []
    order = {0x80: 0, 0xB0: 1, 0xE0: 2, 0xC0: 3, 0x90: 4}  # samalla hetkellä: pois ennen päälle
    for ms, (kind, ch, a, b) in timed:
        if kind == 0x80:
            out.append((round(ms), order[kind], "MEV_OFF", ch, a, b))
        elif kind == 0x90:
            out.append((round(ms), order[kind], "MEV_ON", ch, a, b))
        elif kind == 0xB0 and a in KEEP_CC:
            out.append((round(ms), order[kind], "MEV_CC", ch, a, b))
        elif kind == 0xE0:
            out.append((round(ms), order[kind], "MEV_BEND", ch, a, b))
        elif kind == 0xC0 and current.get(ch) != a:
            current[ch] = a
            c = c_inst(make_instrument(ch, a, sections))
            if c not in prog_index:
                if len(prog) >= MAX_PROG:
                    raise MidiError("%s: yli %d eri soitinta soitinvaihdoissa" % (path, MAX_PROG))
                prog_index[c] = len(prog)
                prog.append(make_instrument(ch, a, sections))
            out.append((round(ms), order[kind], "MEV_PROGRAM", ch, prog_index[c], 0))
    out.sort(key=lambda e: (e[0], e[1]))
    if not any(e[2] == "MEV_ON" for e in out):
        raise MidiError(path + ": kappaleessa ei ole yhtään nuottia")
    length = max(round(ms) for ms, _ in timed) if timed else 0
    name = os.path.basename(path)
    name = name[:-4] if name.lower().endswith(".mid") else os.path.splitext(name)[0]
    return {"name": name, "events": [(e[0], e[2], e[3], e[4], e[5]) for e in out],
            "length": length, "volume": settings["volume"], "bass": settings["bass"], "insts": insts,
            "prog": prog}


def c_ident(name):
    return "song_" + re.sub(r"[^0-9A-Za-z_]", "_", name).lower()


def c_inst(i):
    wave, pw = WAVES[i["wave"]]
    return ("{%s, %.3ff, %.4ff, %.4ff, %.3ff, %.4ff, %.3ff, %.3ff, %.2ff, %.1ff, %d, %.3ff, %.2ff, "
            "%s, %.1ff, %.3ff, %.3ff, %.3ff, %.4ff, %.3ff, %.2ff, "
            "%.3ff, %.3ff, %.3ff, %.3ff, %.3ff, %.4ff, %.2ff, %.4ff, %s}") % (
        WAVE_C[wave], pw, i["attack"], i["decay"], i["sustain"], i["release"], i["volume"],
        i["pan"], i["vibrato_rate"], i["vibrato"], i["transpose"], i["pwm"], i["pwm_rate"],
        FILTER_C[FILTERS.index(i["filter"])], i["cutoff"], i["resonance"], i["filter_key"],
        i["filter_env"], i["filter_decay"], i["filter_vel"], i["detune"],
        *(i[k] for k in SID_KEYS), KIT_C[KITS.index(i["kit"])])


MEV = {"MEV_OFF": 0, "MEV_ON": 1, "MEV_CC": 2, "MEV_BEND": 3, "MEV_PROGRAM": 4}   # midisidious.h


def varint(n):
    out = bytearray()
    while True:
        b = n & 127
        n >>= 7
        out.append(b | (128 if n else 0))
        if not n:
            return bytes(out)


def pack_events(songs):
    """Kappaleiden tapahtumat peräkkäin: aika-ero edelliseen (varint, ms), tyyppi, kanava, a, b.
    Jokaisen kappaleen ensimmäinen aika on suhteessa nollaan."""
    raw = bytearray()
    for s in songs:
        prev = 0
        for ms, t, ch, a, b in s["events"]:
            if ms < prev:
                raise ValueError("mid2c: tapahtumat eivät ole aikajärjestyksessä")
            raw += varint(ms - prev) + bytes((MEV[t], ch, a, b))
            prev = ms
    return bytes(raw)


def write_c(songs, out, header="music.h"):
    raw = pack_events(songs)
    packed = lz.compress(raw)
    nev = sum(len(s["events"]) for s in songs)
    with open(out, "w", encoding="utf-8") as o:
        o.write("/* GENEROITU tools/mid2c.py:llä – älä muokkaa käsin. */\n")
        o.write("/* Tapahtumat LZ-pakattuna (tools/lz.py); music_init() purkaa ne MUSIC_EVENTS:iin. */\n")
        o.write('#include "%s"\n\n' % header)
        o.write("/* %d tapahtumaa: %d tavua -> %d tavua pakattuna */\n" % (nev, len(raw), len(packed)))
        o.write(lz.c_bytes("MUSIC_PACKED", packed))
        o.write("const int MUSIC_PACKED_SIZE = %d;\n" % len(packed))
        o.write("const int MUSIC_RAW_SIZE = %d;\n" % len(raw))
        o.write("const int MUSIC_EVENT_COUNT = %d;\n" % nev)
        o.write("const uint32_t MUSIC_RAW_HASH = 0x%08xu;\n" % lz.fnv1a(raw))
        o.write("MusicEvent MUSIC_EVENTS[%d];\n\n" % max(1, nev))
        for n, s in enumerate(songs):
            if s.get("prog"):
                o.write("static const MusicInstrument SONG_PROG_%d[%d] = {   /* %s: soitinvaihdot */\n"
                        % (n, len(s["prog"]), s["name"]))
                for i in s["prog"]:
                    o.write("    %s,\n" % c_inst(i))
                o.write("};\n")
        o.write("MusicSong MUSIC_LIST[%d] = {\n" % max(1, len(songs)))
        if not songs:
            o.write("    {0, 0, 0, 0, 0, {{0}}}\n")
        for n, s in enumerate(songs):
            o.write('    {"%s", 0, %d, %d, %.3ff, {\n' % (s["name"], len(s["events"]), s["length"], s["volume"]))
            for i in s["insts"]:
                o.write("        %s,\n" % c_inst(i))
            o.write("    }, %.2ff, %s, %d},\n" % (s.get("bass", 0.0), "SONG_PROG_%d" % n if s.get("prog") else "0",
                                                len(s.get("prog", []))))
        o.write("};\nconst int MUSIC_COUNT = %d;\n" % len(songs))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-o", "--out", required=True)
    ap.add_argument("--header", default="music.h")
    ap.add_argument("files", nargs="*")
    args = ap.parse_args()
    try:
        songs = [convert(f) for f in sorted(args.files)]
    except (MidiError, OSError) as e:
        sys.exit("mid2c: %s" % e)
    for s in songs:
        print("mid2c: %s: %d tapahtumaa, %.1f s" % (s["name"], len(s["events"]), s["length"] / 1000.0),
              file=sys.stderr)
    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    write_c(songs, args.out, args.header)


if __name__ == "__main__":
    main()
