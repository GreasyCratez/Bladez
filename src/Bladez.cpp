// GreasyCratez Bladez - dual-layer, touch-sensitive polysynth for Akai MPC standalone.
//
// SPDX-License-Identifier: MIT
//
// Signal flow:
//   MIDI (standard, poly aftertouch or MPE)
//     -> 8 voice circuits, given out in turn, each slightly different from the next
//          Layer I  : oscillator (saw / pulse + PWM / noise) -> HPF -> LPF -> VCF mix, + unfiltered sine -> VCA --+
//          Layer II : the same again, detuned                                                       -> VCA --+-- pan
//     -> ring modulator (2x oversampled up to here) -> chorus / tremolo -> tape echo -> hall -> width -> volume -> soft limit
//
//   Touch, per note: velocity (Init sliders) and pressure (After sliders) each go to brightness and level, per layer.
//   The sub oscillator is shared by all notes; pressure can speed it up and deepen it.
//
// Files: bz_params.h (generated contract, tools/panel.py), bz_engine.h (voices), bz_fx.h (effects),
//        bz_bank.h (tone selectors and programs, tools/bank.py). Numbers and sources: docs/DESIGN.md.
// Parameter 0 is Volume. The MPE parameters are appended last by enableMpe().
#include "bz_engine.h"
#include "bz_fx.h"
#include "bz_bank.h"
#include "dsp/mpe.h"
#include "mpc_cc_map.h"
#include "gc_preset_report.h"

#include <atomic>
#include <cstdio>

using namespace bz;

class Bladez : public mpc::Plugin
{
    Engine engine_;
    Fx fx_;
    Ctl ctl_;
    FxCtl fxc_;
    Patch last_{};
    float lastBpm_ = 0.0f;
    bool stale_ = true;

    mpc::dsp::MpeInput mpeIn_;
    mpc::CcMap ccMap_;
    std::atomic<bool> clearReq_{true};
    float sr_ = 44100.0f;

    // Sound is made kTick samples at a time, whatever the block size.
    float bufL_[kTick]{}, bufR_[kTick]{};
    int bufPos_ = kTick;
    int silent_ = 0;                                // samples since anything was heard; long silence costs nothing

    // Standard MIDI state
    float bend_ = 0, wheel_ = 0, chanAt_ = 0, polyAt_[128]{}, pedal_ = 1;
    bool hold_ = false;

    // Ribbon: where the finger landed is zero, like the original's
    float ribVal_ = 0, ribRef_ = 0, ribBend_ = 0;
    int ribZero_ = 0, ribStill_ = 0;
    int ribHome_ = 0;                               // samples until the strip's centre is reported a second time

    // Things that write other parameters: tone selectors, copy, swap
    int tone_[2]{}, toneWas_[2]{};
    int quiet_ = 0, lock_ = 0;
    bool dirty_[Count]{};
    int dirtyNext_ = -1;

    int liveClock_ = 0, liveShown_[kLiveCount]{};

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name = "Bladez";
        info.vendor = "GreasyCratez";
        info.isInstrument = true;
        info.uniqueId = MPC_FOURCC('B', 'l', 'd', 'z');
        info.version = 2040; // 0.2.4
        info.numInputs = 0;
        info.numOutputs = 2;
        info.tailSamples = 882000;
        return info;
    }

    int pick(int i) const { return (int)std::floor(get(i) + 0.5f); }

    // ----- the player ------------------------------------------------------------------------------------------------
    static void send(Expr& e, float& ring, int dest, float v)       // MPE press / slide destinations, in enableMpe() order
    {
        switch (dest)
        {
            case 0: e.press += v; break;
            case 1: e.bril += 3.0f * v; break;
            case 2: e.level += 12.0f * v; break;
            case 3: e.reso += 0.6f * v; break;
            case 4: e.vib += 0.55f * std::max(0.0f, v); break;
            case 5: ring = std::max(ring, v); break;
            case 6: e.mix += v; break;
            default: e.bend += 2.0f * v; break;
        }
    }

    void exprFor(int ch, int note, bool gets, const mpc::MpeSettings& ms, const mpc::MpePerformance& pf, const Patch& p, Expr& e, float& ring) const
    {
        e = Expr();
        const float range = p[k_bend];
        const int wheelTo = (int)(p[k_wheel] + 0.5f);
        e.bend = ribBend_;
        if (ms.enabled)
        {
            e.bend += mpeIn_.bendSemitones(ch) + mpeIn_.masterBend() * range;
            if (pf.pressOn) send(e, ring, pf.pressDest, std::max(mpeIn_.pressure(ch), mpeIn_.masterPressure()) * pf.pressDepth);
            if (pf.slideOn) send(e, ring, pf.slideDest, (mpeIn_.slide(ch) - mpc::dsp::MpeInput::kSlideNeutral) * 2.0f * pf.slideDepth);
        }
        else
        {
            e.bend += bend_ * range;
            e.press = std::max(polyAt_[note & 127], gets ? chanAt_ : 0.0f);
        }
        if (wheelTo == 0) e.vib += 0.55f * wheel_;
        else if (wheelTo == 1) e.press = std::max(e.press, gets ? wheel_ : 0.0f);
        else if (wheelTo == 2) e.bril += 3.5f * wheel_;
        else ring = std::max(ring, wheel_);
        if (pedal_ < 0.999f)
        {
            e.level += std::max(-70.0f, 40.0f * 0.30103f * std::log2(std::max(1e-3f, pedal_)));
            if (p[k_pedal] >= 0.5f) e.bril -= 3.5f * (1.0f - pedal_);
        }
        e.press = clampf(e.press, 0.0f, 1.0f);
        e.reso = clampf(e.reso, -1.0f, 1.0f);
        e.bril = clampf(e.bril, -8.0f, 8.0f);
    }

    // Channel aftertouch has one value for all keys: "Pressure To" picks who gets it.
    int pressOwner(int to) const
    {
        int best = -1;
        for (int i = 0; i < kVoices; ++i)
        {
            const Voice& x = engine_.v[i];
            if (!x.active || !x.gate) continue;
            if (best < 0 || (to == 1 ? x.age > engine_.v[best].age : x.note > engine_.v[best].note)) best = i;
        }
        return best;
    }

    void handleMidi(const mpc::MidiEvent& e, const mpc::MpeSettings& ms, const mpc::MpePerformance& pf, const Patch& p)
    {
        if (mpeIn_.handle(e)) return;
        if (ccMap_.handle(*this, e)) return;
        const int ch = e.channel();
        if (e.isNoteOn())
        {
            float v = (float)e.velocity() / 127.0f;
            const int curve = (int)(p[k_vel] + 0.5f);
            if (curve == 0) v = std::sqrt(v); else if (curve == 2) v = v * std::sqrt(v);
            polyAt_[e.note() & 127] = 0.0f;
            if (ribVal_ != 0.0f && ribStill_ > (int)sr_)          // a ribbon left somewhere must not detune the next phrase
            {
                bool any = false;
                for (const Voice& x : engine_.v) any = any || x.active;
                if (!any) { ribRef_ = ribVal_; ribBend_ = 0.0f; }
            }
            Expr ex; float ring = 0.0f;
            exprFor(ch, e.note(), true, ms, pf, p, ex, ring);
            engine_.noteOn(e.note(), v, ch, ex, ctl_);
            silent_ = 0;
        }
        else if (e.isNoteOff()) engine_.noteOff(e.note(), ch, ms.enabled, hold_, ctl_);
        else if (e.isAllNotesOff()) { hold_ = false; engine_.allOff(); }
        else if (e.isPitchBend()) bend_ = clampf((float)e.pitchBend() / 8191.0f, -1.0f, 1.0f);
        else if (e.status() == 0xD0) chanAt_ = (float)e.data[1] / 127.0f;
        else if (e.status() == 0xA0) polyAt_[e.data[1] & 127] = (float)e.data[2] / 127.0f;
        else if (e.isController())
        {
            const float v = (float)e.controllerValue() / 127.0f;
            if (e.controller() == 1) wheel_ = v;
            else if (e.controller() == 11) pedal_ = v;
            else if (e.controller() == 64)
            {
                const bool on = v >= 0.5f;
                if (hold_ && !on) engine_.pedalUp();
                hold_ = on;
            }
        }
    }

    // How far the value moves over one length of the felt: 200 * felt / touch travel (make_skin.py, RIBBON_TRAVEL).
    static constexpr float kRibbonFull = 90.5f;

    void ribbon(float v, float range, int n)
    {
        // Lifting the finger: the MPC's ResetOnGestureEnd drops the strip to its far left end, not to the middle. So the
        // far left end means "let go": take it as zero and put the value back in the middle ourselves. The strip's touch area is
        // wider than the felt (make_skin.py), so that a slide on the felt never gets to that end.
        if (v <= -99.95f) { v = 0.0f; if (ribHome_ <= 0) { ribHome_ = (int)(0.06f * sr_); reportRibbon(0.02f); } }
        if (std::fabs(v) < 0.05f) v = 0.0f;
        if (v == ribVal_) ribStill_ = std::min(ribStill_ + n, 1 << 28);
        else { if (ribVal_ == 0.0f && ribZero_ <= 0) ribRef_ = v; ribVal_ = v; ribStill_ = 0; }
        if (v != 0.0f)
        {
            // Lopsided, like the original: up stops at Ribbon Range (the whole length of the felt reaches it). Down starts at
            // the same rate, then dives away, so that by the whole length until the oscillators all but stop (-150 semitones is a fraction of a hertz).
            const float x = clampf((v - ribRef_) / kRibbonFull, -2.0f, 2.0f), y = -x;
            ribZero_ = (int)(0.03f * sr_);
            ribBend_ = x >= 0.0f ? std::min(x, 1.0f) * range : -std::min(y * (range + 24.0f * y * y + 114.0f * y * y * y * y * y * y), 150.0f);
        }
        else if (ribZero_ > 0)                                        // let go: pitch springs back
        {
            ribZero_ -= n;
            if (ribZero_ <= 0) { ribBend_ = 0.0f; ribHome_ = (int)(0.06f * sr_); reportRibbon(0.02f); }
        }
        if (ribHome_ > 0 && (ribHome_ -= n) <= 0 && v == 0.0f) reportRibbon(0.0f);
    }

    // The plugin's own change of value is what makes the MPC move the cursor. Reporting a
    // hair off centre (still read as zero) and then the centre itself makes it see a change and redraw.
    void reportRibbon(float v) { set(k_ribbon, v); notifyHostParameterChanged(k_ribbon); }

    // ----- keys that write other parameters --------------------------------------------------------------------------
    void write(int i, float v, Patch& p)
    {
        if (std::fabs(p[(size_t)i] - v) < 1e-6f) return;
        set(i, v); p[(size_t)i] = v; dirty_[i] = true;
        if (dirtyNext_ < 0 || dirtyNext_ > i) dirtyNext_ = i;
    }
    bool sameTone(int layer, int tone, const Patch& p) const
    {
        const int b = layer ? kII : kI;
        for (int j = 1; j < LayerCount; ++j)
        {
            const mpc::Param& d = param(b + j);
            const float want = kTone[layer][tone][j];
            const float tol = d.kind == mpc::Param::Kind::Float ? std::max(0.012f * std::fabs(want), 0.004f * (d.max - d.min) * (want < 0.02f * d.max ? 0.05f : 1.0f)) : 0.5f;
            if (std::fabs(p[(size_t)(b + j)] - want) > tol) return false;
        }
        return true;
    }

    void keys(Patch& p, int n)
    {
        static const int kAct[3] = {k_copy12, k_copy21, k_swap};
        static const int kSel[2] = {k_tone1, k_tone2};
        if (quiet_ > 0) quiet_ -= n;
        if (lock_ > 0)                                          // the host may echo an older value: hold our own for a moment
        {
            lock_ -= n;
            for (int a : kAct) if (p[(size_t)a] >= 0.5f) { set(a, 0.0f); p[(size_t)a] = 0.0f; }
            for (int s = 0; s < 2; ++s)
            {
                const int t = (int)(p[(size_t)kSel[s]] + 0.5f);
                if (t == tone_[s]) continue;
                if (t == toneWas_[s]) { set(kSel[s], (float)tone_[s]); p[(size_t)kSel[s]] = (float)tone_[s]; }
                else lock_ = 0;                                 // a third value is no echo: a Q-Link is turning on through the tones
            }
        }
        if (lock_ <= 0 && quiet_ <= 0)
        {
            for (int s = 0; s < 2; ++s)
            {
                const int t = std::min(kTones - 1, std::max(0, (int)(p[(size_t)kSel[s]] + 0.5f)));
                if (t != tone_[s])
                {
                    toneWas_[s] = tone_[s]; tone_[s] = t;
                    if (t > 0)
                    {
                        for (int j = 1; j < LayerCount; ++j) write((s ? kII : kI) + j, kTone[s][t][j], p);
                        lock_ = (int)(0.2f * sr_);
                    }
                }
                else if (t > 0 && dirtyNext_ < 0 && !sameTone(s, t, p))    // a slider was moved: this is the panel now
                { toneWas_[s] = tone_[s]; tone_[s] = 0; write(kSel[s], 0.0f, p); lock_ = (int)(0.1f * sr_); }
            }
            for (int a = 0; a < 3; ++a)
                if (p[(size_t)kAct[a]] >= 0.5f)
                {
                    for (int j = 0; j < LayerCount; ++j)
                    {
                        const float i1 = p[(size_t)(kI + j)], i2 = p[(size_t)(kII + j)];
                        if (a != 1) write(kII + j, i1, p);
                        if (a != 0) write(kI + j, i2, p);
                    }
                    for (int s = 0; s < 2; ++s) if (a == 2 || a == 1 - s) { toneWas_[s] = tone_[s]; tone_[s] = 0; write(kSel[s], 0.0f, p); }
                    write(kAct[a], 0.0f, p);
                    lock_ = (int)(0.25f * sr_);
                    break;
                }
        }
        if (dirtyNext_ >= 0 && quiet_ <= 0)                     // tell the MPC, a few at a time
        {
            int sent = 0;
            while (dirtyNext_ < Count && sent < 40) { if (dirty_[dirtyNext_]) { dirty_[dirtyNext_] = false; notifyHostParameterChanged(dirtyNext_); ++sent; } ++dirtyNext_; }
            if (dirtyNext_ >= Count) { dirtyNext_ = -1; requestDisplayUpdate(); }
        }
    }

    void lamps(int n)
    {
        if (quiet_ > 0) return;
        liveClock_ += n;
        if (liveClock_ < (int)(0.1f * sr_)) return;
        liveClock_ = 0;
        for (int i = 0; i < kLiveCount; ++i)
        {
            const Voice& x = engine_.v[i];
            const int f = !x.active ? 0 : (x.gate || x.held) ? 2 : (x.meter > 0.02f ? 1 : 0);
            if (f != liveShown_[i]) { liveShown_[i] = f; set(kLive + i, 0.5f * (float)f); notifyHostParameterChanged(kLive + i); }
        }
    }

    void startClean(const Patch& p, float rate)
    {
        sr_ = rate;
        engine_.reset(); fx_.clear(sr_);
        mpeIn_.reset(); ccMap_.reset();
        bend_ = wheel_ = chanAt_ = 0; pedal_ = 1; hold_ = false;
        for (float& a : polyAt_) a = 0;
        ribVal_ = p[k_ribbon]; ribRef_ = ribVal_; ribBend_ = 0; ribZero_ = 0; ribHome_ = 0; ribStill_ = 1 << 28;
        for (int s = 0; s < 2; ++s) tone_[s] = std::min(kTones - 1, std::max(0, (int)(p[(size_t)(s ? k_tone2 : k_tone1)] + 0.5f)));
        for (bool& d : dirty_) d = false;
        dirtyNext_ = -1; lock_ = 0; quiet_ = (int)(2.0f * sr_);
        for (int a : {(int)k_copy12, (int)k_copy21, (int)k_swap}) set(a, 0.0f);
        liveClock_ = 0; for (int& f : liveShown_) f = -1;
        bufPos_ = kTick; silent_ = 1 << 28; stale_ = true;
    }

public:
    Bladez() : mpc::Plugin(makeInfo())
    {
        std::vector<float> base;
        for (int i = 0; i < Count; ++i)
        {
            mpc::Param d = descriptor(i);
            if (i >= kLive || i == k_copy12 || i == k_copy21 || i == k_swap) d.automatable = false;
            addParam(d);
            base.push_back(d.def);
        }
        for (const Program& pr : kPrograms)
        {
            std::vector<float> v = base;
            for (int j = 1; j < LayerCount; ++j) { v[(size_t)(kI + j)] = kTone[0][pr.tone1][j]; v[(size_t)(kII + j)] = kTone[1][pr.tone2][j]; }
            for (int j = 0; j < pr.count; ++j) v[(size_t)pr.set[j].id] = pr.set[j].v;
            addProgram(pr.name, v);
        }
        mpc::MpeOptions o;
        o.destinations = {"After Touch", "Brilliance", "Level", "Resonance", "Vibrato", "Ring Mod", "Layer Mix", "Pitch"};
        o.pressDest = 0; o.pressDepth = 100.0f;
        o.slideDest = 1; o.slideDepth = 40.0f;
        enableMpe(o);
    }

    bool formatValue(int i, float v, std::string& out) override
    {
        if (i >= kLive && i < Count) { out.clear(); return true; }
        char b[24];
        const int l = i >= kI && i < k_detune ? (i - kI) % LayerCount : -1;
        const bool ms = l == L_fa || l == L_fd || l == L_fr || l == L_aa || l == L_ad || l == L_ar || i == k_ratk || i == k_rdec || i == k_stime || i == k_hpre;
        const bool hz = l == L_hpf || l == L_lpf;
        const bool slow = l == L_pspd || i == k_sspd || i == k_rspd;
        if (i == k_stime && v < 10.5f) { out = "Off"; return true; }
        if (ms)
        {
            if (v < 9.95f && i != k_hpre) std::snprintf(b, sizeof b, "%.1f ms", (double)v);
            else if (v < 999.5f) std::snprintf(b, sizeof b, "%.0f ms", (double)v);
            else std::snprintf(b, sizeof b, "%.1f s", (double)(v * 0.001f));
        }
        else if (hz && l == L_hpf && v < 8.3f) { out = "Off"; return true; }
        else if (hz) { if (v < 999.5f) std::snprintf(b, sizeof b, "%.0f Hz", (double)v); else std::snprintf(b, sizeof b, "%.1f k", (double)(v * 0.001f)); }
        else if (slow || i == k_cspd)
        {
            if (i == k_cspd) v = pick(k_cmode) == 2 ? 5.0f * std::pow(4.0f, v * 0.01f) : 0.5f * std::pow(10.0f, v * 0.01f);
            std::snprintf(b, sizeof b, v < 9.95f ? "%.1f Hz" : "%.0f Hz", (double)v);
        }
        else if (i == k_htime || i == k_gtime) { if (i == k_gtime && v < 0.005f) { out = "Off"; return true; } std::snprintf(b, sizeof b, v < 1.0f ? "%.2f s" : "%.1f s", (double)v); }
        else if (l == L_il || l == L_al) std::snprintf(b, sizeof b, "%s%.1f oct", v < 0.05f ? "" : l == L_il ? "-" : "+", (double)v);
        else return false;
        out = b;
        return true;
    }

    void prepare(double, int) override { reset(); }
    void reset() override { clearReq_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        if (ctx.numOutputs < 1 || ctx.numFrames <= 0) return;
        Patch p;
        for (int i = 0; i < Count; ++i)
        {
            const float x = get(i);
            p[(size_t)i] = std::isfinite(x) ? x : param(i).def;
        }
        const float rate = (ctx.sampleRate >= 16000.0 && ctx.sampleRate <= 192000.0) ? (float)ctx.sampleRate : 44100.0f;
        if (clearReq_.exchange(false, std::memory_order_acq_rel) || sr_ != rate) startClean(p, rate);
        keys(p, ctx.numFrames);

        const float hostBpm = (float)ctx.transport.bpm;
        const float bpm = (ctx.transport.tempoValid && hostBpm >= 20.0f && hostBpm <= 400.0f) ? hostBpm : 120.0f;
        if (stale_ || bpm != lastBpm_ || std::memcmp(&p, &last_, sizeof p) != 0)
        {
            const int was = ctl_.voiceMode;
            deriveCtl(p, ctl_, sr_, bpm);
            deriveFx(p, fxc_, sr_, bpm);
            if (!stale_ && was != ctl_.voiceMode) engine_.allOff();
            last_ = p; lastBpm_ = bpm; stale_ = false;
        }
        const mpc::MpeSettings ms = mpe();
        const mpc::MpePerformance pf = mpePerformance();
        mpeIn_.setSettings(ms);

        int ev = 0;
        for (int done = 0; done < ctx.numFrames;)
        {
            if (bufPos_ >= kTick)
            {
                while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset <= done) handleMidi(ctx.midi[ev++], ms, pf, p);
                ribbon(p[k_ribbon], p[k_rrange], kTick);
                if (silent_ < (int)(8.0f * sr_)) makeTick(ms, pf, p);
                else for (int i = 0; i < kTick; ++i) bufL_[i] = bufR_[i] = 0.0f;
                bufPos_ = 0;
            }
            const int n = std::min(kTick - bufPos_, ctx.numFrames - done);
            for (int i = 0; i < n; ++i)
            {
                ctx.outputs[0][done + i] = bufL_[bufPos_ + i];
                if (ctx.numOutputs > 1) ctx.outputs[1][done + i] = bufR_[bufPos_ + i];
            }
            bufPos_ += n; done += n;
        }
        while (ev < ctx.numMidiEvents) handleMidi(ctx.midi[ev++], ms, pf, p);
        ccMap_.flush(*this);
        lamps(ctx.numFrames);
    }

private:
    void makeTick(const mpc::MpeSettings& ms, const mpc::MpePerformance& pf, const Patch& p)
    {
        Expr ex[kVoices];
        const int to = (int)(p[k_pto] + 0.5f), owner = to ? pressOwner(to) : -1;
        float ring = 0.0f, most = 0.0f;
        bool busy = false;
        for (int i = 0; i < kVoices; ++i)
        {
            const Voice& x = engine_.v[i];
            if (!x.active) continue;
            busy = true;
            exprFor(x.ch, x.note, to == 0 || i == owner, ms, pf, p, ex[i], ring);
            most = std::max(most, ex[i].press);
        }
        engine_.ringX = clampf(ring, 0.0f, 1.0f);
        engine_.maxPress += (most - engine_.maxPress) * 0.03f;
        engine_.tick(ctl_, ex, bufL_, bufR_);
        fx_.process(bufL_, bufR_, kTick, fxc_);
        float pk = 0.0f;
        bool bad = false;
        for (int i = 0; i < kTick; ++i)
        {
            const float m = std::max(std::fabs(bufL_[i]), std::fabs(bufR_[i]));
            bad = bad || !(std::fabs(bufL_[i]) < 4.0f) || !(std::fabs(bufR_[i]) < 4.0f);
            pk = std::max(pk, m);
        }
        if (bad)                               // cannot happen; if it ever does, silence instead of noise
        {
            engine_.reset(); fx_.clear(sr_);
            for (int i = 0; i < kTick; ++i) bufL_[i] = bufR_[i] = 0.0f;
        }
        if (busy || pk > 1e-6f) silent_ = 0; else silent_ += kTick;
    }
};

GC_PLUGIN_ENTRY(Bladez)
