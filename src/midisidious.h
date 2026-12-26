/*
 * midisidious – MIDI-kappaleet chiptune-äänillä, ohjelmallisesti.
 *
 * Kappaleet ovat valmiiksi muunnettuja tapahtumalistoja (tools/mid2c.py:
 * MIDI -> C-data, ks. music.h). Soitin laskee äänet itse: pulssi (PWM:llä),
 * kolmio, saha, sini, kohina ja kohinasta ja pudottavista sävelistä lasketut
 * rummut. Suodatin omalla verhokäyrällään, detune, sub-oskillaattori,
 * saturaatio, 2-operaattorinen FM (myös SID-aaltoihin), wavetable (kuoron
 * vokaalit ja urkurekisterit, kaistarajatut oktaavitasot), SID-temput
 * (rengasmodulaatio, hard sync, arpeggio, glide),
 * näpätyt kielet (Karplus–Strong), modaalisynteesi (kellot, puu, metalli, narina),
 * bassokorostus, soitinvaihdot kesken kappaleen, orkesterirumpusetti
 * (patarummut), master-kaiku, ruututila (SID-tyyliset porrastetut
 * modulaatiot), eksponentiaaliset ADSR-verhokäyrät, vibrato, panorointi,
 * taivutus, pitopedaali.
 * Ei riippuvuuksia (vain libm), ei muistinvarausta soiton aikana.
 *
 * Käyttö:  Mds m; mds_init(&m, 44100, 1); mds_play(&m, music_find("kappale"));
 *          for (…) { float l = 0, r = 0; mds_sample(&m, &l, &r); … }
 * Ei säieturvallinen: lukitse kutsut, jos soitat äänisäikeessä.
 */
#ifndef MIDISIDIOUS_H
#define MIDISIDIOUS_H

#include <stdint.h>

#ifndef MDS_VOICES
#define MDS_VOICES 40              /* samanaikaiset äänet (ensin hiljaisin häivytys varastetaan) */
#endif
#define MDS_ARP_NOTES 8            /* arpeggion nuotit kanavaa kohti */
#ifndef MDS_REVERB
#define MDS_REVERB 1               /* master-kaiku (noin 110 kt Mds-rakenteessa); 0 = ei kaikua */
#endif
#define MDS_REVERB_MAX_RATE 48000  /* kaikupuskurit mitoitettu tähän; suuremmalla taajuudella tila pienenee */
#ifndef MDS_WAVETABLE
#define MDS_WAVETABLE 1            /* wavetable-aallot (noin 280 kt staattisina, jaettu); 0 = saha */
#endif
#ifndef MDS_FAST_MATH
#define MDS_FAST_MATH 1            /* joka näytteen sini, tanh ja 2^x taulukoista (12 kt, ero kuulumaton); 0 = libm */
#endif
#define MDS_WT_TABLES 34           /* vokaalit a e i o u, urut: principal, flute, plenum, drawbar, reed;
                                      PPG-sarjat (6 aaltoa): digi, metal, glass, pulse */
#define MDS_WT_LEVELS 16           /* puolen oktaavin välein kaistarajatut tasot (A0:sta ylöspäin) */
#define MDS_WT_N 256               /* näytettä jaksossa */
#define MDS_RV_SIZE 27800          /* Freeverb: 2 × (8 kampaa + 4 all-passia) 48 kHz:llä */

enum { MEV_OFF, MEV_ON, MEV_CC, MEV_BEND, MEV_PROGRAM };   /* MusicEvent.type */
enum { MUS_PULSE, MUS_TRIANGLE, MUS_SAW, MUS_SINE, MUS_NOISE, MUS_DRUMS, MUS_TABLE, MUS_MODAL, MUS_STRING };   /* soittimen aalto */
enum { MUS_MAT_BELL, MUS_MAT_BAR, MUS_MAT_COIN, MUS_MAT_BLADE, MUS_MAT_WOOD, MUS_MAT_PLANK, MUS_MAT_GLASS,
       MUS_MAT_STONE, MUS_MATERIALS };                                      /* MUS_MODAL: värähtelevä kappale */
#ifndef MDS_STRINGS
#define MDS_STRINGS 32             /* samanaikaiset kielet (MUS_STRING), 8 kt kukin Mds-rakenteessa */
#endif
#define MDS_STRING_LEN 2048        /* viivelinja: matalin sävel on rate / 2040 (44,1 kHz:llä 21,6 Hz) */
#define MDS_MODES 12               /* modaalisynteesin resonaattoreita ääntä kohti enintään */
enum { MUS_FILTER_NONE, MUS_FILTER_LOW, MUS_FILTER_HIGH, MUS_FILTER_BAND };  /* soittimen suodatin */
enum { MUS_KIT_STANDARD, MUS_KIT_ORCHESTRA, MUS_KIT_JAZZ, MUS_KIT_BRUSH, MUS_KIT_POP };   /* rumpusetti (MUS_DRUMS) */

typedef struct {
    uint32_t ms;               /* aika kappaleen alusta */
    uint8_t  type, ch, a, b;   /* ON/OFF: a = nuotti, b = voimakkuus; CC: a = ohjain, b = arvo;
                                  BEND: a,b = 14-bittinen arvo (lsb, msb);
                                  PROGRAM: a = indeksi MusicSong.prog-taulukkoon */
} MusicEvent;

typedef struct {
    uint8_t wave;              /* MUS_* */
    float   pw;                /* pulssin leveys (MUS_PULSE) */
    float   attack, decay, sustain, release;   /* s, s, taso 0..1, s */
    float   volume, pan;       /* pan -1 vasen .. 1 oikea */
    float   vib_rate, vib_cents;
    int     transpose;         /* puolisävelaskelia */
    float   pwm, pwm_rate;     /* pulssinleveyden vaihtelu (±, kolmio-LFO, Hz) – SID-tyyliin */
    uint8_t filter;            /* MUS_FILTER_* */
    float   cutoff, resonance; /* rajataajuus (Hz) ja Q */
    float   filter_key;        /* 0..1: rajataajuus seuraa sävelkorkeutta (1 = täysin, C4 = cutoff) */
    float   filter_env;        /* oktaaveja: rajataajuus nuotin alussa, laskee cutoffiin … */
    float   filter_decay;      /* … tässä ajassa (s, -60 dB) */
    float   filter_vel;        /* oktaaveja lisää täydellä voimakkuudella */
    float   detune;            /* senttejä: toinen oskillaattori, ±detune/2 (0 = yksi) */
    float   sub;               /* 0..1: siniaalto oktaavia alempana */
    float   drive;             /* 0..1: tanh-saturaatio ennen suodatinta (yläsävelet bassoon) */
    float   ring;              /* rengasmodulaatio: kantti taajuudella ring × sävel (0 = ei) */
    float   sync;              /* hard sync: oskillaattori sync × sävel, nollautuu sävelen tahdissa (0 = ei) */
    float   sync_env;          /* oktaaveja: syncin suhde nuotin alussa, laskee syncin … */
    float   sync_decay;        /* … tässä ajassa (s, -60 dB) */
    float   arp;               /* Hz: kanavan soivat nuotit vuorotellen yhdellä äänellä (0 = ei) */
    float   glide;             /* s: liuku kanavan edellisestä nuotista (0 = ei) */
    uint8_t kit;               /* MUS_KIT_*: rumpusetti, vain MUS_DRUMS */
    float   tremolo, tremolo_rate;   /* voimakkuuden vaihtelu 0..1 ja nopeus (Hz) */
    float   ring_mix;          /* 0..1: rengasmodulaation osuus (1 = vain moduloitu, SID) */
    float   reverb;            /* 0..1: lähetys master-kaikuun (kerrotaan CC 91 / 127:llä) */
    uint8_t frame_off;         /* 1 = ei ruututilaa: modulaatiot tasaisina, vaikka kappaleessa on frame_rate */
    float   fm_ratio;          /* FM: modulaattorin taajuus × sävel (ei-kokonaisluku = kellot) */
    float   fm_index;          /* modulaatioindeksi (0 = ei FM:ää) */
    float   fm_env, fm_decay;  /* lisäindeksiä nuotin alussa, laskee tässä ajassa (s, -60 dB); < 0: nousee */
    float   fm_vel;            /* lisäindeksiä täydellä voimakkuudella */
    float   fm_feedback;       /* 0..1: modulaattori itseensä (sini -> saha) */
    float   filter_expr;       /* oktaaveja: CC 11 liikuttaa rajataajuutta (hiljainen ilmaisu tummempi) */
    float   vel_attack;        /* hiljainen nuotti alkaa hitaammin: attack × (1 + vel_attack·(1 − voimakkuus)) */
    float   vibrato_delay;     /* s: vibrato alkaa nollasta ja voimistuu täyteen tässä ajassa */
    float   vibrato_var;       /* 0..1: vibraton nopeus, syvyys ja vaihe vaihtelevat nuoteittain */
    float   vibrato_tone;      /* oktaaveja: vibrato heiluttaa myös rajataajuutta (kopan resonanssit) */
    float   scoop, scoop_time; /* senttejä: sävel alkaa alakanttiin ja nousee paikalleen tässä ajassa (s) */
    float   drift;             /* senttejä: vire vaeltaa hitaasti ja satunnaisesti (jousiryhmä) */
    float   spread;            /* 0..1: nuottikohtainen satunnainen stereosijainti panoroinnin ympärillä */
    uint8_t table, table2;     /* MUS_TABLE: aalto ja toinen aalto, johon liu'utaan (0..MDS_WT_TABLES-1) */
    float   morph;             /* 0..1: sekoitus table -> table2 */
    float   morph_env, morph_decay;   /* -1..1: lisäsekoitus nuotin alussa, vaimenee ajassa (s) */
    uint8_t sweep;             /* 1: morph kulkee kaikkien aaltojen table..table2 kautta (PPG-sarja) */
    float   mod_rate;          /* Hz: hidas modulaatio-LFO (0 = pois) */
    uint8_t mod_shape;         /* 0 sini, 1 sujuva satunnainen */
    float   morph_lfo, filter_lfo;   /* LFO:n syvyys: sekoitukseen (-1..1), rajataajuuteen (oktaaveja) */
    uint8_t unison;            /* 1..7 ääntä nuottia kohden */
    float   unison_detune, unison_width;   /* senttejä reunimmaisten välillä ±, stereoleveys 0..1 */
    float   noise;             /* 0..1: kohinaa ennen suodatinta (tuuli, suhina); MUS_MODAL: iskun kohina */
    /* MUS_MODAL: isku tai hankaus soittaa kappaleen ominaisvärähtelyt. decay = pisimmän soinnin
       kesto (s, -60 dB); sustain, detune, pulssi, FM ja sync eivät vaikuta */
    uint8_t material;          /* MUS_MAT_* */
    float   strike;            /* 0..0,5: iskukohta reunasta keskelle (mitkä värähtelyt heräävät) */
    float   hardness;          /* 0..1: pehmeä nuija .. kova metalli (kosketuksen kesto 8 .. 0,1 ms) */
    float   scatter;           /* 0..1: joka isku vähän eri paikkaan ja eri vireeseen */
    /* MUS_STRING (Karplus–Strong): decay = perussävelen kesto (s), strike = näppäilykohta,
       hardness = kynnen tai plektran terävyys, noise = kohinan osuus näppäyksessä, scatter = kohdan vaihtelu */
    float   creak, creak_var;  /* Hz: hankaus, nykäyksiä sekunnissa nuotin ajan (0 = yksi isku); 0..1 epätasaisuus */
    float   damp;              /* MUS_STRING 0..1: ylä-äänet vaimenevat nopeammin (0 teräs .. 1 suoli) */
    float   body;              /* MUS_STRING 0..1: kaikukopan resonanssit */
    float   stiff;             /* MUS_STRING 0..1: jäykkyys, ylä-äänet hieman yläkanttiin (teräs, cembalo) */
    float   octave;            /* MUS_STRING 0..1: toinen kieli oktaavia ylempänä (cembalon 4', luutun bassoparit) */
    float   fm_hz;             /* FM: modulaattorin kiinteä taajuus (Hz), ohittaa fm_ration; 0 = seuraa säveltä */
    float   decay_key;         /* 0..2: decay lyhenee korkeilla ja pitenee matalilla sävelillä (1 = puolittuu
                                  oktaavissa, C4 = decay) */
} MusicInstrument;

typedef struct {
    const char       *name;    /* tiedostonimi ilman päätettä */
    const MusicEvent *ev;
    int               count;
    uint32_t          length_ms;
    float             volume;
    MusicInstrument   inst[16];   /* MIDI-kanavittain kappaleen alussa */
    float             bass;       /* dB: alataajuuksien korostus (low shelf, 100 Hz), 0 = ei */
    const MusicInstrument *prog;  /* soitinvaihtojen (MEV_PROGRAM) soittimet */
    int               nprog;
    float             reverb;     /* 0..1: master-kaiun määrä (0 = pois) */
    float             room, damping;   /* 0..1: tilan koko, diskantin vaimeneminen */
    float             frame_rate; /* Hz: ruututila, modulaatiot porrastuvat kuin C64-soittorutiinissa (0 = pois) */
} MusicSong;

typedef struct { float b0, b1, b2, a1, a2, z1, z2; } MdsBiquad;

typedef struct {                             /* master-kaiku (Freeverb) */
#if MDS_REVERB
    float    buf[MDS_RV_SIZE];
#endif
    uint32_t off[24], len[24], pos[24];      /* 0–7 kammat L, 8–15 kammat R, 16–19 / 20–23 all-passit */
    float    filt[16];                       /* kampojen vaimennussuodattimet */
    float    fb, damp, wet;
    MdsBiquad hp;                            /* kaikuun ei bassoa (alle 200 Hz) */
    uint32_t silent;                         /* näytteitä hiljaisena: kappale loppuu, kun kaiku on vaiennut */
    uint8_t  on;
} MdsReverb;

typedef struct {
    uint8_t  active, wave, filtered, perc;   /* perc: rumpu (lyhyt isku), muuten ADSR */
    uint8_t  gate, held, note, ch;
    float    f0, f1, fdur, fbase;            /* taajuus, liu'un kohde ja kesto, taivuttamaton */
    float    lfo_rate, lfo_depth;            /* vibrato (Hz) */
    float    ph, pw, pwm, pwm_rate;
    MdsBiquad flt;
    float    ph2, det;                       /* detune: toisen oskillaattorin vaihe, taajuussuhde */
    float    peak, attack, decay, sustain, release, vel;
    float    env, k_dec, k_rel;              /* verhokäyrä: taso ja eksponentiaaliset kertoimet */
    uint8_t  stage;                          /* 0 attack, 1 decay/sustain (gate päällä) */
    uint8_t  ftype;                          /* MUS_FILTER_* (soittimen suodatin) */
    float    fc_base, fc_env, fc_dec, q;     /* rajataajuus ilman verhoa, verhon oktaavit ja kesto (s), Q */
    float    pm, pm2, pr, psub;              /* syncin isäntävaiheet, renkaan ja subin vaiheet */
    float    sub, drive, dnorm, ring;        /* sub-taso, saturaation vahvistus ja normitus, rengassuhde */
    float    sync, sync_env, sync_dec, sync_r;   /* syncin suhde, verho (okt, s) ja nykyinen suhde */
    float    gl_oct, glide;                  /* glide: lähtö oktaaveina kohteesta, kesto (s) */
    int8_t   transpose;
    uint8_t  arp, arp_note;                  /* arpeggioääni ja sen soiva nuotti */
    float    arp_rate;                       /* Hz */
    float    trem, trem_rate, ring_mix;      /* tremolo (syvyys, Hz), rengasmodulaation osuus */
    uint8_t  comp;                           /* rummun osa (note = rummun nuotti): uudelleenlyönti */
    uint8_t  framed, fedge;                  /* ruututilassa; ruutu vaihtui tällä näytteellä */
    uint32_t frames;                         /* ruutuja nuotin alusta */
    float    tq;                             /* porrastettu aika (s) = frames / frame_rate */
    uint8_t  fm;                             /* FM käytössä */
    float    pfm, fm_y1, fm_y2;              /* modulaattorin vaihe ja kaksi edellistä arvoa (takaisinkytkentä) */
    float    fm_hz;                          /* modulaattorin kiinteä taajuus (Hz), 0 = fm_ratio */
    float    fm_ratio, fm_base, fm_envi, fm_dec, fm_fb, fm_imax, fm_i;   /* nykyinen indeksi fm_i */
    float    fc_expr, vib_delay, vib_tone, lfo_ph;   /* jouset: ilmaisu -> suodatin, vibraton nousu ja vaihe */
    float    p0;                             /* rummun uudelleenlyönti: taso, josta nousu alkaa */
    float    pk_key, pk_l2;                  /* välimuisti: peak ja log2(lattia / peak) (rummun verho) */
    float    sw_f0, sw_f1, sw_l2;            /* välimuisti: f0, f1 ja log2(f1 / f0) (pudottava sävel) */
    const int16_t *wta, *wtb, *wtc, *wtd;    /* wavetable: aalto 1 tasot l, l+1; aalto 2 tasot l, l+1 */
    float    wga, wgb, wgc, wgd;             /* ja niiden kertoimet */
    float    wt_lf, wt_m;                    /* tasojen välinen ja aaltojen välinen sekoitus */
    uint8_t  wt_sweep;                       /* sekoitus kulkee aaltojen wt1..wt2 kautta */
    float    mod_rate, mod_ph, mod_a, mod_b, mod_val, mod_morph, mod_flt;   /* hidas LFO */
    uint8_t  mod_shape;
    int32_t  mod_k;                          /* satunnaisen LFO:n jakso */
    float    noise;                          /* kohinakerros */
    float    wt_morph, wt_menv, wt_mdec;     /* sekoituksen perusarvo, alun lisä ja sen kesto */
    uint8_t  wt1, wt2;                       /* aaltojen numerot */
    uint8_t  retired;                        /* saman nuotin uusinta: häivytetään, ei enää nuotin omistaja */
    float    scoop_oct, scoop_t;             /* jousen isku: alkuvire (okt) ja nousun kesto (s) */
    float    dr_cents, dr_rate, dr_a, dr_b, dr_mul;   /* vireen vaellus: laajuus, nopeus, pisteet, kerroin */
    int32_t  dr_k;                           /* vaelluksen nykyinen jakso */
    /* modaalisynteesi: y = c1·y1 + c2·y2 + g·heräte */
    uint8_t  nmode, material;
    float    md_c1[MDS_MODES], md_c2[MDS_MODES], md_g[MDS_MODES], md_y1[MDS_MODES], md_y2[MDS_MODES];
    float    md_amp[MDS_MODES], md_tune[MDS_MODES];   /* taso ja vire (scatter mukana) */
    float    md_f, md_t60;                   /* taajuus, jolle kertoimet on laskettu; soinnin kesto (s) */
    uint32_t ex_n, ex_len, ex_next;          /* heräte: kulunut ja koko kesto, seuraava nykäys (näyte) */
    float    ex_amp, ex_noise, nz;           /* nykäyksen voima, iskun kohina ja sen taso nyt */
    float    creak, creak_var, creak_a, creak_b;   /* hankaus: nopeus ja sen vaellus (okt) */
    /* kieli: viivelinja, silmukan alipäästö ja murto-osaviive (all-pass) */
    uint8_t  line;                           /* 1..MDS_STRINGS, 0 = ei linjaa */
    uint32_t ks_pos, ks_len;
    float    ks_g, ks_s, ks_c, ks_x1, ks_ax, ks_ay, ks_damp, ks_body;
    float    ks_stiff, ks_d, ks_dx[4], ks_dy[4];   /* jäykkyys: 4 all-passia silmukassa */
    float    gl, gr;
    uint32_t n, len, rel_n;
} MdsVoice;

typedef struct {
    int      rate;
    float    inv_rate;                       /* 1 / rate: joka näytteen jakolaskut kertolaskuiksi */
    uint32_t rng;
    MdsVoice v[MDS_VOICES];
    const MusicSong *song;
    int      ev;
    uint64_t pos;                            /* näytteitä kappaleen alusta */
    float    gain, fade_step;                /* liukuva hiljennys */
    float    vol[16], expr[16], pan[16], bend[16];
    uint8_t  pedal[16];
    float    last_f[16];                     /* kanavan edellisen nuotin taajuus (glide) */
    uint8_t  arp_n[16], arp_note[16][MDS_ARP_NOTES], arp_down[16][MDS_ARP_NOTES];   /* arpeggio */
    MdsBiquad shelf[2];                      /* kappaleen bassokorostus, L ja R */
    const MusicInstrument *inst[16];         /* kanavan nykyinen soitin (soitinvaihdot) */
    float    dvel, dpan;                     /* lyönnin voimakkuus 0..1 (kirkkaus) ja setin osan paikka */
    uint8_t  dnote, dcomp;                   /* lyötävä rumpu ja sen seuraava osa */
    float    rvcc[16];                       /* CC 91 / 127: kanavan kaikulähetyksen kerroin */
    MdsReverb rv;
    float    line[MDS_STRINGS][MDS_STRING_LEN];   /* kielten viivelinjat */
    float    frame_len, frame_acc;           /* ruututila: näytteitä ruudussa, kertymä */
} Mds;

void mds_init(Mds *m, int rate, uint32_t seed);
/* Aloittaa kappaleen alusta (0 = hiljaisuus). */
void mds_play(Mds *m, const MusicSong *song);
/* fade_sec <= 0: heti, muuten liukuva hiljennys. */
void mds_stop(Mds *m, float fade_sec);
int  mds_playing(const Mds *m);
int  mds_voices(const Mds *m);
/* Yksi stereonäyte: lisää arvon *l:ään ja *r:ään (kappaleen volume ja hiljennys mukana).
 * Tyypillinen taso on noin ±10; skaalaa omalla kertoimella (esim. 0,1). */
void mds_sample(Mds *m, float *l, float *r);
/* frames stereonäytettä lomitettuna (L, R, …) kertoimella level, leikattuna -1..1. */
void mds_render(Mds *m, float *out, int frames, float level);

#endif
