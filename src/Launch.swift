import Foundation
import Darwin
import CryptoKit
import MachO

struct LaunchError: Error, CustomStringConvertible {
    let description: String
    init(_ text: String) { description = text }
}

struct Plugin: Encodable {
    let id: String
    let path: String
    var dataOnly = false
    var edits = [[String:String]]()
    var trailers = [[String:String]]()
    var events: [String] = []
    var defaults: [String: String] = [:]
    var help: [String: String] = [:]
    var order: [String] = []
    var requires: [String] = []
    var needs: [String] = []
    var games: [String] = []
}
struct Plan: Encodable {
    let adapter: String?
    let game: String
    let root: String
    let mods: [Plugin]
    let overrides: [String:String]
}

// veilednet owns TOML decoding. The Mac launcher owns binary selection,
// filesystem checks, build policy and the bounded launch plan.
func manifest(_ text: String, id: String, binary: URL, windows: Bool) throws -> Plugin? {
    let doc = DTMInspectManifest(text)
    if let reason = doc["error"] as? String { throw LaunchError("\(id)/mod.toml: \(reason)") }
    if doc["disabled"] as? Bool == true { return nil }
    guard let events = doc["events"] as? [String], let needs = doc["needs"] as? [String],
          let dependencies = doc["requires"] as? [String], let games = doc["games"] as? [String],
          let version = doc["loader"] as? String, let settings = doc["settings"] as? [[String:String]],
          let edits = doc["edits"] as? [[String:String]],
          let trailers = doc["trailers"] as? [[String:String]] else { throw LaunchError("\(id): invalid manifest result") }
    var plugin = Plugin(id:id, path:binary.path, trailers:trailers, events:events, requires:dependencies, needs:needs, games:games)
    for edit in edits {
        guard windows, let file=edit["file"], file.utf8.count <= 512,
              file.rangeOfCharacter(from:.controlCharacters) == nil,
              file.split(separator:"/",omittingEmptySubsequences:false).allSatisfy({ !$0.isEmpty && !$0.hasPrefix(".") }),
              !["dll","dylib","exe","so","zip"].contains((file as NSString).pathExtension),
              edit["find"] != nil || edit["append"] != nil else { throw LaunchError("\(id): invalid site_edit target or operation") }
    }
    plugin.edits=edits
    if !version.isEmpty {
        let parts = version.split(separator: ".", omittingEmptySubsequences: false)
        guard (2...3).contains(parts.count), parts.allSatisfy({ UInt($0) != nil }),
              let major = UInt(parts[0]), let minor = UInt(parts[1]),
              major < 4 || (major == 4 && minor <= 1) else {
            throw LaunchError("\(id): unsupported loader requirement \(version) (expected up to 4.1.x)")
        }
    }
    guard windows || (needs.contains(binary.lastPathComponent) && !games.isEmpty) else { throw LaunchError("\(id): missing game or native library in needs") }
    var declared = Set<String>()
    for row in settings {
        guard let key = row["name"], let value = row["default"], !key.isEmpty,
              key == key.trimmingCharacters(in: .whitespaces), !key.hasPrefix("#"), !key.hasPrefix(";"),
              !key.contains("="), (key + value).rangeOfCharacter(from: CharacterSet(charactersIn: "\r\n\0")) == nil,
              !key.hasPrefix("["),
              !(row["help"] ?? "").contains("\0") else { throw LaunchError("\(id): malformed setting") }
        let canonical = key.lowercased().split(whereSeparator: { $0 == " " || $0 == "\t" || $0 == "_" }).joined(separator: " ")
        guard !canonical.isEmpty, declared.insert(canonical).inserted else { throw LaunchError("\(id): duplicate or empty setting") }
        plugin.defaults[key] = value
        plugin.order.append(key)
        plugin.help[key] = row["help"]
    }
    return plugin
}

// Collect only loose data from explicitly selected packages. The private
// host receives files, never a user directory to scan for executable mods.
func dataFiles(_ mods: [Plugin], root: URL) throws -> [String:String] {
    let fm = FileManager.default
    var result = [String:String](), owners = [String:String]()
    var bytes = 0, visited = 0
    for mod in mods {
        let folder = root.appendingPathComponent("mods/\(mod.id)")
        let sub = folder.appendingPathComponent("override")
        let explicit = fm.fileExists(atPath: sub.path)
        if !mod.dataOnly && !explicit { continue }
        var names = Set<String>()
        func collect(_ dir: URL, _ parts: [String]) throws {
            // Directory enumeration can return /private/var while Foundation
            // resolves that same path as /var. Rebuild paths from the validated
            // root instead of mixing the two spellings in the launch plan.
            let info = try dir.resourceValues(forKeys: [.isDirectoryKey,.isSymbolicLinkKey])
            guard parts.count < 16, dir.resolvingSymlinksInPath().path == dir.path,
                  info.isDirectory == true, info.isSymbolicLink != true else {
                throw LaunchError("\(mod.id): invalid override directory")
            }
            for entry in try fm.contentsOfDirectory(at:dir, includingPropertiesForKeys:nil) {
                let url = dir.appendingPathComponent(entry.lastPathComponent)
                visited += 1
                let name = url.lastPathComponent.lowercased()
                guard visited <= 8192, !name.contains("\\"), !name.contains(":"), name.rangeOfCharacter(from: .controlCharacters) == nil else {
                    throw LaunchError("\(mod.id): unsupported override path or too many entries")
                }
                if name.hasPrefix(".") { continue }
                let info = try url.resourceValues(forKeys: [.isSymbolicLinkKey,.isDirectoryKey,.isRegularFileKey,.fileSizeKey])
                guard info.isSymbolicLink != true else { throw LaunchError("\(mod.id): symlink in override tree") }
                let path = parts + [name]
                let rel = path.joined(separator:"/")
                if !explicit && DTMSkipDataPath(rel + (info.isDirectory == true ? "/" : ""), parts.isEmpty) { continue }
                if info.isDirectory == true { try collect(url,path); continue }
                if ["dll","dylib","so","exe","zip"].contains(url.pathExtension.lowercased()) {
                    if explicit { throw LaunchError("\(mod.id): binaries and packages are not overrides") }
                    continue
                }
                guard info.isRegularFile == true, let size = info.fileSize, size > 0, size <= 256*1024*1024,
                      rel.utf8.count <= 512, names.insert(rel).inserted else {
                    throw LaunchError("\(mod.id): invalid or duplicate override \(rel)")
                }
                bytes += size
                guard bytes <= 512*1024*1024 else { throw LaunchError("Combined overrides exceed 512 MiB") }
                if let previous = owners[rel] {
                    FileHandle.standardError.write(Data("Override \(rel): \(mod.id) replaces \(previous)\n".utf8))
                }
                result[rel] = url.path
                owners[rel] = mod.id
            }
        }
        try collect(explicit ? sub : folder, [])
        if mod.dataOnly && names.isEmpty && mod.trailers.isEmpty && mod.edits.isEmpty { throw LaunchError("\(mod.id): no loose data files") }
    }
    // The pinned source host uses a bounded 64 KiB cache stamp.
    let prefix = Bundle.main.executableURL!.resolvingSymlinksInPath().deletingLastPathComponent().path.utf8.count
    guard result.keys.reduce(0, { $0 + prefix + $1.utf8.count + 128 }) <= 60000 else {
        throw LaunchError("Too many override paths for this host")
    }
    return result
}

func plugin(root: URL, id: String, windows: Bool) throws -> Plugin? {
    guard !id.isEmpty, id.utf8.allSatisfy({ (48...57).contains($0) || (65...90).contains($0) || (97...122).contains($0) || $0 == 45 || $0 == 95 }) else {
        throw LaunchError("Invalid plugin ID: \(id)")
    }
    if id.hasPrefix("_") { return nil }
    let folder = root.appendingPathComponent("mods/\(id)")
    let file = folder.appendingPathComponent("mod.toml")
    let binary = folder.appendingPathComponent("\(id).dylib")
    for url in [file, binary] {
        guard url.resolvingSymlinksInPath().path == url.path else { throw LaunchError("Unexpected symlink: \(url.path)") }
    }
    let fm = FileManager.default
    let override = folder.appendingPathComponent("override")
    let layout = windows && fm.fileExists(atPath: override.path)
    if layout && !fm.fileExists(atPath: file.path) {
        guard !fm.fileExists(atPath: binary.path), (try? fm.destinationOfSymbolicLink(atPath:file.path)) == nil else {
            throw LaunchError("\(id): a native plugin requires a regular mod.toml")
        }
        return Plugin(id:id,path:"",dataOnly:true)
    }
    let info = try file.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey])
    guard info.isRegularFile == true, let bytes = info.fileSize, bytes <= 1024*1024 else {
        throw LaunchError("\(id): expected a regular manifest up to 1 MiB")
    }
    let contents = try String(contentsOf: file, encoding: .utf8)
    guard var spec = try manifest(contents, id:id, binary:binary, windows:windows) else { return nil }
    spec.dataOnly = windows && !fm.fileExists(atPath: binary.path) && spec.events.isEmpty && !spec.needs.contains(where: { $0.lowercased().hasSuffix(".dll") || $0.lowercased().hasSuffix(".dylib") })
    for need in spec.needs + (spec.dataOnly ? [] : [binary.lastPathComponent]) {
        let name = need.replacingOccurrences(of: "\\", with: "/")
        let parts = name.split(separator: "/", omittingEmptySubsequences: false)
        guard !name.contains(":"), !name.contains("\0"), !parts.contains(where: { $0.isEmpty || $0 == ".." || $0 == "." }) else {
            throw LaunchError("\(id): unsafe required file")
        }
        let dll = windows && name.lowercased() == id.lowercased() + ".dll"
        let assetRoot = layout && name != binary.lastPathComponent ? override : folder
        let url = dll ? binary : assetRoot.appendingPathComponent(name)
        guard (dll || !name.lowercased().hasSuffix(".dll")), url.resolvingSymlinksInPath().path == url.path,
              (try? url.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile) == true else {
            throw LaunchError("\(id): unsupported or missing required file \(name)")
        }
    }
    return spec
}

// Only reorder explicitly selected mods. A manifest cannot authorize another binary.
func resolve(_ mods: [Plugin], game: URL) throws -> [Plugin] {
    var selected = [String:Plugin](), ordered = [Plugin]()
    for mod in mods {
        let id = mod.id.lowercased()
        guard selected[id] == nil else { throw LaunchError("Duplicate mod ID: \(mod.id)") }
        if !mod.games.isEmpty && !mod.games.contains("any") {
            guard mod.games.contains("8bc760ee0dcf"), try nativeUUID(game) == "CF5E3BC2-DA54-39D5-801C-3FD6C06C0FCB" else {
                throw LaunchError("\(mod.id): no matching verified native game build")
            }
        }
        selected[id] = mod
    }
    var visiting = Set<String>(), loaded = Set<String>()
    func visit(_ id: String) throws {
        if loaded.contains(id) { return }
        guard let mod = selected[id] else { throw LaunchError("Required mod not selected or disabled: \(id)") }
        guard visiting.insert(id).inserted else { throw LaunchError("Dependency cycle at \(id)") }
        for dependency in mod.requires { try visit(dependency) }
        visiting.remove(id)
        loaded.insert(id)
        ordered.append(mod)
    }
    for mod in mods { try visit(mod.id.lowercased()) }
    return ordered
}

// The supported Steam executable is a thin native arm64 image. Reject other
// images before starting an external provider, not only after loading it.
func nativeUUID(_ image: URL) throws -> String {
    let data = try Data(contentsOf: image, options: .mappedIfSafe)
    let invalid = LaunchError("Missing or invalid arm64 executable UUID: \(image.path)")
    return try data.withUnsafeBytes { bytes in
        var offset = MemoryLayout<mach_header_64>.size
        guard bytes.count >= offset else { throw invalid }
        let header = bytes.loadUnaligned(as: mach_header_64.self)
        guard header.magic == MH_MAGIC_64, header.cputype == CPU_TYPE_ARM64,
              header.filetype == MH_EXECUTE, Int(header.sizeofcmds) <= bytes.count - offset else { throw invalid }
        let end = offset + Int(header.sizeofcmds)
        for _ in 0..<header.ncmds {
            guard end - offset >= MemoryLayout<load_command>.size else { throw invalid }
            let command = bytes.loadUnaligned(fromByteOffset: offset, as: load_command.self)
            let size = Int(command.cmdsize)
            guard size >= MemoryLayout<load_command>.size, size <= end - offset else { throw invalid }
            if command.cmd == LC_UUID {
                guard size == MemoryLayout<uuid_command>.size else { throw invalid }
                return UUID(uuid: bytes.loadUnaligned(fromByteOffset: offset, as: uuid_command.self).uuid).uuidString
            }
            offset += size
        }
        throw invalid
    }
}

func launch() throws {
    let usage = "usage: dtm [--check] [--game PATH] [--root DIR] [--adapter PATH | --macloader PATH] [--windows-manifest] MOD ... [--steam-command %command%]"
    var checkOnly = false
    var adapter: String?, macloader: URL?
    var windows = false
    let fm = FileManager.default
    var game = fm.homeDirectoryForCurrentUser.appendingPathComponent("Library/Application Support/Steam/steamapps/common/Dirt Town/Dirt Town")
    var customRoot: URL?
    var names = [String](), steam: [String]?
    var args = CommandLine.arguments.dropFirst()
    while let arg = args.popFirst() {
        switch arg {
        case "--game", "--root":
            guard let path = args.popFirst() else { throw LaunchError(usage) }
            if arg == "--game" { game = URL(fileURLWithPath: path) }
            else { customRoot = URL(fileURLWithPath: path) }
        case "--adapter", "--macloader":
            guard adapter == nil, macloader == nil, let path = args.popFirst() else { throw LaunchError(usage) }
            let url = URL(fileURLWithPath: path).standardizedFileURL.resolvingSymlinksInPath()
            guard url.pathExtension == "dylib", try url.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile == true else {
                throw LaunchError("Expected a trusted native adapter dylib")
            }
            if arg == "--macloader" { macloader = url }
            else { adapter = url.path }
        case "--windows-manifest": windows = true
        case "--check": checkOnly = true
        case "--steam-command": steam = Array(args); args = []
        default:
            guard !arg.hasPrefix("-") else { throw LaunchError(usage) }
            if !names.contains(arg) { names.append(arg) }
        }
    }
    guard !names.isEmpty, names.count <= 128 else { throw LaunchError(usage) }
    game = game.standardizedFileURL.resolvingSymlinksInPath()
    if let steam {
        guard let exe = steam.first, URL(fileURLWithPath: exe).resolvingSymlinksInPath().path == game.path else {
            throw LaunchError("Steam command must start with the expected game executable")
        }
    }
    let root = (customRoot ?? game.deletingLastPathComponent()).standardizedFileURL.resolvingSymlinksInPath()
    let loader = Bundle.main.executableURL!.resolvingSymlinksInPath().deletingLastPathComponent().appendingPathComponent("libdtm.dylib")
    guard fm.isExecutableFile(atPath: game.path), fm.isReadableFile(atPath: loader.path), !loader.path.contains(":") else {
        throw LaunchError("Missing executable or invalid loader path: \(game.path), \(loader.path)")
    }
    let configs = root.appendingPathComponent("mod_configs")
    guard configs.resolvingSymlinksInPath().path == configs.path else { throw LaunchError("Unexpected mod_configs symlink") }
    if let host = macloader {
        // The native host scans its own mods folder. Keep it separate from the
        // launcher's explicit allowlist so no other code mods are auto-started.
        #if DTM_TEST_HOST
        // The separate fixture launcher can only select its own mock library.
        guard host.path == loader.deletingLastPathComponent().appendingPathComponent("host.dylib").path else {
            throw LaunchError("Test launcher only accepts its local fixture")
        }
        #else
        let digest = SHA256.hash(data: try Data(contentsOf: host, options: .mappedIfSafe))
        #if DTM_SOURCE_HOST
        // Compiled alongside the locally built library, never read from a sidecar at launch.
        let expected = SourceHost.sha256
        #else
        let expected = "33cf5ce776303909814a59c6a9c4202a6c1be3f36f5c4e99e994daa58a0337ed"
        #endif
        guard digest.map({ String(format: "%02x", $0) }).joined() == expected else {
            throw LaunchError("Host digest mismatch: use the libdtmodloader.dylib paired with this launcher")
        }
        guard try nativeUUID(game) == "CF5E3BC2-DA54-39D5-801C-3FD6C06C0FCB" else {
            throw LaunchError("Follow Your Feet bridge requires the verified public 8bc760ee0dcf arm64 executable")
        }
        #endif
        let hostRoot = loader.deletingLastPathComponent().appendingPathComponent("macloader")
        let hostMods = hostRoot.appendingPathComponent("mods")
        let folder = hostMods.appendingPathComponent("dtm_bridge")
        let bridge = folder.appendingPathComponent("dtm_bridge.dylib")
        guard !host.path.contains(":"), hostRoot.path.utf8.count < 900,
              hostRoot.path != root.path, bridge.resolvingSymlinksInPath().path == bridge.path,
              fm.isReadableFile(atPath: bridge.path),
              try fm.contentsOfDirectory(atPath: hostMods.path) == ["dtm_bridge"],
              try fm.contentsOfDirectory(atPath: folder.path) == ["dtm_bridge.dylib"] else {
            throw LaunchError("Expected an isolated build/macloader/mods/dtm_bridge folder; run make macloader-bridge")
        }
        guard setenv("ML_ROOT", hostRoot.path, 1) == 0 else { throw LaunchError("Cannot select native host directory") }
        unsetenv("ML_LOG")
        adapter = bridge.path
    }
    let mods = try resolve(names.compactMap { try plugin(root: root, id: $0, windows: windows) }, game: game)
    guard !mods.isEmpty else { throw LaunchError("No enabled plugins") }
    let overrides = windows ? try dataFiles(mods,root:root) : [:]
    let editCount = mods.reduce(0) { $0 + $1.edits.count }
    guard editCount <= 256 else { throw LaunchError("Too many site edits") }
    if !overrides.isEmpty || editCount > 0 {
        #if DTM_SOURCE_HOST || DTM_TEST_HOST
        guard macloader != nil else { throw LaunchError("Data overrides require the paired source host") }
        #else
        throw LaunchError("Data overrides require dtm-source and its paired source host")
        #endif
    }
    let plan = try JSONEncoder().encode(Plan(adapter: adapter, game: game.path, root: root.path, mods: mods, overrides: overrides))
    guard plan.count <= 128*1024 else { throw LaunchError("Selected manifests exceed the 128 KiB launch plan limit") }
    let inherited = ProcessInfo.processInfo.environment["DYLD_INSERT_LIBRARIES"] ?? ""
    guard inherited.isEmpty || steam != nil else { throw LaunchError("Existing DYLD_INSERT_LIBRARIES") }
    // Only one bootstrap: the optional macOS host opens DTM as its guest.
    let bootstrap = (macloader ?? loader).path
    let libraries = inherited.isEmpty ? bootstrap : inherited + ":" + bootstrap
    let events = Set(mods.flatMap(\.events))
    let render = (events.contains("camera") ? "C" : "") + (events.contains("cab_screen") ? "S" : "")
        + (events.contains("draw_item") ? "D" : "")
    if checkOnly {
        let uuid = try nativeUUID(game)
        let mode = macloader != nil ? "macloader" : (adapter != nil ? "adapter" : "standalone")
        print("Preflight only: arm64 \(uuid), mode=\(mode), manifests=\(mods.map(\.id).joined(separator: ",")) overrides=\(overrides.count) edits=\(editCount)")
        return
    }
    // Do not inherit activation from the caller. Enable only requested events.
    unsetenv("DTM_SPAWNER_TRAILERS")
    let trailers=mods.flatMap(\.trailers).map { ($0["trailer"] ?? "") + ":" + ($0["combination"] ?? "") }.joined(separator:",")
    if macloader != nil && !trailers.isEmpty && setenv("DTM_SPAWNER_TRAILERS",trailers,1) != 0 {
        throw LaunchError("Could not configure trailer categories")
    }
    unsetenv("DTM_RENDER_EVENTS")
    if macloader != nil && !render.isEmpty && setenv("DTM_RENDER_EVENTS",render,1) != 0 {
        throw LaunchError("Could not configure render events")
    }
    guard setenv("DYLD_INSERT_LIBRARIES", libraries, 1) == 0,
          setenv("DTM_PLAN", String(decoding: plan, as: UTF8.self), 1) == 0,
          chdir(game.deletingLastPathComponent().path) == 0 else { throw LaunchError(String(cString: strerror(errno))) }
    let argv = [game.path] + Array((steam ?? []).dropFirst())
    var pointers = argv.map { strdup($0) }
    guard !pointers.contains(where: { $0 == nil }) else { throw LaunchError("Out of memory") }
    pointers.append(nil)
    execv(game.path, &pointers)
    throw LaunchError(String(cString: strerror(errno)))
}

do { try launch() } catch {
    FileHandle.standardError.write(Data("dtm: \(error)\n".utf8))
    exit(2)
}
