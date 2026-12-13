"""The drivers for analysers nobody here owns, against DipStick's, which ran on their owners' units: what they send
to the signal chips and the codec must be the same, write for write.

    python3 tests/chips.py build/chips [path/to/NanoVNA-DipStick]

The NanoVNA V2 and the LiteVNA 64 the same way, against the V2's own driver and AetherVNA's (V2=path/to/NanoVNA2-firmware
with MCULIB=path/to/mculib, AETHERVNA=path/to/AetherVNA).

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
    "LiteVNA 64: start-up, tuning": "08189d71580f9ce3",
    "NanoVNA V2: ADF4350 type": "7ac5a9b37c11fd99",
    "NanoVNA-H4, SWC5351: tuning": "50d0724eebd7e2c2",
    "NanoVNA-H4, MS5351: tuning": "7c371197cf26b637",
    "NanoVNA-H4, Si5351: tuning": "ce43eff6d5268ab2",
    "NanoVNA-H4: start-up of signal chip and codec": "79e9062f41dfd609",
    "F V2 Rev.D: HMC830 type": "10fb167e7b184cf8",
    "NanoVNA-F: start-up of signal chip and codec": "27fb5c9f2a878702",
    "NanoVNA-F: tuning and gains": "5eb25bf80f6e0018",
    "F V3, LMX2572 type: start-up": "02013555b2e3d376",
    "F V3, LMX2572 type: tuning": "23a3cea586af1b96",
    "F V3, MAX2870 type: start-up": "78eeed6aba7e218e",
    "F V3, MAX2870 type: tuning": "69c1ee488b51b6f4",
}


def same(what, ours, theirs, n="", dip=dip):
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
# The NanoVNA-H4: NanoVNA-D's drivers. The same writes in another order when the band changes: held against each
# other as what the chips' registers have in them afterwards.
src = os.path.join(out, "reference-h4")
os.makedirs(src, exist_ok=True)
if dip:
    for name in "si5351.c", "si5351.h", "tlv320aic3204.c": shutil.copy(f"{dip}/{name}", src)
h4 = build("ref-h4", os.path.join(here, "reference", "h4.c"), f"-I{here}/reference/fake-h4", f"-I{src}")


def registers(lines):
    """Every frequency's registers once it is tuned, with those of the frequencies before."""
    r, rest = {}, []
    for x in [*lines, "#"]:
        w = x.split()
        if w[0] == "i2c":
            for k, v in enumerate(w[3:]): r[w[1], int(w[2], 16) + k] = v
        elif w[0] == "#":
            if rest: yield rest[0] + " " + " ".join(f"{a}.{b}={v}" for (a, b), v in sorted(r.items())) + " " + " ".join(rest[1:])
            rest = [x]
        else: rest.append(x)


same("NanoVNA-H4: start-up of signal chip and codec", run(chips, "h4init"), run(h4, "init"))
edges = [e + d for e in (1000000, 100000000, 120000000, 130000000, 180000000, 300000100, 400000000, 460000000, 588000000, 600000000, 900000300)
         for d in (-1, 0, 1)]
for kind, name in enumerate(("Si5351", "MS5351", "SWC5351")):
    f = [50000, *edges, 1500000000, *some(5e4, 1.5e9, 2000)]
    each = list(registers(run(chips, "h4each", kind, *f)))
    same(f"NanoVNA-H4, {name}: tuning", each, list(registers(run(h4, kind, *f))), f" of registers, {len(f)} frequencies")
    row = list(registers(run(chips, "h4", kind, *f)))
    bare = lambda x: re.sub(r" (60\.177=\w+|wait \d+|settle \d+)", "", x)
    check(f"NanoVNA-H4, {name}: the same whatever came before", [bare(x) for x in row] == [bare(x) for x in each])

aether, v2, mculib = (os.environ.get(x, "") for x in ("AETHERVNA", "V2", "MCULIB"))


def part(path, start, end, to):
    text = open(path).read()
    open(os.path.join(src, to), "w").write(text[text.index(start):text.index(end)])


f = [50000, 99999999, 100000000, 187500000, 374999999, 375000000, 749999999, 750000000, 1499999999, 1500000000, 2999999999, 3000000000, 4000000000]
f += some(5e4, 4e9, 4000)
theirs = []
if aether:
    part(f"{aether}/fw/vna.c", "/* AN619 parameter words", "/* ---------- band and tuning", "vna-part.h")
    subprocess.run(["cc", "-w", "-O1", f"-I{src}", "-o", f"{out}/ref-litevna", f"{here}/reference/litevna.c"], check=True)
    theirs = run(f"{out}/ref-litevna", *f)
same("LiteVNA 64: start-up, tuning", run(chips, "litevna", *f), theirs, f", {len(f)} frequencies in a row", aether)
f = [x // 12000 * 12000 for x in [140004000, 275000000, 275004000, 550000000, 550008000, 1100000000, 1100004000, 2200000000, 2200008000, 3000000000] + some(1.4e8, 3e9, 3000)]
theirs = []
if v2:
    part(f"{v2}/synthesizers.hpp", "	template<", "}\n ", "v2-part.h")
    subprocess.run(["c++", "-w", "-O1", "-std=c++17", f"-I{src}", f"-I{mculib}/include", "-o", f"{out}/ref-v2", f"{here}/reference/v2.cpp"], check=True)
    theirs = run(f"{out}/ref-v2", *f)
same("NanoVNA V2: ADF4350 type", run(chips, "v2", *f), theirs, f", {len(f)} frequencies", v2)

print("chips:", "all passed" if not failed else f"{failed} failed")
sys.exit(bool(failed))
