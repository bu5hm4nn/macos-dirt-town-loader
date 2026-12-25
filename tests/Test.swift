import Foundation

let fm = FileManager.default
let build = Bundle.main.executableURL!.deletingLastPathComponent()
let root = fm.temporaryDirectory.appendingPathComponent("DTM test \(UUID())")
try fm.createDirectory(at: root.appendingPathComponent("mods"), withIntermediateDirectories: true)
defer { try? fm.removeItem(at: root) }
let folder = root.appendingPathComponent("mods/hello")
try fm.copyItem(at: build.appendingPathComponent("mods/hello"), to: folder)
let manifest = folder.appendingPathComponent("mod.toml")
let ini = root.appendingPathComponent("mod_configs/hello.ini")
let log = root.appendingPathComponent("mods/modloader.log")
let original = try String(contentsOf: manifest, encoding: .utf8)

func check(_ value: Bool, _ why: String) {
    if !value { fatalError(why) }
}
func run(_ host: String = "host", mod: String = "hello", extra: [String] = [], expected: Int32 = 0) throws -> String {
    let before = (try? Data(contentsOf: log).count) ?? 0
    let p = Process()
    p.executableURL = build.appendingPathComponent("dtm")
    p.arguments = ["--game", build.appendingPathComponent(host).path, "--root", root.path, mod, mod] + extra
    try p.run()
    p.waitUntilExit()
    check(p.terminationReason == .exit && p.terminationStatus == expected, "Unexpected status \(p.terminationStatus)")
    let lines = String(decoding: try Data(contentsOf: log).dropFirst(before), as: UTF8.self)
    if expected != 0 { check(lines.isEmpty, "Invalid manifest reached the host") }
    return lines
}
let plain = try run("plain")
check(plain.contains("game=unknown version=unknown") && !plain.contains("Metal HUD requested"), plain)
check(plain.contains("hello; tick=0 frame=0") && !plain.contains("tick 42"), plain)
check(try String(contentsOf: ini, encoding: .utf8) == "greeting = welcome\n", "Missing setting")
try "# keep\nother = 3\ngreeting = hi\n".write(to: ini, atomically: true, encoding: .utf8)
let events = try run()
check(events.contains("hi; tick=1 frame=1") && events.components(separatedBy: "tick 42").count == 2, events)
check(events.contains("frame 43 gui=1"), events)
check(try String(contentsOf: ini, encoding: .utf8).hasPrefix("# keep\nother = 3\n"), "Lost comments")
let steam = try run(extra: ["--steam-command", build.appendingPathComponent("host").path, "--probe", "two words"])
check(steam.contains("hello: initialized"), steam)
_ = try run(extra: ["--steam-command", build.appendingPathComponent("plain").path], expected: 2)
try original.replacingOccurrences(of: "\"tick\", ", with: "").write(to: manifest, atomically: true, encoding: .utf8)
check(try run().contains("welcome; tick=0 frame=1"), "Undeclared tick accepted")
for (old, new) in [("true", "false"), ("hello.dylib", "hello.dll"), ("any", "windows-build"),
                   ("enabled = true", "enabled = false\nenabled = true"), ("[[setting]]", "[[invalid]]")] {
    try original.replacingOccurrences(of: old, with: new).write(to: manifest, atomically: true, encoding: .utf8)
    _ = try run(expected: 2)
}
_ = try run(mod: "../hello", expected: 2)
for version in ["4.0.12", "4.1", "4.1.1", "4.1.4", "4.2", "5.0", "4.x"] {
    try original.replacingOccurrences(of: "loader = \"2.0\"", with: "loader = \"\(version)\"").write(to: manifest, atomically: true, encoding: .utf8)
    let accepted = version.hasPrefix("4.0.") || version.hasPrefix("4.1")
    let result = try run(expected: accepted ? 0 : 2)
    if accepted { check(result.contains("hello: initialized"), result) }
}
func installFixture(_ name: String) throws {
    try Data(contentsOf: build.appendingPathComponent("\(name)/hello.dylib")).write(to: folder.appendingPathComponent("hello.dylib"), options: .atomic)
}
try original.write(to: manifest, atomically: true, encoding: .utf8)
try installFixture("limits")
check(try run().contains("hello: initialized"), "Expected 32 subscribers per event")
let upstream = build.deletingLastPathComponent().appendingPathComponent("upstream")
for (fixture, path) in [("windows", "mod.toml"), ("community", "community/mod.toml")] {
    try Data().write(to: ini, options: .atomic)
    try Data(contentsOf: upstream.appendingPathComponent(path)).write(to: manifest, options: .atomic)
    try installFixture(fixture)
    _ = try run(expected: 2)
    let result = try run(extra: ["--windows-manifest"])
    check(result.contains("ready: Ctrl+H says hello in a site") && result.contains("hello: initialized"), result)
    print("PASS: unchanged \(fixture) SDK example and manifest")
}
print("PASS: native launch, Steam arguments, binding, settings, dispatch, subscriber limits and version checks")
