#!/usr/bin/env python3
"""Ääninäytteet: seuraava modulaattori (fm_ratio, A) ja kiinteä (fm_hz, B) samalla äänellä.

    tools/fm_hz_naytteet.py KANSIO      # -> KANSIO/1-kello.wav … (A, tauko, B)

A:n ratio on valittu niin, että A ja B soivat samoin vertailusävelellä. Ero on siis vain siinä,
mitä tapahtuu, kun sävel liikkuu. Kello soittaa gregoriaanisen Dies iraen alun."""
import array
import os
import struct
import subprocess
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))


def hz(n):
    return 440 * 2 ** ((n - 69) / 12)


def midi(notes):
    """notes: (alku s, kesto s, sävel, voimakkuus); 480 tikkiä = 0,5 s."""
    ev = []
    for t, d, n, v in notes:
        ev += [(round(t * 960), 1, bytes([0x90, n, v])), (round((t + d) * 960), 0, bytes([0x80, n, 0]))]
    out, now = b"", 0
    for t, _, b in sorted(ev):
        d, now = t - now, t
        q = [d & 127]
        while d > 127:
            d >>= 7
            q.append(d & 127 | 128)
        out += bytes(reversed(q)) + b
    out += b"\x00\xff\x2f\x00"
    return b"MThd" + struct.pack(">IHHH", 6, 0, 1, 480) + b"MTrk" + struct.pack(">I", len(out)) + out


def leikkaa(data, par):
    """Hännän hiljaisuus (alle -54 dB) pois, viimeiset 50 ms häivyttäen."""
    x = array.array("h", data)
    n = max((i for i, v in enumerate(x) if abs(v) > 65), default=0) // 2 * 2 + 2
    x = x[:n]
    f = min(n, par.framerate // 20 * 2)
    for i in range(f):
        x[n - f + i] = int(x[n - f + i] * (f - i) / f)
    return x.tobytes()


def liuku(a, b, kesto, alku=.05):
    """Hiljainen lähtösävel a, sitten b, johon glide liukuu."""
    return [(alku - .04, .01, a, 1), (alku, kesto, b, 110)]


PERUS = "vibrato = 0\nfilter = none\ndetune = 0\nfm_vel = 0\n"
DIES = [65, 64, 65, 62, 64, 60, 62, 62]
NAYTTEET = [
    # nimi, kiinteä taajuus, vertailusävel, [song], soitin, nuotit
    ("1-kello", 180, 62, "reverb = 0.3\n",
     "wave = fm\nattack = 0.002\ndecay = 2.5\nsustain = 0\nrelease = 1\nfm_index = 0.6\nfm_env = 2\nfm_decay = 1.5\n",
     [(.05 + .6 * i, 1.2 if i == 7 else .55, n, 105) for i, n in enumerate(DIES)]),
    ("2-laser", 330, 71, "",
     "wave = fm\nattack = 0.001\ndecay = 0.6\nsustain = 0.2\nrelease = 0.05\nglide = 0.45\nfm_index = 3\n",
     [x for k in range(3) for x in ((t + .8 * k, d, n, v) for t, d, n, v in liuku(98, 45, .5))]),
    ("3-hirvio", 47, 33, "reverb = 0.15\n",
     "wave = saw\nattack = 0.05\ndecay = 1\nsustain = 0.8\nrelease = 0.3\nglide = 0.9\nfm_index = 2.5\n"
     "filter = low\ncutoff = 900\nresonance = 2\nfilter_key = 0\ndrive = 0.4\n",
     liuku(28, 45, 1.0) + [(1.05, 1.4, 26, 115)]),
    ("4-kone-sammuu", 120, 57, "",
     "wave = pulse25\nattack = 0.01\ndecay = 1\nsustain = 0.9\nrelease = 0.4\nglide = 3.2\nfm_index = 1.5\n"
     "filter = low\ncutoff = 2500\nresonance = 1\nfilter_key = 0\n", liuku(69, 24, 3.4)),
    ("5-teleportti", 210, 60, "reverb = 0.4\n",
     "wave = fm\nattack = 0.3\ndecay = 1\nsustain = 0.8\nrelease = 0.6\nglide = 1.6\nfm_index = 2\nfm_env = 3\n"
     "fm_decay = 1.6\n", liuku(40, 88, 1.7)),
    ("6-vasara", 2600, 60, "reverb = 0.15\n",
     "wave = fm\nattack = 0.001\ndecay = 1.2\nsustain = 0\nrelease = 0.3\nfm_env = 2.5\nfm_decay = 0.04\n",
     [(.05 + .28 * i, .25, n, 100) for i, n in enumerate([36, 43, 48, 52, 55, 60, 64, 67, 72, 76, 79, 84])]),
]


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    ulos = sys.argv[1]
    os.makedirs(ulos, exist_ok=True)
    for nimi, f, ref, song, inst, notes in NAYTTEET:
        polku = os.path.join(ulos, nimi)
        with open(polku + ".mid", "wb") as h:
            h.write(midi(notes))
        osat = []
        for x, fm in (("a", "fm_ratio = %.4f\n" % (f / hz(ref))), ("b", "fm_hz = %g\n" % f)):
            with open(polku + ".cfg", "w", encoding="utf-8") as h:
                h.write("[song]\n%s[1]\nreverb = 1\n%s%s%s" % (song, PERUS.replace("filter = none\n", "")
                        if "filter =" in inst else PERUS, inst, fm))
            wav = "%s-%s.wav" % (polku, x)
            subprocess.run([sys.executable, os.path.join(HERE, "render.py"), polku + ".mid", "-o", wav,
                            "--cfg", polku + ".cfg"], check=True, stdout=subprocess.DEVNULL)
            with wave.open(wav) as w:
                par, data = w.getparams(), w.readframes(w.getnframes())
            osat.append(leikkaa(data, par))
            os.remove(wav)
        tauko = bytes(par.framerate * par.nchannels * par.sampwidth * 7 // 10)
        with wave.open(polku + ".wav", "wb") as w:
            w.setparams(par)
            w.writeframes(osat[0] + tauko + osat[1])
        os.remove(polku + ".mid")
        os.remove(polku + ".cfg")
        s = len(osat[0]) / (par.framerate * par.nchannels * par.sampwidth)
        print("%s: B alkaa %.1f s, ratio %.3f, fm_hz %g" % (nimi, s + .7, f / hz(ref), f))


if __name__ == "__main__":
    main()
