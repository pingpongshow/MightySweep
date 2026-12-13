"""What the screens say about parts whose values are known, settings that must outlive a restart,
and finding every tool with the three keys alone.

    python3 tests/values.py build/sim"""
import os, re, subprocess, sys, tempfile

sim = sys.argv[1]
failed = 0


def run(script):
    r = subprocess.run([sim], input=script, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"FAIL the simulator stopped: {r.stderr[-1500:]}")
    return [x for x in r.stdout.splitlines() if x]


def check(what, ok, detail=""):
    global failed
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {what}{': ' + str(detail) if detail != '' else ''}")


def near(what, text, pattern, want, within):
    m = re.search(pattern, text)
    got = float(m.group(1).replace("−", "-")) if m else None
    check(what, got is not None and abs(got - want) <= within, f"{got} (is {want})" + ("" if m else "  in: " + text))


TOUCH = open(os.path.join(os.path.dirname(__file__), "screens.txt")).read()
SETUP = "".join(x + "\n" for x in TOUCH.split("OUT/01")[0].splitlines()[:-1] if not x.startswith("shot"))
def steps(*parts): return "".join(f"dut {p}\nfind Measure\nsettle\n" for p in parts)
CAL = ("find Calibrate\nfind HF\n" + steps("open", "short", "load") + "find Add S21 steps\n" + steps("thru", "load") + "find Done\n"
       "find Calibrate\nfind Cable tests\n" + steps("open", "short", "load") + "find Finish\nfind Done\n")

work = tempfile.mkdtemp()
files = f"flash {work}/f\ndrive {work}/d\n"
t = run(files + SETUP + CAL + "dut ant\nlen 2\nfind Antenna\nsettle\nsettle\nwait 8000\ntext\n"
        "len -2\nwait 12000\ntext\nfind Save\nwait 3000\ntap 32 27\n"
        + "".join(f"cab {c}\ndut coax\nfind Cable\nwait 9000\ntext\ntap 32 27\n" for c in (5, 12.5, 20.3, 42))
        + "cab 20.3\ndut coaxs\nfind Cable\nwait 9000\ntext\ntap 32 27\ndut coaxf\nfind Cable\nwait 9000\ntext\ntap 32 27\n"
        "dut fil\nfind Filter / Amp\nwait 12000\ntext\ndut amp\npad 20\nfind Pad\nfind Pad\nwait 12000\ntext\npad 0\ntap 32 27\n"
        "dut ind\nfind Component\nwait 9000\ntext\ndut cap\nwait 9000\ntext\ntap 32 27\nfind Display\nfind Daylight\nfind Close\nwait 20000\nstate\n")
a = iter(t)
x = next(a); check("antenna 2 % too long says shorten", "Shorten about" in x); near("  by", x, r"Shorten about ([\d.]+)%", 2, .25)
x = next(a); check("antenna 2 % too short says lengthen", "Lengthen about" in x); near("  by", x, r"Lengthen about ([\d.]+)%", 2, .25)
for c in 5, 12.5, 20.3, 42:
    x = next(a); near(f"cable of {c} m, open", x, r"([\d.]+) \| m \| Open", c, .15)
x = next(a); near("shorted cable", x, r"([\d.]+) \| m \| Short", 20.3, .15)
x = next(a); near("damaged cable", x, r"Fault at ([\d.]+) m", 12.18, .2)
x = next(a); near("filter's loss", x, r"([\d.]+) \| dB \| loss", .6, .15); near("  its lower edge", x, r"([\d.]+) ?– ?[\d.]+ \|", 13.66, .05)
x = next(a); near("amplifier behind 20 dB", x, r"([\d.]+) \| dB \| gain", 18, .2)
x = next(a); near("inductor, µH at 3 MHz", x, r"([\d.]+) \| µH", 15.33, .2); near("  its resonance", x, r"resonant near ([\d.]+)", 20.55, .4)
x = next(a); near("capacitor, nF at 3 MHz", x, r"([\d.]+) \| nF", 1.014, .015); near("  its resonance", x, r"resonant near ([\d.]+)", 25.16, .4)
print("    ", next(a))

# After a restart, from what the flash and the drive kept.
t = run(files + "wait 1000\ntext\nfind Saved sweeps\ntext\ndut load\nfind Back\nfind Antenna\nsettle\nsettle\nwait 8000\ntext\n")
check("no touch set-up again, calibrations kept", "Antenna" in t[0] and "Cal ready" in t[0])
check("the saved sweep is there", "antenna 1" in t[1], t[1])
near("a load reads 1.00", t[2], r"SWR at.*?\| ([\d.]+) \|", 1.0, .02)

# Keys only: OK on each of Home's buttons in turn, back by a long OK.
views = []
for i in range(8):
    s = run(files + "wait 500\n" + "key right\n" * i + "key ok\nwait 300\nstate\nhold 900 ok\nwait 300\nstate\n")
    views.append([re.search(r"view=(\d+) tool=\d+ sheet=(\d+)", x).groups() for x in s])
opened = [v[0] for v in views]
check("the keys open each thing on Home", len(set(opened)) == 8 and ("5", "0") not in opened, opened)
check("a long OK goes back Home", all(v[1] == ("5", "0") for v in views), [v[1] for v in views])
# Every range with one fitting of each part; again over a full set; and cancelled partway.
work = tempfile.mkdtemp()
files = f"flash {work}/f\ndrive {work}/d\n"
OUT = os.path.join("build", "screens")
os.makedirs(OUT, exist_ok=True)
start = "find Calibrate\nwait 100\nfind All ranges\nwait 100\n"
t = run(files + SETUP + "find Calibrate\nwait 100\n" + f"shot {OUT}/47-cal-choices.png\nfind All ranges\ntext\ndut open\nfind Measure\nwait 9000\ntext\nshot {OUT}/48-cal-all.png\nsettle\ntext\n"
        "dut short\nfind Measure\nsettle\ndut open\nfind Measure\nsettle\ntext\ndut load\nfind Measure again\nsettle\n"
        "find Add S21 steps\n" + steps("thru", "load") + f"text\nshot {OUT}/49-cal-all-done.png\nfind Done\nfind Calibrate\ntext\n")
check("no warning about earlier ones when there are none", "replaces" not in t[0])
check("it says which range it is at", re.search(r"VHF/UHF, 2 of 5|800–1300 MHz, 3 of 5|HF, 1 of 5", t[1]), t[1][-60:])
check("one fitting of the open is enough", "Swap to the short" in t[2])
check("an open in place of the load is noticed", "does not read like" in t[3])
check("all ready", "Every range is ready" in t[4])
check("five ranges kept, S21 in all but Cable tests", t[5].count("Ports 1, 2") == 4 and t[5].count("| Port 1 |") == 1, t[5])
t = run(files + "find Calibrate\ntext\nfind All ranges\ntext\n" + steps("open", "short", "load") + "find Finish\ntext\nfind Done\nfind Calibrate\ntext\n"
        "find HF\n" + steps("open", "short", "load") + "find Finish\nfind Done\nfind Calibrate\ntext\n")
check("kept over a restart", t[0].count("Ports 1, 2") == 4)
check("the next time it says that earlier ones go", "replaces your earlier calibrations" in t[1])
check("and replaces all five", "Every range is ready" in t[2] and "Ports 1, 2" not in t[3] and t[3].count("| Port 1 |") == 5)
check("one range on its own still works", t[4].count("| Port 1 |") == 5)
t = run(files + "find Calibrate\nfind All ranges\ndut open\nfind Measure\nsettle\nfind Cancel\ntext\n")
u = run(files + "find Calibrate\ntext\ndut ant\ntap 32 27\nfind Antenna\nsettle\nwait 3000\ntext\n")
check("cancelled partway: what is gone says so, after a restart too", 0 < t[0].count("Not done") == u[0].count("Not done"), f"{t[0].count('Not done')} to do again")
t = run(files + start + steps("open", "short", "load") + "find Finish\nfind Done\ndut ind\nfind Component\nwait 9000\ntext\n")

t = run(files + start + steps("open", "short", "load") + "find Add S21 steps\n" + steps("thru") + f"text\nshot {OUT}/50-cal-isolation.png\n"
        f"find Measure\nsettle\ntext\nshot {OUT}/51-cal-isolation-warn.png\nfind Skip\ntext\nfind Done\nfind Calibrate\ntext\ntap 32 27\nfind Filter / Amp\nwait 12000\ntext\n")
check("isolation asks for one load, on Port 1", "load on Port 1" in t[0] and "both ports" not in t[0] and "Port 2, empty" in t[0])
check("the cable left on is noticed", "Signal still reaches Port 2" in t[1])
check("it can be skipped", "Every range is ready" in t[2] and t[3].count("Ports 1, 2") == 4)
near("  and S21 reads right without it", t[4], r"([\d.]+) \| dB", 0, .05)
t = run(files + "find Calibrate\nfind All ranges\n" + steps("open", "short", "load") + "find Finish\nfind Done\n")
def port2(*more): return run(files + "dut thru\ntap 32 27\nfind Filter / Amp\nwait 12000\ntext\n" + "".join(more))
t = port2("find Set zero\nwait 9000\ntext\ndut amp\nwait 12000\ntext\n")
check("ports joined, S21 not calibrated: no overload", "S21 is not calibrated" in t[0] and "overloaded" not in t[0])
near("  about 0 dB", t[0], r"([\d.]+) \| dB \| (?:loss|gain)", .9, 1)
check("  and the through can be zeroed", "Measured against the through" in t[1]); near("  then", t[1], r"([\d.]+) \| dB", 0, .1)
check("an 18 dB amplifier without a pad does overload it", "Receiver overloaded" in t[2])
t = run(files + start + steps("open", "short", "load") + "find Finish\nfind Done\ndut ind\nfind Component\nwait 9000\ntext\n")
near("a part reads right with it: inductor, µH", t[0], r"([\d.]+) \| µH", 15.33, .2)

print("values:", "all passed" if not failed else f"{failed} failed")
sys.exit(bool(failed))
