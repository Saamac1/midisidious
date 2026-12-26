# midisidious

MIDI-kappaleet chiptune-äänillä, kokonaan ohjelmallisesti. C99, vain libm,
ei muistinvarausta soiton aikana. Syntyi Kapteeni Aaltolan seikkailun
musiikkimoottoriksi.

- **Äänet:** pulssi (12,5/25/50 %, SID-tyylinen pulssinleveyden vaihtelu),
  kolmio, saha, sini ja kohina; PolyBLEP vähentää laskostumista.
- **Sointi:** suodatin (ali-, yli- tai kaistanpäästö, resonanssi) omalla
  verhokäyrällään, voimakkuus- ja sävelkorkeusseurannalla; detune (kaksi
  hieman epävireistä oskillaattoria); eksponentiaaliset decay ja release.
- **Alataajuudet:** sub-oskillaattori (sini oktaavia alempana), saturaatio
  (`drive`), koko kappaleen bassokorostus (`[song] bass`) ja bassorumpu,
  jossa on pitkä matala runko ja erillinen isku.
- **FM-synteesi** (2 operaattoria, OPL2-tyyli): modulaattori siirtää kantajan
  vaihetta, indeksillä oma verho ja voimakkuusseuranta, takaisinkytkentä.
  `wave = fm` on klassinen FM-sini; `fm_index` millä tahansa aallolla tekee
  SID–FM-hybridin (pulssi, saha, kolmio). Indeksi rajataan Carsonin
  säännöllä, joten korkeat nuotit eivät laskostu.
- **Elävät jouset:** ilmaisu (CC 11) avaa ja sulkee suodatinta jatkuvasti,
  hiljainen nuotti alkaa hitaammin, vibrato alkaa viiveellä, vaihtelee
  nuoteittain ja heiluttaa myös sävyä; jousen isku: sävel nousee paikalleen
  alakanttiin alkaen; jousiryhmä: vire vaeltaa hitaasti ja nuotit leviävät
  stereokuvaan. Toimii millä tahansa soittimella.
- **SID-temput:** rengasmodulaatio, hard sync pyyhkäisyllä, arpeggio
  (kanavan sointu vuorotellen yhdellä äänellä) ja glide.
- **Ruututila** (`[song] frame_rate = 50`): vibrato, PWM, tremolo, arpeggio,
  glide, suodattimen ja syncin pyyhkäisyt sekä rumpujen putoava sävel
  etenevät portaittain ruudun välein kuin C64-soittorutiinissa (60 = NTSC,
  100–200 = multispeed). `frame_events = 1` siirtää lisäksi nuotit ruutuihin.
  Kanava tai soitin voi jäädä tasaiseksi (`frame = 0`). Oletuksena pois.
- **Master-kaiku** (Freeverb): kanavakohtainen lähetys (`reverb`, CC 91),
  ei bassoa kaikuun (alle 200 Hz leikataan), stereo. Oletuksena pois;
  `[song] reverb = 0.3` kytkee. Puskurit ovat kiinteitä (noin 110 kt
  `Mds`-rakenteessa, mitoitettu 48 kHz:lle); `-DMDS_REVERB=0` jättää kaiun
  pois kokonaan.
- **Rummut** lasketaan kohinasta ja pudottavista sävelistä: bassorumpu,
  virveli, hi-hatit, symbaalit, ride, tomit ja taputus (GM-kanava 10
  ja GS-komennolla valitut rumpukanavat).
  GS-orkesterisetti (rumpukanavan soitin 49): patarummut 41–53 oikeilla
  sävelkorkeuksilla, konserttibassorumpu, -virveli ja -symbaalit,
  kastanjetit. Saman rummun uusi lyönti herättää soivan äänen uudelleen,
  joten pärinät eivät kuluta ääniä.
- **MIDI:** nuotit, voimakkuus (CC 7, 11), panorointi (CC 10), pitopedaali
  (CC 64), kaikulähetys (CC 91), kaikki pois (CC 120, 121, 123), taivutus (±2 puolisävelaskelta),
  tempomuutokset, soitinvaihdot kesken kappaleen (soivat nuotit jatkavat
  vanhalla soittimella). ADSR-verhokäyrät ja vibrato soittimittain. Attack nousee
  lineaarisesti, decay ja release laskevat eksponentiaalisesti -60 dB:iin
  annetussa ajassa.
- **Kappaleet** muunnetaan käännösvaiheessa C-dataksi (`tools/mid2c.py`),
  LZ-pakattuina; `music_init()` purkaa ne käynnistyksessä.

## Kääntäminen

    make                 # build/libmidisidious.a ja build/mdswav
    make test            # yksikkötestit (C ja Python)
    make kuuntele        # songs/merimies.mid WAV-tiedostoksi ja soitto (macOS: afplay)
    make kuuntele KAPPALE=nimi

Mikä tahansa MIDI suoraan WAV- tai MP3-tiedostoksi (asetukset luetaan
MIDIn vierestä, `KAPPALE.mid.cfg`):

    tools/render.py kappale.mid                  # -> kappale.wav
    tools/render.py kappale.mid --mp3            # -> kappale.mp3 (lame tai ffmpeg)
    tools/render.py kappale.mid -o ulos.mp3 --cfg oma.cfg --level 0.08
    tools/render.py kappale.mid --reverb 0.3 --room 0.8 --mp3   # kaiku; muut asetukset säilyvät
    tools/render.py kappale.mid --frame-rate 50 --frame-events  # C64-tyylinen ruututila
    tools/render.py kappale.mid --bank scifi     # äänipankki (tools/banks/scifi.cfg)
    make renderoi MIDI=kappale.mid ULOS=ulos.mp3

Tarvitaan C99-kääntäjä ja Python 3 (vain vakiokirjasto).

Samanaikaisia ääniä on 40 (`MDS_VOICES`, muutettavissa käännöksessä:
`-DMDS_VOICES=64`). Kun äänet loppuvat, varastetaan ensin hiljaisin jo
irrotettu nuotti, jolloin katkaisu osuu häivytyksen loppuun eikä napsahda.
Saman nuotin uusinta samalla kanavalla häivyttää edellisen äänen 5 ms:ssa ja
aloittaa uuden omaan ääneensä. Soittimen tai rumpusetin voi mykistää
asetuksella `volume = 0`.

Joka näytteen sini, tanh ja 2^x (oskillaattorit, LFO:t, saturaatio, rumpujen
verhot ja pudottavat sävelet, glide) lasketaan taulukoista lineaarisella
interpoloinnilla (`MDS_FAST_MATH`, 12 kt). Ero tarkkaan libm-laskentaan on
kuulumaton; `-DMDS_FAST_MATH=0` käyttää libm:ää, ja `make test` vertaa
molempia (`tests/test_fastmath.py`). Suodinkertoimet, wavetablet ja panorointi
lasketaan aina tarkasti.

Rummut: setin osilla on omat paikkansa stereokuvassa kanavan panoroinnin
ympärillä (hi-hat vasemmalla, ride ja konserttisymbaalit oikealla, tomit ja
patarummut sävelkorkeuden mukaan). Patarummussa on kalvon viisi osasäveltä
(1 : 1,5 : 1,74 : 2 : 2,25), iskussa painuva sävel ja huopakapulan tömähdys;
kova lyönti kirkastaa. Symbaaleissa on metallin resonanssit, konserttivirvelissä
jouset ja kalvon kaksi muotoa. Pärinässä uusi lyönti nousee soivasta tasosta
(ei napsua).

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

## Soittimet: KAPPALE.mid.cfg

Tiedosto on kappaleen vieressä. Sen aiempi nimi `KAPPALE.mid.himmeli.cfg` luetaan vielä, jos
uutta ei ole, ja työkalu varoittaa siitä.

Jokaisella kanavan ja soittimen yhdistelmällä on oma soitin, joten
soitinvaihdot kesken kappaleen kuuluvat. Oletus tulee General MIDI
-pankista, jonka jokainen soitin on tehty SID-tyyliin (`GM_FAMILY`,
`GM_TONE` ja `GM_PROGRAM` tiedostossa `tools/mid2c.py`):

- flyygeli kielisynteesillä: huopavasara, kaksi kieltä, basso soi pitkään ja diskantti lyhyesti.
  Jos asetukset tai pankki valitsevat aallon (`wave`), pohjana on SID-flyygeli
- orkesterisoittimet pehmeämmin: SID-flyygeli sahalla ja vasaraverholla (isku kirkas,
  sointi tummuu, kova lyönti kirkkaampi); oboe ja englannintorvi leveällä pulssilla,
  hiljaisella PWM:llä ja ilmaisulla; vaskipuhaltimet (trumpetti, pasuuna, tuuba,
  käyrätorvi) sahalla, loivalla resonanssilla ja maltillisella "bwaap"-iskulla,
  sordinotrumpetti leveällä pulssilla
- wavetable (34 aaltoa, 16-bittisinä noin 280 kt, `-DMDS_WAVETABLE=0` pois): urut (vetoaisa-, perkussio-, rock- ja kirkkourut, harmoni) rekisterien
  osasävelistä, kuoro (aa, oo, syntikkaääni, voice-lead) vokaalien formanteista;
  laulajat eri vireessä ja paikoissa
- SID + FM -hybridit (`GM_HYBRID`): runko SID-aallolla, FM moduloi sen vaihetta.
  Vain siellä, missä FM kuuluu: flyygeli, cembalo, clavinet, kitarat ja harppu
  saavat lyhyen FM-iskun (vasara, näppäys), bassot ja slapit napsun,
  trumpetti, pasuuna ja käyrätorvi voimakkuuden mukana kasvavan räikän,
  charang-lead takaisinkytketyn FM-iskun
- FM: sähköpianot (Rhodes, FM-piano), celesta, kellopeli, vibrafoni, marimba,
  putkikellot, kristalli ja kulkuset, FM-basso (syntikkabasso 2) ja vaskisektio
  (indeksi nousee attackin mukana)
- muut metallit (soittorasia, ksylofoni, kalimba …): rengasmodulaatio, jossa
  perussävel säilyy (`ring_mix`)
- bassot: pulssi tai saha, resonoiva suodatin verhokäyrällä, sub ja
  saturaatio; syntikkabassot klassisina SID-bassoina
- urut: sub ja detune, rock-urut leslie-tremololla; kirkkourut täyteläiset
- puhaltimet, kuorot ja padit: pulssinleveyden vaihtelu; klarinetti
  kanttina (parittomat yläsävelet)
- leadit: saha-lead syncillä, kvintti-lead rengasmodulaatiolla
- jouset ja jousiyhtyeet: ilmaisu ja voimakkuus kirkastavat, vibrato voimistuu
  viiveellä ja elää nuoteittain, isku nousee paikalleen, vire vaeltaa ja
  yhtyeet leviävät leveälle; Kuoleman viulu (fiddle) samoin; tremolojouset tremololla; pizzicato, harppu ja patarummut
  näppäiltyinä tai lyötyinä, vaikka GM laskee ne jousiin
- särökitarat saturaatiolla, cembalo ja clavinet kapealla pulssilla

MIDIn pankinvalintaa (CC 0/32) ei käytetä (äänipankki valitaan asetuksissa, ks. alla): GM-numeron variaatio soi GM-soittimena,
ja sen voi korjata osiolla `[program P]`. Kanava 10 on rummut, ja Rolandin
GS-komento (SysEx `40 1x 15`) voi tehdä rumpukanavan muistakin; rumpukanavan soitin valitsee
setin GS:n numeroin (33 = jazz, 41 = brush, 49 = orkesterisetti, muut = vakiosetti); `[10] kit = pop` valitsee popsetin.

Setit **jazz**, **brush** ja **pop** (taulukko `KIT_PART`): jazzissa pieni viritetty bassorumpu, korkea virveli ja ride,
jossa kuuluu kapulan piste ja soiva metalli. Brush on sama setti vispilöillä: 38 napautus, 39 läimäys, 40 pyöräytys.
Popissa bassorumpu on tiukka ja virveli syvä. Suljettu tai jalalla lyöty hi-hat (42, 44) katkaisee avoimen (46), ja mukana ovat
lyömäsoittimet (tamburiini, lehmänkello, bongot, congat, timbalet, agogo, shakerit, klaavit, puupalikat, triangeli).

### Äänipankit

GM-pankin päälle voi valita äänipankin: `[song] bank = scifi` (tai `fantasy`, `chiptune`, `popjazz`) koko kappaleelle,
`[N] bank = scifi` yhdelle kanavalle tai `render.py --bank scifi`. Pankki on samaa
INI-muotoa tiedostossa `tools/banks/NIMI.cfg`, mutta siinä on vain osiot `[DEFAULT]`,
`[program P]` ja `[10]`. Pankin `[DEFAULT]` on sen soittimien yhteinen pohja: soitin, jota pankissa ei
ole, soi GM-soittimena. Kappaleen omat asetukset voittavat pankin. `[10]`-osiossa on vain `kit`: rumpusetti,
jota käytetään, kun kappale ei valitse omaansa (soittimella 33, 41 tai 49 tai asetuksella `[10] kit`).

GM-pankin nimi on `gm`: `[song] bank = gm` tai `render.py --bank gm` soittaa kappaleen GM-soittimilla, ja
`[N] bank = gm` palauttaa yhden kanavan GM-soittimiin, vaikka kappaleella on muu pankki:

```ini
[song]
bank = scifi
[3]
bank = gm        # kanavan 3 jouset GM-pankista
```

Järjestys: GM-oletus < pankin `[DEFAULT]` < pankin `[program P]` < kappaleen osiot (alla).

**scifi** (`tools/banks/scifi.cfg`): Waldorf/PPG-tyyliset dronet, tasot GM:n mukaiset:

- padit 89–96 dronet: wavetable-sarjat vaeltavat hitaalla tai satunnaisella LFO:lla,
  unison 3–5 ääntä levällään, osassa tuulta (kohinakerros); aamunkoi (digi), lämmin kenttä
  (lasi), PPG-poly (pulssi), avaruuskuoro (vokaalit), kuitujouset, metallidrone, halo, PPG-pyyhkäisy
- efektit 97–104: kidesade, elokuvadrone, kristalli (FM-kello), ilmakehä, säteily (sync),
  muukalaiset (rengasmodulaatio), kaiut, telemetria (epäharmoninen FM, suodatin hyppii)
- leadit 81, 82, 85, 86: pulssilead, sync-pyyhkäisy, metallilead, vokooderi
- orkesteri avaruudessa: lasipiano (1), metalliurut (20), lasibasso (33), dronebassot (39–40),
  avaruusjouset GM-jousien pohjalta (41–45, 49–50), pisarat ja lasiharppu (46–47), avaruuskuoro (53),
  syntikkavaski (57–61), lasipuhaltimet (69–73)

**fantasy** (`tools/banks/fantasy.cfg`): keskiajan ja renessanssin soittimia, 72 kpl. GM-numero on lähin
nykysoitin, joten tavallinen kappale vaihtuu suoraan vanhoille soittimille:

- näppäillyt: luuttu (25), sitoli (26), vihuela (27), kantele (28), psalttari (46), goottilainen harppu (47),
  tromba marina (105), oud (106), gittern (107), jouhikantele (108), lyyra (109); bassot teorbi (33) ja bassoluuttu (34)
- vasarat ja koskettimet: dulcimer (1), hakkapelit (2), clavicytherium (7), klavikordi (8), santuuri (16)
- jouset: rebec (41), fiideli (42), gambat (43–44, 49–50), jouhikko (45), kansanviulu (111), kampiliira (22)
- puhaltimet: traverso (74), nokkahuilu (75), luuhuilu (78), gemshorn (80), skalmeija (69), pommeri (70),
  dulciaani (71), krummhorn (72), säkkipilli (110), sinkki (60), busine (57), sackbut (58), serpentti (59)
- urut ja laulu: portatiivi (17), positiivi (18), regaali (19), blockwerk (20), munkit (53–54), nunnat (55)
- kellot ja rummut: kirkonkello (15), cymbala (10), tiu'ut (113), alasin (115), nakkarat (48), sotarumpu (117)

**chiptune** (`tools/banks/chiptune.cfg`): C64:n, NESin ja Game Boyn sointi kaikille 128 soittimelle: pulssi, PWM,
kolmio, saha, kohina, SID-suodatin, rengasmodulaatio ja sync. Osa padeista ja jousista soittaa soinnun
arpeggiona. `frame_rate = 50` lisää soittorutiinin porrastuksen. Soittimet 7, 10, 13, 25, 31, 33–35 ja 47 ovat
täsmälleen ne, jotka olivat GM-oletuksina ennen kieli- ja modaalisynteesiä.

**popjazz** (`tools/banks/popjazz.cfg`): jazzklubin ja popstudion soittimia, 67 kpl:

- koskettimet: flyygeli ja poppiano kielisynteesillä (1–2), sähköflyygeli (3), honky-tonk (4), Rhodes-tyylinen (5) ja
  digitaalinen sähköpiano (6), clavinet (8), jazz- ja rock-urut leslie-huojunnalla (17–19), harmonikka, blueshuuliharppu
  ja bandoneon (22–24)
- kitarat ja bassot: nailon, teräs, orkesterikitara, chorus, funk, blues, särö (25–31); pystybasso (33), sormi ja plektra
  (34–35), nauhaton (36), slap (37–38), syntikkabassot (39–40), banjo (106)
- puhaltimet: trumpetti, pasuuna, tuuba (57–59), harmon-trumpetti (60), flyygelitorvi (61), big band -sektio (62),
  syntikkavasket (63–64), saksofonit (65–68), klarinetti (72), jazzhuilu, panhuilu, vihellys (74, 76, 79)
- mallet: vibrafoni, marimba, ksylofoni (12–14), kalimba (109)
- jouset ja laulu: viulu, sello, pizzicato (41, 43, 46), studiojouset (49–50), string machine (51–52), taustalaulu (53–54),
  jazzviulu (111)
- leadit ja padit: 81, 82, 88–92, 96
- rummut: popsetti, ellei kappale valitse omaansa; `[10] kit = standard` palauttaa vakiosetin

Pankki käyttää paljon unisonoa: jos tiheässä popsovituksessa äänet loppuvat, käännä `-DMDS_VOICES=64`:llä.

GM-oletuksista cembalo (7), nailonkitara (25), distortion (31), bassot 33–35 ja harppu (47) ovat näpättyjä
kieliä, ja kellopeli (10) ja marimba (13) modaalisynteesiä. Jos asetus vaihtaa niiden `wave`-aallon, näppäyksen
kohina jää pois.

### Asetustiedosto

MIDI-tiedoston viereen voi kirjoittaa INI-tiedoston, joka korvaa oletukset.
Osiot pienimmästä tärkeimpään (myöhempi voittaa):

| Osio | Koskee |
| --- | --- |
| `[DEFAULT]` | kaikkia kanavia paitsi rumpukanavia (10 ja GS-komennolla valitut) |
| `[program P]` | GM-soitinta P (1–128, esim. 49 = String Ensemble 1) kaikilla kanavilla paitsi 10 |
| `[N]` | kanavaa N (1–16), kaikkia sen soittimia |
| `[N program P]` | kanavaa N soittimella P |
| `[song]` | koko kappaletta (`volume`, `bass`, `reverb`, `room`, `damping`, `frame_rate`, `frame_events`, `bank`) |

```ini
[song]
volume = 0.8
bass = 4
reverb = 0.3
[DEFAULT]
release = 0.15
[1]
wave = pulse25
transpose = -12
vibrato = 15
pwm = 0.12
pwm_rate = 0.7
[2]
wave = saw
filter = low
cutoff = 600
resonance = 2
filter_env = 3
filter_decay = 0.25
detune = 12
[3]
wave = pulse25
transpose = -12
sub = 0.6
drive = 0.4
[4]
wave = saw
sync = 1.5
sync_env = 2
sync_decay = 0.25
glide = 0.05
[5]
wave = pulse12
arp = 25
[6]
# FM-sähköpiano: kirkas isku, joka pehmenee; kova lyönti kirkkaampi
wave = fm
fm_index = 0.5
fm_env = 2.7
fm_decay = 0.4
fm_vel = 2
# loiva alipäästö FM:n perään: ylin sähinä pois, isku säilyy
filter = low
cutoff = 3500
filter_key = 0.5
[7]
# SID–FM-hybridi: pulssi, jonka vaihetta FM heiluttaa (kellomainen, karhea)
wave = pulse25
fm_ratio = 3.5
fm_index = 1.2
[program 20]
# kirkkourut kaikilla kanavilla
detune = 10
[11 program 47]
# kanavan 11 harppu
wave = pulse25
[10]
kit = orchestra
```

| Avain | Arvo |
| --- | --- |
| `wave` | `pulse50` (= `square`), `pulse25`, `pulse12`, `triangle`, `saw`, `sine`, `fm` (sini kantajana FM:lle), `noise`, `drums` |
| `attack`, `decay`, `release` | sekunteja |
| `sustain` | taso 0–1 |
| `volume` | 0–4 (kanava tai `[song]`) |
| `pan` | -1 vasen … 1 oikea |
| `transpose` | puolisävelaskelia, -48…48 |
| `vibrato`, `vibrato_rate` | senttejä, Hz |
| `pwm`, `pwm_rate` | pulssinleveyden vaihtelu ± (0–0,45) ja nopeus (Hz), vain `pulse`-aalloilla; GM-lead-soittimilla oletuksena 0,15 / 0,8 Hz |
| `filter` | `none`, `low`, `high`, `band` |
| `cutoff` | rajataajuus, Hz (20–20000); C4:n kohdalla, jos `filter_key` > 0 |
| `resonance` | Q, 0,5–10 (0,707 = ei korostusta) |
| `filter_key` | 0–1: kuinka paljon rajataajuus seuraa sävelkorkeutta (1 = oktaavi oktaavilta) |
| `filter_env`, `filter_decay` | rajataajuus nuotin alussa oktaaveina (-8…8), laskee `cutoff`iin ajassa `filter_decay` (s) |
| `filter_vel` | oktaaveja lisää täydellä voimakkuudella (0–4): kovaa soitettu on kirkkaampi |
| `detune` | senttejä (0–100): kaksi oskillaattoria ±detune/2, leveämpi ääni (ei kohinalle) |
| `sub` | 0–1: siniaalto oktaavia alempana |
| `drive` | 0–1: tanh-saturaatio ennen suodatinta; tuo bassoon yläsäveliä, jotka kuuluvat pienistäkin kaiuttimista (GM-basso: 0,35) |
| `ring` | rengasmodulaatio (0–16): ääni kerrotaan kanttiaallolla, jonka taajuus on ring × sävel; metallinen, kellomainen (0 = ei) |
| `sync` | hard sync: 0 (ei) tai 1–16; oskillaattori soi sync × sävel ja nollautuu sävelen tahdissa: sävelkorkeus pysyy, sointi kiristyy |
| `sync_env`, `sync_decay` | syncin suhde nuotin alussa oktaaveina (-4…4), laskee `sync`iin ajassa `sync_decay` (s): klassinen sync-pyyhkäisy |
| `arp` | Hz (0–60): kanavan soivat nuotit (enintään 8) nousevassa järjestyksessä yhdellä äänellä; pitopedaali pitää nuotit mukana |
| `glide` | s (0–5): uusi nuotti liukuu kanavan edellisestä nuotista |
| `ring_mix` | 0–1: rengasmodulaation osuus; 1 = SID (perussävel katoaa), pienempi säilyttää perussävelen (kellot) |
| `tremolo`, `tremolo_rate` | voimakkuuden vaihtelu 0–1 ja nopeus (Hz) |
| `kit` | rumpukanavalla `standard`, `orchestra`, `jazz`, `brush` tai `pop` (oletus soittimen mukaan; muilla kanavilla ei vaikutusta) |
| `reverb` | 0–1: kanavan lähetys master-kaikuun; kerrotaan CC 91 / 127:llä (oletus 127). Oletus 0,5, bassot 0,2, yhtyeet 0,65, padit 0,75, rummut 0,25 |
| `reverb` (`[song]`) | 0–1: master-kaiun määrä (0 = pois). 0,3 ≈ -11 dB kuivan alapuolella: luonnollinen sali |
| `room`, `damping` (`[song]`) | 0–1: tilan koko (oletus 0,7) ja diskantin vaimeneminen hännässä (oletus 0,5) |
| `bass` (`[song]`) | dB (-12…12): koko kappaleen alataajuuksien korostus, low shelf 100 Hz |
| `frame_rate` (`[song]`) | Hz: ruututila, 0 = pois (oletus) tai 10–400 (50 PAL, 60 NTSC, 100–200 multispeed). Modulaatiot porrastuvat ruutuihin nuotin alusta; arpeggion askel on kokonainen määrä ruutuja (`arp = 50` ruudulla 50 = 1 ruutu/nuotti). ADSR pysyy tasaisena kuten SID:llä |
| `frame_events` (`[song]`) | 0/1: ruututilan kanavien nuotit ja ohjaimet seuraavaan ruutuun (ajoitus heittää enintään yhden ruudun); ruutua lyhyempi nuotti soi yhden ruudun |
| `frame` | 0/1: kanava tai soitin ruututilassa (oletus 1); `frame = 0` pitää esim. jouset tasaisina |
| `fm_index` | 0–20: FM:n modulaatioindeksi; mitä suurempi, sitä kirkkaampi (0 = ei FM:ää, oletus). Toimii kaikilla aalloilla paitsi kohinalla |
| `fm_ratio` | 0,0625–32: modulaattorin taajuus × sävel (oletus 1). Kokonaisluku harmoninen (basso, vaski, urut), muu epäharmoninen (kellot: 1,41, 3,5) |
| `fm_hz` | 0–8000 Hz: modulaattorin kiinteä taajuus, ohittaa `fm_ratio`n (0 = pois, oletus). Sointi muuttuu sävelen mukana: 1–15 huojunta, 20–80 murina, 100–500 epävireinen metalli, yli 1000 ja lyhyt `fm_env` = sama naksahdus koko asteikolla. |
| `decay_key` | 0–2: `decay` riippuu sävelestä, C4 = `decay`; 1 = puolittuu oktaavissa ylöspäin ja kaksinkertaistuu alaspäin (0 = pois). Kielille, kappaleille ja ADSR-decaylle |
| `fm_env`, `fm_decay` | -20–20 lisäindeksiä nuotin alussa, laskee ajassa 0–10 s (-60 dB, oletus 0,5). Positiivinen = kirkas isku (piano, basso), negatiivinen = indeksi nousee (vaski) |
| `fm_vel` | 0–10: lisäindeksiä täydellä voimakkuudella (kova lyönti kirkkaampi) |
| `fm_feedback` | 0–1: modulaattori moduloi itseään (sini -> saha, karheampi) |
| `filter_expr` | 0–4 oktaavia: ilmaisu (CC 11) liikuttaa rajataajuutta jatkuvasti; täysi ilmaisu = `cutoff`, hiljainen tummempi (crescendo avautuu) |
| `vel_attack` | 0–4: hiljainen nuotti alkaa hitaammin, attack × (1 + vel_attack · (1 − voimakkuus)) |
| `vibrato_delay` | s (0–5): vibrato alkaa nollasta ja voimistuu täyteen tässä ajassa |
| `vibrato_var` | 0–1: vibraton nopeus (±15 %), syvyys (±30 %) ja vaihe vaihtelevat nuoteittain; renderöinti toistuu silti samana |
| `vibrato_tone` | 0–4 oktaavia: vibrato heiluttaa myös rajataajuutta (kuin viulun kopan resonanssit); vaatii suodattimen |
| `wave = table`, `table` | wavetable-aalto: vokaalit `a`, `e`, `i`, `o`, `u` (formantit hertseinä: pysyvät paikallaan sävelen vaihtuessa), urkurekisterit `principal` (8'), `flute` (gedackt), `plenum` (8'–1'), `drawbar` (8' 4' 2⅔' 2' 1⅓' 1'), `reed` (trompette). Kaistarajattu puolen oktaavin tasoin, ei laskostu |
| `table2`, `morph` | toinen aalto (oletus sama) ja sekoitus 0–1 aallosta toiseen |
| `morph_env`, `morph_decay` | -1–1 lisäsekoitusta nuotin alussa, vaimenee ajassa 0–10 s (-60 dB, oletus 0,5): esim. perkussiourkujen isku tai u → a |
| `table = SARJA` | PPG-sarja: `vocal` (a e i o u), `digi` (osasävelkaista nousee pohjasta ylös), `metal` (harvat korkeat osasävelet kirkastuvat), `glass` (parittomat, kirkastuvat), `pulse` (pulssi 50 % → 5 %). `morph` 0–1 kulkee sarjan kuuden aallon kautta. Sarjan aallot myös erikseen: `digi1`…`digi6` jne. |
| `sweep` | 0 tai 1: `morph` kulkee kaikkien aaltojen `table`…`table2` kautta (oma sarja, esim. `table = o`, `table2 = digi3`); sarjan nimellä aina 1 |
| `mod_rate`, `mod_shape` | hidas modulaatio-LFO: 0–20 Hz (0 = pois), `sine` tai `random` (sujuva satunnainen: uusi piste joka jaksolla). Vaihe nuoteittain, joten sointujen sävelet liikkuvat eri tahdissa |
| `morph_lfo` | -1–1: LFO liikuttaa wavetable-sekoitusta (drone vaeltaa sarjassa) |
| `filter_lfo` | -4–4 oktaavia: LFO avaa ja sulkee suodatinta (tarvitsee `filter`in) |
| `unison`, `unison_detune`, `unison_width` | 1–7 ääntä nuottia kohden, vireet tasaisesti ±`unison_detune`/2 senttiä (0–100), stereoleveys 0–1; teho ennallaan. Jokainen ääni vie äänipaikan (40) |
| `noise` | 0–1: kohinaa ennen suodatinta (tuuli, suhina, puhallus); 1 ≈ aallon tasoinen |
| `wave = modal`, `material` | isku soittaa kappaleen ominaisvärähtelyt (4–12 resonaattoria). `bell`, `bar` (kellopeli), `coin`, `blade`, `wood` (marimba), `plank` (ovi, arkku), `glass`, `stone`. `decay` on pisimmän soinnin kesto (s) ja `noise` iskun rahina; `sustain`, `detune`, FM ja sync eivät vaikuta |
| `strike`, `hardness` | 0–0,5: iskukohta reunasta keskelle; 0–1: pehmeä nuija … kova metalli |
| `scatter` | 0–1: joka isku vähän eri paikkaan ja vireeseen, joten toisto ei kuulosta kopiolta |
| `creak`, `creak_var` | hankaus: nykäyksiä sekunnissa (0–2000, 0 = yksi isku) niin kauan kuin nuotti soi, ja niiden epätasaisuus 0–1. Noin 20–80 narisee, satoja kirskuu |
| `wave = string` | näppäilty kieli (Karplus–Strong). `decay` on perussävelen kesto (s), `strike` näppäilykohta (0,03 lähellä tallaa … 0,5 keskeltä), `hardness` kynnen terävyys, `noise` kohinan osuus näppäyksessä, `scatter` kohdan vaihtelu, `release` sammutus. `unison = 2` antaa parikielet. `sustain`, `detune`, `sub`, FM ja sync eivät vaikuta; `drive` ja suodatin toimivat. Kieliä soi yhtä aikaa enintään 32 (`MDS_STRINGS`, 8 kt kukin); parikieli ja oktaavikieli vievät kumpikin omansa |
| `damp`, `body`, `stiff`, `octave` | kieli, kaikki 0–1: ylä-äänten vaimeneminen (0 teräs … 1 suoli), kaikukopan resonanssit (luuttu, kitara) ja jäykkyys (ylä-äänet hieman yläkanttiin: cembalo, teräskielet) sekä oktaavia ylempänä soivan toisen kielen taso (cembalon 4'-äänikerta) |
| `drift` | senttejä (0–50): vire vaeltaa hitaasti ja satunnaisesti (0,6–1,4 Hz) nuoteittain, kuten jousiryhmän soittajien vireet |
| `spread` | 0–1: jokainen nuotti saa satunnaisen stereosijainnin panoroinnin ±spread ympäriltä: ryhmä levittyy |
| `scoop`, `scoop_time` | senttejä (0–100): sävel alkaa alakanttiin ja nousee paikalleen ajassa `scoop_time` (0–1 s, oletus 0,05) |

Tuntematon osio, avain tai arvo on käännösvirhe.

## Rakenne

    src/midisidious.h/.c   soitin: äänet, rummut, MIDI-tapahtumat, miksaus
    src/music.h/.c         kappaleiden purku (LZ) ja haku nimellä
    tools/mid2c.py         MIDI -> C-data (+ lz.py: pakkaaja)
    tools/mdswav.c         kappale WAV-tiedostoksi
    songs/                 esimerkki: "What Shall We Do with the Drunken Sailor" (kansanlaulu)
    tests/                 test_mds.c (soitin), test_tools.py (mid2c, LZ)
