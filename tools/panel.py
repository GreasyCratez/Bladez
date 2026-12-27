"""One ordered contract for GreasyCratez Bladez: the parameter list (order and ids permanent once released), its groups,
and the generated src/bz_params.h.

    python tools/panel.py        writes src/bz_params.h and refreshes plugin.json

The two layers have the same 27 controls in the same order (kI + n, kII + n), so the engine reads both with one loop.
Ranges marked HW are the 1977 instrument's own (service manual / owner's manual); see docs/DESIGN.md.
"""
import json
import pathlib

VERSION = "0.2.4"
UID = "Bldz"
DESCRIPTION = (
    "Dual-layer polysynth in the spirit of the giant touch-sensitive analog polys of 1977: two complete synths per note, "
    "each with its own oscillator, resonant high-pass and low-pass, five-stage filter envelope and touch controls. Eight "
    "slightly different voice circuits, polyphonic pressure for brightness and swell (MPE, poly or channel aftertouch), "
    "ring modulator, sub oscillator, ribbon, chorus / tremolo, tape echo and a big hall."
)
root = pathlib.Path(__file__).resolve().parents[1]

FEET = ["16'", "8'", "5 1/3'", "4'", "2 2/3'", "2'"]                       # HW
TONES_I = ["Panel", "String 1", "String 3", "Brass 1", "Flute", "E Piano", "Clav 1", "Harpsi 1", "Organ 1", "Guitar 1",
           "Funky 1", "Funky 3"]                                          # HW names of the tone selectors
TONES_II = ["Panel", "String 2", "String 4", "Brass 2", "Brass 3", "Bass", "Clav 2", "Harpsi 2", "Organ 2", "Guitar 2",
            "Funky 2", "Funky 4"]
SUBFN = ["Sine", "Saw Down", "Saw Up", "Square", "Noise", "Random"]       # HW has EXT in place of Random
SUSM = ["Sustain I", "Sustain II"]
GLIDEM = ["Portamento", "Glissando"]
CHOM = ["Off", "Chorus", "Tremolo"]
ETIMES = ["1/16", "1/8 T", "1/8", "1/8 D", "1/4", "1/4 D", "1/2"]
VOICES = ["Poly 8", "Poly 4", "Unison", "Mono", "Legato"]
PRESSTO = ["All Notes", "Last Note", "Top Note"]
WHEELS = ["Vibrato", "Pressure", "Brilliance", "Ring Mod"]
PEDALS = ["Volume", "Vol + Wah"]
VELS = ["Soft", "Normal", "Hard"]

params = []     # (id, name, default, lo, hi, unit, kind, choices, dec, group)
_group = ""


def group(g):
    global _group
    _group = g


def add(pid, name, val, lo=0.0, hi=100.0, unit="%", kind="float", choices=None, dec=0):
    params.append((pid, name, val, lo, hi, unit, kind, choices, dec, _group))


def choice(pid, name, opts, index=0):
    add(pid, name, index, 0, len(opts) - 1, "", "choice", opts, 0)


def toggle(pid, name, val=0):
    add(pid, name, val, 0, 1, "", "bool", None, 0)


group("Master")
add("volume", "Volume", -6.0, -40.0, 6.0, "dB", dec=1)                     # parameter 0: nudged on every load


def layer(p, n, saw, sq, lpf):
    group("Layer " + n)
    choice(p + "feet", n + " Feet", FEET, 1)
    add(p + "pspd", n + " PWM Speed", 0.7, 0.1, 60.0, "", "log")
    add(p + "pwm", n + " PWM", 0.0)
    add(p + "pw", n + " Pulse Width", 50.0, 50.0, 90.0)                    # HW 50..90 %
    toggle(p + "sq", n + " Square", sq)
    toggle(p + "saw", n + " Saw", saw)
    add(p + "noise", n + " Noise", 0.0)
    add(p + "hpf", n + " HPF", 8.0, 8.0, 8000.0, "", "log")
    add(p + "resh", n + " Res H", 0.0)
    add(p + "lpf", n + " LPF", lpf, 50.0, 20000.0, "", "log")
    add(p + "resl", n + " Res L", 10.0)
    add(p + "il", n + " Init Level", 1.5, 0.0, 5.0, "", dec=1)             # octaves below the sliders
    add(p + "al", n + " Atk Level", 1.0, 0.0, 5.0, "", dec=1)              # octaves above the sliders
    add(p + "fa", n + " VCF Attack", 60.0, 1.0, 4000.0, "", "log")         # HW 1 ms..1 s
    add(p + "fd", n + " VCF Decay", 700.0, 10.0, 10000.0, "", "log")       # HW
    add(p + "fr", n + " VCF Release", 400.0, 10.0, 10000.0, "", "log")     # HW
    add(p + "vcf", n + " VCF Mix", 90.0)
    add(p + "sine", n + " Sine", 0.0)
    add(p + "aa", n + " VCA Attack", 20.0, 1.0, 4000.0, "", "log")         # HW 1 ms..1 s
    add(p + "ad", n + " VCA Decay", 800.0, 10.0, 10000.0, "", "log")       # HW
    add(p + "as", n + " VCA Sustain", 85.0)
    add(p + "ar", n + " VCA Release", 350.0, 10.0, 10000.0, "", "log")     # HW
    add(p + "lvl", n + " Level", 80.0)
    add(p + "ib", n + " Init Bril", 30.0)
    add(p + "iv", n + " Init Lev", 40.0)
    add(p + "ab", n + " After Bril", 50.0)
    add(p + "av", n + " After Lev", 35.0)


layer("a_", "I", 1, 0, 1400.0)
layer("b_", "II", 1, 0, 1100.0)

group("Overall")
add("detune", "Detune II", 6.0, -100.0, 100.0, "ct")                       # HW about a semitone each way
add("mix", "Mix I-II", 50.0)
add("bril", "Brilliance", 0.0, -100.0, 100.0)
add("reso", "Resonance", 0.0)

group("Keyboard")
add("kbl", "Bril Low", 0.0, -100.0, 100.0)
add("kbh", "Bril High", 0.0, -100.0, 100.0)
add("kll", "Level Low", 0.0, -100.0, 100.0)
add("klh", "Level High", 0.0, -100.0, 100.0)

group("Sub Osc")
choice("sfn", "Sub Function", SUBFN, 0)
add("sspd", "Sub Speed", 5.2, 0.1, 60.0, "", "log")                        # HW 0.7..60 Hz
add("svco", "Sub Pitch", 0.0)
add("svcf", "Sub Filter", 0.0)
add("svca", "Sub Level", 0.0)

group("Touch")
add("tbend", "Touch Bend", 0.0)
add("tspd", "After Speed", 0.0)
add("tvco", "After Pitch", 20.0)
add("tvcf", "After Filter", 0.0)

group("Ring Mod")
add("ratk", "Ring Attack", 10.0, 1.0, 4000.0, "", "log")
add("rdec", "Ring Decay", 600.0, 10.0, 10000.0, "", "log")
add("rdep", "Ring Depth", 0.0)
add("rspd", "Ring Speed", 80.0, 1.0, 2000.0, "", "log")
add("rmod", "Ring Mod", 0.0)

group("Sustain")
choice("smode", "Sustain Mode", SUSM, 0)
add("stime", "Sustain", 10.0, 10.0, 10000.0, "", "log")                    # HW about 10 s
choice("gmode", "Glide Mode", GLIDEM, 0)
add("gtime", "Glide Time", 0.0, 0.0, 10.0, "", "skew", dec=2)              # HW 10 s bottom key to top key

group("Circuits")
add("drift", "Drift", 35.0)
add("spread", "Spread", 30.0)
add("lpan", "Layer Pan", 20.0)
add("uni", "Unison Det", 30.0)
choice("voices", "Voice Mode", VOICES, 0)

group("Tuning")
add("tune", "Tune", 0.0, -100.0, 100.0, "ct")
add("bend", "Bend Range", 2, 1, 24, "st", "int")
add("rrange", "Ribbon Range", 12, 1, 24, "st", "int")
add("ribbon", "Ribbon", 0.0, -100.0, 100.0)

group("Effects")
choice("cmode", "Chorus Mode", CHOM, 1)
add("cspd", "Chorus Speed", 20.0, unit="")                                # shown in Hz
add("cdep", "Chorus Depth", 40.0)
add("emix", "Echo", 0.0)
choice("etime", "Echo Time", ETIMES, 5)
add("efb", "Echo Repeats", 40.0, 0.0, 95.0)
add("etone", "Echo Tone", 45.0)
add("hmix", "Hall", 25.0)
add("htime", "Hall Time", 3.5, 0.4, 20.0, "", "log", dec=1)
add("htone", "Hall Tone", 50.0)
add("hpre", "Hall Pre", 30.0, 0.0, 200.0, "")
add("drive", "Drive", 25.0)
add("width", "Width", 100.0, 0.0, 200.0)

group("Players")
choice("pto", "Pressure To", PRESSTO, 0)
choice("wheel", "Wheel To", WHEELS, 0)
choice("pedal", "Pedal To", PEDALS, 0)
choice("vel", "Velocity", VELS, 1)

group("Keys")
choice("tone1", "Tone I", TONES_I, 0)
choice("tone2", "Tone II", TONES_II, 0)
toggle("copy12", "Copy I to II")
toggle("copy21", "Copy II to I")
toggle("swap", "Swap Layers")

group("Live")
for n in range(8):
    add("lamp%d" % (n + 1), "Circuit %d" % (n + 1), 0.0, 0.0, 1.0, "", dec=2)

ID = {p[0]: i for i, p in enumerate(params)}
assert len(ID) == len(params), "duplicate parameter id"
assert len({p[1] for p in params}) == len(params), "duplicate parameter name"
assert params[0][0] == "volume"
LAYER_N = ID["b_feet"] - ID["a_feet"]
assert ID["detune"] - ID["b_feet"] == LAYER_N
LAYER_IDS = [p[0][2:] for p in params[ID["a_feet"]:ID["b_feet"]]]
assert LAYER_IDS == [p[0][2:] for p in params[ID["b_feet"]:ID["detune"]]]
LIVE_START, LIVE_COUNT = ID["lamp1"], 8

# (name, function key, press of that key): six keys, the layers have two pages each
TABS = [("PLAY", 0, 0), ("LAYER I", 1, 0), ("I ENV", 1, 1), ("LAYER II", 2, 0), ("II ENV", 2, 1), ("MOD", 3, 0), ("KEYS", 4, 0), ("FX", 5, 0)]


def generate():
    pj = root / "plugin.json"
    p = json.loads(pj.read_text(encoding="utf-8"))
    p.update(name="Bladez", manufacturer="GreasyCratez", author="GreasyCratez", version=VERSION, kind="instrument", uid=UID,
             numInputs=0, numOutputs=2, category="Synth", supportsMPE=True, file32="VST/bladez-arm32.so",
             file64="VST/bladez-arm64.so", description=DESCRIPTION, url="https://greasy.wtf/cratez", license="MIT")
    pj.write_text(json.dumps(p, indent=2) + "\n", encoding="utf-8")
    src = ["// Generated by tools/panel.py - do not hand-edit. Order and ids are permanent once released.", "#pragma once",
           '#include "mpc_plugin.h"', "#include <array>", "", "namespace bz {",
           "enum Param { " + ", ".join("k_" + a[0] for a in params) + ", Count };",
           "// The controls of one layer, in order: parameter = kI + L_x or kII + L_x.",
           "enum LayerParam { " + ", ".join("L_" + x for x in LAYER_IDS) + ", LayerCount };",
           "constexpr int kI = %d, kII = %d, kLive = %d, kLiveCount = %d, kTones = %d;" % (
               ID["a_feet"], ID["b_feet"], LIVE_START, LIVE_COUNT, len(TONES_I)),
           "using Patch = std::array<float, Count>;", "", "inline mpc::Param descriptor(int i) {", "    switch (i) {"]
    for i, (pid, name, v, lo, hi, u, k, c, dec, g) in enumerate(params):
        if k == "choice":
            e = 'mpc::choiceParam("%s", "%s", {%s}, %d)' % (pid, name, ", ".join(json.dumps(t) for t in c), int(v))
        elif k == "bool":
            e = 'mpc::boolParam("%s", "%s", %s)' % (pid, name, "true" if v else "false")
        elif k == "int":
            e = 'mpc::intParam("%s", "%s", %d, %d, %d, "%s")' % (pid, name, int(lo), int(hi), int(v), u)
        elif k == "log":
            e = 'mpc::logParam("%s", "%s", %.6ff, %.6ff, %.6ff, "%s", %d)' % (pid, name, lo, hi, v, u, dec)
        else:
            e = 'mpc::floatParam("%s", "%s", %.6ff, %.6ff, %.6ff, "%s", %d, %.2ff)' % (
                pid, name, lo, hi, v, u, dec, 0.4 if k == "skew" else 1.0)
        src.append("    case %d: return %s;" % (i, e))
    src += ["    default: return {};", "    }", "}", "} // namespace bz"]
    (root / "src/bz_params.h").write_text("\n".join(src) + "\n", encoding="utf-8")
    print("panel: %d parameters (%d a layer, %d live) + MPE, %d tabs" % (len(params), LAYER_N, LIVE_COUNT, len(TABS)))


if __name__ == "__main__":
    generate()
