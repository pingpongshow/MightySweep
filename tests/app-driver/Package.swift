// swift-tools-version: 6.0
// Runs MightyVNA's own driver (its VNACore library, unchanged) against the simulated analyser.
// MIGHTYVNA is the path of a checkout of the app.
import PackageDescription
import Foundation

let app = ProcessInfo.processInfo.environment["MIGHTYVNA"] ?? "../../../MightyVNA"
let package = Package(
    name: "Check",
    platforms: [.macOS(.v14)],
    dependencies: [.package(name: "MightyVNA", path: app)],
    targets: [.executableTarget(name: "Check", dependencies: [.product(name: "VNACore", package: "MightyVNA")],
                                swiftSettings: [.swiftLanguageMode(.v5)])]
)
