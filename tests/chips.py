"""The drivers for analysers nobody here owns, against DipStick's, which ran on their owners' units: what they send
to the signal chips and the codec must be the same, write for write.

    python3 tests/chips.py build/chips [path/to/NanoVNA-DipStick]

DipStick's files are compiled unchanged, with stand-ins for its board support (tests/reference). Without them, the
writes are held against the fingerprints below, taken when the two were the same."""
import hashlib, os, random, re, shutil, subprocess, sys

chips, dip = (sys.argv + [""])[1:3]
here = os.path.dirname(os.path.abspath(__file__))
out = os.path.dirname(os.path.abspath(chips))
failed = 0


def check(what, ok, detail=""):
    global failed
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {what}{': ' + str(detail) if detail != '' else ''}")


def build(name, source, *flags):
    if not dip: return None
    exe = os.path.join(out, name)
    subprocess.run(["cc", "-w", "-O1", *flags, "-o", exe, source, "-lm"], check=True)
    return exe


def run(*a): return [] if a[0] is None else subprocess.run([str(x) for x in a], capture_output=True, text=True, check=True).stdout.splitlines()


SAME = {
    "F V2 Rev.D: HMC830 type": "10fb167e7b184cf8",
    "NanoVNA-F: start-up of signal chip and codec": "27fb5c9f2a878702",
    "NanoVNA-F: tuning and gains": "5eb25bf80f6e0018",
    "F V3, LMX2572 type: start-up": "02013555b2e3d376",
    "F V3, LMX2572 type: tuning": "23a3cea586af1b96",
    "F V3, MAX2870 type: start-up": "78eeed6aba7e218e",
    "F V3, MAX2870 type: tuning": "69c1ee488b51b6f4",
}


def same(what, ours, theirs, n=""):
    mark = hashlib.sha256("\n".join(ours).encode()).hexdigest()[:16]
    if not dip: return check(what + ", as last compared", mark == SAME.get(what), f"{len(ours)} writes{n}")
    if SAME.get(what) != mark: print(f'note its fingerprint is now    "{what}": "{mark}",')
    for i, (a, b) in enumerate(zip(ours, theirs)):
        if a != b:
            return check(what, False, f"write {i}: {a} (theirs {b}) after {theirs[max(0, i - 3):i]}")
    check(what, len(ours) == len(theirs) > 0, f"{len(ours)} writes{n}" if len(ours) == len(theirs) else f"{len(ours)} and {len(theirs)} writes")


random.seed(1)
fake = os.path.join(here, "reference", "fake")
some = lambda lo, hi, n: [int(lo * (hi / lo) ** random.random()) for _ in range(n)]

src = os.path.join(out, "reference")      # beside its own hw.h it would take that one
os.makedirs(src, exist_ok=True)
if dip:
    for name in "rf.c", "rf.h": shutil.copy(f"{dip}/NANOVNA_F_V2/{name}", src)
hmc = build("ref-hmc", os.path.join(here, "reference", "hmc.c"), f"-I{fake}", f"-I{src}")
f = [135000000, 149999999, 150000000, 749999999, 750000000, 1000000000, 1500000000, 1500000001, 2999850000, 3000000000] + some(135e6, 3e9, 2000)
same("F V2 Rev.D: HMC830 type", run(chips, "hmc", *f), run(hmc, *f), f", {len(f)} frequencies")

ref = build("ref-f", os.path.join(here, "reference", "f.c"), f"-I{fake}", f"-I{dip}/NANOVNA_F")
same("NanoVNA-F: start-up of signal chip and codec", run(chips, "finit"), run(ref, "init"))
edges = [e + d for e in (500000, 4000000, 100000000, 150000000, 270000000, 300000000, 450000000, 540000000, 750000000, 810000000) for d in (-1, 0, 1)]
f = [50000, *edges, 1300000000, *some(5e4, 1.3e9, 3000), 60000, 120000000, 200000000, 120000000, 60000, 290000000, 1000000]
same("NanoVNA-F: tuning and gains", run(chips, "f", *f), run(ref, *f), f", {len(f)} frequencies in a row")

v3 = build("ref-v3", f"{dip}/NANOVNA_F_V2/rf_v3.c", "-DV3_TEST", f"-I{dip}/NANOVNA_F_V2")


def theirs(lines):
    for x in lines:
        x = re.sub(r"^I2C-(.): S (.*) P$", lambda m: f"i2c-{m[1]} {m[2]}", x)
        yield re.sub(r" \(32 bits\)$", "", x).replace("delay ", "wait ")


for kind, name in (1, "LMX2572 type"), (0, "MAX2870 type"):
    same(f"F V3, {name}: start-up", run(chips, "v3init", kind), list(theirs(run(v3, kind, "init"))))
    f = [50000, 500000, 500001, 4000000, 4000001, 23490000, 23500000, 100000000, 1500000000, 2569000000, 2570000000, 2783000000, 2784000000,
         3000000000] + some(5e4, 3e9, 300)
    if not kind:
        f = [round(x / 1e4) * 10000 for x in f]   # DipStick goes to whole 10 kHz; here the steps are finer
    ours, ref = [x for x in run(chips, "v3", kind, *f) if x[0] != "#"], []
    for x in f:
        ref += theirs(run(v3, kind, x))
    same(f"F V3, {name}: tuning", ours, ref, f", {len(f)} frequencies")

# Where the F V3's MAX2870s are put between those, and how far the roundings leave the IF.
worst = 0
for line in run(chips, "errors", *(g := some(5e4, 3e9, 3000))):
    x = line.split()
    want, got = int(x[0]), int(x[6])
    lo = got + 44990000
    d = 0
    while d < 7 and lo << d < 3000000000: d += 1
    worst = max(worst, abs(got - want) * 2 ** d)
    if abs(float(x[4])) > 1000 or abs(float(x[2])) > 1.5: check("IF error", False, line)
check("F V3, MAX2870 type: within half a step of what was asked", worst <= 5064, f"{worst / 1e3:.2f} kHz at the oscillator")
print("chips:", "all passed" if not failed else f"{failed} failed")
sys.exit(bool(failed))
