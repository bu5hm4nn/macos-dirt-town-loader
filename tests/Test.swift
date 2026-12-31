import Foundation

let fm = FileManager.default
let build = Bundle.main.executableURL!.deletingLastPathComponent()
let root = fm.temporaryDirectory.appendingPathComponent("DTM test \(UUID())")
try fm.createDirectory(at: root.appendingPathComponent("mods"), withIntermediateDirectories: true)
defer { try? fm.removeItem(at: root) }
let folder = root.appendingPathComponent("mods/hello")
try fm.copyItem(at: build.appendingPathComponent("fixtures/hello"), to: folder)
let manifest = folder.appendingPathComponent("mod.toml")
let ini = root.appendingPathComponent("mod_configs/hello.ini")
let log = root.appendingPathComponent("mods/modloader.log")
let original = try String(contentsOf: manifest, encoding: .utf8)

func check(_ value: Bool, _ why: String) {
    if !value { fatalError(why) }
}
func run(_ host: String = "host", mod: String = "hello", extra: [String] = [], expected: Int32 = 0, rejected: Bool = false, launcher: String = "dtm") throws -> String {
    let before = (try? Data(contentsOf: log).count) ?? 0
    let p = Process()
    p.executableURL = build.appendingPathComponent(launcher)
    p.arguments = ["--game", build.appendingPathComponent(host).path, "--root", root.path, mod, mod] + extra
    if rejected { p.environment = ProcessInfo.processInfo.environment.merging(["DTM_EXPECT_REJECTION": "1"]) { _, new in new } }
    try p.run()
    p.waitUntilExit()
    check(p.terminationReason == .exit && p.terminationStatus == expected, "Unexpected status \(p.terminationStatus)")
    let lines = String(decoding: try Data(contentsOf: log).dropFirst(before), as: UTF8.self)
    if expected != 0 { check(lines.isEmpty, "Invalid manifest reached the host") }
    return lines
}
let routeFolder = root.appendingPathComponent("mods/route_preview")
try fm.copyItem(at: build.appendingPathComponent("mods/route_preview"), to: routeFolder)
try fm.createDirectory(at: root.appendingPathComponent("mod_configs"), withIntermediateDirectories: true)
try "route directory = \(routeFolder.path)\n".write(to: root.appendingPathComponent("mod_configs/route_preview.ini"), atomically: true, encoding: .utf8)
for sdk in ["mods/route_preview", "community"] {
    try Data(contentsOf: build.appendingPathComponent("\(sdk)/route_preview.dylib")).write(to: routeFolder.appendingPathComponent("route_preview.dylib"), options: .atomic)
    let result = try run("routes", mod: "route_preview", extra: ["--windows-manifest"])
    check(result.contains("route_preview: Route 0 forward 1 reverse 2 (cost 55)") && result.contains("route_preview: initialized"), result)
}
print("PASS: one route_preview source and manifest against both MLApi v5 headers")
let preflight = try run("plain", extra: ["--check"])
check(preflight.isEmpty, "--check must not start the plugin host")
let adapterArgs = ["--adapter", build.appendingPathComponent("test-adapter.dylib").path]
let adapted = try run("adapter-host", extra: adapterArgs)
check(adapted.contains("engine=1 tick=1 frame=1") && adapted.contains("tick 42") && adapted.contains("frame 42 gui=0"), adapted)
let mismatch = try run("plain", extra: adapterArgs, expected: 0, rejected: true)
check(mismatch.contains("UUID mismatch") && !mismatch.contains("hello: initialized"), mismatch)
let loaderConfig = root.appendingPathComponent("mod_configs/mod_loader.ini")
try Data("extended luau = true\n".utf8).write(to:loaderConfig,options:.atomic)
let world = try run("world")
try Data("extended luau = false\n".utf8).write(to:loaderConfig,options:.atomic)
check(world.contains("world.move failed for test_vehicle") && world.contains("world.move rejected"), world)
let plain = try run("plain")
let version = try String(contentsOf: build.deletingLastPathComponent().appendingPathComponent("VERSION"), encoding: .utf8).trimmingCharacters(in: .newlines)
check(plain.contains("loader: macOS v\(version)\n"), "Runtime version differs from VERSION")
check(plain.contains("game=unknown version=unknown"), plain)
check(plain.contains("hello; tick=0 frame=0") && !plain.contains("tick 42"), plain)
let seeded = try String(contentsOf: ini, encoding: .utf8)
check(seeded.contains("greeting = welcome\n") && seeded.contains("test HUD = Ctrl+Shift+H") && seeded.contains("# Show the native toast"), "Missing settings or help")
try "# keep\nother = 3\ngreeting = hi\n".write(to: ini, atomically: true, encoding: .utf8)
let events = try run()
check(events.contains("hi; tick=1 frame=1") && events.components(separatedBy: "tick 42").count == 2, events)
check(events.contains("frame 43 gui=1"), events)
check(try String(contentsOf: ini, encoding: .utf8).hasPrefix("# keep\nother = 3\n"), "Lost comments")
let dependent = """
requires = ["ROUTE_PREVIEW"]
game = "any"
needs = [
    "hello.dll", # map only this mod's binary
    "extras/test.txt"
]
events = ["tick", "frame"]
[[setting]]
name = "greeting"
default = "hello"
[[setting]]
name = "Show speed"
default = true
[[setting]]
name = "limit"
default = 2.5
control = "number"
min = 0
max = 10
step = 0.1
"""
let multi = ["--windows-manifest", "route_preview"]
try dependent.write(to: manifest, atomically: true, encoding: .utf8)
_ = try run(extra: multi, expected: 2) // missing required file
let extras = folder.appendingPathComponent("extras")
try fm.createDirectory(at: extras, withIntermediateDirectories: true)
try Data().write(to: extras.appendingPathComponent("test.txt"))
_ = try run(extra: ["--windows-manifest"], expected: 2) // not explicitly selected
try "\u{feff}GR_EETING = ignored\nGREETING = edited # keep this\n".write(to: ini, atomically: true, encoding: .utf8)
let ordered = try run(extra: multi)
check(ordered.contains("edited; tick=1 frame=1") && ordered.components(separatedBy: "hello: initialized")[0].contains("route_preview: initialized"),ordered)
let after = try String(contentsOf: ini,encoding: .utf8)
check(after.contains("GREETING = welcome # keep this") && after.contains("Show speed = true") && after.contains("limit = 2.5"),after)
for invalid in [dependent.replacingOccurrences(of: "ROUTE_PREVIEW", with: "hello"),
                dependent.replacingOccurrences(of: "extras/test.txt", with: "../hello/mod.toml"),
                dependent.replacingOccurrences(of: "limit", with: "SHOW_SPEED")] {
    try invalid.write(to: manifest, atomically: true, encoding: .utf8)
    _ = try run(extra: multi,expected: 2)
}
try original.write(to: manifest, atomically: true, encoding: .utf8)
_ = try run(mod: "_parked", expected: 2)
print("PASS: dependency ordering, required files, parked mods, typed defaults, INI generation and preservation")
// Syntax not accepted by the former line-by-line JSON parser.
let portable = """
name = 'Portable #1'
description = '''A multi-line
literal with # and = inside.'''
loader = '4.1.8'
game = ['any',]
needs = ['hello.dll', 'extras\\test.txt',]
events = ['tick', # comment
          'frame',]
[[setting]]
name = 'greeting'
default = 'hello'
[[setting]]
name = 'Hex value'
default = 0x2a
help = "Unicode \\U0001F69A"
[[setting]]
name = 'Grouped number'
default = 1_024
"""
try ("\u{feff}" + portable.replacingOccurrences(of:"\n",with:"\r\n")).write(to:manifest,atomically:true,encoding:.utf8)
let parsed = try run(extra:["--windows-manifest"])
check(parsed.contains("hello: initialized"),parsed)
let typed = try String(contentsOf:ini,encoding:.utf8)
check(typed.contains("Hex value = 42") && typed.contains("Grouped number = 1024") && typed.contains("Unicode 🚚"),"Upstream default conversion or TOML string parsing failed")
for bad in ["[unknown]\n"+portable, "enabled = 1\n"+portable, "author = \"\\u0000\"\n"+portable,
            portable.replacingOccurrences(of:"'hello.dll'",with:"['hello.dll']"),
            portable.replacingOccurrences(of:"extras\\test.txt",with:"..\\unsafe"),
            portable.replacingOccurrences(of:"'tick'",with:"true"),
            portable.replacingOccurrences(of:"['any',]",with:"[]")] {
    try bad.write(to:manifest,atomically:true,encoding:.utf8)
    _ = try run(extra:["--windows-manifest"],expected:2)
}
try original.write(to:manifest,atomically:true,encoding:.utf8)
print("PASS: veilednet TOML literals, multiline strings, Windows paths, CRLF, comments, Unicode and numeric settings")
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
for version in ["4.0.12", "4.1", "4.1.1", "4.1.4", "4.1.5", "4.1.6", "4.1.7", "4.1.8", "4.2", "5.0", "4.x"] {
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
let nativeHost = ["--macloader", build.appendingPathComponent("fyf-tests/host.dylib").path]
try installFixture("fyf-tests")
_ = try run("fyf-game", extra: nativeHost, expected: 2) // production rejects a non-release host before launch
let refused = try run("plain", extra: nativeHost, rejected: true, launcher: "fyf-tests/dtm")
check(refused.contains("UUID mismatch") && !refused.contains("hello: initialized"), refused)
let dryGuest = try run("fyf-game", extra: ["--check"] + nativeHost, launcher: "fyf-tests/dtm")
check(dryGuest.isEmpty, "--check must not initialize guest plugins")
let bridged = try run("fyf-game", extra: nativeHost, launcher: "fyf-tests/dtm")
check(bridged.contains("walker at 1 3 4") && bridged.contains("delivered_long_machine_name at 2 3 4"), bridged)
check(bridged.contains("no machine") && bridged.components(separatedBy: "fresh frame").count == 4, bridged)
check(bridged.components(separatedBy: "hello: unknown simulator").count == 5 &&
      bridged.components(separatedBy: "hello: local simulator").count == 6, bridged)
print("PASS: MLApi v5 offline session, non-members, stale frames and four independent authority refusals")
check(bridged.components(separatedBy: "frame without site").count == 4, bridged)
_ = try run("fyf-game", extra: nativeHost + adapterArgs, expected: 2)
print("PASS: native guest bridge, machine scope, positions, ImGui, stale sites and UUID rejection")
let dataArgs = nativeHost + ["--windows-manifest"]
func asset(_ name: String, _ text: String) throws {
    let target = root.appendingPathComponent("mods/" + name)
    try fm.createDirectory(at: target.deletingLastPathComponent(),withIntermediateDirectories:true)
    try Data(text.utf8).write(to:target,options:.atomic)
}
try asset("trailer_meta/mod.toml","[[spawner_trailer]]\ntrailer = \"demo_trailer\"\ncombination = \"demo_combo\"\n")
let trailerMetadata=try run("fyf-game",mod:"trailer_meta",extra:dataArgs,launcher:"fyf-tests/dtm")
check(trailerMetadata.contains("trailer_meta: data-only package"),trailerMetadata)
try asset("trailer_meta/mod.toml","[[spawner_trailer]]\ntrailer = \"bad:delimiter\"\n")
_ = try run("fyf-game",mod:"trailer_meta",extra:dataArgs,expected:2,launcher:"fyf-tests/dtm")
try asset("base/override/props.toml","base")
try asset("base/override/lang/sample.toml","loser")
try asset("unselected/override/bad.toml","not selected")
try asset("_parked/override/bad.toml","parked")
try asset("disabled/mod.toml","enabled = false")
try asset("disabled/override/bad.toml","disabled")
try asset("flat/mod.toml","requires = [\"base\"]\nneeds = [\"lang/Sample.toml\"]")
try asset("flat/lang/Sample.toml","winner")
try asset("flat/docs/readme.txt","ignored")
try asset("flat/README.md","ignored")
let selection = dataArgs + ["base","_parked","disabled"]
let dataResult = try run("fyf-game",mod:"flat",extra:selection,launcher:"fyf-tests/dtm")
check(dataResult.contains("base: data-only package") && dataResult.contains("flat: data-only package"),dataResult)
try asset("editor/mod.toml", #"""
requires = ["flat"]
[[site_edit]]
file = "LANG/Sample.toml"
find = "winner"
replace = "edited"
[[site_edit]]
file = "machines/demo.toml"
find = "mass=42"
replace = "mass=43"
spawner_display = "Demo 44"
[[site_edit]]
file = "machines/demo.toml"
find = "old\n"
[[site_edit]]
file = "machines/demo.toml"
find = "repeat"
replace = "wrong"
append = "also wrong"
[[site_edit]]
file = "missing.toml"
append = "ignored"
"""#)
try asset("later/mod.toml", #"""
requires = ["editor"]
[[site_edit]]
file = "machines/demo.toml"
find = "mass=43"
replace = "mass=44"
append = "\nextra\n"
"""#)
_ = try run("fyf-game",mod:"later",extra:selection+["editor","flat"],launcher:"fyf-tests/dtm")
let untouched=try String(contentsOf:root.appendingPathComponent("mods/flat/lang/Sample.toml"),encoding:.utf8)
check(untouched=="winner","site_edit changed the user's file")
for invalid in ["file='../bad'\nappend='x'", "file='a.toml'\nreplace='x'", "file='a.toml'\nfind=3", "file='/bad'\nappend='x'", "file='a.dylib'\nappend='x'"] {
    try asset("invalid/mod.toml","[[site_edit]]\n"+invalid)
    _ = try run("fyf-game",mod:"invalid",extra:dataArgs,expected:2,launcher:"fyf-tests/dtm")
}
print("PASS: upstream site_edit on pack and winning loose data, ordering, deletion, append, labels, invalid and ambiguous edits")
_ = try run("fyf-game",mod:"flat",extra:dataArgs,expected:2,launcher:"fyf-tests/dtm")
_ = try run("plain",mod:"base",extra:["--windows-manifest"],expected:2)
try asset("mixed/mod.toml","needs = [\"mixed.dll\", \"lang/sample.toml\"]\nrequires = [\"base\"]")
try asset("mixed/override/lang/sample.toml","winner")
_ = try run("fyf-game",mod:"mixed",extra:selection,expected:2,launcher:"fyf-tests/dtm")
try fm.copyItem(at:build.appendingPathComponent("windows/hello.dylib"),to:root.appendingPathComponent("mods/mixed/mixed.dylib"))
_ = try run("fyf-game",mod:"mixed",extra:selection,launcher:"fyf-tests/dtm")
try fm.createSymbolicLink(at:root.appendingPathComponent("mods/base/override/link"),withDestinationURL:folder)
_ = try run("fyf-game",mod:"flat",extra:selection,expected:2,launcher:"fyf-tests/dtm")
try asset("unsafe/override/nested/native.dylib","not data")
_ = try run("fyf-game",mod:"unsafe",extra:dataArgs,expected:2,launcher:"fyf-tests/dtm")
print("PASS: selected loose data, mixed mods, dependency precedence, isolation, symlinks and missing binaries")
let info = root.appendingPathComponent("mods/machine_info")
try fm.copyItem(at: build.appendingPathComponent("mods/machine_info"), to: info)
for sdk in ["mods/machine_info", "community"] {
    try Data(contentsOf: build.appendingPathComponent("\(sdk)/machine_info.dylib")).write(to: info.appendingPathComponent("machine_info.dylib"), options: .atomic)
    let diagnostics = try run("fyf-game", mod: "machine_info", extra: nativeHost + ["--windows-manifest"], launcher: "fyf-tests/dtm")
    check(diagnostics.contains("machine_info: controlled: walker") && diagnostics.contains("machine_info: controlled: delivered_long_machine_name"), diagnostics)
}
let missing = try run("routes", mod: "machine_info", extra: ["--windows-manifest"])
check(missing.contains("No site-step service"), missing)
print("PASS: portable machine_info on both SDK headers; no-provider fallback")
let allEvents = "\"tick\", \"frame\", \"draw_item\", \"trailer_item\", \"trailer_mask\", \"physics_step\", \"machine_panel\", \"cab_screen\", \"camera\""
try original.replacingOccurrences(of: "\"tick\", \"frame\"", with: allEvents).write(to: manifest, atomically: true, encoding: .utf8)
try installFixture("events")
let allDelivered = try run("adapter-host", extra: adapterArgs)
check(allDelivered.contains("nine event types delivered; shared camera and cab chains passed"), allDelivered)
print("PASS: camera and cab callbacks coexist with chained provider calls; wrong targets rejected")
print("PASS: nine MLApi event types, mask chaining, fault cutoff and HUD state")
let upstream = build.deletingLastPathComponent().appendingPathComponent("upstream")
for (fixture, path) in [("windows", "mod.toml"), ("community", "community/mod.toml")] {
    try Data().write(to: ini, options: .atomic)
    try Data(contentsOf: upstream.appendingPathComponent(path)).write(to: manifest, options: .atomic)
    try installFixture(fixture)
    _ = try run(expected: 2)
    let result = try run(extra: ["--windows-manifest"])
    check(result.contains("ready: Ctrl+H says hello in a site") && result.contains("hello: initialized"), result)
    try Data().write(to: ini, options: .atomic)
    let guest = try run("fyf-game", extra: nativeHost + ["--windows-manifest"], launcher: "fyf-tests/dtm")
    check(guest.contains("ready: Ctrl+H says hello in a site") && guest.contains("hello: initialized"), guest)
    print("PASS: unchanged \(fixture) SDK example and manifest")
}
print("PASS: native launch, Steam arguments, binding, settings, dispatch, subscriber limits and version checks")
