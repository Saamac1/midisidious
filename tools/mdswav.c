/* mdswav – soittaa kappaleen WAV-tiedostoksi:  build/mdswav KAPPALE ulos.wav [taso]
 * (taso oletus 0,1; kappaleet: songs/KAPPALE.mid, käännetty mukaan build/gen/music_data.c:nä).
 * Mielivaltainen MIDI suoraan: tools/render.py KAPPALE.mid [-o ulos.wav|ulos.mp3] */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "midisidious.h"
#include "music.h"

static Mds mds;
static float buf[4096 * 2];

static void put16(FILE *f, int v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); }
static void put32(FILE *f, long v) { put16(f, (int)(v & 0xFFFF)); put16(f, (int)((v >> 16) & 0xFFFF)); }

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "käyttö: mdswav KAPPALE ulos.wav [taso]\nkappaleet:");
        for (int i = 0; i < MUSIC_COUNT; i++) fprintf(stderr, " %s", MUSIC_LIST[i].name ? MUSIC_LIST[i].name : "");
        fprintf(stderr, "\n");
        return 2;
    }
    const MusicSong *m = music_find(argv[1]);
    if (!m) { fprintf(stderr, "mdswav: kappaletta %s ei ole\n", argv[1]); return 1; }
    float level = argc > 3 ? (float)atof(argv[3]) : .1f;
    const int rate = 44100;
    FILE *f = fopen(argv[2], "wb");
    if (!f) { perror(argv[2]); return 1; }
    mds_init(&mds, rate, 1);
    mds_play(&mds, m);
    long frames = 0, clipped = 0;
    double sum = 0;
    float peak = 0;
    fwrite("RIFF\0\0\0\0WAVEfmt ", 1, 16, f);
    put32(f, 16); put16(f, 1); put16(f, 2); put32(f, rate); put32(f, rate * 4L); put16(f, 4); put16(f, 16);
    fwrite("data\0\0\0\0", 1, 8, f);
    while (mds_playing(&mds) && frames < rate * 600L) {
        mds_render(&mds, buf, 4096, level);
        for (int i = 0; i < 4096 * 2; i++) {
            float x = buf[i];
            if (fabsf(x) > peak) peak = fabsf(x);
            if (fabsf(x) >= .999f) clipped++;
            sum += (double)x * x;
            put16(f, (int)lrintf(x * 32767.0f));
        }
        frames += 4096;
    }
    fseek(f, 4, SEEK_SET);  put32(f, 36 + frames * 4);
    fseek(f, 40, SEEK_SET); put32(f, frames * 4);
    fclose(f);
    printf("%s: %.1f s, huippu %.2f, rms %.3f, leikkautuneita näytteitä %ld\n",
           argv[2], (double)frames / rate, peak, sqrt(sum / (frames * 2.0)), clipped);
    return 0;
}
