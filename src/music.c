/* midisidious: kappaleiden purku – ks. music.h. LZ-muoto: tools/lz.py. */
#include <stdlib.h>
#include <string.h>
#include "music.h"

static int ext_len(const uint8_t *src, int srclen, int *i, int n)
{
    for (;;) {
        if (*i >= srclen) return -1;
        int b = src[(*i)++];
        n += b;
        if (b != 255) return n;
    }
}

/* LZ4-tyyppinen purku: token, literaalit, 16-bittinen offset, osuma >= 4 tavua */
static int unpack(const uint8_t *src, int srclen, uint8_t *dst, int dstcap)
{
    int i = 0, o = 0;
    while (i < srclen) {
        int t = src[i++];
        int lit = t >> 4, m = t & 15;
        if (lit == 15 && (lit = ext_len(src, srclen, &i, lit)) < 0) return -1;
        if (lit > srclen - i || lit > dstcap - o) return -1;
        for (int k = 0; k < lit; k++) dst[o++] = src[i++];
        if (i >= srclen) break;
        if (srclen - i < 2) return -1;
        int off = src[i] | (src[i + 1] << 8);
        i += 2;
        if (m == 15 && (m = ext_len(src, srclen, &i, m)) < 0) return -1;
        m += 4;
        if (off == 0 || off > o || m > dstcap - o) return -1;
        for (int k = 0; k < m; k++, o++) dst[o] = dst[o - off];
    }
    return o;
}

static uint32_t fnv1a(const uint8_t *data, int len)
{
    uint32_t h = 0x811C9DC5u;
    for (int i = 0; i < len; i++) h = (h ^ data[i]) * 0x01000193u;
    return h;
}

/* Purettu tavujono (tools/mid2c.py: pack_events): kappaleittain tapahtumat,
 * kukin = aika-ero edelliseen (varint, ms), tyyppi, kanava, a, b. */
int music_init(void)
{
    static int state;                       /* 0 = ei vielä, 1 = ok, -1 = virhe */
    if (state) return state > 0 ? 0 : -1;
    uint8_t *raw = malloc(MUSIC_RAW_SIZE > 0 ? (size_t)MUSIC_RAW_SIZE : 1);
    state = -1;
    if (!raw) return -1;
    if (unpack(MUSIC_PACKED, MUSIC_PACKED_SIZE, raw, MUSIC_RAW_SIZE) == MUSIC_RAW_SIZE
        && fnv1a(raw, MUSIC_RAW_SIZE) == MUSIC_RAW_HASH) {
        int p = 0, e = 0, ok = 1;
        for (int s = 0; s < MUSIC_COUNT && ok; s++) {
            MUSIC_LIST[s].ev = MUSIC_EVENTS + e;
            uint32_t ms = 0;
            for (int k = 0; k < MUSIC_LIST[s].count && ok; k++, e++) {
                uint32_t d = 0;
                int shift = 0, b;
                do {
                    if (p >= MUSIC_RAW_SIZE || shift > 28) { ok = 0; break; }
                    b = raw[p++];
                    d |= (uint32_t)(b & 127) << shift;
                    shift += 7;
                } while (b & 128);
                if (!ok || p + 4 > MUSIC_RAW_SIZE || e >= MUSIC_EVENT_COUNT) { ok = 0; break; }
                ms += d;
                MusicEvent *ev = &MUSIC_EVENTS[e];
                ev->ms = ms;
                ev->type = raw[p]; ev->ch = raw[p + 1]; ev->a = raw[p + 2]; ev->b = raw[p + 3];
                p += 4;
            }
        }
        if (ok && p == MUSIC_RAW_SIZE && e == MUSIC_EVENT_COUNT) state = 1;
    }
    free(raw);
    return state > 0 ? 0 : -1;
}

const MusicSong *music_find(const char *name)
{
    if (music_init() != 0) return 0;
    for (int i = 0; i < MUSIC_COUNT; i++)
        if (MUSIC_LIST[i].name && !strcmp(MUSIC_LIST[i].name, name)) return &MUSIC_LIST[i];
    return 0;
}
