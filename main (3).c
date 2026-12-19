#include <3ds.h>
#include <citro2d.h>
#pragma GCC optimize ("O3", "fast-math")
// shiro synth engine: portable C, no 3DS dependencies (can be tested on a PC).
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RATE 32728.0f
#define NT 4
#define NSTEP 32
#define NV 3
#define CTL 32
#define PI_F 3.14159265f
#define IMIN(a,b) ((a)<(b)?(a):(b))
#define CLAMP(x,a,b) ((x)<(a)?(a):(x)>(b)?(b):(x))
typedef uint16_t u16_;

/* ---------- parameters ---------- */
enum { P_VOL, P_PAN, P_CUT, P_RES, P_FEV, P_DRV, P_CRH, P_LFR, P_LFF, P_LFP, P_LFA, P_TRM, P_RNG, P_RGF, P_ATK, P_LEN, P_REL, P_DET, P_SUB, P_NZM, P_GLD, P_TPS, P_PIT, P_CHA, P_PRB, P_SE, P_SR, NP };
enum { G_MV, G_ECHO, G_ET, G_EFB, G_ETO, G_SP, G_RT, G_RDP, G_CHM, G_CHD, G_CHR, G_EQL, G_EQH, G_MDR, G_CMP, G_MF, G_SWG, G_HUM, NG };
typedef struct { const char *n; float mn, mx, df; int ex; char sc; } PSpec;
static const PSpec PS[NP] = {
 {"VOLUME",0,1,.6f,0,'a'},{"PAN",-1,1,0,0,'a'},{"CUTOFF",60,16000,16000,1,'a'},{"RESONANCE",.2f,18,.7f,1,'a'},{"FILTER ENV",0,1,0,0,'a'},
 {"DRIVE",0,1,0,0,'a'},{"CRUSH",0,1,0,0,'a'},{"LFO RATE",.05f,20,3,1,'a'},{"WOBBLE",0,1,0,0,'a'},{"VIBRATO",0,1,0,0,'m'},{"AUTOPAN",0,1,0,0,'a'},
 {"TREMOLO",0,1,0,0,'a'},{"RING",0,1,0,0,'a'},{"RING HZ",20,2000,220,1,'a'},{"ATTACK",.003f,6,.01f,1,'m'},{"LENGTH",.25f,16,1,1,'a'},
 {"DECAY",.03f,10,.12f,1,'m'},{"DETUNE",0,40,0,0,'m'},{"SUB",0,1,0,0,'m'},{"NOISE MIX",0,1,0,0,'m'},{"GLIDE",0,1,0,0,'m'},{"TRANSPOSE",-24,24,0,0,'m'},
 {"PITCH",.25f,4,1,1,'n'},{"CHAOS",0,1,.2f,0,'n'},{"CHANCE",0,1,1,0,'a'},{"ECHO SEND",0,1,1,0,'a'},{"REVERB SEND",0,1,1,0,'a'}};
static const PSpec GSp[NG] = {
 {"MASTER",0,1,.8f,0,0},{"ECHO MIX",0,.8f,.25f,0,0},{"ECHO TIME",.125f,2,.75f,1,0},{"FEEDBACK",0,.92f,.4f,0,0},{"ECHO TONE",400,12000,6000,1,0},
 {"REVERB MIX",0,1,.3f,0,0},{"REVERB SIZE",.5f,10,3,1,0},{"REVERB TONE",500,16000,9000,1,0},{"CHORUS MIX",0,1,0,0,0},{"CHORUS DEPTH",0,1,.4f,0,0},
 {"CHORUS RATE",.1f,6,.8f,1,0},{"EQ LOW dB",-12,12,0,0,0},{"EQ HIGH dB",-12,12,0,0,0},{"SATURATE",0,1,0,0,0},{"COMPRESS",0,1,.5f,0,0},
 {"MASTER FILTER",200,18000,18000,1,0},{"SWING",0,.6f,0,0,0},{"HUMANIZE",0,1,0,0,0}};
static const char *PK[NP] = {"vol","pan","cut","res","fev","drv","crh","lfr","lff","lfp","lfa","trm","rng","rgf","atk","len","rel","det","sub","nzm","gld","tps","pit","cha","prb","se","sr"};
static const char *GK[NG] = {"mv","echo","et","efb","eto","sp","rt","rdp","chm","chd","chr","eql","eqh","mdr","cmp","mf","swg","hum"};

enum { I_P12, I_P25, I_P50, I_TRI, I_SINE, I_SAW, I_PAD, I_BELL, I_ORG, I_FM, NI };
static const char *INAME[NI] = {"PULSE 12","PULSE 25","PULSE 50","TRIANGLE","SINE","SAW","PAD","BELL","ORGAN","FM"};
static const char *FTN[4] = {"LOWPASS","HIGHPASS","BANDPASS","NOTCH"};
static const char *LSN[4] = {"SINE","TRIANGLE","SQUARE","SAW"};
static const char *TN[NT] = {"LEAD","HARM","BASS","NOISE"};
static const int ROWS[NT] = {12, 10, 8, 11};
static const int BASE[NT] = {60, 48, 36, 0};
static const char *NRL = "KSHGWXDMCVR";
#define NSC 10
static const char *SN[NSC] = {"Major","Minor","Pentatonic","Dorian","Lydian","Phrygian","Harm. minor","Blues","Whole tone","Chromatic"};
static const int SL[NSC] = {7,7,5,7,7,7,7,6,6,12};
static const int SI[NSC][12] = {{0,2,4,5,7,9,11},{0,2,3,5,7,8,10},{0,3,5,7,10},{0,2,3,5,7,9,10},{0,2,4,6,7,9,11},{0,1,3,5,7,8,10},{0,2,3,5,7,8,11},{0,3,5,6,7,10},{0,2,4,6,8,10},{0,1,2,3,4,5,6,7,8,9,10,11}};
static const char *KN[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static const char *PRN[3] = {"MELODY", "AMBIENT", "NOISE"};

typedef struct { float p[NP]; u16_ cell[2][NSTEP]; int inst, ft, lfs, mute, solo; } Track;
typedef struct { int magic; float bpm; int key, scale, preset, len, bank, autob, lite; float g[NG]; Track tr[NT]; } Song;
static Song S;
volatile int synthQ = 0;   /* 0 full, 1 no chorus + light reverb, 2 lite, 3 emergency */
#define CELL(t,s) S.tr[t].cell[S.bank][s]

/* ---------- utilities ---------- */
static uint32_t rs_ = 2463534242u;
static inline uint32_t rnd32(void) { rs_ ^= rs_ << 13; rs_ ^= rs_ >> 17; rs_ ^= rs_ << 5; return rs_; }
static inline float rndf(void) { return (rnd32() >> 8) * (2.0f / 16777216.0f) - 1.0f; }
static inline float rnd01(void) { return (rnd32() >> 8) * (1.0f / 16777216.0f); }
static inline int rn(int n) { return (int)(rnd32() % (uint32_t)n); }
static float ST[513];
static inline float fsin(float ph) { float x = ph * 512.f; int i = (int)x; float f = x - i; return ST[i & 511] * (1 - f) + ST[(i & 511) + 1] * f; }
static inline float tri(float p) { return p < .5f ? p * 4 - 1 : 3 - p * 4; }
static inline float ftanh(float x) { if (x > 3) return 1; if (x < -3) return -1; float x2 = x * x; return x * (27 + x2) / (27 + 9 * x2); }
static inline float hz(int m) { return 440.f * exp2f((m - 69) / 12.f); }
static int midiOf(int t, int r) { int L = SL[S.scale]; return BASE[t] + S.key + (int)lroundf(S.tr[t].p[P_TPS]) + 12 * (r / L) + SI[S.scale][r % L]; }
static inline float sdur(void) { return 15.0f / S.bpm; }
static inline int muted(int t) { int any = 0; for (int i = 0; i < NT; i++) any |= S.tr[i].solo; return S.tr[t].mute || (any && !S.tr[t].solo); }
static void svfc(float fc, float q, float *a1, float *a2, float *a3, float *k) {
 fc = CLAMP(fc, 20.f, .45f * RATE); float g = tanf(PI_F * fc / RATE); *k = 1.f / q; *a1 = 1.f / (1 + g * (g + *k)); *a2 = g * *a1; *a3 = g * *a2;
}

/* ---------- voices ---------- */
typedef struct { float f, ft, gr, env, atkinc, relinc, bdec, benv, idx, idxd, ph[3], dr[3], sph, mph, bph, nlp, amp, sub, nzm; int stage, hold, ins, vs; } Voice;
typedef struct { float env, dec, uinc, ph, lp, fq, tgt, fdc, a, a1, a2, a3, k, ic1, ic2, pit, D, tt, fq0, mp[6]; int up, cnt, ck, win, thr; } Drum;
typedef struct { float ic1, ic2, a1, a2, a3, k, lph, rph, fe, fed, tg, pl, pr, vib, pg, kk, ikk, lv, rng, rgf; int fbyp, shp, ftype, rngOn; } TS;
static Voice vo[3][NV]; static int rr[3]; static float lastf[3];
static Drum dm[11]; static TS ts[NT];
static const float DBT[11] = {.25f,.14f,.045f,.11f,.7f,.6f,3.f,.18f,.25f,.9f,3.2f};
static const float DAT[11] = {0,0,0,0,.25f,0,.5f,0,0,0,.4f};
static const float MFQ[6] = {263,400,421,474,587,845};

static void noteOn(int t, int r) {
 Track *T = &S.tr[t]; float *p = T->p; int nvE = synthQ >= 3 ? 1 : synthQ >= 2 ? 2 : NV; Voice *v = &vo[t][rr[t] % nvE]; rr[t] = (rr[t] + 1) % nvE;
 float f = hz(midiOf(t, r)), hold = fmaxf(sdur() * p[P_LEN], .04f), atk = fmaxf(.004f, p[P_ATK]);
 int ins = T->inst; memset(v, 0, sizeof *v);
 v->ins = ins; v->vs = (ins == I_PAD || p[P_DET] > .5f) ? (synthQ >= 3 ? 1 : 3) : 1;
 float dc = p[P_DET] > .5f ? p[P_DET] : 12.f;
 for (int k = 0; k < 3; k++) v->dr[k] = v->vs > 1 ? exp2f((k - 1) * dc / 1200.f) : 1.f;
 v->amp = .32f / sqrtf((float)v->vs); v->sub = synthQ >= 3 ? 0.f : p[P_SUB]; v->nzm = synthQ >= 2 ? 0.f : p[P_NZM];
 float prev = lastf[t] > 0 ? lastf[t] : f, gl = p[P_GLD] * p[P_GLD] * 1.2f; lastf[t] = f;
 v->ft = f; v->f = gl > .005f ? prev : f; v->gr = gl > .005f ? powf(f / prev, 1.f / (gl * RATE)) : 1.f;
 v->atkinc = 1.f / (atk * RATE); v->hold = (int)(fmaxf(hold, atk) * RATE); v->relinc = 1.f / (fmaxf(p[P_REL], .03f) * RATE);
 v->bdec = expf(-6.9f / ((hold + p[P_REL] + 1.2f) * RATE)); v->benv = .3f; 
 v->idx = 1.5f; v->idxd = expf(-2.7f / (fminf(hold + p[P_REL] + .2f, 1.5f) * RATE));
 v->stage = 1; v->env = 0;
 if (p[P_FEV] > .01f) { ts[t].fe = 1; ts[t].fed = expf(-4.6f * CTL / (fmaxf(.08f, hold * .6f + p[P_REL] * .3f) * RATE)); }
}

static inline float vsample(Voice *v, float vib) {
 if (v->gr != 1.f) { v->f *= v->gr; if ((v->gr > 1 && v->f >= v->ft) || (v->gr < 1 && v->f <= v->ft)) { v->f = v->ft; v->gr = 1; } }
 switch (v->stage) {
  case 1: v->env += v->atkinc; if (v->env >= 1) { v->env = 1; v->stage = v->ins == I_BELL ? 4 : 2; } break;
  case 3: v->env -= v->relinc; if (v->env <= 0) { v->stage = 0; return 0; } break;
  case 4: v->env *= v->bdec; if (v->env < .001f) { v->stage = 0; return 0; } break;
 }
 if (v->stage < 3 && v->ins != I_BELL && --v->hold <= 0) v->stage = 3;
 float inc = v->f * vib / RATE, o = 0;
 for (int k = 0; k < v->vs; k++) {
  float *ph = &v->ph[k]; *ph += inc * v->dr[k]; *ph -= (int)*ph; float x = *ph;
  switch (v->ins) {
   case I_P12: o += x < .125f ? 1 : -1; break;
   case I_P25: o += x < .25f ? 1 : -1; break;
   case I_P50: o += x < .5f ? 1 : -1; break;
   case I_TRI: o += tri(x); break;
   case I_SINE: case I_BELL: o += fsin(x); break;
   case I_SAW: case I_PAD: o += x * 2 - 1; break;
   case I_ORG: { float s = fsin(x) + .5f * fsin(x * 2 - (int)(x * 2)) + .35f * fsin(x * 3 - (int)(x * 3)) + .25f * fsin(x * 4 - (int)(x * 4)) + .15f * fsin(x * 6 - (int)(x * 6)) + .1f * fsin(x * 8 - (int)(x * 8)); o += s * .55f; } break;
   default: { float m = fsin(v->mph) * v->idx * .159155f; float q = x + m; q -= floorf(q); o += fsin(q); } break;
  }
 }
 if (v->ins == I_BELL) { v->bph += inc * 3.5f; v->bph -= (int)v->bph; o += fsin(v->bph) * v->benv; v->benv *= .9995f; }
 if (v->ins == I_FM) { v->mph += inc * 2; v->mph -= (int)v->mph; v->idx *= v->idxd; }
 if (v->sub > .01f) { v->sph += inc * .5f; v->sph -= (int)v->sph; o += fsin(v->sph) * v->sub * 1.2f; }
 if (v->nzm > .01f) { float a = fminf(1.f, 2 * PI_F * fminf(v->f * 2, 12000.f) / RATE); v->nlp += a * (rndf() - v->nlp); o += v->nlp * v->nzm * 3.f; }
 return o * v->env * v->amp;
}

static void svfd(Drum *d, float fc, float q) { svfc(fc, q, &d->a1, &d->a2, &d->a3, &d->k); }
static void drumOn(int r) {
 if (synthQ >= 3 && r >= 7 && r <= 9) return;
 float *p = S.tr[3].p, D = p[P_LEN], pit = p[P_PIT], ch = p[P_CHA]; Drum *d = &dm[r];
 #define JIT(x) ((x) * (1 + rndf() * .8f * ch))
 memset(d, 0, sizeof *d); d->pit = pit; d->D = D; d->up = DAT[r] > 0; d->env = d->up ? .001f : 1.f;
 float T = DBT[r] * D, a = DAT[r], dd = T - a; if (dd < .05f) dd = .05f;
 d->uinc = a > 0 ? 1.f / (a * RATE) : 0; d->dec = expf(-6.9f / (dd * RATE));
 switch (r) {
  case 0: d->fq = JIT(160 * pit); d->tgt = 40 * pit; d->fdc = expf(-5.f / (.13f * D * RATE)); break;
  case 1: d->a = fminf(.95f, 2 * PI_F * 1500 * pit / RATE); break;
  case 3: svfd(d, JIT((400 + (float)(rnd32() % 5000)) * pit), 10); break;
  case 4: d->a = .04f; break;
  case 6: svfd(d, JIT(350 * pit), 2); break;
  case 8: d->win = (int)(.25f * D * RATE); d->thr = (int)(10.f / (.25f * D * RATE) * 262144.f); d->dec = 1.f; break;
  case 9: d->fq0 = JIT(7000.f); d->tgt = 300 * pit; svfd(d, d->fq0, 25); break;
 }
 if (p[P_FEV] > .01f) { ts[3].fe = 1; ts[3].fed = expf(-4.6f * CTL / ((.15f * D + .05f) * RATE)); }
}
static inline float dsample(int r, Drum *d, float n) {
 float o = 0;
 switch (r) {
  case 0: d->fq = d->tgt + (d->fq - d->tgt) * d->fdc; d->ph += d->fq / RATE; d->ph -= (int)d->ph; o = fsin(d->ph) * 1.0f; break;
  case 1: d->lp += d->a * (n - d->lp); o = (n - d->lp) * .9f; break;
  case 2: o = (n - d->lp) * .75f; d->lp = n; break;
  case 3: case 6: case 9: { float v3 = n - d->ic2, v1 = d->a1 * d->ic1 + d->a2 * v3, v2 = d->ic2 + d->a2 * d->ic1 + d->a3 * v3; d->ic1 = 2 * v1 - d->ic1; d->ic2 = 2 * v2 - d->ic2; o = v1 * d->k * (r == 3 ? 6.f : r == 6 ? 2.f : 8.f); } break;
  case 4: d->lp += d->a * (n - d->lp); o = d->lp * 2.2f; break;
  case 5: o = n * 1.0f; break;
  case 7: { float s = 0; for (int k = 0; k < 6; k++) { d->mp[k] += MFQ[k] * d->pit / RATE; d->mp[k] -= (int)d->mp[k]; s += d->mp[k] < .5f ? 1.f : -1.f; } d->lp += .5f * (s - d->lp); o = (s - d->lp) * .4f; } break;
  case 8: if (d->cnt < d->win && (int)(rnd32() & 0x3FFFF) < d->thr) d->ck = 4; if (d->ck > 0) { d->ck--; o = rndf() * 1.3f; } if (++d->cnt >= d->win) d->env = 0; break;
  default: d->lp += .0225f * (n - d->lp); o = d->lp * 5.f; break;
 }
 return o;
}

/* ---------- master state ---------- */
static float dly[65536]; static int dwp; static float elp;
static float chb[2048]; static int cwp; static float cph;
#define NC 8
static const int CLN[NC] = {828,882,948,1006,851,905,971,1029};
static const int ALN[4] = {413,327,430,350};
static float cbf[NC][1100], cfl[NC]; static int cix[NC]; static float abf[4][450]; static int aix[4];
static float rev_d; static float rev_g[NC];
static inline float combStep(int k, float in) { float y = cbf[k][cix[k]]; cfl[k] = y * (1 - rev_d) + cfl[k] * rev_d; cbf[k][cix[k]] = in + cfl[k] * rev_g[k]; if (++cix[k] >= CLN[k]) cix[k] = 0; return y; }
typedef struct { float b0, b1, b2, a1, a2; } BQ; typedef struct { float z1, z2; } BZ;
static BQ bql, bqh; static BZ bzl[2], bzh[2]; static int eqOn;
static float mf1[2], mf2[2], ma1, ma2, ma3, mk_; static int mfOn;
static float cenv, cgain = 1.f, ctarget = 1.f, cmk = 1.f; static int cmpOn;
static float satk = 1, sati = 1; static int satOn;
static float ea, efbk;
static float ad = 1e-15f;

/* ---------- sequencer ---------- */
int playing = 0, step = 0, cnt = 0, curStep = -1; static int pendS[8], pendC[8];
float scopeBuf[512];

static void trigStep(int s) {
 for (int t = 0; t < NT; t++) {
  u16_ c = CELL(t, s); if (!c || muted(t)) continue;
  if (rnd01() > S.tr[t].p[P_PRB]) continue;
  if (t < 3) { int r = 0; while (!((c >> r) & 1)) r++; noteOn(t, r); }
  else for (int r = 0; r < 11; r++) if ((c >> r) & 1) drumOn(r);
 }
}
/* requests from the UI thread are queued and executed by the audio thread */
static volatile int aqw, aqr; static volatile int aq[16];
static void synthAudition(int t, int r) { int w = aqw; if (w - aqr >= 16) return; aq[w & 15] = t * 16 + r; __sync_synchronize(); aqw = w + 1; }
static inline int badf(float f) { uint32_t u; memcpy(&u, &f, 4); return (u & 0x7F800000) == 0x7F800000; }

static void bqshelf(BQ *q, int hi, float fc, float db) {
 float A = powf(10.f, db / 40.f), w = 2 * PI_F * fc / RATE, c = cosf(w), s = sinf(w), al = s * .70710678f, sa = 2 * sqrtf(A) * al, a0;
 if (!hi) { q->b0 = A * ((A + 1) - (A - 1) * c + sa); q->b1 = 2 * A * ((A - 1) - (A + 1) * c); q->b2 = A * ((A + 1) - (A - 1) * c - sa); a0 = (A + 1) + (A - 1) * c + sa; q->a1 = -2 * ((A - 1) + (A + 1) * c); q->a2 = (A + 1) + (A - 1) * c - sa; }
 else { q->b0 = A * ((A + 1) + (A - 1) * c + sa); q->b1 = -2 * A * ((A - 1) + (A + 1) * c); q->b2 = A * ((A + 1) + (A - 1) * c - sa); a0 = (A + 1) - (A - 1) * c + sa; q->a1 = 2 * ((A - 1) - (A + 1) * c); q->a2 = (A + 1) - (A - 1) * c - sa; }
 q->b0 /= a0; q->b1 /= a0; q->b2 /= a0; q->a1 /= a0; q->a2 /= a0;
}
static inline float bqrun(const BQ *q, BZ *z, float x) { float y = q->b0 * x + z->z1; z->z1 = q->b1 * x - q->a1 * y + z->z2; z->z2 = q->b2 * x - q->a2 * y; return y; }

static float lfoV(int shape, float ph) { switch (shape) { case 1: return tri(ph) ; case 2: return ph < .5f ? 1.f : -1.f; case 3: return ph * 2 - 1; default: return fsin(ph); } }

static Track pcache[NT]; static int psig[NT] = {-1, -1, -1, -1}, idleC[NT];
static void trackTick(int t) {
 Track *T = &S.tr[t]; float *p = T->p; TS *s = &ts[t];
 int mod = p[P_LFF] > .001f || p[P_LFP] > .001f || p[P_LFA] > .001f || p[P_TRM] > .001f || s->fe > 0, any = 0;
 for (int i = 0; i < NT; i++) any |= S.tr[i].solo;
 int sig = T->mute | (T->solo << 1) | (any << 2) | (T->ft << 3) | (T->lfs << 5);
 if (!mod && sig == psig[t] && !memcmp(p, pcache[t].p, sizeof T->p)) return;   /* nothing changed: skip the expensive math */
 psig[t] = sig; memcpy(pcache[t].p, p, sizeof T->p);
 s->lph += p[P_LFR] * CTL / RATE; s->lph -= (int)s->lph;
 float l = lfoV(T->lfs, s->lph);
 float cut = p[P_CUT] * (1 + p[P_FEV] * 10 * s->fe); s->fe *= s->fed; if (s->fe < .001f) s->fe = 0;
 cut += p[P_LFF] * p[P_CUT] * .8f * l;
 s->ftype = T->ft; s->fbyp = (T->ft == 0 && p[P_CUT] >= 15900 && p[P_LFF] < .01f && p[P_FEV] < .01f);
 if (!s->fbyp) svfc(cut, p[P_RES], &s->a1, &s->a2, &s->a3, &s->k);
 s->vib = p[P_LFP] > .001f ? exp2f(p[P_LFP] * l * 100.f / 1200.f) : 1.f;
 s->tg = muted(t) ? 0 : p[P_VOL] * (1 - p[P_TRM] * .5f + p[P_TRM] * .5f * l);
 float pan = CLAMP(p[P_PAN] + p[P_LFA] * l, -1.f, 1.f), ang = (pan + 1) * .7853982f; s->pl = cosf(ang); s->pr = sinf(ang);
 s->pg = 1 + p[P_DRV] * 5; s->shp = p[P_DRV] > .01f || p[P_CRH] > .02f; s->kk = 1 + p[P_DRV] * 60; s->ikk = 1.f / ftanh(s->kk);
 s->lv = p[P_CRH] > .02f ? exp2f(15 - p[P_CRH] * 14) : 0; s->rng = p[P_RNG]; s->rngOn = p[P_RNG] > .001f; s->rgf = p[P_RGF];
}

static float gcache[NG]; static int gvalid;
static void masterTick(void) {
 float *g = S.g;
 if (!gvalid || memcmp(g, gcache, sizeof gcache)) {
  memcpy(gcache, g, sizeof gcache); gvalid = 1;
  ea = 1 - expf(-2 * PI_F * g[G_ETO] / RATE); efbk = g[G_EFB];
  rev_d = expf(-2 * PI_F * g[G_RDP] / RATE);
  for (int k = 0; k < NC; k++) rev_g[k] = powf(10.f, -3.f * CLN[k] / (fmaxf(g[G_RT], .3f) * RATE));
  eqOn = fabsf(g[G_EQL]) > .05f || fabsf(g[G_EQH]) > .05f;
  if (eqOn) { bqshelf(&bql, 0, 200, g[G_EQL]); bqshelf(&bqh, 1, 4000, g[G_EQH]); }
  mfOn = g[G_MF] < 17000.f; if (mfOn) svfc(g[G_MF], .7071f, &ma1, &ma2, &ma3, &mk_);
  satOn = g[G_MDR] > .01f; satk = 1 + g[G_MDR] * 60; sati = 1.f / ftanh(satk);
  cmpOn = g[G_CMP] > .02f; cmk = 1 + g[G_CMP] * .9f;
 }
 if (cmpOn) { float thr = -48.f * g[G_CMP], db = 20.f * log10f(cenv + 1e-9f); ctarget = db > thr ? powf(10.f, (thr - db) * .875f / 20.f) : 1.f; }
 else ctarget = 1.f;
 cgain += (ctarget - cgain) * .3f;
}

/* wipe all running DSP state (used on load and if a bad number ever appears) */
static void dspReset(void) {
 memset(vo, 0, sizeof vo); memset(dm, 0, sizeof dm); memset(ts, 0, sizeof ts); memset(dly, 0, sizeof dly); memset(chb, 0, sizeof chb);
 memset(cbf, 0, sizeof cbf); memset(cfl, 0, sizeof cfl); memset(abf, 0, sizeof abf); memset(bzl, 0, sizeof bzl); memset(bzh, 0, sizeof bzh);
 memset(mf1, 0, sizeof mf1); memset(mf2, 0, sizeof mf2); memset(pendC, 0, sizeof pendC); memset(lastf, 0, sizeof lastf);
 elp = 0; cenv = 0; cgain = 1.f; ctarget = 1.f; gvalid = 0; for (int t = 0; t < NT; t++) { psig[t] = -1; idleC[t] = 0; }
}
/* persistent NaN/inf in any filter, voice or delay state: output clamping can hide it, so test the state itself */
static int stateBad(void) {
 float c[] = {elp, cenv, cgain, mf1[0], mf1[1], mf2[0], mf2[1], bzl[0].z1, bzl[0].z2, bzl[1].z1, bzl[1].z2, bzh[0].z1, bzh[0].z2, bzh[1].z1, bzh[1].z2, cph, dly[dwp], chb[cwp]};
 for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) if (badf(c[i])) return 1;
 for (int k = 0; k < NC; k++) if (badf(cfl[k]) || badf(cbf[k][cix[k]])) return 1;
 for (int t = 0; t < NT; t++) if (badf(ts[t].ic1) || badf(ts[t].ic2) || badf(ts[t].rph) || badf(ts[t].lph)) return 1;
 for (int t = 0; t < 3; t++) for (int k = 0; k < NV; k++) { Voice *v = &vo[t][k]; if (badf(v->env) || badf(v->f) || badf(v->ph[0]) || badf(v->ph[1]) || badf(v->ph[2]) || badf(v->nlp)) return 1; }
 for (int k = 0; k < 11; k++) { Drum *d = &dm[k]; if (badf(d->env) || badf(d->lp) || badf(d->ic1) || badf(d->ic2) || badf(d->ph) || badf(d->fq)) return 1; }
 return 0;
}
static Song pendSong; static volatile int pendLoad;
static void synthLoad(const Song *s) { pendSong = *s; __sync_synchronize(); pendLoad = 1; }
static void synthApplyPending(void) { if (pendLoad) { S = pendSong; dspReset(); pendLoad = 0; } }
static void sanitizeSong(Song *s) {
 if (badf(s->bpm) || s->bpm < 30 || s->bpm > 240) s->bpm = 112;
 if (s->key < 0 || s->key > 11) s->key = 9;
 if (s->scale < 0 || s->scale >= NSC) s->scale = 1;
 if (s->preset < 0 || s->preset > 2) s->preset = 0;
 if (s->len < 8 || s->len > 32) s->len = 32;
 s->bank &= 1; s->autob = !!s->autob; s->lite = !!s->lite;
 for (int i = 0; i < NG; i++) { float v = s->g[i]; if (badf(v)) v = GSp[i].df; s->g[i] = CLAMP(v, GSp[i].mn, GSp[i].mx); }
 for (int t = 0; t < NT; t++) {
  Track *k = &s->tr[t];
  for (int i = 0; i < NP; i++) { float v = k->p[i]; if (badf(v)) v = PS[i].df; k->p[i] = CLAMP(v, PS[i].mn, PS[i].mx); }
  if (k->inst < 0 || k->inst >= NI) k->inst = 0;
  k->ft &= 3; k->lfs &= 3; k->mute = !!k->mute; k->solo = !!k->solo;
  for (int b = 0; b < 2; b++) for (int i = 0; i < NSTEP; i++) k->cell[b][i] &= (u16_)((1 << ROWS[t]) - 1);
 }
}

void synthRender(int16_t *out, int frames) {
 synthApplyPending();
 while (aqr != aqw) { int a = aq[aqr & 15]; aqr = aqr + 1; if ((a >> 4) < 3) noteOn(a >> 4, a & 15); else drumOn(a & 15); }
 int q = synthQ, bad = 0; if (S.lite && q < 2) q = 2;
 float *g = S.g; int sl = (int)(RATE * sdur()), ed = (int)(RATE * 60.f / S.bpm * g[G_ET]); if (ed > 65535) ed = 65535; if (ed < 1) ed = 1;
 for (int b = 0; b < frames; b += CTL) {
  if (playing) {
   cnt -= CTL;
   while (cnt <= 0) {
    int s = step; curStep = s; step = (step + 1) % S.len; cnt += sl;
    int off = ((s & 1) ? (int)(g[G_SWG] * sl) : 0) + (int)(g[G_HUM] * .05f * RATE * rnd01());
    if (off < CTL) trigStep(s); else for (int k = 0; k < 8; k++) if (!pendC[k]) { pendS[k] = s; pendC[k] = off; break; }
    if (step == 0 && S.autob) S.bank ^= 1;
   }
  }
  for (int k = 0; k < 8; k++) if (pendC[k]) { pendC[k] -= CTL; if (pendC[k] <= 0) { pendC[k] = 0; trigStep(pendS[k]); } }
  for (int t = 0; t < NT; t++) trackTick(t);
  masterTick();
  for (int k = 0; k < 11; k++) { Drum *d = &dm[k]; if (d->env > .001f || d->up) {
    if (k == 4) { d->tt += CTL / RATE; float pr = fminf(1.f, d->tt / (.7f * d->D)); d->a = fminf(.9f, 2 * PI_F * 300 * d->pit * powf(5000.f / 300.f, pr) / RATE); }
    if (k == 9) { d->tt += CTL / RATE; float pr = fminf(1.f, d->tt / (.9f * d->D)); svfd(d, d->fq0 * powf(d->tgt / d->fq0, pr), 25); }
   } }
  for (int i = 0; i < CTL; i++) {
   ad = -ad; float dL = 0, dR = 0, eIn = 0, rIn = 0;
   for (int t = 0; t < 4; t++) {
    TS *s = &ts[t]; float x = ad; int act = 0;
    if (t < 3) { for (int k = 0; k < NV; k++) if (vo[t][k].stage) { act = 1; x += vsample(&vo[t][k], s->vib); } }
    else {
     float n = 0; int nz = 0;
     for (int k = 0; k < 11; k++) { Drum *d = &dm[k]; if (d->env > .001f || d->up) { if (!nz) { n = rndf(); nz = 1; } act = 1; if (d->up) { d->env += d->uinc; if (d->env >= 1) { d->env = 1; d->up = 0; } } else d->env *= d->dec; x += dsample(k, d, n) * d->env; } }
    }
    if (act) idleC[t] = 0; else { if (idleC[t] > 8192) continue; idleC[t]++; }   /* silent track: skip the whole chain */
    x *= s->pg;
    if (s->rngOn) { s->rph += s->rgf / RATE; s->rph -= (int)s->rph; x *= (1 - s->rng) + s->rng * fsin(s->rph); }
    if (!s->fbyp) {
     float v3 = x - s->ic2, v1 = s->a1 * s->ic1 + s->a2 * v3, v2 = s->ic2 + s->a2 * s->ic1 + s->a3 * v3; s->ic1 = 2 * v1 - s->ic1; s->ic2 = 2 * v2 - s->ic2;
     switch (s->ftype) { case 1: x = x - s->k * v1 - v2; break; case 2: x = v1 * s->k * 1.5f; break; case 3: x = x - s->k * v1; break; default: x = v2; }
    }
    if (s->shp) { x = ftanh(x * s->kk) * s->ikk; if (s->lv > 0) x = floorf(x * s->lv + .5f) / s->lv; }
    x *= s->tg; dL += x * s->pl; dR += x * s->pr;
    float mono = x * (s->pl + s->pr) * .5f; eIn += mono * S.tr[t].p[P_SE]; rIn += mono * S.tr[t].p[P_SR];
   }
   float L = dL, R = dR, cm = (dL + dR) * .5f;
   float e = dly[(dwp - ed) & 65535]; elp += ea * (e - elp); dly[dwp] = eIn + elp * efbk; dwp = (dwp + 1) & 65535;
   float ew = elp * g[G_ECHO]; L += ew; R += ew;
   if (q < 2) {
    if (q < 1 && g[G_CHM] > .01f) { cph += g[G_CHR] / RATE; cph -= (int)cph; chb[cwp] = cm; float dl = (.02f + .008f * g[G_CHD] * fsin(cph)) * RATE, pos = cwp - dl; if (pos < 0) pos += 2048; int i0 = (int)pos; float fr = pos - i0; float c0 = chb[i0 & 2047], c1 = chb[(i0 + 1) & 2047]; float cw = (c0 * (1 - fr) + c1 * fr) * g[G_CHM]; L += cw; R += cw; cwp = (cwp + 1) & 2047; }
    if (g[G_SP] > .01f) {
     float in = (rIn + ad) * .25f, oL, oR; int nc = q >= 1 ? 2 : 4;
     if (nc == 4) { oL = combStep(0, in) + combStep(1, in) + combStep(2, in) + combStep(3, in); oR = combStep(4, in) + combStep(5, in) + combStep(6, in) + combStep(7, in); }
     else { oL = (combStep(0, in) + combStep(1, in)) * 2.f; oR = (combStep(4, in) + combStep(5, in)) * 2.f; }
     for (int a = 0; a < 4; a++) { float *x = a < 2 ? &oL : &oR; float bf = abf[a][aix[a]]; float y = -*x + bf; abf[a][aix[a]] = *x + bf * .5f; if (++aix[a] >= ALN[a]) aix[a] = 0; *x = y; }
     L += oL * g[G_SP]; R += oR * g[G_SP];
    }
   }
   if (eqOn) { L = bqrun(&bqh, &bzh[0], bqrun(&bql, &bzl[0], L)); R = bqrun(&bqh, &bzh[1], bqrun(&bql, &bzl[1], R)); }
   if (satOn) { L = ftanh(L * satk) * sati; R = ftanh(R * satk) * sati; }
   if (mfOn) { float *c[2] = {&L, &R}; for (int ch = 0; ch < 2; ch++) { float x = *c[ch], v3 = x - mf2[ch], v1 = ma1 * mf1[ch] + ma2 * v3, v2 = mf2[ch] + ma2 * mf1[ch] + ma3 * v3; mf1[ch] = 2 * v1 - mf1[ch]; mf2[ch] = 2 * v2 - mf2[ch]; *c[ch] = v2; } }
   if (cmpOn) { float m = fmaxf(fabsf(L), fabsf(R)); cenv += (m - cenv) * (m > cenv ? .02f : .0005f); L *= cgain * cmk; R *= cgain * cmk; }
   L *= g[G_MV] * 1.6f; R *= g[G_MV] * 1.6f;
   L = ftanh(L * .8f) * 1.25f; R = ftanh(R * .8f) * 1.25f; L = CLAMP(L, -1.f, 1.f); R = CLAMP(R, -1.f, 1.f);
   out[(b + i) * 2] = (int16_t)(L * 30000); out[(b + i) * 2 + 1] = (int16_t)(R * 30000); scopeBuf[(b + i) & 511] = (L + R) * .5f;
  }
 }
 if (bad || stateBad()) dspReset();
}

/* ---------- patterns, presets ---------- */
static void clearBank(void) { for (int t = 0; t < NT; t++) memset(S.tr[t].cell[S.bank], 0, sizeof S.tr[t].cell[0]); }
static void gen(int m) {
 clearBank();
 int L = SL[S.scale], r = IMIN(7, L + rn(L)), pr[4] = {0, 5 % L, 3 % L, 4 % L};
 static const int W[7] = {-2,-1,-1,0,1,1,2}, A[4] = {0,2,4,2}, Q[4] = {-2,-1,1,2}, NP6[6] = {1,2,3,5,7,8};
 for (int s = 0; s < NSTEP; s++) {
  int p = pr[s >> 3]; u16_ *n = &CELL(3, s);
  if (m == 0) {
   if (s % 2 == 0 ? rn(100) < 70 : rn(100) < 18) { r += W[rn(7)]; r = CLAMP(r, 0, 11); CELL(0, s) = 1 << r; }
   if (s % 2 == 0) CELL(1, s) = 1 << IMIN(9, p + A[(s >> 1) % 4]);
   if (s % 8 == 0 || (s % 8 == 6 && rn(2))) CELL(2, s) = 1 << p;
   if (s % 8 == 0 || (s % 8 == 5 && rn(100) < 40)) *n |= 1;
   if (s % 8 == 4) *n |= 2;
   if (s % 2 == 0 && rn(100) < 85) *n |= 4;
   if (s % 2 && rn(100) < 8) *n |= 8;
   if ((s == 0 && rn(100) < 60) || (s == 16 && rn(100) < 40)) *n |= 16;
  } else if (m == 1) {
   if (s % 4 == 0 && rn(100) < 35) { r += Q[rn(4)]; r = CLAMP(r, 0, 11); CELL(0, s) = 1 << r; }
   if (s % 4 == 0 && rn(100) < 60) CELL(1, s) = 1 << IMIN(9, p + A[rn(3)]);
   if (s % 16 == 0) { CELL(2, s) = 1 << p; *n |= 16 | 64; } else if (rn(100) < 6) *n |= 256;
  } else {
   if (rn(100) < 35) CELL(0, s) = 1 << rn(12);
   if (rn(100) < 20) CELL(1, s) = 1 << rn(10);
   if (s % 4 == 0) CELL(2, s) = 1 << rn(8);
   if (s % 8 == 0) *n |= 1;
   if (rn(100) < 50) *n |= 1 << NP6[rn(6)];
   if (s % 16 == 0) *n |= 64;
  }
 }
}

static void parseKV(float *dst, const char *const *keys, int n, const char *str) {
 char buf[200]; strncpy(buf, str, 199); buf[199] = 0;
 for (char *tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
  char *eq = strchr(tok, '='); if (!eq) continue; *eq = 0;
  for (int i = 0; i < n; i++) if (!strcmp(keys[i], tok)) dst[i] = strtof(eq + 1, NULL);
 }
}
typedef struct { float bpm; int scale; const char *g; struct { int inst; const char *p; } t[NT]; } Pre;
static const Pre PR[3] = {
 {112, 1, "", {{I_P25, "vol=.55"}, {I_BELL, "vol=.5"}, {I_TRI, "vol=.7"}, {0, "vol=.55"}}},
 {66, 4, "echo=.5 et=1.5 efb=.62 sp=.75 rt=8 chm=.4 chd=.6 chr=.25 rdp=5000 eto=3000",
  {{I_BELL, "vol=.45 len=3 rel=2 cut=5000"}, {I_PAD, "vol=.5 atk=2 len=14 rel=4 cut=1600 det=14 lff=.25 lfr=.15"}, {I_SINE, "vol=.6 atk=1 len=14 rel=3"}, {0, "vol=.35 cut=2500 len=3 lff=.3 lfr=.1"}}},
 {150, 5, "echo=.35 et=.375 efb=.55 sp=.2 rt=2 mdr=.35 cmp=.7 eqh=3",
  {{I_P50, "vol=.4 drv=.8 crh=.5 cut=6000 res=6 lfp=.4 lfr=9 rng=.3 rgf=300 len=.5"}, {I_SAW, "vol=.3 drv=.6 cut=1200 lff=.7 lfr=7 len=.5"}, {I_SAW, "vol=.6 drv=.9 cut=500 res=4 len=1.5"}, {0, "vol=.8 drv=.7 crh=.45 cut=11000 res=2.5 lff=.4 lfr=5 rng=.35 rgf=180 cha=.6 len=1.3"}}}
};
static void defaultsTrack(Track *t) { for (int i = 0; i < NP; i++) t->p[i] = PS[i].df; t->ft = 0; t->lfs = 0; t->mute = 0; t->solo = 0; }
static void applyPreset(int i) {
 const Pre *P = &PR[i]; S.preset = i; S.bpm = P->bpm; S.scale = P->scale;
 for (int k = 0; k < NG; k++) S.g[k] = GSp[k].df;
 parseKV(S.g, GK, NG, P->g);
 for (int t = 0; t < NT; t++) { defaultsTrack(&S.tr[t]); if (t < 3) S.tr[t].inst = P->t[t].inst; parseKV(S.tr[t].p, PK, NP, P->t[t].p); }
 gen(i);
}
static void synthInit(void) {
 for (int i = 0; i <= 512; i++) ST[i] = sinf(2 * PI_F * i / 512.f);
 memset(&S, 0, sizeof S); S.magic = 0x53484931; S.len = 32; S.key = 9;
 for (int t = 0; t < NT; t++) defaultsTrack(&S.tr[t]);
 applyPreset(0);
}

/* ================= UI, audio output and main loop ================= */

#define SPB 512
#define NBUF 4
#define C_BG C2D_Color32(255,255,255,255)
#define C_FG C2D_Color32(0,0,0,255)
#define C_G1 C2D_Color32(243,243,243,255)
#define C_G2 C2D_Color32(228,228,228,255)
#define C_G3 C2D_Color32(190,190,190,255)
#define C_G4 C2D_Color32(110,110,110,255)

enum { PG_SEQ, PG_SND, PG_SONG };
static const char *SSN[6] = {"MIX", "FILTER", "MOD", "ENV", "EXTRA", "VOICE"};
static const char *GSN[5] = {"SONG", "ECHO", "SPACE", "MASTER", "DISK"};
static const int PL[5][6] = {{P_VOL,P_PAN,P_SE,P_SR,P_PRB,P_TPS},{P_CUT,P_RES,P_FEV,P_DRV,P_CRH,-1},{P_LFR,P_LFF,P_LFP,P_LFA,P_TRM,-1},{P_ATK,P_LEN,P_REL,P_DET,P_SUB,P_NZM},{P_GLD,P_RNG,P_RGF,P_PIT,P_CHA,-1}};
static const int GL[3][6] = {{G_ECHO,G_ET,G_EFB,G_ETO,G_SWG,G_HUM},{G_SP,G_RT,G_RDP,G_CHM,G_CHD,G_CHR},{G_MV,G_EQL,G_EQH,G_MDR,G_CMP,G_MF}};

static C2D_TextBuf tbuf;
static int tDown, tHeld, tx, ty, zone, act = -1, paintOn = 1, page = PG_SEQ, ct = 0, ssub = 0, gsub = 0, half = 0, msgT = 0;
static char msg[80];
static FILE *recf; static uint32_t recFrames; static char recName[48];
static float spec[24];
#define RECR 32768
static int16_t *abuf; static ndspWaveBuf wb[NBUF]; static int nbq, useThread;
static Thread athread; static volatile int audioRun = 1, recording, recOver; static volatile float loadAvg;
static int16_t recring[RECR * 2]; static volatile uint32_t rrw, rrd; static uint64_t budgetTicks = 1;
/* drain the recording ring buffer to the SD card, at most `budget` frames per call so a slow card never stalls the UI */
static void recDrain(uint32_t budget) {
 if (!recf) return;
 while (budget > 0) {
  uint32_t w = rrw, r = rrd, n = w - r; if (!n) break; __sync_synchronize();
  if (n > SPB) n = SPB;
  if (n > budget) n = budget;
  uint32_t i = r & (RECR - 1); if (i + n > RECR) n = RECR - i;
  fwrite(recring + i * 2, 4, n, recf); recFrames += n; rrd = r + n; budget -= n;
 }
}

static void setMsg(const char *s) { snprintf(msg, sizeof msg, "%s", s); msgT = 300; }

/* ---------- files ---------- */
static void w32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
static void w16(FILE *f, uint16_t v) { fwrite(&v, 2, 1, f); }
static void wavHeader(FILE *f, uint32_t frames) {
 fseek(f, 0, SEEK_SET); fwrite("RIFF", 1, 4, f); w32(f, 36 + frames * 4); fwrite("WAVEfmt ", 1, 8, f); w32(f, 16); w16(f, 1); w16(f, 2);
 w32(f, (uint32_t)RATE); w32(f, (uint32_t)RATE * 4); w16(f, 4); w16(f, 16); fwrite("data", 1, 4, f); w32(f, frames * 4);
}
static void recStart(void) {
 if (recf) return;
 for (int i = 1; i < 1000; i++) { snprintf(recName, sizeof recName, "sdmc:/shiro_rec%03d.wav", i); FILE *t = fopen(recName, "rb"); if (!t) break; fclose(t); }
 recf = fopen(recName, "wb");
 if (recf) { recFrames = 0; rrw = rrd = 0; recOver = 0; wavHeader(recf, 0); __sync_synchronize(); recording = 1; setMsg("recording..."); } else setMsg("cannot write to the SD card");
}
static void recStop(void) {
 if (!recf) return;
 recording = 0; __sync_synchronize(); recDrain(0x7FFFFFFF);
 wavHeader(recf, recFrames); fclose(recf); recf = NULL;
 char b[80]; snprintf(b, sizeof b, recOver ? "saved %s (with dropouts)" : "saved %s", recName + 6); setMsg(b);
}
static int saveSong(void) { FILE *f = fopen("sdmc:/shiro_project.bin", "wb"); if (!f) return 0; fwrite(&S, sizeof S, 1, f); fclose(f); return 1; }
static int loadSong(void) {
 FILE *f = fopen("sdmc:/shiro_project.bin", "rb"); if (!f) return 0;
 static Song tmp; int ok = fread(&tmp, sizeof tmp, 1, f) == 1 && tmp.magic == 0x53484931; fclose(f);
 if (ok) { sanitizeSong(&tmp); synthLoad(&tmp); }
 return ok;
}

/* ---------- widgets ---------- */
static void txt(float x, float y, float s, u32 c, const char *str) {
 C2D_Text t; C2D_TextParse(&t, tbuf, str); C2D_TextOptimize(&t); C2D_DrawText(&t, C2D_WithColor, x, y, 0.0f, s, s, c);
}
static void txtc(float x, float y, float w, float h, float s, u32 c, const char *str) {
 C2D_Text t; float tw, th; C2D_TextParse(&t, tbuf, str); C2D_TextOptimize(&t); C2D_TextGetDimensions(&t, s, s, &tw, &th);
 C2D_DrawText(&t, C2D_WithColor, x + (w - tw) / 2, y + (h - th) / 2, 0.0f, s, s, c);
}
static int inside(float x, float y, float w, float h) { return tx >= x && tx < x + w && ty >= y && ty < y + h; }
static int btn(float x, float y, float w, float h, const char *l, int sel) {
 int in = inside(x, y, w, h);
 C2D_DrawRectSolid(x + 1, y + 1, 0, w - 2, h - 2, sel ? C_FG : (in && tHeld ? C_G3 : C_G1));
 txtc(x, y, w, h, .45f, sel ? C_BG : C_FG, l);
 return tDown && in;
}
static int slider(int id, float y, const char *l, float *v, const char *vt) {
 float lx = 98, lw = 320 - 98 - 6; int ch = 0;
 if (tDown && inside(lx - 6, y, lw + 12, 24)) act = id;
 if (tHeld && act == id) { float n = (tx - lx) / lw; *v = CLAMP(n, 0.f, 1.f); ch = 1; }
 txt(4, y, .4f, C_FG, l); txt(4, y + 12, .34f, C_G4, vt);
 C2D_DrawRectSolid(lx, y + 3, 0, lw, 18, C_G1); C2D_DrawRectSolid(lx, y + 3, 0, lw * (*v), 18, C_FG);
 return ch;
}
static const char *fmtv(float v, char *b) {
 if (fabsf(v) >= 1000) snprintf(b, 16, "%.1fk", v / 1000); else if (fabsf(v) >= 100) snprintf(b, 16, "%d", (int)v);
 else if (fabsf(v) >= 10) snprintf(b, 16, "%.1f", v); else snprintf(b, 16, "%.2f", v);
 return b;
}
static int pslider(int id, float y, const PSpec *sp, float *v) {
 float n = sp->ex ? logf(*v / sp->mn) / logf(sp->mx / sp->mn) : (*v - sp->mn) / (sp->mx - sp->mn); n = CLAMP(n, 0.f, 1.f); char b[16];
 if (slider(id, y, sp->n, &n, fmtv(*v, b))) {
  float nv = sp->ex ? sp->mn * powf(sp->mx / sp->mn, n) : sp->mn + (sp->mx - sp->mn) * n;
  if (sp == &PS[P_TPS]) nv = roundf(nv);
  *v = nv; return 1;
 }
 return 0;
}
static int cyc(float y, const char *lab, int *v, int n) {
 int c = 0;
 if (btn(0, y, 44, 24, "<", 0)) { *v = (*v + n - 1) % n; c = 1; }
 if (btn(276, y, 44, 24, ">", 0)) { *v = (*v + 1) % n; c = 1; }
 txtc(44, y, 232, 24, .45f, C_FG, lab); return c;
}

/* ---------- editing helpers ---------- */
static void setCell(int s, int r, int on) {
 u16_ *c = &CELL(ct, s);
 if (ct < 3) { if (on) *c = 1 << r; else if (*c == (1 << r)) *c = 0; } else { if (on) *c |= 1 << r; else *c &= ~(1 << r); }
}
static void randTrack(int t) {
 for (int i = 0; i < NP; i++) {
  if (i == P_VOL || i == P_PAN || i == P_SE || i == P_SR || i == P_PRB || i == P_TPS) continue;
  const PSpec *s = &PS[i]; if (s->sc == 'm' && t == 3) continue; if (s->sc == 'n' && t < 3) continue;
  float x = i == P_CUT ? .4f + .6f * rnd01() : .6f * rnd01();
  S.tr[t].p[i] = s->ex ? s->mn * powf(s->mx / s->mn, x) : s->mn + (s->mx - s->mn) * x;
 }
}
static void resetTrack(int t) { int ins = S.tr[t].inst; defaultsTrack(&S.tr[t]); S.tr[t].inst = ins; parseKV(S.tr[t].p, PK, NP, PR[S.preset].t[t].p); }
static void startStop(void) { playing = !playing; if (playing) { step = 0; cnt = 0; } else curStep = -1; }

/* ---------- bottom-screen pages ---------- */
static void drawSeq(void) {
 int R = ROWS[ct], rh = R <= 8 ? 20 : R == 10 ? 16 : R == 11 ? 14 : 13, L = SL[S.scale], base = half * 16; float gy = 54;
 if (tHeld && zone == 2 && ty >= gy && ty < gy + R * rh) {
  int s = base + (int)(tx / 20), r = R - 1 - (int)((ty - gy) / rh), id = r * NSTEP + s;
  if (tDown) { paintOn = !((CELL(ct, s) >> r) & 1); act = -1; }
  if (id != act) { setCell(s, r, paintOn); if (paintOn) synthAudition(ct, r); act = id; }
 }
 for (int r = 0; r < R; r++) for (int c = 0; c < 16; c++) {
  int s = base + c, on = (CELL(ct, s) >> r) & 1, head = playing && s == curStep, off = s >= S.len;
  u32 col = on ? (head ? C_G4 : C_FG) : head ? C_G3 : ((s & 3) == 0 || (ct < 3 && r % L == 0)) ? C_G2 : C_G1;
  if (off) col = on ? C_G3 : C_BG;
  C2D_DrawRectSolid(c * 20 + 1, gy + (R - 1 - r) * rh + 1, 0, 18, rh - 2, col);
 }
 if (ct == 3) for (int r = 0; r < R; r++) { char b[2] = {NRL[r], 0}; txt(7, gy + (R - 1 - r) * rh + (rh - 15) / 2.f, .36f, ((CELL(3, base) >> r) & 1) ? C_BG : C_G4, b); }
 static const char *BL[6] = {"CLEAR", "MUTATE", "<", ">", "REVERSE", "DUP 1>2"};
 for (int i = 0; i < 7; i++) {
  float x = i * 45.7f, w = 45.7f; const char *l = i < 6 ? BL[i] : (half ? "17-32" : "1-16");
  if (!btn(x, 216, w, 24, l, 0)) continue;
  u16_ *c = S.tr[ct].cell[S.bank];
  if (i == 0) memset(c, 0, sizeof S.tr[ct].cell[0]);
  else if (i == 1) for (int k = 0; k < 4; k++) { int s = rn(NSTEP); c[s] = (c[s] && rn(2)) ? 0 : (1 << rn(ROWS[ct])); }
  else if (i == 2) { u16_ f = c[0]; memmove(c, c + 1, (NSTEP - 1) * sizeof(u16_)); c[NSTEP - 1] = f; }
  else if (i == 3) { u16_ l2 = c[NSTEP - 1]; memmove(c + 1, c, (NSTEP - 1) * sizeof(u16_)); c[0] = l2; }
  else if (i == 4) for (int a = 0, b = NSTEP - 1; a < b; a++, b--) { u16_ t = c[a]; c[a] = c[b]; c[b] = t; }
  else if (i == 5) for (int s = 16; s < NSTEP; s++) c[s] = c[s - 16];
  else half = !half;
 }
}

static void drawSnd(void) {
 Track *T = &S.tr[ct]; char b[48];
 for (int i = 0; i < 6; i++) if (btn(i * 53.3f, 54, 53.3f, 22, SSN[i], ssub == i)) ssub = i;
 if (ssub < 5) {
  int k = 0;
  for (int j = 0; j < 6; j++) {
   int pi = PL[ssub][j]; if (pi < 0) continue; const PSpec *sp = &PS[pi];
   if ((sp->sc == 'm' && ct == 3) || (sp->sc == 'n' && ct < 3)) continue;
   pslider(10 + pi, 80 + k * 26, sp, &T->p[pi]); k++;
  }
  return;
 }
 if (ct < 3) { snprintf(b, sizeof b, "SOUND: %s", INAME[T->inst]); cyc(80, b, &T->inst, NI); } else txtc(0, 80, 320, 24, .45f, C_G4, "SOUND: NOISE ENGINE (11 voices)");
 snprintf(b, sizeof b, "FILTER: %s", FTN[T->ft]); cyc(106, b, &T->ft, 4);
 snprintf(b, sizeof b, "LFO SHAPE: %s", LSN[T->lfs]); cyc(132, b, &T->lfs, 4);
 if (btn(0, 162, 160, 26, T->mute ? "MUTED" : "MUTE", T->mute)) T->mute = !T->mute;
 if (btn(160, 162, 160, 26, T->solo ? "SOLO ON" : "SOLO", T->solo)) T->solo = !T->solo;
 if (btn(0, 192, 160, 26, "RANDOM KNOBS", 0)) randTrack(ct);
 if (btn(160, 192, 160, 26, "RESET TRACK", 0)) resetTrack(ct);
}

static void drawSong(void) {
 char b[64], vt[16];
 for (int i = 0; i < 5; i++) if (btn(i * 64, 28, 64, 24, GSN[i], gsub == i)) gsub = i;
 if (gsub == 0) {
  for (int i = 0; i < 3; i++) if (btn(i * 106.7f, 56, 106.7f, 24, PRN[i], S.preset == i)) applyPreset(i);
  snprintf(b, sizeof b, "KEY: %s", KN[S.key]); cyc(84, b, &S.key, 12);
  snprintf(b, sizeof b, "SCALE: %s", SN[S.scale]); cyc(110, b, &S.scale, NSC);
  float n = (S.bpm - 30) / 210; snprintf(vt, sizeof vt, "%d", (int)S.bpm);
  if (slider(60, 138, "BPM", &n, vt)) S.bpm = floorf(30 + n * 210 + .5f);
  static const int LN[4] = {8, 16, 24, 32}; snprintf(b, sizeof b, "STEPS %d", S.len);
  if (btn(0, 168, 80, 24, b, 0)) { int i = 0; while (i < 3 && LN[i] != S.len) i++; S.len = LN[(i + 1) % 4]; if (step >= S.len) step = 0; }
  snprintf(b, sizeof b, "BANK %c", 'A' + S.bank); if (btn(80, 168, 80, 24, b, 0)) S.bank ^= 1;
  if (btn(160, 168, 80, 24, "COPY A>B", 0)) memcpy(&S.tr[0].cell[0], &S.tr[0].cell[0], 0), ({ for (int t = 0; t < NT; t++) memcpy(S.tr[t].cell[S.bank ^ 1], S.tr[t].cell[S.bank], sizeof S.tr[t].cell[0]); 0; });
  if (btn(240, 168, 80, 24, "AUTO A/B", S.autob)) S.autob = !S.autob;
  if (btn(0, 196, 160, 24, S.lite ? "LITE MODE: ON" : "LITE MODE: OFF", S.lite)) S.lite = !S.lite;
  if (btn(160, 196, 160, 24, "RANDOM ALL", 0)) { for (int t = 0; t < NT; t++) randTrack(t); S.g[G_ECHO] = .5f * rnd01(); S.g[G_SP] = .6f * rnd01(); S.g[G_CHM] = rn(10) < 4 ? .5f * rnd01() : 0; }
  txtc(0, 222, 320, 16, .34f, C_G4, "LITE turns off reverb and chorus to save CPU");
 } else if (gsub < 4) {
  for (int j = 0; j < 6; j++) pslider(20 + GL[gsub - 1][j], 58 + j * 26, &GSp[GL[gsub - 1][j]], &S.g[GL[gsub - 1][j]]);
 } else {
  if (btn(0, 60, 320, 34, recf ? "STOP RECORDING" : "RECORD TO WAV", recf != NULL)) { if (recf) recStop(); else recStart(); }
  if (btn(0, 100, 160, 34, "SAVE PROJECT", 0)) setMsg(saveSong() ? "project saved" : "cannot write to the SD card");
  if (btn(160, 100, 160, 34, "LOAD PROJECT", 0)) setMsg(loadSong() ? "project loaded" : "no project file found");
  txt(6, 146, .38f, C_G4, "Files are stored in the root of the SD card:");
  txt(6, 162, .38f, C_FG, "shiro_recNNN.wav   shiro_project.bin");
  txt(6, 178, .34f, C_G4, "The project is also saved when you quit.");
  if (recf) { snprintf(b, sizeof b, "REC %d s", (int)(recFrames / RATE)); txt(6, 198, .5f, C_FG, b); }
 }
}

static void drawBottom(void) {
 static const char *NVN[5] = {"", "SEQ", "SOUND", "SONG", "RND"}; static const float xs[6] = {0, 70, 125, 190, 250, 320};
 for (int i = 0; i < 5; i++) {
  const char *l = i == 0 ? (playing ? "STOP" : "PLAY") : NVN[i];
  int sel = (i == 0 && playing) || (i >= 1 && i <= 3 && page == i - 1);
  if (btn(xs[i], 0, xs[i + 1] - xs[i], 26, l, sel)) { if (i == 0) startStop(); else if (i <= 3) page = i - 1; else gen(S.preset); }
 }
 if (page == PG_SONG) drawSong();
 else {
  for (int i = 0; i < NT; i++) { char b[16]; snprintf(b, sizeof b, "%s%s", TN[i], S.tr[i].solo ? "*" : S.tr[i].mute ? "-" : ""); if (btn(i * 80, 28, 80, 24, b, ct == i)) ct = i; }
  if (page == PG_SEQ) drawSeq(); else drawSnd();
 }
}

/* ---------- top screen ---------- */
static void drawTop(int audio, int frame) {
 char b[100];
 txt(14, 2, .8f, C_FG, "shiro");
 txt(100, 14, .38f, C_G4, "controls: bottom screen / stylus");
 snprintf(b, sizeof b, "%s  %d BPM  %s %s  %s  bank %c  %d steps%s%s%s", playing ? "PLAYING" : "STOPPED", (int)S.bpm, KN[S.key], SN[S.scale], PRN[S.preset], 'A' + S.bank, S.len, S.autob ? " auto" : "", S.lite ? "  LITE" : "", audio ? "" : "  NO DSP");
 txt(14, 36, .42f, C_FG, b);
 if (playing && curStep >= 0) C2D_DrawRectSolid(44 + curStep * 11 - 1, 56, 0, 11, NT * 18 + 2, C_G2);
 for (int t = 0; t < NT; t++) {
  txt(6, 58 + t * 18, .34f, C_G4, TN[t]);
  for (int s = 0; s < NSTEP; s++) C2D_DrawRectSolid(44 + s * 11, 58 + t * 18, 0, 10, 16, CELL(t, s) ? (S.tr[t].mute ? C_G3 : s >= S.len ? C_G4 : C_FG) : s >= S.len ? C_BG : C_G1);
 }
 if (frame % 3 == 0) for (int bnd = 0; bnd < 24; bnd++) {
  float f = 60.f * powf(14000.f / 60.f, bnd / 23.f), c = 2 * cosf(2 * PI_F * f / RATE), s1 = 0, s2 = 0;
  for (int i = 0; i < 256; i++) { float s0 = scopeBuf[i * 2] + c * s1 - s2; s2 = s1; s1 = s0; }
  float pw = fmaxf(s1 * s1 + s2 * s2 - c * s1 * s2, 0.f), h = CLAMP(logf(1.f + sqrtf(pw) * 1.5f) * .45f, 0.f, 1.f);
  spec[bnd] += (h - spec[bnd]) * .5f;
 }
 for (int i = 0; i < 24; i++) C2D_DrawRectSolid(i * 16 + 2, 232 - spec[i] * 78, 0, 12, spec[i] * 78, C_G2);
 for (int x = 0; x < 199; x++) C2D_DrawLine(x * 2, 192 - scopeBuf[x * 512 / 200] * 34, C_FG, x * 2 + 2, 192 - scopeBuf[(x + 1) * 512 / 200] * 34, C_FG, 1.0f, 0.0f);
 if (recf) { snprintf(b, sizeof b, "REC %d s", (int)(recFrames / RATE)); txt(330, 4, .45f, C_FG, b); }
 { static const char *QL[4] = {"FULL", "NO CHORUS", "LITE", "EMERGENCY"}; int q = synthQ; if (S.lite && q < 2) q = 2;
   snprintf(b, sizeof b, "CPU %d%%  quality: %s%s%s", (int)(loadAvg * 100), QL[q], useThread ? "" : "  (single thread)", recOver ? "  REC DROPOUT" : ""); txt(14, 45, .33f, C_G4, b); }
 if (msgT > 0) { msgT--; txt(14, 150, .42f, C_FG, msg); }
}

/* ---------- audio thread ---------- */
static void setFTZ(void) {   /* flush denormals to zero: they are extremely slow on the 3DS CPU */
#ifdef __arm__
 uint32_t f; __asm__ volatile("vmrs %0, fpscr" : "=r"(f)); f |= 1u << 24; __asm__ volatile("vmsr fpscr, %0" : : "r"(f));
#endif
}
/* adaptive quality: if rendering gets close to real time, shed load step by step instead of freezing */
static void updateLoad(uint64_t dt) {
 static int hotC, coolC, coolNeed = 1200, sinceUp = 100000;
 float l = (float)dt / (float)budgetTicks; loadAvg += (l - loadAvg) * .15f; if (sinceUp < 1000000) sinceUp++;
 if (synthQ == 0 && sinceUp > 40000) coolNeed = 1200;
 if (l > .92f || loadAvg > .8f) {
  coolC = 0;
  if (++hotC >= 4 && synthQ < 3) { if (synthQ == 0 && sinceUp < 3000) coolNeed = IMIN(coolNeed * 2, 20000); synthQ = synthQ + 1; hotC = 0; }
 } else { hotC = 0; if (loadAvg < .5f && synthQ > 0 && ++coolC >= coolNeed) { synthQ = synthQ - 1; coolC = 0; sinceUp = 0; } }
}
static int pumpAudio(void) {
 int n = 0;
 while (wb[nbq].status == NDSP_WBUF_DONE) {
  int16_t *o = abuf + nbq * SPB * 2; uint64_t t0 = svcGetSystemTick();
  synthRender(o, SPB); updateLoad(svcGetSystemTick() - t0);
  if (recording) {
   uint32_t w = rrw;
   if (w - rrd + SPB <= RECR) { for (int i = 0; i < SPB; i++) { uint32_t k = ((w + i) & (RECR - 1)) * 2; recring[k] = o[i * 2]; recring[k + 1] = o[i * 2 + 1]; } __sync_synchronize(); rrw = w + SPB; }
   else recOver = 1;
  }
  DSP_FlushDataCache(o, SPB * 4); ndspChnWaveBufAdd(0, &wb[nbq]); nbq = (nbq + 1) % NBUF; n++;
  if (!useThread && n >= 2) break;   /* single-thread fallback: never spend a whole frame on audio */
 }
 return n;
}
static void audioThread(void *arg) { (void)arg; setFTZ(); while (audioRun) { if (!pumpAudio()) svcSleepThread(1000000LL); } }
static int startAudioThread(void) {
 s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
 APT_SetAppCpuTimeLimit(70);   /* allow use of the second core on Old 3DS */
 athread = threadCreate(audioThread, NULL, 32 * 1024, prio > 0x19 ? prio - 1 : prio, 1, false);
 if (!athread) athread = threadCreate(audioThread, NULL, 32 * 1024, prio < 0x3F ? prio + 1 : prio, -2, false);
 return athread != NULL;
}

int main(void) {
 gfxInitDefault(); C3D_Init(C3D_DEFAULT_CMDBUF_SIZE); C2D_Init(8192); C2D_Prepare();
 C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT), *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
 tbuf = C2D_TextBufNew(4096); osSetSpeedupEnable(true); setFTZ();
 synthInit(); if (loadSong()) { synthApplyPending(); setMsg("project loaded"); }
 int audio = R_SUCCEEDED(ndspInit());
 if (audio) {
  ndspSetOutputMode(NDSP_OUTPUT_STEREO); ndspChnSetInterp(0, NDSP_INTERP_LINEAR); ndspChnSetRate(0, RATE); ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
  float mix[12]; memset(mix, 0, sizeof mix); mix[0] = mix[1] = 1.0f; ndspChnSetMix(0, mix);
  abuf = (int16_t *)linearAlloc(SPB * NBUF * 4); memset(wb, 0, sizeof wb);
  for (int i = 0; i < NBUF; i++) { wb[i].data_vaddr = abuf + i * SPB * 2; wb[i].nsamples = SPB; wb[i].status = NDSP_WBUF_DONE; }
  budgetTicks = (uint64_t)((double)SYSCLOCK_ARM11 * SPB / RATE);
  useThread = startAudioThread();
 }
 int frame = 0;
 while (aptMainLoop()) {
  hidScanInput(); u32 kd = hidKeysDown(), kh = hidKeysHeld(); touchPosition tp; hidTouchRead(&tp);
  tDown = (kd & KEY_TOUCH) != 0; tHeld = (kh & KEY_TOUCH) != 0; tx = tp.px; ty = tp.py;
  if (!tHeld) act = -1;
  if (tDown) zone = ty < 28 ? 0 : ty < 54 ? 1 : 2;
  if (audio && !useThread) pumpAudio();
  recDrain(8192);
  C3D_FrameBegin(C3D_FRAME_SYNCDRAW); C2D_TextBufClear(tbuf);
  C2D_TargetClear(top, C_BG); C2D_SceneBegin(top); drawTop(audio, frame++);
  C2D_TargetClear(bot, C_BG); C2D_SceneBegin(bot); drawBottom();
  C3D_FrameEnd(0);
 }
 audioRun = 0; if (athread) { threadJoin(athread, U64_MAX); threadFree(athread); }
 recStop(); saveSong();
 if (audio) { ndspChnWaveBufClear(0); ndspExit(); linearFree(abuf); }
 C2D_TextBufDelete(tbuf); C2D_Fini(); C3D_Fini(); gfxExit();
 return 0;
}
