/* midisidious: soittimen yksikkötestit (make test). Pieni oma testikehys. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "midisidious.h"
#include "music.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; \
    fprintf(stderr, "  VIRHE %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_INT(a, b) do { long long _a = (long long)(a), _b = (long long)(b); checks++; \
    if (_a != _b) { fails++; fprintf(stderr, "  VIRHE %s:%d: %s == %lld, odotettiin %lld\n", \
    __FILE__, __LINE__, #a, _a, _b); } } while (0)

static Mds mds, mds2;
static float abuf[44100 * 2];
#define LEVEL .1f

typedef struct { double rms; float peak; int finite; } Stats;

static void render(Mds *m, float *out, int frames) { mds_render(m, out, frames, LEVEL); }

static Stats render_stats(Mds *m, float sec)
{
    Stats st = { 0, 0, 1 };
    int left = (int)(sec * (float)m->rate);
    double sum = 0;
    long n = 0;
    while (left > 0) {
        int k = left > 44100 ? 44100 : left;
        render(m, abuf, k);
        for (int i = 0; i < 2 * k; i++) {
            float x = abuf[i];
            if (!(x == x) || x > 1.0f || x < -1.0f) st.finite = 0;
            if (fabsf(x) > st.peak) st.peak = fabsf(x);
            sum += (double)x * x;
        }
        n += 2 * k;
        left -= k;
    }
    st.rms = n ? sqrt(sum / (double)n) : 0;
    return st;
}

static double zero_cross_hz(const float *st, int frames, int rate)
{
    int n = 0;
    for (int i = 1; i < frames; i++)
        if ((st[2 * (i - 1)] < 0) != (st[2 * i] < 0)) n++;
    return n / 2.0 * rate / frames;
}

static const MusicEvent SONG_EV[] = {
    {   0, MEV_CC,   0, 7, 127 },
    {   0, MEV_ON,   0, 69, 127 },          /* A4 = 440 Hz */
    {   0, MEV_ON,   9, 36, 100 },          /* bassorumpu */
    { 100, MEV_ON,   1, 57, 90 },
    { 200, MEV_OFF,  0, 69, 0 },
    { 250, MEV_CC,   1, 64, 127 },          /* pitopedaali: nuotti pois vasta pedaalista */
    { 260, MEV_OFF,  1, 57, 0 },
    { 400, MEV_CC,   1, 64, 0 },
    { 400, MEV_BEND, 1, 0, 0x7F },
};

static MusicSong test_song(void)
{
    MusicSong m;
    memset(&m, 0, sizeof m);
    m.name = "testi";
    m.ev = SONG_EV;
    m.count = (int)(sizeof SONG_EV / sizeof SONG_EV[0]);
    m.length_ms = 400;
    m.volume = 1.0f;
    for (int c = 0; c < 16; c++) {
        MusicInstrument *in = &m.inst[c];
        in->wave = c == 9 ? MUS_DRUMS : MUS_PULSE;
        in->pw = .25f; in->attack = .005f; in->decay = .1f; in->sustain = .6f; in->release = .05f;
        in->volume = 1.0f;
    }
    m.inst[1].wave = MUS_TRIANGLE;
    m.inst[1].vib_cents = 20; m.inst[1].vib_rate = 5;
    return m;
}

static void test_events(void)
{
    MusicSong song = test_song();
    mds_init(&mds, 44100, 21);
    render_stats(&mds, .1f);
    CHECK(!mds_playing(&mds));                       /* ei kappaletta: hiljaa */
    mds_play(&mds, &song);
    CHECK(mds_playing(&mds));
    render(&mds, abuf, 441 * 5);                     /* 50 ms: nuotti ja bassorumpu (2 ääntä) */
    CHECK_INT(mds_voices(&mds), 3);
    render(&mds, abuf, 441 * 14);                    /* 190 ms: kaksi nuottia ja rumpu */
    CHECK_INT(mds_voices(&mds), 4);
    render(&mds, abuf, 441 * 3);                     /* A4 irrotettu … */
    render(&mds, abuf, 441 * 10);                    /* … ja hiljentynyt (release 50 ms) */
    CHECK_INT(mds_voices(&mds), 1);
    render(&mds, abuf, 441 * 10);                    /* 320 ms: pedaali pitää nuotin */
    CHECK_INT(mds_voices(&mds), 1);
    render(&mds, abuf, 441 * 15);                    /* 470 ms: pedaali ylös, release ohi */
    CHECK_INT(mds_voices(&mds), 0);
    render(&mds, abuf, 10);
    CHECK(!mds_playing(&mds));                       /* loppui itsestään */
}

/* pedaali ja kanavaviestit: CC 121 vapauttaa pidetyt nuotit, CC 123 kunnioittaa pedaalia */
static void test_pedal_and_channel_mode(void)
{
    MusicSong song = test_song();
    static const MusicEvent RESET[] = {
        {   0, MEV_CC,  0, 64, 127 },
        {   0, MEV_ON,  0, 69, 100 },
        {  50, MEV_OFF, 0, 69, 0 },          /* pedaali pitää */
        { 100, MEV_CC,  0, 121, 0 },         /* reset all controllers: pedaali pois -> release */
        { 2000, MEV_CC, 0, 7, 100 },         /* kappale jatkuu, jotta äänimäärää voi seurata */
    };
    song.ev = RESET; song.count = 5;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 441 * 8);                     /* 80 ms: pedaalin varassa */
    CHECK_INT(mds_voices(&mds), 1);
    render(&mds, abuf, 441 * 12);                    /* 200 ms: CC 121 + release 50 ms ohi */
    CHECK_INT(mds_voices(&mds), 0);

    static const MusicEvent NOTESOFF[] = {
        {   0, MEV_CC,  0, 64, 127 },
        {   0, MEV_ON,  0, 69, 100 },
        { 100, MEV_CC,  0, 123, 0 },         /* all notes off: pedaali pitää edelleen */
        { 300, MEV_CC,  0, 64, 0 },          /* pedaali ylös -> release */
        { 2000, MEV_CC, 0, 7, 100 },
    };
    song.ev = NOTESOFF; song.count = 5;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 441 * 20);                    /* 200 ms */
    CHECK_INT(mds_voices(&mds), 1);
    render(&mds, abuf, 441 * 20);                    /* 400 ms */
    CHECK_INT(mds_voices(&mds), 0);

    static const MusicEvent NOPEDAL[] = {           /* ilman pedaalia CC 123 vapauttaa heti */
        {   0, MEV_ON,  0, 69, 100 },
        { 100, MEV_CC,  0, 123, 0 },
        { 2000, MEV_CC, 0, 7, 100 },
    };
    song.ev = NOPEDAL; song.count = 3;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 441 * 20);
    CHECK_INT(mds_voices(&mds), 0);
}

static void test_pitch_and_timbre(void)
{
    MusicSong song = test_song();
    static const MusicEvent ONE[] = { { 0, MEV_ON, 0, 69, 127 }, { 1000, MEV_OFF, 0, 69, 0 } };
    song.ev = ONE; song.count = 2;
    song.inst[0].pw = .5f;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 4410);
    render(&mds, abuf, 8820);
    double hz = zero_cross_hz(abuf, 8820, 44100);
    CHECK(hz > 430 && hz < 450);
    song.inst[0].transpose = -12;                    /* oktaavi alas */
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 4410);
    render(&mds, abuf, 8820);
    hz = zero_cross_hz(abuf, 8820, 44100);
    CHECK(hz > 212 && hz < 228);
    Stats st = render_stats(&mds, .3f);
    CHECK(st.finite && st.rms > 1e-3 && st.peak < 1.0f);

    /* pulssinleveyden vaihtelu (SID): aaltomuoto muuttuu, sävelkorkeus ei */
    song.inst[0].transpose = 0;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 22050);
    render(&mds, abuf, 4410);
    song.inst[0].pwm = .2f; song.inst[0].pwm_rate = 1.0f;
    mds_init(&mds2, 44100, 1);
    mds_play(&mds2, &song);
    render(&mds2, abuf + 8820, 22050);
    render(&mds2, abuf + 8820, 4410);
    CHECK(memcmp(abuf, abuf + 8820, 8820 * sizeof(float)) != 0);
    hz = zero_cross_hz(abuf + 8820, 4410, 44100);
    CHECK(hz > 430 && hz < 450);
    song.inst[0].pwm = .45f;                         /* äärimmäinen: leveys pysyy rajoissa */
    mds_init(&mds2, 44100, 1);
    mds_play(&mds2, &song);
    st = render_stats(&mds2, .9f);
    CHECK(st.finite && st.rms > 1e-3);
    song.inst[0].pwm = 0;

    /* jokainen aalto soi */
    for (int w = MUS_PULSE; w <= MUS_NOISE; w++) {
        song.inst[0].wave = (uint8_t)w;
        mds_init(&mds, 44100, 3);
        mds_play(&mds, &song);
        st = render_stats(&mds, .3f);
        CHECK(st.finite && st.rms > 1e-3);
    }

    /* rummut kuuluvat: virveli ja bassorumpu lähellä melodianuotin huippua */
    song.inst[0].wave = MUS_PULSE;
    static const MusicEvent DR[3][1] = { { { 0, MEV_ON, 9, 38, 100 } }, { { 0, MEV_ON, 9, 36, 100 } },
                                         { { 0, MEV_ON, 0, 69, 100 } } };
    float pk[3];
    for (int k = 0; k < 3; k++) {
        song.ev = DR[k]; song.count = 1;
        mds_init(&mds, 44100, 1);
        mds_play(&mds, &song);
        pk[k] = render_stats(&mds, .2f).peak;
    }
    CHECK(pk[0] > pk[2] * .6f && pk[1] > pk[2] * .6f);
}

/* ---- sointi: eksponentiaalinen verho, suodatin, detune ------------------------ */
static double win_rms(const float *st, int from, int to)          /* vasen kanava, näytteet */
{
    double sum = 0;
    for (int i = from; i < to; i++) sum += (double)st[2 * i] * st[2 * i];
    return sqrt(sum / (to - from));
}

static double brightness(const float *st, int from, int to)       /* derivaatan teho / teho */
{
    double d = 0, e = 0;
    for (int i = from + 1; i < to; i++) {
        double x = st[2 * i], dx = x - st[2 * (i - 1)];
        d += dx * dx; e += x * x;
    }
    return e > 0 ? d / e : 0;
}

/* soittaa yhden nuotin (A4) sekunnin ajan soittimella in abuf:iin; off_ms: nuotti pois */
static void play_note(const MusicInstrument *in, int velocity, uint32_t off_ms)
{
    MusicSong song = test_song();
    static MusicEvent ev[3];
    ev[0] = (MusicEvent){ 0, MEV_ON, 0, 69, (uint8_t)velocity };
    ev[1] = (MusicEvent){ off_ms, MEV_OFF, 0, 69, 0 };
    ev[2] = (MusicEvent){ 2000, MEV_CC, 0, 7, 127 };
    song.ev = ev; song.count = 3;
    song.inst[0] = *in;
    mds_init(&mds, 44100, 5);
    mds_play(&mds, &song);
    render(&mds, abuf, 44100);
}

static MusicInstrument plain(int wave)
{
    MusicInstrument in;
    memset(&in, 0, sizeof in);
    in.wave = (uint8_t)wave; in.pw = .5f;
    in.attack = .001f; in.decay = 0; in.sustain = 1; in.release = .05f;
    in.volume = 1;
    in.cutoff = 5000; in.resonance = .707f;
    return in;
}

static void test_tone(void)
{
    /* decay putoaa eksponentiaalisesti: puolessa välissä -30 dB (lineaarinen olisi -6 dB) */
    MusicInstrument in = plain(MUS_PULSE);
    in.decay = .4f; in.sustain = 0;
    play_note(&in, 127, 1000);
    double r0 = win_rms(abuf, 0, 882), rh = win_rms(abuf, 8379, 9261);   /* 0–20 ms, 190–210 ms */
    CHECK(rh < r0 * .1 && rh > r0 * .005);

    /* sustain-taso pysyy */
    in.decay = .1f; in.sustain = .5f;
    play_note(&in, 127, 1000);
    double rs = win_rms(abuf, 13230, 17640);                             /* 300–400 ms */
    in.decay = 0; in.sustain = 1;
    play_note(&in, 127, 1000);
    double rf = win_rms(abuf, 13230, 17640);
    CHECK(rs > rf * .45 && rs < rf * .55);

    /* release eksponentiaalisesti, ääni vapautuu releasen jälkeen */
    in.release = .4f;
    MusicSong song = test_song();
    static const MusicEvent REL[] = { { 0, MEV_ON, 0, 69, 127 }, { 100, MEV_OFF, 0, 69, 0 },
                                      { 2000, MEV_CC, 0, 7, 127 } };
    song.ev = REL; song.count = 3; song.inst[0] = in;
    mds_init(&mds, 44100, 5);
    mds_play(&mds, &song);
    render(&mds, abuf, 44100 * 45 / 100);                                /* 450 ms */
    r0 = win_rms(abuf, 2646, 3528);                                      /* 60–80 ms */
    rh = win_rms(abuf, 12348, 13230);                                    /* 280–300 ms */
    CHECK(rh < r0 * .1 && rh > r0 * .005);
    CHECK_INT(mds_voices(&mds), 1);
    render(&mds, abuf, 441 * 7);                                         /* 520 ms */
    CHECK_INT(mds_voices(&mds), 0);

    /* alipäästö: tummempi ja hiljaisempi, sävelkorkeus sama; ylipäästö kirkkaampi */
    in = plain(MUS_SAW);
    play_note(&in, 127, 1000);
    double b_raw = brightness(abuf, 4410, 44100), e_raw = win_rms(abuf, 4410, 44100);
    in.filter = MUS_FILTER_LOW; in.cutoff = 600;
    play_note(&in, 127, 1000);
    CHECK(brightness(abuf, 4410, 44100) < b_raw * .5);
    CHECK(win_rms(abuf, 4410, 44100) < e_raw);
    double hz = zero_cross_hz(abuf + 2 * 4410, 22050, 44100);
    CHECK(hz > 430 && hz < 450);
    in.filter = MUS_FILTER_HIGH; in.cutoff = 3000;
    play_note(&in, 127, 1000);
    CHECK(brightness(abuf, 4410, 44100) > b_raw * 2);
    in.filter = MUS_FILTER_BAND; in.cutoff = 2000; in.resonance = 3;
    play_note(&in, 127, 1000);
    Stats st = render_stats(&mds, .1f);
    CHECK(st.finite && win_rms(abuf, 4410, 44100) > 1e-3);

    /* suodattimen verho: alussa kirkas, sitten tummuu */
    in = plain(MUS_SAW);
    in.filter = MUS_FILTER_LOW; in.cutoff = 400; in.filter_env = 4; in.filter_decay = .3f;
    play_note(&in, 127, 1000);
    CHECK(brightness(abuf, 0, 1323) > brightness(abuf, 22050, 26460) * 1.5);

    /* voimakkuus avaa suodatinta */
    in.filter_env = 0; in.filter_vel = 3;
    play_note(&in, 127, 1000);
    double b_loud = brightness(abuf, 4410, 44100);
    play_note(&in, 30, 1000);
    CHECK(b_loud > brightness(abuf, 4410, 44100) * 1.5);

    /* sävelkorkeuden seuranta: korkea nuotti saa korkeamman rajataajuuden */
    in.filter_vel = 0; in.filter_key = 1;
    play_note(&in, 127, 1000);
    double b_key = brightness(abuf, 4410, 44100);
    in.filter_key = 0;
    play_note(&in, 127, 1000);
    CHECK(b_key > brightness(abuf, 4410, 44100) * 1.1);   /* A4: rajataajuus × 1,68 */

    /* detune: huojunta (≈ 5 Hz) näkyy voimakkuuden vaihteluna, sävelkorkeus pysyy */
    double lo[2], hi[2];
    for (int k = 0; k < 2; k++) {
        in = plain(MUS_SAW);
        in.detune = k ? 20.0f : 0.0f;
        play_note(&in, 127, 1000);
        lo[k] = 1e9; hi[k] = 0;
        for (int w = 1; w < 40; w++) {
            double r = win_rms(abuf, w * 882, (w + 1) * 882);
            if (r < lo[k]) lo[k] = r;
            if (r > hi[k]) hi[k] = r;
        }
    }
    CHECK(hi[0] < lo[0] * 1.1);
    CHECK(hi[1] > lo[1] * 1.5);
    in = plain(MUS_SINE);                            /* kaksi sahaa ylittää nollan kahdesti jaksossa */
    in.detune = 20.0f;
    play_note(&in, 127, 1000);
    hz = zero_cross_hz(abuf + 2 * 4410, 22050, 44100);
    CHECK(hz > 425 && hz < 455);

    /* ääripäät pysyvät äärellisinä: suuri Q, rajataajuus yli Nyquistin, kohina suodattimella */
    for (int w = MUS_PULSE; w <= MUS_NOISE; w++) {
        in = plain(w);
        in.filter = MUS_FILTER_LOW; in.cutoff = 20000; in.resonance = 10;
        in.filter_env = 8; in.filter_decay = .2f; in.filter_key = 1; in.filter_vel = 4; in.detune = 100;
        play_note(&in, 127, 500);
        int ok = 1;
        for (int i = 0; i < 88200; i++) if (!(abuf[i] == abuf[i])) ok = 0;
        CHECK(ok && win_rms(abuf, 0, 22050) > 1e-3);
    }
}

static void test_stop_and_voices(void)
{
    MusicSong song = test_song();
    static const MusicEvent ONE[] = { { 0, MEV_ON, 0, 69, 127 }, { 1000, MEV_OFF, 0, 69, 0 } };
    song.ev = ONE; song.count = 2;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render_stats(&mds, .1f);
    mds_stop(&mds, .1f);                             /* liukuva hiljennys */
    CHECK(mds_playing(&mds));
    render_stats(&mds, .15f);
    CHECK(!mds_playing(&mds));
    CHECK_INT(mds_voices(&mds), 0);
    mds_play(&mds, &song);
    mds_stop(&mds, 0);                               /* heti */
    CHECK(!mds_playing(&mds));
    mds_play(&mds, 0);                               /* puuttuva kappale: hiljaa */
    CHECK(!mds_playing(&mds));
    CHECK(render_stats(&mds, .1f).peak == 0.0f);

    /* paljon nuotteja: vanhin varastetaan */
    static MusicEvent MANY[64];
    for (int i = 0; i < 64; i++) { MANY[i].ms = (uint32_t)i; MANY[i].type = MEV_ON; MANY[i].ch = 0; MANY[i].a = (uint8_t)(30 + i); MANY[i].b = 100; }
    song.ev = MANY; song.count = 64;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    Stats st = render_stats(&mds, .1f);
    CHECK(st.finite);
    CHECK_INT(mds_voices(&mds), MDS_VOICES);

    /* mds_sample lisää eikä korvaa; sama siemen = sama ääni */
    song = test_song();
    mds_init(&mds, 44100, 9); mds_play(&mds, &song);
    mds_init(&mds2, 44100, 9); mds_play(&mds2, &song);
    int same = 1, added = 1;
    for (int i = 0; i < 2000; i++) {
        float l1 = 0, r1 = 0, l2 = 1, r2 = 1;
        mds_sample(&mds, &l1, &r1);
        mds_sample(&mds2, &l2, &r2);
        if (fabsf(l2 - 1 - l1) > 1e-6f || fabsf(r2 - 1 - r1) > 1e-6f) added = 0;
        if (l1 != l2 - 1 && fabsf(l1 - (l2 - 1)) > 1e-6f) same = 0;
    }
    CHECK(added && same);

    /* muu näytetaajuus */
    song.ev = ONE; song.count = 2;
    mds_init(&mds, 48000, 1);
    mds_play(&mds, &song);
    st = render_stats(&mds, .3f);
    CHECK(st.finite && st.rms > 1e-3);
}

static void test_songs(void)
{
    CHECK_INT(music_init(), 0);
    for (int i = 0; i < MUSIC_COUNT; i++) {
        CHECK(music_find(MUSIC_LIST[i].name) == &MUSIC_LIST[i]);
        int sorted = 1;
        for (int k = 1; k < MUSIC_LIST[i].count; k++)
            if (MUSIC_LIST[i].ev[k].ms < MUSIC_LIST[i].ev[k - 1].ms) sorted = 0;
        CHECK(sorted);
        mds_init(&mds, 44100, 1);
        mds_play(&mds, &MUSIC_LIST[i]);
        Stats st = render_stats(&mds, 10.0f);         /* kuuluu, ei leikkaudu */
        CHECK(st.finite && st.rms > 1e-3 && st.peak < 1.0f);
    }
    CHECK(music_find("ei-ole") == 0);
}

int main(void)
{
    test_events();
    test_pedal_and_channel_mode();
    test_pitch_and_timbre();
    test_tone();
    test_stop_and_voices();
    test_songs();
    printf("%d tarkistusta, %d virhettä\n", checks, fails);
    return fails ? 1 : 0;
}
