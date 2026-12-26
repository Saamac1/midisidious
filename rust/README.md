# midisidious (Rust)

Saman repon C-version (`../src/midisidious.c`, `../tools/mid2c.py`) siirto Rustiin. Ääni lasketaan
samoin kuin C:ssä, mutta kappaleet luetaan ajossa suoraan MIDI- ja `.mid.cfg`-tiedostoista
(C-versiossa `mid2c.py` muuntaa ne käännösvaiheessa C-dataksi). Ei riippuvuuksia, ei säikeitä eikä
tiedostojärjestelmää kirjaston sisällä; soiton aikana ei varata muistia.

```rust
use midisidious::{Banks, Mds, SongOptions, load_song};
use std::sync::Arc;

let mid = std::fs::read("kappale.mid")?;
let cfg = std::fs::read_to_string("kappale.mid.cfg").ok();
let song = load_song("kappale.mid", &mid, cfg.as_deref(), &Banks::builtin(), &SongOptions::default())?;
let mut m = Mds::new(44100, 1);
m.play(Some(Arc::new(song)));
m.set_loop(Some(0));                 // silmukka alusta (tai song.loop_ms: MIDIn `loop`-merkki)
m.render(&mut buf, 0.1);             // lomitettu stereo, taso ~±10 × 0,1
m.stop(2.0);                         // hiljennys kahdessa sekunnissa

// yksittäiset nuotit ilman kappaletta (äänitehosteet)
let mut fx = Mds::without_reverb(44100, 7, 8);
fx.note_on(0, &song.inst[1], 72, 100);
fx.note_off(0, 72);
```

    cargo test                                   # yksikkötestit ja vertailu C-versioon
    cargo run --release --example mdsrender -- ../songs/merimies.mid -o merimies.wav
    cargo run --release --example mdsrender -- kappale.mid --bank scifi --reverb 0.3

`mdsrender` hyväksyy samat valinnat kuin `tools/render.py` (`--cfg`, `--level`, `--bank`,
`--reverb`, `--room`, `--damping`, `--frame-rate`, `--frame-events`).

## Vastaavuus C-versioon

| Rust | C / Python |
| --- | --- |
| `math.rs` | `midisidious.c`: rnd … note_hz, nopea matematiikka (`MDS_FAST_MATH = 1`) |
| `wavetable.rs` | `midisidious.c`: wt_harm, wt_build (`MDS_WAVETABLE = 1`) |
| `mds.rs` | `midisidious.c`: äänet, rummut, arpeggio, MIDI-tapahtumat, Freeverb, mds_* |
| `phys.rs` | `midisidious.c`: modaalisynteesi (modal_*) ja kielet (string_*) |
| `inst.rs` | `midisidious.h`: MusicInstrument, MusicSong, MusicEvent |
| `smf.rs` | `mid2c.py`: read_vlq, read_track, parse_midi, ticks_to_ms (+ `loop`-merkki) |
| `cfg.rs` | `mid2c.py`: read_settings, make_instrument, c_inst, convert |
| `gm.rs` | `mid2c.py`: GM_PROGRAM, GM_HYBRID, GM_FAMILY, GM_TONE, default_instrument |
| `Banks::builtin()` | `tools/banks/*.cfg` (luetaan `include_str!`:llä samasta tiedostosta) |

Funktiot ja kentät ovat samannimisiä kuin C:ssä, ja laskujärjestys on sama. Osoittimet ovat
indeksejä (äänet `Mds::v`-listassa, wavetablet siirtyminä), ja kanavan soitin on kopio.
Soittimen arvot pyöristetään kuten `mid2c.py`:n C-data (`%.3f` …).

Rust-version lisäykset: `Mds::set_loop`, `play_from` (kappale kesken, ohjaimet ja soitinvaihdot
otetaan käyttöön), `position_ms`, `sample_with` ja `hold` (ulkoinen ääni, kuten laulu, kappaleen
kaiussa ja hiljennyksessä), `SongOptions::mute` (raita ja kanava pois soitosta), `Song::beats`, `bars_end` ja `tempo`
(tahtikartta: `start`-merkki aloittaa ensimmäisen täyden tahdin), `release` (nuotit soivat loppuun ja kappale päättyy), `set_heard` (kanava hiljaa tai kuuluviin
kappaleen soidessa eteenpäin) ja `Song::tracks` (raitojen nimet ja kanavat), `set_vary` (ilmaisu,
kaikulähetys ja vire ohjainten päälle), `note_on`/`note_off`/`control_change`/`pitch_bend` ilman
kappaletta, `start_free` (vapaa soitto alusta), `tune` (kanavan viritys ilman ±2:n
rajaa), `sample_channels` (kanavat erikseen), `channel_active`, `Instrument::between` (soitin väliltä), `Mds::without_reverb`, `Mds::with_strings` (kielten viivelinjojen määrä), `Song::loop_ms`,
`SongOptions::sections` (osiot tiedoston päälle, kuten RLML:n `midi`-kohdat) ja
`instrument()` (yksi soitin ilman kappaletta: GM-ohjelma tai rummut, pankki ja avaimet).

**Siirretty C-versiosta:** `d78e251` (kielet, modaalisynteesi, pankit fantasy ja chiptune). Sama arvo on
vakiona `midisidious::PORTED_FROM`.

## Vertailu

`tests/vs_c.rs` soittaa samat kappaleet `tools/render.py`:llä ja tällä cratella ja vertaa
16-bittisiä näytteitä. Testikappale tehdään testissä: kaikki 128 GM-soitinta 15 kanavalla
soitinvaihtoineen, rumpusetit (vakio, orkesteri, jazz, vispilät), ohjaimet (7, 10, 11, 64, 91, 120, 121, 123), taivutus ja
tempomuutokset. Se soitetaan GM-pankilla, scifi-pankilla ja kaiulla, fantasy-, chiptune- ja popjazz-pankeilla, asetustiedostolla
(arpeggio, glide, sync, unison, wavetable, FM, jouset, modaalisynteesi, kielet, orkesterisetti), popsetillä ja ruututilassa, ja
lisäksi soitetaan `songs/merimies.mid`. Intel-Macilla tulos on tavu tavulta sama; muualla
sallitaan pieni ero (libm voi pyöristää toisin). Testi ohitetaan, jos python3:a tai
C-kääntäjää ei ole.

## C-päivitysten tuonti

1. `git log d78e251..main -- src tools` ja `git diff d78e251 main -- src/midisidious.c tools/mid2c.py`
   kertovat, mitä on muuttunut.
2. Siirrä muutos samannimiseen Rust-funktioon (taulukko yllä). Uusi soittimen kenttä:
   `inst.rs` (Instrument), `cfg.rs` (FLOAT_KEYS ja c_inst samalla pyöristyksellä kuin
   mid2c.py), `gm.rs` (oletukset) ja `mds.rs` (Voice ja note_on).
3. Lisää uusi ominaisuus `tests/vs_c.rs`:n testikappaleeseen tai asetuksiin.
4. `cargo test`, kunnes vertailu on taas tarkka, ja päivitä `PORTED_FROM` sekä tämä tiedosto.
