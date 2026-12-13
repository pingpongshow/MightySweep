"""The NanoVNA V2's and the LiteVNA's binary commands on the simulator's serial port, as NanoVNA-Saver sends them.

    python3 tests/v2_usb.py build/v2/sim build/litevna64/sim"""
import os, re, select, struct, subprocess, sys, tempfile, time, tty

failed = 0


def check(what, ok, detail=""):
    global failed
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} {what}{': ' + str(detail) if detail != '' else ''}")


def take(fd, n, timeout=20):
    data, limit = b"", time.time() + timeout
    while len(data) < n and time.time() < limit:
        if select.select([fd], [], [], .1)[0]: data += os.read(fd, 65536)
    return data


def prompt(fd):
    data = b""
    for _ in range(100):
        if select.select([fd], [], [], .1)[0]: data += os.read(fd, 65536)
        if data.endswith(b"ch> "): return data.decode()
    raise SystemExit(f"FAIL no prompt after {data[-80:]!r}")


def w8(a, v): return struct.pack("<BBQ", 0x23, a, v)
def w2(a, v): return struct.pack("<BBH", 0x21, a, v)
def w1(a, v): return struct.pack("<BBB", 0x20, a, v)


def records(data):
    out = []
    for i in range(0, len(data), 32):
        r = data[i:i + 32]
        c = 0x46
        for b in r[:31]: c = ((c ^ ((c << 1) | 1)) ^ b) & 255
        assert c == r[31], f"checksum of record {i // 32}"
        fr, fi, ar, ai, br, bi, k = struct.unpack_from("<iiiiiiH", r)
        out.append((k, complex(ar, ai) / complex(fr, fi), complex(br, bi) / complex(fr, fi)))
    return out


def sweep(fd, start, step, n, per=1):
    os.write(fd, bytes(8) + w8(0, start) + w8(0x10, step) + w2(0x20, n) + w2(0x22, per) + w1(0x30, 0))
    got, left = b"", n * per
    while left:
        k = min(left, 255)
        os.write(fd, bytes([0x18, 0x30, k]))
        part = take(fd, 32 * k)
        assert len(part) == 32 * k, f"{len(part)} of {32 * k} bytes"
        got += part
        left -= k
    return records(got)


for sim, name, version, high, size in (sys.argv[1], "V2", (2, 1, 2, 1, 3), 3000000000, 256), (sys.argv[2], "LiteVNA 64", (2, 1, 2, 2, 2), 4000000000, 1024):
    port = os.path.join(tempfile.mkdtemp(), "vna")
    p = subprocess.Popen([sim], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    setup = "tap 80 80\ntap 720 80\ntap 80 400\ntap 720 400\nwait 100\nfind Calibrate\nfind HF\n" + "".join(f"dut {x}\nfind Measure\nsettle\n" for x in ("open", "short", "load"))
    p.stdin.write((setup + f"find Add S21 steps\ndut thru\nfind Measure\nsettle\ndut load\nfind Measure\nsettle\nfind Done\ndut thru\nserve {port}\n").encode())
    p.stdin.flush()
    for _ in range(100):
        if os.path.exists(port): break
        time.sleep(.05)
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY)
    tty.setraw(fd)
    os.write(fd, bytes(8))
    os.write(fd, b"\r")
    check(f"{name}: it answers '2'", take(fd, 1) == b"2")
    os.write(fd, b"".join(bytes([0x10, a]) for a in range(0xF0, 0xF5)))
    check(f"{name}: its identity", tuple(take(fd, 5)) == version, version)
    os.write(fd, bytes([0x12, 0xD0, 0x11, 0x5C]))
    other = take(fd, 6)
    check(f"{name}: number and battery", len(other) == 6 and struct.unpack("<H", other[4:])[0] == (3960 if version[3] == 2 else 0))

    r = sweep(fd, 2000000, 250000, 101)
    check(f"{name}: 101 points, in order", [k for k, _, _ in r] == list(range(101)))
    check(f"{name}: corrected by its own calibration", max(abs(a) for _, a, _ in r) < .02 and max(abs(abs(b) - 1) for _, _, b in r) < .02,
          f"a through: S11 {max(abs(a) for _, a, _ in r):.4f}, S21 {min(abs(b) for _, _, b in r):.3f} to {max(abs(b) for _, _, b in r):.3f}")
    r = sweep(fd, 1000000, 1000000, 1023)
    check(f"{name}: 1023 points, more than it has itself", [k for k, _, _ in r] == list(range(1023)))
    r = sweep(fd, 10000000, 1000000, 11, 3)
    check(f"{name}: three values for each frequency", [k for k, _, _ in r] == [i // 3 for i in range(33)])
    r = sweep(fd, high - 5000000, 1000000, 11)
    check(f"{name}: nothing above its range, and no stop", all(a for _, a, _ in r[:6]) and not any(a or b for _, a, b in r[6:]))
    os.write(fd, bytes([0x18, 0x30, 4]))
    check(f"{name}: after the last point the first again", [k for k, _, _ in records(take(fd, 128))] == [0, 1, 2, 3])

    # A register's value may look like anything, the shell's bytes too.
    os.write(fd, w8(0, 0x0D0D0D) + w8(0x10, 0x6870) + bytes([0x12, 0x00, 0x12, 0x10]))
    check(f"{name}: values that look like text", struct.unpack("<II", take(fd, 8)) == (0x0D0D0D, 0x6870))

    os.write(fd, w1(0xEE, 0))
    head = take(fd, 5 + 480 * 320 * 2)
    check(f"{name}: a picture of the screen", head[:5] == struct.pack("<HHB", 480, 320, 16) and len(head) == 5 + 307200 and len(set(head[5:])) > 20)

    # The shell is there as well, from the first letter to the end of the line.
    os.write(fd, b"info\r")
    text = prompt(fd)
    check(f"{name}: the shell beside it", "MightySweep" in text and "3GHz" in text or "4GHz" in text)
    os.write(fd, b"scan 2000000 3000000 11 7\r")
    text = prompt(fd)
    check(f"{name}: scan", len(re.findall(r"^\d+ ", text, re.M)) == 11, text.splitlines()[1])
    os.write(fd, b"\r")
    check(f"{name}: and back", take(fd, 1) == b"2")
    os.write(fd, w1(0xEF, 0x5E))
    time.sleep(.5)
    p.kill()
    check(f"{name}: into its bootloader", b"update mode" in p.stderr.read())
print("V2 commands:", "all passed" if not failed else f"{failed} failed")
sys.exit(bool(failed))
