/* midisidious – ks. midisidious.h */
#include <math.h>
#include <string.h>
#include "midisidious.h"

#define PI 3.14159265358979f
#define DRUM_GAIN 4.0f             /* suodatettu kohina on hiljaisempaa kuin täysi kantti */

enum { W_SINE, W_TRI, W_SQUARE, W_SAW, W_NOISE, W_TABLE, W_MODAL, W_STRING };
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

/* ---- nopea matematiikka (MDS_FAST_MATH) --------------------------------------
 * sin2pi, tanh_fast ja exp2_fast: taulukko + lineaarinen interpolointi, virhe noin 1e-6.
 * Vain äänitaajuiseen käyttöön: oskillaattorit, LFO:t, verhot, sävelkorkeus ja suotimen
 * rajataajuus. EI biquad-kertoimiin (cos(w) on matalilla taajuuksilla niin lähellä ykköstä,
 * että taulukon virhe rikkoisi suotimen), wavetablejen laskentaan eikä panorointiin: niissä
 * tarkka libm. Kaikki joka näytteen kutsut kulkevat näiden kautta, jotta "sama kuin" -testit
 * (memcmp) pitävät; MDS_FAST_MATH=0 on vertailuversio (tests/test_fastmath.py). */
#define LUT_N 1024
#define TANH_MAX 6.0f              /* tanh(6) = 1 - 1,2e-5: tästä ylöspäin vakio */
#define LOG2_FLOOR -9.9657843f     /* log2(ENV_FLOOR): powf(ENV_FLOOR, k) = exp2(LOG2_FLOOR · k) */
#if MDS_FAST_MATH
static float lut_sin[LUT_N + 1], lut_tanh[LUT_N + 1], lut_exp2[LUT_N + 1];

static void lut_init(void)        /* sama sisältö joka kerta: toistuva kutsu on vaaraton */
{
    for (int i = 0; i <= LUT_N; i++) {
        double u = (double)i / LUT_N;
        lut_sin[i] = (float)sin(6.283185307179586 * u);
        lut_tanh[i] = (float)tanh((double)TANH_MAX * (2.0 * u - 1.0));
        lut_exp2[i] = (float)exp2(u);
    }
}

static float lut_read(const float *t, float u)   /* u = 0..LUT_N */
{
    int i = (int)u;
    if (i >= LUT_N) i = LUT_N - 1;
    return t[i] + (t[i + 1] - t[i]) * (u - (float)i);
}
#endif

/* sin(2π p), p kierroksina (mikä tahansa arvo) */
static float sin2pi(float p)
{
#if MDS_FAST_MATH
    p -= (float)(int32_t)p;
    if (p < 0.0f) p += 1.0f;
    return lut_read(lut_sin, p * (float)LUT_N);
#else
    return sinf(6.28318531f * p);
#endif
}

static float tanh_fast(float x)
{
#if MDS_FAST_MATH
    if (x >= TANH_MAX) return lut_tanh[LUT_N];
    if (x <= -TANH_MAX) return lut_tanh[0];
    return lut_read(lut_tanh, (x + TANH_MAX) * ((float)LUT_N / (2.0f * TANH_MAX)));
#else
    return tanhf(x);
#endif
}

static float exp2_fast(float x)
{
#if MDS_FAST_MATH
    if (x < -126.0f) return 0.0f;
    if (x > 127.0f) x = 127.0f;
    int32_t i = (int32_t)x;
    if ((float)i > x) i--;                       /* floor ilman kirjastokutsua */
    union { uint32_t u; float f; } e;
    e.u = (uint32_t)(i + 127) << 23;             /* 2^i suoraan eksponenttikenttään */
    return lut_read(lut_exp2, (x - (float)i) * (float)LUT_N) * e.f;
#else
    return exp2f(x);
#endif
}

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

/* RBJ low shelf, S = 1 */
static void lowshelf_set(MdsBiquad *b, float f, float db, int rate)
{
    float A = powf(10.0f, db / 40.0f), w = 2.0f * PI * f / (float)rate, c = cosf(w);
    float al = sinf(w) / 2.0f * 1.41421f, sa = 2.0f * sqrtf(A) * al;
    float a0 = (A + 1.0f) + (A - 1.0f) * c + sa;
    b->b0 = A * ((A + 1.0f) - (A - 1.0f) * c + sa) / a0;
    b->b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * c) / a0;
    b->b2 = A * ((A + 1.0f) - (A - 1.0f) * c - sa) / a0;
    b->a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * c) / a0;
    b->a2 = ((A + 1.0f) + (A - 1.0f) * c - sa) / a0;
    b->z1 = b->z2 = 0.0f;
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

static float note_hz(int n) { return 440.0f * powf(2.0f, (float)(n - 69) / 12.0f); }

/* ---- äänet ---------------------------------------------------------------- */
static float perc_level(MdsVoice *v, float t);

static MdsVoice *alloc_voice(Mds *m)
{
    MdsVoice *best = &m->v[0];
    int best_rel = -1;
    float best_lvl = 0.0f;
    for (int i = 0; i < MDS_VOICES; i++) {
        MdsVoice *v = &m->v[i];
        if (!v->active) { best = v; break; }
        /* varastetaan ensin hiljaisin häipyvä ääni (irrotettu nuotti tai rumpu: pienin napsu), sitten vanhin */
        int rel = v->perc || !v->gate;        /* rumpu häipyy aina iskun jälkeen */
        float lvl = v->perc ? perc_level(v, (float)v->n / (float)m->rate) : v->env * v->vel;
        if (rel > best_rel || (rel && lvl < best_lvl) || (!rel && rel == best_rel && v->n > best->n)) {
            best = v; best_rel = rel; best_lvl = lvl;
        }
    }
    memset(best, 0, sizeof *best);
    best->active = 1;
    best->gl = best->gr = 1.0f;
    return best;
}

#define ENV_FLOOR .001f           /* eksponentiaalinen verho: decay ja release päättyvät -60 dB:iin */
#define RETRIG_FADE .005f        /* s: saman nuotin uusinta häivyttää vanhan äänen näin nopeasti */
#define FILTER_STEP 32             /* soittimen suodattimen kertoimet päivitetään näin monen näytteen välein */

/* kerroin, jolla taso putoaa ENV_FLOOR:iin sec sekunnissa (0 = heti) */
static float exp_coef(float sec, int rate)
{
    return sec > 0.0f ? expf(logf(ENV_FLOOR) / (sec * (float)rate)) : 0.0f;
}

static float perc_level(MdsVoice *v, float t)   /* isku: lineaarisesti ylös, eksponentiaalisesti alas */
{
    if (t < v->attack) {                       /* uudelleenlyönti nousee soivasta tasosta (ei hyppyä) */
        float lo = v->p0 > .0001f ? v->p0 : .0001f;
        return lo + (v->peak - lo) * t / v->attack;
    }
    float k = (t - v->attack) / v->decay;
    if (k >= 1.0f || v->peak <= 0.0f) return 0.0f;       /* mykistetty: ei 0 · ∞ = NaN */
    if (v->pk_key != v->peak) {               /* log2 vain, kun huippu muuttuu (uudelleenlyönti) */
        v->pk_key = v->peak;
        v->pk_l2 = log2f(.0001f / v->peak);
    }
    return v->peak * exp2_fast(v->pk_l2 * k);  /* = peak · (0,0001 / peak)^k */
}

static float env_step(MdsVoice *v, float t, int rate)
{
    if (v->perc) return perc_level(v, t);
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
    case W_SINE: return sin2pi(p);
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
    ph += dt;                                  /* yleensä 0 <= dt < 1: yksi vähennys riittää */
    if (ph >= 1.0f) { ph -= 1.0f; if (ph >= 1.0f) ph -= floorf(ph); }
    else if (ph < 0.0f) ph -= floorf(ph);
    return ph;
}

/* vibrato -1..1: nousee nollasta täyteen ajassa vib_delay (neliöllisesti: viive + nousu) */
static float vib_lfo(const MdsVoice *v, float t)
{
    float s = sin2pi(v->lfo_rate * t + v->lfo_ph);
    if (v->vib_delay > 0.0f && t < v->vib_delay) { float r = t / v->vib_delay; s *= r * r; }
    return s;
}

/* hidas modulaatio-LFO: sini tai sujuva satunnainen (pisteiden välillä smoothstep), -1..1 */
static void mod_update(Mds *m, MdsVoice *v, float t)
{
    float u = v->mod_rate * t + v->mod_ph;
    if (v->mod_shape == 0) { v->mod_val = sin2pi(u); return; }
    int32_t k = (int32_t)u;
    if (k != v->mod_k) {
        v->mod_k = k;
        v->mod_a = v->mod_b;
        v->mod_b = 2.0f * rnd(m) - 1.0f;
    }
    u -= (float)k;
    v->mod_val = v->mod_a + (v->mod_b - v->mod_a) * u * u * (3.0f - 2.0f * u);
}

static void filter_update(Mds *m, MdsVoice *v, float t)
{
    static const uint8_t TYPE[] = { F_NONE, F_LOW, F_HIGH, F_BAND };
    float fc = v->fc_base;
    if (v->fc_env != 0.0f && v->fc_dec > 0.0f && t < v->fc_dec)
        fc *= exp2_fast(v->fc_env * exp2_fast(LOG2_FLOOR * t / v->fc_dec));
    if (v->fc_expr > 0.0f) fc *= exp2_fast(v->fc_expr * (m->expr[v->ch] - 1.0f));   /* ilmaisu kirkastaa */
    if (v->vib_tone > 0.0f && v->lfo_depth > 0.0f) fc *= exp2_fast(v->vib_tone * vib_lfo(v, t));
    if (v->mod_flt != 0.0f) fc *= exp2_fast(v->mod_flt * v->mod_val);   /* hidas LFO avaa ja sulkee */
    biquad_set(&v->flt, TYPE[v->ftype], fc, v->q, m->rate);
}

/* vireen vaellus: satunnaisten pisteiden välillä pehmeästi (smoothstep), uusi piste joka jaksolla */
static void drift_update(Mds *m, MdsVoice *v, float t)
{
    float u = t * v->dr_rate;
    int32_t k = (int32_t)u;
    if (k != v->dr_k) {
        v->dr_k = k;
        v->dr_a = v->dr_b;
        v->dr_b = v->dr_cents * (2.0f * rnd(m) - 1.0f);
    }
    u -= (float)k;
    v->dr_mul = exp2_fast((v->dr_a + (v->dr_b - v->dr_a) * u * u * (3.0f - 2.0f * u)) / 1200.0f);
}

/* FM-indeksi: perusindeksi + verho, rajattuna Carsonin säännöllä (ei sivuääniä Nyquistin yli) */
static void fm_update(MdsVoice *v, float t)
{
    float i = v->fm_base;
    if (v->fm_envi != 0.0f && v->fm_dec > 0.0f && t < v->fm_dec)
        i += v->fm_envi * exp2_fast(LOG2_FLOOR * t / v->fm_dec);
    v->fm_i = i < 0.0f ? 0.0f : i > v->fm_imax ? v->fm_imax : i;
}

static float frac(float x) { return x - floorf(x); }

/* yksi oskillaattori; off: FM:n vaihesiirto (kierroksia);
   sync > 0: orja (sync × taajuus) nollautuu, kun isäntä pm kiertää */
/* ---- wavetable: kuoron vokaalit ja urkurekisterit -----------------------------
 * Aallot määritellään osasävelinä ja lasketaan kerran (mds_init) puolen oktaavin välein
 * kaistarajatuiksi tasoiksi: taso l on vapaa laskostumisesta tasoon l+1 asti, ja nuotti sekoittaa
 * tasot l ja l+1. Vokaalien formantit ovat hertseinä, joten ne pysyvät paikallaan sävelen
 * noustessa (taso lasketaan omalla perustaajuudellaan). */
#if MDS_WAVETABLE
static int16_t wt_tab[MDS_WT_TABLES][MDS_WT_LEVELS][MDS_WT_N + 1];   /* 16 bittiä: noin 280 kt */
static float wt_g[MDS_WT_TABLES][MDS_WT_LEVELS];                        /* tason kerroin */
static int wt_rate;

#define WT_F0 27.5f                /* tason 0 perustaajuus (A0) */
static const float FORMANT[5][5][3] = {   /* vokaalit: taajuus (Hz), kaistanleveys (Hz), voimakkuus */
    { { 800, 80, 1 }, { 1150, 90, .63f }, { 2800, 120, .1f }, { 3500, 130, .016f }, { 4950, 140, .001f } },
    { { 400, 60, 1 }, { 1600, 80, .063f }, { 2700, 120, .032f }, { 3300, 150, .018f }, { 4950, 200, .001f } },
    { { 350, 50, 1 }, { 1700, 100, .1f }, { 2700, 120, .032f }, { 3700, 150, .016f }, { 4950, 200, .001f } },
    { { 450, 70, 1 }, { 800, 80, .355f }, { 2830, 100, .158f }, { 3500, 130, .04f }, { 4950, 135, .002f } },
    { { 325, 50, 1 }, { 700, 60, .25f }, { 2530, 170, .035f }, { 3500, 180, .01f }, { 4950, 200, .001f } },
};
static const float PRINCIPAL[17] = { 0, 1, .55f, .35f, .25f, .15f, .12f, .06f, .07f, .03f, .04f, .015f, .02f, .01f, .01f, .005f, .01f };
static const float FLUTE[17] = { 0, 1, .05f, .18f, .02f, .05f, 0, .02f };
static const float DRAWBAR[17] = { 0, 1, .8f, .7f, .6f, 0, .25f, 0, .2f };   /* 8' 4' 2 2/3' 2' 1 1/3' 1' */

/* osasävelen k voimakkuus aallossa w, kun perustaajuus on f */
static float wt_harm(int w, int k, float f)
{
    if (w < 5) {                                   /* vokaali: formantit × äänilähde (−3 dB/okt) */
        float x = (float)k * f, a = .02f;
        for (int j = 0; j < 5; j++) {
            float d = (x - FORMANT[w][j][0]) / (.5f * FORMANT[w][j][1]);
            a += FORMANT[w][j][2] / (1.0f + d * d);
        }
        return a / sqrtf((float)k);
    }
    switch (w) {
    case 5: return k <= 16 ? PRINCIPAL[k] : 0.0f;                           /* principal 8' */
    case 6: return k <= 16 ? FLUTE[k] : 0.0f;                               /* huilu (gedackt) */
    case 7: {                                      /* plenum: principalit 8' 4' 2 2/3' 2' 1 1/3' 1' */
        static const int M[6] = { 1, 2, 3, 4, 6, 8 };
        static const float G[6] = { 1, .8f, .5f, .6f, .4f, .35f };
        float a = 0.0f;
        for (int j = 0; j < 6; j++)
            if (k % M[j] == 0 && k / M[j] <= 16) a += G[j] * PRINCIPAL[k / M[j]];
        return a;
    }
    case 8: return k <= 16 ? DRAWBAR[k] : 0.0f;                             /* vetoaisaurut */
    case 9: return k <= 40 ? powf((float)k, -.7f) : 0.0f;                   /* ruokopilli (trompette) */
    }
    int s = (w - 10) % 6;                          /* PPG-sarjan aalto 0..5: tummasta kirkkaaseen */
    float kf = (float)k;
    switch ((w - 10) / 6) {
    case 0: {                                      /* digi: osasävelkaista nousee pohjasta ylös */
        float d = (log2f(kf) - 1.1f * (float)s) / .7f;
        return expf(-d * d) + (k == 1 ? .25f : 0.0f);
    }
    case 1: {                                      /* metal: harvat korkeat osasävelet kirkastuvat */
        static const uint8_t P[] = { 1, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59 };
        float b = 3.0f * exp2f((float)s);
        for (unsigned j = 0; j < sizeof P; j++)
            if (P[j] == k) return k == 1 ? 1.0f : 1.0f / (1.0f + (kf / b) * (kf / b));
        return 0.0f;
    }
    case 2: return k & 1 ? powf(kf, -(2.0f - .3f * (float)s)) : 0.0f;      /* glass: parittomat */
    default: {                                     /* pulse: kaistarajattu pulssi 50 % -> 5 % */
        static const float D[6] = { .5f, .35f, .25f, .15f, .09f, .05f };
        return fabsf(sinf(PI * kf * D[s])) / kf;
    }
    }
}

static void wt_build(int rate)
{
    if (wt_rate == rate) return;
    for (int w = 0; w < MDS_WT_TABLES; w++)
        for (int l = 0; l < MDS_WT_LEVELS; l++) {
            float f = WT_F0 * exp2f(.5f * (float)l), t[MDS_WT_N];
            int kmax = (int)(.45f * (float)rate / (f * 1.41421f));   /* vapaa tasoon l+1 asti */
            if (kmax > MDS_WT_N / 2 - 1) kmax = MDS_WT_N / 2 - 1;
            for (int i = 0; i < MDS_WT_N; i++) t[i] = 0.0f;
            for (int k = 1; k <= kmax; k++) {
                float a = wt_harm(w, k, f);
                if (a <= 0.0f) continue;
                float ph = PI * (float)(k * k) / 64.0f;               /* Schroeder: pieni huippukerroin */
                for (int i = 0; i < MDS_WT_N; i++)
                    t[i] += a * sinf(2.0f * PI * (float)(k * i) / (float)MDS_WT_N + ph);
            }
            double e = 0;                                            /* jokainen taso sahan tasoiseksi */
            for (int i = 0; i < MDS_WT_N; i++) e += (double)t[i] * t[i];
            float g = e > 0 ? (float)(.55 / sqrt(e / MDS_WT_N)) : 0.0f, pk = 0.0f;
            for (int i = 0; i < MDS_WT_N; i++) { t[i] *= g; if (fabsf(t[i]) > pk) pk = fabsf(t[i]); }
            float q = pk > 0.0f ? 32767.0f / pk : 0.0f;             /* koko 16 bitin alue */
            for (int i = 0; i < MDS_WT_N; i++) wt_tab[w][l][i] = (int16_t)lrintf(t[i] * q);
            wt_tab[w][l][MDS_WT_N] = wt_tab[w][l][0];                /* vartija interpolointiin */
            wt_g[w][l] = pk / 32767.0f;
        }
    wt_rate = rate;
}

/* sävelen taso ja sekoitus (hitaat päivitykset) */
static void wt_update(MdsVoice *v, float f, float t)
{
    float u = 2.0f * log2f((f > WT_F0 ? f : WT_F0) / WT_F0);
    int l = (int)u;
    if (l > MDS_WT_LEVELS - 2) { l = MDS_WT_LEVELS - 2; u = (float)l + 1.0f; }
    v->wt_lf = u - (float)l;
    float mo = v->wt_morph;
    if (v->wt_menv != 0.0f && v->wt_mdec > 0.0f && t < v->wt_mdec) mo += v->wt_menv * exp2_fast(LOG2_FLOOR * t / v->wt_mdec);
    if (v->mod_morph != 0.0f) mo += v->mod_morph * v->mod_val;
    mo = mo < 0.0f ? 0.0f : mo > 1.0f ? 1.0f : mo;
    int a = v->wt1, b = v->wt2;
    if (v->wt_sweep) {                         /* sarja: kaksi vierekkäistä aaltoa matkan varrelta */
        int lo = a < b ? a : b, hi = a < b ? b : a;
        float p = (float)a + mo * (float)(b - a);
        a = (int)p;
        if (a >= hi) a = hi > lo ? hi - 1 : hi;
        if (a < lo) a = lo;
        mo = p - (float)a;
        b = a < hi ? a + 1 : a;
        if (mo > 1.0f) mo = 1.0f;
    }
    v->wta = wt_tab[a][l]; v->wtb = wt_tab[a][l + 1]; v->wga = wt_g[a][l]; v->wgb = wt_g[a][l + 1];
    v->wtc = wt_tab[b][l]; v->wtd = wt_tab[b][l + 1]; v->wgc = wt_g[b][l]; v->wgd = wt_g[b][l + 1];
    v->wt_m = mo;
}

static float wt_read(const int16_t *tb, float p)
{
    float u = p * (float)MDS_WT_N;
    int i = (int)u;
    if (i >= MDS_WT_N) i = MDS_WT_N - 1;
    return (float)tb[i] + (float)(tb[i + 1] - tb[i]) * (u - (float)i);
}

static float wt_osc(const MdsVoice *v, float p)
{
    float a = wt_read(v->wta, p) * v->wga, b = wt_read(v->wtb, p) * v->wgb;
    float x = a + (b - a) * v->wt_lf;
    if (v->wt_m > 0.0f) {
        float c = wt_read(v->wtc, p) * v->wgc, d = wt_read(v->wtd, p) * v->wgd;
        x += (c + (d - c) * v->wt_lf - x) * v->wt_m;
    }
    return x;
}
#endif

static float osc_run(const MdsVoice *v, float *ph, float *pm, float dt, float pw, float off)
{
#if MDS_WAVETABLE
    if (v->wave == W_TABLE && v->sync <= 0.0f) {
        float x = wt_osc(v, off != 0.0f ? frac(*ph + off) : *ph);
        *ph = advance(*ph, dt);
        return x;
    }
#endif
    if (v->sync <= 0.0f) {
        float x = osc(v->wave, off != 0.0f ? frac(*ph + off) : *ph, dt, pw);
        *ph = advance(*ph, dt);
        return x;
    }
    float ds = dt * v->sync_r;
    float q = off != 0.0f ? frac(*ph + off) : *ph;
#if MDS_WAVETABLE
    float x = v->wave == W_TABLE ? wt_osc(v, q) : osc(v->wave, q, ds, pw);
#else
    float x = osc(v->wave, q, ds, pw);
#endif
    *pm += dt;
    if (*pm >= 1.0f) { *pm -= 1.0f; *ph = *pm * v->sync_r; *ph -= floorf(*ph); }
    else *ph = advance(*ph, ds);
    return x;
}

/* ---- modaalisynteesi: isku tai hankaus herättää kappaleen ominaisvärähtelyt -------------
 * Jokainen värähtely on yksi vaimeneva resonaattori: 2 kertolaskua ja 2 yhteenlaskua näytteeltä,
 * heräte lisäksi. Taajuudet ovat suhteita nuotin säveleen, kestot suhteita soittimen decayhin. */
typedef struct { int n; float ratio[MDS_MODES], t60[MDS_MODES], amp[MDS_MODES]; } Material;

static const Material MATERIAL[MUS_MATERIALS] = {
    /* kello: humina oktaavia alempana, pieni terssi, kvintti, oktaavi */
    { 12, { .5f, 1, 1.183f, 1.506f, 2, 2.514f, 2.662f, 3.011f, 4.166f, 5.433f, 6.796f, 8.215f },
          { 1, .6f, .45f, .35f, .4f, .18f, .15f, .13f, .09f, .07f, .05f, .04f },
          { .5f, .8f, .9f, .4f, 1, .3f, .3f, .5f, .4f, .3f, .2f, .12f } },
    /* metallitanko, päät vapaina: kellopeli, triangeli */
    { 6,  { 1, 2.757f, 5.404f, 8.933f, 13.34f, 18.64f }, { 1, .6f, .35f, .2f, .12f, .08f },
          { 1, .7f, .5f, .35f, .25f, .15f } },
    /* kolikko: ohut kiekko, värähtelyt lähekkäisinä pareina (epäpyöreys -> huojunta) */
    { 12, { 1, 1.006f, 1.73f, 1.742f, 2.33f, 3.91f, 3.932f, 4.11f, 6.30f, 6.36f, 8.6f, 10.1f },
          { 1, .9f, .7f, .65f, .5f, .4f, .38f, .35f, .22f, .2f, .14f, .1f },
          { .8f, .7f, 1, .8f, .6f, .7f, .6f, .5f, .4f, .4f, .3f, .2f } },
    /* terä: ohut karkaistu teräs, paino ylävärähtelyissä, jotka myös soivat pitkään */
    { 12, { 1, 1.52f, 2.757f, 3.06f, 4.61f, 5.404f, 6.17f, 7.31f, 8.93f, 9.30f, 11.2f, 13.34f },
          { .7f, .75f, 1, .9f, .95f, .85f, .8f, .7f, .65f, .6f, .5f, .4f },
          { .12f, .2f, .5f, .5f, .9f, .9f, 1, .9f, .9f, .8f, .8f, .7f } },
    /* viritetty puulaatta: marimba */
    { 4,  { 1, 3.93f, 9.24f, 15.4f }, { 1, .3f, .12f, .07f }, { 1, .5f, .3f, .15f } },
    /* lautakappale: ovi, arkku, laatikko */
    { 10, { 1, 1.42f, 1.78f, 2.31f, 2.9f, 3.63f, 4.4f, 5.35f, 6.7f, 8.2f },
          { 1, .8f, .75f, .6f, .5f, .4f, .35f, .28f, .2f, .16f },
          { 1, .8f, .9f, .6f, .7f, .5f, .5f, .4f, .3f, .25f } },
    /* lasi: maljan reunavärähtelyt */
    { 8,  { 1, 1.003f, 2.32f, 2.33f, 4.25f, 6.63f, 9.38f, 12.2f }, { 1, .9f, .6f, .55f, .35f, .2f, .12f, .08f },
          { 1, .5f, .7f, .4f, .5f, .35f, .25f, .15f } },
    /* kivi: tiheä ja vaimea */
    { 9,  { 1, 1.35f, 1.92f, 2.43f, 3.1f, 3.9f, 5.2f, 6.6f, 8.4f }, { 1, .9f, .8f, .7f, .55f, .45f, .35f, .28f, .2f },
          { .7f, .8f, 1, .8f, .8f, .6f, .5f, .4f, .3f } },
};

/* kertoimet säveltaajuudelle f; soinnin tila säilyy, joten taivutus ja vibrato toimivat kesken soinnin */
static void modal_tune(const Mds *m, MdsVoice *v, float f)
{
    const Material *mt = &MATERIAL[v->material];
    v->md_f = f;
    for (int i = 0; i < v->nmode; i++) {
        float fi = f * mt->ratio[i] * v->md_tune[i];
        if (fi > .45f * (float)m->rate) { v->md_c1[i] = v->md_c2[i] = v->md_g[i] = 0.0f; continue; }
        float w = 2.0f * PI * fi * m->inv_rate, r = exp_coef(v->md_t60 * mt->t60[i], m->rate);
        v->md_c1[i] = 2.0f * r * cosf(w);
        v->md_c2[i] = -r * r;
        v->md_g[i] = v->md_amp[i] * sinf(w);          /* yksikköimpulssin vaste on md_amp · sin */
    }
}

#define CONTACT_MIN .4f            /* iskun on herätettävä värähtelyjä vähintään näin paljon (ks. modal_on) */
/* Hann-pulssin (kosketus) voimakkuus taajuudella f: pehmeä nuija ei herätä korkeita värähtelyjä */
static float contact_level(float f, float sec)
{
    float x = f * sec;
    if (x < .01f) return 1.0f;
    if (fabsf(x - 1.0f) < .01f) return .5f;
    return fabsf(sinf(PI * x) / (PI * x * (1.0f - x * x)));
}

static void modal_on(Mds *m, MdsVoice *v, const MusicInstrument *in, float vel, float t60)
{
    v->material = in->material < MUS_MATERIALS ? in->material : 0;
    const Material *mt = &MATERIAL[v->material];
    float pos = in->strike, h = in->hardness + .3f * (vel - .7f);   /* kova lyönti on kirkkaampi */
    if (in->scatter > 0.0f) pos += .2f * in->scatter * (rnd(m) - .5f);
    if (pos < .02f) pos = .02f;
    if (pos > .5f) pos = .5f;
    if (h < 0.0f) h = 0.0f;
    if (h > 1.0f) h = 1.0f;
    float sec = .008f * powf(.0125f, h), sum = 0.0f;
    v->nmode = (uint8_t)mt->n;
    v->md_t60 = t60 > .005f ? t60 : .005f;
    for (int i = 0; i < mt->n; i++) {
        float f = v->fbase * mt->ratio[i];
        v->md_tune[i] = 1.0f;
        v->md_amp[i] = mt->amp[i] * fabsf(sinf(PI * (float)(i + 1) * pos));
        if (in->scatter > 0.0f) {
            v->md_tune[i] += .02f * in->scatter * (rnd(m) - .5f);
            v->md_amp[i] *= 1.0f + in->scatter * (rnd(m) - .5f);
        }
        if (f < .45f * (float)m->rate) sum += v->md_amp[i] * contact_level(f, sec);
    }
    /* Pehmeä nuija ei herätä korkeaa säveltä: tason tasaus vahvistaisi silloin itse iskun pamaukseksi.
     * Kevyt kappale ponnahtaa nuijasta nopeammin, joten kosketus lyhenee, kunnes värähtelyt heräävät. */
    while (sum < CONTACT_MIN && sec > .0001f) {
        sec *= .9f;
        sum = 0.0f;
        for (int i = 0; i < mt->n; i++) {
            float f = v->fbase * mt->ratio[i];
            if (f < .45f * (float)m->rate) sum += v->md_amp[i] * contact_level(f, sec);
        }
    }
    if (sum < .02f) sum = .02f;                       /* taso ei riipu materiaalista eikä nuijasta */
    for (int i = 0; i < mt->n; i++) v->md_amp[i] *= 1.5f / sum;
    modal_tune(m, v, v->fbase);
    v->ex_len = (uint32_t)(sec * (float)m->rate);
    if (v->ex_len < 2) v->ex_len = 2;
    v->ex_amp = 1.0f;
    v->ex_noise = v->nz = in->noise;
    v->creak = in->creak;
    v->creak_var = in->creak_var;
    v->sustain = 1.0f;                                /* vaimeneminen tulee resonaattoreista */
    v->stage = 0;
    if (v->creak <= 0.0f) {                           /* yksi isku: ääni loppuu, kun sointi on ohi */
        v->attack = 0.0f;
        v->len = (uint32_t)((v->md_t60 + .02f) * (float)m->rate);
    }
}

/* hankauksen seuraava nykäys: nopeus vaeltaa, väli ja voima vaihtelevat (tarttuu ja irtoaa) */
static void creak_next(Mds *m, MdsVoice *v)
{
    float var = v->creak_var;
    if (rnd(m) < .08f) v->creak_b = var * (2.4f * rnd(m) - 1.2f);
    v->creak_a += .12f * (v->creak_b - v->creak_a);
    float gap = (float)m->rate / (v->creak * exp2f(v->creak_a)) * (1.0f + .5f * var * (rnd(m) - .5f));
    v->ex_next = v->n + (gap < 2.0f ? 2u : (uint32_t)gap);
    v->ex_n = 0;
    v->ex_amp = (1.0f - .7f * var * rnd(m)) * exp2f(-.5f * v->creak_a);
    v->nz = v->ex_noise * v->ex_amp;
}

static float modal_sample(Mds *m, MdsVoice *v, float f)
{
    if (v->n % FILTER_STEP == 0 && fabsf(f - v->md_f) > 1e-5f * f) modal_tune(m, v, f);
    if (v->creak > 0.0f && v->gate && v->n >= v->ex_next) creak_next(m, v);
    float x = 0.0f, y = 0.0f;
    if (v->ex_n < v->ex_len) {                         /* kosketus: Hann-pulssi, pinta-ala 1 */
        x = v->ex_amp * (1.0f - cosf(2.0f * PI * ((float)v->ex_n + .5f) / (float)v->ex_len)) / (float)v->ex_len;
        v->ex_n++;
    }
    for (int i = 0; i < v->nmode; i++) {
        float o = v->md_c1[i] * v->md_y1[i] + v->md_c2[i] * v->md_y2[i] + v->md_g[i] * x;
        v->md_y2[i] = v->md_y1[i];
        v->md_y1[i] = undenorm(o);
        y += o;
    }
    if (v->nz > 1e-4f) {                               /* pinnan rahina: lyhyt kohina iskun mukana */
        y += v->nz * (2.0f * rnd(m) - 1.0f);
        v->nz *= 1.0f - 350.0f * m->inv_rate;          /* noin 20 ms / -60 dB */
    }
    return y;
}

/* ---- kieli: laajennettu Karplus–Strong -------------------------------------------------
 * Näppäys kiertää jakson mittaista viivelinjaa. Joka kierroksella ylä-äänet vaimenevat vähän
 * (kahden näytteen painotettu keskiarvo), ja 1. asteen all-pass virittää jakson näytteiden väliin. */
static float voice_level(const Mds *m, const MdsVoice *v)      /* kuinka paljon kielestä on jäljellä */
{
    return v->env * v->vel * exp2_fast(LOG2_FLOOR * (float)v->n * m->inv_rate / v->md_t60);
}

static uint8_t string_line(Mds *m, const MdsVoice *self)
{
    uint8_t used[MDS_STRINGS + 1] = { 0 };
    MdsVoice *best = 0;
    float lvl = 0.0f;
    for (int i = 0; i < MDS_VOICES; i++) {
        MdsVoice *v = &m->v[i];
        if (v == self || !v->active || !v->line) continue;
        used[v->line] = 1;
        float l = voice_level(m, v);
        if (!best || l < lvl) { best = v; lvl = l; }
    }
    for (int k = 1; k <= MDS_STRINGS; k++) if (!used[k]) return (uint8_t)k;
    best->active = 0;                                   /* linjat loppu: hiljaisin kieli antaa omansa */
    return best->line;
}

/* silmukan pituus ja vaimennus säveltaajuudelle f (perussävel -60 dB ajassa md_t60) */
static void string_tune(const Mds *m, MdsVoice *v, float f)
{
    float rate = (float)m->rate, w = 2.0f * PI * f / rate, l60 = logf(ENV_FLOOR), a = 0.0f;
    v->md_f = f;
    float fh = 4000.0f > 2.0f * f ? 4000.0f : 2.0f * f;  /* vertailutaajuus: siellä kesto on lyhyempi */
    if (fh < .4f * rate && v->ks_damp > 0.0f) {
        float th = v->md_t60 * powf(.02f, v->ks_damp);
        float q = expf(2.0f * l60 / f * (1.0f / th - 1.0f / v->md_t60));
        float ch = 1.0f - cosf(2.0f * PI * fh / rate), c0 = 1.0f - cosf(w);
        a = (1.0f - q) / (2.0f * (ch - q * c0));
        if (!(a > 0.0f)) a = 0.0f;
        if (a > .25f) a = .25f;
    }
    v->ks_s = .5f * (1.0f - sqrtf(1.0f - 4.0f * a));
    v->ks_g = expf(l60 / (f * v->md_t60)) / sqrtf(1.0f - 2.0f * a * (1.0f - cosf(w)));
    if (v->ks_g > .99999f) v->ks_g = .99999f;
    float d = rate / f - atan2f(v->ks_s * sinf(w), 1.0f - v->ks_s + v->ks_s * cosf(w)) / w;
    v->ks_d = 0.0f;
    if (v->ks_stiff > 0.0f) {                            /* viive enintään 40 % jaksosta: korkeat kielet vähemmän */
        float lim = .1f * d, p = .75f * v->ks_stiff;     /* all-passin viive on (1 + p) / (1 - p) */
        if (lim < 1.05f) p = 0.0f;
        else if ((1.0f + p) / (1.0f - p) > lim) p = (lim - 1.0f) / (lim + 1.0f);
        if (p > 0.0f) {
            v->ks_d = -p;
            d -= 4.0f * (w + 2.0f * atan2f(p * sinf(w), 1.0f - p * cosf(w))) / w;
        }
    }
    if (d > (float)(MDS_STRING_LEN - 2)) d = (float)(MDS_STRING_LEN - 2);
    if (d < 2.5f) d = 2.5f;
    float fr = d - (float)v->ks_len;
    if (!v->ks_len || fr < .2f || fr > 1.6f) {           /* hystereesi: vibrato ei hypi kokonaisissa näytteissä */
        v->ks_len = (uint32_t)(d - .4f);
        fr = d - (float)v->ks_len;
    }
    v->ks_c = sinf((1.0f - fr) * w * .5f) / sinf((1.0f + fr) * w * .5f);
}

static void string_on(Mds *m, MdsVoice *v, const MusicInstrument *in, float vel, float t60)
{
    static const float BODY[4][3] = {                    /* koppa: taajuus (Hz), soinnin kesto (s), voimakkuus */
        { 104, .16f, 1.6f }, { 206, .13f, 1.8f }, { 392, .09f, 1.2f }, { 910, .05f, .9f } };
    v->line = string_line(m, v);
    float *b = m->line[v->line - 1];
    memset(b, 0, MDS_STRING_LEN * sizeof *b);            /* syvä taivutus alas ei lue edellisen kielen jäämiä */
    v->md_t60 = t60 > .02f ? t60 : .02f;
    v->ks_damp = in->damp;
    v->ks_body = in->body;
    v->ks_stiff = in->stiff;
    memset(v->ks_dx, 0, sizeof v->ks_dx);
    memset(v->ks_dy, 0, sizeof v->ks_dy);
    v->ks_len = 0;
    v->ks_x1 = v->ks_ax = v->ks_ay = 0.0f;
    string_tune(m, v, v->f0 * m->bend[v->ch]);
    int n = (int)v->ks_len;
    float pos = in->strike, h = in->hardness + .4f * (vel - .7f), nz = in->noise;
    if (in->scatter > 0.0f) pos += .2f * in->scatter * (rnd(m) - .5f);
    if (pos < .03f) pos = .03f;
    if (pos > .5f) pos = .5f;
    if (h < 0.0f) h = 0.0f;
    if (h > 1.0f) h = 1.0f;
    /* näpätty kieli: pulssi, jonka leveys on näppäilykohta (osasävelet sin(pi k pos) / k), sekä kohina */
    float mean = 0.0f, lo = 0.0f, k = 1.0f - expf(-2.0f * PI * 700.0f * exp2f(4.5f * h) * m->inv_rate);
    for (int i = 0; i < n; i++) {
        float edge = pos * (float)n - (float)i, p = edge >= 1.0f ? 1.0f : edge > 0.0f ? edge : 0.0f;
        b[i] = (1.0f - nz) * (p - pos) + (nz > 0.0f ? nz * .6f * (2.0f * rnd(m) - 1.0f) : 0.0f);
        mean += b[i];
    }
    mean /= (float)n;
    for (int r = 0; r < 2; r++)                          /* kaksi kierrosta: alipäästö jaksollisena */
        for (int i = 0; i < n; i++) {
            lo += k * (b[i] - mean - lo);
            if (r) b[i] = lo;
        }
    float sq = 0.0f, pk = 0.0f;
    for (int i = 0; i < n; i++) { sq += b[i] * b[i]; if (fabsf(b[i]) > pk) pk = fabsf(b[i]); }
    float g = .5f / sqrtf(sq / (float)n + 1e-12f);       /* taso ei riipu kohdasta eikä terävyydestä … */
    if (g * pk > 1.5f) g = 1.5f / pk;                    /* … mutta huippu pysyy kurissa */
    for (int i = 0; i < n; i++) b[i] *= g;
    v->ks_pos = (uint32_t)n;                             /* seuraava kirjoituspaikka; luetaan ks_len taaempaa */
    v->nmode = v->ks_body > 0.0f ? 4 : 0;
    for (int i = 0; i < v->nmode; i++) {
        float w = 2.0f * PI * BODY[i][0] * m->inv_rate, r = exp_coef(BODY[i][1], m->rate);
        v->md_c1[i] = 2.0f * r * cosf(w);
        v->md_c2[i] = -r * r;
        v->md_g[i] = v->ks_body * BODY[i][2] * 2.0f * (1.0f - r) * sinf(w);
        v->md_y1[i] = v->md_y2[i] = 0.0f;
    }
    v->sustain = 1.0f;
    v->len = (uint32_t)((v->md_t60 + .02f) * (float)m->rate);
}

static float string_sample(Mds *m, MdsVoice *v, float f)
{
    if (v->n % FILTER_STEP == 0 && fabsf(f - v->md_f) > 1e-5f * f) string_tune(m, v, f);
    float *b = m->line[v->line - 1];
    float x = b[(v->ks_pos - v->ks_len) & (MDS_STRING_LEN - 1)];
    float lp = v->ks_g * ((1.0f - v->ks_s) * x + v->ks_s * v->ks_x1);
    v->ks_x1 = x;
    if (v->ks_d < 0.0f)
        for (int i = 0; i < 4; i++) {                    /* dispersio: matalat viivästyvät enemmän kuin korkeat */
            float o = v->ks_d * (lp - v->ks_dy[i]) + v->ks_dx[i];
            v->ks_dx[i] = lp;
            v->ks_dy[i] = lp = undenorm(o);
        }
    float y = v->ks_c * (lp - v->ks_ay) + v->ks_ax;      /* all-pass: murto-osa näytteestä */
    v->ks_ax = lp;
    v->ks_ay = undenorm(y);
    b[v->ks_pos] = v->ks_ay;
    v->ks_pos = (v->ks_pos + 1) & (MDS_STRING_LEN - 1);
    float out = x;
    for (int i = 0; i < v->nmode; i++) {                 /* koppa soi kielen mukana */
        float o = v->md_c1[i] * v->md_y1[i] + v->md_c2[i] * v->md_y2[i] + v->md_g[i] * x;
        v->md_y2[i] = v->md_y1[i];
        v->md_y1[i] = undenorm(o);
        out += o;
    }
    return out;
}

static float voice_sample(Mds *m, MdsVoice *v)
{
    float t = (float)v->n * m->inv_rate, x;
    float mt = v->framed ? v->tq : t;          /* modulaatioiden aika: ruututilassa porrastettu */
    if (v->framed ? v->fedge : v->n % FILTER_STEP == 0) {   /* hitaat muutokset: sync, suodatin */
        v->fedge = 0;
        if (v->sync > 0.0f) {
            v->sync_r = v->sync;
            if (v->sync_env != 0.0f && v->sync_dec > 0.0f && mt < v->sync_dec)
                v->sync_r *= exp2_fast(v->sync_env * exp2_fast(LOG2_FLOOR * mt / v->sync_dec));
            if (v->sync_r < 1.0f) v->sync_r = 1.0f;
        }
        if (v->mod_rate > 0.0f) mod_update(m, v, mt);
        if (v->ftype) filter_update(m, v, mt);
        if (v->fm) fm_update(v, mt);
        if (v->dr_cents > 0.0f) drift_update(m, v, mt);
#if MDS_WAVETABLE
        if (v->wave == W_TABLE) wt_update(v, v->f0, mt);
#endif
    }
    float f = v->f0;
    if (v->dr_cents > 0.0f) f *= v->dr_mul;     /* vireen vaellus */
    if (v->scoop_oct != 0.0f && mt < v->scoop_t) {   /* jousen isku: alakanttiin, nousee paikalleen */
        float r = 1.0f - mt / v->scoop_t;
        f *= exp2_fast(v->scoop_oct * r * r);
    }
    if (v->wave == W_NOISE) {
        x = rnd(m) * 2.0f - 1.0f;
    } else if (v->wave == W_MODAL) {
        if (v->lfo_depth > 0.0f) f += v->lfo_depth * vib_lfo(v, mt);
        x = modal_sample(m, v, f);
    } else if (v->wave == W_STRING) {
        if (v->lfo_depth > 0.0f) f += v->lfo_depth * vib_lfo(v, mt);
        x = string_sample(m, v, f);
    } else {
        if (v->perc && v->f1 > 0.0f) {         /* rummun pudottava sävel: f0 · (f1 / f0)^(t / kesto) */
            if (v->sw_f0 != v->f0 || v->sw_f1 != v->f1) {   /* log2 vain, kun sävelet muuttuvat */
                v->sw_f0 = v->f0; v->sw_f1 = v->f1;
                v->sw_l2 = log2f(v->f1 / v->f0);
            }
            f = v->f0 * exp2_fast(v->sw_l2 * (mt < v->fdur ? mt / v->fdur : 1.0f));
        }
        if (v->lfo_depth > 0.0f) f += v->lfo_depth * vib_lfo(v, mt);
        float pw = v->pw > 0.0f ? v->pw : .5f;
        if (v->wave == W_SQUARE && v->pwm > 0.0f) {   /* kolmio-LFO: hidas edestakainen pyyhkäisy */
            float u = v->pwm_rate * mt;
            u -= floorf(u);
            pw += v->pwm * (4.0f * fabsf(u - .5f) - 1.0f);
            if (pw < .02f) pw = .02f;
            if (pw > .98f) pw = .98f;
        }
        float off = 0.0f;
        if (v->fm) {                           /* FM: modulaattori siirtää kantajan vaihetta */
            float y = sin2pi(v->pfm + v->fm_fb * (v->fm_y1 + v->fm_y2) * (.5f / (2.0f * PI)));
            v->fm_y2 = v->fm_y1;
            v->fm_y1 = y;
            v->pfm = advance(v->pfm, (v->fm_hz > 0.0f ? v->fm_hz : f * v->fm_ratio) * m->inv_rate);
            off = v->fm_i * y * (1.0f / (2.0f * PI));
        }
        if (v->det > 1.0f) {                   /* detune: kaksi oskillaattoria ±detune/2, sama teho */
            float dt1 = f / v->det * m->inv_rate, dt2 = f * v->det * m->inv_rate;
            x = (osc_run(v, &v->ph, &v->pm, dt1, pw, off) + osc_run(v, &v->ph2, &v->pm2, dt2, pw, off)) * .70711f;
        } else {
            x = osc_run(v, &v->ph, &v->pm, f * m->inv_rate, pw, off);
        }
    }
    if (v->ring > 0.0f) {                      /* rengasmodulaatio: kerrotaan kanttiaallolla */
        float dr = f * v->ring * m->inv_rate;
        x *= 1.0f - v->ring_mix + v->ring_mix * osc(W_SQUARE, v->pr, dr, .5f);
        v->pr = advance(v->pr, dr);
    }
    if (v->sub > 0.0f) {                       /* sini oktaavia alempana */
        x += v->sub * sin2pi(v->psub);
        v->psub = advance(v->psub, f * .5f * m->inv_rate);
    }
    if (v->noise > 0.0f) x += v->noise * (2.0f * rnd(m) - 1.0f);   /* kohinakerros (rms kuin aalto) */
    if (v->drive > 0.0f) x = tanh_fast(v->drive * x) * v->dnorm;
    if (v->filtered) x = biquad_run(&v->flt, x);
    if (v->trem > 0.0f) x *= 1.0f - v->trem * (.5f + .5f * sin2pi(v->trem_rate * mt));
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

/* ruututila: modulaatiot etenevät ruuduittain nuotin alusta (kanavan soitin voi jättäytyä pois) */
static void frame_start(Mds *m, MdsVoice *v, int ch)
{
    v->framed = m->frame_len > 0.0f && !m->inst[ch]->frame_off;
    v->frames = 0;
    v->tq = 0.0f;
    v->fedge = 1;                              /* hitaat arvot heti nuotin alussa */
}

/* tasavoimainen panorointi: -1 vasen … 1 oikea */
static void set_pan(MdsVoice *v, float pan)
{
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    float x = (pan + 1.0f) * .5f;
    v->gl = cosf(x * PI / 2.0f) * 1.4142f;
    v->gr = sinf(x * PI / 2.0f) * 1.4142f;
}

/* ---- rummut: kohina ja pudottava sävel ------------------------------------- */
/* Rummun osa. Saman rummun sama osa soi jo: se lyödään uudelleen (vaihe ja suodatin jatkuvat,
 * taso ei notkahda), joten pärinät eivät varaa uusia ääniä. */
static MdsVoice *drum_voice(Mds *m, int ch, int wave, float f0, float f1, float fdur, float dur, float vol)
{
    int comp = m->dcomp++;
    for (int i = 0; i < MDS_VOICES; i++) {
        MdsVoice *v = &m->v[i];
        if (!v->active || !v->perc || v->ch != ch || v->note != m->dnote || v->comp != comp || v->wave != wave)
            continue;
        float cur = perc_level(v, (float)v->n / (float)m->rate);
        v->peak = vol > cur ? vol : cur;
        v->p0 = cur;
        v->decay = dur;
        v->n = 0;                                            /* nousu soivasta tasosta huippuun */
        frame_start(m, v, ch);
        v->len = v->n + (uint32_t)(dur * (float)m->rate + .5f);
        v->f0 = f0; v->f1 = f1; v->fdur = fdur;
        return v;
    }
    MdsVoice *v = alloc_voice(m);
    v->note = m->dnote;
    v->comp = (uint8_t)comp;
    frame_start(m, v, ch);
    v->perc = 1;
    v->wave = (uint8_t)wave;
    v->ch = (uint8_t)ch;
    v->peak = vol; v->attack = .002f; v->decay = dur;
    float pan = m->inst[ch]->pan + m->pan[ch];               /* kanavan paikka kuten ennen ... */
    set_pan(v, pan);
    if (m->dpan > 0.0f) v->gl *= 1.0f - m->dpan;             /* ... ja setin osa balanssilla: vastakkainen */
    if (m->dpan < 0.0f) v->gr *= 1.0f + m->dpan;             /* puoli hiljenee, lähempi ei kovene */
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

/* patarumpu: perussävel ja kalvon epäharmoniset osasävelet (≈ 1,5 ja 2), lyönnin kohina */
static void timpani(Mds *m, int ch, int note, float vel)
{
    /* kalvon osasävelet (kattilan virittämät, lähes harmoniset 1 : 1,5 : 1,74 : 2 : 2,25); kova lyönti
     * kirkastaa ylempiä, sävel painuu iskun jälkeen paikalleen; huopakapulan pehmeä tömähdys */
    static const float RATIO[] = { 1.0f, 1.504f, 1.742f, 2.0f, 2.245f };
    static const float DUR[] = { 2.2f, 1.3f, .9f, .7f, .5f };
    static const float AMP[] = { .7f, .3f, .15f, .1f, .06f };     /* summa ≈ vanhan kolmen osasävelen */
    float f = note_hz(note), b = .2f + .8f * m->dvel;
    m->dpan = -.1f + .03f * (float)(note - 47);                  /* matalat hieman vasemmalla */
    for (int k = 0; k < 5; k++)
        drum_voice(m, ch, W_SINE, f * RATIO[k] * 1.015f, f * RATIO[k], .08f, DUR[k],
                   AMP[k] * vel * (k == 0 ? 1.0f : k == 1 ? b : b * b));
    MdsVoice *v = drum_voice(m, ch, W_NOISE, 0, 0, 0, .03f, .2f * vel * b);
    v->filtered = 1;
    biquad_set(&v->flt, F_LOW, 300.0f + 900.0f * m->dvel, .7f, m->rate);
}

/* GS-orkesterisetti (rumpukanavan soitin 48): 1 = käsitelty, 0 = vakiosetin ääni */
static int orchestra(Mds *m, int ch, int note, float vel)
{
    switch (note) {
    case 35: case 36:                                       /* konserttibassorumpu: iso kalvo, jylinä */
        drum_voice(m, ch, W_SINE, 70, 48, .2f, 1.6f, .9f * vel);
        drum_voice(m, ch, W_SINE, 110, 80, .2f, .7f, .3f * vel);
        drum_noise(m, ch, .35f, .3f * vel, F_LOW, 180 + 300 * m->dvel, .7f);
        return 1;
    case 25: case 38: case 40:                              /* konserttivirveli (25: pärinä) */
        m->dpan = .12f;                                     /* virvelin jouset, kalvon kaksi muotoa */
        drum_noise(m, ch, .2f, .5f * vel, F_BAND, 3500 + 2000 * m->dvel, .9f);
        drum_noise(m, ch, .12f, .3f * vel, F_HIGH, 6000, .7f);
        drum_voice(m, ch, W_SINE, 200, 185, .03f, .09f, .35f * vel);
        drum_voice(m, ch, W_SINE, 345, 330, .03f, .06f, .2f * vel);
        return 1;
    case 39:                                                /* kastanjetit */
        drum_noise(m, ch, .04f, .5f * vel, F_BAND, 2500, 2.0f);
        return 1;
    case 57: case 59:                                       /* konserttisymbaalit: metallin resonanssit */
        m->dpan = .45f;
        drum_noise(m, ch, 3.0f, .3f * vel, F_HIGH, 5000, .7f);
        drum_noise(m, ch, 2.2f, .3f * vel, F_BAND, 3150, 6.0f);
        drum_noise(m, ch, 1.6f, .25f * vel, F_BAND, 4730, 6.0f);
        drum_noise(m, ch, .9f, .2f * vel, F_BAND, 6900 + 2000 * m->dvel, 4.0f);
        return 1;
    default:
        if (note >= 41 && note <= 53) { timpani(m, ch, note, vel); return 1; }
        return 0;
    }
}

/* ---- rumpusetit jazz, brush ja pop: yksi rivi = yksi rummun osa --------------------------------- */
enum { KJ = 1, KB = 2, KP = 4 };                             /* mihin setteihin rivi kuuluu */
typedef struct {
    uint8_t kits, note, wave, ftype;
    float att, dur, vol, hard;                               /* hard: osuus, joka riippuu lyönnin voimasta */
    float f0, f1, fdur, q, bright;                           /* kohinalla f0 = suodatin, bright: kova lyönti avaa */
} KitPart;
static const KitPart KIT_PART[] = {
/*KIT*/
    { KJ | KB, 36, W_SINE, F_NONE, .002f, .6f, .992f, 0, 105, 62, .07f, 0, 0 },   /* jazzbasso: pieni ja viritetty, soi, huopanuija */
    { KJ | KB, 36, W_SINE, F_NONE, .002f, .22f, .352f, .5f, 190, 125, .05f, 0, 0 },
    { KJ | KB, 36, W_NOISE, F_LOW, .002f, .035f, .72f, .6f, 650, 0, 0, .7f, .8f },
    { KP, 36, W_SINE, F_NONE, .002f, .34f, 1.176f, 0, 150, 50, .07f, 0, 0 },   /* popbasso: tiukka, vaimennettu, naksahdus */
    { KP, 36, W_TRI, F_NONE, .002f, .05f, .616f, .4f, 420, 90, .02f, 0, 0 },
    { KP, 36, W_NOISE, F_BAND, .002f, .018f, 1.008f, .7f, 3600, 0, 0, 1, .4f },
    { KJ, 38, W_SINE, F_NONE, .002f, .24f, .34f, 0, 228, 205, .03f, 0, 0 },   /* jazzvirveli: korkea vire, matto sihisee */
    { KJ, 38, W_SINE, F_NONE, .002f, .15f, .2f, .5f, 392, 372, .03f, 0, 0 },
    { KJ, 38, W_NOISE, F_BAND, .002f, .26f, .55f, .3f, 4200, 0, 0, .8f, .5f },
    { KJ, 38, W_NOISE, F_HIGH, .002f, .17f, .24f, .5f, 7000, 0, 0, .7f, 0 },
    { KP, 38, W_SINE, F_NONE, .002f, .22f, .55f, 0, 205, 172, .04f, 0, 0 },   /* popvirveli: syvä runko, terävä isku, lyhyt huone */
    { KP, 38, W_SINE, F_NONE, .002f, .12f, .25f, .5f, 335, 310, .03f, 0, 0 },
    { KP, 38, W_NOISE, F_HIGH, .002f, .24f, .42f, .2f, 2200, 0, 0, .7f, .4f },
    { KP, 38, W_NOISE, F_BAND, .012f, .42f, .32f, 0, 1700, 0, 0, .7f, 0 },
    { KP, 38, W_NOISE, F_BAND, .002f, .02f, .7f, .7f, 3200, 0, 0, .9f, 0 },
    { KJ, 40, W_SINE, F_NONE, .002f, .2f, .27f, 0, 250, 225, .03f, 0, 0 },   /* kanttilyönti: kehä soi */
    { KJ, 40, W_SINE, F_NONE, .002f, .13f, .306f, .4f, 520, 500, .02f, 0, 0 },
    { KJ, 40, W_SINE, F_NONE, .002f, .05f, .18f, .6f, 1480, 1440, .01f, 0, 0 },
    { KJ, 40, W_NOISE, F_BAND, .002f, .28f, .54f, 0, 4600, 0, 0, .8f, .5f },
    { KP, 40, W_SINE, F_NONE, .002f, .18f, .45f, 0, 235, 205, .03f, 0, 0 },   /* kanttilyönti */
    { KP, 40, W_SINE, F_NONE, .002f, .12f, .35f, .4f, 560, 530, .02f, 0, 0 },
    { KP, 40, W_NOISE, F_HIGH, .002f, .22f, .5f, 0, 2800, 0, 0, .7f, .4f },
    { KP, 40, W_NOISE, F_BAND, .012f, .4f, .3f, 0, 1900, 0, 0, .7f, 0 },
    { KB, 38, W_NOISE, F_BAND, .005f, .13f, .8f, .3f, 2600, 0, 0, .6f, .7f },   /* vispilän napautus: pehmeä aluke, vähän runkoa */
    { KB, 38, W_NOISE, F_HIGH, .004f, .09f, .22f, .5f, 6500, 0, 0, .7f, 0 },
    { KB, 38, W_SINE, F_NONE, .002f, .12f, .13f, .6f, 225, 205, .03f, 0, 0 },
    { KB, 39, W_NOISE, F_BAND, .003f, .2f, .95f, .2f, 2300, 0, 0, .6f, .7f },   /* vispilän läimäys */
    { KB, 39, W_NOISE, F_HIGH, .002f, .15f, .35f, .4f, 6000, 0, 0, .7f, 0 },
    { KB, 39, W_SINE, F_NONE, .002f, .18f, .24f, .5f, 222, 200, .03f, 0, 0 },
    { KB, 40, W_NOISE, F_BAND, .13f, .7f, .275f, 0, 2900, 0, 0, .6f, .4f },   /* vispilän pyöräytys: kohina nousee ja laskee */
    { KB, 40, W_NOISE, F_HIGH, .17f, .55f, .066f, 0, 6500, 0, 0, .7f, 0 },
    { KJ | KB | KP, 37, W_SINE, F_NONE, .002f, .05f, .32f, .3f, 1720, 1680, .01f, 0, 0 },   /* kehälyönti: puu */
    { KJ | KB | KP, 37, W_SINE, F_NONE, .002f, .08f, .28f, 0, 840, 820, .01f, 0, 0 },
    { KJ | KB | KP, 37, W_NOISE, F_BAND, .002f, .03f, .48f, .5f, 2600, 0, 0, 1.2f, 0 },
    { KJ | KP, 39, W_NOISE, F_BAND, .002f, .2f, .95f, 0, 1250, 0, 0, 1.3f, 0 },   /* taputus: kaksi kämmenparia */
    { KJ | KP, 39, W_NOISE, F_BAND, .014f, .16f, .8f, 0, 1900, 0, 0, 1.4f, 0 },
    { KJ | KP, 39, W_NOISE, F_HIGH, .002f, .05f, .2f, 0, 3500, 0, 0, .7f, 0 },
    { KJ | KB, 42, W_NOISE, F_HIGH, .002f, .07f, .34f, .2f, 7600, 0, 0, .7f, .3f },   /* hi-hat kiinni */
    { KJ | KB, 42, W_NOISE, F_BAND, .002f, .05f, .5f, .4f, 5200, 0, 0, 3, 0 },
    { KP, 42, W_NOISE, F_HIGH, .002f, .06f, .42f, .2f, 8200, 0, 0, .7f, .3f },
    { KP, 42, W_NOISE, F_BAND, .002f, .045f, .6f, .4f, 6300, 0, 0, 4, 0 },
    { KJ | KB | KP, 44, W_NOISE, F_BAND, .002f, .075f, .8f, 0, 3900, 0, 0, 1.6f, 0 },   /* hi-hat jalalla: tsik */
    { KJ | KB | KP, 44, W_NOISE, F_HIGH, .002f, .055f, .28f, 0, 7800, 0, 0, .7f, 0 },
    { KJ | KB | KP, 46, W_NOISE, F_HIGH, .002f, .75f, .3f, 0, 7200, 0, 0, .7f, .3f },   /* hi-hat auki: kiinni lyönti tai jalka katkaisee */
    { KJ | KB | KP, 46, W_NOISE, F_BAND, .002f, .6f, .4f, 0, 5200, 0, 0, 4, 0 },
    { KJ | KB | KP, 46, W_NOISE, F_BAND, .002f, .45f, .35f, 0, 8300, 0, 0, 5, 0 },
    { KJ | KP, 51, W_SINE, F_NONE, .002f, 1.1f, .062f, .3f, 2470, 0, 0, 0, 0 },   /* ride: kapulan piste, metallin osasävelet, hiljainen matto */
    { KJ | KP, 51, W_SINE, F_NONE, .002f, .8f, .069f, .4f, 3610, 0, 0, 0, 0 },
    { KJ | KP, 51, W_SINE, F_NONE, .002f, .5f, .062f, .5f, 5230, 0, 0, 0, 0 },
    { KJ | KP, 51, W_NOISE, F_HIGH, .002f, .045f, .5f, .5f, 6000, 0, 0, .7f, .4f },
    { KJ | KP, 51, W_NOISE, F_HIGH, .002f, 1.5f, .144f, 0, 6800, 0, 0, .7f, .4f },
    { KJ | KP, 51, W_NOISE, F_BAND, .002f, 2, .2f, .3f, 4100, 0, 0, 4, 0 },
    { KB, 51, W_SINE, F_NONE, .002f, .7f, .033f, .3f, 2470, 0, 0, 0, 0 },   /* ride vispilällä: matto edellä */
    { KB, 51, W_NOISE, F_BAND, .004f, .07f, .65f, .4f, 4800, 0, 0, .7f, 0 },
    { KB, 51, W_NOISE, F_HIGH, .002f, 1.2f, .169f, 0, 6200, 0, 0, .7f, .4f },
    { KB, 51, W_NOISE, F_BAND, .002f, 1.6f, .169f, 0, 3900, 0, 0, 4, 0 },
    { KJ, 59, W_SINE, F_NONE, .002f, 1.4f, .072f, .3f, 2090, 0, 0, 0, 0 },   /* toinen ride: tummempi, niitit */
    { KJ, 59, W_SINE, F_NONE, .002f, .9f, .066f, .4f, 3170, 0, 0, 0, 0 },
    { KJ, 59, W_NOISE, F_HIGH, .002f, .04f, .42f, .5f, 5200, 0, 0, .7f, 0 },
    { KJ, 59, W_NOISE, F_HIGH, .002f, 2.8f, .18f, 0, 7600, 0, 0, .7f, 0 },
    { KJ, 59, W_NOISE, F_BAND, .002f, 2.2f, .24f, 0, 3500, 0, 0, 4, 0 },
    { KJ | KB | KP, 53, W_SINE, F_NONE, .002f, 1.6f, .094f, 0, 1180, 0, 0, 0, 0 },   /* riden kupu */
    { KJ | KB | KP, 53, W_SINE, F_NONE, .002f, 1.2f, .083f, .2f, 1985, 0, 0, 0, 0 },
    { KJ | KB | KP, 53, W_SINE, F_NONE, .002f, .9f, .055f, .3f, 3140, 0, 0, 0, 0 },
    { KJ | KB | KP, 53, W_NOISE, F_HIGH, .002f, 1, .05f, 0, 6500, 0, 0, .7f, 0 },
    { KJ | KB, 49, W_NOISE, F_HIGH, .002f, 2.4f, .3f, 0, 4300, 0, 0, .7f, .4f },   /* symbaali: ohut, tumma */
    { KJ | KB, 49, W_NOISE, F_BAND, .002f, 2, .42f, 0, 2700, 0, 0, 3, 0 },
    { KJ | KB, 49, W_NOISE, F_BAND, .002f, 1.4f, .38f, 0, 4900, 0, 0, 4, 0 },
    { KJ | KB, 49, W_NOISE, F_BAND, .002f, .12f, .4f, .6f, 1800, 0, 0, .8f, 0 },
    { KP, 49, W_NOISE, F_HIGH, .002f, 2.6f, .36f, 0, 5200, 0, 0, .7f, .4f },   /* symbaali: kirkas */
    { KP, 49, W_NOISE, F_BAND, .002f, 2.1f, .36f, 0, 3600, 0, 0, 3, 0 },
    { KP, 49, W_NOISE, F_BAND, .002f, 1.5f, .4f, 0, 6400, 0, 0, 4, 0 },
    { KP, 49, W_NOISE, F_BAND, .002f, .1f, .45f, .5f, 2500, 0, 0, .8f, 0 },
    { KJ | KB | KP, 52, W_NOISE, F_HIGH, .002f, 1.5f, .256f, 0, 3600, 0, 0, .7f, .4f },   /* china: räikeä */
    { KJ | KB | KP, 52, W_NOISE, F_BAND, .002f, 1.1f, .56f, 0, 2300, 0, 0, 2.5f, 0 },
    { KJ | KB | KP, 52, W_NOISE, F_BAND, .002f, .8f, .4f, 0, 4400, 0, 0, 3, 0 },
    { KJ | KB | KP, 55, W_NOISE, F_HIGH, .002f, .7f, .34f, 0, 6200, 0, 0, .7f, .3f },   /* splash */
    { KJ | KB | KP, 55, W_NOISE, F_BAND, .002f, .55f, .5f, 0, 5100, 0, 0, 3, 0 },
    { KJ | KB, 41, W_SINE, F_NONE, .002f, .55f, .62f, 0, 108, 86, .1f, 0, 0 },   /* jazztomi: avoin, korkea vire */
    { KJ | KB, 41, W_SINE, F_NONE, .002f, .25f, .2f, .5f, 172, 150, .08f, 0, 0 },
    { KJ | KB, 41, W_NOISE, F_BAND, .002f, .03f, .45f, .6f, 1700, 0, 0, .8f, 0 },
    { KP, 41, W_SINE, F_NONE, .002f, .5f, .85f, 0, 96, 60, .14f, 0, 0 },   /* poptomi: painuva sävel */
    { KP, 41, W_TRI, F_NONE, .002f, .18f, .25f, .4f, 165, 115, .08f, 0, 0 },
    { KP, 41, W_NOISE, F_BAND, .002f, .03f, .7f, .6f, 2400, 0, 0, .8f, 0 },
    { KJ | KB | KP, 54, W_NOISE, F_BAND, .002f, .22f, .7f, 0, 7600, 0, 0, 4, 0 },   /* tamburiini */
    { KJ | KB | KP, 54, W_NOISE, F_HIGH, .002f, .16f, .28f, 0, 9000, 0, 0, .7f, 0 },
    { KJ | KB | KP, 54, W_NOISE, F_BAND, .002f, .05f, .4f, .5f, 5200, 0, 0, 3, 0 },
    { KJ | KB | KP, 56, W_SINE, F_NONE, .002f, .32f, .15f, 0, 587, 0, 0, 0, 0 },   /* lehmänkello */
    { KJ | KB | KP, 56, W_SINE, F_NONE, .002f, .28f, .15f, 0, 845, 0, 0, 0, 0 },
    { KJ | KB | KP, 56, W_NOISE, F_BAND, .002f, .03f, .3f, .4f, 2600, 0, 0, 1.5f, 0 },
    { KJ | KB | KP, 60, W_SINE, F_NONE, .002f, .16f, .45f, 0, 430, 395, .03f, 0, 0 },   /* bongot */
    { KJ | KB | KP, 60, W_SINE, F_NONE, .002f, .08f, .15f, .4f, 830, 790, .02f, 0, 0 },
    { KJ | KB | KP, 60, W_NOISE, F_BAND, .002f, .02f, .3f, .5f, 2600, 0, 0, 1, 0 },
    { KJ | KB | KP, 62, W_SINE, F_NONE, .002f, .07f, .5f, 0, 330, 310, .02f, 0, 0 },   /* conga, vaimennettu */
    { KJ | KB | KP, 62, W_NOISE, F_BAND, .002f, .04f, .6f, .4f, 1700, 0, 0, 1, 0 },
    { KJ | KB | KP, 63, W_SINE, F_NONE, .002f, .34f, .51f, 0, 262, 242, .04f, 0, 0 },   /* congat, avoin */
    { KJ | KB | KP, 63, W_SINE, F_NONE, .002f, .14f, .136f, .4f, 480, 460, .03f, 0, 0 },
    { KJ | KB | KP, 63, W_NOISE, F_BAND, .002f, .025f, .297f, .5f, 1500, 0, 0, 1, 0 },
    { KJ | KB | KP, 65, W_SINE, F_NONE, .002f, .3f, .315f, 0, 340, 318, .03f, 0, 0 },   /* timbalet */
    { KJ | KB | KP, 65, W_SINE, F_NONE, .002f, .25f, .154f, 0, 790, 770, .03f, 0, 0 },
    { KJ | KB | KP, 65, W_NOISE, F_HIGH, .002f, .05f, .175f, .4f, 3500, 0, 0, .7f, 0 },
    { KJ | KB | KP, 67, W_SINE, F_NONE, .002f, .4f, .165f, 0, 900, 0, 0, 0, 0 },   /* agogo */
    { KJ | KB | KP, 67, W_SINE, F_NONE, .002f, .3f, .11f, 0, 1385, 0, 0, 0, 0 },
    { KJ | KB | KP, 69, W_NOISE, F_HIGH, .012f, .07f, .4f, 0, 6500, 0, 0, .7f, 0 },   /* cabasa */
    { KJ | KB | KP, 70, W_NOISE, F_BAND, .008f, .055f, .8f, 0, 6200, 0, 0, 1.5f, 0 },   /* marakassi */
    { KJ | KB | KP, 82, W_NOISE, F_BAND, .018f, .09f, .7f, 0, 7200, 0, 0, 1.3f, 0 },   /* shaker */
    { KJ | KB | KP, 75, W_SINE, F_NONE, .002f, .09f, .325f, 0, 2480, 0, 0, 0, 0 },   /* klaavit */
    { KJ | KB | KP, 75, W_SINE, F_NONE, .002f, .05f, .078f, .4f, 4900, 0, 0, 0, 0 },
    { KJ | KB | KP, 76, W_SINE, F_NONE, .002f, .09f, .35f, 0, 1080, 1050, .01f, 0, 0 },   /* puupalikat */
    { KJ | KB | KP, 76, W_SINE, F_NONE, .002f, .05f, .14f, 0, 1890, 1850, .01f, 0, 0 },
    { KJ | KB | KP, 76, W_NOISE, F_BAND, .002f, .012f, .21f, 0, 3000, 0, 0, 1, 0 },
    { KJ | KB | KP, 80, W_SINE, F_NONE, .002f, .14f, .13f, 0, 4180, 0, 0, 0, 0 },   /* triangeli, vaimennettu */
    { KJ | KB | KP, 80, W_SINE, F_NONE, .002f, .1f, .1f, 0, 6720, 0, 0, 0, 0 },
    { KJ | KB | KP, 81, W_SINE, F_NONE, .002f, 1.8f, .078f, 0, 4180, 0, 0, 0, 0 },   /* triangeli */
    { KJ | KB | KP, 81, W_SINE, F_NONE, .002f, 1.5f, .06f, 0, 6720, 0, 0, 0, 0 },
    { KJ | KB | KP, 81, W_SINE, F_NONE, .002f, .9f, .036f, 0, 9350, 0, 0, 0, 0 },
/*KIT*/
};

/* nuotti -> taulukon rumpu, vire ja paikka (samanlaiset rummut jakavat rivit) */
static int kit_note(int note, float *tune, float *pan)
{
    *tune = 1.0f;
    *pan = 0.0f;
    switch (note) {
    case 25: return 38;
    case 35: *tune = .92f; return 36;
    case 42: case 44: case 46: *pan = -.3f; return note;
    case 41: case 43: case 45: case 47: case 48: case 50:
        *tune = 1.0f + .11f * (float)(note - 41);
        *pan = .4f - .08f * (float)(note - 41);
        return 41;
    case 49: case 55: *pan = -.35f; return note;
    case 57: *tune = .88f; *pan = .35f; return 49;
    case 52: *pan = .35f; return note;
    case 51: case 53: case 59: *pan = .4f; return note;
    case 54: case 69: case 70: case 82: *pan = .25f; return note;
    case 56: *pan = .15f; return note;
    case 60: *pan = -.2f; return note;
    case 61: *tune = .72f; *pan = -.2f; return 60;
    case 62: case 63: *pan = -.25f; return note;
    case 64: *tune = .78f; *pan = -.25f; return 63;
    case 65: *pan = .2f; return note;
    case 66: *tune = .74f; *pan = .2f; return 65;
    case 68: *tune = .75f; return 67;
    case 77: *tune = .78f; return 76;
    default: return note;
    }
}

/* 1 = soitettu, 0 = setissä ei ole tätä rumpua: vakiosetin ääni */
static int kit_drum(Mds *m, int ch, int note, float vel, int bit)
{
    float tune, pan;
    int base = kit_note(note, &tune, &pan), hit = 0;
    if (bit == KP && note == 59) base = 51;
    if (bit == KB && note == 59) { base = 51; tune = .88f; }
    if (note == 42 || note == 44)                            /* avoin hi-hat sulkeutuu */
        for (int i = 0; i < MDS_VOICES; i++) {
            MdsVoice *v = &m->v[i];
            if (!v->active || !v->perc || v->ch != ch || v->note != 46) continue;
            v->peak = v->p0 = perc_level(v, (float)v->n / (float)m->rate);
            v->attack = .002f; v->decay = .04f; v->n = 0;
            v->len = (uint32_t)(.042f * (float)m->rate + .5f);
        }
    m->dpan = pan;
    for (unsigned k = 0; k < sizeof KIT_PART / sizeof KIT_PART[0]; k++) {
        const KitPart *p = &KIT_PART[k];
        if (p->note != base || !(p->kits & bit)) continue;
        float vol = p->vol * vel * (1.0f - p->hard + p->hard * m->dvel), f = p->f0 * tune;
        MdsVoice *v;
        hit = 1;
        if (p->wave == W_NOISE) {
            v = drum_voice(m, ch, W_NOISE, 0, 0, 0, p->dur, vol);
            v->filtered = 1;
            biquad_set(&v->flt, p->ftype, f * (1.0f + p->bright * (m->dvel - .7f)), p->q, m->rate);
        } else {
            v = drum_voice(m, ch, p->wave, f, p->f1 * tune, p->fdur, p->dur, vol);
        }
        v->attack = p->att;
        v->len = (uint32_t)((p->att + p->dur) * (float)m->rate + .5f);
    }
    return hit;
}

/* Kannettavan kaiuttimet eivät toista 50 Hz:ä: bassorummussa on myös napsahdus ja kolmio. */
static void drum(Mds *m, int ch, int note, float vel, int kit)
{
    if (vel <= 0.0f) return;                                /* volume = 0: rumpu mykistetty */
    vel *= DRUM_GAIN;
    m->dnote = (uint8_t)note;
    m->dcomp = 0;
    m->dpan = 0.0f;
    if (kit >= MUS_KIT_JAZZ && kit <= MUS_KIT_POP) {
        if (kit_drum(m, ch, note, vel, 1 << (kit - MUS_KIT_JAZZ))) return;
        m->dpan = 0.0f;
    }
    if (kit == MUS_KIT_ORCHESTRA) {
        if (orchestra(m, ch, note, vel)) return;
        if (note == 27 || note == 28) note = 42;            /* orkesterisetin hi-hatit ja ride */
        else if (note == 29) note = 46;
        else if (note == 30) note = 51;
    }
    switch (note) {
    case 35: case 36:                                       /* bassorumpu: runko, isku, napsaus */
        drum_voice(m, ch, W_SINE, 170, 42, .11f, .5f, 1.0f * vel);
        drum_voice(m, ch, W_TRI, 400, 60, .025f, .08f, .6f * vel);
        drum_noise(m, ch, .012f, .4f * vel, F_LOW, 4000, .7f);
        break;
    case 25: case 38: case 40:                              /* virveli (25: GS-pärinä) */
        drum_noise(m, ch, .18f, .7f * vel, F_HIGH, 900, .7f);
        drum_voice(m, ch, W_TRI, 220, 160, .06f, .09f, .5f * vel);
        break;
    case 37: case 39:                                       /* sivulyönti, taputus */
        drum_noise(m, ch, .1f, .6f * vel, F_BAND, 1500, .8f);
        break;
    case 42: case 44:                                       /* suljettu hi-hat */
        m->dpan = -.3f;
        drum_noise(m, ch, .05f, .45f * vel, F_HIGH, 7000, .7f);
        break;
    case 46:                                                /* avoin hi-hat */
        m->dpan = -.3f;
        drum_noise(m, ch, .3f, .4f * vel, F_HIGH, 7000, .7f);
        break;
    case 49: case 52: case 55: case 57:                     /* symbaalit: kohina + metallin resonanssi */
        m->dpan = note == 57 ? .35f : -.35f;
        drum_noise(m, ch, 1.2f, .35f * vel, F_HIGH, 4000, .7f);
        drum_noise(m, ch, .8f, .2f * vel, F_BAND, 5200, 5.0f);
        break;
    case 51: case 53: case 59:                              /* ride */
        m->dpan = .4f;
        drum_noise(m, ch, .4f, .25f * vel, F_HIGH, 7000, .7f);
        break;
    case 41: case 43: case 45: case 47: case 48: case 50: { /* tomit */
        float f = 110.0f + (float)(note - 41) * 18.0f;
        m->dpan = .4f - .08f * (float)(note - 41);          /* tomit: korkeat vasemmalla */
        drum_voice(m, ch, W_TRI, f, f * .6f, .2f, .25f, .8f * vel);
        break;
    }
    default:
        drum_noise(m, ch, .08f, .4f * vel, F_BAND, 3000, .8f);
        break;
    }
}

/* ---- arpeggio: kanavan soivat nuotit nousevassa järjestyksessä yhdellä äänellä ---- */

static MdsVoice *arp_voice(Mds *m, int ch)
{
    for (int i = 0; i < MDS_VOICES; i++)
        if (m->v[i].active && m->v[i].arp && m->v[i].gate && m->v[i].ch == ch) return &m->v[i];
    return 0;
}

static void arp_add(Mds *m, int ch, int note)
{
    int n = m->arp_n[ch], k = 0;
    uint8_t *nt = m->arp_note[ch], *dn = m->arp_down[ch];
    while (k < n && nt[k] < note) k++;
    if (k < n && nt[k] == note) { dn[k] = 1; return; }
    if (n >= MDS_ARP_NOTES) return;                        /* täynnä: ylimääräinen nuotti ohitetaan */
    memmove(nt + k + 1, nt + k, (size_t)(n - k));
    memmove(dn + k + 1, dn + k, (size_t)(n - k));
    nt[k] = (uint8_t)note; dn[k] = 1;
    m->arp_n[ch] = (uint8_t)(n + 1);
}

/* poistaa nuotit, joiden kosketin on ylhäällä; tyhjä lista vapauttaa äänen */
static void arp_prune(Mds *m, int ch)
{
    int n = m->arp_n[ch], w = 0;
    for (int k = 0; k < n; k++)
        if (m->arp_down[ch][k]) {
            m->arp_note[ch][w] = m->arp_note[ch][k];
            m->arp_down[ch][w++] = 1;
        }
    m->arp_n[ch] = (uint8_t)w;
    if (!w) {
        MdsVoice *v = arp_voice(m, ch);
        if (v) release(m, v);
    }
}

static void arp_off(Mds *m, int ch, int note)
{
    for (int k = 0; k < m->arp_n[ch]; k++)
        if (m->arp_note[ch][k] == note) m->arp_down[ch][k] = 0;
    if (!m->pedal[ch]) arp_prune(m, ch);
}

/* ---- MIDI-tapahtumat ------------------------------------------------------- */
/* unison: nuotti soi n äänellä, vireet tasaisesti ±unison_detune/2, paikat leveyden yli,
 * jokaisella oma vaihe, vaellus ja LFO; teho ennallaan (1/√n) */
static void unison(Mds *m, MdsVoice *v, const MusicInstrument *in, float pan, int velocity)
{
    int n = in->unison > 7 ? 7 : in->unison;
    float g = 1.0f / sqrtf((float)n);
    v->vel *= g;
    MdsVoice proto = *v;
    for (int u = 0; u < n; u++) {
        MdsVoice *w = v;
        if (u > 0) { w = alloc_voice(m); *w = proto; w->line = 0; }
        float x = 2.0f * (float)u / (float)(n - 1) - 1.0f;            /* -1..1 */
        float r = exp2f(.5f * in->unison_detune * x / 1200.0f);
        w->f0 *= r; w->fbase *= r;
        w->lfo_depth *= r;
        if (w->wave == W_STRING) string_on(m, w, in, (float)velocity / 127.0f, v->md_t60);   /* oma kieli */
        w->ph = rnd(m);
        if (w->det > 1.0f) w->ph2 = rnd(m);
        if (w->dr_cents > 0.0f) {
            w->dr_rate = .6f + .8f * rnd(m);
            w->dr_a = w->dr_cents * (2.0f * rnd(m) - 1.0f);
            w->dr_b = w->dr_cents * (2.0f * rnd(m) - 1.0f);
            drift_update(m, w, 0.0f);
        }
        if (w->mod_rate > 0.0f) {
            w->mod_ph = rnd(m);
            w->mod_a = 2.0f * rnd(m) - 1.0f;
            w->mod_b = 2.0f * rnd(m) - 1.0f;
            mod_update(m, w, 0.0f);
        }
        set_pan(w, pan + in->unison_width * x);
    }
}

/* nuotin decay: decay_key lyhentää korkeita ja pidentää matalia (piano, kitara, harppu) */
static float note_decay(const MusicInstrument *in, float f)
{
    return in->decay_key > 0.0f ? in->decay * powf(261.63f / f, in->decay_key) : in->decay;
}

static void note_on(Mds *m, int ch, int note, int velocity)
{
    const MusicInstrument *in = m->inst[ch];
    float vel = (float)velocity / 127.0f, dec = note_decay(in, note_hz(note + in->transpose));
    if (in->wave == MUS_DRUMS) { m->dvel = vel; drum(m, ch, note, vel * in->volume, in->kit); return; }
    if (in->volume <= 0.0f) return;                          /* mykistetty: ei varata ääntä */
    MdsVoice *v = 0;
    if (in->arp > 0.0f) {                                   /* arpeggio: lisätään soivaan ääneen */
        if (arp_voice(m, ch)) { arp_add(m, ch, note); return; }
        m->arp_n[ch] = 0;
        arp_add(m, ch, note);
    }
    for (int i = 0; i < MDS_VOICES; i++) {                  /* sama nuotti uudestaan: vanha häivytetään */
        MdsVoice *o = &m->v[i];                              /* nopeasti (ei napsua), uusi omaan ääneen */
        if (!o->active || o->perc || o->ch != ch || o->note != note || o->retired) continue;
        o->gate = 0;
        o->held = 0;
        o->retired = 1;
        o->rel_n = o->n;
        o->release = RETRIG_FADE;
        o->k_rel = exp_coef(RETRIG_FADE, m->rate);
    }
    v = alloc_voice(m);
    static const uint8_t WAVE[] = { W_SQUARE, W_TRI, W_SAW, W_SINE, W_NOISE };
    v->wave = WAVE[in->wave < MUS_DRUMS ? in->wave : 0];
    if (in->wave == MUS_TABLE) {                             /* wavetable (pois käännöksestä: saha) */
#if MDS_WAVETABLE
        v->wave = W_TABLE;
        v->wt1 = in->table < MDS_WT_TABLES ? in->table : 0;
        v->wt2 = in->table2 < MDS_WT_TABLES ? in->table2 : v->wt1;
        v->wt_morph = in->morph; v->wt_menv = in->morph_env; v->wt_mdec = in->morph_decay;
        v->wt_sweep = in->sweep;
#else
        v->wave = W_SAW;
#endif
    }
    if (in->wave == MUS_MODAL) v->wave = W_MODAL;
    if (in->wave == MUS_STRING) v->wave = W_STRING;
    v->pw = in->pw;
    v->pwm = in->pwm;
    v->pwm_rate = in->pwm_rate;
    v->attack = in->attack; v->decay = dec; v->sustain = in->sustain; v->release = in->release;
    if (in->vel_attack > 0.0f) v->attack *= 1.0f + in->vel_attack * (1.0f - vel);   /* hiljainen: hitaampi */
    v->k_dec = exp_coef(dec, m->rate);
    v->k_rel = exp_coef(in->release, m->rate);
    v->vel = vel * in->volume;
    v->gate = 1;
    v->note = (uint8_t)note;
    v->ch = (uint8_t)ch;
    v->len = UINT32_MAX;
    frame_start(m, v, ch);
    v->transpose = (int8_t)in->transpose;
    v->fbase = note_hz(note + in->transpose);
    v->f0 = v->fbase;
    if (v->wave == W_MODAL) modal_on(m, v, in, vel, dec);
    if (v->wave == W_STRING) string_on(m, v, in, vel, dec);
    if (in->arp > 0.0f) { v->arp = 1; v->arp_note = (uint8_t)note; v->arp_rate = in->arp; }
    else if (in->glide > 0.0f && m->last_f[ch] > 0.0f) {   /* liuku edellisestä nuotista */
        v->glide = in->glide;
        v->gl_oct = log2f(m->last_f[ch] / v->fbase);
    }
    m->last_f[ch] = v->fbase;
    if (in->wave < MUS_MODAL) v->sub = in->sub;             /* kappaleet ja kielet: ei jatkuvaa siniä */
    if (in->drive > 0.0f) { v->drive = 1.0f + 9.0f * in->drive; v->dnorm = 1.0f / tanh_fast(v->drive); }
    v->ring = in->ring;
    v->ring_mix = in->ring_mix;
    v->trem = in->tremolo;
    v->trem_rate = in->tremolo_rate;
    if (in->sync >= 1.0f) {
        v->sync = v->sync_r = in->sync;
        v->sync_env = in->sync_env;
        v->sync_dec = in->sync_decay;
    }
    if ((in->fm_index > 0.0f || in->fm_env != 0.0f || in->fm_vel > 0.0f) && in->wave != MUS_NOISE && in->wave < MUS_MODAL) {
        v->fm = 1;                                           /* FM: 2 operaattoria (OPL2-tyyli) */
        v->fm_ratio = in->fm_ratio > 0.0f ? in->fm_ratio : 1.0f;
        v->fm_hz = in->fm_hz;                                /* kiinteä modulaattori: ei seuraa säveltä */
        v->fm_base = in->fm_index + in->fm_vel * vel;
        v->fm_envi = in->fm_env;
        v->fm_dec = in->fm_decay;
        v->fm_fb = 1.5f * in->fm_feedback;
        float lim = (.45f * (float)m->rate - v->fbase) / (v->fm_hz > 0.0f ? v->fm_hz : v->fm_ratio * v->fbase) - 1.0f;
        v->fm_imax = lim > 0.0f ? lim : 0.0f;
        fm_update(v, 0.0f);
    }
    if (in->vib_cents > 0.0f) {
        float rate = in->vib_rate, cents = in->vib_cents;
        if (in->vibrato_var > 0.0f) {                       /* elävä vibrato: joka nuotti vähän eri */
            rate *= 1.0f + .15f * in->vibrato_var * (2.0f * rnd(m) - 1.0f);
            cents *= 1.0f + .3f * in->vibrato_var * (2.0f * rnd(m) - 1.0f);
            v->lfo_ph = rnd(m);
        }
        v->lfo_rate = rate;
        v->lfo_depth = v->fbase * (powf(2.0f, cents / 1200.0f) - 1.0f);
        v->vib_delay = in->vibrato_delay;
        v->vib_tone = in->vibrato_tone;
    }
    v->fc_expr = in->filter_expr;
    if (in->mod_rate > 0.0f) {                               /* hidas LFO, vaihe nuoteittain */
        v->mod_rate = in->mod_rate;
        v->mod_shape = in->mod_shape;
        v->mod_morph = in->morph_lfo;
        v->mod_flt = in->filter_lfo;
        v->mod_ph = rnd(m);
        v->mod_k = 0;
        v->mod_a = 2.0f * rnd(m) - 1.0f;
        v->mod_b = 2.0f * rnd(m) - 1.0f;
        mod_update(m, v, 0.0f);
    }
    if (in->wave < MUS_MODAL) v->noise = in->noise;
    if (in->scoop > 0.0f && in->wave != MUS_NOISE) {         /* jousen isku */
        v->scoop_oct = -in->scoop / 1200.0f;
        v->scoop_t = in->scoop_time > 0.0f ? in->scoop_time : .05f;
    }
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
    if (in->detune > 0.0f && in->wave != MUS_NOISE && in->wave < MUS_MODAL) {
        v->det = powf(2.0f, in->detune / 2400.0f);
        v->ph2 = rnd(m);
    }
    if (in->drift > 0.0f && in->wave != MUS_NOISE) {
        v->dr_cents = in->drift;
        v->dr_rate = .6f + .8f * rnd(m);                     /* 0,6–1,4 Hz: hidas vaellus */
        v->dr_a = in->drift * (2.0f * rnd(m) - 1.0f);
        v->dr_b = in->drift * (2.0f * rnd(m) - 1.0f);
        drift_update(m, v, 0.0f);
    }
    float pan = in->pan + m->pan[ch];
    if (in->spread > 0.0f) pan += in->spread * (2.0f * rnd(m) - 1.0f);   /* ryhmä levittyy */
    set_pan(v, pan);
    MdsVoice proto = *v;
    if (in->unison > 1 && !v->arp) unison(m, v, in, pan, velocity);
    if (in->octave > 0.0f && proto.wave == W_STRING && !proto.arp) {   /* oktaavikieli: lyhyempi sointi */
        MdsVoice *w = alloc_voice(m);
        *w = proto;
        w->line = 0;
        w->f0 *= 2.0f; w->fbase *= 2.0f;
        w->lfo_depth *= 2.0f;
        w->vel *= in->octave;
        string_on(m, w, in, vel, .7f * dec);
    }
}

static void note_off(Mds *m, int ch, int note)
{
    if (m->arp_n[ch]) arp_off(m, ch, note);                 /* soitin on voinut vaihtua: lista ensin */
    for (int i = 0; i < MDS_VOICES; i++) {
        MdsVoice *v = &m->v[i];
        if (!v->active || v->perc || v->arp || !v->gate || v->ch != ch || v->note != note) continue;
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
    arp_prune(m, ch);
}

static void control(Mds *m, int ch, int cc, int val)
{
    switch (cc) {
    case 7:  m->vol[ch] = (float)val / 127.0f; break;
    case 11: m->expr[ch] = (float)val / 127.0f; break;
    case 10: m->pan[ch] = ((float)val - 64.0f) / 64.0f; break;
    case 91: m->rvcc[ch] = (float)val / 127.0f; break;
    case 64:
        if (val >= 64) m->pedal[ch] = 1;
        else pedal_up(m, ch);
        break;
    case 120:                                   /* all sound off: heti hiljaa */
        for (int i = 0; i < MDS_VOICES; i++)
            if (m->v[i].active && m->v[i].ch == ch) m->v[i].active = 0;
        m->arp_n[ch] = 0;
        break;
    case 121:                                   /* reset all controllers (myös pedaali) */
        m->vol[ch] = 100.0f / 127.0f; m->expr[ch] = 1; m->pan[ch] = 0; m->bend[ch] = 1;
        pedal_up(m, ch);
        break;
    case 123:                                   /* all notes off: kuin nuotti pois, pedaali pitää */
        for (int i = 0; i < MDS_VOICES; i++) {
            MdsVoice *v = &m->v[i];
            if (!v->active || v->perc || v->arp || !v->gate || v->ch != ch) continue;
            if (m->pedal[ch]) v->held = 1;
            else release(m, v);
        }
        for (int k = 0; k < m->arp_n[ch]; k++) m->arp_down[ch][k] = 0;   /* arpeggio: koskettimet ylös */
        if (!m->pedal[ch]) arp_prune(m, ch);    /* … pedaali pitää listan */
        break;
    default: break;
    }
}

/* ---- master-kaiku (Freeverb: Jezar, public domain) ----------------------------- */
#if MDS_REVERB
static const int RV_COMB[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
static const int RV_AP[4] = { 556, 441, 341, 225 };
#endif
#define RV_SPREAD 23                       /* oikean kanavan viiveet pidempiä: stereo */
#define RV_IN .015f                        /* tulon vahvistus (kammat summautuvat) */
#define RV_WET 3.0f

static void reverb_init(Mds *m, const MusicSong *song)
{
    MdsReverb *r = &m->rv;
    r->on = 0;
#if MDS_REVERB
    if (song->reverb <= 0.0f) return;
    int rate = m->rate < MDS_REVERB_MAX_RATE ? m->rate : MDS_REVERB_MAX_RATE;
    uint32_t o = 0;
    for (int i = 0; i < 24; i++) {
        int base = i < 16 ? RV_COMB[i & 7] : RV_AP[(i - 16) & 3];
        int spread = (i >= 8 && i < 16) || i >= 20 ? RV_SPREAD : 0;
        r->len[i] = (uint32_t)((float)(base + spread) * (float)rate / 44100.0f);
        r->off[i] = o;
        r->pos[i] = 0;
        o += r->len[i];
    }
    if (o > MDS_RV_SIZE) return;            /* ei voi tapahtua MDS_REVERB_MAX_RATE:lla */
    memset(r->buf, 0, sizeof r->buf);
    memset(r->filt, 0, sizeof r->filt);
    r->fb = song->room * .28f + .7f;
    r->damp = song->damping * .4f;
    r->wet = song->reverb * RV_WET;
    biquad_set(&r->hp, F_HIGH, 200.0f, .707f, m->rate);
    r->hp.z1 = r->hp.z2 = 0.0f;
    r->silent = 0;
    r->on = 1;
#else
    (void)song;
#endif
}

#if MDS_REVERB
static float rv_comb(MdsReverb *r, int k, float x)
{
    float *b = &r->buf[r->off[k] + r->pos[k]], y = *b;
    r->filt[k] = undenorm(y * (1.0f - r->damp) + r->filt[k] * r->damp);
    *b = x + r->filt[k] * r->fb;
    if (++r->pos[k] >= r->len[k]) r->pos[k] = 0;
    return y;
}

static float rv_allpass(MdsReverb *r, int k, float x)
{
    float *b = &r->buf[r->off[k] + r->pos[k]], y = *b;
    *b = undenorm(x + y * .5f);
    if (++r->pos[k] >= r->len[k]) r->pos[k] = 0;
    return y - x;
}
#endif

/* lähetys (stereo) -> kaiku, lisätään *l:ään ja *r:ään */
static void reverb_run(MdsReverb *r, float sl, float sr, float *l, float *rr)
{
#if MDS_REVERB
    float x = biquad_run(&r->hp, sl + sr) * RV_IN, ol = 0.0f, orr = 0.0f;
    for (int k = 0; k < 8; k++) ol += rv_comb(r, k, x);
    for (int k = 8; k < 16; k++) orr += rv_comb(r, k, x);
    for (int k = 16; k < 20; k++) ol = rv_allpass(r, k, ol);
    for (int k = 20; k < 24; k++) orr = rv_allpass(r, k, orr);
    ol *= r->wet; orr *= r->wet;
    if (fabsf(ol) + fabsf(orr) < 1e-6f && fabsf(x) < 1e-9f) r->silent++;
    else r->silent = 0;
    *l += ol; *rr += orr;
#else
    (void)r; (void)sl; (void)sr; (void)l; (void)rr;
#endif
}

/* ---- soitin ------------------------------------------------------------------ */
void mds_init(Mds *m, int rate, uint32_t seed)
{
    memset(m, 0, sizeof *m);
    m->rate = rate < 8000 ? 8000 : rate;
    m->inv_rate = 1.0f / (float)m->rate;
#if MDS_FAST_MATH
    lut_init();
#endif
#if MDS_WAVETABLE
    wt_build(m->rate);
#endif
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
        m->last_f[c] = 0.0f;
        m->arp_n[c] = 0;
        m->inst[c] = &song->inst[c];
        m->rvcc[c] = 1.0f;
    }
    reverb_init(m, song);
    m->frame_len = song->frame_rate > 0.0f ? (float)m->rate / song->frame_rate : 0.0f;
    m->frame_acc = 0.0f;
    memset(m->shelf, 0, sizeof m->shelf);
    if (song->bass != 0.0f) {
        lowshelf_set(&m->shelf[0], 100.0f, song->bass, m->rate);
        m->shelf[1] = m->shelf[0];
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
        case MEV_OFF:  if (m->inst[ch]->wave != MUS_DRUMS) note_off(m, ch, e->a); break;
        case MEV_PROGRAM: if (e->a < song->nprog) m->inst[ch] = &song->prog[e->a]; break;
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
    if (m->ev >= song->count && mds_voices(m) == 0 && (!m->rv.on || m->rv.silent > (uint32_t)m->rate / 10))
        m->song = 0;                            /* tapahtumat ohi, äänet ja kaiku hiljaa */
}

void mds_sample(Mds *m, float *l, float *r)
{
    if (!m->song) return;
    tick(m);
    if (!m->song) return;
    float ml = 0, mr = 0, sl = 0, sr = 0;       /* kuiva miksaus ja kaikulähetys */
    int edge = 0;                               /* ruututila: soittorutiinin "keskeytys" */
    if (m->frame_len > 0.0f && (m->frame_acc += 1.0f) >= m->frame_len) {
        m->frame_acc -= m->frame_len;
        edge = 1;
    }
    for (int k = 0; k < MDS_VOICES; k++) {
        MdsVoice *v = &m->v[k];
        if (!v->active) continue;
        if (edge && v->framed) {
            v->frames++;
            v->tq = (float)v->frames / m->song->frame_rate;
            v->fedge = 1;
        }
        if (!v->perc) {
            if (v->arp && v->gate && m->arp_n[v->ch]) {       /* arpeggio: vuorossa oleva nuotti */
                int slot;
                if (v->framed) {                                /* askel: kokonainen määrä ruutuja */
                    long step = lrintf(m->song->frame_rate / v->arp_rate);
                    slot = (int)((v->frames / (uint32_t)(step < 1 ? 1 : step)) % m->arp_n[v->ch]);
                } else {
                    slot = (int)((float)v->n * m->inv_rate * v->arp_rate) % m->arp_n[v->ch];
                }
                int nt = m->arp_note[v->ch][slot];
                if (nt != v->arp_note) { v->arp_note = (uint8_t)nt; v->fbase = note_hz(nt + v->transpose); }
            }
            v->f0 = v->fbase * m->bend[v->ch];
            if (v->glide > 0.0f) {
                float tg = v->framed ? v->tq : (float)v->n * m->inv_rate;
                if (tg < v->glide) v->f0 *= exp2_fast(v->gl_oct * (1.0f - tg / v->glide));
                else v->glide = 0.0f;
            }
            float t = (float)v->n * m->inv_rate;
            if (v->gate && v->sustain <= 0.0f && t >= v->attack + v->decay) { v->active = 0; continue; }
            if (!v->gate && (float)(v->n - v->rel_n) >= v->release * (float)m->rate) { v->active = 0; continue; }
        }
        float x = voice_sample(m, v) * m->vol[v->ch] * m->expr[v->ch];
        ml += x * v->gl;
        mr += x * v->gr;
        if (m->rv.on) {
            float send = x * m->inst[v->ch]->reverb * m->rvcc[v->ch];
            sl += send * v->gl;
            sr += send * v->gr;
        }
        if (++v->n >= v->len) v->active = 0;
    }
    if (m->rv.on) reverb_run(&m->rv, sl, sr, &ml, &mr);
    if (m->song->bass != 0.0f) {
        ml = biquad_run(&m->shelf[0], ml);
        mr = biquad_run(&m->shelf[1], mr);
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
