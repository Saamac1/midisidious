#!/usr/bin/env python3
"""
mid2c – muuntaa MIDI-tiedostot (Standard MIDI File, muoto 0 ja 1)
midisidious-soittimen dataksi (C).

    python3 tools/mid2c.py -o build/gen/music_data.c [--header music.h] songs/*.mid

--header: polku, jolla generoitu tiedosto ottaa mukaan music.h:n (oletus music.h).

MIDIstä otetaan nuotit, ohjaimet (7 voimakkuus, 10 panorointi, 11 ilmaisu,
64 pitopedaali, 91 kaikulähetys, 120/123 kaikki pois) ja taivutus. Tempomuutokset
lasketaan valmiiksi: tapahtumien aika on millisekunteina. SysEx ja muut
meta-tapahtumat ohitetaan. Kappaleen nimi on tiedostonimi ilman päätettä.

Soittimet ovat kanavittain. Oletus tulee kanavan ensimmäisestä soitinvaihdosta
(General MIDI -ryhmä), kanava 10 on rummut. Oletukset voi korvata tiedostossa
KAPPALE.mid.cfg (INI):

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
    ring_mix = 0.4         # 0–1: rengasmodulaation osuus (1 = SID: perussävel katoaa)
    tremolo = 0.3          # 0–1: voimakkuuden vaihtelu …
    tremolo_rate = 6       # … Hz
    reverb = 0.5           # 0–1: lähetys master-kaikuun ([song] reverb)
    frame = 0              # 1 = ruututilassa (oletus), 0 = modulaatiot tasaisina
    fm_index = 1.5         # FM (2 operaattoria): modulaatioindeksi, 0 = ei (wave = fm: sinikantaja) …
    fm_ratio = 1           # … modulaattori 1 × sävel (ei-kokonaisluku = kellot)
    fm_hz = 180            # … tai kiinteästi 180 Hz sävelestä riippumatta (0 = fm_ratio)
    fm_env = 3             # lisäindeksiä nuotin alussa, laskee … (< 0: nousee, vaski)
    fm_decay = 0.4         # … tässä ajassa (s)
    fm_vel = 2             # lisäindeksiä täydellä voimakkuudella
    fm_feedback = 0.3      # 0–1: modulaattori itseensä (sini -> saha)
    filter_expr = 1.5      # oktaaveja: ilmaisu (CC 11) kirkastaa, hiljainen tummempi
    vel_attack = 2         # hiljainen nuotti alkaa hitaammin (attack × 1 + 2·(1 − voimakkuus))
    vibrato_delay = 0.3    # s: vibrato voimistuu nollasta täyteen
    vibrato_var = 0.5      # 0–1: vibraton nopeus, syvyys ja vaihe vaihtelevat nuoteittain
    vibrato_tone = 0.4     # oktaaveja: vibrato heiluttaa myös sävyä (kopan resonanssit)
    scoop = 15             # senttejä: sävel alkaa alakanttiin ja nousee paikalleen …
    scoop_time = 0.05      # … tässä ajassa (s)
    drift = 4              # senttejä: vire vaeltaa hitaasti (jousiryhmä)
    spread = 0.5           # 0–1: nuotit leviävät stereokuvaan panoroinnin ympärille

[song]-osion bass = 4 korostaa koko kappaleen alataajuuksia (dB, low shelf 100 Hz);
reverb = 0.25 kytkee master-kaiun (room = tilan koko, damping = diskantin vaimeneminen, 0–1).
frame_rate = 50 kytkee ruututilan: vibrato, PWM, tremolo, arpeggio, glide, suodattimen ja syncin
pyyhkäisyt ja rumpujen putoava sävel porrastuvat ruutuihin kuin C64-soittorutiinissa (60 = NTSC,
100–200 = multispeed). frame_events = 1 siirtää lisäksi mukana olevien kanavien tapahtumat
seuraavaan ruutuun (ajoitus kuin soittorutiinissa).
Soitinvaihdot kesken kappaleen säilyvät: jokaisella kanavan ja soittimen
yhdistelmällä on oma soitin. Osiot pienimmästä tärkeimpään:

    [DEFAULT]              # kaikki kanavat paitsi rummut
    [program 49]           # GM-soitin 1–128 (tässä String Ensemble 1), kaikilla kanavilla
    [3]                    # kanava 3, kaikki sen soittimet
    [3 program 49]         # kanava 3 soittimella 49

Rumpukanavalla 10 soitin valitsee setin: 49 (GS Orchestra) = orkesterisetti
(patarummut 41–53), 33 = jazz, 41 = brush (vispilät), muut = vakiosetti;
kit = standard / orchestra / jazz / brush / pop vaihtaa.
Rolandin GS-komento (SysEx 40 1x 15) tekee muustakin kanavasta rumpukanavan tai kanavasta 10
tavallisen; viimeinen komento ennen kanavan ensimmäistä nuottia ratkaisee.
[DEFAULT] ja [program P] eivät koske rumpukanavia.

[DEFAULT] koskee kaikkia kanavia paitsi rumpukanavia. Tuntematon osio tai avain on virhe.
Vain Pythonin vakiokirjasto.
"""
import argparse
import configparser
import math
import os
import re
import struct
import sys

import lz

CFG_SUFFIX = ".cfg"
OLD_CFG_SUFFIX = ".himmeli.cfg"      # nimi ennen 23.12.2026: luetaan yhä, jos uutta ei ole
DRUM_CH = 9                          # GM; GS-komento voi muuttaa (drum_channels)

WAVES = {"pulse50": (0, .5), "square": (0, .5), "pulse25": (0, .25), "pulse12": (0, .125),
         "triangle": (1, .5), "saw": (2, .5), "sine": (3, .5), "noise": (4, .5), "drums": (5, .5),
         "fm": (3, .5), "table": (6, .5), "modal": (7, .5),
         "string": (8, .5)}                  # fm = sini kantajana (FM:n määrä fm_index)
WAVE_C = ["MUS_PULSE", "MUS_TRIANGLE", "MUS_SAW", "MUS_SINE", "MUS_NOISE", "MUS_DRUMS", "MUS_TABLE", "MUS_MODAL",
          "MUS_STRING"]
# wave = modal: materiaalit MUS_MAT_* järjestyksessä
MATERIALS = ["bell", "bar", "coin", "blade", "wood", "plank", "glass", "stone"]
# wave = table: aallot (midisidious.c, wt_harm) – vokaalit ja urkurekisterit
TABLES = (["a", "e", "i", "o", "u", "principal", "flute", "plenum", "drawbar", "reed"] +
          ["%s%d" % (s, n) for s in ("digi", "metal", "glass", "pulse") for n in range(1, 7)])
# PPG-sarjat: table = NIMI kulkee morphilla sarjan aaltojen kautta (table..table2, sweep = 1)
SERIES = {"vocal": ("a", "u"), "digi": ("digi1", "digi6"), "metal": ("metal1", "metal6"),
          "glass": ("glass1", "glass6"), "pulse": ("pulse1", "pulse6")}
MOD_SHAPES = ["sine", "random"]
BANK_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "banks")
FILTER_C = ["MUS_FILTER_NONE", "MUS_FILTER_LOW", "MUS_FILTER_HIGH", "MUS_FILTER_BAND"]
FLOAT_KEYS = {"attack": (0, 10), "decay": (0, 10), "sustain": (0, 1), "release": (0, 10),
              "volume": (0, 4), "pan": (-1, 1), "vibrato": (0, 200), "vibrato_rate": (0, 30),
              "pwm": (0, .45), "pwm_rate": (0, 20), "cutoff": (20, 20000), "resonance": (.5, 10),
              "filter_key": (0, 1), "filter_env": (-8, 8), "filter_decay": (0, 10), "filter_vel": (0, 4),
              "detune": (0, 100), "sub": (0, 1), "drive": (0, 1), "ring": (0, 16), "sync": (0, 16),
              "sync_env": (-4, 4), "sync_decay": (0, 10), "arp": (0, 60), "glide": (0, 5),
              "tremolo": (0, 1), "tremolo_rate": (0, 30), "ring_mix": (0, 1), "reverb": (0, 1),
              "frame": (0, 1), "fm_ratio": (.0625, 32), "fm_index": (0, 20), "fm_env": (-20, 20),
              "fm_decay": (0, 10), "fm_vel": (0, 10), "fm_feedback": (0, 1),
              "filter_expr": (0, 4), "vel_attack": (0, 4), "vibrato_delay": (0, 5), "vibrato_var": (0, 1),
              "vibrato_tone": (0, 4), "scoop": (0, 100), "scoop_time": (0, 1),
              "drift": (0, 50), "spread": (0, 1), "morph": (0, 1), "morph_env": (-1, 1),
              "morph_decay": (0, 10), "sweep": (0, 1), "mod_rate": (0, 20), "morph_lfo": (-1, 1),
              "filter_lfo": (-4, 4), "unison_detune": (0, 100), "unison_width": (0, 1), "noise": (0, 1),
              "strike": (0, .5), "hardness": (0, 1), "scatter": (0, 1), "creak": (0, 2000), "creak_var": (0, 1),
              "damp": (0, 1), "body": (0, 1), "stiff": (0, 1), "octave": (0, 1), "fm_hz": (0, 8000), "decay_key": (0, 2)}
SONG_FLOAT_KEYS = {"volume": (0, 4), "bass": (-12, 12), "reverb": (0, 1), "room": (0, 1), "damping": (0, 1),
                   "frame_rate": (0, 400), "frame_events": (0, 1)}
SONG_DEFAULT = {"volume": 1.0, "bass": 0.0, "reverb": 0.0, "room": .7, "damping": .5,
                "frame_rate": 0, "frame_events": 0, "bank": None}
MIN_FRAME_RATE = 10
SWITCH_KEYS = {"frame", "frame_events", "sweep"}                   # 0 tai 1
SID_KEYS = ("sub", "drive", "ring", "sync", "sync_env", "sync_decay", "arp", "glide")
SID_DEFAULT = dict(zip(SID_KEYS, (0, 0, 0, 0, 0, .3, 0, 0)))
EXTRA_KEYS = ("tremolo", "tremolo_rate", "ring_mix", "reverb")
# kaikulähetys GM-ryhmittäin: bassot kuivempia (ei puuroa), yhtyeet, kuorot ja padit märempiä
FAMILY_REVERB = {4: .2, 6: .65, 11: .75}
EXTRA_DEFAULT = {"tremolo": 0, "tremolo_rate": 5, "ring_mix": 1, "frame": 1}
FM_KEYS = ("fm_ratio", "fm_index", "fm_env", "fm_decay", "fm_vel", "fm_feedback")
FM_DEFAULT = {**dict(zip(FM_KEYS, (1, 0, 0, .5, 0, 0))), "fm_hz": 0, "decay_key": 0}
BOW_KEYS = ("filter_expr", "vel_attack", "vibrato_delay", "vibrato_var", "vibrato_tone",
            "scoop", "scoop_time", "drift", "spread")
BOW_DEFAULT = {**dict.fromkeys(BOW_KEYS, 0), "scoop_time": .05}
WT_KEYS = ("morph", "morph_env", "morph_decay")
WT_DEFAULT = {"table": "a", "table2": "none", "morph": 0, "morph_env": 0, "morph_decay": .5}
# dronet: hidas LFO, unison, kohinakerros (oletukset pois)
PPG_DEFAULT = {"sweep": 0, "mod_rate": 0, "mod_shape": "sine", "morph_lfo": 0, "filter_lfo": 0,
               "unison": 1, "unison_detune": 0, "unison_width": 0, "noise": 0}
MODAL_KEYS = ("strike", "hardness", "scatter", "creak", "creak_var", "damp", "body", "stiff", "octave")
MODAL_DEFAULT = {"material": "bell", **dict(zip(MODAL_KEYS, (.3, .6, 0, 0, .5, .5, 0, 0, 0)))}
FILTERS = ["none", "low", "high", "band"]                 # MUS_FILTER_* järjestyksessä
INT_KEYS = {"transpose": (-48, 48), "unison": (1, 7)}
CHANNEL_KEYS = set(FLOAT_KEYS) | set(INT_KEYS) | {"wave", "filter", "kit", "table", "table2", "mod_shape", "bank", "material"}
KITS = ["standard", "orchestra", "jazz", "brush", "pop"]   # MUS_KIT_* järjestyksessä
KIT_C = ["MUS_KIT_STANDARD", "MUS_KIT_ORCHESTRA", "MUS_KIT_JAZZ", "MUS_KIT_BRUSH", "MUS_KIT_POP"]
PROGRAM_KIT = {32: "jazz", 40: "brush", 48: "orchestra"}   # GS: rumpukanavan soitin (1-pohjaisesti 33, 41, 49)
MAX_PROG = 256
SONG_KEYS = set(SONG_FLOAT_KEYS) | {"bank"}
KEEP_CC = {7, 10, 11, 64, 91, 120, 121, 123}

# GM-soittimet (0–127) SID-tyyliin: poikkeukset ryhmän oletuksiin (GM_FAMILY, GM_TONE). Kellot ja
# metallit, sähköpianot ja vaskisektio FM:llä, muut kellot rengasmodulaatiolla (ring_mix säilyttää perussävelen), bassot subilla, saturaatiolla ja
# resonoivalla suodattimella, puhaltimet ja padit pulssinleveyden vaihtelulla, leadit syncillä.
def _t(**kw):
    return kw


PLUCK = _t(attack=.002, sustain=0, vibrato=0, detune=0)
# orkesterin kaksoisruoko: leveä pulssi, hiljainen PWM ja ilmaisu kapean SID-surinan sijaan
REED = _t(wave="pulse25", pwm=.05, pwm_rate=.5, vibrato=8, filter_key=.5,
          filter_expr=2, vel_attack=2, vibrato_delay=.3, vibrato_var=.6)
# orkesterivaski: saha, loiva resonanssi ja maltillinen "bwaap"; ilmaisu ja voimakkuus avaavat
BRASS = _t(wave="saw", resonance=.8, detune=2, filter_env=.8, filter_decay=.3, filter_vel=1,
           filter_expr=1.5, vel_attack=1.5, vibrato_delay=.4, vibrato_var=.5)
# urut: wavetable, ei vibratoa, loiva alipäästö vain sähinälle
ORGAN = _t(wave="table", vibrato=0, pwm=0, cutoff=5000, resonance=.707, filter_env=0, filter_vel=0,
           filter_key=0)
# kuoro: wavetable-vokaali, hidas alku, elävä vibrato, vire vaeltaa, laulajat leviävät
CHOIR = _t(wave="table", pwm=0, attack=.2, release=.4, vibrato=9, vibrato_delay=.35, vibrato_var=.8,
           drift=6, spread=.5, detune=8, cutoff=4000, resonance=.707, filter_env=0, filter_vel=.3,
           filter_key=0, filter_expr=1)
# jousisoittimet: ilmaisu ja voimakkuus kirkastavat, vibrato elää nuoteittain
BOWED = _t(filter_expr=2.5, vel_attack=3, vibrato_var=.8)


def _soft(cutoff, key=0.0):
    """FM:n perään loiva alipäästö ilman verhoa: leikkaa ylimmän sähinän, isku säilyy."""
    return _t(filter="low", cutoff=cutoff, resonance=.707, filter_key=key, filter_env=0, filter_vel=0)


# näpätty kieli (Karplus–Strong): kaikki muu pois, sointi vaimenee kielessä
STRING = _t(wave="string", attack=0, vibrato=0, detune=0, sub=0, drive=0, filter="none",
            filter_env=0, filter_vel=0, noise=.06, scatter=.15)
# modaalisynteesi: isku soittaa kappaleen ominaisvärähtelyt
MODAL = _t(wave="modal", attack=0, vibrato=0, detune=0, sub=0, filter="none", filter_env=0, filter_vel=0)


# flyygeli: huopavasara, kaksi kieltä; basso soi pitkään, diskantti lyhyesti. Vain, kun pankki tai
# asetukset eivät valitse aaltoa: muuten pohjana on SID-flyygeli GM_PROGRAM[0], jotta `wave = pulse25`
# perii siltä suodattimen ja verhot kuten ennenkin.
PIANO = dict(STRING, attack=0, sustain=1, decay=7, decay_key=.6, release=.14, volume=.83, noise=.02,
             scatter=.05, strike=.13, hardness=.6, damp=.5, stiff=.15, body=.2,
             unison=2, unison_detune=2, unison_width=.35,
             filter="low", cutoff=800, resonance=.707, filter_key=.4, filter_vel=4)

GM_PROGRAM = {
    # piano
    0: _t(wave="saw", detune=3, filter="low", cutoff=1200, resonance=.707,       # flyygeli: vasaran isku
          filter_key=.5, filter_env=1.5, filter_decay=.4, filter_vel=1, volume=1.4),  # kirkas, tummuu
    1: _t(cutoff=3500),                                                          # kirkas piano
    2: _t(detune=6),                                                             # sähköflyygeli
    3: _t(detune=25),                                                            # honky-tonk
    4: _t(wave="fm", decay=1.0, sustain=.25, release=.3, **_soft(3000, .5),      # Rhodes (FM)
          tremolo=.15, tremolo_rate=4, fm_index=.35, fm_env=2, fm_decay=.5, fm_vel=1.3),
    5: _t(wave="fm", detune=8, decay=1.0, sustain=.3, release=.3, volume=1.6,   # FM-piano
          **_soft(3500, .5), fm_index=.7, fm_env=2.7, fm_decay=.3, fm_vel=2),
    6: _t(**{**STRING, "noise": .3}, decay=2.2, release=.06, strike=.13, hardness=.95, damp=.5, body=.45,   # cembalo:
          stiff=.4, octave=.45, volume=0.78),                                       # 8' ja 4', jäykät kielet
    7: _t(wave="pulse12", decay=.3, sustain=.2, cutoff=1500, resonance=3,        # clavinet
          filter_env=2.5, filter_decay=.12, filter_vel=1.5),
    # kellot ja mallet-soittimet
    8: _t(wave="fm", fm_ratio=4, fm_index=.2, fm_env=1.3, fm_decay=.3, decay=.8, release=.4,    # celesta
          **_soft(7000)),
    9: _t(**MODAL, material="bar", decay=2, release=1.2, strike=.3, hardness=.75, scatter=.05, volume=0.95),   # kellopeli
    10: _t(ring=3, ring_mix=.2, decay=.9),                                       # soittorasia
    11: _t(wave="fm", fm_ratio=4, fm_index=.2, fm_env=1, fm_decay=.4,           # vibrafoni
           decay=1.8, release=.6, tremolo=.35, tremolo_rate=5.5, **_soft(5000)),
    12: _t(**MODAL, material="wood", decay=.9, release=.5, strike=.4, hardness=.45, scatter=.1, volume=0.55),  # marimba
    13: _t(ring=3, ring_mix=.15, decay=.25),                                     # ksylofoni
    14: _t(wave="fm", fm_ratio=3.5, fm_index=1.3, fm_env=2, fm_decay=2, decay=3.0, release=1.0,  # putkikellot
           **_soft(5000)),
    15: _t(wave="pulse12", decay=.8, filter="low", cutoff=3000, filter_env=1.5,  # dulcimer
           filter_decay=.2, detune=10),
    # urut
    # urut wavetablella: rekisterien osasävelet suoraan aaltoon (sub = 16')
    16: _t(**ORGAN, table="drawbar", sub=.5, volume=.98),                        # drawbar
    17: _t(**ORGAN, table="drawbar", table2="principal", morph_env=1,           # perkussiourut: 2 2/3'
           morph_decay=.3, sub=.4, volume=.81),                                  # isku vaimenee
    18: _t(**ORGAN, table="drawbar", drive=.4, sub=.4, detune=6, tremolo=.2,    # rock-urut (leslie)
           tremolo_rate=6, volume=.62),
    19: _t(**ORGAN, table="plenum", sub=.6, detune=3, attack=.06, release=.5,   # kirkkourut: plenum
           reverb=.8, volume=.8),
    20: _t(**dict(ORGAN, cutoff=4000), table="reed", detune=5, volume=1.31),    # harmoni (ruokopilli)
    21: _t(wave="pulse25", detune=18, attack=.03, cutoff=2500),                  # harmonikka (musette)
    22: _t(wave="pulse12", vibrato=15, attack=.03, cutoff=2500, filter_vel=1, detune=0),   # huuliharppu
    23: _t(wave="pulse25", detune=14),                                           # bandoneon
    # kitarat
    24: _t(**STRING, decay=2.6, release=.08, strike=.2, hardness=.7, damp=.55, body=.7, volume=0.86),   # nailon
    25: _t(cutoff=2500, detune=5),                                               # teräs
    26: _t(cutoff=900, filter_env=1),                                            # jazz
    27: _t(decay=.6, cutoff=2000, filter_env=1.5),                               # puhdas sähkö
    28: _t(decay=.12, sustain=0, cutoff=800, filter_decay=.05),                  # vaimennettu
    29: _t(wave="saw", drive=.7, decay=.3, sustain=.7, cutoff=3000, filter_env=0,   # särö
           resonance=1.2, detune=6),
    30: _t(**{**STRING, "drive": .9, "filter": "low"}, decay=5, release=.06, strike=.12, hardness=.9,   # distortion
           damp=.25, cutoff=3500, resonance=.8, filter_key=0, volume=0.76),
    31: _t(wave="sine", decay=1.0, sustain=0, filter="none"),                    # huiluäänet
    # bassot
    32: _t(**STRING, decay=1.6, release=.1, strike=.25, hardness=.45, damp=.75, body=.6, volume=1.10),  # kontrabasso (jazz)
    33: _t(**STRING, decay=2.5, release=.06, strike=.15, hardness=.6, damp=.6, volume=1.75),            # sormibasso
    34: _t(**STRING, decay=2.5, release=.06, strike=.1, hardness=.85, damp=.45, volume=1.17),           # plektrabasso
    35: _t(sub=.3, glide=.06, vibrato=8, drive=.25),                             # nauhaton
    36: _t(wave="pulse12", filter="low", cutoff=600, resonance=3, filter_env=3,  # slap 1
           filter_decay=.07, filter_vel=1.5, sub=.3, drive=.3, decay=.25, sustain=.3),
    37: _t(wave="pulse25", filter="low", cutoff=600, resonance=3, filter_env=3,  # slap 2
           filter_decay=.07, filter_vel=1.5, sub=.3, drive=.3, decay=.25, sustain=.3),
    38: _t(wave="saw", filter="low", cutoff=250, resonance=4, filter_key=.5,     # syntikkabasso 1 (SID)
           filter_env=3.5, filter_decay=.18, filter_vel=1, sub=.5, drive=.4),
    39: _t(wave="fm", **_soft(1500, .5), fm_index=.7, fm_env=2.7, fm_decay=.15,  # syntikkabasso 2 (FM-basso)
           fm_feedback=.2, fm_vel=1.3, sub=.3, glide=.03, volume=1.3),
    # jouset
    40: _t(**BOWED, vibrato=14, cutoff=2500, vibrato_delay=.45, vibrato_tone=.7,  # viulu
          scoop=15, drift=3, spread=.15),
    41: _t(**BOWED, cutoff=2000, vibrato_delay=.5, vibrato_tone=.6,               # alttoviulu
          scoop=12, drift=3, spread=.15),
    42: _t(**BOWED, cutoff=1500, sub=.2, vibrato_delay=.55, vibrato_tone=.55,     # sello
          scoop=10, drift=3, spread=.15),
    43: _t(**BOWED, cutoff=900, sub=.4, drive=.2, vibrato_delay=.65, vibrato_tone=.35,   # kontrabasso
          scoop=8, drift=3, spread=.15),
    44: _t(**BOWED, tremolo=.6, tremolo_rate=9, vibrato_delay=.45, vibrato_tone=.35,   # tremolojouset
          scoop=6, drift=4, spread=.4),
    45: _t(**PLUCK, decay=.3, release=.1, filter_env=1.5, filter_decay=.15),     # pizzicato
    46: _t(**STRING, decay=4.5, release=.8, strike=.3, hardness=.7, damp=.34, body=.15, volume=0.42),   # harppu
    47: _t(**PLUCK, wave="triangle", decay=.8, release=.3, filter="none", sub=.3),   # patarummut
    # yhtyeet ja kuorot
    48: _t(**BOWED, vibrato_delay=.65, vibrato_tone=.45, scoop=6, drift=5, spread=.6),                        # jousisto
    49: _t(**BOWED, attack=.25, vibrato_delay=.65, vibrato_tone=.45, scoop=6,
           drift=5, spread=.6),            # hidas jousisto
    50: _t(detune=16, cutoff=2500, filter_env=1, filter_decay=.5),               # syntikkajouset 1
    51: _t(wave="pulse25", pwm=.2, pwm_rate=.6, detune=10),                      # syntikkajouset 2
    # kuoro wavetablella: vokaalien formantit pysyvät paikallaan, laulajat eri vireessä ja paikoissa
    52: _t(**CHOIR, table="a", volume=.96),                                      # kuoro aa
    53: _t(**CHOIR, table="o", table2="u", morph=.4, volume=.66),                # kuoro oo
    54: _t(**dict(CHOIR, vibrato_delay=.2, drift=2, spread=.3), table="a",      # syntikkaääni: u -> a
           table2="u", morph_env=1, morph_decay=.8, volume=1.11),
    55: _t(wave="saw", attack=.002, decay=.4, sustain=0, release=.2, sync=2,     # orkesteri-isku
           sync_env=2, sync_decay=.15, drive=.5, sub=.4, detune=15),
    # vasket
    56: _t(**BRASS, cutoff=1300, volume=1.15),                                   # trumpetti
    57: _t(**BRASS, cutoff=800, sub=.2, volume=1.07),                            # pasuuna
    58: _t(**BRASS, cutoff=450, sub=.4, drive=.15, volume=.74),                  # tuuba
    59: _t(**dict(BRASS, wave="pulse25", resonance=1.5, filter_env=.5),          # sordinotrumpetti
           cutoff=1200, volume=.7),
    60: _t(**dict(BRASS, filter_env=.6), cutoff=550, attack=.05, volume=1.03),   # käyrätorvi
    61: _t(wave="fm", **_soft(2500, .5), detune=12, fm_index=1.7, fm_env=-1.3,  # vaskisektio (FM)
           fm_decay=.08, fm_feedback=.25, fm_vel=1),
    62: _t(wave="saw", detune=10, cutoff=700, resonance=2, filter_env=3,         # syntikkavaski 1
          filter_decay=.3, filter_vel=1),
    63: _t(wave="pulse25", pwm=.2, pwm_rate=.7, cutoff=900, resonance=1.5,      # syntikkavaski 2
          filter_env=2, filter_decay=.4),
    # ruokopuhaltimet
    64: _t(pwm=.08, pwm_rate=.6, vibrato=10, cutoff=2500),                       # sopraanosaksofoni
    65: _t(pwm=.08, pwm_rate=.6, vibrato=10, cutoff=2000),                       # alttosaksofoni
    66: _t(pwm=.08, pwm_rate=.6, vibrato=10, cutoff=1500),                       # tenorisaksofoni
    67: _t(pwm=.08, pwm_rate=.6, vibrato=8, cutoff=1000, sub=.3),                # baritonisaksofoni
    68: _t(**REED, cutoff=2200, resonance=.9),                                   # oboe
    69: _t(**REED, cutoff=1500, resonance=.8),                                   # englannintorvi
    70: _t(cutoff=900, sub=.3),                                                  # fagotti
    71: _t(wave="square", cutoff=1800, vibrato=0),                               # klarinetti: parittomat
    # huilut
    72: _t(vibrato=10, attack=.02),                                              # piccolo
    74: _t(vibrato=4),                                                           # nokkahuilu
    75: _t(attack=.06, vibrato=10),                                              # panhuilu
    76: _t(wave="sine", vibrato=6),                                              # pullo
    77: _t(vibrato=18),                                                          # shakuhachi
    78: _t(wave="sine", vibrato=16),                                             # vihellys
    79: _t(wave="sine", vibrato=8),                                              # okariina
    # leadit
    81: _t(wave="saw", pwm=0, sync=1.8, sync_env=1.5, sync_decay=.3, detune=6),  # saha-lead (sync)
    82: _t(vibrato=20, pwm=0),                                                   # calliope
    83: _t(wave="pulse12", filter_env=3, filter_decay=.05),                      # chiff
    84: _t(wave="saw", pwm=0, drive=.6),                                         # charang
    85: _t(wave="table", table="a", table2="e", morph=.3, pwm=0, vibrato=14,    # voice-lead
           vibrato_delay=.15, vibrato_var=.5, cutoff=6000, resonance=.707, filter_env=0,
           volume=1.25),
    86: _t(wave="saw", pwm=0, ring=1.5, ring_mix=.5),                            # kvintit
    87: _t(wave="saw", pwm=0, sub=.6, drive=.4),                                 # basso + lead
    # padit
    88: _t(wave="triangle", ring=3, ring_mix=.2),                                # new age
    89: _t(cutoff=800, detune=16),                                               # lämmin
    90: _t(wave="pulse25", pwm=.25, pwm_rate=.5, detune=10, filter_env=1,        # polysynth
          filter_decay=.5),
    91: _t(wave="pulse25", pwm=.3, pwm_rate=.3, cutoff=1000),                    # kuoropad
    92: _t(cutoff=1500, attack=.4),                                              # jousella
    93: _t(wave="pulse25", ring=2.5, ring_mix=.5),                               # metallinen
    94: _t(wave="triangle", detune=20, ring=4, ring_mix=.15),                    # halo
    95: _t(cutoff=400, resonance=3, filter_env=4, filter_decay=2.5),             # pyyhkäisy
    # efektit
    96: _t(wave="sine", ring=5.5, ring_mix=.4, decay=1.0, sustain=0),            # sade
    97: _t(wave="saw", detune=20, attack=.4, filter="low", cutoff=1000),         # elokuva
    98: _t(wave="fm", fm_ratio=3.5, fm_index=1.3, fm_env=1.3, fm_decay=1, decay=1.5, sustain=.1,  # kristalli
           **_soft(6000)),
    99: _t(wave="pulse25", pwm=.3, pwm_rate=.4, detune=12),                      # ilmakehä
    100: _t(wave="saw", sync=2, filter="low", cutoff=5000),                      # kirkkaus
    101: _t(ring=1.33, attack=.5),                                               # peikot
    102: _t(wave="triangle", tremolo=.5, tremolo_rate=3),                        # kaiut
    103: _t(wave="pulse25", sync=3, sync_env=2, sync_decay=1.0),                 # sci-fi
    # kansansoittimet
    104: _t(wave="pulse12", filter="low", cutoff=2500, resonance=4, filter_env=1.5,   # sitar
           filter_decay=.3, detune=8),
    105: _t(wave="pulse12", decay=.25, sustain=0),                               # banjo
    106: _t(wave="pulse12", decay=.2, sustain=0, filter="low", cutoff=2000, resonance=2),  # shamisen
    107: _t(decay=.6, sustain=0),                                                # koto
    108: _t(wave="sine", ring=3, ring_mix=.25, decay=.4, sustain=0),             # kalimba
    109: _t(wave="pulse12", decay=.1, sustain=.9, detune=10, sub=.3),            # säkkipilli
    110: _t(**BOWED, wave="saw", attack=.05, decay=.2, sustain=.7, vibrato=16,   # fiddle (jousi)
            filter="low", cutoff=2500, detune=6, vibrato_delay=.45, vibrato_tone=.7, scoop=15,
            drift=3, spread=.15),
    111: _t(wave="pulse12", decay=.2, sustain=.7, vibrato=14, filter="low", cutoff=3000),       # shanai
    # lyömäsoittimet
    112: _t(wave="fm", fm_ratio=5.4, fm_index=1, fm_env=1.3, fm_decay=.4, decay=.6,  # kulkuset
            **_soft(7000)),
    113: _t(ring=2.5, ring_mix=.4, decay=.3),                                    # agogo
    114: _t(ring=2.9, ring_mix=.3, decay=.5),                                    # peltirummut
    115: _t(wave="pulse12", decay=.05, filter="band", cutoff=1500, resonance=2),  # puupalikka
    116: _t(decay=.6, sub=.6, drive=.3, filter="low", cutoff=300),               # taiko
    117: _t(decay=.4, sub=.3, filter="low", cutoff=800, filter_env=2, filter_decay=.1),  # melodinen tomi
    118: _t(wave="sine", decay=.3, sub=.5, drive=.5),                            # syntikkarumpu
    119: _t(wave="noise", attack=1.0, decay=.05, sustain=0, release=.05,         # takaperoinen symbaali
           filter="high", cutoff=3000),
    # ääniefektit
    122: _t(attack=1.0, decay=1.0, sustain=.6, release=1.0),                    # meren kohina
    123: _t(wave="sine", vibrato=200, vibrato_rate=12, decay=.2, sustain=.5),    # lintu
    124: _t(wave="square", ring=1.25, sustain=1, decay=0),                       # puhelin
    125: _t(sustain=1, decay=0, tremolo=.8, tremolo_rate=12),                    # helikopteri
}

# SID + FM -hybridit: runko SID-aallolla, isku tai liike FM:llä (modulaattori siirtää aallon vaihetta).
# Kokonaislukusuhteet pitävät sävelen harmonisena; FM on lyhyt verho tai voimakkuuden mukana kasvava.
HAMMER = _t(fm_ratio=1, fm_env=1.2, fm_decay=.08)                  # vasaran isku
PLUCK_FM = _t(fm_ratio=2, fm_env=1.2, fm_decay=.05)                 # näppäyksen napsu
BASS_FM = _t(fm_ratio=1, fm_env=3, fm_decay=.05)                    # tukeva napsu
BRASS_FM = _t(fm_vel=.8, fm_env=-.5, fm_decay=.15)                  # aukeaa iskussa, kova nuotti räikkää
# Vain soittimet, joissa FM kuuluu (isku kirkastuu yli 5 %); ruoko, saksofonit, useimmat leadit, padit ja
# resonoivat SID-bassot jätetty pois: niiden suodatin karsii FM:n yläsävelet.
GM_HYBRID = {
    0: HAMMER,                                                      # flyygeli
    7: dict(PLUCK_FM, fm_env=2, fm_decay=.04),                      # clavinet
    26: PLUCK_FM,                                                   # jazz
    25: dict(PLUCK_FM, fm_ratio=3),                                 # teräskielinen
    28: dict(PLUCK_FM, fm_decay=.03),                               # vaimennettu
    35: BASS_FM,                                                    # nauhaton
    **{p: dict(BASS_FM, fm_ratio=3, fm_env=3, fm_decay=.03) for p in (36, 37)},   # slap
    **{p: BRASS_FM for p in (56, 57, 60)},                          # trumpetti, pasuuna, käyrätorvi
    84: _t(fm_vel=1.5, fm_feedback=.15, fm_env=1.5, fm_decay=.1),   # charang
}
for _p, _kw in GM_HYBRID.items():
    GM_PROGRAM[_p] = {**GM_PROGRAM.get(_p, {}), **_kw}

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


def default_instrument(program, ch, drums=None, sid_piano=False):
    """drums: onko kanava rumpukanava (None = GM: vain kanava 10). sid_piano: flyygelin (0) SID-pohja."""
    if ch == DRUM_CH if drums is None else drums:
        return {"wave": "drums", "attack": 0, "decay": 0, "sustain": 0, "release": 0,
                "volume": 1.0, "pan": 0.0, "transpose": 0, "vibrato": 0, "vibrato_rate": 5.5,
                "pwm": 0, "pwm_rate": 0, **dict(zip(TONE_KEYS, NO_FILTER)), **SID_DEFAULT,
                "kit": PROGRAM_KIT.get(program, "standard"), **EXTRA_DEFAULT,
                "reverb": .25, **FM_DEFAULT, **BOW_DEFAULT, **WT_DEFAULT, **PPG_DEFAULT, **MODAL_DEFAULT}
    w, a, d, s, r, vol, vib = GM_FAMILY[(program or 0) // 8]
    lead = (program or 0) // 8 == 10
    return {"wave": w, "attack": a, "decay": d, "sustain": s, "release": r, "volume": vol,
            "pan": 0.0, "transpose": 0, "vibrato": vib, "vibrato_rate": 5.5,
            "pwm": .15 if lead else 0, "pwm_rate": .8 if lead else 0,
            **dict(zip(TONE_KEYS, GM_TONE[(program or 0) // 8])),
            **SID_DEFAULT, "drive": .35 if (program or 0) // 8 == 4 else 0,   # basso: saturaatio
            "kit": "standard", **EXTRA_DEFAULT, "reverb": FAMILY_REVERB.get((program or 0) // 8, .5),
            **FM_DEFAULT, **BOW_DEFAULT, **WT_DEFAULT, **PPG_DEFAULT, **MODAL_DEFAULT,
            **(GM_PROGRAM.get(program or 0, {}) if program or sid_piano else PIANO)}


# ---- SMF-lukija -------------------------------------------------------------
def gs_event(body):
    """Rolandin GS-SysEx (ilman F0:aa): ('gs_drums', kanava, päällä), ('gs_reset',) tai None.
    Tarkistussummaa ei vaadita: vanhoissa tiedostoissa se on usein väärin."""
    if len(body) < 8 or body[0] != 0x41 or body[2:5] != b"\x42\x12\x40":
        return None                                     # 41 laite 42 12 40 osoite osoite arvo ...
    hi, lo, value = body[5], body[6], body[7]
    if (hi, lo) == (0x00, 0x7F):
        return ("gs_reset",)
    if hi & 0xF0 == 0x10 and lo == 0x15 and value <= 2:   # USE FOR RHYTHM PART: 0 pois, 1–2 rummut
        block = hi & 0x0F                               # lohko 0 = kanava 10, 1–9 = 1–9, A–F = 11–16
        return ("gs_drums", DRUM_CH if block == 0 else block - 1 if block < 10 else block, value > 0)
    return None


def drum_channels(timed):
    """(rumpukanavat, muut tapahtumat): kanavan tila sen ensimmäisen nuotin hetkellä, muuten lopussa."""
    now, fixed, out = {DRUM_CH}, {}, []
    for ms, ev in timed:
        if ev[0] == "gs_reset":
            now = {DRUM_CH}
        elif ev[0] == "gs_drums":
            (now.add if ev[2] else now.discard)(ev[1])
        else:
            if ev[0] == 0x90:
                fixed.setdefault(ev[1], ev[1] in now)
            out.append((ms, ev))
    return {ch for ch in range(16) if fixed.get(ch, ch in now)}, out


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
    """Palauttaa [(tick, järjestys, tapahtuma)], tapahtuma = ('tempo', us), gs_event tai
    (tyyppi, kanava, a, b)."""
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
            gs = gs_event(data[i:i + ln]) if b == 0xF0 else None
            if gs:
                out.append((tick, seq, gs))
                seq += 1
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
    """Kappaleen asetustiedosto: KAPPALE.mid.cfg, tai vanhalla nimellä jos vain se on."""
    path, old = mid_path + CFG_SUFFIX, mid_path + OLD_CFG_SUFFIX
    if os.path.isfile(path) or not os.path.isfile(old):
        return path
    print("mid2c: varoitus: %s on vanha nimi, uusi on %s" % (old, os.path.basename(path)), file=sys.stderr)
    return old


def parse_value(path, sec, key, raw):
    if key == "wave":
        if raw not in WAVES:
            raise MidiError("%s: [%s] tuntematon wave = %s (on: %s)" % (path, sec, raw, ", ".join(WAVES)))
        return raw
    if key == "kit":
        if raw not in KITS:
            raise MidiError("%s: [%s] tuntematon kit = %s (on: %s)" % (path, sec, raw, ", ".join(KITS)))
        return raw
    if key == "bank":
        names = banks()
        if raw not in names:
            raise MidiError("%s: [%s] tuntematon bank = %s (on: %s)" % (path, sec, raw, ", ".join(names) or "-"))
        return raw
    if key == "mod_shape":
        if raw not in MOD_SHAPES:
            raise MidiError("%s: [%s] tuntematon mod_shape = %s (on: %s)" % (path, sec, raw, ", ".join(MOD_SHAPES)))
        return raw
    if key == "material":
        if raw not in MATERIALS:
            raise MidiError("%s: [%s] tuntematon material = %s (on: %s)" % (path, sec, raw, ", ".join(MATERIALS)))
        return raw
    if key in ("table", "table2"):
        names = TABLES + (list(SERIES) if key == "table" else ["none"])
        if raw not in names:
            raise MidiError("%s: [%s] tuntematon %s = %s (on: %s)" % (path, sec, key, raw, ", ".join(names)))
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
    if key in SWITCH_KEYS and v not in (0, 1):
        raise MidiError("%s: [%s] %s = %s: 0 tai 1" % (path, sec, key, raw))
    if key == "frame_rate" and 0 < v < MIN_FRAME_RATE:
        raise MidiError("%s: [%s] frame_rate = %s: 0 (ei) tai %d–400" % (path, sec, raw, MIN_FRAME_RATE))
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


def banks():
    """Saatavilla olevat äänipankit (tools/banks/NIMI.cfg)."""
    if not os.path.isdir(BANK_DIR):
        return []
    return sorted(f[:-4] for f in os.listdir(BANK_DIR) if f.endswith(".cfg"))


_BANKS = {}


def read_bank(name):
    """Äänipankin osiot {"DEFAULT" | (None, program) | (10, None): {avain: arvo}}: [DEFAULT], [program P] ja
    [10] (vain kit: rumpusetti, jos kappale ei valitse omaansa)."""
    if name not in _BANKS:
        path = os.path.join(BANK_DIR, name + ".cfg")
        _, sections = read_settings(path, bank=True)
        _BANKS[name] = sections
    return _BANKS[name]


def read_settings(path, bank=False):
    """Lukee asetustiedoston: (kappaleen asetukset, {osio: {avain: arvo}})."""
    song = dict(SONG_DEFAULT)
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
        if bank and not (sec == "DEFAULT" or (section_key(sec) and section_key(sec)[0] is None)
                         or section_key(sec) == (DRUM_CH + 1, None)):
            raise MidiError("%s: pankissa vain [DEFAULT], [program P] ja [10], ei [%s]" % (path, sec))
        if bank and section_key(sec) == (DRUM_CH + 1, None) and set(cp[sec]) - {"kit"}:
            raise MidiError("%s: pankin [10]-osiossa vain kit" % path)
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
            if bank and key == "bank":
                raise MidiError("%s: [%s] pankki ei voi valita pankkia" % (path, sec))
            if key == "bank" and sec not in ("song", "DEFAULT") and section_key(sec)[1] is not None:
                raise MidiError("%s: [%s] bank valitaan [song]-, [DEFAULT]- tai [N]-osiossa" % (path, sec))
            if key not in allowed:
                raise MidiError("%s: [%s] tuntematon asetus %s" % (path, sec, key))
        values = {key: parse_value(path, sec, key, raw) for key, raw in cp[sec].items()}
        if sec == "song":
            song.update(values)
        else:
            sections[sec if sec == "DEFAULT" else section_key(sec)] = values
    if song["frame_events"] and not song["frame_rate"]:
        raise MidiError("%s: [song] frame_events tarvitsee ruututilan (frame_rate)" % path)
    return song, sections


def make_instrument(ch, program, sections, bank=None, drums=None):
    """Kanavan ch (0–15) soitin soittimella program (0–127 tai None): GM-oletus, äänipankki
    (kanavan oma bank tai kappaleen) ja asetukset. drums: onko rumpukanava (None = GM)."""
    drums = ch == DRUM_CH if drums is None else drums
    p = (program or 0) + 1
    bank = sections.get((ch + 1, None), {}).get("bank") or (
        None if drums else sections.get("DEFAULT", {}).get("bank")) or bank
    order = ([] if drums else ["DEFAULT", (None, p)]) + [(ch + 1, None), (ch + 1, p)]
    own_wave = (bank and (None, p) in read_bank(bank)) or any("wave" in sections.get(s, {}) for s in order)
    inst = default_instrument(program, ch, drums, sid_piano=own_wave)
    plucked = inst["wave"] in ("string", "modal")
    noise = inst["noise"]
    if plucked:
        inst["noise"] = None                                # näppäyksen kohina: vain kielelle ja kappaleelle
    if not drums:
        if bank:                                            # pankin [DEFAULT] vain sen omille soittimille
            b = read_bank(bank)
            if (None, p) in b:
                inst.update(b.get("DEFAULT", {}))
                inst.update(b[(None, p)])
    elif inst["kit"] == "standard":                         # kappale ei valitse settiä soittimella: pankin setti
        if bank:
            inst.update(read_bank(bank).get((DRUM_CH + 1, None), {}))
    for sec in order:
        inst.update(sections.get(sec, {}))
    inst.pop("bank", None)
    if inst["noise"] is None:
        inst["noise"] = noise if inst["wave"] in ("string", "modal") else 0
    return inst


def convert(path):
    div, events = parse_midi(path)
    drum_chs, timed = drum_channels(ticks_to_ms(div, events))
    programs = {}
    for _, ev in timed:
        if ev[0] == 0xC0 and ev[1] not in programs:
            programs[ev[1]] = ev[2]
    settings, sections = read_settings(cfg_path(path))
    insts = [make_instrument(ch, programs.get(ch), sections, settings["bank"], ch in drum_chs) for ch in range(16)]
    prog, prog_index, current = [], {}, dict(programs)     # soitinvaihtojen soittimet, samat kerran
    out = []
    order = {0x80: 0, 0xB0: 1, 0xE0: 2, 0xC0: 3, 0x90: 4}  # samalla hetkellä: pois ennen päälle
    frame_ms = 1000.0 / settings["frame_rate"] if settings["frame_rate"] and settings["frame_events"] else 0
    framed, note_on_at = {}, {}                             # (kanava, soitin) -> mukana; (kanava, nuotti) -> alku
    for raw_ms, (kind, ch, a, b) in timed:
        ms = raw_ms
        if frame_ms:                                        # frame_events: seuraavaan ruutuun
            key = (ch, current.get(ch))
            if key not in framed:
                framed[key] = make_instrument(ch, current.get(ch), sections, settings["bank"], ch in drum_chs)["frame"]
            if framed[key]:
                ms = math.ceil(raw_ms / frame_ms - 1e-9) * frame_ms
                if kind == 0x90:
                    note_on_at[(ch, a)] = ms
                elif kind == 0x80 and ms <= note_on_at.get((ch, a), -1):
                    ms = note_on_at[(ch, a)] + frame_ms     # lyhyt nuotti: ei jää jumiin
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
            c = c_inst(make_instrument(ch, a, sections, settings["bank"], ch in drum_chs))
            if c not in prog_index:
                if len(prog) >= MAX_PROG:
                    raise MidiError("%s: yli %d eri soitinta soitinvaihdoissa" % (path, MAX_PROG))
                prog_index[c] = len(prog)
                prog.append(make_instrument(ch, a, sections, settings["bank"], ch in drum_chs))
            out.append((round(ms), order[kind], "MEV_PROGRAM", ch, prog_index[c], 0))
    out.sort(key=lambda e: (e[0], e[1]))
    if not any(e[2] == "MEV_ON" for e in out):
        raise MidiError(path + ": kappaleessa ei ole yhtään nuottia")
    length = max([round(ms) for ms, _ in timed] + [e[0] for e in out])
    name = os.path.basename(path)
    name = name[:-4] if name.lower().endswith(".mid") else os.path.splitext(name)[0]
    return {"name": name, "events": [(e[0], e[2], e[3], e[4], e[5]) for e in out],
            "length": length, "volume": settings["volume"], "bass": settings["bass"], "insts": insts,
            "prog": prog, **{k: settings[k] for k in ("reverb", "room", "damping", "frame_rate")}}


def c_ident(name):
    return "song_" + re.sub(r"[^0-9A-Za-z_]", "_", name).lower()


def c_inst(i):
    wave, pw = WAVES[i["wave"]]
    return ("{%s, %.3ff, %.4ff, %.4ff, %.3ff, %.4ff, %.3ff, %.3ff, %.2ff, %.1ff, %d, %.3ff, %.2ff, "
            "%s, %.1ff, %.3ff, %.3ff, %.3ff, %.4ff, %.3ff, %.2ff, "
            "%.3ff, %.3ff, %.3ff, %.3ff, %.3ff, %.4ff, %.2ff, %.4ff, %s, %.3ff, %.2ff, %.3ff, %.3ff, %d, "
            "%.4ff, %.3ff, %.3ff, %.4ff, %.3ff, %.3ff, %.3ff, %.3ff, %.3ff, %.3ff, %.3ff, %.2ff, %.3ff, %.2ff, %.3ff, "
            "%d, %d, %.3ff, %.3ff, %.3ff, %d, %.3ff, %d, %.3ff, %.3ff, %d, %.2ff, %.3ff, %.3ff, "
            "%d, %.3ff, %.3ff, %.3ff, %.2ff, %.3ff, %.3ff, %.3ff, %.3ff, %.3ff, %.2ff, %.3ff}") % (
        WAVE_C[wave], pw, i["attack"], i["decay"], i["sustain"], i["release"], i["volume"],
        i["pan"], i["vibrato_rate"], i["vibrato"], i["transpose"], i["pwm"], i["pwm_rate"],
        FILTER_C[FILTERS.index(i["filter"])], i["cutoff"], i["resonance"], i["filter_key"],
        i["filter_env"], i["filter_decay"], i["filter_vel"], i["detune"],
        *(i[k] for k in SID_KEYS), KIT_C[KITS.index(i["kit"])], *(i[k] for k in EXTRA_KEYS),
        0 if i.get("frame", 1) else 1,                     # MusicInstrument.frame_off
        *(i[k] for k in FM_KEYS), *(i[k] for k in BOW_KEYS),
        *tables(i), *(i[k] for k in WT_KEYS),
        1 if i["table"] in SERIES else int(i["sweep"]), i["mod_rate"], MOD_SHAPES.index(i["mod_shape"]),
        i["morph_lfo"], i["filter_lfo"], i["unison"], i["unison_detune"], i["unison_width"], i["noise"],
        MATERIALS.index(i["material"]), *(i[k] for k in MODAL_KEYS), i["fm_hz"], i["decay_key"])


def tables(i):
    """(table, table2): sarjan nimi antaa sarjan päät (ja sweep = 1, ks. c_inst)."""
    if i["table"] in SERIES:
        a, b = SERIES[i["table"]]
        return TABLES.index(a), TABLES.index(b)
    return TABLES.index(i["table"]), TABLES.index(i["table2"] if i["table2"] != "none" else i["table"])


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
            o.write("    }, %.2ff, %s, %d, %.3ff, %.3ff, %.3ff, %.1ff},\n" % (
                s.get("bass", 0.0), "SONG_PROG_%d" % n if s.get("prog") else "0", len(s.get("prog", [])),
                s.get("reverb", 0.0), s.get("room", SONG_DEFAULT["room"]), s.get("damping", SONG_DEFAULT["damping"]),
                s.get("frame_rate", 0)))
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
