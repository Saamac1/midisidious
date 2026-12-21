/* fastmath_ref – vertailuääni MDS_FAST_MATH-testiin (tests/test_fastmath.py).
 * Käännetään kahdesti (MDS_FAST_MATH=1 ja =0); sama tapaus tuottaa lähes saman äänen.
 *   fastmath_ref        tapausten nimet riveittäin
 *   fastmath_ref N      tapaus N: float32-stereonäytteet stdoutiin (44,1 kHz, 1,5 s) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "midisidious.h"
#include "music.h"

#define RATE 44100
#define FRAMES (RATE * 3 / 2)

static Mds mds;
static float buf[FRAMES * 2];
static MusicEvent ev[8];
static MusicSong song;

static MusicInstrument base(int wave)
{
    MusicInstrument in;
    memset(&in, 0, sizeof in);
    in.wave = (uint8_t)wave; in.pw = .5f;
    in.attack = .005f; in.decay = .3f; in.sustain = .7f; in.release = .2f;
    in.volume = 1; in.cutoff = 3000; in.resonance = 1; in.ring_mix = 1; in.unison = 1;
    return in;
}

static MusicInstrument make(int k)
{
    MusicInstrument in = base(MUS_SAW);
    switch (k) {
    case 0: in.wave = MUS_SINE; break;
    case 1: in.vib_cents = 20; in.vib_rate = 5; in.vibrato_delay = .3f; in.vibrato_var = .5f; break;
    case 2: in.wave = MUS_SINE; in.fm_ratio = 2; in.fm_index = 3; in.fm_env = 2; in.fm_decay = .8f; in.fm_feedback = .5f; break;
    case 3: in.drive = .7f; break;
    case 4: in.sub = .6f; in.tremolo = .4f; in.tremolo_rate = 6; break;
    case 5: in.filter = MUS_FILTER_LOW; in.cutoff = 800; in.resonance = 3; in.filter_env = 3; in.filter_decay = .8f;
            in.mod_rate = .5f; in.filter_lfo = 1; in.vibrato_tone = .3f; in.vib_cents = 10; in.vib_rate = 5; break;
    case 6: in.sync = 2; in.sync_env = 2; in.sync_decay = .8f; break;
    case 7: in.scoop = -60; in.scoop_time = .2f; in.glide = .3f; in.drift = 10; break;
    case 8: in.wave = MUS_TABLE; in.table = 0; in.table2 = 3; in.morph = .3f; in.morph_env = .5f; in.morph_decay = .8f; break;
    case 9: in.wave = MUS_PULSE; in.pwm = .2f; in.pwm_rate = 1; in.ring = 2.5f; in.ring_mix = .5f; in.noise = .1f; break;
    case 10: in.wave = MUS_DRUMS; break;
    case 11: in.wave = MUS_DRUMS; in.kit = MUS_KIT_ORCHESTRA; break;
    }
    return in;
}

static const char *NAMES[] = { "sini", "vibrato", "fm", "drive", "sub+tremolo", "suodin+lfo", "sync",
                               "scoop+glide+drift", "wavetable", "pwm+rengas+kohina", "rummut",
                               "orkesterisetti", "merimies" };
#define NCASES (int)(sizeof NAMES / sizeof NAMES[0])

int main(int argc, char **argv)
{
    if (argc < 2) {
        for (int i = 0; i < NCASES; i++) puts(NAMES[i]);
        return 0;
    }
    int k = atoi(argv[1]);
    if (k < 0 || k >= NCASES) return 2;
    const MusicSong *s;
    if (k == NCASES - 1) {
        s = music_find("merimies");
        if (!s) return 1;
    } else {
        static const uint8_t MEL[4] = { 48, 55, 60, 64 }, DRUM[8] = { 35, 38, 42, 46, 49, 41, 45, 39 };
        int drums = k >= 10, n = drums ? 8 : 4;
        memset(&song, 0, sizeof song);
        song.name = "ref"; song.volume = 1; song.length_ms = 1500;
        for (int c = 0; c < 16; c++) song.inst[c] = make(k);
        for (int i = 0; i < n; i++) {
            ev[i].ms = drums ? (uint32_t)(i * 150) : (uint32_t)(i * 200);   /* glide: nuotit peräkkäin */
            ev[i].type = MEV_ON; ev[i].ch = (uint8_t)(drums ? 9 : 0);
            ev[i].a = drums ? DRUM[i] : MEL[i]; ev[i].b = 100;
        }
        song.ev = ev; song.count = n;
        s = &song;
    }
    mds_init(&mds, RATE, 1);
    mds_play(&mds, s);
    mds_render(&mds, buf, FRAMES, .05f);
    fwrite(buf, sizeof(float), FRAMES * 2, stdout);
    return 0;
}
