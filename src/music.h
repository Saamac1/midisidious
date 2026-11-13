/*
 * midisidious: kappaleet. MIDI-tiedostot muunnetaan käännösvaiheessa
 * tapahtumalistoiksi (tools/mid2c.py -> music_data.c). Tapahtumat ovat
 * binäärissä LZ-pakattuina; music_init() purkaa ne (music_find kutsuu sitä itse).
 */
#ifndef MIDISIDIOUS_MUSIC_H
#define MIDISIDIOUS_MUSIC_H

#include <stdint.h>
#include "midisidious.h"

extern MusicSong MUSIC_LIST[];          /* ev täytetään music_init():ssä */
extern const int MUSIC_COUNT;

/* Purkaa tapahtumat MUSIC_EVENTS:iin ja asettaa MUSIC_LIST[i].ev. 0 = ok, -1 = data rikki.
 * Turvallinen kutsua monta kertaa; kutsu ennen äänisäikeen käynnistystä. */
int music_init(void);
const MusicSong *music_find(const char *name);

/* generoitu pakattu data (tools/mid2c.py) */
extern const uint8_t  MUSIC_PACKED[];
extern const int      MUSIC_PACKED_SIZE, MUSIC_RAW_SIZE, MUSIC_EVENT_COUNT;
extern const uint32_t MUSIC_RAW_HASH;   /* FNV-1a purettuun tavujonoon */
extern MusicEvent     MUSIC_EVENTS[];

#endif
