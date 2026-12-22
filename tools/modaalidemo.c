/* modaalidemo – modaalisynteesin (MUS_MODAL, KOKEILU) ääninäytteet WAV-tiedostoiksi.
 *   build/modaalidemo KANSIO        (make modaali: build/modaali/) */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "midisidious.h"

#define RATE 44100
enum { MAXEV = 64, MAXSEC = 14 };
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

    for (int k = 0; k < 2; k++) {                    /* miekka: terät yhteen, terä liukuu; b kirkkaampi ja pidempi */
        int up = k ? 5 : 0;
        begin(.2f);
        a = inst(MUS_MAT_BLADE, k ? 2.6f : 1.8f, 1, .27f, .4f, .12f, 1);
        b = inst(MUS_MAT_BLADE, k ? 2.2f : 1.4f, 1, .41f, .4f, .08f, .8f);
        c = rub(MUS_MAT_BLADE, .7f, 1, 900, .8f, .03f, .3f, .3f);
        song.inst[c].noise = .01f;
        hit(0, a, 86 + up, 120); hit(9, b, 91 + up, 110);
        hit(900, b, 91 + up, 120); hit(906, a, 86 + up, 105);
        hold(930, 380, c, 93 + up, 100);
        err |= end(d, k ? "3-miekka-b" : "3-miekka-a");
    }

    for (int k = 0; k < 2; k++) {                    /* arkku: salpa, kuiva narina, kansi; b korkeampi ja tiheämpi */
        begin(.15f);
        a = inst(MUS_MAT_BAR, .12f, .95f, .4f, .5f, .3f, .5f);
        b = rub(MUS_MAT_PLANK, k ? .018f : .028f, .95f, k ? 60 : 42, .9f, .12f, .03f, 1.3f);
        song.inst[b].reverb = 0; song.inst[b].noise = 0;
        c = inst(MUS_MAT_PLANK, .3f, .35f, .3f, .3f, .15f, 1.3f);
        hit(0, a, 79, 100); hit(70, a, 74, 80); hit(75, c, 50, 50);
        hold(330, 1050, b, k ? 88 : 80, 105);
        hit(1450, c, 40, 120); hit(1540, c, 43, 55); hit(1545, a, 72, 45);
        err |= end(d, k ? "4-arkku-b" : "4-arkku-a");
    }

    for (int k = 0; k < 2; k++) {                    /* ovi: kaksi kuivaa narinaa ja kiinni; b korkeampi ja tiheämpi */
        begin(.15f);
        a = rub(MUS_MAT_PLANK, k ? .016f : .025f, .95f, k ? 110 : 75, 1, .2f, .03f, 1);
        song.inst[a].reverb = 0; song.inst[a].noise = 0;
        c = inst(MUS_MAT_PLANK, .4f, .3f, .35f, .2f, .12f, 1.6f);
        hold(0, 900, a, k ? 92 : 85, 90); hold(1050, 1100, a, k ? 89 : 82, 110);
        hit(2350, c, 36, 125); hit(2375, c, 43, 80);
        err |= end(d, k ? "5-ovi-b" : "5-ovi-a");
    }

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
    return err;
}
