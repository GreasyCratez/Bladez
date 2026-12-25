"""Does the second layer add low end, or take it away?   python tools/low_end.py [library] [--note 36] [--json out.json]

Every program is played dry three times: both layers, Layer I alone, Layer II alone. "lost" is how far the lowest strong partial of the
two together falls under the louder of the two alone, in dB (0 or less = nothing lost). Notes: 16 short ones in a row; held: one of 8 s.
"""
import argparse
import json
import os
import subprocess
import tempfile
import wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

root = Path(__file__).resolve().parents[1]
sdk = Path(os.environ.get("MPC_SDK", root.parents[1])).resolve()
SIM = sdk / ".sdk-tools" / ("host_sim" + (".exe" if os.name == "nt" else ""))
SR, NOTES, STEP = 44100, 16, 0.85
DRY = ["Hall=0", "Echo=0", "Chorus Mode=Off"]


def render(lib, prog, notes, sec, sets, tmp):
    fd, out = tempfile.mkstemp(".wav", dir=tmp)
    os.close(fd)
    cmd = [str(SIM), str(lib), "render", "--out", out, "--program", str(prog), "--notes", notes, "--seconds", str(sec)]
    for s in DRY + sets:
        cmd += ["--set", s]
    subprocess.run(cmd, capture_output=True, check=True)
    with wave.open(out) as w:
        a = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").reshape(-1, w.getnchannels()).astype(float) / 32768
    os.remove(out)
    return a


def partial(a, start, hz, length):
    n = int(length * SR)
    s = int(start * SR)
    x = a[s:s + n]
    e = np.exp(-2j * np.pi * hz * np.arange(n) / SR) * np.hanning(n)
    return 20 * np.log10(np.sqrt(np.mean(np.abs(e @ x) ** 2)) / (n / 4) + 1e-7)


def measure(lib, prog, note, tmp):
    base = 440 * 2 ** ((note - 69) / 12)
    train = ",".join("%.2f:%d:104:0.4" % (0.1 + k * STEP, note) for k in range(NOTES))
    got = []
    for sets in ([], ["II Level=0"], ["I Level=0"]):
        t = render(lib, prog, train, 0.2 + NOTES * STEP, sets, tmp)
        h = render(lib, prog, "0.1:%d:104:8" % note, 8.2, sets, tmp)
        got.append({o: (np.array([partial(t, 0.14 + k * STEP, base * 2.0 ** o, 0.28) for k in range(NOTES)]),
                        np.array([partial(h, s, base * 2.0 ** o, 0.4) for s in np.arange(0.2, 7.6, 0.1)])) for o in (-1, 0, 1)})
    solo = {o: [np.maximum(got[1][o][i], got[2][o][i]) for i in (0, 1)] for o in (-1, 0, 1)}
    top = max(solo[o][0].max() for o in solo)
    o = next(o for o in (-1, 0, 1) if solo[o][0].max() > top - 10)
    n, h = solo[o][0] - got[0][o][0], solo[o][1] - got[0][o][1]
    ok = solo[o][1] > solo[o][1].max() - 30                     # a plucked sound that has died away has no low end to lose
    return {"oct": o, "level": float(got[0][o][0].max()), "note_worst": float(n.max()), "note_mid": float(np.median(n)), "spread": float(np.ptp(got[0][o][0])),
            "solo_spread": float(np.ptp(solo[o][0])), "held_worst": float(h[ok].max()), "held_lost": float(np.mean(h[ok] > 3))}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("lib", nargs="?", default=str(root / "build/native/bladez.dll"))
    ap.add_argument("--note", type=int, default=36)
    ap.add_argument("--json")
    a = ap.parse_args()
    names = [p["name"] for p in json.loads(subprocess.run([str(SIM), a.lib, "describe"], capture_output=True, check=True).stdout.decode("utf-8", "replace"))["programs"]]
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(max(2, (os.cpu_count() or 4) // 2)) as pool:
        res = dict(zip(names, pool.map(lambda i: measure(a.lib, i, a.note, tmp), range(len(names)))))
    for n, r in res.items():
        bad = r["note_worst"] > 3 or r["held_worst"] > 3
        print("%-24s oct %+d  notes: worst %5.1f typical %5.1f spread %4.1f (one layer %4.1f)  held: worst %5.1f, lost %3.0f %% of the time%s"
              % (n, r["oct"], r["note_worst"], r["note_mid"], r["spread"], r["solo_spread"], r["held_worst"], 100 * r["held_lost"], "  <<" if bad else ""))
    print("LOW END at note %d: %d of %d programs lose more than 3 dB on some note, %d somewhere in a held note"
          % (a.note, sum(r["note_worst"] > 3 for r in res.values()), len(res), sum(r["held_worst"] > 3 for r in res.values())))
    if a.json:
        Path(a.json).write_text(json.dumps(res, indent=1), encoding="utf-8")


if __name__ == "__main__":
    main()
