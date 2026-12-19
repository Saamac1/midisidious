/*
 * midisidious – MIDI-kappaleet chiptune-äänillä, ohjelmallisesti.
 *
 * Kappaleet ovat valmiiksi muunnettuja tapahtumalistoja (tools/mid2c.py:
 * MIDI -> C-data, ks. music.h). Soitin laskee äänet itse: pulssi (PWM:llä),
 * kolmio, saha, sini, kohina ja kohinasta ja pudottavista sävelistä lasketut
 * rummut. Suodatin omalla verhokäyrällään, detune, eksponentiaaliset
 * ADSR-verhokäyrät, vibrato, panorointi, taivutus, pitopedaali.
 * Ei riippuvuuksia (vain libm), ei muistinvarausta soiton aikana.
 *
 * Käyttö:  Mds m; mds_init(&m, 44100, 1); mds_play(&m, music_find("kappale"));
 *          for (…) { float l = 0, r = 0; mds_sample(&m, &l, &r); … }
 * Ei säieturvallinen: lukitse kutsut, jos soitat äänisäikeessä.
 */
#ifndef MIDISIDIOUS_H
#define MIDISIDIOUS_H

#include <stdint.h>

#define MDS_VOICES 40              /* samanaikaiset äänet (vanhin varastetaan) */

enum { MEV_OFF, MEV_ON, MEV_CC, MEV_BEND };          /* MusicEvent.type */
enum { MUS_PULSE, MUS_TRIANGLE, MUS_SAW, MUS_SINE, MUS_NOISE, MUS_DRUMS };   /* soittimen aalto */
enum { MUS_FILTER_NONE, MUS_FILTER_LOW, MUS_FILTER_HIGH, MUS_FILTER_BAND };  /* soittimen suodatin */

typedef struct {
    uint32_t ms;               /* aika kappaleen alusta */
    uint8_t  type, ch, a, b;   /* ON/OFF: a = nuotti, b = voimakkuus; CC: a = ohjain, b = arvo;
                                  BEND: a,b = 14-bittinen arvo (lsb, msb) */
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
} MusicInstrument;

typedef struct {
    const char       *name;    /* tiedostonimi ilman päätettä */
    const MusicEvent *ev;
    int               count;
    uint32_t          length_ms;
    float             volume;
    MusicInstrument   inst[16];   /* MIDI-kanavittain */
} MusicSong;

typedef struct { float b0, b1, b2, a1, a2, z1, z2; } MdsBiquad;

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
    float    gl, gr;
    uint32_t n, len, rel_n;
} MdsVoice;

typedef struct {
    int      rate;
    uint32_t rng;
    MdsVoice v[MDS_VOICES];
    const MusicSong *song;
    int      ev;
    uint64_t pos;                            /* näytteitä kappaleen alusta */
    float    gain, fade_step;                /* liukuva hiljennys */
    float    vol[16], expr[16], pan[16], bend[16];
    uint8_t  pedal[16];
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
