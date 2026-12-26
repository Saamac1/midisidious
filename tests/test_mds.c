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
    /* bassorumpu: runko 0,5 s, isku 0,08 s, napsaus 0,012 s */
    render(&mds, abuf, 441 * 5);                     /* 50 ms: nuotti, rummun runko ja isku */
    CHECK_INT(mds_voices(&mds), 3);
    render(&mds, abuf, 441 * 14);                    /* 190 ms: kaksi nuottia ja rummun runko */
    CHECK_INT(mds_voices(&mds), 3);
    render(&mds, abuf, 441 * 3);                     /* A4 irrotettu … */
    render(&mds, abuf, 441 * 10);                    /* … 320 ms: hiljentynyt (release 50 ms) */
    CHECK_INT(mds_voices(&mds), 2);                  /* pedaali pitää nuotin, rummun runko soi */
    render(&mds, abuf, 441 * 10);                    /* 420 ms: pedaali ylös 400 ms, release kesken */
    CHECK_INT(mds_voices(&mds), 2);
    render(&mds, abuf, 441 * 15);                    /* 570 ms: release ohi, runko loppui 502 ms */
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
    in.ring_mix = 1;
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

/* ---- alataajuudet ja SID-temput ------------------------------------------------ */
static void play_song(const MusicInstrument *in, const MusicEvent *ev, int count, int rate, float bass, int frames)
{
    static MusicSong song;
    song = test_song();
    song.ev = ev; song.count = count;
    song.inst[0] = *in;
    song.bass = bass;
    mds_init(&mds, rate, 5);
    mds_play(&mds, &song);
    render(&mds, abuf, frames);
}

/* liukuva keskiarvo yli w näytteen: vaimentaa w:n jaksollisen sävelen, matalampi jää */
static double low_rms(const float *st, int from, int to, int w)
{
    double sum = 0, acc = 0;
    int n = 0;
    for (int i = from; i < to; i++) {
        acc += st[2 * i];
        if (i - from >= w) acc -= st[2 * (i - w)];
        if (i - from >= w) { sum += (acc / w) * (acc / w); n++; }
    }
    return n ? sqrt(sum / n) : 0;
}

static double zc_window(const float *st, int from, int to, int rate)
{
    return zero_cross_hz(st + 2 * from, to - from, rate);
}

static void test_low_end_and_sid(void)
{
    static const MusicEvent A4[] = { { 0, MEV_ON, 0, 69, 127 }, { 1000, MEV_OFF, 0, 69, 0 },
                                     { 2000, MEV_CC, 0, 7, 127 } };
    /* sub: oktaavia alempi sini näkyy matalina taajuuksina */
    MusicInstrument in = plain(MUS_SAW);
    play_song(&in, A4, 3, 44100, 0, 44100);
    double lo0 = low_rms(abuf, 4410, 30000, 100);
    in.sub = 1;
    play_song(&in, A4, 3, 44100, 0, 44100);
    CHECK(low_rms(abuf, 4410, 30000, 100) > lo0 * 5);

    /* drive: kolmio saa yläsäveliä, taso pysyy järkevänä */
    in = plain(MUS_TRIANGLE);
    play_song(&in, A4, 3, 44100, 0, 44100);
    double b0 = brightness(abuf, 4410, 30000), r0 = win_rms(abuf, 4410, 30000);
    in.drive = 1;
    play_song(&in, A4, 3, 44100, 0, 44100);
    CHECK(brightness(abuf, 4410, 30000) > b0 * 1.5);
    CHECK(win_rms(abuf, 4410, 30000) < r0 * 2);

    /* rengasmodulaatio: sävy muuttuu, ääni pysyy äärellisenä */
    in = plain(MUS_SINE);
    play_song(&in, A4, 3, 44100, 0, 44100);
    b0 = brightness(abuf, 4410, 30000);
    in.ring = 1.5f;
    play_song(&in, A4, 3, 44100, 0, 44100);
    CHECK(brightness(abuf, 4410, 30000) > b0 * 1.5);
    CHECK(win_rms(abuf, 4410, 30000) > 1e-3);
    double b_full = brightness(abuf, 4410, 30000);
    in.ring_mix = 0;                                 /* osuus 0: ei vaikutusta */
    play_song(&in, A4, 3, 44100, 0, 44100);
    CHECK(fabs(brightness(abuf, 4410, 30000) - b0) < b0 * .01);
    in.ring_mix = .4f;                               /* välissä: perussävel ja sivutaajuudet */
    play_song(&in, A4, 3, 44100, 0, 44100);
    double b_mix = brightness(abuf, 4410, 30000);
    CHECK(b_mix > b0 * 1.2 && b_mix < b_full);

    /* tremolo: voimakkuus vaihtelee 5 Hz:n tahdissa, ilman sitä tasainen */
    in = plain(MUS_SINE);
    double tlo[2], thi[2];
    for (int k = 0; k < 2; k++) {
        in.tremolo = k ? .6f : 0.0f; in.tremolo_rate = 5;
        play_song(&in, A4, 3, 44100, 0, 44100);
        tlo[k] = 1e9; thi[k] = 0;
        for (int w = 1; w < 40; w++) {
            double r = win_rms(abuf, w * 882, (w + 1) * 882);
            if (r < tlo[k]) tlo[k] = r;
            if (r > thi[k]) thi[k] = r;
        }
    }
    CHECK(thi[0] < tlo[0] * 1.05);
    CHECK(thi[1] > tlo[1] * 2);

    /* hard sync: kirkkaampi, mutta jakso pysyy sävelen jaksona (44 kHz: A4 = 100 näytettä) */
    in = plain(MUS_SAW);
    play_song(&in, A4, 3, 44000, 0, 44000);
    b0 = brightness(abuf, 4400, 30000);
    in.sync = 2.7f;
    play_song(&in, A4, 3, 44000, 0, 44000);
    CHECK(brightness(abuf, 4400, 30000) > b0 * 1.5);
    double diff = 0, e = 0;
    for (int i = 4400; i < 30000; i++) {
        double d = abuf[2 * i] - abuf[2 * (i + 100)];
        diff += d * d; e += (double)abuf[2 * i] * abuf[2 * i];
    }
    CHECK(diff < e * .01);
    in.sync_env = 2; in.sync_decay = .3f;            /* pyyhkäisy: alussa kirkkaampi */
    play_song(&in, A4, 3, 44000, 0, 44000);
    CHECK(brightness(abuf, 0, 1320) > brightness(abuf, 22000, 26400) * 1.3);

    /* arpeggio: sointu yhdellä äänellä, sävel vaihtuu, nuotit pois -> vapautuu */
    static const MusicEvent CHORD[] = {
        { 0, MEV_ON, 0, 57, 127 }, { 0, MEV_ON, 0, 64, 127 }, { 0, MEV_ON, 0, 69, 127 },
        { 400, MEV_OFF, 0, 57, 0 }, { 400, MEV_OFF, 0, 64, 0 }, { 400, MEV_OFF, 0, 69, 0 },
        { 2000, MEV_CC, 0, 7, 127 } };
    in = plain(MUS_SINE);
    in.arp = 10;                                     /* 100 ms nuottia kohti: A3, E4, A4 */
    play_song(&in, CHORD, 7, 44100, 0, 441 * 30);    /* 300 ms */
    CHECK_INT(mds_voices(&mds), 1);
    double z1 = zc_window(abuf, 882, 3969, 44100), z2 = zc_window(abuf, 5292, 8379, 44100);
    double z3 = zc_window(abuf, 9702, 12789, 44100);
    CHECK(z1 > 210 && z1 < 230);
    CHECK(z2 > 320 && z2 < 340);
    CHECK(z3 > 430 && z3 < 450);
    render(&mds, abuf, 441 * 20);                    /* 500 ms: nuotit pois, release ohi */
    CHECK_INT(mds_voices(&mds), 0);

    /* arpeggio ja pedaali: pedaali pitää nuotit listalla */
    static const MusicEvent ARPPED[] = {
        { 0, MEV_CC, 0, 64, 127 }, { 0, MEV_ON, 0, 57, 127 }, { 0, MEV_ON, 0, 69, 127 },
        { 50, MEV_OFF, 0, 57, 0 }, { 50, MEV_OFF, 0, 69, 0 }, { 300, MEV_CC, 0, 64, 0 },
        { 2000, MEV_CC, 0, 7, 127 } };
    play_song(&in, ARPPED, 7, 44100, 0, 441 * 25);   /* 250 ms */
    CHECK_INT(mds_voices(&mds), 1);
    z2 = zc_window(abuf, 5292, 8379, 44100);         /* 120–190 ms: A4 yhä mukana */
    CHECK(z2 > 430 && z2 < 450);
    render(&mds, abuf, 441 * 15);                    /* 400 ms: pedaali ylös 300 ms */
    CHECK_INT(mds_voices(&mds), 0);

    /* arpeggio ja kanavaviestit: CC 123 pedaalin kanssa pitää, pedaali ylös vapauttaa;
     * ilman pedaalia CC 123 vapauttaa heti, CC 120 hiljentää */
    static const MusicEvent ARP123[] = {
        { 0, MEV_CC, 0, 64, 127 }, { 0, MEV_ON, 0, 57, 127 }, { 0, MEV_ON, 0, 64, 127 },
        { 100, MEV_CC, 0, 123, 0 }, { 300, MEV_CC, 0, 64, 0 },
        { 500, MEV_ON, 0, 57, 127 }, { 600, MEV_CC, 0, 123, 0 },
        { 800, MEV_ON, 0, 57, 127 }, { 900, MEV_CC, 0, 120, 0 }, { 2000, MEV_CC, 0, 7, 127 } };
    play_song(&in, ARP123, 10, 44100, 0, 441 * 25);  /* 250 ms: pedaali pitää */
    CHECK_INT(mds_voices(&mds), 1);
    render(&mds, abuf, 441 * 15);                    /* 400 ms: pedaali ylös 300 ms, release ohi */
    CHECK_INT(mds_voices(&mds), 0);
    render(&mds, abuf, 441 * 15);                    /* 550 ms: uusi arpeggio soi */
    CHECK_INT(mds_voices(&mds), 1);
    render(&mds, abuf, 441 * 15);                    /* 700 ms: CC 123 ilman pedaalia vapautti */
    CHECK_INT(mds_voices(&mds), 0);
    render(&mds, abuf, 441 * 15);                    /* 850 ms */
    CHECK_INT(mds_voices(&mds), 1);
    render(&mds, abuf, 441 * 6);                     /* 910 ms: CC 120 hiljensi heti */
    CHECK_INT(mds_voices(&mds), 0);

    /* glide: A4 -> A5 liukuu 200 ms */
    static const MusicEvent GL[] = {
        { 0, MEV_ON, 0, 69, 127 }, { 300, MEV_OFF, 0, 69, 0 }, { 300, MEV_ON, 0, 81, 127 },
        { 1000, MEV_OFF, 0, 81, 0 }, { 2000, MEV_CC, 0, 7, 127 } };
    in = plain(MUS_SINE);
    in.release = .001f;
    in.glide = .2f;
    play_song(&in, GL, 5, 44100, 0, 44100);
    double zs = zc_window(abuf, 13230, 14553, 44100), ze = zc_window(abuf, 26460, 35280, 44100);
    CHECK(zs > 430 && zs < 560);                     /* 300–330 ms: vielä matala */
    CHECK(ze > 870 && ze < 890);                     /* 600–800 ms: perillä */
    in.glide = 0;                                    /* ilman glideä heti perillä */
    play_song(&in, GL, 5, 44100, 0, 44100);
    zs = zc_window(abuf, 13671, 14994, 44100);
    CHECK(zs > 860 && zs < 900);

    /* bassokorostus: +12 dB matalalle (A1 = 55 Hz), korkea (A6) lähes ennallaan */
    static const MusicEvent A1[] = { { 0, MEV_ON, 0, 33, 127 }, { 1000, MEV_OFF, 0, 33, 0 },
                                     { 2000, MEV_CC, 0, 7, 127 } };
    static const MusicEvent A6[] = { { 0, MEV_ON, 0, 93, 127 }, { 1000, MEV_OFF, 0, 93, 0 },
                                     { 2000, MEV_CC, 0, 7, 127 } };
    in = plain(MUS_SINE);
    double rl[2], rh[2];
    for (int k = 0; k < 2; k++) {
        play_song(&in, A1, 3, 44100, k ? 12.0f : 0.0f, 44100);
        rl[k] = win_rms(abuf, 4410, 30000);
        play_song(&in, A6, 3, 44100, k ? 12.0f : 0.0f, 44100);
        rh[k] = win_rms(abuf, 4410, 30000);
    }
    CHECK(rl[1] > rl[0] * 3.0 && rl[1] < rl[0] * 4.5);
    CHECK(rh[1] > rh[0] * .9 && rh[1] < rh[0] * 1.15);

    /* kaikki yhdessä pysyy äärellisenä */
    in = plain(MUS_PULSE);
    in.sub = 1; in.drive = 1; in.ring = 16; in.sync = 16; in.sync_env = 4; in.sync_decay = .2f;
    in.detune = 100; in.filter = MUS_FILTER_LOW; in.cutoff = 20000; in.resonance = 10; in.glide = .1f;
    play_song(&in, GL, 5, 44100, 12, 44100);
    int ok = 1;
    for (int i = 0; i < 88200; i++) if (!(abuf[i] == abuf[i])) ok = 0;
    CHECK(ok && win_rms(abuf, 0, 44100) > 1e-3);
    in.arp = 60;
    play_song(&in, CHORD, 7, 44100, 12, 44100);
    ok = 1;
    for (int i = 0; i < 88200; i++) if (!(abuf[i] == abuf[i])) ok = 0;
    CHECK(ok && win_rms(abuf, 0, 17640) > 1e-3);
}

/* ---- soitinvaihdot ja orkesterisetti --------------------------------------------- */
static void test_programs_and_kits(void)
{
    /* vaihto kesken: soiva nuotti jatkaa vanhalla soittimella, uusi nuotti uudella */
    static MusicInstrument PROG[2];
    PROG[0] = plain(MUS_SAW);
    PROG[1] = plain(MUS_SINE);
    static const MusicEvent EV[] = {
        { 0, MEV_ON, 0, 69, 127 }, { 100, MEV_PROGRAM, 0, 0, 0 }, { 100, MEV_PROGRAM, 0, 9, 0 },  /* 9: ohi */
        { 190, MEV_OFF, 0, 69, 0 }, { 300, MEV_ON, 0, 69, 127 }, { 500, MEV_OFF, 0, 69, 0 },
        { 2000, MEV_CC, 0, 7, 127 } };
    MusicSong song = test_song();
    song.ev = EV; song.count = 7;
    song.inst[0] = plain(MUS_SINE);
    song.prog = PROG; song.nprog = 2;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 441 * 60);
    double b_old = brightness(abuf, 441 * 2, 441 * 9), b_kept = brightness(abuf, 441 * 12, 441 * 18);
    double b_new = brightness(abuf, 441 * 32, 441 * 48);
    CHECK(b_kept < b_old * 1.2);                     /* sama sini vaihdon jälkeenkin */
    CHECK(b_new > b_old * 5);                        /* uusi nuotti sahana */
    mds_play(&mds, &song);                           /* alusta: alkuperäiset soittimet */
    render(&mds, abuf, 441 * 9);
    CHECK(brightness(abuf, 441 * 2, 441 * 9) < b_old * 1.2);

    /* arpeggio-soitin vaihtuu tavalliseksi kesken soinnun: nuotit vapautuvat silti */
    PROG[0] = plain(MUS_SINE);
    song.inst[0] = plain(MUS_SINE);
    song.inst[0].arp = 20;
    static const MusicEvent ARP[] = {
        { 0, MEV_ON, 0, 57, 127 }, { 0, MEV_ON, 0, 64, 127 }, { 100, MEV_PROGRAM, 0, 0, 0 },
        { 150, MEV_ON, 0, 76, 127 }, { 200, MEV_OFF, 0, 57, 0 }, { 200, MEV_OFF, 0, 64, 0 },
        { 200, MEV_OFF, 0, 76, 0 }, { 2000, MEV_CC, 0, 7, 127 } };
    song.ev = ARP; song.count = 8;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 441 * 18);                    /* 180 ms: arpeggio + uusi tavallinen nuotti */
    CHECK_INT(mds_voices(&mds), 2);
    render(&mds, abuf, 441 * 12);                    /* 300 ms: kaikki vapautuneet */
    CHECK_INT(mds_voices(&mds), 0);

    /* orkesterisetti: patarumpu soi sävelkorkeudellaan (43 = G2 = 98 Hz, 48 = C3 = 131 Hz) */
    song = test_song();
    song.inst[9].kit = MUS_KIT_ORCHESTRA;
    static const MusicEvent T43[] = { { 0, MEV_ON, 9, 43, 110 } }, T48[] = { { 0, MEV_ON, 9, 48, 110 } };
    song.ev = T43; song.count = 1;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 44100);
    double z = zc_window(abuf, 26460, 39690, 44100);  /* 600–900 ms: osasävelet vaimenneet */
    CHECK(z > 93 && z < 103);
    song.ev = T48;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 44100);
    z = zc_window(abuf, 26460, 39690, 44100);
    CHECK(z > 124 && z < 137);
    song.inst[9].kit = MUS_KIT_STANDARD;             /* vakiosetissä sama nuotti on tomi */
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 44100);
    CHECK(win_rms(abuf, 26460, 39690) < 1e-4);       /* tomi on jo hiljaa */

    /* pärinä: uudelleenlyönti käyttää samat äänet */
    static MusicEvent ROLL[50];
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < 50; i++) ROLL[i] = (MusicEvent){ (uint32_t)(i * 20), MEV_ON, 9, k ? 57 : 41, 80 };
        song.ev = ROLL; song.count = 50;
        song.inst[9].kit = MUS_KIT_ORCHESTRA;
        mds_init(&mds, 44100, 1);
        mds_play(&mds, &song);
        int mx = 0;
        for (int b = 0; b < 100; b++) {
            render(&mds, abuf, 441);
            if (mds_voices(&mds) > mx) mx = mds_voices(&mds);
        }
        CHECK(mx <= (k ? 4 : 6));                    /* symbaalin 4 osaa, patarummun 5 osasäveltä + isku */
        Stats st = render_stats(&mds, .1f);
        CHECK(st.finite && st.rms > 1e-4);           /* pärinä soi yhä pärinän jälkeen */
    }

    /* orkesterisetin konserttisymbaali soi pidempään kuin vakiosetin; hi-hat on orkesterisetissä
     * nuotti 27 (42 on patarumpu F#) ja soi vakiosetin äänellä */
    static const MusicEvent CY[2][2] = { { { 0, MEV_ON, 9, 57, 100 }, { 0, MEV_ON, 9, 42, 100 } },
                                         { { 0, MEV_ON, 9, 57, 100 }, { 0, MEV_ON, 9, 27, 100 } } };
    double cy[2];
    for (int k = 0; k < 2; k++) {
        song.ev = CY[k]; song.count = 2;
        song.inst[9].kit = k ? MUS_KIT_ORCHESTRA : MUS_KIT_STANDARD;
        mds_init(&mds, 44100, 1);
        mds_play(&mds, &song);
        render(&mds, abuf, 441 * 2);
        CHECK_INT(mds_voices(&mds), k ? 5 : 3);
        render(&mds, abuf, 44100);
        render(&mds, abuf, 22050);                   /* 1,0–1,5 s */
        cy[k] = win_rms(abuf, 0, 22050);
    }
    CHECK(cy[0] < 1e-5 && cy[1] > 1e-4);

    /* jazz, brush, pop: jokainen nuotti soi, ja suljettu hi-hat katkaisee avoimen */
    static MusicEvent ONE[1];
    static const MusicEvent HH[] = { { 0, MEV_ON, 9, 46, 100 }, { 100, MEV_ON, 9, 44, 100 } };
    for (int kit = MUS_KIT_JAZZ; kit <= MUS_KIT_POP; kit++) {
        song.inst[9].kit = (uint8_t)kit;
        for (int n = 25; n <= 87; n++) {
            ONE[0] = (MusicEvent){ 0, MEV_ON, 9, (uint8_t)n, 100 };
            song.ev = ONE; song.count = 1;
            mds_init(&mds, 44100, 1);
            mds_play(&mds, &song);
            Stats st = render_stats(&mds, .1f);
            CHECK(st.finite && st.rms > 1e-5 && st.peak < 1.0f);
        }
        song.ev = HH;
        for (int k = 1; k <= 2; k++) {
            song.count = k;
            mds_init(&mds, 44100, 1);
            mds_play(&mds, &song);
            render(&mds, abuf, 441 * 25);
            cy[k - 1] = win_rms(abuf, 441 * 22, 441 * 25);   /* 220–250 ms */
        }
        CHECK(cy[1] < .05 * cy[0]);
    }
}

/* ---- master-kaiku ------------------------------------------------------------------ */
static void test_reverb(void)
{
    static const MusicEvent HIT[] = { { 0, MEV_ON, 0, 69, 127 }, { 100, MEV_OFF, 0, 69, 0 } };
    MusicSong song = test_song();
    song.ev = HIT; song.count = 2;
    song.inst[0] = plain(MUS_SAW);
    song.inst[0].reverb = .5f;
    song.room = .7f; song.damping = .5f;

    /* ilman kaikua kappale loppuu heti releasen jälkeen */
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 441 * 20);                    /* 200 ms */
    CHECK(!mds_playing(&mds));

    /* kaiulla hiljaisuuden sijaan häntä, joka vaimenee; kappale loppuu vasta hännän jälkeen */
    song.reverb = .4f;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 441 * 20);
    CHECK(mds_playing(&mds));
    CHECK_INT(mds_voices(&mds), 0);
    render(&mds, abuf, 44100);                       /* 0,2–1,2 s */
    double t1 = win_rms(abuf, 0, 4410), t2 = win_rms(abuf, 30870, 35280);
    CHECK(t1 > 1e-3);
    CHECK(t2 < t1 * .5 && t2 > 0);
    double corr = 0, el = 0, er = 0;                 /* stereo: L ja R eroavat */
    for (int i = 0; i < 44100; i++) {
        corr += (double)abuf[2 * i] * abuf[2 * i + 1];
        el += (double)abuf[2 * i] * abuf[2 * i]; er += (double)abuf[2 * i + 1] * abuf[2 * i + 1];
    }
    CHECK(corr / sqrt(el * er) < .9);
    Stats st = render_stats(&mds, 20.0f);
    CHECK(st.finite);
    CHECK(!mds_playing(&mds));                       /* häntä vaimeni, kappale loppui */

    /* lähetys 0 tai CC 91 = 0: kuiva */
    static const MusicEvent CC0[] = { { 0, MEV_CC, 0, 91, 0 }, { 0, MEV_ON, 0, 69, 127 },
                                      { 100, MEV_OFF, 0, 69, 0 } };
    for (int k = 0; k < 2; k++) {
        MusicSong s2 = song;
        if (k) { s2.ev = CC0; s2.count = 3; }
        else s2.inst[0].reverb = 0;
        mds_init(&mds, 44100, 1);
        mds_play(&mds, &s2);
        render(&mds, abuf, 441 * 20);
        render(&mds, abuf, 4410);
        CHECK(win_rms(abuf, 0, 4410) < 1e-6);
    }

    /* kaiku ei muuta kuivaa ääntä: alku (ennen ensimmäistä heijastusta) on sama */
    MusicSong s3 = song;
    s3.reverb = 0;
    mds_init(&mds, 44100, 1);  mds_play(&mds, &song);
    mds_init(&mds2, 44100, 1); mds_play(&mds2, &s3);
    render(&mds, abuf, 441);
    render(&mds2, abuf + 882, 441);
    CHECK(memcmp(abuf, abuf + 882, 882 * sizeof(float)) == 0);

    /* muut näytetaajuudet: 22,05 ja 96 kHz (puskurit mitoitettu 48 kHz:lle) */
    int rates[] = { 22050, 96000 };
    for (int k = 0; k < 2; k++) {
        mds_init(&mds, rates[k], 1);
        mds_play(&mds, &song);
        st = render_stats(&mds, .5f);
        CHECK(st.finite && st.rms > 1e-4);
    }
}

/* ruututila: soittaa kappaleen ruututaajuudella fr (0 = pois) puskuriin out */
static float fbuf[44100 * 2];
static void play_framed(const MusicSong *base, float fr, int rate, float *out, int frames)
{
    static MusicSong song;
    song = *base;
    song.frame_rate = fr;
    mds_init(&mds, rate, 5);
    mds_play(&mds, &song);
    render(&mds, out, frames);
}

static double win_peak(const float *st, int from, int to)         /* vasen kanava */
{
    double p = 0;
    for (int i = from; i < to; i++) if (fabs(st[2 * i]) > p) p = fabs(st[2 * i]);
    return p;
}

static int all_finite(const float *st, int frames)
{
    for (int i = 0; i < 2 * frames; i++) if (!isfinite(st[i])) return 0;
    return 1;
}

static void test_frame_mode(void)
{
    static const MusicEvent A4[] = { { 0, MEV_ON, 0, 69, 127 }, { 1000, MEV_OFF, 0, 69, 0 },
                                     { 2000, MEV_CC, 0, 7, 127 } };
    MusicSong song = test_song();
    song.ev = A4; song.count = 3;

    /* tremolo 5 Hz: ruututilassa voimakkuus pysyy ruudun (20 ms) ajan samana, tasaisena ei;
       ruutu 5 alkaa näytteestä 882 * 5 - 1 = 4409 (t = 0,1 s, jyrkin kohta) */
    song.inst[0] = plain(MUS_SINE);
    song.inst[0].tremolo = 1; song.inst[0].tremolo_rate = 5;
    play_framed(&song, 0, 44100, abuf, 441 * 20);
    double s1 = win_peak(abuf, 4420, 4851), s2 = win_peak(abuf, 4851, 5282);
    CHECK(fabs(s1 / s2 - 1) > .05);
    play_framed(&song, 50, 44100, abuf, 441 * 20);
    double f1 = win_peak(abuf, 4420, 4851), f2 = win_peak(abuf, 4851, 5282);
    CHECK(fabs(f1 / f2 - 1) < .01);
    double f3 = win_peak(abuf, 5300, 5731);          /* seuraava ruutu: porras ylös */
    CHECK(f3 > f2 * 1.1);

    /* frame_off: soitin jättäytyy pois -> bitilleen sama kuin ilman ruututilaa; samoin
       kappale ilman ruututilaa soi aina samoin (oletus ennallaan) */
    song.inst[0].vib_cents = 30; song.inst[0].vib_rate = 6;
    song.inst[0].wave = MUS_PULSE; song.inst[0].pwm = .3f; song.inst[0].pwm_rate = 3;
    play_framed(&song, 0, 44100, abuf, 22050);
    song.inst[0].frame_off = 1;
    play_framed(&song, 50, 44100, fbuf, 22050);
    CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 22050) == 0);
    song.inst[0].frame_off = 0;
    play_framed(&song, 50, 44100, fbuf, 22050);
    CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 22050) != 0);

    /* arpeggio 30 Hz, ruutu 50 Hz: askel pyöristyy kahteen ruutuun (40 ms): A3, E4, A4;
       ruudut k alkavat näytteestä 882 k - 1 */
    static const MusicEvent CHORD[] = {
        { 0, MEV_ON, 0, 57, 127 }, { 0, MEV_ON, 0, 64, 127 }, { 0, MEV_ON, 0, 69, 127 },
        { 400, MEV_OFF, 0, 57, 0 }, { 400, MEV_OFF, 0, 64, 0 }, { 400, MEV_OFF, 0, 69, 0 },
        { 2000, MEV_CC, 0, 7, 127 } };
    song.ev = CHORD; song.count = 7;
    song.inst[0] = plain(MUS_SINE);
    song.inst[0].arp = 30;
    play_framed(&song, 50, 44100, abuf, 441 * 30);
    double z1 = zc_window(abuf, 100, 1700, 44100), z2 = zc_window(abuf, 1800, 3500, 44100);
    double z3 = zc_window(abuf, 3600, 5250, 44100);
    CHECK(z1 > 200 && z1 < 240);
    CHECK(z2 > 305 && z2 < 355);
    CHECK(z3 > 415 && z3 < 465);
    play_framed(&song, 0, 44100, abuf, 441 * 30);    /* tasaisena 33 ms: 67–79 ms jo A4 */
    double zs = zc_window(abuf, 2950, 3500, 44100);
    CHECK(zs > 390);

    /* glide, suodattimen ja syncin pyyhkäisy porrastettuina: äärelliset ja eri kuin tasaisina */
    static const MusicEvent LEG[] = { { 0, MEV_ON, 0, 45, 127 }, { 150, MEV_ON, 0, 57, 127 },
                                      { 160, MEV_OFF, 0, 45, 0 }, { 600, MEV_OFF, 0, 57, 0 },
                                      { 2000, MEV_CC, 0, 7, 127 } };
    song.ev = LEG; song.count = 5;
    song.inst[0] = plain(MUS_SAW);
    song.inst[0].glide = .2f;
    song.inst[0].filter = MUS_FILTER_LOW; song.inst[0].cutoff = 600; song.inst[0].resonance = 2;
    song.inst[0].filter_env = 3; song.inst[0].filter_decay = .3f;
    song.inst[0].sync = 1.5f; song.inst[0].sync_env = 1; song.inst[0].sync_decay = .3f;
    static const int RATES[] = { 44100, 48000 };
    static const float FRS[] = { 50, 60 };
    for (int r = 0; r < 2; r++) {
        int n = RATES[r] * 7 / 10;
        play_framed(&song, 0, RATES[r], abuf, n);
        play_framed(&song, FRS[r], RATES[r], fbuf, n);
        CHECK(all_finite(fbuf, n));
        CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * (size_t)n) != 0);
        CHECK(win_rms(fbuf, RATES[r] / 10, RATES[r] / 2) > 1e-3);
    }
    /* suodattimen porras: kirkkaus pysyy ruudun ajan samana (20 ms: 4409..5291) */
    static const MusicEvent ONE[] = { { 0, MEV_ON, 0, 69, 127 }, { 600, MEV_OFF, 0, 69, 0 },
                                      { 2000, MEV_CC, 0, 7, 127 } };
    song.ev = ONE; song.count = 3;
    song.inst[0].sync = 0; song.inst[0].glide = 0; song.inst[0].resonance = .707f;
    song.inst[0].filter_decay = 1;                   /* 0,1–0,12 s: rajataajuus laskee 0,2 oktaavia */
    play_framed(&song, 50, 44100, fbuf, 441 * 20);
    double b1 = brightness(fbuf, 4420, 4821), b2 = brightness(fbuf, 4851, 5252);   /* 4 jaksoa */
    double b3 = brightness(fbuf, 5300, 5701);
    CHECK(fabs(b1 / b2 - 1) < .05);
    CHECK(b3 < b2 * .92);

    /* rummut: tomin putoava sävel porrastuu, ja frame = 0 rumpukanavalla pitää tasaisena */
    static const MusicEvent TOM[] = { { 0, MEV_ON, 9, 45, 127 }, { 2000, MEV_CC, 9, 7, 127 } };
    song = test_song();
    song.ev = TOM; song.count = 2;
    play_framed(&song, 0, 44100, abuf, 441 * 30);
    play_framed(&song, 50, 44100, fbuf, 441 * 30);
    CHECK(all_finite(fbuf, 441 * 30));
    CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 441 * 30) != 0);
    song.inst[9].frame_off = 1;
    play_framed(&song, 50, 44100, fbuf, 441 * 30);
    CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 441 * 30) == 0);
}

/* FM: soittaa yhden nuotin soittimella in, nopeudella vel, puskuriin out (1 s, 44,1 kHz) */
static void play_fm(const MusicInstrument *in, int note, int vel, float fr, float *out)
{
    static MusicEvent ev[3];
    ev[0] = (MusicEvent){ 0, MEV_ON, 0, (uint8_t)note, (uint8_t)vel };
    ev[1] = (MusicEvent){ 900, MEV_OFF, 0, (uint8_t)note, 0 };
    ev[2] = (MusicEvent){ 2000, MEV_CC, 0, 7, 127 };
    MusicSong song = test_song();
    song.ev = ev; song.count = 3;
    song.inst[0] = *in;
    play_framed(&song, fr, 44100, out, 44100);
}

static MusicInstrument fm_inst(int wave, float ratio, float index)
{
    MusicInstrument in = plain(wave);
    in.fm_ratio = ratio; in.fm_index = index; in.fm_decay = .5f;
    return in;
}

static void test_fm(void)
{
    /* FM pois (indeksi 0): bitilleen sama kuin ennen, sinillä ja pulssilla */
    for (int w = 0; w < 2; w++) {
        int wave = w ? MUS_PULSE : MUS_SINE;
        MusicInstrument a = plain(wave), b = fm_inst(wave, 3, 0);
        play_fm(&a, 69, 127, 0, abuf);
        play_fm(&b, 69, 127, 0, fbuf);
        CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 44100) == 0);
    }
    /* indeksi kirkastaa; ratio 1 ja pieni indeksi: perustaajuus säilyy (ikkunat 4 jaksoa = 401 näytettä) */
    MusicInstrument in = plain(MUS_SINE);
    play_fm(&in, 69, 127, 0, abuf);
    double b0 = brightness(abuf, 8820, 9221);
    in = fm_inst(MUS_SINE, 1, 2);
    play_fm(&in, 69, 127, 0, fbuf);
    double b2 = brightness(fbuf, 8820, 9221);
    CHECK(b2 > 2 * b0);
    CHECK(all_finite(fbuf, 44100));
    in = fm_inst(MUS_SINE, 1, .5f);
    play_fm(&in, 69, 127, 0, fbuf);
    double z = zc_window(fbuf, 4410, 30000, 44100);
    CHECK(z > 425 && z < 455);
    /* indeksin verho: > 0 tummenee ajan myötä, < 0 kirkastuu (vaski) */
    in = fm_inst(MUS_SINE, 1, 0);
    in.fm_env = 4; in.fm_decay = .3f;
    play_fm(&in, 69, 127, 0, fbuf);
    CHECK(brightness(fbuf, 882, 1283) > 2 * brightness(fbuf, 26460, 26861));
    in = fm_inst(MUS_SINE, 1, 3);
    in.fm_env = -3; in.fm_decay = .3f;
    play_fm(&in, 69, 127, 0, fbuf);
    CHECK(brightness(fbuf, 10, 411) * 2 < brightness(fbuf, 26460, 26861));   /* indeksi nousee nopeasti */
    /* voimakkuus kirkastaa (fm_vel), takaisinkytkentä kirkastaa */
    in = fm_inst(MUS_SINE, 1, 0);
    in.fm_vel = 3;
    play_fm(&in, 69, 127, 0, abuf);
    play_fm(&in, 69, 40, 0, fbuf);
    CHECK(brightness(abuf, 8820, 9221) > 1.5 * brightness(fbuf, 8820, 9221));
    in = fm_inst(MUS_SINE, 1, 1);
    play_fm(&in, 69, 127, 0, abuf);
    in.fm_feedback = 1;
    play_fm(&in, 69, 127, 0, fbuf);
    CHECK(brightness(fbuf, 8820, 9221) > 1.05 * brightness(abuf, 8820, 9221));   /* vain modulaattoriin */
    CHECK(all_finite(fbuf, 44100));
    /* Carsonin raja: C8 (4186 Hz), ratio 4 -> sivuäänet Nyquistin yli -> indeksi 0 = pelkkä sini */
    in = plain(MUS_SINE);
    play_fm(&in, 108, 127, 0, abuf);
    in = fm_inst(MUS_SINE, 4, 20);
    play_fm(&in, 108, 127, 0, fbuf);
    CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 44100) == 0);
    /* kiinteä modulaattori (fm_hz): A4:llä 880 Hz on sama kuin ratio 2 (fm_ratio ohitetaan), A5:llä eri */
    for (int n = 69; n <= 81; n += 12) {
        in = fm_inst(MUS_SINE, 2, 2);
        play_fm(&in, n, 127, 0, abuf);
        in = fm_inst(MUS_SINE, 7, 2);
        in.fm_hz = 880;
        play_fm(&in, n, 127, 0, fbuf);
        double d = 0;
        for (int i = 0; i < 2 * 4410; i++) d = fmax(d, fabs(abuf[i] - fbuf[i]));
        CHECK(n == 69 ? d == 0 : d > .05);
        CHECK(all_finite(fbuf, 44100));
    }
    /* Carsonin raja lasketaan kiinteästä taajuudesta: C8 + 180 Hz mahtuu, C8 + 8 kHz indeksillä 20 rajataan */
    in = fm_inst(MUS_SINE, 4, 20);
    in.fm_hz = 180;
    play_fm(&in, 108, 127, 0, fbuf);
    in = plain(MUS_SINE);
    play_fm(&in, 108, 127, 0, abuf);
    CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 44100) != 0);
    /* SID–FM-hybridi: pulssi + FM eroaa pulssista; detune ja sync FM:n kanssa */
    in = plain(MUS_PULSE);
    play_fm(&in, 57, 127, 0, abuf);
    in = fm_inst(MUS_PULSE, 2, 1);
    play_fm(&in, 57, 127, 0, fbuf);
    CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 44100) != 0);
    CHECK(all_finite(fbuf, 44100));
    in.detune = 10;
    play_fm(&in, 57, 127, 0, fbuf);
    CHECK(all_finite(fbuf, 44100) && win_rms(fbuf, 4410, 30000) > 1e-3);
    in = fm_inst(MUS_SAW, 1.5f, 1);
    in.sync = 2;
    play_fm(&in, 57, 127, 0, fbuf);
    CHECK(all_finite(fbuf, 44100) && win_rms(fbuf, 4410, 30000) > 1e-3);
    /* ruututila: indeksi porrastuu, kirkkaus pysyy ruudun ajan (ruutu 5: 4409..5291) */
    in = fm_inst(MUS_SINE, 1, 0);
    in.fm_env = 4; in.fm_decay = 1;
    play_fm(&in, 69, 127, 50, fbuf);
    double c1 = brightness(fbuf, 4420, 4821), c2 = brightness(fbuf, 4851, 5252);
    double c3 = brightness(fbuf, 5300, 5701);
    CHECK(fabs(c1 / c2 - 1) < .05);
    CHECK(c3 < c2 * .97);                            /* porras: indeksi 2,0 -> 1,75 */
}

/* jouset: soittaa tapahtumat ev soittimella in puskuriin out (1 s, 44,1 kHz) */
static void play_bowed(const MusicInstrument *in, const MusicEvent *ev, int count, float *out)
{
    MusicSong song = test_song();
    song.ev = ev; song.count = count;
    song.inst[0] = *in;
    play_framed(&song, 0, 44100, out, 44100);
}

static double diff_rms(const float *a, const float *b, int from, int to)
{
    double sum = 0;
    for (int i = from; i < to; i++) { double d = a[2 * i] - b[2 * i]; sum += d * d; }
    return sqrt(sum / (to - from));
}

static double bright_spread(const float *st, int from, int to, int w)   /* kirkkauden suhteellinen hajonta */
{
    double s = 0, s2 = 0;
    int n = 0;
    for (int i = from; i + w <= to; i += w, n++) { double b = brightness(st, i, i + w); s += b; s2 += b * b; }
    double mean = s / n;
    return sqrt(s2 / n - mean * mean) / mean;
}

static void test_bowed(void)
{
    static const MusicEvent LOUD[] = { { 0, MEV_CC, 0, 11, 127 }, { 0, MEV_ON, 0, 57, 127 },
                                       { 950, MEV_OFF, 0, 57, 0 }, { 2000, MEV_CC, 0, 7, 127 } };
    static const MusicEvent SOFTX[] = { { 0, MEV_CC, 0, 11, 40 }, { 0, MEV_ON, 0, 57, 127 },
                                        { 950, MEV_OFF, 0, 57, 0 }, { 2000, MEV_CC, 0, 7, 127 } };
    static const MusicEvent QUIET[] = { { 0, MEV_ON, 0, 57, 40 }, { 950, MEV_OFF, 0, 57, 0 },
                                        { 2000, MEV_CC, 0, 7, 127 } };
    MusicInstrument base = plain(MUS_SAW);
    base.filter = MUS_FILTER_LOW; base.cutoff = 1500;
    base.vib_cents = 20; base.vib_rate = 5.5f;

    /* neutraalit arvot: täysi ilmaisu ja täysi voimakkuus = bitilleen sama kuin ilman avaimia */
    MusicInstrument in = base;
    play_bowed(&in, LOUD, 4, abuf);
    in.filter_expr = 2; in.vel_attack = 3;
    play_bowed(&in, LOUD, 4, fbuf);
    CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 44100) == 0);

    /* ilmaisu kirkastaa: CC 11 = 40 tummempi kuin 127 (kirkkaus on tasosta riippumaton) */
    play_bowed(&in, SOFTX, 4, fbuf);
    CHECK(brightness(fbuf, 8820, 17640) < .7 * brightness(abuf, 8820, 17640));
    in.filter_expr = 0;
    play_bowed(&in, SOFTX, 4, fbuf);
    CHECK(fabs(brightness(fbuf, 8820, 17640) / brightness(abuf, 8820, 17640) - 1) < .02);

    /* hiljainen nuotti alkaa hitaammin */
    in = base;
    in.attack = .1f; in.vel_attack = 2;
    play_bowed(&in, LOUD, 4, abuf);
    play_bowed(&in, QUIET, 3, fbuf);
    double ra = win_rms(abuf, 0, 1323) / win_rms(abuf, 13230, 17640);
    double rq = win_rms(fbuf, 0, 1323) / win_rms(fbuf, 13230, 17640);
    CHECK(rq < .7 * ra);

    /* vibraton viive: alussa sävel lähes suora, myöhemmin täysi vibrato */
    static const MusicEvent A4[] = { { 0, MEV_ON, 0, 69, 127 }, { 950, MEV_OFF, 0, 69, 0 },
                                     { 2000, MEV_CC, 0, 7, 127 } };
    MusicInstrument still = plain(MUS_SINE);
    play_bowed(&still, A4, 3, abuf);
    in = still;
    in.vib_cents = 50; in.vib_rate = 5;
    play_bowed(&in, A4, 3, fbuf);
    double d_now = diff_rms(abuf, fbuf, 0, 2646);
    in.vibrato_delay = .5f;
    play_bowed(&in, A4, 3, fbuf);
    double d_early = diff_rms(abuf, fbuf, 0, 2646), d_late = diff_rms(abuf, fbuf, 35280, 39690);
    CHECK(d_early < .2 * d_now);
    CHECK(d_late > 5 * d_early);

    /* vaihteleva vibrato: kaksi samaa nuottia eroavat, mutta renderöinti toistuu samana */
    static const MusicEvent TWO[] = { { 0, MEV_ON, 0, 69, 127 }, { 400, MEV_OFF, 0, 69, 0 },
                                      { 500, MEV_ON, 0, 69, 127 }, { 900, MEV_OFF, 0, 69, 0 },
                                      { 2000, MEV_CC, 0, 7, 127 } };
    in = still;
    in.vib_cents = 30; in.vib_rate = 5;
    play_bowed(&in, TWO, 5, abuf);
    CHECK(diff_rms(abuf, abuf + 2 * 22050, 441, 13230) < 1e-6);   /* ilman vaihtelua samat */
    in.vibrato_var = 1;
    play_bowed(&in, TWO, 5, abuf);
    CHECK(diff_rms(abuf, abuf + 2 * 22050, 441, 13230) > 1e-3);
    play_bowed(&in, TWO, 5, fbuf);
    CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 44100) == 0);

    /* vibrato heiluttaa sävyä: kirkkaus vaihtelee 2 jakson ikkunoissa (A3: 401 näytettä) */
    in = base;
    in.cutoff = 1000; in.vib_cents = 30; in.vib_rate = 5;
    play_bowed(&in, LOUD, 4, abuf);
    in.vibrato_tone = 1;
    play_bowed(&in, LOUD, 4, fbuf);
    CHECK(all_finite(fbuf, 44100));
    CHECK(bright_spread(fbuf, 13230, 39690, 401) > 3 * bright_spread(abuf, 13230, 39690, 401));
}

static void test_bow_attack(void)
{
    static const MusicEvent A4[] = { { 0, MEV_ON, 0, 69, 127 }, { 950, MEV_OFF, 0, 69, 0 },
                                     { 2000, MEV_CC, 0, 7, 127 } };
    /* scoop: sävel alkaa alakanttiin (100 senttiä, 0,2 s) ja nousee paikalleen */
    MusicInstrument in = plain(MUS_SINE);
    in.scoop = 100; in.scoop_time = .2f;
    play_bowed(&in, A4, 3, fbuf);
    double z0 = zc_window(fbuf, 220, 3750, 44100), z1 = zc_window(fbuf, 13230, 39690, 44100);
    CHECK(z0 < 432);
    CHECK(z1 > 436 && z1 < 444);
    MusicInstrument still = plain(MUS_SINE);                       /* pelkkä scoop_time: ei vaikutusta */
    play_bowed(&still, A4, 3, abuf);
    in = still; in.scoop_time = .3f;
    play_bowed(&in, A4, 3, fbuf);
    CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 44100) == 0);
}

static double lr_balance(const float *st, int from, int to)      /* oikea / vasen rms */
{
    double l = 0, r = 0;
    for (int i = from; i < to; i++) { l += (double)st[2 * i] * st[2 * i]; r += (double)st[2 * i + 1] * st[2 * i + 1]; }
    return sqrt(r / l);
}

static double max_d2(const float *st, int from, int to)          /* suurin toinen erotus: napsu */
{
    double mx = 0;
    for (int i = from + 1; i < to - 1; i++) {
        double d = fabs(st[2 * i + 2] - 2 * st[2 * i] + st[2 * i - 2]);
        if (d > mx) mx = d;
    }
    return mx;
}

static void test_retrigger(void)
{
    /* sama nuotti heti edellisen perään (release vielä soi): vanha häivytetään, ei hyppyä nollaan */
    static const MusicEvent REP[] = { { 0, MEV_ON, 0, 69, 127 }, { 500, MEV_OFF, 0, 69, 0 },
                                      { 505, MEV_ON, 0, 69, 127 }, { 600, MEV_OFF, 0, 69, 0 },
                                      { 2000, MEV_CC, 0, 7, 127 } };
    MusicInstrument in = plain(MUS_SINE);
    in.attack = .002f; in.release = .3f;
    play_bowed(&in, REP, 5, abuf);
    double peak = win_peak(abuf, 4410, 22000);                    /* vanha tapa: hyppy ≈ koko amplitudi */
    CHECK(max_d2(abuf, 22000, 22700) < .03 * peak);
    CHECK(all_finite(abuf, 44100));
    CHECK(win_rms(abuf, 22500, 26000) > .5 * win_rms(abuf, 8820, 13230));    /* uusi nuotti soi */
    CHECK(win_rms(abuf, 44100 - 4410, 44100) < 1e-3);                        /* ja päättyy */
}

/* osasävelen taso (Goertzel) vasemmasta kanavasta */
static double goertzel(const float *st, int from, int to, double hz)
{
    double w = 2 * cos(2 * 3.14159265358979 * hz / 44100), s1 = 0, s2 = 0;
    for (int i = from; i < to; i++) { double s0 = st[2 * i] + w * s1 - s2; s2 = s1; s1 = s0; }
    return sqrt(s1 * s1 + s2 * s2 - w * s1 * s2) / (to - from);
}

#if MDS_WAVETABLE
static void play_table(int table, int table2, float morph, int note, float *out)
{
    static MusicEvent EV[3];
    EV[0] = (MusicEvent){ 0, MEV_ON, 0, (uint8_t)note, 100 };
    EV[1] = (MusicEvent){ 900, MEV_OFF, 0, (uint8_t)note, 0 };
    EV[2] = (MusicEvent){ 2000, MEV_CC, 0, 7, 127 };
    MusicInstrument in = plain(MUS_TABLE);
    in.table = (uint8_t)table; in.table2 = (uint8_t)table2; in.morph = morph;
    play_bowed(&in, EV, 3, out);
}

#endif

static void test_wavetable(void)
{
#if MDS_WAVETABLE
    /* taso: suunnilleen kuin saha (±3 dB) */
    MusicInstrument saw = plain(MUS_SAW);
    static const MusicEvent A3[] = { { 0, MEV_ON, 0, 57, 100 }, { 900, MEV_OFF, 0, 57, 0 }, { 2000, MEV_CC, 0, 7, 127 } };
    play_bowed(&saw, A3, 3, abuf);
    double rs = win_rms(abuf, 4410, 30000);
    for (int w = 0; w < MDS_WT_TABLES; w++) {
        play_table(w, w, 0, 57, fbuf);
        double r = win_rms(fbuf, 4410, 30000);
        CHECK(r > .7 * rs && r < 1.41 * rs);
        CHECK(all_finite(fbuf, 44100));
    }
    /* vokaali a: formantti F1 ≈ 800 Hz pysyy paikallaan sävelen vaihtuessa (A2 ja A3) */
    for (int k = 0; k < 2; k++) {
        double f = k ? 220 : 110;
        play_table(0, 0, 0, k ? 57 : 45, fbuf);
        double near = goertzel(fbuf, 4410, 30870, k ? 880 : 770), lowh = goertzel(fbuf, 4410, 30870, 2 * f);
        CHECK(near > 1.5 * lowh);
    }
    /* u on tummempi kuin a: ylempi osasävel suhteessa perussäveleen */
    play_table(0, 0, 0, 57, fbuf);
    double ra = goertzel(fbuf, 4410, 30870, 1100) / goertzel(fbuf, 4410, 30870, 220);
    play_table(4, 4, 0, 57, fbuf);
    double ru = goertzel(fbuf, 4410, 30870, 1100) / goertzel(fbuf, 4410, 30870, 220);
    CHECK(ra > 4 * ru);
    /* kaistarajaus: korkea plenum (C8) ei laskostu: osasävelten teho ≈ koko teho */
    play_table(7, 7, 0, 108, fbuf);
    double tot = 0, harm = 0, f8 = 440 * pow(2, (108 - 69) / 12.0);
    for (int i = 4410; i < 30870; i++) tot += (double)fbuf[2 * i] * fbuf[2 * i];
    tot /= (30870 - 4410);
    for (int k = 1; k * f8 < 22050; k++) { double a = goertzel(fbuf, 4410, 30870, k * f8); harm += 2 * a * a; }
    CHECK(harm > .97 * tot);
    /* liukuma: morph 1 = toinen aalto */
    play_table(0, 4, 1, 57, abuf);
    play_table(4, 4, 0, 57, fbuf);
    CHECK(diff_rms(abuf, fbuf, 0, 44100) < 1e-6);
#endif
}

/* dronet: PPG-pyyhkäisy, hidas LFO, unison ja kohinakerros */
static double side_rms(const float *st, int from, int to)         /* (L − R) / 2 */
{
    double sum = 0;
    for (int i = from; i < to; i++) { double d = .5 * (st[2 * i] - st[2 * i + 1]); sum += d * d; }
    return sqrt(sum / (to - from));
}

static void test_drone(void)
{
    static const MusicEvent A3[] = { { 0, MEV_ON, 0, 57, 100 }, { 900, MEV_OFF, 0, 57, 0 }, { 2000, MEV_CC, 0, 7, 127 } };
#if MDS_WAVETABLE
    /* sarja: morph 0,5 kuuden aallon sarjassa (digi 10..15) = aaltojen 12 ja 13 puoliväli */
    MusicInstrument in = plain(MUS_TABLE);
    in.table = 10; in.table2 = 15; in.sweep = 1; in.morph = .5f;
    play_bowed(&in, A3, 3, abuf);
    play_table(12, 13, .5f, 57, fbuf);
    CHECK(diff_rms(abuf, fbuf, 0, 44100) < 1e-6);
    in.morph = 1; play_bowed(&in, A3, 3, abuf);                    /* pää: viimeinen aalto */
    play_table(15, 15, 0, 57, fbuf);
    CHECK(diff_rms(abuf, fbuf, 0, 44100) < 1e-6);
    in.table = 15; in.table2 = 10; in.morph = .2f;                 /* toisin päin: 15 -> 10 */
    play_bowed(&in, A3, 3, abuf);
    play_table(14, 13, 0, 57, fbuf);
    CHECK(diff_rms(abuf, fbuf, 0, 44100) < 1e-6);
    /* hidas LFO sekoitukseen: kirkkaus vaihtelee ajassa, ilman LFO:ta pysyy */
    in = plain(MUS_TABLE);
    in.table = 4; in.table2 = 0; in.morph = .5f;                   /* u <-> a */
    play_bowed(&in, A3, 3, abuf);
    double still = bright_spread(abuf, 4410, 35280, 2205);
    in.mod_rate = 2; in.morph_lfo = .5f;
    play_bowed(&in, A3, 3, abuf);
    double moving = bright_spread(abuf, 4410, 35280, 2205);
    CHECK(moving > 5 * still && moving > .05);
    play_bowed(&in, A3, 3, fbuf);                                  /* sama siemen: sama tulos */
    CHECK(diff_rms(abuf, fbuf, 0, 44100) == 0);
    in.mod_shape = 1;                                              /* satunnainen: rajoissaan */
    play_bowed(&in, A3, 3, abuf);
    CHECK(all_finite(abuf, 44100) && win_peak(abuf, 0, 44100) < 3);
    CHECK(bright_spread(abuf, 4410, 35280, 2205) > 2 * still);
#endif
    /* hidas LFO suodattimeen */
    MusicInstrument sw = plain(MUS_SAW);
    sw.filter = MUS_FILTER_LOW; sw.cutoff = 1000; sw.resonance = .707f;
    play_bowed(&sw, A3, 3, abuf);
    double fs = bright_spread(abuf, 4410, 35280, 2205);
    sw.mod_rate = 1.5f; sw.filter_lfo = 1.5f;
    play_bowed(&sw, A3, 3, abuf);
    CHECK(bright_spread(abuf, 4410, 35280, 2205) > 5 * fs);
    /* unison: 5 ääntä, leveä stereo, teho ennallaan */
    MusicSong song = test_song();
    song.inst[0] = plain(MUS_SAW);
    song.ev = A3; song.count = 3;
    mds_init(&mds, 44100, 5);
    mds_play(&mds, &song);
    render(&mds, fbuf, 4410);
    CHECK(mds_voices(&mds) == 1);
    play_bowed(&song.inst[0], A3, 3, fbuf);
    double r1 = win_rms(fbuf, 4410, 35280), s1 = side_rms(fbuf, 4410, 35280);
    song.inst[0].unison = 5; song.inst[0].unison_detune = 20; song.inst[0].unison_width = .8f;
    mds_init(&mds, 44100, 5);
    mds_play(&mds, &song);
    render(&mds, abuf, 4410);
    CHECK(mds_voices(&mds) == 5);
    play_bowed(&song.inst[0], A3, 3, abuf);
    double r5 = win_rms(abuf, 4410, 35280), s5 = side_rms(abuf, 4410, 35280);
    CHECK(r5 > .6 * r1 && r5 < 1.4 * r1);
    CHECK(s1 < 1e-6 && s5 > .2 * r5);
    CHECK(all_finite(abuf, 44100));
    /* kohinakerros: kirkkaampi, tasoltaan hallittu */
    MusicInstrument si = plain(MUS_SINE);
    play_bowed(&si, A3, 3, abuf);
    double b0 = brightness(abuf, 4410, 35280), q0 = win_rms(abuf, 4410, 35280);
    si.noise = .5f;
    play_bowed(&si, A3, 3, abuf);
    CHECK(brightness(abuf, 4410, 35280) > 5 * b0);
    CHECK(win_rms(abuf, 4410, 35280) < 2 * q0);
}

static void test_drum_quality(void)
{
    MusicSong song = test_song();
    song.inst[9].kit = MUS_KIT_ORCHESTRA;
    /* setin osilla on paikkansa: konserttisymbaalit oikealla, matala patarumpu vasemmalla */
    static const MusicEvent CY[] = { { 0, MEV_ON, 9, 57, 100 } }, TI[] = { { 0, MEV_ON, 9, 41, 100 } };
    song.ev = CY; song.count = 1;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 22050);
    CHECK(lr_balance(abuf, 0, 22050) > 1.2);
    song.ev = TI;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 22050);
    CHECK(lr_balance(abuf, 0, 22050) < .85);

    /* kova lyönti on kirkkaampi kuin hiljainen (tason lisäksi) */
    double zc[2];
    for (int k = 0; k < 2; k++) {
        static MusicEvent ONE[1];
        ONE[0] = (MusicEvent){ 0, MEV_ON, 9, 43, (uint8_t)(k ? 127 : 40) };
        song.ev = ONE; song.count = 1;
        mds_init(&mds, 44100, 1);
        mds_play(&mds, &song);
        render(&mds, abuf, 22050);
        double e = 0, d = 0;
        for (int i = 1; i < 4410; i++) { e += abuf[2 * i] * abuf[2 * i]; d += (abuf[2 * i] - abuf[2 * i - 2]) * (abuf[2 * i] - abuf[2 * i - 2]); }
        zc[k] = sqrt(d / e);
    }
    CHECK(zc[1] > 1.1 * zc[0]);

    /* pärinä: uudelleenlyönti nousee soivasta tasosta, ei hyppää (ennen: taso hyppäsi huippuun) */
    static MusicEvent ROLL[30];
    for (int i = 0; i < 30; i++) ROLL[i] = (MusicEvent){ (uint32_t)(i * 30), MEV_ON, 9, 43, (uint8_t)(60 + i * 2) };
    song.ev = ROLL; song.count = 30;
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render(&mds, abuf, 44100);
    double peak = win_peak(abuf, 0, 44100);
    CHECK(max_d2(abuf, 1400, 39000) < .05 * peak);
    CHECK(all_finite(abuf, 44100));
}

static void test_section(void)
{
    static const MusicEvent A4[] = { { 0, MEV_ON, 0, 69, 127 }, { 950, MEV_OFF, 0, 69, 0 },
                                     { 2000, MEV_CC, 0, 7, 127 } };
    /* vireen vaellus: sävel erkanee suorasta, mutta pysyy ±drift-senttien sisällä; toistuu samana */
    MusicInstrument still = plain(MUS_SINE), in = still;
    play_bowed(&still, A4, 3, abuf);
    in.drift = 40;
    play_bowed(&in, A4, 3, fbuf);
    CHECK(diff_rms(abuf, fbuf, 30870, 39690) > .3 * win_rms(abuf, 30870, 39690));
    double z = zc_window(fbuf, 8820, 39690, 44100);
    CHECK(z > 428 && z < 452);                                     /* 40 senttiä ≈ ±10 Hz */
    CHECK(all_finite(fbuf, 44100));
    play_bowed(&in, A4, 3, abuf);
    CHECK(memcmp(abuf, fbuf, sizeof(float) * 2 * 44100) == 0);

    /* stereohajonta: peräkkäiset nuotit eri kohtiin; ilman hajontaa keskellä */
    static const MusicEvent TWO[] = { { 0, MEV_ON, 0, 69, 127 }, { 400, MEV_OFF, 0, 69, 0 },
                                      { 500, MEV_ON, 0, 69, 127 }, { 900, MEV_OFF, 0, 69, 0 },
                                      { 2000, MEV_CC, 0, 7, 127 } };
    in = still;
    play_bowed(&in, TWO, 5, abuf);
    CHECK(fabs(lr_balance(abuf, 441, 13230) - 1) < 1e-6 && fabs(lr_balance(abuf, 22491, 35280) - 1) < 1e-6);
    in.spread = 1;
    play_bowed(&in, TWO, 5, abuf);
    double b1 = lr_balance(abuf, 441, 13230), b2 = lr_balance(abuf, 22491, 35280);
    CHECK(fabs(b1 - b2) > .05);
    CHECK(fabs(b1 - 1) > .01 || fabs(b2 - 1) > .01);
}

/* modaalisynteesi: materiaalit, iskun kovuus, vire, hajonta ja hankaus */
static void test_modal(void)
{
    MusicInstrument in = plain(MUS_MODAL);
    in.decay = .8f; in.strike = .3f; in.hardness = .7f;
    double lo = 1e9, hi = 0;
    for (int k = 0; k < MUS_MATERIALS; k++) {               /* kaikki soivat, tasot lähellä toisiaan */
        in.material = (uint8_t)k;
        play_note(&in, 100, 900);
        double p = win_peak(abuf, 0, 44100);
        CHECK(all_finite(abuf, 44100));
        if (p < lo) lo = p;
        if (p > hi) hi = p;
        CHECK(win_rms(abuf, 38000, 44100) < .01 * win_rms(abuf, 0, 4410));   /* sointi on ohi decayssa */
    }
    CHECK(lo > .04 && hi < .15 && hi < 2 * lo);          /* taso 0,1 */
    CHECK(mds_voices(&mds) == 0);
    in.hardness = .1f;                                       /* pehmeä nuija: korkeat sävelet eivät pamahda */
    for (int k = 0; k < MUS_MATERIALS; k++)
        for (in.transpose = -24; in.transpose <= 36; in.transpose += 4) {
            in.material = (uint8_t)k;
            play_note(&in, 100, 900);
            CHECK(win_peak(abuf, 0, 44100) < .2);
        }
    in.transpose = 0; in.hardness = .7f;
    in.material = MUS_MAT_WOOD;                              /* vire: A4 = 440 Hz */
    play_note(&in, 100, 900);
    CHECK(goertzel(abuf, 0, 22050, 440) > 10 * goertzel(abuf, 0, 22050, 466.16));
    in.material = MUS_MAT_BAR; in.hardness = 0;              /* pehmeä nuija on tummempi */
    play_note(&in, 100, 900);
    double soft = goertzel(abuf, 0, 8820, 1213) / goertzel(abuf, 0, 8820, 440);
    in.hardness = 1;
    play_note(&in, 100, 900);
    CHECK(goertzel(abuf, 0, 8820, 1213) / goertzel(abuf, 0, 8820, 440) > 5 * soft);
    in.material = MUS_MAT_PLANK; in.decay = .1f; in.creak = 30; in.creak_var = .5f;   /* hankaus: koko nuotin ajan */
    play_note(&in, 100, 700);
    CHECK(all_finite(abuf, 44100));
    CHECK(win_rms(abuf, 22050, 30000) > .3 * win_rms(abuf, 4410, 13230));
    CHECK(win_rms(abuf, 39690, 44100) < 1e-5);
}

/* kieli: vire koko alueella, sointi ajassaan, vaimennus, vibrato, unison ja linjojen riittävyys */
static double note_pitch(const MusicInstrument *in, int note)   /* sentteinä oikeasta: Goertzel-huippu */
{
    static MusicEvent e[2];
    double f = 440 * pow(2, (note - 69) / 12.0), best = 0, at = 0;
    e[0] = (MusicEvent){ 0, MEV_ON, 0, (uint8_t)note, 100 };
    e[1] = (MusicEvent){ 2000, MEV_CC, 0, 7, 127 };
    play_bowed(in, e, 2, abuf);
    for (double c = -30; c <= 30; c += .5) {
        double g = goertzel(abuf, 0, 44100, f * pow(2, c / 1200));
        if (g > best) { best = g; at = c; }
    }
    return at;
}

static void test_string(void)
{
    MusicInstrument in = plain(MUS_STRING);
    in.decay = 4; in.strike = .2f; in.hardness = .8f; in.damp = .5f;
    static const int NOTES[] = { 33, 45, 57, 64, 69, 76, 81, 88, 96 };
    for (int i = 0; i < 9; i++) {
        double c = note_pitch(&in, NOTES[i]);
        CHECK(fabs(c) <= 2.5);
        double p = win_peak(abuf, 0, 44100);
        CHECK(p > .04 && p < .16);
    }
    in.stiff = 1;                                            /* jäykkä kieli: perussävel vireessä … */
    for (int i = 0; i < 9; i++) { CHECK(fabs(note_pitch(&in, NOTES[i])) <= 2.5); CHECK(all_finite(abuf, 44100)); }
    in.stiff = .5f; in.damp = .2f;
    note_pitch(&in, 72);                                     /* … ja 12. osasävel noin 30 senttiä yläkantissa */
    double p12 = 12 * 440 * pow(2, 3 / 12.0);
    CHECK(goertzel(abuf, 0, 22050, p12 * pow(2, 32 / 1200.0)) > 5 * goertzel(abuf, 0, 22050, p12));
    in.stiff = 0; in.damp = 0;                               /* decay_key: matala soi pidempään, korkea lyhyemmin */
    in.decay = 1;
    double left[3];
    for (int k = 0; k < 3; k++) {
        in.decay_key = .7f; in.transpose = k * 24 - 33;      /* C2, C4, C6 */
        play_note(&in, 100, 900);
        left[k] = win_rms(abuf, 17640, 22050) / win_rms(abuf, 0, 4410);
    }
    CHECK(left[0] > 2 * left[1] && left[1] > 2 * left[2]);
    in.decay_key = 0; in.transpose = 0; in.damp = .5f;
    in.decay = 1;                                            /* T60: puolessa sekunnissa -30 dB */
    in.damp = 0; in.hardness = 0; in.strike = .5f;
    play_note(&in, 100, 900);
    double db = 20 * log10(win_rms(abuf, 22050, 24255) / win_rms(abuf, 0, 2205));
    CHECK(db < -24 && db > -36);
    in.decay = 3; in.hardness = 1; in.strike = .13f;         /* damp: ylä-äänet katoavat nopeammin */
    double r[2];
    for (int k = 0; k < 2; k++) {
        in.damp = k ? .9f : .1f;
        play_note(&in, 100, 990);
        r[k] = goertzel(abuf, 17640, 35280, 3080) / goertzel(abuf, 17640, 35280, 440);
    }
    CHECK(r[0] > 5 * r[1]);
    in.damp = .3f; in.vib_cents = 25; in.vib_rate = 6;       /* vibrato ei räjäytä silmukkaa */
    in.body = 1;
    play_note(&in, 127, 990);
    CHECK(all_finite(abuf, 44100) && win_peak(abuf, 0, 44100) < .4);
    in.vib_cents = 0;
    MusicSong song = test_song();                            /* enemmän nuotteja kuin viivelinjoja */
    static MusicEvent ev[39];
    for (int i = 0; i < 38; i++) ev[i] = (MusicEvent){ (uint32_t)(i * 10), MEV_ON, 0, (uint8_t)(40 + i), 100 };
    ev[38] = (MusicEvent){ 2000, MEV_CC, 0, 7, 127 };
    song.ev = ev; song.count = 39; song.inst[0] = in;
    mds_init(&mds, 44100, 5);
    mds_play(&mds, &song);
    render(&mds, abuf, 44100);
    CHECK(all_finite(abuf, 44100));
    CHECK_INT(mds_voices(&mds), MDS_STRINGS);
    song.inst[0].unison = 2; song.inst[0].unison_detune = 6; song.inst[0].unison_width = .5f;
    song.count = 1;                                          /* unison: kaksi omaa kieltä */
    mds_init(&mds, 44100, 5);
    mds_play(&mds, &song);
    render(&mds, abuf, 4410);
    CHECK_INT(mds_voices(&mds), 2);
    in.octave = .5f;                                         /* oktaavikieli: toinen ääni, sama nuotti pois */
    play_note(&in, 100, 500);
    double o = goertzel(abuf, 0, 8820, 880);
    CHECK(win_rms(abuf, 35280, 44100) < 1e-4);
    in.octave = 0;
    play_note(&in, 100, 500);
    CHECK(o > 1.2 * goertzel(abuf, 0, 8820, 880));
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

    /* täynnä: varastetaan hiljaisin häivytys (ei vanhinta): nuotti 30 alkoi ensin mutta irrotettiin
       viimeisenä (vielä kova), nuotti 31 irrotettiin aiemmin (jo hiljainen) */
    static MusicEvent FULL[MDS_VOICES + 3];
    for (int i = 0; i < MDS_VOICES; i++) { FULL[i].ms = (uint32_t)i; FULL[i].type = MEV_ON; FULL[i].ch = 0; FULL[i].a = (uint8_t)(30 + i); FULL[i].b = 100; }
    FULL[MDS_VOICES] = (MusicEvent){ 100, MEV_OFF, 0, 31, 0 };
    FULL[MDS_VOICES + 1] = (MusicEvent){ 250, MEV_OFF, 0, 30, 0 };
    FULL[MDS_VOICES + 2] = (MusicEvent){ 255, MEV_ON, 0, 100, 100 };
    song.ev = FULL; song.count = MDS_VOICES + 3;
    song.inst[0].release = 1.0f;                     /* häivytykset soivat vielä varastettaessa */
    mds_init(&mds, 44100, 1);
    mds_play(&mds, &song);
    render_stats(&mds, .3f);
    int has30 = 0, has31 = 0;
    for (int i = 0; i < MDS_VOICES; i++) {
        if (mds.v[i].active && mds.v[i].note == 30) has30 = 1;
        if (mds.v[i].active && mds.v[i].note == 31) has31 = 1;
    }
    CHECK(has30 && !has31);

    /* mykistetyt soittimet (volume = 0), myös rummut ja orkesterisetti: hiljaa, ei NaN:ia */
    static const MusicEvent MUTE[] = { { 0, MEV_ON, 9, 36, 100 }, { 0, MEV_ON, 9, 38, 100 }, { 0, MEV_ON, 9, 49, 100 },
                                       { 0, MEV_ON, 0, 60, 100 }, { 0, MEV_ON, 9, 47, 100 },
                                       { 300, MEV_OFF, 0, 60, 0 } };
    for (int kit = MUS_KIT_STANDARD; kit <= MUS_KIT_POP; kit++) {
        song = test_song();
        song.ev = MUTE; song.count = 6;
        song.inst[0].volume = 0;
        song.inst[9].volume = 0;
        song.inst[9].kit = (uint8_t)kit;
        mds_init(&mds, 44100, 1);
        mds_play(&mds, &song);
        st = render_stats(&mds, .5f);
        CHECK(st.finite);
        CHECK(st.peak == 0.0f);
    }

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
    test_low_end_and_sid();
    test_programs_and_kits();
    test_reverb();
    test_frame_mode();
    test_fm();
    test_bowed();
    test_bow_attack();
    test_section();
    test_retrigger();
    test_drum_quality();
    test_wavetable();
    test_drone();
    test_modal();
    test_string();
    test_stop_and_voices();
    test_songs();
    printf("%d tarkistusta, %d virhettä\n", checks, fails);
    return fails ? 1 : 0;
}
