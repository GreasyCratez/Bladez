// bz_engine.h - the Bladez sound engine: eight voice circuits, two complete synth layers in each.
//
// SPDX-License-Identifier: MIT
//
// One layer, as the 1977 instrument's manual describes it:
//
//   oscillator (one core: saw, pulse 50..90 % with its own PWM oscillator, noise) -> HPF 12 dB -> LPF 12 dB -> VCF level -+
//   the same core's sine ---------------- never filtered ------------------------------------------------> sine level ----+-> VCA
//
//   * The filter envelope starts IL below the sliders, rises to AL above them, falls back to the sliders, and returns to
//     -IL after the key is let go. It has no sustain: the sliders are the sustain.
//   * Envelope, Brilliance, touch and the keyboard move BOTH filters, so a brighter note also loses its bottom. This is
//     what makes the brass "lift" instead of only opening.
//   * Pressure ADDS to the level and brightness set on the sliders.
//   * Notes go round the eight circuits in turn. Each circuit is slightly different (Drift), glides from its own last
//     note, and keeps its filter envelope where it was, so repeating one key never gives the same note twice.
//
// Speed: 16 layers = 4 vectors of 4, at twice the sample rate, with one decimator at the end. Control values are worked out
// every 16 samples and ramped in between. All numbers and their sources: docs/DESIGN.md.
#pragma once
#include "bz_params.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace bz {

typedef float V __attribute__((vector_size(16)));
typedef int32_t I4 __attribute__((vector_size(16)));
typedef uint32_t U4 __attribute__((vector_size(16)));

static inline V splat(float x) { return V{x, x, x, x}; }
static inline V vsel(I4 m, V a, V b) { return (V)((m & (I4)a) | (~m & (I4)b)); }
static inline V vmaxv(V a, V b) { return vsel(a > b, a, b); }
static inline V vminv(V a, V b) { return vsel(a < b, a, b); }

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float wrap01(float p) { return p - std::floor(p); }

// 2^x and sin(2 pi x) good to about 1e-5 / 1e-4: used at control rate and in the effects, never std:: in a loop.
static inline float fexp2(float x)
{
    x = clampf(x, -40.0f, 40.0f);
    const float fl = std::floor(x);
    const float f = x - fl;
    const float m = 1.0f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * (0.0096181f + f * 0.0013333f))));
    union { int32_t i; float f; } u;
    u.i = ((int32_t)fl + 127) << 23;
    return u.f * m;
}
static inline float fsin1(float p)       // sin(2 pi p)
{
    p -= std::floor(p + 0.5f);           // -0.5..0.5
    const float t = 1.0f - 4.0f * std::fabs(p - (p > 0.0f ? 0.25f : -0.25f));      // 0..1..0 triangle on each half
    const float s = t * (1.5706268f + t * t * (-0.6432292f + t * t * 0.0727102f));
    return p >= 0.0f ? s : -s;
}
static inline float ftan(float x) { const float q = x * x; return x * (15.0f - q) / (15.0f - 6.0f * q); }   // x < 0.8

struct Rng
{
    uint32_t s = 0x9E3779B9u;
    void seed(uint32_t v) { s = v ? v : 1u; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float bi() { return (float)(int32_t)next() * (1.0f / 2147483648.0f); }
};

constexpr int kVoices = 8;
constexpr int kTick = 16;            // samples between control updates
constexpr int kOs = 2 * kTick;       // the same in oversampled samples

// ---------------------------------------------------------------------------------------------------------------------
// Control values, derived from the parameters once per block
// ---------------------------------------------------------------------------------------------------------------------
struct LayerCtl
{
    float feet = 0, pwmRate = 1, pwm = 0, pw = 0.5f, sq = 0, saw = 1, noise = 0;
    float hp = 3, lp = 11, rh = 0, rl = 0;               // cutoffs as log2(Hz) at middle C
    float il = 0, al = 0, vcf = 1, sine = 0, lvl = 1;
    float ib = 0, iv = 0, ab = 0, av = 0;
    float cfa = 1, cfd = 1, cfr = 1, frMs = 100;         // envelope steps per control tick
    float caa = 1, cad = 1, as = 1, car = 1;
};

struct Ctl
{
    float sr = 44100.0f, dt = kTick / 44100.0f, bpm = 120.0f;
    LayerCtl l[2];
    float detune = 0, mixA = 0.7071f, mixB = 0.7071f, bril = 0, reso = 0;
    float kbl = 0, kbh = 0, kll = 0, klh = 0;
    int subFn = 0; float subRate = 5, subVco = 0, subVcf = 0, subVca = 0;
    float tBend = 0, tSpd = 0, tVco = 0, tVcf = 0;
    float ringA = 1, ringD = 1, ringDep = 0, ringSpd = 80, ringMod = 0;
    int susMode = 0; bool gliss = false; float glideStep = 0;          // semitones per tick, 0 = no glide
    float drift = 0, spread = 0, lpan = 0, uni = 0;
    int voiceMode = 0;
    float tune = 0;
    float drv = 0.4f, vdrv = 0.35f;
};

inline float tickStep(float shape, float ms, float dt) { return 1.0f - std::exp(-dt * shape / (0.001f * std::max(ms, 0.3f))); }

inline void deriveCtl(const Patch& p, Ctl& c, float sr, float bpm)
{
    auto pc = [&](int i) { return p[(size_t)i] * 0.01f; };
    auto pick = [&](int i, int n) { return std::min(n - 1, std::max(0, (int)std::floor(p[(size_t)i] + 0.5f))); };
    c.sr = sr; c.dt = (float)kTick / sr; c.bpm = bpm;
    static const float kFeet[6] = {-12.0f, 0.0f, 7.01955f, 12.0f, 19.01955f, 24.0f};
    const float sus = p[k_stime] > 10.5f ? p[k_stime] : 0.0f;
    for (int n = 0; n < 2; ++n)
    {
        LayerCtl& l = c.l[n];
        const int b = n ? kII : kI;
        l.feet = kFeet[pick(b + L_feet, 6)];
        l.pwmRate = p[(size_t)(b + L_pspd)];
        l.pwm = pc(b + L_pwm);
        l.pw = pc(b + L_pw);
        l.sq = p[(size_t)(b + L_sq)] >= 0.5f ? 0.8f : 0.0f;
        l.saw = p[(size_t)(b + L_saw)] >= 0.5f ? 0.8f : 0.0f;
        l.noise = pc(b + L_noise) * pc(b + L_noise) * 1.6f;
        l.hp = std::log2(std::max(8.0f, p[(size_t)(b + L_hpf)]));
        l.lp = std::log2(std::max(50.0f, p[(size_t)(b + L_lpf)]));
        l.rh = pc(b + L_resh);
        l.rl = pc(b + L_resl);
        l.il = p[(size_t)(b + L_il)];
        l.al = p[(size_t)(b + L_al)];
        l.vcf = pc(b + L_vcf);
        l.sine = pc(b + L_sine);
        l.lvl = pc(b + L_lvl) * pc(b + L_lvl);
        l.ib = pc(b + L_ib); l.iv = pc(b + L_iv); l.ab = pc(b + L_ab); l.av = pc(b + L_av);
        l.cfa = tickStep(1.609f, p[(size_t)(b + L_fa)], c.dt);
        l.cfd = tickStep(3.0f, p[(size_t)(b + L_fd)], c.dt);
        l.cfr = tickStep(3.0f, p[(size_t)(b + L_fr)], c.dt);
        l.frMs = p[(size_t)(b + L_fr)];
        l.caa = tickStep(1.466f, p[(size_t)(b + L_aa)], c.dt);
        l.cad = tickStep(4.0f, p[(size_t)(b + L_ad)], c.dt);
        l.as = pc(b + L_as);
        l.car = tickStep(4.6f, std::max(p[(size_t)(b + L_ar)], sus), c.dt);
    }
    c.detune = p[k_detune] * 0.01f;
    const float m = pc(k_mix);
    c.mixA = fsin1(0.25f * (1.0f - m)) ; c.mixB = fsin1(0.25f * m);      // equal power
    c.bril = pc(k_bril) * 4.0f;
    c.reso = pc(k_reso);
    c.kbl = pc(k_kbl); c.kbh = pc(k_kbh); c.kll = pc(k_kll); c.klh = pc(k_klh);
    c.subFn = pick(k_sfn, 6); c.subRate = p[k_sspd];
    c.subVco = pc(k_svco); c.subVcf = pc(k_svcf); c.subVca = pc(k_svca);
    c.tBend = pc(k_tbend); c.tSpd = pc(k_tspd); c.tVco = pc(k_tvco); c.tVcf = pc(k_tvcf);
    c.ringA = tickStep(1.609f, p[k_ratk], c.dt); c.ringD = tickStep(3.0f, p[k_rdec], c.dt);
    c.ringDep = pc(k_rdep) * 4.0f; c.ringSpd = p[k_rspd]; c.ringMod = pc(k_rmod);
    c.susMode = pick(k_smode, 2);
    c.gliss = pick(k_gmode, 2) == 1;
    c.glideStep = p[k_gtime] > 0.004f ? 60.0f * c.dt / p[k_gtime] : 0.0f;    // 60 keys in that many seconds
    c.drift = pc(k_drift); c.spread = pc(k_spread); c.lpan = pc(k_lpan); c.uni = pc(k_uni);
    c.voiceMode = pick(k_voices, 5);
    c.tune = p[k_tune] * 0.01f;
    const float d = pc(k_drive);
    c.drv = 0.30f + 1.5f * d * d + 0.35f * d;
    c.vdrv = 0.28f + 1.0f * d * d + 0.25f * d;
}

// What the player is doing to one note right now (filled in by the plugin from MIDI / MPE).
struct Expr
{
    float bend = 0;         // semitones: wheel, ribbon, per-note bend
    float press = 0;        // 0..1, goes where the AFTER sliders send it
    float bril = 0;         // extra brilliance, octaves
    float level = 0;        // extra level, dB
    float reso = 0;         // extra resonance, 0..1
    float vib = 0;          // extra vibrato from the sub oscillator, 0..1
    float mix = 0;          // layer balance, -1..1
};

// ---------------------------------------------------------------------------------------------------------------------
// One voice circuit (control side) and one vector of four layers (audio side)
// ---------------------------------------------------------------------------------------------------------------------
struct LayerEnv
{
    float f = 0; int fs = 2; float fStart = 0;       // filter envelope, octaves; 0 attack, 1 decay, 2 release
    float a = 0; int as = 2;                         // amplitude envelope
};

struct Voice
{
    bool active = false, gate = false, held = false, cut = false, fresh = false;
    int note = 60, ch = 0; float vel = 0.8f, velSm = 0.8f; uint32_t age = 0;
    float pitch = 60, target = 60, uniDet = 0, uniGain = 1, uniPan = 0;
    float press = 0, bend = 0, brilX = 0, levelX = 0, resoX = 0, vibX = 0, mixX = 0;    // smoothed Expr
    float hit = 0;                                   // 1 at the key hit, falls in a quarter of a second
    float bendHit = 0;
    uint32_t idle = 0;
    LayerEnv e[2];
    float dTune[2] = {0, 0}, dCut[2] = {0, 0}, dRes[2] = {0, 0}, dTime[2] = {1, 1}, dLvl[2] = {1, 1}, dPw[2] = {0, 0};
    float walk[2] = {0, 0}, walkTo[2] = {0, 0};
    float zero[2] = {0, 0}, swing[2] = {0, 0};   // where each layer's lowest partial starts to fall; which way it sways
    float meter = 0;
};

// A value that moves in a straight line across one tick.
struct Ramp
{
    V cur = {0, 0, 0, 0}, step = {0, 0, 0, 0};
    float to[4] = {0, 0, 0, 0};
    void aim() { const V t = V{to[0], to[1], to[2], to[3]}; step = (t - cur) * splat(1.0f / kOs); }
    void land() { cur = V{to[0], to[1], to[2], to[3]}; }
    void snap(int lane) { cur[lane] = to[lane]; }
};

struct Quad
{
    V phase = {0.1f, 0.37f, 0.61f, 0.83f};
    V h1 = {0, 0, 0, 0}, h2 = {0, 0, 0, 0}, hb = {0, 0, 0, 0}, l1 = {0, 0, 0, 0}, l2 = {0, 0, 0, 0}, lb = {0, 0, 0, 0};
    V ha = {1, 1, 1, 1}, la = {1, 1, 1, 1};          // 1 / (1 + g (g + k)), kept by Newton steps
    U4 rnd = {0x1234567u, 0x89ABCDEu, 0x3C6EF372u, 0xA54FF53Au};
    float inc[4] = {0.001f, 0.001f, 0.001f, 0.001f};
    float saw[4] = {0, 0, 0, 0}, sq[4] = {0, 0, 0, 0}, noise[4] = {0, 0, 0, 0};
    Ramp pw, hg, hk, lg, lk, vcf, sine, amp, panL, panR;

    void clearLane(int n) { h1[n] = h2[n] = hb[n] = l1[n] = l2[n] = lb[n] = 0.0f; }

    void render(V* outL, V* outR, float drv, float vdrv)
    {
        const V one = splat(1.0f), two = splat(2.0f), zero = splat(0.0f);
        const V vi = V{inc[0], inc[1], inc[2], inc[3]};
        const V ri = one / vi;
        const V vsaw = V{saw[0], saw[1], saw[2], saw[3]}, vsq = V{sq[0], sq[1], sq[2], sq[3]};
        const V vno = V{noise[0], noise[1], noise[2], noise[3]};
        const V d = splat(drv), id = splat(1.0f / drv), vd = splat(vdrv), ivd = splat(1.0f / vdrv);
        const V lim = splat(1.5f), nlim = splat(-1.5f), cub = splat(4.0f / 27.0f);
        const V knl = splat(0.030f), cap = splat(9.0f);
        Ramp *all[] = {&pw, &hg, &hk, &lg, &lk, &vcf, &sine, &amp, &panL, &panR};
        for (Ramp* r : all) r->aim();
        V t = phase, xh1 = h1, xh2 = h2, xhb = hb, xl1 = l1, xl2 = l2, xlb = lb, xha = ha, xla = la;
        // Exact divisions once a tick; one Newton step a sample follows the ramp from here.
        xha = one / (one + hg.cur * (hg.cur + hk.cur + knl * vminv(xhb * xhb, cap)));
        xla = one / (one + lg.cur * (lg.cur + lk.cur + knl * vminv(xlb * xlb, cap)));
        V vpw = pw.cur, vhg = hg.cur, vhk = hk.cur, vlg = lg.cur, vlk = lk.cur, vv = vcf.cur, vs = sine.cur,
          va = amp.cur, pl = panL.cur, pr = panR.cur;
        U4 r = rnd;
        for (int n = 0; n < kOs; ++n)
        {
            // --- the oscillator core and its wave shaper. PolyBLEP: a parabola on each side of every jump.
            t += vi;
            t -= (V)((t >= one) & (I4)one);
            const V a0 = vmaxv(one - t * ri, zero), b0 = vmaxv(one + (t - one) * ri, zero);
            const V blep0 = b0 * b0 - a0 * a0;
            V t1 = t - vpw;
            const I4 below = t1 < zero;
            const V level = vsel(below, -one, one);
            t1 += (V)(below & (I4)one);
            const V a1 = vmaxv(one - t1 * ri, zero), b1 = vmaxv(one + (t1 - one) * ri, zero);
            const V blep1 = b1 * b1 - a1 * a1;
            const V sawv = two * t - one - blep0;
            const V sqv = level - blep0 + blep1 - (one - two * vpw);
            const V tri = one - splat(4.0f) * vmaxv(t - splat(0.5f), splat(0.5f) - t);        // sine from the triangle
            const V tr2 = tri * tri;
            const V sinv = tri * (splat(1.5706268f) + tr2 * (splat(-0.6432292f) + tr2 * splat(0.0727102f)));
            r ^= r << 13; r ^= r >> 17; r ^= r << 5;
            const V nz = (V)((r >> 9) | U4{0x40000000u, 0x40000000u, 0x40000000u, 0x40000000u}) - splat(3.0f);
            V x = vsaw * sawv + vsq * sqv + vno * nz;
            // --- mixer stage: bends when saw, square and noise pile up
            x = vmaxv(vminv(x * d, lim), nlim);
            x = (x - x * x * x * cub) * id;
            // --- high-pass, then low-pass. Trapezoidal state-variable filters; the ring is held back when it gets loud,
            //     as the originals never quite sing on their own.
            {
                const V k = vhk + knl * vminv(xhb * xhb, cap);
                const V den = one + vhg * (vhg + k);
                xha = xha * (two - den * xha);
                const V v3 = x - xh2;
                const V v1 = xha * (xh1 + vhg * v3);
                const V v2 = xh2 + vhg * v1;
                xh1 = two * v1 - xh1; xh2 = two * v2 - xh2; xhb = v1;
                x = x - k * v1 - v2;
            }
            {
                const V k = vlk + knl * vminv(xlb * xlb, cap);
                const V den = one + vlg * (vlg + k);
                xla = xla * (two - den * xla);
                const V v3 = x - xl2;
                const V v1 = xla * (xl1 + vlg * v3);
                const V v2 = xl2 + vlg * v1;
                xl1 = two * v1 - xl1; xl2 = two * v2 - xl2; xlb = v1;
                x = v2;
            }
            // --- VCA: filtered sound and the plain sine meet here
            x = (x * vv + sinv * vs) * vd;
            x = vmaxv(vminv(x, lim), nlim);
            x = (x - x * x * x * cub) * ivd * va;
            outL[n] += x * pl; outR[n] += x * pr;
            vpw += pw.step; vhg += hg.step; vhk += hk.step; vlg += lg.step; vlk += lk.step;
            vv += vcf.step; vs += sine.step; va += amp.step; pl += panL.step; pr += panR.step;
        }
        phase = t; h1 = xh1; h2 = xh2; hb = xhb; l1 = xl1; l2 = xl2; lb = xlb; ha = xha; la = xla; rnd = r;
        for (Ramp* q : all) q->land();
    }
};

// 2:1 decimator: a 47-tap half-band low-pass (every second tap is zero).
struct Decimator
{
    static constexpr int kHalf = 12;
    float c[kHalf]; float z[128]; int w = 0;
    Decimator()
    {
        for (int i = 0; i < kHalf; ++i)
        {
            const double n = 2 * i + 1, x = n / 24.0;
            const double win = 0.42 + 0.5 * std::cos(3.14159265358979 * x) + 0.08 * std::cos(2 * 3.14159265358979 * x);
            c[i] = (float)(std::sin(0.5 * 3.14159265358979 * n) / (3.14159265358979 * n) * win);
        }
        double s = 0.5; for (float v : c) s += 2.0 * v;
        for (float& v : c) v = (float)(v / s);
        mid = (float)(0.5 / s);
        clear();
    }
    void clear() { std::memset(z, 0, sizeof z); w = 0; }
    float mid;
    float push(float a, float b)
    {
        put(a); put(b);
        const float* p = z + ((w - 48) & 63);          // 47 newest samples start at p + 1
        float y = mid * p[24];
        for (int i = 0; i < kHalf; ++i) y += c[i] * (p[24 - (2 * i + 1)] + p[24 + (2 * i + 1)]);
        return y;
    }
private:
    void put(float x) { z[w] = x; z[w + 64] = x; w = (w + 1) & 63; }
};

// ---------------------------------------------------------------------------------------------------------------------
class Engine
{
public:
    Voice v[kVoices];
    float ringX = 0;            // extra ring modulation from the player, 0..1
    float maxPress = 0;

    Engine() { build(); reset(); }

    void reset()
    {
        for (int i = 0; i < kVoices; ++i)
        {
            Voice n = v[i];
            v[i] = Voice();
            for (int k = 0; k < 2; ++k)
            { v[i].dTune[k] = n.dTune[k]; v[i].dCut[k] = n.dCut[k]; v[i].dRes[k] = n.dRes[k]; v[i].dTime[k] = n.dTime[k];
              v[i].dLvl[k] = n.dLvl[k]; v[i].dPw[k] = n.dPw[k]; }
        }
        for (int i = 0; i < 4; ++i) { const U4 r = seed_[i]; q_[i] = Quad(); q_[i].rnd = r; }
        decL_.clear(); decR_.clear();
        next_ = 0; age_ = ticks_ = 0; subPh_ = 0; pwmPh_[0] = 0; pwmPh_[1] = 0.33f; ringPh_ = 0; ringE_ = 0; ringUp_ = false;
        ringF_ = 80; ringM_ = 0; subVal_ = subSm_ = 0; rnd_.seed(0x51ED270Bu); lastPitch_ = 60; soloN_ = 0; ringX = maxPress = 0; snap_ = true;
    }

    // ----- keys ------------------------------------------------------------------------------------------------------
    void noteOn(int note, float vel, int ch, const Expr& ex, const Ctl& c)
    {
        if (c.susMode == 1)                                 // Sustain II: a new note ends the ones only ringing on
            for (Voice& x : v) if (x.active && !x.gate && !x.held) x.cut = true;
        ringUp_ = true; ringE_ = 0.0f;
        if (c.voiceMode >= 3) { soloOn(note, vel, ch, ex, c); return; }
        if (c.voiceMode == 2)
        {
            // Unison: four circuits a note, two notes.
            const bool busy0 = v[0].active && v[0].gate, busy1 = v[4].active && v[4].gate;
            int bank = (busy0 && !busy1) ? 1 : (busy1 && !busy0) ? 0 : (v[0].age <= v[4].age ? 0 : 1);
            if (v[0].active && v[0].note == note && v[0].ch == ch) bank = 0;
            else if (v[4].active && v[4].note == note && v[4].ch == ch) bank = 1;
            static const float det[4] = {-1.0f, 0.38f, -0.33f, 1.0f}, pan[4] = {-0.9f, 0.3f, -0.3f, 0.9f};
            ++age_;
            for (int i = 0; i < 4; ++i)
                start(bank * 4 + i, note, vel, ch, ex, c, false, det[i] * c.uni * 0.28f, 0.56f, pan[i]);
            return;
        }
        ++age_; soloN_ = 0;
        start(assign(note, ch, c.voiceMode == 1 ? 4 : kVoices), note, vel, ch, ex, c, false, 0.0f, 1.0f, 0.0f);
    }

    void noteOff(int note, int ch, bool matchCh, bool pedal, const Ctl& c)
    {
        if (c.voiceMode >= 3) { soloOff(note, ch, matchCh, pedal, c); return; }
        for (Voice& x : v)
            if (x.active && x.gate && x.note == note && (!matchCh || x.ch == ch)) letGo(x, pedal);
    }

    void pedalUp() { for (Voice& x : v) if (x.held) { x.held = false; release(x); } }
    void allOff() { soloN_ = 0; for (Voice& x : v) { x.held = false; if (x.gate) { x.gate = false; } release(x); } }

    // ----- one tick of sound: kTick samples --------------------------------------------------------------------------
    void tick(const Ctl& c, const Expr* ex, float* L, float* R)
    {
        follow(c);
        control(s_, ex);
        V aL[kOs], aR[kOs];
        const V z = splat(0.0f);
        for (int n = 0; n < kOs; ++n) aL[n] = aR[n] = z;
        for (int g = 0; g < 4; ++g)
        {
            if (!v[2 * g].active && !v[2 * g + 1].active) continue;
            q_[g].render(aL, aR, s_.drv, s_.vdrv);
        }
        // Ring modulator: one sine for the whole instrument, with its own attack / decay on the speed.
        if (ringUp_) { ringE_ += (1.25f - ringE_) * c.ringA; if (ringE_ >= 1.0f) { ringE_ = 1.0f; ringUp_ = false; } }
        else ringE_ -= ringE_ * c.ringD;
        const float f1 = clampf(c.ringSpd * fexp2(c.ringDep * ringE_), 0.5f, 9000.0f);
        const float m1 = clampf(c.ringMod + ringX, 0.0f, 1.0f);
        const float df = (f1 - ringF_) / kOs, dm = (m1 - ringM_) / kOs;
        const bool ring = m1 > 0.0005f || ringM_ > 0.0005f;
        const float w = 0.5f / c.sr;
        float oL[kOs], oR[kOs];
        for (int n = 0; n < kOs; ++n)
        {
            float l = aL[n][0] + aL[n][1] + aL[n][2] + aL[n][3], r = aR[n][0] + aR[n][1] + aR[n][2] + aR[n][3];
            if (ring)
            {
                ringF_ += df; ringM_ += dm; ringPh_ += ringF_ * w; if (ringPh_ >= 1.0f) ringPh_ -= 1.0f;
                const float g = 1.0f - ringM_ + 1.3f * ringM_ * fsin1(ringPh_);
                l *= g; r *= g;
            }
            oL[n] = l; oR[n] = r;
        }
        ringF_ = f1; ringM_ = m1;
        for (int n = 0; n < kTick; ++n)
        {
            L[n] = decL_.push(oL[2 * n], oL[2 * n + 1]);
            R[n] = decR_.push(oR[2 * n], oR[2 * n + 1]);
        }
        // Circuits whose sound has gone are free again.
        for (Voice& x : v)
        {
            if (!x.active) { if (x.idle < 0x7FFFFFFFu) ++x.idle; continue; }
            if (x.e[0].a < 5e-5f && x.e[1].a < 5e-5f && x.e[0].as != 0 && x.e[1].as != 0) { x.active = x.held = false; x.idle = 0; x.meter = 0; x.cut = false; }
        }
    }

private:
    Ctl s_; bool snap_ = true;          // the controls, following the parameters smoothly
    Quad q_[4];
    U4 seed_[4];
    Decimator decL_, decR_;
    Rng rnd_;
    int next_ = 0; uint32_t age_ = 0, ticks_ = 0;
    float subPh_ = 0, subVal_ = 0, subSm_ = 0, pwmPh_[2] = {0, 0.33f};
    float ringPh_ = 0, ringE_ = 0, ringF_ = 80, ringM_ = 0; bool ringUp_ = false;
    float lastPitch_ = 60;
    struct Key { int note, ch; float vel; } solo_[16]; int soloN_ = 0;

    // The spread between circuits: fixed when the plugin is made, the same in every instance, so a song sounds the same
    // the next day. (On the instrument it is trimmer positions and part tolerances.)
    void build()
    {
        Rng r; r.seed(0x1977C580u);
        for (Voice& x : v)
            for (int k = 0; k < 2; ++k)
            {
                x.dTune[k] = 0.075f * r.bi(); x.dCut[k] = 0.34f * r.bi(); x.dRes[k] = 0.09f * r.bi();
                x.dTime[k] = 1.0f + 0.24f * r.bi(); x.dLvl[k] = 1.0f + 0.16f * r.bi(); x.dPw[k] = 0.035f * r.bi();
            }
        // Centre the tuning so the whole instrument is not sharp or flat.
        float m = 0; for (Voice& x : v) m += x.dTune[0] + x.dTune[1];
        for (Voice& x : v) { x.dTune[0] -= m / 16; x.dTune[1] -= m / 16; }
        for (int i = 0; i < 4; ++i) seed_[i] = U4{r.next() | 1u, r.next() | 1u, r.next() | 1u, r.next() | 1u};
    }

    int assign(int note, int ch, int limit)
    {
        for (int i = 0; i < limit; ++i) if (v[i].active && v[i].note == note && v[i].ch == ch && !v[i].gate) return i;
        for (int k = 0; k < limit; ++k) { const int i = (next_ + k) % limit; if (!v[i].active) { next_ = i + 1; return i; } }
        int best = -1; float q = 1e9f;                      // all busy: the quietest one that was let go, else the oldest
        for (int i = 0; i < limit; ++i)
            if (!v[i].gate && !v[i].held) { const float a = std::max(v[i].e[0].a, v[i].e[1].a); if (a < q) { q = a; best = i; } }
        if (best < 0) { uint32_t o = 0xFFFFFFFFu; for (int i = 0; i < limit; ++i) if (v[i].age < o) { o = v[i].age; best = i; } }
        next_ = best + 1;
        return best;
    }

    void start(int i, int note, float vel, int ch, const Expr& ex, const Ctl& c, bool slur, float uniDet, float uniGain, float uniPan)
    {
        Voice& x = v[i];
        const bool was = x.active;
        x.target = (float)note;
        if (c.glideStep <= 0.0f) x.pitch = x.target;         // else it slides from this circuit's own last note
        x.note = note; x.ch = ch; x.vel = vel; x.age = age_; x.gate = true; x.held = false; x.cut = false;
        x.uniDet = uniDet; x.uniGain = uniGain; x.uniPan = uniPan;
        if (slur) return;
        for (int k = 0; k < 2; ++k)
        {
            LayerEnv& e = x.e[k];
            const float il = c.l[k].il;
            if (!was) e.f = -il + (e.f + il) * std::exp(-(float)x.idle * c.dt * 3000.0f / std::max(10.0f, c.l[k].frMs));
            e.fStart = e.f; e.fs = 0; e.as = 0;
            if (!was) e.a = 0.0f;
        }
        x.hit = 1.0f; x.bendHit = 1.0f;
        if (!was)
        {
            x.active = true; x.fresh = true; x.idle = 0; x.velSm = vel;
            x.press = ex.press; x.bend = ex.bend; x.brilX = ex.bril; x.levelX = ex.level; x.resoX = ex.reso; x.vibX = ex.vib; x.mixX = ex.mix;
            q_[i / 2].clearLane(2 * (i & 1)); q_[i / 2].clearLane(2 * (i & 1) + 1);
        }
    }

    static void release(Voice& x) { for (LayerEnv& e : x.e) { e.fs = 2; e.as = 2; } }
    void letGo(Voice& x, bool pedal) { x.gate = false; if (pedal) x.held = true; else release(x); }

    void soloOn(int note, float vel, int ch, const Expr& ex, const Ctl& c)
    {
        const bool slur = c.voiceMode == 4 && soloN_ > 0 && v[0].active;
        if (soloN_ == 16) { for (int i = 1; i < 16; ++i) solo_[i - 1] = solo_[i]; soloN_ = 15; }
        solo_[soloN_++] = {note, ch, vel};
        ++age_;
        start(0, note, vel, ch, ex, c, slur, 0.0f, 1.0f, 0.0f);
    }
    void soloOff(int note, int ch, bool matchCh, bool pedal, const Ctl& c)
    {
        for (int i = soloN_ - 1; i >= 0; --i)
            if (solo_[i].note == note && (!matchCh || solo_[i].ch == ch))
            { for (int j = i + 1; j < soloN_; ++j) solo_[j - 1] = solo_[j]; --soloN_; break; }
        if (soloN_ > 0)
        {
            const Key k = solo_[soloN_ - 1];
            if (k.note != v[0].note || k.ch != v[0].ch) { ++age_; start(0, k.note, k.vel, k.ch, Expr(), c, true, 0.0f, 1.0f, 0.0f); }
        }
        else for (Voice& x : v) if (x.active && x.gate) letGo(x, pedal);
    }

    // A turned knob or a moved slider arrives in steps, once a block. The audible ones glide over about 8 ms.
    void follow(const Ctl& c)
    {
        bool busy = false;
        for (const Voice& x : v) busy = busy || x.active;
        const Ctl old = s_;
        s_ = c;
        if (snap_ || !busy) { snap_ = false; return; }
        const float k = std::min(1.0f, c.dt / 0.008f);
        auto g = [k](float& to, float from) { to = from + (to - from) * k; };
        static constexpr float LayerCtl::* kL[] = {&LayerCtl::pw, &LayerCtl::sq, &LayerCtl::saw, &LayerCtl::noise, &LayerCtl::hp,
            &LayerCtl::lp, &LayerCtl::rh, &LayerCtl::rl, &LayerCtl::vcf, &LayerCtl::sine, &LayerCtl::lvl, &LayerCtl::pwm};
        for (int n = 0; n < 2; ++n) for (auto m : kL) g(s_.l[n].*m, old.l[n].*m);
        static constexpr float Ctl::* kC[] = {&Ctl::detune, &Ctl::mixA, &Ctl::mixB, &Ctl::bril, &Ctl::reso, &Ctl::kbl, &Ctl::kbh,
            &Ctl::kll, &Ctl::klh, &Ctl::subVco, &Ctl::subVcf, &Ctl::subVca, &Ctl::drift, &Ctl::spread, &Ctl::lpan, &Ctl::tune,
            &Ctl::drv, &Ctl::vdrv};
        for (auto m : kC) g(s_.*m, old.*m);
    }

    // The point in a layer's cycle where its lowest partial starts to fall (0 for a plain saw): the wave mix, then what the two
    // filters do to it, then the sine that goes round them. All cutoffs are log2(Hz).
    static float fallsAt(const LayerCtl& l, float pw, float pitch, float hp, float lp, float hk, float lk)
    {
        const float turn = fsin1(pw), co = fsin1(pw + 0.25f);
        float a = -0.6366f * (l.saw + l.sq * (1.0f - co)), b = -0.6366f * l.sq * turn;       // a sin + b cos
        auto over = [&](float re, float im) { const float m = 1.0f / (re * re + im * im), x = (a * re + b * im) * m; b = (b * re - a * im) * m; a = x; };
        const float h = fexp2(clampf(pitch - hp, -9.0f, 9.0f)), g = fexp2(clampf(pitch - lp, -9.0f, 9.0f));
        a *= -h * h; b *= -h * h;
        over(1.0f - h * h, hk * h);
        over(1.0f - g * g, lk * g);
        a *= l.vcf; b = b * l.vcf - l.sine;
        return a * a + b * b < 1e-12f ? 0.0f : 0.5f - 0.1591549f * std::atan2(b, a);
    }

    // Two oscillators on one pitch, half a cycle apart, lose their lowest partial, and a low note beats so slowly that it stays
    // lost. So a note out of silence starts with Layer II in step with Layer I, and the four circuits of Unison close together ...
    static constexpr float kApart[4] = {0.0f, 0.10f, -0.10f, 0.05f};
    float phaseOf(int i, int k) const { return q_[i / 2].phase[2 * (i & 1) + k]; }
    void setPhase(int i, int k, float to) { q_[i / 2].phase[2 * (i & 1) + k] = wrap01(to); }
    float& incOf(int i, int k) { return q_[i / 2].inc[2 * (i & 1) + k]; }
    void line(int i, Voice& x, const Ctl& c)
    {
        const int first = i & ~3;
        x.swing[0] = x.swing[1] = 0.0f;
        if (c.voiceMode == 2 && i != first) setPhase(i, 0, phaseOf(first, 0) + kApart[i & 3]);
        if (std::fabs(incOf(i, 1) - incOf(i, 0)) < 0.03f * incOf(i, 0)) setPhase(i, 1, phaseOf(i, 0) - x.zero[0] + x.zero[1]);
    }
    // ... and below 200 Hz they sway to and fro within a fifth of a cycle instead of drifting right round: the upper harmonics
    // still beat, the lowest one stays. In Unison the first circuit is then the anchor, on the true pitch (see control()).
    // Layers more than 25 cents apart are meant to beat, and are left alone.
    void hold(int i, Voice& x, const Ctl& c)
    {
        const int first = i & ~3;
        if (c.voiceMode == 2 && i != first && v[first].active)
            sway(x.swing[0], incOf(first, 0), incOf(i, 0), phaseOf(i, 0) - phaseOf(first, 0) - kApart[i & 3], c.sr, 0.022f);
        sway(x.swing[1], incOf(i, 0), incOf(i, 1), phaseOf(i, 1) - x.zero[1] - phaseOf(i, 0) + x.zero[0], c.sr, 0.0146f);
    }
    static void sway(float& way, float even, float& inc, float e, float sr, float widest)
    {
        const float apart = inc - even;
        if (even * 2.0f * sr > 200.0f || std::fabs(apart) > widest * even) { way = 0.0f; return; }
        e -= std::floor(e + 0.5f);
        if (way == 0.0f) way = apart < 0.0f ? -1.0f : 1.0f;
        if (e > 0.18f) way = -1.0f; else if (e < -0.18f) way = 1.0f;
        inc = even + way * (std::fabs(e) > 0.25f ? std::max(0.0095f * even, std::fabs(apart)) : std::fabs(apart));
    }

    void control(const Ctl& c, const Expr* ex)
    {
        ++ticks_;
        // The sub oscillator is one for the whole instrument; pressure (the strongest finger) can speed it up.
        subPh_ += std::min(200.0f, c.subRate * fexp2(3.0f * c.tSpd * maxPress)) * c.dt;
        const bool wrapped = subPh_ >= 1.0f;
        subPh_ = wrap01(subPh_);
        switch (c.subFn)
        {
            case 0: subVal_ = fsin1(subPh_); break;
            case 1: subVal_ = 1.0f - 2.0f * subPh_; break;
            case 2: subVal_ = 2.0f * subPh_ - 1.0f; break;
            case 3: subVal_ = subPh_ < 0.5f ? 1.0f : -1.0f; break;
            case 4: subVal_ = rnd_.bi(); break;
            default: if (wrapped) subVal_ = rnd_.bi(); break;
        }
        subSm_ += (subVal_ - subSm_) * std::min(1.0f, c.dt / 0.0009f);       // rounds the corners: no ticks
        const float lfo = subSm_;
        float pwmv[2];
        for (int k = 0; k < 2; ++k) { pwmPh_[k] = wrap01(pwmPh_[k] + c.l[k].pwmRate * c.dt); pwmv[k] = fsin1(pwmPh_[k]); }
        const float sm = std::min(1.0f, c.dt / 0.012f), smb = std::min(1.0f, c.dt / 0.004f);
        const float hitDn = c.dt / 0.25f, bendDn = c.dt / 0.055f, walkSm = c.dt / 1.6f;

        for (int i = 0; i < kVoices; ++i)
        {
            Voice& x = v[i];
            if (!x.active) continue;
            const Expr& e = ex[i];
            x.press += (e.press - x.press) * sm; x.bend += (e.bend - x.bend) * smb;
            x.brilX += (e.bril - x.brilX) * sm; x.levelX += (e.level - x.levelX) * sm; x.resoX += (e.reso - x.resoX) * sm;
            x.vibX += (e.vib - x.vibX) * sm; x.mixX += (e.mix - x.mixX) * sm;
            x.velSm += (x.vel - x.velSm) * smb;
            x.hit -= x.hit * hitDn; x.bendHit -= x.bendHit * bendDn;
            if (c.glideStep > 0.0f)
            {
                const float d = x.target - x.pitch;
                x.pitch = std::fabs(d) <= c.glideStep ? x.target : x.pitch + (d > 0 ? c.glideStep : -c.glideStep);
            }
            else x.pitch = x.target;
            const float key = c.gliss ? std::floor(x.pitch + 0.5f) : x.pitch;
            const float pos = clampf((x.pitch - 60.0f) / 30.0f, -1.2f, 1.2f);
            const float kbB = 3.0f * (pos > 0 ? c.kbh * pos : -c.kbl * pos);
            const float kbL = 12.0f * (pos > 0 ? c.klh * pos : -c.kll * pos);
            const float pr = x.press * (0.55f + 0.45f * x.press);
            const float vib = clampf(c.subVco + c.tVco * pr + x.vibX, 0.0f, 1.2f);
            const float bendSemi = x.bend + lfo * 12.0f * vib * vib * vib - 1.6f * c.tBend * x.vel * x.bendHit;
            const float velB = 3.5f * x.vel * std::sqrt(x.vel) * (0.65f + 0.35f * x.hit);
            const float subF = lfo * 3.5f * clampf(c.subVcf + c.tVcf * pr, 0.0f, 1.2f);
            const float subA = 1.0f - 0.5f * c.subVca * (1.0f - lfo);
            const float mixB = clampf(x.mixX, -1.0f, 1.0f);
            const float side = (i & 1) ? -1.0f : 1.0f;            // mirror every second circuit: chords stay centred
            static const float kPan[kVoices] = {-1.0f, 1.0f, 0.5f, -0.5f, -0.75f, 0.75f, 0.25f, -0.25f};

            Quad& q = q_[i / 2];
            float loud = 0.0f;
            for (int k = 0; k < 2; ++k)
            {
                const LayerCtl& l = c.l[k];
                LayerEnv& en = x.e[k];
                const int n = 2 * (i & 1) + k;
                const float dr = c.drift, tm = clampf(1.0f + (x.dTime[k] - 1.0f) * dr, 0.5f, 1.5f);
                // --- envelopes
                if (en.fs == 0)
                {
                    const float to = en.fStart + (l.al - en.fStart) * 1.25f;
                    en.f += (to - en.f) * std::min(1.0f, l.cfa * tm);
                    if ((l.al >= en.fStart && en.f >= l.al - 1e-4f) || (l.al < en.fStart && en.f <= l.al + 1e-4f)) { en.f = l.al; en.fs = 1; }
                }
                else if (en.fs == 1) en.f -= en.f * std::min(1.0f, l.cfd * tm);
                else en.f += (-l.il - en.f) * std::min(1.0f, l.cfr * tm);
                if (en.as == 0) { en.a += (1.3f - en.a) * std::min(1.0f, l.caa * tm); if (en.a >= 1.0f) { en.a = 1.0f; en.as = 1; } }
                else if (en.as == 1) en.a += (l.as - en.a) * std::min(1.0f, l.cad * tm);
                else en.a -= en.a * (x.cut ? std::max(l.car, std::min(1.0f, c.dt / 0.014f)) : l.car);
                // --- slow wander of each oscillator, a few cents
                if (rnd_.next() < 4000000u) x.walkTo[k] = 0.055f * rnd_.bi();
                x.walk[k] += (x.walkTo[k] - x.walk[k]) * walkSm;
                // --- oscillator
                const float centre = key + l.feet + c.tune + bendSemi;
                const float own = c.voiceMode == 2 && (i & 3) == 0 ? clampf((centre - 55.4f) * 0.25f, 0.0f, 1.0f) : 1.0f;   // the anchor: 200 Hz up
                const float semi = centre + x.uniDet * own + (k ? c.detune : 0.0f) + (x.dTune[k] + x.walk[k]) * dr;
                const float hz = 440.0f * fexp2((semi - 69.0f) * (1.0f / 12.0f));
                q.inc[n] = clampf(hz * 0.5f / c.sr, 1e-6f, 0.22f);
                q.saw[n] = l.saw; q.sq[n] = l.sq; q.noise[n] = l.noise;
                q.pw.to[n] = clampf(l.pw + 0.42f * l.pwm * pwmv[k] + x.dPw[k] * dr, 0.04f, 0.96f);
                // --- filters: everything below moves both of them
                const float move = (x.pitch - 60.0f) * (1.0f / 12.0f) + en.f + c.bril + kbB + l.ib * velB + l.ab * 4.0f * pr + x.brilX + subF;
                const float hp = clampf(l.hp + std::min(move, 6.0f) + x.dCut[k] * dr * 0.6f, 1.8f, 14.2f);
                const float lp = clampf(l.lp + move + x.dCut[k] * dr, 4.3f, 14.28f);
                const float w = 3.14159265f / (2.0f * c.sr);
                q.hg.to[n] = ftan(std::min(fexp2(hp) * w, 0.754f));
                q.lg.to[n] = ftan(std::min(fexp2(lp) * w, 0.754f));
                const float rg = c.reso + x.resoX;
                q.hk.to[n] = 1.0f / (0.65f * fexp2(4.0f * clampf(l.rh + rg + x.dRes[k] * dr * l.rh, 0.0f, 1.1f)));
                q.lk.to[n] = 1.0f / (0.65f * fexp2(4.0f * clampf(l.rl + rg + x.dRes[k] * dr * l.rl, 0.0f, 1.1f)));
                const float ahead = en.fs == 0 ? l.al - en.f : 0.0f;          // while the envelope rises: where it is going
                if (x.fresh || (((int)ticks_ + i) & 7) == 0)
                    x.zero[k] = fallsAt(l, clampf(l.pw + x.dPw[k] * dr, 0.04f, 0.96f), (semi - 69.0f) * (1.0f / 12.0f) + 8.78136f,
                                        clampf(hp + ahead, 1.8f, 14.2f), clampf(lp + ahead, 4.3f, 14.28f), q.hk.to[n], q.lk.to[n]);
                // --- VCA
                q.vcf.to[n] = l.vcf; q.sine.to[n] = l.sine;
                const float db = l.iv * 24.0f * (x.velSm - 0.787f) + l.av * 12.0f * pr + kbL + x.levelX;
                const float mg = k ? c.mixB * (1.0f + std::min(0.0f, mixB)) : c.mixA * (1.0f - std::max(0.0f, mixB));
                const float amp = std::min(6.0f, en.a * l.lvl * fexp2(db * (1.0f / 6.0206f)) * subA * mg * (1.0f + (x.dLvl[k] - 1.0f) * dr) * x.uniGain);
                q.amp.to[n] = amp;
                loud = std::max(loud, amp);
                const float wide = clampf((x.pitch + l.feet - 38.0f) * (1.0f / 24.0f), 0.12f, 1.0f);      // bass stays in the middle
                const float pan = wide * clampf(kPan[i] * c.spread * 0.85f * (x.uniGain < 1.0f ? 0.0f : 1.0f) + x.uniPan * c.spread
                                         + (k ? 1.0f : -1.0f) * side * c.lpan * 0.9f * (c.voiceMode >= 3 ? 0.0f : 1.0f), -1.0f, 1.0f)
                                  * (c.voiceMode >= 3 ? 0.0f : 1.0f);
                q.panL.to[n] = fsin1(0.125f * (1.0f - pan)); q.panR.to[n] = fsin1(0.125f * (1.0f + pan));
                if (x.fresh)
                {
                    q.pw.snap(n); q.hg.snap(n); q.hk.snap(n); q.lg.snap(n); q.lk.snap(n); q.vcf.snap(n); q.sine.snap(n);
                    q.panL.snap(n); q.panR.snap(n); q.amp.cur[n] = 0.0f;
                }
            }
            if (x.fresh) line(i, x, c);
            hold(i, x, c);
            x.fresh = false;
            x.meter = loud;
        }
        // Circuits that are off keep silent lanes.
        for (int i = 0; i < kVoices; ++i)
            if (!v[i].active) { q_[i / 2].amp.to[2 * (i & 1)] = 0.0f; q_[i / 2].amp.to[2 * (i & 1) + 1] = 0.0f; }
    }
};

} // namespace bz
