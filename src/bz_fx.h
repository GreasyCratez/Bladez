// bz_fx.h - what the sound goes through after the voices: chorus / tremolo, tape echo, hall, width and output.
//
// SPDX-License-Identifier: MIT
//
//   chorus / tremolo (delay-line, as in the original: chorus 0.5..5 Hz, tremolo 5..20 Hz, stereo) -> tape echo -> hall -> out
//
// The original had only the first of these. The echo and the long, moving hall are what its famous records put behind it.
#pragma once
#include "bz_engine.h"

#include <vector>

namespace bz {

struct FxCtl
{
    int cmode = 1; float cspd = 1, cdep = 0;
    float emix = 0, etime = 20000, efb = 0, etone = 0.5f;
    float hmix = 0, htime = 3, htone = 0.5f, hpre = 0;
    float width = 1, vol = 0.5f;
};

inline void deriveFx(const Patch& p, FxCtl& f, float sr, float bpm)
{
    auto pc = [&](int i) { return p[(size_t)i] * 0.01f; };
    auto pick = [&](int i, int n) { return std::min(n - 1, std::max(0, (int)std::floor(p[(size_t)i] + 0.5f))); };
    static const float beats[7] = {0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
    f.cmode = pick(k_cmode, 3);
    f.cspd = f.cmode == 2 ? 5.0f * std::pow(4.0f, pc(k_cspd)) : 0.5f * std::pow(10.0f, pc(k_cspd));
    f.cdep = f.cmode ? pc(k_cdep) : 0.0f;
    f.emix = pc(k_emix); f.efb = pc(k_efb); f.etone = pc(k_etone);
    f.etime = clampf(beats[pick(k_etime, 7)] * 60.0f / bpm * sr, 200.0f, 260000.0f);
    // A long hall stores more sound than a short one: turn it down by about as much, so Hall means the same at any time.
    f.htime = p[k_htime]; f.hmix = pc(k_hmix) * std::pow(3.0f / f.htime, 0.42f); f.htone = pc(k_htone); f.hpre = p[k_hpre] * 0.001f * sr;
    f.width = pc(k_width);
    f.vol = std::pow(10.0f, p[k_volume] / 20.0f);
}

class Fx
{
public:
    Fx() : cl_(kChoN, 0.0f), el_(kEchoN, 0.0f), er_(kEchoN, 0.0f), pl_(kPreN, 0.0f), pr_(kPreN, 0.0f), line_(8 * kLineN, 0.0f), ap_(8 * kApN, 0.0f) {}

    // Only for a reset (resume, project load, program pick), never while playing on.
    void clear(float sr)
    {
        sr_ = sr;
        std::fill(cl_.begin(), cl_.end(), 0.0f); std::fill(el_.begin(), el_.end(), 0.0f); std::fill(er_.begin(), er_.end(), 0.0f);
        std::fill(pl_.begin(), pl_.end(), 0.0f); std::fill(pr_.begin(), pr_.end(), 0.0f);
        std::fill(line_.begin(), line_.end(), 0.0f); std::fill(ap_.begin(), ap_.end(), 0.0f);
        cw_ = ew_ = pw_ = lw_ = aw_ = 0; clp_[0] = clp_[1] = clp_[2] = 0; cph_ = 0; cph2_ = 0; et_ = 0; elp_[0] = elp_[1] = ehp_[0] = ehp_[1] = 0;
        for (int i = 0; i < 8; ++i) { damp_[i] = low_[i] = 0; hph_[i] = 0.125f * (float)i; }
        hp_[0] = hp_[1] = 0; first_ = true; wow_ = 0; dcx_[0] = dcx_[1] = dcy_[0] = dcy_[1] = 0;
    }

    void process(float* L, float* R, int n, const FxCtl& f)
    {
        if (first_) { cur_ = f; et_ = f.etime; choWet_ = wetOf(f); first_ = false; }
        chorus(L, R, n, f);
        echo(L, R, n, f);
        hall(L, R, n, f);
        // --- width, volume, a safety bend above -3 dBFS and nothing below it
        const float dv = (f.vol - cur_.vol) * std::min(1.0f, (float)n / (0.012f * sr_)) / (float)n, dw = (f.width - cur_.width) * 0.06f / (float)n;
        const float dc = 1.0f - 30.0f / sr_;
        for (int i = 0; i < n; ++i)
        {
            cur_.vol += dv; cur_.width += dw;
            const float m = 0.5f * (L[i] + R[i]), s = 0.5f * (L[i] - R[i]) * cur_.width;
            L[i] = knee(dcBlock(m + s, 0, dc) * cur_.vol); R[i] = knee(dcBlock(m - s, 1, dc) * cur_.vol);
        }
    }

private:
    static constexpr int kChoN = 4096, kEchoN = 262144, kPreN = 32768, kLineN = 16384, kApN = 2048;
    std::vector<float> cl_, el_, er_, pl_, pr_, line_, ap_;
    FxCtl cur_; bool first_ = true;
    float sr_ = 44100.0f;
    int cw_ = 0, ew_ = 0, pw_ = 0, lw_ = 0, aw_ = 0;
    float clp_[3] = {0, 0, 0}, cph_ = 0, cph2_ = 0, choWet_ = 0, choAm_ = 0;
    float et_ = 0, elp_[2] = {0, 0}, ehp_[2] = {0, 0}, wow_ = 0;
    float damp_[8], low_[8], hph_[8], hp_[2] = {0, 0};
    float dcx_[2] = {0, 0}, dcy_[2] = {0, 0};

    float dcBlock(float x, int c, float r) { const float y = x - dcx_[c] + r * dcy_[c]; dcx_[c] = x; dcy_[c] = y; return y; }

    static float knee(float x)
    {
        const float a = std::fabs(x);
        if (a <= 0.7f) return x;
        const float o = (a - 0.7f) * (1.0f / 0.28f);
        const float y = 0.7f + 0.28f * o / (1.0f + o);
        return x < 0 ? -y : y;
    }
    static float wetOf(const FxCtl& f) { return f.cmode ? std::min(1.0f, f.cdep * 3.0f) : 0.0f; }
    static float read(const std::vector<float>& b, int mask, int base, float d)      // linear, d samples back
    {
        const int i = (int)d; const float fr = d - (float)i;
        const float a = b[(size_t)((base - i) & mask)], c = b[(size_t)((base - i - 1) & mask)];
        return a + (c - a) * fr;
    }

    void chorus(float* L, float* R, int n, const FxCtl& f)
    {
        const float wetTo = wetOf(f);
        cur_.cdep += (f.cdep - cur_.cdep) * 0.05f;
        if (wetTo < 1e-4f && choWet_ < 1e-4f)
        {
            for (int i = 0; i < n; ++i) { cl_[(size_t)cw_] = 0.5f * (L[i] + R[i]); cw_ = (cw_ + 1) & (kChoN - 1); }
            choWet_ = 0; return;
        }
        const bool trem = f.cmode == 2;
        const float inc = f.cspd / sr_, base = 0.0052f * sr_;
        const float dep = (trem ? 0.00035f : 0.0021f / std::sqrt(std::max(0.5f, f.cspd))) * cur_.cdep * sr_;
        const float dep2 = trem ? 0.0f : 0.00022f * cur_.cdep * sr_;
        const float amTo = trem ? 0.85f * cur_.cdep : 0.0f;
        const float lp = 1.0f - std::exp(-6.2832f * 9000.0f / sr_);
        const float dw = (wetTo - choWet_) * 0.05f / (float)n, da = (amTo - choAm_) * 0.05f / (float)n;
        for (int i = 0; i < n; ++i)
        {
            cl_[(size_t)cw_] = 0.5f * (L[i] + R[i]);
            cph_ += inc; if (cph_ >= 1.0f) cph_ -= 1.0f;
            cph2_ += 6.1f / sr_; if (cph2_ >= 1.0f) cph2_ -= 1.0f;
            float t[3];
            for (int k = 0; k < 3; ++k)
            {
                const float o = (float)k * (1.0f / 3.0f);
                const float s = read(cl_, kChoN - 1, cw_, base + dep * fsin1(cph_ + o) + dep2 * fsin1(cph2_ + o));
                clp_[k] += (s - clp_[k]) * lp; t[k] = clp_[k];
            }
            choWet_ += dw; choAm_ += da;
            const float am = choAm_ * fsin1(cph_);
            const float w = choWet_, dry = 1.0f - 0.36f * w, g = 0.40f * w;
            float l = L[i] * dry + g * (t[0] + t[1] * 0.75f), r = R[i] * dry + g * (t[2] + t[1] * 0.75f);
            const float mk = 1.0f + 0.15f * choAm_;
            L[i] = l * (1.0f + am) * mk; R[i] = r * (1.0f - am) * mk;
            cw_ = (cw_ + 1) & (kChoN - 1);
        }
    }

    void echo(float* L, float* R, int n, const FxCtl& f)
    {
        const float dm = (f.emix - cur_.emix) * 0.05f / (float)n;
        cur_.efb += (f.efb - cur_.efb) * 0.05f;
        const float lp = 1.0f - std::exp(-6.2832f * (900.0f * std::pow(11.0f, f.etone)) / sr_), hp = 1.0f - std::exp(-6.2832f * 110.0f / sr_);
        const float slew = 1.0f - std::exp(-(float)1.0f / (0.12f * sr_));
        for (int i = 0; i < n; ++i)
        {
            et_ += (f.etime - et_) * slew;
            wow_ += 0.55f / sr_; if (wow_ >= 1.0f) wow_ -= 1.0f;
            const float d = std::max(4.0f, et_ + 0.00045f * sr_ * fsin1(wow_));
            float a = read(el_, kEchoN - 1, ew_, d), b = read(er_, kEchoN - 1, ew_, d + 0.011f * sr_);
            elp_[0] += (a - elp_[0]) * lp; elp_[1] += (b - elp_[1]) * lp;
            ehp_[0] += (elp_[0] - ehp_[0]) * hp; ehp_[1] += (elp_[1] - ehp_[1]) * hp;
            a = elp_[0] - ehp_[0]; b = elp_[1] - ehp_[1];
            const float fa = 0.65f * a + 0.35f * b, fb = 0.65f * b + 0.35f * a;
            el_[(size_t)((ew_ + 1) & (kEchoN - 1))] = tape(L[i] + fa * cur_.efb);
            er_[(size_t)((ew_ + 1) & (kEchoN - 1))] = tape(R[i] + fb * cur_.efb);
            ew_ = (ew_ + 1) & (kEchoN - 1);
            cur_.emix += dm;
            L[i] += a * cur_.emix; R[i] += b * cur_.emix;
        }
    }
    static float tape(float x) { x = clampf(x * 0.7f, -1.5f, 1.5f); return (x - x * x * x * (4.0f / 27.0f)) * (1.0f / 0.7f); }

    float allpass(int k, int len, float x, float g)
    {
        float* b = &ap_[(size_t)(k * kApN)];
        const float d = b[(aw_ - len) & (kApN - 1)];
        const float y = d - g * x;
        b[aw_] = x + g * y;
        return y;
    }

    // Eight delay lines feeding each other through a Hadamard matrix, every one slowly moving, bass ringing longer than the top.
    void hall(float* L, float* R, int n, const FxCtl& f)
    {
        const float k = sr_ / 44100.0f;
        static const int len0[8] = {1499, 1723, 1933, 2203, 2557, 2851, 3181, 3571};
        static const int apL[4] = {142, 379, 107, 277}, apR[4] = {151, 367, 113, 293};
        static const float rate[8] = {0.31f, 0.47f, 0.59f, 0.71f, 0.37f, 0.53f, 0.67f, 0.83f};
        float len[8], g[8], inc[8];
        for (int i = 0; i < 8; ++i)
        {
            len[i] = (float)len0[i] * k;
            g[i] = fexp2(-9.96578f * len[i] / (sr_ * clampf(f.htime, 0.2f, 30.0f)));
            inc[i] = rate[i] / sr_;
        }
        int al[4], ar[4];
        for (int i = 0; i < 4; ++i) { al[i] = std::min(kApN - 1, (int)((float)apL[i] * k)); ar[i] = std::min(kApN - 1, (int)((float)apR[i] * k)); }
        const float fc = 1500.0f * std::pow(9.0f, f.htone);
        const float dmp = 1.0f - std::exp(-6.2832f * fc / sr_), lo = 1.0f - std::exp(-6.2832f * 260.0f / sr_), hp = 1.0f - std::exp(-6.2832f * 70.0f / sr_);
        const float md = 9.0f * k, dm = (f.hmix - cur_.hmix) * 0.05f / (float)n;
        const int pre = std::min(kPreN - 2, (int)f.hpre);
        for (int i = 0; i < n; ++i)
        {
            pl_[(size_t)pw_] = L[i]; pr_[(size_t)pw_] = R[i];
            float x = pl_[(size_t)((pw_ - pre) & (kPreN - 1))], y = pr_[(size_t)((pw_ - pre) & (kPreN - 1))];
            pw_ = (pw_ + 1) & (kPreN - 1);
            hp_[0] += (x - hp_[0]) * hp; x -= hp_[0]; hp_[1] += (y - hp_[1]) * hp; y -= hp_[1];
            for (int j = 0; j < 4; ++j) { x = allpass(j, al[j], x, j < 2 ? 0.72f : 0.62f); y = allpass(4 + j, ar[j], y, j < 2 ? 0.72f : 0.62f); }
            aw_ = (aw_ + 1) & (kApN - 1);
            float s[8];
            for (int j = 0; j < 8; ++j)
            {
                hph_[j] += inc[j]; if (hph_[j] >= 1.0f) hph_[j] -= 1.0f;
                const float d = len[j] + md * fsin1(hph_[j]);
                const int di = (int)d; const float fr = d - (float)di;
                const float* b = &line_[(size_t)(j * kLineN)];
                const float a0 = b[(lw_ - di) & (kLineN - 1)], a1 = b[(lw_ - di - 1) & (kLineN - 1)];
                const float t = a0 + (a1 - a0) * fr;
                damp_[j] += (t - damp_[j]) * dmp;
                low_[j] += (damp_[j] - low_[j]) * lo;
                // The bass bonus is a share of what each pass loses, so no setting can make the loop grow.
                s[j] = damp_[j] * g[j] + low_[j] * (1.0f - g[j]) * 0.28f * g[j];
            }
            // Both sides hear all eight lines at the same weight, with signs that have nothing in common: wide and never lopsided.
            const float wl = 0.77f * (s[0] + s[1] - s[2] + s[3] - s[4] - s[5] + s[6] - s[7]);
            const float wr = 0.77f * (s[0] - s[1] - s[2] - s[3] + s[4] - s[5] - s[6] - s[7]);
            float h[8];
            for (int j = 0; j < 4; ++j) { h[j] = s[j] + s[j + 4]; h[j + 4] = s[j] - s[j + 4]; }
            for (int b = 0; b < 8; b += 4)
            { const float p0 = h[b] + h[b + 2], p1 = h[b + 1] + h[b + 3], p2 = h[b] - h[b + 2], p3 = h[b + 1] - h[b + 3];
              h[b] = p0 + p1; h[b + 1] = p0 - p1; h[b + 2] = p2 + p3; h[b + 3] = p2 - p3; }
            for (int j = 0; j < 8; ++j) line_[(size_t)(j * kLineN + lw_)] = h[j] * 0.35355339f + ((j & 1) ? y : x) * ((j & 2) ? -0.35f : 0.35f);
            lw_ = (lw_ + 1) & (kLineN - 1);
            cur_.hmix += dm;
            L[i] += wl * cur_.hmix; R[i] += wr * cur_.hmix;
        }
    }
};

} // namespace bz
