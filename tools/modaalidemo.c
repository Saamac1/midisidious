/* modaalidemo – modaalisynteesin (MUS_MODAL) ja kielten (MUS_STRING, KOKEILU) ääninäytteet WAV-tiedostoiksi.
 *   build/modaalidemo KANSIO        (make modaali: build/modaali/) */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "midisidious.h"

#define RATE 44100
enum { MAXEV = 160, MAXSEC = 14 };
static Mds mds;
static float buf[RATE * MAXSEC * 2];
static MusicEvent ev[MAXEV];
static MusicSong song;
static int nch;

static void begin(float reverb)
{
    memset(&song, 0, sizeof song);
    song.name = "demo"; song.ev = ev; song.volume = 1;
    song.reverb = reverb; song.room = .6f; song.damping = .5f;
    nch = 0;
}

/* soitin seuraavalle kanavalle; palauttaa kanavan */
static int inst(int mat, float decay, float hardness, float strike, float scatter, float noise, float volume)
{
    MusicInstrument *in = &song.inst[nch];
    in->wave = MUS_MODAL; in->material = (uint8_t)mat;
    in->decay = decay; in->sustain = 1; in->release = decay;
    in->volume = volume; in->reverb = .5f; in->ring_mix = 1; in->unison = 1;
    in->strike = strike; in->hardness = hardness; in->scatter = scatter; in->noise = noise;
    return nch++;
}

/* hankaava soitin: nykäyksiä sekunnissa, epätasaisuus, voimistuminen ja vaimeneminen (s) */
static int rub(int mat, float decay, float hardness, float creak, float var, float attack, float release, float volume)
{
    int c = inst(mat, decay, hardness, .3f, .3f, .03f, volume);
    song.inst[c].creak = creak; song.inst[c].creak_var = var;
    song.inst[c].attack = attack; song.inst[c].release = release;
    return c;
}

/* kieli: soinnin kesto, näppäilykohta, terävyys, ylä-äänten vaimennus, koppa, sammutus (s), taso */
static int pluck(float decay, float strike, float hardness, float damp, float body, float release, float volume)
{
    int c = inst(0, decay, hardness, strike, .15f, .06f, volume);
    song.inst[c].wave = MUS_STRING; song.inst[c].damp = damp; song.inst[c].body = body;
    song.inst[c].release = release;
    return c;
}

static void put(uint32_t ms, int type, int ch, int a, int b)
{
    int i = song.count++;
    for (; i > 0 && ev[i - 1].ms > ms; i--) ev[i] = ev[i - 1];
    ev[i] = (MusicEvent){ ms, (uint8_t)type, (uint8_t)ch, (uint8_t)a, (uint8_t)b };
}
static void hit(uint32_t ms, int ch, int note, int vel) { put(ms, MEV_ON, ch, note, vel); }
static void hold(uint32_t ms, uint32_t len, int ch, int note, int vel)
{
    put(ms, MEV_ON, ch, note, vel);
    put(ms + len, MEV_OFF, ch, note, 0);
}

/* n nuottia välein step, jokainen soi len ms */
static void run(uint32_t at, uint32_t step, uint32_t len, int ch, const int *notes, int n, int vel)
{
    for (int i = 0; i < n; i++)
        if (notes[i]) hold(at + (uint32_t)i * step, len, ch, notes[i], vel - (i % 2) * 12);
}
/* sointu kieli kerrallaan (rasgueado) */
static void strum(uint32_t at, uint32_t len, int ch, const int *notes, int n, int gap, int vel)
{
    for (int i = 0; i < n; i++) hold(at + (uint32_t)(i * gap), len, ch, notes[i], vel);
}
/* harppunäyte: G–C "ta-daa" ja murtosointu ylös */
static void harp(int c)
{
    static const int UP[] = { 48, 55, 60, 64, 67, 72, 76, 79, 84 };
    hold(0, 1500, c, 67, 85); hold(230, 1500, c, 72, 110); hold(230, 1500, c, 60, 80);
    run(1900, 110, 2600, c, UP, 9, 95);
}

static void put16(FILE *f, int v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }
static void put32(FILE *f, long v) { put16(f, (int)(v & 0xFFFF)); put16(f, (int)((v >> 16) & 0xFFFF)); }

static int end(const char *dir, const char *name)
{
    char path[512];
    int n = 0, max = RATE * MAXSEC;
    float peak = 0;
    memset(buf, 0, sizeof buf);
    mds_init(&mds, RATE, 7);
    mds_play(&mds, &song);
    while (n < max && mds_playing(&mds)) { mds_sample(&mds, &buf[2 * n], &buf[2 * n + 1]); n++; }
    for (int i = 0; i < 2 * n; i++) if (fabsf(buf[i]) > peak) peak = fabsf(buf[i]);
    snprintf(path, sizeof path, "%s/%s.wav", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return 1; }
    fwrite("RIFF", 1, 4, f); put32(f, 36 + n * 4L); fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16); put16(f, 1); put16(f, 2); put32(f, RATE); put32(f, RATE * 4L); put16(f, 4); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, n * 4L);
    for (int i = 0; i < 2 * n; i++) put16(f, (int)lrintf(buf[i] * (.8f / peak) * 32767.0f));
    fclose(f);
    printf("%-14s %5.2f s  huippu %.2f\n", name, (double)n / RATE, peak);
    return 0;
}

int main(int argc, char **argv)
{
    const char *d = argc > 1 ? argv[1] : ".";
    int a, b, c, err = 0;

    begin(.12f);                                     /* kolikko: kilahdus, sitten pomput pöydällä */
    a = inst(MUS_MAT_COIN, .9f, .95f, .3f, .5f, .05f, 1);
    b = inst(MUS_MAT_PLANK, .07f, .6f, .3f, .4f, .05f, .5f);
    hit(0, a, 104, 110);
    static const int BOUNCE[] = { 520, 760, 920, 1030, 1105, 1155, 1190, 1215 };
    for (int i = 0; i < 8; i++) { hit((uint32_t)BOUNCE[i], a, 104, 88 - 9 * i); hit((uint32_t)BOUNCE[i], b, 62, 80 - 8 * i); }
    err |= end(d, "1-kolikko");

    begin(.12f);                                     /* sama kolikko kuudesti: hajonta tekee joka iskusta oman */
    a = inst(MUS_MAT_COIN, .6f, .95f, .3f, 1, .05f, 1);
    for (int i = 0; i < 6; i++) hit((uint32_t)(i * 350), a, 104, 100);
    err |= end(d, "2-kolikko-toisto");

    /* miekka: terät yhteen, terä liukuu */
    begin(.2f);
    a = inst(MUS_MAT_BLADE, 1.8f, 1, .27f, .4f, .12f, 1);
    b = inst(MUS_MAT_BLADE, 1.4f, 1, .41f, .4f, .08f, .8f);
    c = rub(MUS_MAT_BLADE, .7f, 1, 900, .8f, .03f, .3f, .3f);
    song.inst[c].noise = .01f;
    hit(0, a, 86, 120); hit(9, b, 91, 110);
    hit(900, b, 91, 120); hit(906, a, 86, 105);
    hold(930, 380, c, 93, 100);
    err |= end(d, "3-miekka");

    /* arkku: salpa, kuiva narina, kansi */
    begin(.15f);
    a = inst(MUS_MAT_BAR, .12f, .95f, .4f, .5f, .3f, .5f);
    b = rub(MUS_MAT_PLANK, .028f, .95f, 42, .9f, .12f, .03f, 1.3f);
    song.inst[b].reverb = 0; song.inst[b].noise = 0;
    c = inst(MUS_MAT_PLANK, .3f, .35f, .3f, .3f, .15f, 1.3f);
    hit(0, a, 79, 100); hit(70, a, 74, 80); hit(75, c, 50, 50);
    hold(330, 1050, b, 80, 105);
    hit(1450, c, 40, 120); hit(1540, c, 43, 55); hit(1545, a, 72, 45);
    err |= end(d, "4-arkku");

    /* ovi: kaksi kuivaa narinaa ja kiinni */
    begin(.15f);
    a = rub(MUS_MAT_PLANK, .025f, .95f, 75, 1, .2f, .03f, 1);
    song.inst[a].reverb = 0; song.inst[a].noise = 0;
    c = inst(MUS_MAT_PLANK, .4f, .3f, .35f, .2f, .12f, 1.6f);
    hold(0, 900, a, 85, 90); hold(1050, 1100, a, 82, 110);
    hit(2350, c, 36, 125); hit(2375, c, 43, 80);
    err |= end(d, "5-ovi");

    begin(.3f);                                      /* laivan kello: kaksi parilyöntiä */
    a = inst(MUS_MAT_BELL, 5, .75f, .3f, .1f, .03f, 1);
    hit(0, a, 74, 110); hit(420, a, 74, 95); hit(1700, a, 74, 112); hit(2120, a, 74, 95);
    err |= end(d, "6-laivakello");

    begin(.12f);                                     /* lasi, kivi, puu, levy: neljä materiaalia peräkkäin */
    a = inst(MUS_MAT_GLASS, 1.2f, .8f, .3f, .2f, .02f, 1);
    b = inst(MUS_MAT_STONE, .16f, .9f, .3f, .6f, .25f, 1.2f);
    c = inst(MUS_MAT_WOOD, .35f, .6f, .3f, .2f, .05f, 1);
    int e = inst(MUS_MAT_BLADE, 2.5f, .6f, .35f, .2f, .1f, 1);
    hit(0, a, 88, 100); hit(300, a, 91, 80);
    hit(1500, b, 77, 110); hit(1680, b, 72, 90); hit(1800, b, 80, 60);
    hit(2500, c, 67, 100); hit(2700, c, 67, 80);
    hit(3400, e, 52, 115);
    err |= end(d, "7-materiaalit");

    begin(.25f);                                     /* soittimina: marimba säestää, kellopeli soittaa */
    a = inst(MUS_MAT_WOOD, .9f, .45f, .4f, .1f, 0, 1.1f);
    b = inst(MUS_MAT_BAR, 2, .75f, .3f, .05f, 0, .6f);
    static const int LOW[] = { 48, 55, 60, 64, 67, 64, 60, 55, 43, 50, 55, 59, 62, 59, 55, 50, 48, 55, 60, 64, 67 };
    for (int i = 0; i < 21; i++) hit((uint32_t)(i * 180), a, LOW[i], 85 + (i % 4 ? 0 : 20));
    hit(0, b, 79, 95); hit(720, b, 84, 105); hit(1440, b, 83, 90); hit(1800, b, 81, 85); hit(2160, b, 79, 95);
    hit(2880, b, 79, 90); hit(3240, b, 84, 110); hit(3240, b, 88, 90);
    err |= end(d, "8-marimba-kellopeli");

    static const MusicInstrument OLD_HARP =           /* mid2c:n GM 47 vertailuksi */
        {MUS_TRIANGLE, 0.500f, 0.0020f, 1.2000f, 0.000f, 0.3000f, 0.500f, 0.000f, 5.50f, 0.0f, 0, 0.000f, 0.00f, MUS_FILTER_NONE, 1800.0f, 0.700f, 0.700f, 0.500f, 0.3000f, 1.000f, 0.00f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.3000f, 0.00f, 0.0000f, MUS_KIT_STANDARD, 0.000f, 5.00f, 1.000f, 0.500f, 0, 2.0000f, 0.000f, 0.600f, 0.0500f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.00f, 0.050f, 0.00f, 0.000f, 0, 0, 0.000f, 0.000f, 0.500f, 0, 0.000f, 0, 0.000f, 0.000f, 1, 0.00f, 0.000f, 0.000f, 0, 0.300f, 0.600f, 0.000f, 0.00f, 0.500f, 0.500f, 0.000f};
    begin(.25f);
    song.inst[0] = OLD_HARP;
    harp(0);
    err |= end(d, "9-harppu-vanha");
    for (int k = 0; k < 2; k++) {                    /* harppu: pitkä sointi, heleä näppäily; b kirkkaampi */
        begin(.25f);
        a = pluck(4.5f, k ? .22f : .3f, k ? .85f : .7f, k ? .22f : .34f, .15f, .8f, 1);
        harp(a);
        err |= end(d, k ? "9-harppu-b" : "9-harppu-a");
    }

    begin(.15f);                                     /* luuttu: suolikielet, pari kieltä per sävel, koppa */
    a = pluck(1.8f, .16f, .55f, .75f, .6f, .12f, 1);
    song.inst[a].unison = 2; song.inst[a].unison_detune = 5; song.inst[a].unison_width = .25f;
    b = pluck(2.5f, .2f, .45f, .7f, .7f, .15f, .9f);
    static const int MEL[] = { 69, 0, 72, 74, 76, 0, 77, 76, 74, 0, 71, 67, 69, 71, 72, 69, 69, 68, 69, 71, 68, 0, 64, 0, 69 };
    static const int BAS[] = { 45, 52, 57, 48, 55, 60, 43, 50, 55, 45, 52, 57, 45, 52, 57, 40, 47, 52, 45 };
    for (int i = 0; i < 25; i++) if (MEL[i]) hold((uint32_t)i * 210, i == 24 ? 2000 : 400, a, MEL[i], i % 6 ? 85 : 105);
    for (int i = 0; i < 16; i++) hold((uint32_t)i * 315, 600, b, BAS[i], i % 3 ? 65 : 90);
    hold(5040, 2000, b, 45, 95); hold(5040, 2000, b, 52, 70);
    err |= end(d, "10-luuttu");

    begin(.12f);                                     /* nailonkitara: soinnut Am G F E */
    a = pluck(2.6f, .2f, .7f, .55f, .7f, .08f, 1);
    static const int AM[] = { 45, 52, 57, 60, 64 }, GG[] = { 43, 50, 55, 59, 67 }, FF[] = { 41, 53, 57, 60, 65 }, EE[] = { 40, 47, 52, 56, 59, 64 };
    strum(0, 800, a, AM, 5, 18, 100); strum(900, 800, a, GG, 5, 18, 95); strum(1800, 800, a, FF, 5, 18, 100);
    strum(2700, 180, a, EE, 6, 10, 90); strum(3000, 180, a, EE, 6, 10, 80); strum(3300, 2600, a, EE, 6, 45, 115);
    err |= end(d, "11-kitara");

    for (int k = 0; k < 2; k++) {                    /* cembalo: 8' ja 4' (oktaavi), kynnen raapaisu; b jäykät kielet */
        static const int CR[] = { 60, 64, 67, 72, 76, 67, 72, 76, 60, 62, 69, 74, 77, 69, 74, 77, 59, 62, 67, 74, 77, 67, 74, 77 };
        static const int CR4[] = { 72, 76, 79, 84, 88, 79, 84, 88, 72, 74, 81, 86, 89, 81, 86, 89, 71, 74, 79, 86, 89, 79, 86, 89 };
        begin(.2f);
        a = pluck(2.2f, .13f, .95f, .5f, .45f, .06f, 1);
        b = pluck(1.5f, .17f, 1, .45f, .3f, .05f, .45f);
        song.inst[a].noise = .3f; song.inst[b].noise = .35f;
        if (k) song.inst[a].stiff = .4f, song.inst[b].stiff = .3f;
        run(0, 145, 330, a, CR, 24, 100);
        run(3, 145, 330, b, CR4, 24, 100);
        strum(3480, 2400, a, (const int[]){ 48, 60, 64, 67, 72 }, 5, 25, 100);
        strum(3483, 2400, b, (const int[]){ 60, 72, 76, 79, 84 }, 5, 25, 100);
        err |= end(d, k ? "12-cembalo-b" : "12-cembalo-a");
    }

    begin(.08f);                                     /* sähköbasso ja särökitara (drive ja suodatin kielen perään) */
    a = pluck(2.5f, .15f, .6f, .6f, 0, .06f, 1.2f);
    b = pluck(5, .12f, .9f, .25f, 0, .06f, .45f);
    song.inst[b].drive = .9f; song.inst[b].filter = MUS_FILTER_LOW; song.inst[b].cutoff = 3500; song.inst[b].resonance = .8f;
    static const int BL[] = { 40, 40, 52, 40, 43, 40, 45, 46, 40, 40, 52, 40, 47, 45, 43, 38 };
    run(0, 190, 170, a, BL, 16, 110);
    run(3040, 190, 170, a, BL, 16, 110);
    for (int k = 0; k < 2; k++) {
        static const int R[] = { 52, 55, 57, 50 };
        static const int T[] = { 3040, 3800, 4560, 5700 }, L[] = { 700, 700, 1080, 360 };
        for (int i = 0; i < 4; i++) hold((uint32_t)T[i], (uint32_t)L[i], b, R[i] + 7 * k, 105);
    }
    hold(6080, 1500, a, 40, 115); hold(6080, 1500, b, 52, 110); hold(6080, 1500, b, 59, 110);
    err |= end(d, "13-basso-saro");
    return err;
}
