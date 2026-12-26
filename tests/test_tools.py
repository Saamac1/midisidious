"""
midisidious: muunnostyökalujen testit (make test tai python3 -m unittest discover -s tests).
Ajetaan projektin juuresta. Vain Pythonin vakiokirjasto.
"""
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
os.chdir(ROOT)

import lz               # noqa: E402
import mid2c            # noqa: E402


def write_tmp(text, suffix):
    f = tempfile.NamedTemporaryFile("w", suffix=suffix, delete=False, encoding="utf-8")
    f.write(text)
    f.close()
    return f.name



def vlq(n):
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.insert(0, 0x80 | (n & 0x7F))
        n >>= 7
    return bytes(out)


def track(events):
    """events: [(delta, bytes)] -> MTrk-lohko (loppumerkki lisätään)."""
    body = b"".join(vlq(d) + e for d, e in events) + b"\x00\xff\x2f\x00"
    return b"MTrk" + len(body).to_bytes(4, "big") + body


def midi(tracks, fmt=1, div=480):
    head = b"MThd" + (6).to_bytes(4, "big") + fmt.to_bytes(2, "big") + len(tracks).to_bytes(2, "big") + div.to_bytes(2, "big")
    return head + b"".join(track(t) for t in tracks)


def write_mid(data, cfg=None):
    f = tempfile.NamedTemporaryFile("wb", suffix=".mid", delete=False)
    f.write(data)
    f.close()
    if cfg is not None:
        with open(mid2c.cfg_path(f.name), "w", encoding="utf-8") as c:
            c.write(cfg)
    return f.name


MODAL_OFF = "0, 0.300f, 0.600f, 0.000f, 0.00f, 0.500f, 0.500f, 0.000f, 0.000f, 0.000f, 0.00f, 0.000f"   # modaaliavaimet, fm_hz ja decay_key (oletus)
WT_OFF = "0, 0, 0.000f, 0.000f, 0.500f, 0, 0.000f, 0, 0.000f, 0.000f, 1, 0.00f, 0.000f, 0.000f, " + MODAL_OFF                                 # c_inst: wavetable-avaimet (oletus)
BOW_OFF = "0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.00f, 0.050f, 0.00f, 0.000f, " + WT_OFF   # jouset pois
FM_OFF = "1.0000f, 0.000f, 0.000f, 0.5000f, 0.000f, 0.000f, " + BOW_OFF   # FM pois ja jousiavaimet pois
PIANO_FM = "1.0000f, 0.000f, 1.200f, 0.0800f, 0.000f, 0.000f, " + BOW_OFF  # oletuspiano: FM-vasaraisku
TEMPO_120 = b"\xff\x51\x03\x07\xa1\x20"            # 500 000 us / neljännes
TEMPO_60 = b"\xff\x51\x03\x0f\x42\x40"             # 1 000 000 us


class Mid2cTest(unittest.TestCase):
    def tearDown(self):
        for p in getattr(self, "paths", []):
            for q in (p, mid2c.cfg_path(p)):
                if os.path.exists(q):
                    os.remove(q)

    def convert(self, data, cfg=None):
        p = write_mid(data, cfg)
        self.paths = getattr(self, "paths", []) + [p]
        return mid2c.convert(p)

    def test_notes_and_tempo_map(self):
        # neljännes 120 bpm = 500 ms, sitten tempo 60 bpm: neljännes = 1000 ms
        song = self.convert(midi([
            [(0, TEMPO_120), (480, TEMPO_60)],
            [(0, b"\x90\x3c\x64"), (480, b"\x80\x3c\x40"), (0, b"\x90\x3e\x50"), (480, b"\x90\x3e\x00")],
        ]))
        self.assertEqual(song["events"], [
            (0, "MEV_ON", 0, 60, 100), (500, "MEV_OFF", 0, 60, 64),
            (500, "MEV_ON", 0, 62, 80), (1500, "MEV_OFF", 0, 62, 0)])
        self.assertEqual(song["length"], 1500)

    def test_running_status_cc_bend_and_skips(self):
        song = self.convert(midi([[
            (0, b"\xf0\x03\x7e\x7f\xf7"),                  # SysEx ohitetaan
            (0, b"\xff\x03\x04Nimi"),                       # raidan nimi ohitetaan
            (0, b"\xb1\x07\x50"), (0, b"\x0a\x20"),          # CC7, juokseva tila: CC10
            (0, b"\xb1\x01\x40"),                          # modulaatio ohitetaan
            (0, b"\xe1\x00\x50"),
            (0, b"\x91\x40\x64"), (10, b"\x40\x00"),         # juokseva tila: nuotti pois
        ]], fmt=0))
        kinds = [(e[1], e[3]) for e in song["events"]]
        self.assertEqual(kinds, [("MEV_CC", 7), ("MEV_CC", 10), ("MEV_BEND", 0), ("MEV_ON", 64), ("MEV_OFF", 64)])

    def test_off_before_on_at_same_time(self):
        song = self.convert(midi([
            [(0, b"\x90\x3c\x64"), (100, b"\x90\x3c\x64")],
            [(100, b"\x80\x3c\x00")],
        ]))
        at100 = [e[1] for e in song["events"] if e[0] > 0]
        self.assertEqual(at100, ["MEV_OFF", "MEV_ON"])

    def test_default_instruments_from_program(self):
        song = self.convert(midi([[(0, b"\xc0\x21"), (0, b"\xc2\x30"), (0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]))
        self.assertEqual(song["insts"][0]["wave"], "string")         # 33 = sormibasso: kieli
        bass = mid2c.make_instrument(0, 33, {}, "chiptune")          # chiptune-pankissa entinen SID-basso
        self.assertEqual((bass["wave"], bass["filter"]), ("pulse25", "low"))
        self.assertGreater(bass["sub"], 0)
        self.assertGreater(bass["drive"], 0)
        self.assertEqual(song["insts"][2]["wave"], "saw")           # 48 = jouset
        self.assertEqual(song["insts"][9]["wave"], "drums")         # kanava 10
        self.assertEqual(song["insts"][1]["wave"], "string")        # ei soitinvaihtoa: flyygeli (kieli)
        self.assertEqual(song["insts"][1], mid2c.default_instrument(0, 1))
        self.assertGreater(song["insts"][1]["decay_key"], 0)
        # aalto asetuksista: pohjana SID-flyygeli (vasaraverho), joten vanhat asetukset soivat ennallaan
        sid = mid2c.make_instrument(0, 0, {(1, None): {"wave": "saw"}})
        self.assertEqual(sid, mid2c.default_instrument(0, 0, sid_piano=True))
        self.assertEqual((sid["wave"], sid["cutoff"], sid["fm_env"], sid["unison"]), ("saw", 1200, 1.2, 1))
        # popjazz-pankin flyygeli on sama soitin
        pop, gm = mid2c.make_instrument(0, 0, {}, "popjazz"), mid2c.default_instrument(0, 0)
        self.assertEqual([k for k in mid2c.PIANO if pop[k] != gm[k]], [])
        for p in (25, 36, 56):                                        # SID + FM -hybridit: runko SID-aallolla
            i = mid2c.default_instrument(p, 0)
            self.assertNotEqual(i["wave"], "fm")
            self.assertTrue(i["fm_env"] != 0 or i["fm_vel"] > 0)
        for p in (1, 33, 68, 89):                                     # ei FM:ää, jossa se ei kuulu
            i = mid2c.default_instrument(p, 0)
            self.assertEqual((i["fm_index"], i["fm_env"], i["fm_vel"]), (0, 0, 0))
        self.assertEqual(mid2c.default_instrument(4, 0)["wave"], "fm")         # puhdas FM säilyy
        for p in (56, 57, 58, 60):                                    # orkesterivaski: saha, loiva resonanssi
            i = mid2c.default_instrument(p, 0)
            self.assertEqual(i["wave"], "saw")
            self.assertLessEqual(i["resonance"], 1)
            self.assertGreater(i["filter_expr"], 0)
        self.assertEqual(mid2c.default_instrument(59, 0)["wave"], "pulse25")   # sordino
        for p in (68, 69):                                            # oboe, englannintorvi: ei kapeaa surinaa
            i = mid2c.default_instrument(p, 0)
            self.assertEqual(i["wave"], "pulse25")
            self.assertLessEqual(i["resonance"], 1)
            self.assertGreater(i["filter_expr"], 0)
        lead = self.convert(midi([[(0, b"\xc0\x50"), (0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]))
        self.assertEqual(lead["insts"][0]["wave"], "square")        # 80 = lead …
        self.assertGreater(lead["insts"][0]["pwm"], 0)              # … pulssinleveys vaihtelee
        strings = song["insts"][2]                                   # jouset: alipäästö ja detune
        self.assertEqual(strings["filter"], "low")
        self.assertGreater(strings["detune"], 0)
        self.assertEqual(mid2c.default_instrument(32, 0)["filter"], "none")   # jazzbasso: ei suodatinta
        self.assertEqual(song["insts"][9]["filter"], "none")        # rummut: ei suodatinta

    def test_cfg(self):
        cfg = ("[DEFAULT]\nrelease = 0.5\n[song]\nvolume = 0.7\n"
               "[1]\nwave = pulse12\ntranspose = -12\npan = -0.5  # vasemmalle\npwm = 0.2\npwm_rate = 1.5\n")
        song = self.convert(midi([[(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]), cfg)
        i = song["insts"][0]
        self.assertEqual((i["wave"], i["transpose"], i["pan"], i["release"]), ("pulse12", -12, -0.5, 0.5))
        self.assertEqual((i["pwm"], i["pwm_rate"]), (0.2, 1.5))
        self.assertEqual(song["insts"][3]["release"], 0.5)          # DEFAULT kaikille …
        self.assertEqual(song["insts"][9]["wave"], "drums")         # … paitsi rummuille
        self.assertNotEqual(song["insts"][9]["release"], 0.5)
        self.assertEqual(song["volume"], 0.7)

    def test_cfg_filter_and_detune(self):
        cfg = ("[DEFAULT]\nfilter = none\n[1]\nfilter = band\ncutoff = 800\nresonance = 4\n"
               "filter_key = 1\nfilter_env = -2\nfilter_decay = 0.5\nfilter_vel = 2\ndetune = 15\n")
        song = self.convert(midi([[(0, b"\xc1\x30"), (0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]), cfg)
        i = song["insts"][0]
        self.assertEqual([i[k] for k in mid2c.TONE_KEYS], ["band", 800, 4, 1, -2, .5, 2, 15])
        self.assertEqual(song["insts"][1]["filter"], "none")        # DEFAULT ohittaa GM-oletuksen
        self.assertIn("MUS_FILTER_BAND, 800.0f, 4.000f, 1.000f, -2.000f, 0.5000f, 2.000f, 15.00f, ",
                      mid2c.c_inst(i))

    def test_cfg_sid_and_bass(self):
        cfg = ("[song]\nbass = 6\n[1]\nwave = saw\nsub = 0.5\ndrive = 0.4\nring = 1.5\nsync = 2\nsync_env = 2\n"
               "sync_decay = 0.2\narp = 20\nglide = 0.08\n")
        song = self.convert(midi([[(0, b"\xc1\x24"), (0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]), cfg)
        i = song["insts"][0]
        self.assertEqual([i[k] for k in mid2c.SID_KEYS], [.5, .4, 1.5, 2, 2, .2, 20, .08])
        self.assertEqual(song["bass"], 6)
        self.assertEqual(song["volume"], 1.0)
        self.assertEqual(song["insts"][1]["drive"], .3)             # 36 = slap: saturaatio oletuksena
        self.assertEqual(song["insts"][2]["drive"], 0)
        self.assertIn("0.500f, 0.400f, 1.500f, 2.000f, 2.000f, 0.2000f, 20.00f, 0.0800f, MUS_KIT_STANDARD, "
                      "0.000f, 5.00f, 1.000f, 0.500f, 0, %s}" % PIANO_FM, mid2c.c_inst(i))
        out = write_tmp("", ".c")
        self.paths.append(out)
        mid2c.write_c([song], out)
        with open(out, encoding="utf-8") as f:
            self.assertIn("}, 6.00f, 0, 0, 0.000f, 0.700f, 0.500f, 0.0f},", f.read())   # bass, ei vaihtoja, ei kaikua

    def test_program_changes(self):
        # kanava 1: harppu (46) -> urut (19) -> harppu; kanava 2: pizzicato (45) ja jouset (48)
        data = midi([[(0, b"\xc0\x2e"), (0, b"\xc1\x2d"), (0, b"\x90\x3c\x64"), (0, b"\x91\x40\x64"),
                      (10, b"\x80\x3c\x00"), (0, b"\xc0\x13"), (0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00"),
                      (0, b"\xc0\x2e"), (0, b"\xc0\x2e"), (0, b"\x81\x40\x00"), (0, b"\xc1\x30"),
                      (0, b"\x91\x40\x64"), (10, b"\x81\x40\x00")]])
        cfg = "[program 20]\nvolume = 0.3\n[1 program 20]\npan = -0.5\n[2]\npan = 0.5\n"
        song = self.convert(data, cfg)
        insts, prog = song["insts"], song["prog"]
        self.assertEqual(insts[0]["wave"], "string")                 # harppu: kieli
        self.assertEqual(insts[1]["sustain"], 0)                     # pizzicato
        self.assertEqual(insts[1]["pan"], .5)
        progs = [(e[2], e[3]) for e in song["events"] if e[1] == "MEV_PROGRAM"]
        self.assertEqual(len(progs), 3)                              # sama soitin uudestaan ei ole vaihto
        organ, harp, strings = (prog[i] for _, i in progs)
        self.assertEqual((organ["wave"], organ["volume"], organ["pan"]), ("table", .3, -.5))   # kirkkourut: wavetable
        self.assertEqual(harp, insts[0])
        self.assertEqual((strings["wave"], strings["sustain"], strings["pan"]), ("saw", .7, .5))
        self.assertEqual(len(prog), 3)
        on_after = [i for i, e in enumerate(song["events"]) if e[0] == 10 and e[1] == "MEV_ON"][0]
        prog_at = [i for i, e in enumerate(song["events"]) if e[0] == 10 and e[1] == "MEV_PROGRAM"][0]
        self.assertLess(prog_at, on_after)                            # vaihto ennen samanaikaista nuottia
        out = write_tmp("", ".c")
        self.paths.append(out)
        mid2c.write_c([song], out)
        with open(out, encoding="utf-8") as f:
            text = f.read()
        self.assertIn("static const MusicInstrument SONG_PROG_0[3] = {", text)
        self.assertIn(", SONG_PROG_0, 3, 0.000f, 0.700f, 0.500f, 0.0f},", text)

    def test_drum_kits(self):
        orch = self.convert(midi([[(0, b"\xc9\x30"), (0, b"\x99\x2b\x64"), (10, b"\x89\x2b\x00")]]))
        self.assertEqual(orch["insts"][9]["kit"], "orchestra")
        self.assertIn("MUS_KIT_ORCHESTRA, ", mid2c.c_inst(orch["insts"][9]))
        std = self.convert(midi([[(0, b"\x99\x24\x64"), (10, b"\x89\x24\x00")]]), "[10]\nkit = orchestra\n")
        self.assertEqual(std["insts"][9]["kit"], "orchestra")
        self.assertEqual(std["insts"][9]["wave"], "drums")
        sw = self.convert(midi([[(0, b"\xc9\x00"), (0, b"\x99\x24\x64"), (10, b"\xc9\x30"),
                                 (0, b"\x99\x2b\x64"), (10, b"\x89\x2b\x00")]]),
                          "[program 49]\nwave = saw\n")                # ei koske rumpukanavaa
        self.assertEqual(sw["insts"][9]["kit"], "standard")
        self.assertEqual([(p["wave"], p["kit"]) for p in sw["prog"]], [("drums", "orchestra")])
        for prog, kit in ((32, "jazz"), (40, "brush"), (48, "orchestra"), (25, "standard"), (None, "standard")):
            self.assertEqual(mid2c.default_instrument(prog, 9)["kit"], kit)
        pop = self.convert(midi([[(0, b"\x99\x24\x64"), (10, b"\x89\x24\x00")]]), "[10]\nkit = pop\n")
        self.assertIn("MUS_KIT_POP, ", mid2c.c_inst(pop["insts"][9]))

    def test_bank_kit(self):
        def kit(prog, bank="popjazz", **sec):
            return mid2c.make_instrument(9, prog, {(10, None): sec} if sec else {}, bank)["kit"]
        for prog, want in ((None, "pop"), (0, "pop"), (32, "jazz"), (40, "brush"), (48, "orchestra")):
            self.assertEqual(kit(prog), want)
        self.assertEqual(kit(None, kit="standard"), "standard")             # kappaleen asetus voittaa
        self.assertEqual(kit(None, None), "standard")
        self.assertEqual(kit(None, "fantasy"), "standard")
        self.assertEqual(mid2c.make_instrument(9, None, {(10, None): {"bank": "popjazz"}})["kit"], "pop")   # [10] bank

    def test_gs_drum_channels(self):
        def gs(block, value, dev=0x10):                              # USE FOR RHYTHM PART; summa saa olla väärä
            return bytes((0xF0, 10, 0x41, dev, 0x42, 0x12, 0x40, 0x10 | block, 0x15, value, 0, 0xF7))
        reset = b"\xf0\x0a\x41\x10\x42\x12\x40\x00\x7f\x00\x41\xf7"

        def drums(*ev):
            song = self.convert(midi([[(0, e) for e in ev]]), "[DEFAULT]\nwave = saw\n[11]\nvolume = 0.5\n")
            return [c + 1 for c in range(16) if song["insts"][c]["wave"] == "drums"], song
        on = b"\x9a\x2a\x64"                                         # kanava 11
        for ev, chans in (((on,), [10]), ((gs(10, 2), on), [10, 11]), ((gs(1, 1), on), [1, 10]),
                          ((gs(9, 1), on), [9, 10]), ((gs(15, 1), on), [10, 16]), ((gs(0, 0), on), []),
                          ((gs(10, 1), gs(10, 0), on), [10]), ((gs(10, 1), reset, on), [10]),
                          ((reset, gs(10, 1), on), [10, 11]), ((gs(10, 1), on, reset), [10, 11]),
                          ((on, gs(10, 1)), [10]), ((gs(10, 3), on), [10])):
            with self.subTest(ev=ev):
                self.assertEqual(drums(*ev)[0], chans)
        song = drums(gs(10, 2), b"\xca\x00", on, b"\xca\x30", on)[1]
        self.assertEqual((song["insts"][10]["volume"], song["insts"][10]["kit"]), (.5, "standard"))
        self.assertEqual([(p["wave"], p["kit"]) for p in song["prog"]], [("drums", "orchestra")])

    def test_gm_bank(self):
        for p in range(128):                                         # jokainen soitin kelpaa C-dataksi
            with self.subTest(program=p):
                i = mid2c.default_instrument(p, 0)
                for k, v in i.items():
                    if k in mid2c.FLOAT_KEYS:
                        lo, hi = mid2c.FLOAT_KEYS[k]
                        self.assertTrue(lo <= v <= hi, (k, v))
                self.assertTrue(set(mid2c.GM_PROGRAM.get(p, {})) <= mid2c.CHANNEL_KEYS)
                mid2c.c_inst(i)
        box, organ, trem = (mid2c.default_instrument(p, 0) for p in (10, 19, 44))
        self.assertGreater(box["ring"], 0)                           # soittorasia: rengasmodulaatio …
        self.assertLess(box["ring_mix"], 1)                          # … perussävel säilyy
        self.assertGreater(organ["sub"], 0)
        self.assertGreater(trem["tremolo"], 0)
        self.assertGreater(mid2c.default_instrument(81, 0)["sync"], 0)   # saha-lead: sync
        self.assertEqual(mid2c.default_instrument(0, 0)["ring_mix"], 1)  # oletus: SID-rengas

    def test_reverb(self):
        data = midi([[(0, b"\xc0\x21"), (0, b"\xc1\x58"), (0, b"\xb0\x5b\x28"), (0, b"\x90\x3c\x64"),
                      (0, b"\x99\x24\x64"), (10, b"\x80\x3c\x00")]])
        song = self.convert(data, "[song]\nreverb = 0.3\nroom = 0.9\n[3]\nreverb = 0.8\n")
        self.assertEqual((song["reverb"], song["room"], song["damping"]), (.3, .9, .5))
        insts = song["insts"]
        self.assertEqual(insts[0]["reverb"], .2)                     # basso kuivempi
        self.assertEqual(insts[1]["reverb"], .75)                    # pad märempi
        self.assertEqual(insts[2]["reverb"], .8)                     # cfg
        self.assertEqual(insts[9]["reverb"], .25)                    # rummut
        self.assertIn((0, "MEV_CC", 0, 91, 40), song["events"])      # CC 91 säilyy
        dry = self.convert(data)
        self.assertEqual(dry["reverb"], 0)                           # oletus: ei kaikua

    def test_frame_mode(self):
        # 1 tikki = 1 ms: kanava 1 ja 2 ruututilassa (20 ms), kanava 3 jättäytyy pois
        data = midi([[(0, TEMPO_60), (7, b"\x90\x3c\x64"), (0, b"\x92\x40\x64"), (5, b"\x80\x3c\x00"),
                      (13, b"\x91\x3e\x64"), (35, b"\x81\x3e\x00"), (10, b"\x82\x40\x00")]], div=1000)
        cfg = "[song]\nframe_rate = 50\nframe_events = 1\n[DEFAULT]\nwave = saw\n[3]\nframe = 0\n"
        song = self.convert(data, cfg)
        self.assertEqual(song["frame_rate"], 50)
        self.assertEqual(song["events"], [(7, "MEV_ON", 2, 64, 100),       # pois ruututilasta: ennallaan
                                          (20, "MEV_ON", 0, 60, 100),      # 7 -> 20
                                          (40, "MEV_OFF", 0, 60, 0),       # 12 -> 20 = alku -> ruutu myöhemmin
                                          (40, "MEV_ON", 1, 62, 100),      # 25 -> 40
                                          (60, "MEV_OFF", 1, 62, 0),       # 60 osuu ruutuun
                                          (70, "MEV_OFF", 2, 64, 0)])
        self.assertEqual(song["length"], 70)
        self.assertTrue(mid2c.c_inst(song["insts"][2]).endswith(", 1, %s}" % PIANO_FM))  # frame_off
        self.assertTrue(mid2c.c_inst(song["insts"][0]).endswith(", 0, %s}" % PIANO_FM))
        out = write_tmp("", ".c")
        self.paths.append(out)
        mid2c.write_c([song], out)
        with open(out, encoding="utf-8") as f:
            self.assertIn(", 0.000f, 0.700f, 0.500f, 50.0f},", f.read())
        modulated = self.convert(data, "[song]\nframe_rate = 60\n")     # ilman frame_eventsiä: ajat ennallaan
        self.assertEqual([e[0] for e in modulated["events"]], [7, 7, 12, 25, 60, 70])
        self.assertEqual(self.convert(data)["frame_rate"], 0)              # oletus: pois

    def test_fm(self):
        data = midi([[(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]])
        cfg = ("[1]\nwave = fm\nfm_ratio = 3.5\nfm_index = 2\nfm_env = -1.5\nfm_decay = 0.2\n"
               "fm_vel = 1\nfm_feedback = 0.25\n[2]\nwave = pulse25\nfm_index = 1\n")
        insts = self.convert(data, cfg)["insts"]
        c = mid2c.c_inst(insts[0])
        self.assertTrue(c.startswith("{MUS_SINE, "))                        # fm = sinikantaja
        self.assertTrue(c.endswith(", 0, 3.5000f, 2.000f, -1.500f, 0.2000f, 1.000f, 0.250f, %s}" % BOW_OFF), c)
        self.assertTrue(mid2c.c_inst(insts[1]).startswith("{MUS_PULSE, "))   # SID–FM-hybridi
        self.assertEqual((insts[1]["fm_index"], insts[1]["fm_ratio"]), (1, 1))
        self.assertEqual(insts[2]["fm_index"], 0)                           # oletus: ei FM:ää
        hz = self.convert(data, "[1]\nwave = fm\nfm_index = 2\nfm_hz = 180\n")["insts"][0]
        self.assertTrue(mid2c.c_inst(hz).endswith(", 180.00f, 0.000f}"))            # kiinteä modulaattori
        for p in (4, 5, 14, 39, 61, 98, 112):                        # GM-pankin FM-soittimet
            with self.subTest(program=p):
                i = mid2c.default_instrument(p, 0)
                self.assertEqual(i["wave"], "fm")
                self.assertGreater(i["fm_index"] + i["fm_env"] + i["fm_vel"], 0)
                self.assertEqual(i["ring"], 0)
        self.assertEqual(mid2c.default_instrument(38, 0)["fm_index"], 0)    # SID-basso säilyy
        self.assertEqual(mid2c.default_instrument(0, 9)["fm_index"], 0)     # rummut

    def bank(self, text):
        """Väliaikainen äänipankki "testi" (BANK_DIR vaihdetaan testin ajaksi)."""
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d)
        with open(os.path.join(d, "testi.cfg"), "w", encoding="utf-8") as f:
            f.write(text)
        old = mid2c.BANK_DIR
        mid2c.BANK_DIR = d
        mid2c._BANKS.clear()
        self.addCleanup(setattr, mid2c, "BANK_DIR", old)
        self.addCleanup(mid2c._BANKS.clear)

    def test_bank(self):
        self.bank("[DEFAULT]\ncutoff = 500\n[program 1]\nvolume = 0.3\nsub = 0.2\n")
        notes = [(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00"), (0, b"\x91\x3c\x64"), (10, b"\x81\x3c\x00"),
                 (0, b"\x99\x24\x64"), (10, b"\x89\x24\x00")]
        # järjestys: GM < pankin [DEFAULT] < pankin [program P] < kappaleen asetukset
        song = self.convert(midi([notes]), "[song]\nbank = testi\n[1]\nsub = 0.5\n")
        a, b, drums = song["insts"][0], song["insts"][1], song["insts"][9]
        self.assertEqual((a["volume"], a["sub"], a["cutoff"]), (.3, .5, 500))
        self.assertEqual((b["volume"], b["sub"], b["cutoff"]), (.3, .2, 500))
        self.assertEqual(drums, mid2c.default_instrument(None, 9))          # rummuilla ei pankkia
        self.assertNotIn("bank", a)
        # kanavan oma pankki
        song = self.convert(midi([notes]), "[2]\nbank = testi\n")
        self.assertEqual(song["insts"][0], mid2c.default_instrument(None, 0))
        self.assertEqual(song["insts"][1]["volume"], .3)
        # soitin, jota pankissa ei ole, soi GM:nä (pankin [DEFAULT] ei koske sitä); soitinvaihto käyttää pankkia
        song = self.convert(midi([[(0, b"\xc0\x28"), (0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00"),
                                   (0, b"\xc0\x00"), (0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]),
                            "[song]\nbank = testi\n")
        self.assertEqual(song["insts"][0], mid2c.default_instrument(40, 0))
        self.assertEqual([(i["volume"], i["cutoff"]) for i in song["prog"]], [(.3, 500)])
        for cfg, msg in (("[song]\nbank = ei\n", r"tuntematon bank = ei \(on: testi\)"),
                         ("[2 program 1]\nbank = testi\n", r"bank valitaan \[song\]-, \[DEFAULT\]- tai \[N\]-osiossa"),
                         ("[program 1]\nbank = testi\n", r"bank valitaan")):
            with self.assertRaisesRegex(mid2c.MidiError, msg):
                self.convert(midi([notes]), cfg)
        for text, msg in (("[3]\nsub = 1\n", r"pankissa vain \[DEFAULT\], \[program P\] ja \[10\], ei \[3\]"),
                          ("[10]\nvolume = 1\n", r"pankin \[10\]-osiossa vain kit"),
                          ("[song]\nvolume = 1\n", r"ei \[song\]"),
                          ("[program 2]\nbank = testi\n", r"pankki ei voi valita pankkia"),
                          ("[program 2]\ncutoff = 5\n", r"cutoff = 5 ei ole välillä")):
            with self.subTest(text=text):
                self.bank(text)
                with self.assertRaisesRegex(mid2c.MidiError, msg):
                    self.convert(midi([notes]), "[song]\nbank = testi\n")

    def test_gm_bank_by_name(self):
        self.assertIn("gm", mid2c.banks())
        self.assertEqual(mid2c.read_bank("gm"), {})
        gm, scifi = mid2c.default_instrument(48, 0), mid2c.make_instrument(0, 48, {}, "scifi")
        self.assertNotEqual(gm, scifi)
        self.assertEqual(mid2c.make_instrument(0, 48, {}, "gm"), gm)
        self.assertEqual(mid2c.make_instrument(0, 48, {(1, None): {"bank": "gm"}}, "scifi"), gm)      # [N] voittaa
        self.assertEqual(mid2c.make_instrument(1, 48, {(1, None): {"bank": "gm"}}, "scifi"), scifi)   # muut kanavat
        self.assertEqual(mid2c.make_instrument(9, None, {(10, None): {"bank": "gm"}}, "popjazz")["kit"], "standard")

    def test_scifi_bank(self):
        self.assertIn("scifi", mid2c.banks())
        b = mid2c.read_bank("scifi")
        self.assertGreaterEqual(len(b) - 1, 30)
        for (ch, prog) in [k for k in b if k != "DEFAULT"]:
            i = mid2c.make_instrument(0, prog - 1, {}, "scifi")
            self.assertTrue(mid2c.c_inst(i).startswith("{MUS_"), prog)
        pad = mid2c.make_instrument(0, 88, {}, "scifi")                    # 89: drone
        self.assertEqual((pad["wave"], pad["table"], pad["mod_shape"]), ("table", "digi", "random"))
        self.assertGreater(pad["unison"], 1)
        self.assertEqual(mid2c.make_instrument(0, 9, {}, "scifi"), mid2c.default_instrument(9, 0))   # ei pankissa

    def test_drone_keys(self):
        cfg = ("[1]\nwave = table\ntable = digi\nmorph = 0.5\nmod_rate = 0.2\nmod_shape = random\n"
               "morph_lfo = -0.3\nfilter_lfo = 1.5\nunison = 5\nunison_detune = 20\nunison_width = 0.8\n"
               "noise = 0.1\n")
        song = self.convert(midi([[(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]), cfg)
        self.assertTrue(mid2c.c_inst(song["insts"][0]).endswith(
            ", 10, 15, 0.500f, 0.000f, 0.500f, 1, 0.200f, 1, -0.300f, 1.500f, 5, 20.00f, 0.800f, 0.100f, %s}" % MODAL_OFF))
        cfg = "[1]\nwave = table\ntable = o\ntable2 = digi3\nsweep = 1\n"     # oma väli: o .. digi3
        song = self.convert(midi([[(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]), cfg)
        self.assertIn(", 3, 12, 0.000f, 0.000f, 0.500f, 1, ", mid2c.c_inst(song["insts"][0]))
        for cfg, msg in (("[1]\nunison = 8\n", r"unison = 8 ei ole välillä"),
                         ("[1]\nmod_shape = square\n", r"tuntematon mod_shape = square"),
                         ("[1]\nsweep = 0.5\n", r"sweep = 0.5: 0 tai 1"),
                         ("[1]\ntable2 = digi\n", r"tuntematon table2 = digi")):
            with self.subTest(cfg=cfg):
                with self.assertRaisesRegex(mid2c.MidiError, msg):
                    self.convert(midi([[(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]), cfg)

    def test_modal(self):
        data = midi([[(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]])
        cfg = ("[1]\nwave = modal\nmaterial = plank\nstrike = 0.2\nhardness = 0.4\nscatter = 0.5\n"
               "creak = 35\ncreak_var = 0.7\n")
        c = mid2c.c_inst(self.convert(data, cfg)["insts"][0])
        self.assertTrue(c.startswith("{MUS_MODAL,"), c)
        self.assertTrue(c.endswith(", 5, 0.200f, 0.400f, 0.500f, 35.00f, 0.700f, 0.500f, 0.000f, 0.000f, 0.000f, 0.00f, 0.000f}"), c)
        c = mid2c.c_inst(self.convert(data, "[1]\nwave = string\ndamp = 0.3\nbody = 0.8\nstiff = 0.4\noctave = 0.6\n")["insts"][0])
        self.assertTrue(c.startswith("{MUS_STRING,") and c.endswith(", 0.300f, 0.800f, 0.400f, 0.600f, 0.00f, 0.000f}"), c)
        with self.assertRaisesRegex(mid2c.MidiError, "tuntematon material = juusto"):
            self.convert(data, "[1]\nmaterial = juusto\n")

    def test_plucked_defaults_and_banks(self):
        for p in (6, 24, 30, 32, 33, 34, 46):
            self.assertEqual(mid2c.default_instrument(p, 0)["wave"], "string", p)
        for p in (9, 12):
            self.assertEqual(mid2c.default_instrument(p, 0)["wave"], "modal", p)
        # aallon vaihto kielisoittimeen ei jätä näppäyksen kohinaa soimaan
        key = {(1, None): {"wave": "triangle"}}
        self.assertEqual(mid2c.make_instrument(0, 46, key)["noise"], 0)
        self.assertGreater(mid2c.make_instrument(0, 46, {})["noise"], 0)
        self.assertEqual(mid2c.make_instrument(0, 46, {}, "scifi")["noise"], 0)
        for name, n in (("fantasy", 60), ("chiptune", 128), ("popjazz", 67)):
            b = mid2c.read_bank(name)
            self.assertGreaterEqual(len(b) - 1, n)
            for (_, prog) in [k for k in b if k != "DEFAULT" and k[1]]:
                i = mid2c.make_instrument(0, prog - 1, {}, name)
                self.assertTrue(mid2c.c_inst(i).startswith("{MUS_"), (name, prog))
                if name == "chiptune":
                    self.assertIn(i["wave"], ("square", "pulse25", "pulse12", "triangle", "saw", "sine", "noise", "fm"))
        old = mid2c.make_instrument(0, 46, {}, "chiptune")                  # harppu ennen kieliä
        self.assertEqual([old[k] for k in ("wave", "decay", "release", "volume", "fm_ratio", "fm_env", "fm_decay")],
                         ["triangle", 1.2, .3, .5, 2, .6, .05])

    def test_wavetable(self):
        for p, t in ((16, "drawbar"), (19, "plenum"), (20, "reed"), (52, "a"), (53, "o")):   # urut ja kuoro
            i = mid2c.default_instrument(p, 0)
            self.assertEqual((i["wave"], i["table"]), ("table", t))
        self.assertEqual(mid2c.default_instrument(48, 0)["wave"], "saw")            # muut ennallaan
        cfg = "[1]\nwave = table\ntable = flute\ntable2 = o\nmorph = 0.3\nmorph_env = -0.5\nmorph_decay = 2\n"
        song = self.convert(midi([[(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]), cfg)
        c = mid2c.c_inst(song["insts"][0])
        self.assertTrue(c.startswith("{MUS_TABLE,"))
        self.assertTrue(c.endswith(", 6, 3, 0.300f, -0.500f, 2.000f, 0, 0.000f, 0, 0.000f, 0.000f, 1, 0.00f, 0.000f, 0.000f, %s}" % MODAL_OFF), c)
        song = self.convert(midi([[(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]), "[1]\nwave = table\ntable = u\n")
        self.assertTrue(mid2c.c_inst(song["insts"][0]).endswith(", 4, 4, 0.000f, 0.000f, 0.500f, 0, 0.000f, 0, 0.000f, 0.000f, 1, 0.00f, 0.000f, 0.000f, %s}" % MODAL_OFF))   # table2 = sama

    def test_bowed(self):
        data = midi([[(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]])
        cfg = ("[DEFAULT]\nwave = saw\n[1]\nfilter_expr = 2\nvel_attack = 1.5\nvibrato_delay = 0.4\nvibrato_var = 0.6\n"
               "vibrato_tone = 0.5\n")
        insts = self.convert(data, cfg)["insts"]
        self.assertTrue(mid2c.c_inst(insts[0]).endswith(", 2.000f, 1.500f, 0.400f, 0.600f, 0.500f, 0.00f, 0.050f, 0.00f, 0.000f, %s}" % WT_OFF))
        self.assertTrue(mid2c.c_inst(insts[1]).endswith(", %s}" % BOW_OFF))   # oletus: pois
        for p in (40, 41, 42, 43, 44, 48, 49, 110):                         # jousisoittimet elävät (110 fiddle)
            with self.subTest(program=p):
                i = mid2c.default_instrument(p, 0)
                self.assertGreater(i["filter_expr"], 0)
                self.assertGreater(i["vel_attack"], 0)
                self.assertGreater(i["vibrato_delay"], 0)
                self.assertGreater(i["vibrato_tone"], 0)
                self.assertGreater(i["scoop"], 0)
                self.assertGreater(i["drift"], 0)
                self.assertGreater(i["spread"], 0)
        for p in (45, 46, 47, 50, 0):                                       # näppäillyt ja muut ennallaan
            with self.subTest(program=p):
                i = mid2c.default_instrument(p, 0)
                self.assertEqual([i[k] for k in mid2c.BOW_KEYS], [0, 0, 0, 0, 0, 0, .05, 0, 0])

    def test_cfg_errors(self):
        data = midi([[(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]])
        for cfg, msg in [("[17]\nvolume = 1\n", r"tuntematon osio \[17\]"),
                         ("[soitin]\nvolume = 1\n", r"tuntematon osio \[soitin\]"),
                         ("[1]\nvari = 1\n", r"\[1\] tuntematon asetus vari"),
                         ("[song]\nwave = saw\n", r"\[song\] tuntematon asetus wave"),
                         ("[1]\nwave = kazoo\n", r"tuntematon wave = kazoo"),
                         ("[2]\nsustain = 2\n", r"sustain = 2 ei ole välillä"),
                         ("[2]\ntranspose = 1.5\n", r"virheellinen transpose = 1.5"),
                         ("[2]\npwm = 0.6\n", r"pwm = 0.6 ei ole välillä"),
                         ("[2]\nfilter = notch\n", r"tuntematon filter = notch"),
                         ("[2]\ncutoff = 10\n", r"cutoff = 10 ei ole välillä"),
                         ("[2]\nresonance = 20\n", r"resonance = 20 ei ole välillä"),
                         ("[2]\ndetune = -5\n", r"detune = -5 ei ole välillä"),
                         ("[2]\nsync = 0.5\n", r"sync = 0.5: 0 \(ei\) tai 1–16"),
                         ("[2]\narp = 100\n", r"arp = 100 ei ole välillä"),
                         ("[song]\nbass = 20\n", r"bass = 20 ei ole välillä"),
                         ("[2]\nbass = 3\n", r"\[2\] tuntematon asetus bass"),
                         ("[program 0]\nvolume = 1\n", r"tuntematon osio \[program 0\]"),
                         ("[program 129]\nvolume = 1\n", r"tuntematon osio \[program 129\]"),
                         ("[17 program 3]\nvolume = 1\n", r"tuntematon osio \[17 program 3\]"),
                         ("[10]\nkit = juusto\n", r"tuntematon kit = juusto"),
                         ("[2]\ntremolo = 2\n", r"tremolo = 2 ei ole välillä"),
                         ("[2]\nring_mix = -1\n", r"ring_mix = -1 ei ole välillä"),
                         ("[song]\nreverb = 2\n", r"reverb = 2 ei ole välillä"),
                         ("[song]\nroom = -0.1\n", r"room = -0.1 ei ole välillä"),
                         ("[2]\nroom = 0.5\n", r"\[2\] tuntematon asetus room"),
                         ("[song]\nframe_rate = 5\n", r"frame_rate = 5: 0 \(ei\) tai 10–400"),
                         ("[song]\nframe_rate = 500\n", r"frame_rate = 500 ei ole välillä"),
                         ("[song]\nframe_rate = 50\nframe_events = 2\n", r"frame_events = 2 ei ole välillä"),
                         ("[song]\nframe_rate = 50\nframe_events = 0.5\n", r"frame_events = 0.5: 0 tai 1"),
                         ("[song]\nframe_events = 1\n", r"frame_events tarvitsee ruututilan"),
                         ("[2]\nframe = 2\n", r"\[2\] frame = 2 ei ole välillä"),
                         ("[2]\nframe = 0.5\n", r"\[2\] frame = 0.5: 0 tai 1"),
                         ("[2]\nframe_rate = 50\n", r"\[2\] tuntematon asetus frame_rate"),
                         ("[song]\nframe = 0\n", r"\[song\] tuntematon asetus frame"),
                         ("[2]\nfm_hz = 9000\n", r"fm_hz = 9000 ei ole välillä"),
                         ("[2]\nfm_ratio = 0\n", r"fm_ratio = 0 ei ole välillä"),
                         ("[2]\nfm_index = 25\n", r"fm_index = 25 ei ole välillä"),
                         ("[2]\nfm_feedback = 2\n", r"fm_feedback = 2 ei ole välillä"),
                         ("[song]\nfm_index = 1\n", r"\[song\] tuntematon asetus fm_index"),
                         ("[2]\nfilter_expr = 5\n", r"filter_expr = 5 ei ole välillä"),
                         ("[2]\nvibrato_delay = -1\n", r"vibrato_delay = -1 ei ole välillä"),
                         ("[2]\nvibrato_var = 2\n", r"vibrato_var = 2 ei ole välillä"),
                         ("[2]\nscoop = 200\n", r"scoop = 200 ei ole välillä"),
                         ("[2]\ntable = x\n", r"tuntematon table = x"),
                         ("[2]\ntable2 = none2\n", r"tuntematon table2 = none2"),
                         ("[2]\nmorph = 2\n", r"morph = 2 ei ole välillä"),
                         ("[2]\ndrift = 60\n", r"drift = 60 ei ole välillä"),
                         ("[2]\nspread = 2\n", r"spread = 2 ei ole välillä"),
                         ("[2]\nbow_noise = 0.5\n", r"\[2\] tuntematon asetus bow_noise"),
                         ("[song]\nvel_attack = 1\n", r"\[song\] tuntematon asetus vel_attack")]:
            with self.subTest(cfg=cfg):
                with self.assertRaisesRegex(mid2c.MidiError, msg):
                    self.convert(data, cfg)

    def test_midi_errors(self):
        for data, msg in [(b"RIFF....", "ei MIDI-tiedosto"),
                          (midi([[(0, b"\x90\x3c\x64")]], fmt=2), "muoto 2"),
                          (midi([[(0, b"\xb0\x07\x40")]]), "ei ole yhtään nuottia"),
                          (midi([[(0, b"\x3c\x64")]]), "data ilman tilatavua")]:
            with self.subTest(msg=msg):
                with self.assertRaisesRegex(mid2c.MidiError, msg):
                    self.convert(data)

    def test_write_c(self):
        song = self.convert(midi([[(0, b"\x90\x3c\x64"), (10, b"\x80\x3c\x00")]]))
        out = tempfile.NamedTemporaryFile("w", suffix=".c", delete=False).name
        self.paths.append(out)
        mid2c.write_c([song], out)
        with open(out, encoding="utf-8") as f:
            text = f.read()
        self.assertIn("const int MUSIC_COUNT = 1;", text)
        # tapahtumat pakattuina: puretaan generoidusta taulukosta
        import re
        body = re.search(r"MUSIC_PACKED\[\d+\] = \{(.*?)\};", text, re.S).group(1)
        packed = bytes(int(x, 16) for x in re.findall(r"0x([0-9a-f]{2})", body))
        raw = lz.decompress(packed)
        self.assertEqual(raw, mid2c.pack_events([song]))
        self.assertEqual(raw[:5], bytes((0, 1, 0, 60, 100)))      # 0 ms, MEV_ON, kanava 0, nuotti, voim.
        self.assertIn("const uint32_t MUSIC_RAW_HASH = 0x%08xu;" % lz.fnv1a(raw), text)
        mid2c.write_c([], out)
        with open(out, encoding="utf-8") as f:
            self.assertIn("const int MUSIC_COUNT = 0;", f.read())



class LzTest(unittest.TestCase):
    def roundtrip(self, data):
        z = lz.compress(data)
        self.assertEqual(lz.decompress(z, len(data)), data)
        self.assertEqual(lz.compress(data), z)                  # deterministinen
        return z

    def test_edges(self):
        for n in (0, 1, 3, 4, 5, 14, 15, 16, 269, 270, 271, 525, 1000):
            self.roundtrip(bytes((i * 37) & 255 for i in range(n)))      # literaalien pituusrajat
            self.roundtrip(b"q" * n)                                     # osuman pituusrajat
        self.assertEqual(lz.compress(b""), b"\x00")

    def test_random_and_repeats(self):
        rnd = random.Random(5)
        for size in (10, 1000, 20000):
            self.roundtrip(bytes(rnd.randrange(256) for _ in range(size)))
            self.roundtrip(bytes(rnd.randrange(3) for _ in range(size)))
        # osuma yli 64 kt:n päähän ei kelpaa: pitää toimia silti
        z = self.roundtrip(b"abcdefgh" + bytes(rnd.randrange(256) for _ in range(70000)) + b"abcdefgh")
        self.assertGreater(len(z), 70000)

    def test_compresses(self):
        data = (b"\x00\x00\xff\xff\x00" * 4000) + bytes(range(200)) * 10
        self.assertLess(len(self.roundtrip(data)), len(data) // 20)

    def test_known_stream(self):
        # literaali + päällekkäinen osuma (toisto) + loppu: sama kuin C-testissä
        self.assertEqual(lz.decompress(bytes((0x15, ord("x"), 1, 0, 0))), b"x" * 10)
        self.assertEqual(lz.compress(b"x" * 10), bytes((0x15, ord("x"), 1, 0, 0)))

    def test_broken(self):
        for bad in (bytes((0x10, 1, 0, 0)), bytes((0x10, 1, 2, 0)), bytes((0x30, 1)), bytes((0x10, 1, 1))):
            with self.assertRaises((ValueError, IndexError)):
                lz.decompress(bad)
        with self.assertRaises(ValueError):
            lz.decompress(lz.compress(b"abc"), 4)

    def test_fnv1a_and_c_bytes(self):
        self.assertEqual(lz.fnv1a(b""), 0x811C9DC5)
        self.assertEqual(lz.fnv1a(b"a"), 0xE40C292C)
        self.assertEqual(lz.fnv1a(b"foobar"), 0xBF9CF968)
        self.assertEqual(lz.c_bytes("X", b"\x01\xab"), "const uint8_t X[2] = {\n    0x01,0xab,\n};\n")
        self.assertIn("X[1]", lz.c_bytes("X", b""))



class PackTest(unittest.TestCase):
    """Pakattu muoto: purkaja (src/music.c) lukee täsmälleen tämän."""

    def test_music_events(self):
        self.assertEqual(mid2c.varint(0), b"\x00")
        self.assertEqual(mid2c.varint(127), b"\x7f")
        self.assertEqual(mid2c.varint(128), b"\x80\x01")
        self.assertEqual(mid2c.varint(300), b"\xac\x02")
        songs = [{"events": [(0, "MEV_CC", 1, 7, 80), (250, "MEV_ON", 3, 38, 60), (400, "MEV_OFF", 3, 38, 0)]},
                 {"events": [(5, "MEV_BEND", 0, 0, 64)]}]                # toinen kappale alkaa nollasta
        self.assertEqual(mid2c.pack_events(songs), bytes(
            (0, 2, 1, 7, 80, 0xFA, 0x01, 1, 3, 38, 60, 0x96, 0x01, 0, 3, 38, 0, 5, 3, 0, 0, 64)))
        with self.assertRaises(ValueError):
            mid2c.pack_events([{"events": [(10, "MEV_ON", 0, 1, 1), (5, "MEV_OFF", 0, 1, 0)]}])

    def test_header_option(self):
        song = {"name": "x", "events": [(0, "MEV_ON", 0, 60, 100)], "length": 1, "volume": 1.0,
                "insts": [mid2c.default_instrument(0, c) for c in range(16)]}
        out = tempfile.NamedTemporaryFile(suffix=".c", delete=False).name
        mid2c.write_c([song], out)
        with open(out, encoding="utf-8") as f:
            self.assertIn('#include "music.h"', f.read())
        mid2c.write_c([song], out, "audio/music.h")
        with open(out, encoding="utf-8") as f:
            self.assertIn('#include "audio/music.h"', f.read())
        os.remove(out)


if __name__ == "__main__":
    unittest.main()


class RenderTest(unittest.TestCase):
    """tools/render.py: MIDI suoraan WAV/MP3-tiedostoksi (vaatii C-kääntäjän)."""

    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="mdsrendertest")
        self.mid = os.path.join(self.dir, "oma kappale, op. 1.mid")    # välilyönnit ja pilkut käyvät
        with open(self.mid, "wb") as f:
            f.write(midi([[(0, b"\xc0\x50"), (0, b"\x90\x45\x64"), (480, b"\x80\x45\x00")]]))

    def tearDown(self):
        shutil.rmtree(self.dir)

    def render(self, *args):
        return subprocess.run([sys.executable, os.path.join(ROOT, "tools", "render.py"), self.mid, *args],
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

    def wav_peak(self, path):
        with open(path, "rb") as f:
            data = f.read()
        self.assertEqual((data[:4], data[8:12]), (b"RIFF", b"WAVE"))
        n = struct.unpack("<I", data[40:44])[0]
        samples = struct.unpack("<%dh" % (n // 2), data[44:44 + n])
        return n / 4 / 44100, max(abs(x) for x in samples) / 32767

    def test_wav(self):
        p = self.render()
        self.assertEqual(p.returncode, 0, p.stdout)
        sec, peak = self.wav_peak(self.mid[:-4] + ".wav")
        self.assertTrue(.5 <= sec < 1.0, sec)                        # 0,5 s nuotti + release
        self.assertGreater(peak, .01)
        self.assertIn("oma kappale, op. 1:", p.stdout)

    def test_cfg_beside_and_explicit(self):
        with open(self.mid + ".cfg", "w") as f:
            f.write("[song]\nvolume = 0\n")
        out = os.path.join(self.dir, "hiljaa.wav")
        p = self.render("-o", out)
        self.assertEqual(p.returncode, 0, p.stdout)
        self.assertEqual(self.wav_peak(out)[1], 0)                    # vieressä oleva cfg luettiin
        cfg = os.path.join(self.dir, "kova.cfg")
        with open(cfg, "w") as f:
            f.write("[song]\nvolume = 2\n")
        p = self.render("-o", out, "--cfg", cfg)
        self.assertEqual(p.returncode, 0, p.stdout)
        self.assertGreater(self.wav_peak(out)[1], .01)               # --cfg ohittaa

    def test_old_cfg_name(self):
        out = os.path.join(self.dir, "vanha.wav")
        with open(self.mid + ".himmeli.cfg", "w") as f:
            f.write("[song]\nvolume = 0\n")
        p = self.render("-o", out)
        self.assertEqual(p.returncode, 0, p.stdout)
        self.assertEqual(self.wav_peak(out)[1], 0)                    # vanha nimi luetaan yhä
        self.assertIn("vanha nimi", p.stdout)
        with open(self.mid + ".cfg", "w") as f:
            f.write("[song]\nvolume = 1\n")
        p = self.render("-o", out)
        self.assertGreater(self.wav_peak(out)[1], .01)               # uusi nimi voittaa
        self.assertNotIn("vanha nimi", p.stdout)

    def test_errors(self):
        for args, msg in [(("-o", "x.ogg"), "pääte on .wav tai .mp3"),
                          (("--cfg", "/ei/ole.cfg"), "asetustiedostoa")]:
            with self.subTest(args=args):
                p = self.render(*args)
                self.assertNotEqual(p.returncode, 0)
                self.assertIn(msg, p.stdout)
        with open(self.mid + ".cfg", "w") as f:
            f.write("[1]\nwave = kazoo\n")
        p = self.render()
        self.assertNotEqual(p.returncode, 0)
        self.assertIn("tuntematon wave = kazoo", p.stdout)

    def test_reverb_options(self):
        dry = os.path.join(self.dir, "kuiva.wav")
        wet = os.path.join(self.dir, "kaiku.wav")
        self.assertEqual(self.render("-o", dry).returncode, 0)
        p = self.render("-o", wet, "--reverb", "0.4", "--room", "0.8", "--damping", "0.3")
        self.assertEqual(p.returncode, 0, p.stdout)
        self.assertIn("[song] reverb = 0.4, room = 0.8, damping = 0.3", p.stdout)
        self.assertGreater(self.wav_peak(wet)[0], self.wav_peak(dry)[0] + .2)   # kaikuhäntä
        # vieressä olevan cfg:n muut asetukset säilyvät, [song] yhdistyy ([DEFAULT] ja kommentit käyvät)
        with open(self.mid + ".cfg", "w") as f:
            f.write("# hiljaa\n[DEFAULT]\nrelease = 0.1\n[song]\nvolume = 0  ; ei ääntä\nreverb = 0.9\n")
        p = self.render("-o", wet, "--reverb", "0.2")
        self.assertEqual(p.returncode, 0, p.stdout)
        self.assertEqual(self.wav_peak(wet)[1], 0)
        for bad in ("1.5", "-0.1", "paljon"):
            with self.subTest(reverb=bad):
                p = self.render("--reverb", bad)
                self.assertNotEqual(p.returncode, 0)
                self.assertIn("--reverb", p.stdout)

    def test_bank_option(self):
        plain = os.path.join(self.dir, "gm.wav")
        scifi = os.path.join(self.dir, "scifi.wav")
        self.assertEqual(self.render("-o", plain).returncode, 0)
        p = self.render("-o", scifi, "--bank", "scifi")
        self.assertEqual(p.returncode, 0, p.stdout)
        self.assertIn("[song] bank = scifi", p.stdout)
        with open(plain, "rb") as a, open(scifi, "rb") as b:
            self.assertNotEqual(a.read(), b.read())
        p = self.render("--bank", "ei-ole")
        self.assertNotEqual(p.returncode, 0)
        self.assertIn("tuntematon bank = ei-ole", p.stdout)

    def test_frame_options(self):
        with open(self.mid + ".cfg", "w") as f:
            f.write("[1]\ntremolo = 0.8\ntremolo_rate = 7\n")
        smooth = os.path.join(self.dir, "tasainen.wav")
        framed = os.path.join(self.dir, "ruudut.wav")
        self.assertEqual(self.render("-o", smooth).returncode, 0)
        p = self.render("-o", framed, "--frame-rate", "50", "--frame-events")
        self.assertEqual(p.returncode, 0, p.stdout)
        self.assertIn("[song] frame_rate = 50.0, frame_events = 1", p.stdout)
        with open(smooth, "rb") as a, open(framed, "rb") as b:
            self.assertNotEqual(a.read(), b.read())
        for bad in ("5", "500", "PAL"):
            with self.subTest(frame_rate=bad):
                p = self.render("--frame-rate", bad)
                self.assertNotEqual(p.returncode, 0)
                self.assertIn("--frame-rate", p.stdout)
        p = self.render("--frame-events")                            # ilman ruututaajuutta
        self.assertNotEqual(p.returncode, 0)
        self.assertIn("frame_events tarvitsee ruututilan", p.stdout)

    @unittest.skipUnless(shutil.which("lame") or shutil.which("ffmpeg"), "ei lamea eikä ffmpegiä")
    def test_mp3(self):
        p = self.render("--mp3")
        self.assertEqual(p.returncode, 0, p.stdout)
        with open(self.mid[:-4] + ".mp3", "rb") as f:
            head = f.read(3)
        self.assertTrue(head == b"ID3" or head[0] == 0xFF, head)
