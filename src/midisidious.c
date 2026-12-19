/* midisidious – ks. midisidious.h */
#include <math.h>
#include <string.h>
#include "midisidious.h"

#define PI 3.14159265358979f
#define DRUM_GAIN 4.0f             /* suodatettu kohina on hiljaisempaa kuin täysi kantti */

enum { W_SINE, W_TRI, W_SQUARE, W_SAW, W_NOISE };
enum { F_NONE, F_LOW, F_HIGH, F_BAND };

/* ---- apufunktiot --------------------------------------------------------- */
static float rnd(Mds *m)
{
    uint32_t x = m->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    m->rng = x;
    return (float)(x >> 8) / 16777216.0f;
}
static float undenorm(float x) { return fabsf(x) < 1e-15f ? 0.0f : x; }

static void biquad_set(MdsBiquad *b, int type, float f, float q, int rate)
{
    if (f < 10.0f) f = 10.0f;
    if (f > .45f * (float)rate) f = .45f * (float)rate;
    if (q < .1f) q = .1f;
    float w = 2.0f * PI * f / (float)rate, c = cosf(w), al = sinf(w) / (2.0f * q);
    float b0, b1, b2, a0 = 1.0f + al;
    switch (type) {
    case F_LOW:  b0 = (1.0f - c) / 2.0f; b1 = 1.0f - c;    b2 = b0; break;
    case F_HIGH: b0 = (1.0f + c) / 2.0f; b1 = -(1.0f + c); b2 = b0; break;
    default:     b0 = al;                b1 = 0.0f;        b2 = -al; break;   /* kaista, huippu 0 dB */
    }
    b->b0 = b0 / a0; b->b1 = b1 / a0; b->b2 = b2 / a0;
    b->a1 = -2.0f * c / a0; b->a2 = (1.0f - al) / a0;
}

static float biquad_run(MdsBiquad *b, float x)
{
    float y = b->b0 * x + b->z1;
    b->z1 = undenorm(b->b1 * x - b->a1 * y + b->z2);
    b->z2 = undenorm(b->b2 * x - b->a2 * y);
    return y;
}

static float blep(float t, float dt)          /* PolyBLEP: vähemmän laskostumista */
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

/* ---- äänet ---------------------------------------------------------------- */
static MdsVoice *alloc_voice(Mds *m)
{
    MdsVoice *best = &m->v[0];
    int best_rel = 0;
    for (int i = 0; i < MDS_VOICES; i++) {
        MdsVoice *v = &m->v[i];
        if (!v->active) { best = v; break; }
        int rel = !v->perc && !v->gate;        /* varastetaan ensin jo irrotettu nuotti, sitten vanhin */
        if (rel > best_rel || (rel == best_rel && v->n > best->n)) { best = v; best_rel = rel; }
    }
    memset(best, 0, sizeof *best);
    best->active = 1;
    best->gl = best->gr = 1.0f;
    return best;
}

#define ENV_FLOOR .001f           /* eksponentiaalinen verho: decay ja release päättyvät -60 dB:iin */
#define FILTER_STEP 32             /* soittimen suodattimen kertoimet päivitetään näin monen näytteen välein */

/* kerroin, jolla taso putoaa ENV_FLOOR:iin sec sekunnissa (0 = heti) */
static float exp_coef(float sec, int rate)
{
    return sec > 0.0f ? expf(logf(ENV_FLOOR) / (sec * (float)rate)) : 0.0f;
}

static float env_step(MdsVoice *v, float t, int rate)
{
    if (v->perc) {                            /* isku: lineaarisesti ylös, eksponentiaalisesti alas */
        if (t < v->attack) return .0001f + (v->peak - .0001f) * t / v->attack;
        float k = (t - v->attack) / v->decay;
        if (k >= 1.0f) return 0.0f;
        return v->peak * powf(.0001f / v->peak, k);
    }
    if (!v->gate) {
        v->env *= v->k_rel;                   /* release: eksponentiaalisesti kohti hiljaisuutta */
    } else if (v->stage == 0) {               /* attack: lineaarisesti ylös */
        v->env = v->attack > 0.0f ? v->env + 1.0f / (v->attack * (float)rate) : 1.0f;
        if (v->env >= 1.0f) { v->env = 1.0f; v->stage = 1; }
    } else {                                  /* decay: eksponentiaalisesti kohti sustainia */
        v->env = v->sustain + (v->env - v->sustain) * v->k_dec;
    }
    return v->env * v->vel;
}

static float osc(int wave, float p, float dt, float pw)
{
    switch (wave) {
    case W_SINE: return sinf(2.0f * PI * p);
    case W_TRI:  return 1.0f - 4.0f * fabsf(p - .5f);
    case W_SQUARE: {                           /* pulssi: nouseva reuna 0:ssa, laskeva pw:ssä */
        float p2 = p + 1.0f - pw;
        if (p2 >= 1.0f) p2 -= 1.0f;
        return (p < pw ? 1.0f : -1.0f) + blep(p, dt) - blep(p2, dt);
    }
    default: return 2.0f * p - 1.0f - blep(p, dt);
    }
}

static float advance(float ph, float dt)
{
    ph += dt;
    return ph - floorf(ph);
}

static void filter_update(Mds *m, MdsVoice *v, float t)
{
    static const uint8_t TYPE[] = { F_NONE, F_LOW, F_HIGH, F_BAND };
    float fc = v->fc_base;
    if (v->fc_env != 0.0f && v->fc_dec > 0.0f && t < v->fc_dec)
        fc *= exp2f(v->fc_env * powf(ENV_FLOOR, t / v->fc_dec));
    biquad_set(&v->flt, TYPE[v->ftype], fc, v->q, m->rate);
}

static float voice_sample(Mds *m, MdsVoice *v)
{
    float t = (float)v->n / (float)m->rate, x;
    if (v->wave == W_NOISE) {
        x = rnd(m) * 2.0f - 1.0f;
    } else {
        float f = v->f0;
        if (v->perc && v->f1 > 0.0f)           /* rummun pudottava sävel */
            f = v->f0 * powf(v->f1 / v->f0, t < v->fdur ? t / v->fdur : 1.0f);
        if (v->lfo_depth > 0.0f) f += v->lfo_depth * sinf(2.0f * PI * v->lfo_rate * t);
        float pw = v->pw > 0.0f ? v->pw : .5f;
        if (v->wave == W_SQUARE && v->pwm > 0.0f) {   /* kolmio-LFO: hidas edestakainen pyyhkäisy */
            float u = v->pwm_rate * t;
            u -= floorf(u);
            pw += v->pwm * (4.0f * fabsf(u - .5f) - 1.0f);
            if (pw < .02f) pw = .02f;
            if (pw > .98f) pw = .98f;
        }
        if (v->det > 1.0f) {                   /* detune: kaksi oskillaattoria ±detune/2, sama teho */
            float dt1 = f / v->det / (float)m->rate, dt2 = f * v->det / (float)m->rate;
            x = (osc(v->wave, v->ph, dt1, pw) + osc(v->wave, v->ph2, dt2, pw)) * .70711f;
            v->ph = advance(v->ph, dt1);
            v->ph2 = advance(v->ph2, dt2);
        } else {
            float dt = f / (float)m->rate;
            x = osc(v->wave, v->ph, dt, pw);
            v->ph = advance(v->ph, dt);
        }
    }
    if (v->ftype && v->n % FILTER_STEP == 0) filter_update(m, v, t);
    if (v->filtered) x = biquad_run(&v->flt, x);
    return x * env_step(v, t, m->rate);
}

static void release(Mds *m, MdsVoice *v)
{
    (void)m;
    if (!v->gate) return;
    v->gate = 0;
    v->held = 0;
    v->rel_n = v->n;
}

/* ---- rummut: kohina ja pudottava sävel ------------------------------------- */
static MdsVoice *drum_voice(Mds *m, int ch, int wave, float f0, float f1, float fdur, float dur, float vol)
{
    MdsVoice *v = alloc_voice(m);
    v->perc = 1;
    v->wave = (uint8_t)wave;
    v->ch = (uint8_t)ch;
    v->peak = vol; v->attack = .002f; v->decay = dur;
    v->len = (uint32_t)((.002f + dur) * (float)m->rate + .5f);
    v->f0 = f0; v->f1 = f1; v->fdur = fdur;
    v->vel = 1.0f;
    return v;
}

static void drum_noise(Mds *m, int ch, float dur, float vol, int ftype, float freq, float q)
{
    MdsVoice *v = drum_voice(m, ch, W_NOISE, 0, 0, 0, dur, vol);
    v->filtered = 1;
    biquad_set(&v->flt, ftype, freq, q, m->rate);
}

/* Kannettavan kaiuttimet eivät toista 50 Hz:ä: bassorummussa on myös napsahdus ja kolmio. */
static void drum(Mds *m, int ch, int note, float vel)
{
    vel *= DRUM_GAIN;
    switch (note) {
    case 35: case 36:                                       /* bassorumpu */
        drum_voice(m, ch, W_TRI, 220, 50, .08f, .25f, .9f * vel);
        drum_voice(m, ch, W_SINE, 120, 45, .1f, .3f, .7f * vel);
        drum_noise(m, ch, .015f, .5f * vel, F_LOW, 3000, .7f);
        break;
    case 38: case 40:                                       /* virveli */
        drum_noise(m, ch, .18f, .7f * vel, F_HIGH, 900, .7f);
        drum_voice(m, ch, W_TRI, 220, 160, .06f, .09f, .5f * vel);
        break;
    case 37: case 39:                                       /* sivulyönti, taputus */
        drum_noise(m, ch, .1f, .6f * vel, F_BAND, 1500, .8f);
        break;
    case 42: case 44:                                       /* suljettu hi-hat */
        drum_noise(m, ch, .05f, .45f * vel, F_HIGH, 7000, .7f);
        break;
    case 46:                                                /* avoin hi-hat */
        drum_noise(m, ch, .3f, .4f * vel, F_HIGH, 7000, .7f);
        break;
    case 49: case 52: case 55: case 57:                     /* symbaalit */
        drum_noise(m, ch, 1.2f, .45f * vel, F_HIGH, 4000, .7f);
        break;
    case 51: case 53: case 59:                              /* ride */
        drum_noise(m, ch, .4f, .25f * vel, F_HIGH, 7000, .7f);
        break;
    case 41: case 43: case 45: case 47: case 48: case 50: { /* tomit */
        float f = 110.0f + (float)(note - 41) * 18.0f;
        drum_voice(m, ch, W_TRI, f, f * .6f, .2f, .25f, .8f * vel);
        break;
    }
    default:
        drum_noise(m, ch, .08f, .4f * vel, F_BAND, 3000, .8f);
        break;
    }
}

/* ---- MIDI-tapahtumat ------------------------------------------------------- */
static void note_on(Mds *m, int ch, int note, int velocity)
{
    const MusicInstrument *in = &m->song->inst[ch];
    float vel = (float)velocity / 127.0f;
    if (in->wave == MUS_DRUMS) { drum(m, ch, note, vel * in->volume); return; }
    MdsVoice *v = 0;
    for (int i = 0; i < MDS_VOICES; i++)                    /* sama nuotti uudestaan: sama ääni */
        if (m->v[i].active && !m->v[i].perc && m->v[i].ch == ch && m->v[i].note == note)
            v = &m->v[i];
    if (v) memset(v, 0, sizeof *v), v->active = 1;
    else   v = alloc_voice(m);
    static const uint8_t WAVE[] = { W_SQUARE, W_TRI, W_SAW, W_SINE, W_NOISE };
    v->wave = WAVE[in->wave < MUS_DRUMS ? in->wave : 0];
    v->pw = in->pw;
    v->pwm = in->pwm;
    v->pwm_rate = in->pwm_rate;
    v->attack = in->attack; v->decay = in->decay; v->sustain = in->sustain; v->release = in->release;
    v->k_dec = exp_coef(in->decay, m->rate);
    v->k_rel = exp_coef(in->release, m->rate);
    v->vel = vel * in->volume;
    v->gate = 1;
    v->note = (uint8_t)note;
    v->ch = (uint8_t)ch;
    v->len = UINT32_MAX;
    int n = note + in->transpose;
    v->fbase = 440.0f * powf(2.0f, (float)(n - 69) / 12.0f);
    v->f0 = v->fbase;
    if (in->filter > MUS_FILTER_NONE && in->filter <= MUS_FILTER_BAND) {   /* soittimen suodatin */
        v->filtered = 1;
        v->ftype = in->filter;
        v->fc_base = in->cutoff * powf(v->fbase / 261.63f, in->filter_key) * exp2f(in->filter_vel * vel);
        v->fc_env = in->filter_env;
        v->fc_dec = in->filter_decay;
        v->q = in->resonance;
        filter_update(m, v, 0.0f);
    } else if (in->wave == MUS_NOISE) {
        v->filtered = 1;
        biquad_set(&v->flt, F_BAND, v->fbase * 4.0f, 1.5f, m->rate);
    }
    if (in->detune > 0.0f && in->wave != MUS_NOISE) {
        v->det = powf(2.0f, in->detune / 2400.0f);
        v->ph2 = rnd(m);
    }
    if (in->vib_cents > 0.0f) {
        v->lfo_rate = in->vib_rate;
        v->lfo_depth = v->fbase * (powf(2.0f, in->vib_cents / 1200.0f) - 1.0f);
    }
    float pan = in->pan + m->pan[ch];
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    float x = (pan + 1.0f) * .5f;
    v->gl = cosf(x * PI / 2.0f) * 1.4142f;
    v->gr = sinf(x * PI / 2.0f) * 1.4142f;
}

static void note_off(Mds *m, int ch, int note)
{
    for (int i = 0; i < MDS_VOICES; i++) {
        MdsVoice *v = &m->v[i];
        if (!v->active || v->perc || !v->gate || v->ch != ch || v->note != note) continue;
        if (m->pedal[ch]) v->held = 1;
        else release(m, v);
    }
}

/* pedaali ylös: pedaalin varassa soivat nuotit vapautetaan */
static void pedal_up(Mds *m, int ch)
{
    m->pedal[ch] = 0;
    for (int i = 0; i < MDS_VOICES; i++)
        if (m->v[i].active && m->v[i].ch == ch && m->v[i].held) release(m, &m->v[i]);
}

static void control(Mds *m, int ch, int cc, int val)
{
    switch (cc) {
    case 7:  m->vol[ch] = (float)val / 127.0f; break;
    case 11: m->expr[ch] = (float)val / 127.0f; break;
    case 10: m->pan[ch] = ((float)val - 64.0f) / 64.0f; break;
    case 64:
        if (val >= 64) m->pedal[ch] = 1;
        else pedal_up(m, ch);
        break;
    case 120:                                   /* all sound off: heti hiljaa */
        for (int i = 0; i < MDS_VOICES; i++)
            if (m->v[i].active && m->v[i].ch == ch) m->v[i].active = 0;
        break;
    case 121:                                   /* reset all controllers (myös pedaali) */
        m->vol[ch] = 100.0f / 127.0f; m->expr[ch] = 1; m->pan[ch] = 0; m->bend[ch] = 1;
        pedal_up(m, ch);
        break;
    case 123:                                   /* all notes off: kuin nuotti pois, pedaali pitää */
        for (int i = 0; i < MDS_VOICES; i++) {
            MdsVoice *v = &m->v[i];
            if (!v->active || v->perc || !v->gate || v->ch != ch) continue;
            if (m->pedal[ch]) v->held = 1;
            else release(m, v);
        }
        break;
    default: break;
    }
}

/* ---- soitin ------------------------------------------------------------------ */
void mds_init(Mds *m, int rate, uint32_t seed)
{
    memset(m, 0, sizeof *m);
    m->rate = rate < 8000 ? 8000 : rate;
    m->rng = seed ? seed : 0x2545F491u;
}

void mds_play(Mds *m, const MusicSong *song)
{
    for (int i = 0; i < MDS_VOICES; i++) m->v[i].active = 0;
    m->song = 0;
    m->ev = 0;
    m->pos = 0;
    m->fade_step = 0;
    if (!song || song->count <= 0) return;
    m->song = song;
    m->gain = 1.0f;
    for (int c = 0; c < 16; c++) {
        m->vol[c] = 100.0f / 127.0f;
        m->expr[c] = 1.0f;
        m->pan[c] = 0.0f;
        m->bend[c] = 1.0f;
        m->pedal[c] = 0;
    }
}

void mds_stop(Mds *m, float fade_sec)
{
    if (!m->song) return;
    if (fade_sec <= 0.0f) {
        m->song = 0;
        for (int i = 0; i < MDS_VOICES; i++) m->v[i].active = 0;
        return;
    }
    m->fade_step = m->gain / (fade_sec * (float)m->rate);
}

int mds_playing(const Mds *m) { return m->song != 0; }

int mds_voices(const Mds *m)
{
    int n = 0;
    for (int i = 0; i < MDS_VOICES; i++) n += m->v[i].active;
    return n;
}

/* tapahtumat tähän hetkeen asti */
static void tick(Mds *m)
{
    const MusicSong *song = m->song;
    while (m->ev < song->count) {
        const MusicEvent *e = &song->ev[m->ev];
        if ((uint64_t)e->ms * (uint64_t)m->rate > m->pos * 1000u) break;
        int ch = e->ch & 15;
        switch (e->type) {
        case MEV_ON:   note_on(m, ch, e->a, e->b); break;
        case MEV_OFF:  if (song->inst[ch].wave != MUS_DRUMS) note_off(m, ch, e->a); break;
        case MEV_CC:   control(m, ch, e->a, e->b); break;
        case MEV_BEND: m->bend[ch] = powf(2.0f, (float)(((int)e->b << 7 | e->a) - 8192) / 8192.0f * 2.0f / 12.0f); break;
        default: break;
        }
        m->ev++;
    }
    m->pos++;
    if (m->fade_step > 0.0f) {
        m->gain -= m->fade_step;
        if (m->gain <= 0.0f) { mds_stop(m, 0); return; }
    }
    if (m->ev >= song->count && mds_voices(m) == 0) m->song = 0;
}

void mds_sample(Mds *m, float *l, float *r)
{
    if (!m->song) return;
    tick(m);
    if (!m->song) return;
    float ml = 0, mr = 0;
    for (int k = 0; k < MDS_VOICES; k++) {
        MdsVoice *v = &m->v[k];
        if (!v->active) continue;
        if (!v->perc) {
            v->f0 = v->fbase * m->bend[v->ch];
            float t = (float)v->n / (float)m->rate;
            if (v->gate && v->sustain <= 0.0f && t >= v->attack + v->decay) { v->active = 0; continue; }
            if (!v->gate && (float)(v->n - v->rel_n) >= v->release * (float)m->rate) { v->active = 0; continue; }
        }
        float x = voice_sample(m, v) * m->vol[v->ch] * m->expr[v->ch];
        ml += x * v->gl;
        mr += x * v->gr;
        if (++v->n >= v->len) v->active = 0;
    }
    float g = m->gain * m->song->volume;
    *l += ml * g;
    *r += mr * g;
}

void mds_render(Mds *m, float *out, int frames, float level)
{
    for (int i = 0; i < frames; i++) {
        float l = 0, r = 0;
        mds_sample(m, &l, &r);
        l *= level; r *= level;
        out[2 * i]     = l > 1.0f ? 1.0f : l < -1.0f ? -1.0f : l;
        out[2 * i + 1] = r > 1.0f ? 1.0f : r < -1.0f ? -1.0f : r;
    }
}
