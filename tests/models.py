"""The other models' firmware on the simulator: their limits, what they can't do, and a few readings.

    python3 tests/models.py build/f-v3/sim build/f/sim build/h4/sim"""
import os, re, subprocess, sys

failed = 0
OUT = "build/screens-models"
os.makedirs(OUT, exist_ok=True)
TOUCH = open(os.path.join(os.path.dirname(__file__), "screens.txt")).read()
SETUP = "".join(x + "\n" for x in TOUCH.split("OUT/01")[0].splitlines()[:-1] if not x.startswith("shot"))


def check(what, ok, detail=""):
    global failed
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {what}{': ' + str(detail)[:300] if detail != '' else ''}")


def run(sim, script):
    r = subprocess.run([sim], input=SETUP + script, capture_output=True, text=True)
    if r.returncode: raise SystemExit(f"FAIL the simulator stopped: {r.stderr[-1500:]}")
    if "over=1" in r.stdout or "crowded" in r.stdout: check("everything fits its screen", False, [x for x in r.stdout.splitlines() if "over=1" in x or "crowded" in x])
    return r.stdout


def steps(*parts): return "".join(f"dut {p}\nfind Measure\nsettle\n" for p in parts)
def swr(text): return next((float(x) for x in re.findall(r"\| (\d+\.\d\d) \|", text)), None)


for sim, name, top, s21 in (sys.argv[1], "F_V3", "3GHz", False), (sys.argv[2], "F", "1.3GHz", True), (sys.argv[3], "H4", "1.5GHz", True):
    t = run(sim, "send info\nsend cal thru\nsend scan 50000 4000000000 11 1\nsend version\ntext\n")
    check(f"{name}: info names it and its limits", f"Model:        NanoVNA-{name}\n" in t.replace("\r", "") and f"50k ~ {top}" in t)
    check(f"{name}: a through calibration is {'taken' if s21 else 'refused'}", ("only Port 1" in t) != s21)
    cal = "find Calibrate\nfind All ranges\n" + steps("open", "short", "load")
    if s21: cal += "find Add S21 steps\n" + steps("thru", "load")
    t = run(sim, cal + f"text\nshot {OUT}/{name}-calibrated.png\nfind Done\nwait 3000\nshot {OUT}/{name}-home.png\ndut ant\nlen 0\nfind Antenna\nsettle\nwait 9000\ntext\n"
                 f"shot {OUT}/{name}-antenna.png\ntap 32 27\ndut coax\ncab 12.5\nfind Cable\nwait 12000\ntext\nshot {OUT}/{name}-cable.png\ntap 32 27\n"
                 f"dut ind\nfind Component\nwait 12000\ntext\nshot {OUT}/{name}-component.png\ntap 32 27\ndut fil\nfind Filter / Amp\nwait 15000\ntext\nshot {OUT}/{name}-filter.png\n"
                 f"tap 32 27\nfind Full VNA\nwait 20000\ntext\nshot {OUT}/{name}-full.png\nfind Range\ntext\nshot {OUT}/{name}-range.png\n").splitlines()
    t = [x for x in t if " | " in x]
    saving = run(sim, "dut ant\nfind Antenna\nsettle\nfind Save\nwait 500\ntext\n")
    check(f"{name}: Save says it can't yet", "not on this model yet" in saving, saving.splitlines()[-1])
    check(f"{name}: calibrates every range", "Calibration saved" in t[0], t[0])
    check(f"{name}: antenna", "14.1" in t[1] and "SWR" in t[1], t[1])
    check(f"{name}: cable of 12.5 m", re.search(r"\b12\.[456]\d* ?\|? ?m", t[2]), t[2])
    check(f"{name}: coil", "H" in t[3], t[3])
    check(f"{name}: the filter tool {'measures' if s21 else 'says it is not here yet'}", s21 != ("only Port 1" in t[4] or "Port 2: not here" in t[4]), t[4])
    check(f"{name}: full VNA {'with' if s21 else 'without'} S21", ("S21" in t[5]) == s21, t[5])
    check(f"{name}: its whole range is offered", top.replace("GHz", " GHz") in t[6], t[6])
print("models:", "all passed" if not failed else f"{failed} failed")
sys.exit(bool(failed))
