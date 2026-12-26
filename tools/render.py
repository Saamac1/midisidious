#!/usr/bin/env python3
"""
render – MIDI-tiedosto suoraan WAV- tai MP3-tiedostoksi midisidious-soittimella.

    tools/render.py KAPPALE.mid                 # -> KAPPALE.wav
    tools/render.py KAPPALE.mid --mp3           # -> KAPPALE.mp3 (lame tai ffmpeg)
    tools/render.py KAPPALE.mid -o ulos.mp3     # päätteen mukaan WAV tai MP3
    tools/render.py KAPPALE.mid --cfg oma.cfg --level 0.08
    tools/render.py KAPPALE.mid --reverb 0.3 --room 0.8 --damping 0.4
    tools/render.py KAPPALE.mid --bank scifi    # äänipankki (tools/banks/scifi.cfg)
    tools/render.py KAPPALE.mid --frame-rate 50 --frame-events   # C64-tyylinen ruututila

Asetukset luetaan MIDIn vierestä (KAPPALE.mid.cfg), ellei --cfg anna muuta.
--reverb, --room, --damping, --bank, --frame-rate ja --frame-events korvaavat asetusten
[song]-arvot; muut asetukset säilyvät.
Tekee väliaikaiskansiossa saman kuin käsin: mid2c.py -> C-data, käännös
mdswav-ohjelmaksi ja soitto. Tarvitaan C-kääntäjä (CC, oletus cc) ja Python 3.
"""
import argparse
import configparser
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SONG = "kappale"                     # kappaleen nimi väliaikaiskansiossa: tiedostonimi voi olla mitä vain
CFG_SUFFIX = ".cfg"
OLD_CFG_SUFFIX = ".himmeli.cfg"      # nimi ennen 23.12.2026: luetaan yhä, jos uutta ei ole


def fail(msg):
    sys.exit("render: " + msg)


def run(cmd, what):
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if p.returncode != 0:
        fail("%s epäonnistui:\n%s" % (what, p.stdout.strip()))
    return p.stdout


def unit(text):
    """argparse: luku 0–1."""
    try:
        v = float(text)
    except ValueError:
        raise argparse.ArgumentTypeError("ei luku: %s" % text)
    if not 0 <= v <= 1:
        raise argparse.ArgumentTypeError("%s ei ole välillä 0–1" % text)
    return v


def frame_rate(text):
    """argparse: ruututaajuus 0 (pois) tai 10–400 Hz."""
    try:
        v = float(text)
    except ValueError:
        raise argparse.ArgumentTypeError("ei luku: %s" % text)
    if not (v == 0 or 10 <= v <= 400):
        raise argparse.ArgumentTypeError("%s: 0 (pois) tai 10–400 Hz" % text)
    return v


def write_cfg(src, dst, song):
    """Kopioi asetukset (src voi puuttua) ja korvaa [song]-arvot song-sanakirjalla."""
    # kuten mid2c: [DEFAULT] tavallisena osiona, ei interpolointia
    cp = configparser.ConfigParser(inline_comment_prefixes=("#", ";"), interpolation=None,
                                   default_section="\x00")
    if src:
        try:
            with open(src, encoding="utf-8") as f:
                cp.read_file(f)
        except configparser.Error as e:
            fail("%s: %s" % (src, str(e).splitlines()[0]))
    if song:
        if not cp.has_section("song"):
            cp.add_section("song")
        for k, v in song.items():
            cp["song"][k] = v if isinstance(v, str) else repr(v)
    with open(dst, "w", encoding="utf-8") as f:
        cp.write(f)


def mp3_command(wav, mp3, title):
    if shutil.which("lame"):
        return ["lame", "--quiet", "-V", "2", "--tt", title, "--tc", "midisidious", wav, mp3]
    if shutil.which("ffmpeg"):
        return ["ffmpeg", "-loglevel", "error", "-y", "-i", wav, "-codec:a", "libmp3lame", "-q:a", "2",
                "-metadata", "title=" + title, mp3]
    fail("MP3:een tarvitaan lame tai ffmpeg (WAV onnistuu ilman: jätä --mp3 pois)")


def main():
    ap = argparse.ArgumentParser(description="MIDI -> WAV/MP3 midisidious-soittimella")
    ap.add_argument("midi")
    ap.add_argument("-o", "--out", help="ulostulo (.wav tai .mp3); oletus MIDIn nimi")
    ap.add_argument("--mp3", action="store_true", help="oletusulostulo MP3:na")
    ap.add_argument("--cfg", help="asetustiedosto (oletus MIDI.cfg, jos on)")
    ap.add_argument("--level", type=float, default=.1, help="taso (oletus 0.1, kuten mdswav)")
    ap.add_argument("--reverb", type=unit, help="master-kaiun määrä 0–1 (0.3 ≈ sali, 0 = pois)")
    ap.add_argument("--room", type=unit, help="kaiun tilan koko 0–1 (oletus 0.7)")
    ap.add_argument("--damping", type=unit, help="diskantin vaimeneminen kaiussa 0–1 (oletus 0.5)")
    ap.add_argument("--bank", help="äänipankki koko kappaleelle (gm, scifi, ...: tools/banks/NIMI.cfg)")
    ap.add_argument("--frame-rate", type=frame_rate, metavar="HZ",
                    help="ruututila: modulaatiot porrastuvat kuin C64:llä (50 PAL, 60 NTSC, 0 = pois)")
    ap.add_argument("--frame-events", action="store_const", const=1,
                    help="ruututilassa myös nuottien ajoitus ruutuihin")
    args = ap.parse_args()

    if not os.path.isfile(args.midi):
        fail("tiedostoa %s ei ole" % args.midi)
    cfg = args.cfg if args.cfg else args.midi + CFG_SUFFIX
    old = args.midi + OLD_CFG_SUFFIX
    if not args.cfg and not os.path.isfile(cfg) and os.path.isfile(old):
        print("render: varoitus: %s on vanha nimi, uusi on %s" % (old, os.path.basename(cfg)), file=sys.stderr)
        cfg = old
    if args.cfg and not os.path.isfile(cfg):
        fail("asetustiedostoa %s ei ole" % cfg)
    base = args.midi[:-4] if args.midi.lower().endswith(".mid") else os.path.splitext(args.midi)[0]
    out = args.out or base + (".mp3" if args.mp3 else ".wav")
    if not out.lower().endswith((".wav", ".mp3")):
        fail("ulostulon pääte on .wav tai .mp3: %s" % out)
    title = os.path.basename(base)
    cc = os.environ.get("CC", "cc")
    if not shutil.which(cc):
        fail("C-kääntäjää %s ei löydy (aseta CC)" % cc)

    with tempfile.TemporaryDirectory(prefix="mdsrender") as tmp:
        mid = os.path.join(tmp, SONG + ".mid")
        shutil.copyfile(args.midi, mid)
        song = {k: getattr(args, k) for k in ("reverb", "room", "damping", "frame_rate", "frame_events", "bank")
                if getattr(args, k) is not None}
        if os.path.isfile(cfg):
            print("render: asetukset %s" % cfg)
        if song:
            write_cfg(cfg if os.path.isfile(cfg) else None, mid + CFG_SUFFIX, song)
            print("render: [song] " + ", ".join("%s = %s" % kv for kv in song.items()))
        elif os.path.isfile(cfg):
            shutil.copyfile(cfg, mid + CFG_SUFFIX)
        data = os.path.join(tmp, "music_data.c")
        info = run([sys.executable, os.path.join(ROOT, "tools", "mid2c.py"), "-o", data, mid], "mid2c")
        print(info.strip().replace(SONG + ":", title + ":"))
        exe = os.path.join(tmp, "mdswav")
        src = os.path.join(ROOT, "src")
        run([cc, "-std=c99", "-O2", "-I" + src, os.path.join(ROOT, "tools", "mdswav.c"),
             os.path.join(src, "midisidious.c"), os.path.join(src, "music.c"), data, "-lm", "-o", exe],
            "käännös")
        wav = out if out.lower().endswith(".wav") else os.path.join(tmp, SONG + ".wav")
        print(run([exe, SONG, wav, repr(args.level)], "soitto").strip().replace(wav, out))
        if wav != out:
            run(mp3_command(wav, out, title), "MP3-pakkaus")
    print("render: valmis %s" % out)


if __name__ == "__main__":
    main()
