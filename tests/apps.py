"""What computer programs do with the analyser, on the simulator's serial port.

    python3 tests/apps.py build/sim build/update.bin

NanoVNA-Saver's sequence for the F V2 (its requirements on `version`, `info`, `help`, the sweep and
`capture`), the stock shell's manners, and the update over USB."""
import math, os, re, select, subprocess, sys, tempfile, termios, time, tty, zlib

sim, image = sys.argv[1:3]
work = tempfile.mkdtemp()
port = os.path.join(work, "vna")
flash, drive = os.path.join(work, "flash"), os.path.join(work, "drive")
failed = 0


def check(what, ok, detail=""):
    global failed
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {what}{': ' + str(detail) if detail != '' else ''}")


def start():
    p = subprocess.Popen([sim], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL)
    p.stdin.write(f"flash {flash}\ndrive {drive}\ndut ant\nserve {port}\n".encode())
    p.stdin.flush()
    for _ in range(100):
        if os.path.exists(port):
            break
        time.sleep(.05)
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY)
    tty.setraw(fd)
    return p, fd


def read_until(fd, ends, timeout=20, size=None):
    data, limit = b"", time.time() + timeout
    while time.time() < limit:
        if select.select([fd], [], [], .2)[0]:
            data += os.read(fd, 65536)
            if size and len(data) >= size or not size and data.endswith(ends):
                return data
    raise SystemExit(f"FAIL nothing more after {data[-80:]!r}")


def ask(fd, line, timeout=20):
    """As NanoVNA-Saver: the line and CR, then everything up to the prompt, without the echo."""
    os.write(fd, line.encode() + b"\r")
    text = read_until(fd, b"ch> ", timeout).decode()
    lines = text.replace("\r", "").split("\n")
    assert lines[0].strip() == line, lines[0]
    return [x.strip() for x in lines[1:-1]]


p, fd = start()
os.write(fd, b"\r")
read_until(fd, b"ch> ")
info = "\n".join(ask(fd, "info"))
check("info names the F V2", "NanoVNA-F_V2" in info)
v = ask(fd, "version")
m = re.match(r"(.*\s+)?(\d+)\.(\d+)\.(\d+)", v[0])
check("version between 0.5.0 and 0.7.1", m and (0, 5, 0) <= tuple(map(int, m.groups()[1:])) < (0, 7, 1), v[0])
names = {w.rstrip(":") for x in ask(fd, "help") for w in x.split() if w.endswith(":")} | set(" ".join(ask(fd, "help")).split())
check("help lists scan, data, frequencies, capture", {"scan", "data", "frequencies", "capture"} <= names)
n = 101
t = time.time()
ask(fd, f"scan 13000000 15000000 {n}")
took = time.time() - t
f = [int(x) for x in ask(fd, "frequencies")]
check("scan, then frequencies", len(f) == n and f[0] == 13000000 and f[-1] == 15000000, f"{took:.1f} s")
for ch in 0, 1:
    d = [tuple(map(float, x.split())) for x in ask(fd, f"data {ch}")]
    check(f"data {ch}", len(d) == n and all(len(x) == 2 and math.hypot(*x) < 1.2 for x in d))
t = time.time()
os.write(fd, b"capture\r")
shot = read_until(fd, b"", 20, len(b"capture\r\n") + 768000 + 4)
check("capture is 768000 bytes", len(shot) == 9 + 768000 + 4 and shot.endswith(b"ch> "), f"{time.time() - t:.1f} s")
check("a bad command answers with a ?", ask(fd, "bogus") == ["bogus?"])
check("too few points in scan refused or answered", bool(ask(fd, "scan 1 2 3")))
check("rubbish doesn't upset it", bool(ask(fd, "scan 99999999999999999999 -4 x")) and ask(fd, "version") == v)
os.write(fd, b"x" * 600 + b"\r")
read_until(fd, b"ch> ")
check("nor does a very long line", ask(fd, "version") == v)

# A calibration and settings survive the power going off.
ask(fd, "scan 1500000 31000000 101")
ask(fd, "cal reset")
for part, step in ("open", "open"), ("short", "short"), ("load", "load"):
    ask(fd, f"simdut {part}")
    ask(fd, f"cal {step}")
ask(fd, "cal done")
ask(fd, "simdut load")
worst = max(math.hypot(*map(float, x.split()[1:3])) for x in ask(fd, "scan 1500000 31000000 101 3"))
check("calibrated load", worst < .02, f"{worst:.4f}")
ask(fd, "saveconfig")

# The update, whole.
def update(data, crc=None):
    os.write(fd, b"update %d %08x\r" % (len(data), zlib.crc32(data) if crc is None else crc))
    got = read_until(fd, (b"ready\r\n", b"ch> "))
    if not got.endswith(b"ready\r\n"):
        return got
    for i in range(0, len(data), 256):
        os.write(fd, data[i:i + 256])
        got = read_until(fd, (b"ok\r\n", b"ch> "))
        if got.endswith(b"ch> "):
            return got
    return read_until(fd, b"ch> ")

firmware = open(image, "rb").read()
got = update(b"\0" * 4096)
check("an update that isn't a firmware is refused", b"not a firmware" in got)
got = update(firmware, 1)
check("a damaged one is refused", b"written" not in got, got.decode().strip().split("\r\n")[0])
check("and leaves no file", "UPDATE.BIN" not in " ".join(ask(fd, "files")).upper())
t = time.time()
got = update(firmware)
check("the real one is written", b"update: written" in got, f"{time.time() - t:.0f} s")
check("it is on the drive", "UPDATE.BIN" in " ".join(ask(fd, "files")).upper(), ask(fd, "files"))
os.close(fd)
p.kill(); p.wait()
open(drive, "ab").close()

raw = open(drive, "rb").read()
i = raw.find(firmware)
check("in one piece, byte for byte", i > 0)
r = subprocess.run(["/sbin/fsck_msdos", "-n", drive], capture_output=True, text=True)
check("the drive is in order (fsck_msdos)", r.returncode == 0, (r.stdout + r.stderr).strip().splitlines()[-1:])

os.unlink(port) if os.path.lexists(port) else None
p, fd = start()
os.write(fd, b"\r")
read_until(fd, b"ch> ")
ask(fd, "simdut load")
worst = max(math.hypot(*map(float, x.split()[1:3])) for x in ask(fd, "scan 1500000 31000000 101 3"))
check("still calibrated after a restart", worst < .02, f"{worst:.4f}")
os.close(fd)
p.kill()
print("apps:", "all passed" if not failed else f"{failed} failed")
sys.exit(bool(failed))
