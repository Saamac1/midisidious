# midisidious

MIDI-kappaleet chiptune-äänillä, kokonaan ohjelmallisesti. C99, vain libm,
ei muistinvarausta soiton aikana. Syntyi Kapteeni Aaltolan seikkailun
musiikkimoottoriksi.

- **Äänet:** pulssi (12,5/25/50 %, SID-tyylinen pulssinleveyden vaihtelu),
  kolmio, saha, sini ja kohina; PolyBLEP vähentää laskostumista.
- **Rummut** lasketaan kohinasta ja pudottavista sävelistä: bassorumpu,
  virveli, hi-hatit, symbaalit, ride, tomit ja taputus (GM-kanava 10).
- **MIDI:** nuotit, voimakkuus (CC 7, 11), panorointi (CC 10), pitopedaali
  (CC 64), kaikki pois (CC 120, 121, 123), taivutus (±2 puolisävelaskelta),
  tempomuutokset. ADSR-verhokäyrät ja vibrato soittimittain.
- **Kappaleet** muunnetaan käännösvaiheessa C-dataksi (`tools/mid2c.py`),
  LZ-pakattuina; `music_init()` purkaa ne käynnistyksessä.

## Kääntäminen

    make                 # build/libmidisidious.a ja build/mdswav
    make test            # yksikkötestit (C ja Python)
    make kuuntele        # songs/merimies.mid WAV-tiedostoksi ja soitto (macOS: afplay)
    make kuuntele KAPPALE=nimi

Tarvitaan C99-kääntäjä ja Python 3 (vain vakiokirjasto).

## Käyttö omassa ohjelmassa

1. Muunna kappaleet: `python3 tools/mid2c.py -o music_data.c kappaleet/*.mid`
   (`--header polku/music.h`, jos music.h ei ole include-polun juuressa).
2. Käännä mukaan `src/midisidious.c`, `src/music.c` ja `music_data.c`.
3. Soita:

```c
#include "midisidious.h"
#include "music.h"

static Mds mds;
mds_init(&mds, 44100, 1);
mds_play(&mds, music_find("merimies"));
/* äänisäikeessä, näyte kerrallaan omaan miksaukseen … */
float l = 0, r = 0;
mds_sample(&mds, &l, &r);          /* lisää, ei korvaa; taso ~±10: skaalaa esim. 0,1:llä */
/* … tai valmiina lomitettuna puskurina */
mds_render(&mds, buf, frames, 0.1f);
mds_stop(&mds, 2.0f);              /* hiljennys kahdessa sekunnissa */
```

Soitin ei ole säieturvallinen: lukitse kutsut, jos soitat äänisäikeessä.

## Soittimet: KAPPALE.mid.himmeli.cfg

Soittimet ovat kanavittain. Oletus tulee kanavan ensimmäisestä
soitinvaihdosta General MIDI -ryhmän mukaan (basso = kolmio, urut = kantti,
jouset = saha …), kanava 10 on rummut. MIDI-tiedoston viereen voi kirjoittaa
INI-tiedoston, joka korvaa oletukset. Osio on MIDI-kanava 1–16, `[DEFAULT]`
koskee kaikkia kanavia paitsi rumpukanavaa 10, `[song]` koko kappaletta:

```ini
[song]
volume = 0.8
[DEFAULT]
release = 0.15
[1]
wave = pulse25
transpose = -12
vibrato = 15
pwm = 0.12
pwm_rate = 0.7
```

| Avain | Arvo |
| --- | --- |
| `wave` | `pulse50` (= `square`), `pulse25`, `pulse12`, `triangle`, `saw`, `sine`, `noise`, `drums` |
| `attack`, `decay`, `release` | sekunteja |
| `sustain` | taso 0–1 |
| `volume` | 0–4 (kanava tai `[song]`) |
| `pan` | -1 vasen … 1 oikea |
| `transpose` | puolisävelaskelia, -48…48 |
| `vibrato`, `vibrato_rate` | senttejä, Hz |
| `pwm`, `pwm_rate` | pulssinleveyden vaihtelu ± (0–0,45) ja nopeus (Hz), vain `pulse`-aalloilla; GM-lead-soittimilla oletuksena 0,15 / 0,8 Hz |

Tuntematon osio, avain tai arvo on käännösvirhe.

## Rakenne

    src/midisidious.h/.c   soitin: äänet, rummut, MIDI-tapahtumat, miksaus
    src/music.h/.c         kappaleiden purku (LZ) ja haku nimellä
    tools/mid2c.py         MIDI -> C-data (+ lz.py: pakkaaja)
    tools/mdswav.c         kappale WAV-tiedostoksi
    songs/                 esimerkki: "What Shall We Do with the Drunken Sailor" (kansanlaulu)
    tests/                 test_mds.c (soitin), test_tools.py (mid2c, LZ)
