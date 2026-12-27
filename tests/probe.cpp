// Sound and behaviour checks for GreasyCratez Bladez. It runs the real plugin class, not a copy of its loop.
//
//   probe                 all checks (PASS / FAIL lines, exit code = failures);  --part N = only that part
//   probe --level I N     measures every Nth program from I (tools/level.py turns that into trims)
//   probe --wav DIR I N   renders demo phrases
//   probe --tones    one line of measurements for every tone selector
#include "mpc_plugin.h"
#define GC_PLUGIN_ENTRY(x)
#include "../src/Bladez.cpp"

#include <chrono>
#include <complex>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using mpc::MidiEvent;
typedef std::vector<float> Buf;

struct Rig
{
    std::unique_ptr<Bladez> p{new Bladez()};
    int block = 128; double sr = 44100;
    std::vector<MidiEvent> q; long now = 0; Buf L, R;
    Rig() { p->prepare(sr, 512); }
    void prog(int i) { p->setProgram(i); p->reset(); }
    void put(int i, float v) { p->set(i, v); }
    void dry() { put(k_hmix, 0); put(k_emix, 0); put(k_cmode, 0); }
    void send(MidiEvent e) { e.sampleOffset = 0; q.push_back(e); }
    void on(int n, int v = 100, int ch = 0) { send(MidiEvent::noteOn(ch, n, v)); }
    void off(int n, int ch = 0) { send(MidiEvent::noteOff(ch, n)); }
    void raw(int s, int a, int b) { MidiEvent e; e.size = 3; e.data[0] = (uint8_t)s; e.data[1] = (uint8_t)a; e.data[2] = (uint8_t)b; send(e); }
    void run(double sec) { runN((long)(sec * sr)); }
    void runN(long n)
    {
        while (n > 0)
        {
            const int k = (int)std::min<long>(n, block);
            const size_t at = L.size(); L.resize(at + k); R.resize(at + k);
            float* o[2] = {&L[at], &R[at]};
            mpc::ProcessContext c; c.outputs = o; c.numOutputs = 2; c.numFrames = k; c.sampleRate = sr;
            c.midi = q.data(); c.numMidiEvents = (int)q.size();
            c.transport.bpm = 120; c.transport.tempoValid = true;
            p->process(c); q.clear(); n -= k;
        }
    }
    void clear() { L.clear(); R.clear(); }
};

static double rms(const Buf& b, size_t a = 0, size_t e = (size_t)-1)
{ e = std::min(e, b.size()); double s = 0; for (size_t i = a; i < e; ++i) s += (double)b[i] * b[i]; return std::sqrt(s / std::max<size_t>(1, e - a)); }
static double peak(const Buf& b) { double m = 0; for (float x : b) m = std::max(m, (double)std::fabs(x)); return m; }
static double db(double x) { return 20 * std::log10(std::max(1e-9, x)); }
static bool finite(const Buf& b) { for (float x : b) if (!std::isfinite(x)) return false; return true; }

static std::vector<double> spectrum(const Buf& b, size_t at, size_t n = 32768)      // magnitudes, Blackman-Harris
{
    std::vector<std::complex<double>> a(n);
    for (size_t i = 0; i < n; ++i)
    {
        const double t = 2 * M_PI * i / n, w = 0.35875 - 0.48829 * cos(t) + 0.14128 * cos(2 * t) - 0.01168 * cos(3 * t);
        a[i] = (at + i < b.size() ? b[at + i] : 0) * w;
    }
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> wl = std::polar(1.0, -2 * M_PI / len);
        for (size_t i = 0; i < n; i += len) { std::complex<double> w = 1; for (size_t k = 0; k < len / 2; ++k, w *= wl) { auto u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; } }
    }
    std::vector<double> m(n / 2); for (size_t i = 0; i < n / 2; ++i) m[i] = std::abs(a[i]); return m;
}
static double centroid(const Buf& b, size_t at, size_t n = 8192)
{ auto m = spectrum(b, at, n); double s = 0, t = 0; for (size_t i = 2; i < m.size(); ++i) { s += m[i] * i; t += m[i]; } return t > 0 ? s / t * 44100 / n : 0; }
static double peakHz(const Buf& b, size_t at, double sr = 44100)
{ const size_t n = 32768; auto m = spectrum(b, at, n); size_t k = 2; for (size_t i = 2; i + 1 < m.size(); ++i) if (m[i] > m[k]) k = i;
  const double a = std::log(m[k - 1] + 1e-12), c = std::log(m[k] + 1e-12), d = std::log(m[k + 1] + 1e-12); return (k + 0.5 * (a - d) / (a - 2 * c + d)) * sr / n; }

static void wav(const std::string& path, const Buf& L, const Buf& R)
{
    std::ofstream f(path, std::ios::binary);
    auto w4 = [&](uint32_t v) { f.write((char*)&v, 4); }; auto w2 = [&](uint16_t v) { f.write((char*)&v, 2); };
    const uint32_t n = (uint32_t)L.size() * 4;
    f.write("RIFF", 4); w4(36 + n); f.write("WAVEfmt ", 8); w4(16); w2(1); w2(2); w4(44100); w4(176400); w2(4); w2(16); f.write("data", 4); w4(n);
    for (size_t i = 0; i < L.size(); ++i) { w2((uint16_t)(int16_t)(clampf(L[i], -1, 1) * 32767)); w2((uint16_t)(int16_t)(clampf(R[i], -1, 1) * 32767)); }
}

static int fails = 0, only = 0;
static bool part(int n) { return only == 0 || only == n; }
constexpr int kParts = 11;
static void check(bool ok, const char* fmt, double a = 0, double b = 0)
{ char t[256]; std::snprintf(t, sizeof t, fmt, a, b); std::printf("%s: %s\n", ok ? "PASS" : "FAIL", t); if (!ok) ++fails; }

// One plain layer, everything else out of the way.
static void bare(Rig& r)
{
    r.dry(); r.put(k_drift, 0); r.put(k_spread, 0); r.put(k_lpan, 0); r.put(k_mix, 0); r.put(k_drive, 0); r.put(k_volume, 0); r.put(k_tvco, 0);
    r.put(k_a_hpf, 8); r.put(k_a_lpf, 20000); r.put(k_a_resl, 0); r.put(k_a_resh, 0); r.put(k_a_il, 0); r.put(k_a_al, 0); r.put(k_a_vcf, 100); r.put(k_a_sine, 0);
    r.put(k_a_aa, 1); r.put(k_a_as, 100); r.put(k_a_ib, 0); r.put(k_a_iv, 0); r.put(k_a_ab, 0); r.put(k_a_av, 0); r.put(k_a_lvl, 60);
}

static std::vector<int> chordFor(int i)
{
    const int mode = (int)kPrograms[i].count; (void)mode;
    float vm = 0, ft = 1;
    for (int j = 0; j < kPrograms[i].count; ++j) { if (kPrograms[i].set[j].id == k_voices) vm = kPrograms[i].set[j].v; if (kPrograms[i].set[j].id == k_a_feet) ft = kPrograms[i].set[j].v; }
    if (vm >= 3) return {ft < 0.5f ? 45 : 60};
    if (vm == 2) return {ft < 0.5f ? 45 : 57};
    return {48, 60, 64, 67};
}

int main(int argc, char** argv)
{
    const std::string mode = argc > 1 ? argv[1] : "";
    const int share = argc > 2 ? std::atoi(argv[2]) : 0, of = argc > 3 ? std::atoi(argv[3]) : 1;     // work split between processes
    if (mode == "--part") only = share;
    if (mode == "--parts") { std::printf("%d\n", kParts); return 0; }
    if (mode == "--level")
    {
        for (int i = share; i < kProgramCount; i += of)
        {
            Rig r; r.prog(i); r.put(k_volume, -6);
            for (int n : chordFor(i)) r.on(n, 104);
            r.run(2.2); for (int n : chordFor(i)) r.off(n); r.run(1.0);
            double best = 0;                                                    // loudest 0.4 s
            for (size_t a = 0; a + 17640 < r.L.size(); a += 4410) best = std::max(best, std::sqrt((std::pow(rms(r.L, a, a + 17640), 2) + std::pow(rms(r.R, a, a + 17640), 2)) / 2));
            Rig t; t.prog(i); t.put(k_volume, -6);                              // hardest case: fast, full, pressed
            for (int n : chordFor(i)) t.on(n, 127);
            t.raw(0xD0, 127, 0);
            t.run(3.0);
            std::printf("%s\t%.2f\t%.3f\t%.3f\t%.0f\t%.2f\n", kPrograms[i].name, db(best), std::max(peak(r.L), peak(r.R)), std::max(peak(t.L), peak(t.R)),
                        centroid(r.L, 44100), db(rms(r.L) / std::max(1e-9, rms(r.R))));
        }
        return 0;
    }
    if (mode == "--bal")                                // where a left / right difference comes from
    {
        for (int i = share; i < kProgramCount; i += of) for (int w = 0; w < 5; ++w)
        {
            Rig r; r.prog(i); if (w == 1 || w == 4) r.put(k_hmix, 0); if (w == 2 || w == 4) r.put(k_cmode, 0); if (w == 3 || w == 4) r.put(k_emix, 0);
            for (int n : chordFor(i)) r.on(n, 104);
            r.run(4); const double all = db(rms(r.L) / rms(r.R));
            static const char* const kW[5] = {"all", "no hall", "no chorus", "no echo", "dry"};
            if (w == 0) std::printf("%-24s", kPrograms[i].name);
            std::printf("  %s %+5.1f%s", kW[w], all, w == 4 ? "\n" : "");
        }
        return 0;
    }
    if (mode == "--tones")
    {
        for (int s = 0; s < 2; ++s) for (int t = 1; t < kTones; ++t)
        {
            Rig r; r.dry(); r.put(k_mix, s ? 100.f : 0.f); r.put(k_spread, 0); r.put(k_lpan, 0);
            for (int j = 1; j < LayerCount; ++j) r.put((s ? kII : kI) + j, kTone[s][t][j]);
            r.on(60, 100); r.run(1.5); r.off(60); r.run(0.8);
            const Buf soft = r.L; Rig q; q.dry(); q.put(k_mix, s ? 100.f : 0.f); q.put(k_spread, 0); q.put(k_lpan, 0);
            for (int j = 1; j < LayerCount; ++j) q.put((s ? kII : kI) + j, kTone[s][t][j]);
            q.on(60, 100); q.run(0.6); q.raw(0xD0, 127, 0); q.run(0.9);
            std::printf("%d %-9s", s, (s ? "II" : "I"));
            for (double at : {0.02, 0.1, 0.3, 0.8, 1.2}) std::printf("  %5.1fdB %5.0fHz", db(rms(soft, (size_t)(at * 44100), (size_t)(at * 44100) + 4096)), centroid(soft, (size_t)(at * 44100), 4096));
            std::printf("  | pressed %+5.1fdB %5.0fHz\n", db(rms(q.L, 57000, 61000) / rms(soft, 57000, 61000)), centroid(q.L, 57000, 4096));
        }
        return 0;
    }
    if (mode == "--wav" && argc > 2)
    {
        const int ws = argc > 3 ? std::atoi(argv[3]) : 0, wn = argc > 4 ? std::atoi(argv[4]) : 1;
        for (int i = ws; i < kProgramCount; i += wn)
        {
            Rig r; r.prog(i); auto c = chordFor(i);
            if (c.size() > 1)
            {
                const int seq[4][4] = {{45, 57, 60, 64}, {41, 57, 60, 65}, {48, 55, 60, 64}, {43, 55, 59, 62}};
                for (auto& h : seq) { for (int n : h) r.on(n, 96); r.run(1.0); for (int k = 0; k <= 60; ++k) { r.raw(0xD0, (int)(110 * std::sin(k * M_PI / 60)), 0); r.run(0.02); } for (int n : h) r.off(n); r.run(0.05); }
            }
            else { const int b = c[0]; const int seq[8] = {0, 0, 7, 12, 10, 7, 3, 5}; for (int n : seq) { r.on(b + n, 104); r.run(0.42); r.off(b + n); r.run(0.05); } r.on(b, 110); r.run(0.6); r.raw(0xD0, 100, 0); r.run(1.2); r.off(b); }
            r.run(2.5);
            char nm[300]; std::snprintf(nm, sizeof nm, "%s/%02d %s.wav", argv[2], i + 1, kPrograms[i].name); wav(nm, r.L, r.R);
        }
        return 0;
    }

    // ----- oscillator: tuning and aliasing -----------------------------------------------------------------------------------
    if (part(1))
    {
        double worst = 0;
        for (int n : {36, 48, 60, 72, 84}) { Rig r; bare(r); r.put(k_a_vcf, 0); r.put(k_a_sine, 100); r.on(n); r.run(1.2);
            const double want = 440 * std::pow(2.0, (n - 69) / 12.0); worst = std::max(worst, std::fabs(1200 * std::log2(peakHz(r.L, 12000) / want))); }
        // The slow wander is off with Drift at 0, so this is the oscillator itself.
        check(worst < 1.0, "tuning error %.2f cents (limit 1)", worst);
        for (int sq = 0; sq < 2; ++sq) for (int n : {72, 84, 96, 103})
        {
            Rig r; bare(r); r.put(k_a_saw, sq ? 0.f : 1.f); r.put(k_a_sq, sq ? 1.f : 0.f); r.put(k_a_pw, 70); r.on(n); r.run(1.2);
            auto m = spectrum(r.L, 12000); const double f = 440 * std::pow(2.0, (n - 69) / 12.0) / (44100.0 / 32768);
            double h = 0, a = 0; for (size_t i = 40; i < m.size() * 0.72; ++i) { const double x = i / f, d = std::fabs(x - std::floor(x + 0.5)) * f; (d < 7 ? h : a) += m[i] * m[i]; }
            check(10 * std::log10(a / h) < -44, sq ? "pulse aliasing at key %.0f: %.1f dB" : "saw aliasing at key %.0f: %.1f dB", n, 10 * std::log10(a / h));
        }
    }
    // ----- filters ---------------------------------------------------------------------------------------------------------
    if (part(2))
    {
        auto level = [](int id, float hz, int id2, float hz2, float res, double at) {
            Rig r; bare(r); r.put(id, hz); r.put(id2, hz2); r.put(id == k_a_lpf ? k_a_resl : k_a_resh, res); r.put(k_a_saw, 0); r.put(k_a_noise, 70); r.on(60); r.run(4.0);
            double s = 0; int c = 0; const int lo = (int)(at * 0.93 / 5.3833), hi = (int)(at * 1.07 / 5.3833) + 1;
            for (int k = 0; k < 18; ++k) { auto m = spectrum(r.L, 8000 + k * 8192, 8192); for (int i = lo; i <= hi; ++i) { s += m[i] * m[i]; ++c; } }
            return 10 * std::log10(s / c + 1e-20); };
        const double p0 = level(k_a_lpf, 1000, k_a_hpf, 8, 0, 200), p1 = level(k_a_lpf, 1000, k_a_hpf, 8, 0, 4000), p2 = level(k_a_lpf, 1000, k_a_hpf, 8, 0, 8000);
        check(std::fabs((p1 - p2) - 12) < 2.0, "LPF slope %.1f dB per octave (12 wanted)", p1 - p2);
        check(p0 - p1 > 20, "LPF pass to 2 octaves up: %.1f dB", p0 - p1);
        const double h1 = level(k_a_hpf, 2000, k_a_lpf, 20000, 0, 500), h2 = level(k_a_hpf, 2000, k_a_lpf, 20000, 0, 250);
        check(std::fabs((h1 - h2) - 12) < 2.0, "HPF slope %.1f dB per octave (12 wanted)", h1 - h2);
        const double q = level(k_a_lpf, 1000, k_a_hpf, 8, 100, 1000) - level(k_a_lpf, 1000, k_a_hpf, 8, 100, 200);
        check(q > 9 && q < 22, "LPF peak at full resonance: %.1f dB over the pass band", q);
        Rig r; bare(r); r.put(k_a_resl, 100); r.put(k_a_resh, 100); r.put(k_reso, 100); r.put(k_a_lpf, 1000); r.put(k_a_saw, 0); r.put(k_a_vcf, 100); r.on(60); r.run(1); r.clear(); r.run(1);
        check(peak(r.L) < 1e-3, "no self-oscillation: silence with both filters at full resonance (peak %.5f)", peak(r.L));
    }
    // ----- touch ------------------------------------------------------------------------------------------------------------
    if (part(3))
    {
        Rig a, b; for (Rig* r : {&a, &b}) { r->prog(0); r->dry(); r->on(60, 90); r->run(2); }
        b.raw(0xA0, 60, 127); a.run(1); b.run(1);
        const double c0 = centroid(a.L, 110000), c1 = centroid(b.L, 110000), l = db(rms(b.L, 110000) / rms(a.L, 110000));
        check(c1 > 1.5 * c0 && l > 3, "poly pressure on program 1: brightness x%.2f, level %+.1f dB", c1 / c0, l);
        Rig c, d; c.prog(0); d.prog(0); c.dry(); d.dry(); c.on(60, 90); c.on(67, 90); d.on(60, 90); d.on(67, 90); c.run(1); d.run(1);
        d.raw(0xA0, 60, 127); c.run(1); d.run(1);
        auto e = [](Rig& r, double hz) { auto m = spectrum(r.L, 55000, 32768); double s = 0; const int k = (int)(hz / 44100 * 32768); for (int i = k - 12; i <= k + 12; ++i) s += m[i] * m[i]; return 10 * std::log10(s); };
        const double up = e(d, 261.6 * 5) - e(c, 261.6 * 5), same = e(d, 392.0 * 5) - e(c, 392.0 * 5);
        check(up > 5 && std::fabs(same) < 2.0, "poly pressure moves one key of two: %+.1f dB there, %+.1f dB on the other", up, same);
        Rig s, h; s.prog(1); h.prog(1); s.dry(); h.dry(); s.on(60, 30); h.on(60, 125); s.run(1); h.run(1);
        check(db(rms(h.L) / rms(s.L)) > 5 && centroid(h.L, 8000) > 1.3 * centroid(s.L, 8000), "velocity: %+.1f dB and x%.2f brighter", db(rms(h.L) / rms(s.L)), centroid(h.L, 8000) / centroid(s.L, 8000));
    }
    // ----- no clicks ------------------------------------------------------------------------------------------------------------
    if (part(4))
    {
        // Largest second difference of a dark, steady sound: a click stands far above it.
        auto jerk = [](const Buf& b, size_t a, size_t e) { double m = 0; for (size_t i = a + 2; i < e; ++i) m = std::max(m, std::fabs((double)b[i] - 2 * b[i - 1] + b[i - 2])); return m; };
        auto dark = [](Rig& r) { bare(r); r.put(k_a_vcf, 0); r.put(k_a_sine, 100); r.put(k_a_aa, 30); r.put(k_a_ar, 400); };
        Rig r; dark(r); r.on(48); r.run(0.6); const double base = jerk(r.L, 15000, 26000);
        r.clear(); r.off(48); r.run(0.1); r.on(48, 60); r.run(0.05); r.on(48, 127); r.run(0.3); r.off(48); r.run(0.02); r.on(48, 20); r.run(0.4);
        check(jerk(r.L, 0, r.L.size()) < 5 * base, "retrigger is smooth: %.1f x the steady wave", jerk(r.L, 0, r.L.size()) / base);
        r.clear(); r.put(k_a_lvl, 20); r.run(0.05); r.put(k_a_lvl, 100); r.put(k_detune, 40); r.run(0.05); r.put(k_volume, -12); r.run(0.1); r.put(k_mix, 50); r.run(0.1);
        check(jerk(r.L, 0, r.L.size()) < 20 * base, "moving sliders is smooth: %.1f x the steady wave", jerk(r.L, 0, r.L.size()) / base);
        Rig s; dark(s); for (int k = 0; k < 14; ++k) { s.on(48 + k); s.run(0.05); } s.clear(); s.on(70); s.run(0.05); s.on(71); s.run(0.2);
        // A stolen circuit jumps to its new pitch without a break in the wave: only the slope changes, about 130 x here.
        check(jerk(s.L, 0, s.L.size()) < 260 * base, "stealing a voice: %.1f x the steady wave", jerk(s.L, 0, s.L.size()) / base);
    }
    // ----- keys that write other controls ---------------------------------------------------------------------------------------
    if (part(5))
    {
        Rig r; r.run(2.2); r.put(k_a_feet, 3); r.put(k_tone1, 3); r.run(0.5);
        bool ok = true; for (int j = 1; j < LayerCount; ++j) { const float w = kTone[0][3][j]; ok = ok && std::fabs(r.p->get(kI + j) - w) <= 0.012f * std::fabs(w) + 0.01f; }
        check(ok && r.p->get(k_a_feet) == 3 && r.p->get(k_tone1) == 3, "tone selector fills layer I and leaves Feet alone");
        r.put(k_a_lpf, 5000); r.run(0.5); check(r.p->get(k_tone1) == 0, "moving a slider turns the selector back to Panel");
        r.put(k_tone1, 3); r.run(0.5); check(std::fabs(r.p->get(k_a_lpf) - kTone[0][3][L_lpf]) < 20, "the same tone can be picked again");
        {
            Rig t; t.run(2.2); bool every = true;                  // a Q-Link turned quickly through the list, 12 ms a tone
            for (int k = 1; k < kTones; ++k) { t.put(k_tone2, (float)k); t.run(0.012); every = every && t.p->get(k_tone2) == k && std::fabs(t.p->get(k_b_lpf) - kTone[1][k][L_lpf]) <= 0.012f * kTone[1][k][L_lpf]; }
            t.run(0.5); every = every && t.p->get(k_tone2) == kTones - 1;
            t.put(k_tone2, 4); t.run(0.02); t.put(k_tone2, (float)(kTones - 1)); t.run(0.02);
            check(every && t.p->get(k_tone2) == 4, "a tone selector follows a turning Q-Link and ignores an echo");
        }
        const float b0 = r.p->get(k_b_lpf), a0 = r.p->get(k_a_lpf); r.put(k_swap, 1); r.run(0.4);
        check(r.p->get(k_a_lpf) == b0 && r.p->get(k_b_lpf) == a0 && r.p->get(k_swap) == 0, "swap changes the layers over once");
        r.put(k_copy12, 1); r.run(0.4); check(r.p->get(k_b_lpf) == b0 && r.p->get(k_copy12) == 0, "copy I to II");
        Rig q; q.put(k_tone1, 5); q.put(k_a_lpf, 777); q.p->reset(); q.run(3); check(q.p->get(k_a_lpf) == 777.f || std::fabs(q.p->get(k_a_lpf) - 777) < 1, "loading a project never fires a selector");
        Rig z; bool same = true; z.run(2.5); for (int i = 0; i < kProgramCount; ++i) { z.prog(i); z.run(0.05); const float lp = z.p->get(k_b_lpf); z.run(2.3); same = same && lp == z.p->get(k_b_lpf); }
        check(same, "picking programs never fires a selector");
    }
    // ----- glide, ribbon, sustain, modes ------------------------------------------------------------------------------------------
    if (part(6))
    {
        Rig r; bare(r); r.put(k_a_vcf, 0); r.put(k_a_sine, 100); r.put(k_ribbon, 30); r.on(60); r.run(0.4); r.clear(); r.run(0.9);
        Rig s; bare(s); s.put(k_a_vcf, 0); s.put(k_a_sine, 100); s.on(60); s.run(0.3); s.put(k_ribbon, 40); s.run(0.2); s.clear(); s.run(0.9);
        const double c1 = 1200 * std::log2(peakHz(s.L, 0) / 261.6256); s.put(k_ribbon, 90); s.run(0.2); s.clear(); s.run(0.9);
        const double c2 = 1200 * std::log2(peakHz(s.L, 0) / 261.6256); s.put(k_ribbon, 0); s.run(0.2); s.clear(); s.run(0.9);
        const double c3 = 1200 * std::log2(peakHz(s.L, 0) / 261.6256);
        check(std::fabs(c1) < 2 && std::fabs(c2 - 663) < 6 && std::fabs(c3) < 2, "ribbon: touch is zero, about half the felt up is %.0f cents, let go is %.0f", c2, c3);
        s.put(k_ribbon, 40); s.run(0.2); s.put(k_ribbon, -10); s.run(0.2); s.clear(); s.run(0.9);
        const double d1 = 1200 * std::log2(peakHz(s.L, 0) / 261.6256);
        printf("      ribbon down about half the felt: %.0f cents\n", d1);
        check(std::fabs(d1 + 1247) < 10, "ribbon bends down, a little further than up (%.0f cents)", d1);
        s.put(k_ribbon, 0); s.run(0.2); s.put(k_ribbon, -90); s.run(0.2); s.put(k_ribbon, 90); s.run(0.2); s.clear(); s.run(0.9);
        const double u1 = 1200 * std::log2(peakHz(s.L, 0) / 261.6256);
        check(std::fabs(u1 - 1200) < 8, "ribbon stops an octave up, however far the slide (%.0f cents)", u1);
        s.put(k_ribbon, 0); s.run(0.2); s.put(k_ribbon, 90); s.run(0.2); s.put(k_ribbon, -99); s.run(1.0); s.clear(); s.run(0.9);
        check(finite(s.L) && finite(s.R) && rms(s.L) < 0.01, "ribbon dives out of hearing over the whole strip (%.1f dB)", db(rms(s.L)));
        s.put(k_ribbon, 0); s.run(0.3); s.clear(); s.run(0.9);
        const double b1 = 1200 * std::log2(peakHz(s.L, 0) / 261.6256);
        check(std::fabs(b1) < 2, "ribbon comes back from the dive in tune (%.0f cents)", b1);
        s.put(k_ribbon, 60); s.run(0.2); s.put(k_ribbon, -100); s.run(0.4); s.clear(); s.run(0.9);   // what the MPC sends on lift
        const double l1 = 1200 * std::log2(peakHz(s.L, 0) / 261.6256);
        check(std::fabs(l1) < 2 && std::fabs(s.p->get(k_ribbon)) < 0.01f, "ribbon lifted: in tune (%.0f cents), value back in the middle (%.2f)", l1, (double)s.p->get(k_ribbon));
        s.put(k_ribbon, -45); s.run(0.2); s.put(k_ribbon, 45.5f); s.run(0.2); s.clear(); s.run(0.9);
        const double w1 = 1200 * std::log2(peakHz(s.L, 0) / 261.6256);
        check(std::fabs(w1 - 1200) < 8, "ribbon: one length of the felt up is the whole range (%.0f cents)", w1);
        s.put(k_ribbon, 0); s.run(0.3); s.put(k_ribbon, 45); s.run(0.2); s.put(k_ribbon, -45.5f); s.run(1.0); s.clear(); s.run(0.9);
        check(finite(s.L) && rms(s.L) < 0.01, "ribbon: one length of the felt down is the whole dive (%.1f dB)", db(rms(s.L)));
        s.put(k_ribbon, 0); s.run(0.3);
        for (int m = 0; m < 5; ++m)
        {
            Rig t; t.dry(); t.put(k_voices, (float)m); t.put(k_gtime, m & 1 ? 0.5f : 0.f); t.run(0.1);
            for (int k = 0; k < 40; ++k) { t.on(48 + (k * 7) % 25, 90); t.run(0.03); if (k % 3) t.off(48 + (k * 7) % 25); }
            for (int n = 48; n < 73; ++n) t.off(n);
            t.run(6); t.clear(); t.run(0.3);
            check(peak(t.L) < 2e-4, "voice mode %.0f: no hanging notes", m);
        }
        Rig u; u.raw(0xB0, 64, 127); u.on(60); u.run(0.1); u.off(60); u.run(1); const double held = rms(u.L, 40000); u.raw(0xB0, 64, 0); u.run(8); u.clear(); u.run(0.2);
        check(held > 0.01 && peak(u.L) < 1e-3, "hold pedal holds and lets go");
    }
    // ----- the same whatever the block size -----------------------------------------------------------------------------------------
    if (part(7))
    {
        Buf ref; bool ok = true;
        for (int b : {512, 128, 32, 480})
        {
            Rig r; r.block = b; r.prog(0); r.on(48); r.on(55); r.on(64); r.runN(15360); r.off(48); r.runN(15360);
            if (ref.empty()) ref = r.L; else { double e = 0; for (size_t i = 0; i < ref.size(); ++i) e = std::max(e, (double)std::fabs(ref[i] - r.L[i])); ok = ok && e < 1e-6; }
        }
        check(ok, "identical output with blocks of 512, 128, 32 and 480");
    }
    // ----- programs -------------------------------------------------------------------------------------------------------------------
    if (part(8))
    {
        double lo = 99, hi = -99, pk = 0, bal = 0; bool fin = true; std::string who;
        for (int i = 0; i < kProgramCount; ++i)
        {
            Rig r; r.prog(i); for (int n : chordFor(i)) r.on(n, 104); r.run(2.2); for (int n : chordFor(i)) r.off(n); r.run(1);
            double best = 0; for (size_t a = 0; a + 17640 < r.L.size(); a += 4410) best = std::max(best, std::sqrt((std::pow(rms(r.L, a, a + 17640), 2) + std::pow(rms(r.R, a, a + 17640), 2)) / 2));
            Rig t; t.prog(i); for (int n : chordFor(i)) t.on(n, 127); t.raw(0xD0, 127, 0); t.run(2.0);
            lo = std::min(lo, db(best)); hi = std::max(hi, db(best)); pk = std::max({pk, peak(t.L), peak(t.R)});
            const double bl = db(rms(r.L) / rms(r.R)); if (std::fabs(bl) > std::fabs(bal)) { bal = bl; who = kPrograms[i].name; }
            fin = fin && finite(r.L) && finite(t.R);
        }
        check(fin, "every program gives finite sound");
        check(hi - lo < 4.0, "program levels %.1f to %.1f dB RMS", lo, hi);
        check(pk < 0.985, "highest peak, hard chord with full pressure: %.3f", pk);
        check(std::fabs(bal) < 2.0, ("worst left/right balance %+.1f dB (" + who + ")").c_str(), bal);
    }
    // ----- fuzz -----------------------------------------------------------------------------------------------------------------------
    if (part(9))
    {
        Rig r; Rng g; g.seed(4242); double pk = 0; bool ok = true;
        for (int k = 0; k < 6000; ++k)
        {
            const int i = (int)(g.next() % (uint32_t)(kLive + 12)); const int id = i < kLive ? i : i + kLiveCount;
            if (id < r.p->numParams()) r.p->setNormalised(id, (g.bi() + 1) * 0.5f);
            if (k % 3 == 0) r.on((int)(g.next() % 128), 1 + (int)(g.next() % 127), (int)(g.next() % 16));
            if (k % 4 == 0) r.off((int)(g.next() % 128), (int)(g.next() % 16));
            if (k % 5 == 0) r.raw((int)(0xA0 + 0x10 * (g.next() % 5)), (int)(g.next() % 128), (int)(g.next() % 128));
            r.block = 1 + (int)(g.next() % 512); r.runN(r.block); pk = std::max({pk, peak(r.L), peak(r.R)}); ok = ok && finite(r.L) && finite(r.R); r.clear();
        }
        check(ok && pk < 1.0, "6000 random moves: finite, peak %.3f", pk);
    }
    // ----- low end: two layers, or four circuits, on one low note must never cancel (tools/low_end.py measures every program) -----
    if (part(10))
    {
        auto low = [](const Buf& b, double at, double hz) {                    // the lowest partial over 0.3 s
            const size_t n = 13230, s = (size_t)(at * 44100); std::complex<double> z = 0; double w = 0;
            for (size_t i = 0; i < n && s + i < b.size(); ++i) { const double h = 0.5 - 0.5 * std::cos(2 * M_PI * i / n); w += h; z += h * (double)b[s + i] * std::polar(1.0, -2 * M_PI * hz * i / 44100); }
            return db(2 * std::abs(z) / w); };
        for (int key : {28, 36, 45, 52})
        {
            const double hz = 440 * std::pow(2.0, (key - 69) / 12.0); double note = 99, held = 99;
            Buf got[3], hold[3];
            for (int w = 0; w < 3; ++w)                                        // both layers, I alone, II alone
            {
                auto set = [&](Rig& r) { r.prog(62); r.dry(); if (w == 1) r.put(k_b_lvl, 0); if (w == 2) r.put(k_a_lvl, 0); };
                Rig r; set(r); for (int k = 0; k < 16; ++k) { r.on(key, 104); r.run(0.4); r.off(key); r.run(0.45); } got[w] = r.L;
                Rig h; set(h); h.on(key, 104); h.run(12); hold[w] = h.L;
            }
            for (int k = 0; k < 16; ++k) { const double t = 0.85 * k + 0.05; note = std::min(note, low(got[0], t, hz) - std::max(low(got[1], t, hz), low(got[2], t, hz))); }
            for (double t = 0.2; t < 11.5; t += 0.1) held = std::min(held, low(hold[0], t, hz) - std::max(low(hold[1], t, hz), low(hold[2], t, hz)));
            check(note > 0 && held > 0, ("two layers at key " + std::to_string(key) + ": the lowest partial gains %.1f dB on the worst of 16 notes, %.1f dB at the worst moment of 12 s").c_str(), note, held);
        }
        double off = 0;
        for (int key : {31, 40, 52, 60}) for (float det : {30.f, 100.f})
        {
            Rig r; bare(r); r.put(k_voices, 2); r.put(k_uni, det); r.on(key); r.run(12); double m = 0; const double hz = 440 * std::pow(2.0, (key - 69) / 12.0);
            if (key < 55) for (int k = 0; k < 14; ++k) m += 1200 * std::log2(peakHz(r.L, 8000 + 34000 * k) / hz) / 14;
            off = std::max(off, std::fabs(m));
        }
        check(off < 4.0, "Unison stays on pitch down low: %.1f cents off on average (limit 4)", off);
    }
    // ----- cost ------------------------------------------------------------------------------------------------------------------------
    if (part(11))
    {
        Rig r; r.prog(0); for (int k = 0; k < 8; ++k) r.on(48 + 3 * k); r.run(0.5); r.clear();
        const auto t0 = std::chrono::steady_clock::now(); r.run(10); const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        Rig q; q.prog(0); q.run(1); const auto t1 = std::chrono::steady_clock::now(); q.run(10); const double s2 = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
        std::printf("COST: 8 notes, 16 layers, all effects: %.2f %% of one PC core; silent %.3f %%\n", s * 10, s2 * 10);
    }
    std::printf(fails ? "%d FAILED\n" : "ALL PASS\n", fails);
    return fails;
}
