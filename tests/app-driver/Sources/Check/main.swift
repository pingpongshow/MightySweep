import Foundation
import VNACore

var failures = 0
func check(_ what: String, _ ok: Bool, _ detail: String = "") {
    print("\(ok ? "ok  " : "FAIL") \(what)\(detail.isEmpty ? "" : ": " + detail)")
    if !ok { failures += 1 }
}
func timed<T>(_ body: () throws -> T) rethrows -> (T, Double) {
    let t = Date()
    let r = try body()
    return (r, Date().timeIntervalSince(t))
}
func swr(_ g: Complex) -> Double { let m = min(g.magnitude, 0.9999); return (1 + m) / (1 - m) }

// `Check PORT h4`: the simulated NanoVNA-H4.
let h4 = CommandLine.arguments.contains("h4")
let (wide, high) = h4 ? (480, 320) : (800, 480)

// `Check PORT v2` or `litevna64`: the app's other driver, for the V2 family's binary commands.
if let model = CommandLine.arguments.first(where: { $0 == "v2" || $0 == "litevna64" }) {
    let driver = V2BinaryDriver(portPath: CommandLine.arguments[1])
    do {
        try driver.connect()
        check("\(model): connects", driver.info.protocolVersion == "1", "\(driver.info.model.name), \(driver.info.banner)")
        for n in [101, 401] {
            let (f, s) = try timed { try driver.sweep(start: 1_500_000, stop: 31_000_000, points: n) }
            let best = f.s11.map(swr).min() ?? 0
            check("\(model): sweep of \(n) points", f.frequencies.count == n && f.s11.count == n && f.s21.count == n && best < 1.3,
                  String(format: "%.1f s, best SWR %.2f", s, best))
        }
        let session = DeviceSession()
        session.attachForTesting(driver)
        let f = try await session.sweep(SweepConfiguration(start: 1_000_000, stop: 900_000_000, points: 1001))
        check("\(model): segmented sweep of 1001 points", f.frequencies.count == 1001 && f.s11.count == 1001)
        driver.disconnect()
        try driver.connect()
        check("\(model): connects again", driver.info.protocolVersion == "1")
    } catch {
        check("\(model): no exception", false, "\(error)")
    }
    print(failures == 0 ? "MightyVNA's V2 driver: all passed" : "MightyVNA's V2 driver: \(failures) failed")
    exit(failures == 0 ? 0 : 1)
}

let driver = ASCIIShellDriver(portPath: CommandLine.arguments[1])
var errors: [String] = []
driver.trafficHandler = { if $0.direction == .error { errors.append($0.text) } }
do {
    try driver.connect()
    let info = driver.info
    check("connects and knows the model", h4 ? info.model.name.contains("H4") : info.model.name.contains("F V2") || info.model.name.contains("F_V2"), info.model.name)
    check("firmware version read", info.firmwareVersion == "0.6.0", info.firmwareVersion)
    check("build time read", !info.buildTime.isEmpty, info.buildTime)
    check("screen size known", info.screen?.width == wide && info.screen?.height == high)
    for c in ["scan", "sweep", "data", "frequencies", "cal", "capture", "vbat", "pause", "resume", "save", "recall"] where !info.supports(c) {
        check("command \(c) offered", false)
    }
    check("battery", (info.batteryMillivolts ?? 0) > 3000, "\(info.batteryMillivolts ?? 0) mV")
    try driver.pause()

    for n in [101, 301] {
        let (f, s) = try timed { try driver.sweep(start: 1_500_000, stop: 31_000_000, points: n) }
        let best = f.s11.map(swr).min() ?? 0
        check("sweep of \(n) points", f.frequencies.count == n && f.s11.count == n && f.s21.count == n,
              String(format: "%.1f s, best SWR %.2f, first %.0f last %.0f", s, best, f.frequencies.first ?? 0, f.frequencies.last ?? 0))
        check("  its ends", f.frequencies.first == 1_500_000 && f.frequencies.last == 31_000_000)
    }

    let session = DeviceSession()
    session.attachForTesting(driver)
    // Every choice in the app's menu, and 607, whose last segment is 5 points (the stock firmware refuses under 11).
    // Not 302 or 303 (and so on): the driver itself rejects a segment of 1 or 2 points, whatever the analyser says.
    for n in [51, 201, 401, 501, 801, 1001, 607] {
        let wanted = SweepConfiguration(start: 1_000_000, stop: 60_000_000, points: n)
        let f = try await session.sweep(wanted)
        let step = zip(f.frequencies, f.frequencies.dropFirst()).map { $1 - $0 }
        check("segmented sweep of \(n) points", f.frequencies.count == n && f.s11.count == n && step.allSatisfy { $0 > 0 })
    }

    let (shot, s) = try timed { try driver.captureScreen() }
    check("screenshot", shot.width == wide && shot.height == high && shot.rgba.count == wide * high * 4, String(format: "%.1f s", s))

    // `Check PORT open`: a real analyser with nothing on its ports. Readings only: what follows below
    // replaces the calibration kept in it.
    if CommandLine.arguments.contains("open") {
        for (a, b) in [(1_500_000.0, 31_000_000.0), (48_000_000, 460_000_000), (800_000_000, 1_310_000_000), (1_000_000, 3_000_000_000)] {
            let f = try driver.sweep(start: a, stop: b, points: 101)
            let m = f.s11.map(\.magnitude), off = f.s11.map { hypot($0.re - 1, $0.im) }.max() ?? 9
            let through = 20 * log10(max(f.s21.map(\.magnitude).max() ?? 1, 1e-9))
            check(String(format: "open ports, %.0f to %.0f MHz", a / 1e6, b / 1e6), f.frequencies.count == 101 && off < 0.05 && through < -50,
                  String(format: "|S11| %.4f to %.4f, at most %.4f from an ideal open, S21 at most %.0f dB", m.min() ?? 0, m.max() ?? 0, off, through))
        }
        try driver.resume()
        driver.disconnect()
        try driver.connect()
        check("connects again", driver.info.firmwareVersion == "0.6.0")
        driver.disconnect()
        check("no driver errors", errors.isEmpty, errors.joined(separator: "; "))
        print(failures == 0 ? "MightyVNA's driver: all passed" : "MightyVNA's driver: \(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }

    // The analyser's own calibration, as the app's panel drives it.
    _ = try driver.sweep(start: 1_500_000, stop: 31_000_000, points: 301)
    _ = try driver.deviceCalibration("reset")
    let raw = try driver.sweep(start: 1_500_000, stop: 31_000_000, points: 101)
    for (part, sub) in [("open", "open"), ("short", "short"), ("load", "load"), ("thru", "thru"), ("load", "isoln")] {
        _ = try driver.sendRaw("simdut \(part)", timeout: 2)
        let (reply, took) = try timed { try driver.deviceCalibration(sub) }
        check("cal \(sub)", reply.isEmpty && took < 2.6, String(format: "%.1f s %@", took, reply))
    }
    let done = try driver.deviceCalibration("done")
    check("cal done", done.isEmpty, done)
    let status = try driver.sendRaw("cal", timeout: 2)
    check("cal status", status.contains("cal'ed"), status)
    _ = try driver.sendRaw("simdut load", timeout: 2)
    var f = try driver.sweep(start: 1_500_000, stop: 31_000_000, points: 101)
    check("a load reads as one once calibrated", (f.s11.map(\.magnitude).max() ?? 1) < 0.02,
          String(format: "%.4f (raw before: %.3f)", f.s11.map(\.magnitude).max() ?? 1, raw.s11.map(\.magnitude).max() ?? 0))
    _ = try driver.sendRaw("simdut thru", timeout: 2)
    f = try driver.sweep(start: 1_500_000, stop: 31_000_000, points: 101)
    let t = f.s21.map(\.magnitude)
    check("a through reads 0 dB", (t.min() ?? 0) > 0.98 && (t.max() ?? 2) < 1.02)
    _ = try driver.deviceCalibration("off")
    f = try driver.sweep(start: 1_500_000, stop: 31_000_000, points: 101)
    // Raw, the ports joined read about 10 dB high, as on the real analyser.
    let off = f.s21.map(\.magnitude)
    check("cal off gives raw readings", h4 ? abs((off.min() ?? 1) - 1) > 0.03 : (off.min() ?? 0) > 2, String(format: "%.2f", off.min() ?? 0))
    _ = try driver.deviceCalibration("on")
    f = try driver.sweep(start: 1_500_000, stop: 31_000_000, points: 101)
    check("cal on corrects again", (f.s21.map(\.magnitude).min() ?? 0) > 0.98)
    try driver.saveDeviceSlot(1)
    try driver.recallDeviceSlot(1)
    let touched = try driver.sendRaw("marker 1 freq 14200000", timeout: 2)
    check("a console command", touched.isEmpty, touched)
    let unknown = try driver.sendRaw("nosuchthing", timeout: 2)
    check("an unknown one", unknown == "nosuchthing?", unknown)
    try driver.resume()
    driver.disconnect()
    try driver.connect()
    check("connects again", driver.info.firmwareVersion == "0.6.0")
    driver.disconnect()
    check("no driver errors", errors.isEmpty, errors.joined(separator: "; "))
} catch {
    check("no exception", false, "\(error)")
}
print(failures == 0 ? "MightyVNA's driver: all passed" : "MightyVNA's driver: \(failures) failed")
exit(failures == 0 ? 0 : 1)
