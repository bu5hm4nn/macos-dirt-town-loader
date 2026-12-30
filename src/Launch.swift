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

// A deliberately small TOML profile. Never silently skip an unsupported directive.
func manifest(_ text: String, id: String, binary: URL, windows: Bool) throws -> Plugin? {
    var plugin = Plugin(id: id, path: binary.path)
    var headers = Set<String>()
    var settings = [[String: String]]()
    var trailerSection = false
    var enabled = true
    let decoder = JSONDecoder()
    var pending = ""
    for (index, line) in text.split(omittingEmptySubsequences: false, whereSeparator: \.isNewline).enumerated() {
        let error = LaunchError("\(id)/mod.toml:\(index+1): unsupported or invalid entry")
        var quoted = false, escaped = false
        var content = line.prefix { ch in
            if escaped { escaped = false; return true }
            if quoted && ch == "\\" { escaped = true }
            else if ch == "\"" { quoted.toggle() }
            return quoted || ch != "#"
        }.trimmingCharacters(in: .whitespaces)
        if quoted { throw error }
        if content.isEmpty { continue }
        if !pending.isEmpty {
            content = pending + " " + content
            pending = ""
        }
        if let split = content.firstIndex(of: "="), content[content.index(after: split)...].trimmingCharacters(in: .whitespaces).hasPrefix("["), !content.hasSuffix("]") {
            pending = content
            continue
        }
        if content == "[[setting]]" { trailerSection=false; settings.append([:]); continue }
        if content == "[[spawner_trailer]]" { trailerSection=true; plugin.trailers.append([:]); continue }
        guard !quoted, let eq = content.firstIndex(of: "=") else { throw error }
        let key = content[..<eq].trimmingCharacters(in: .whitespaces)
        let raw = content[content.index(after: eq)...].trimmingCharacters(in: .whitespaces)
        func decode<T: Decodable>(_ type: T.Type) throws -> T {
            guard let result = try? decoder.decode(type, from: Data(raw.utf8)) else { throw error }
            return result
        }
        if trailerSection {
            let i=plugin.trailers.count-1
            let value=try decode(String.self)
            guard ["trailer","combination"].contains(key), plugin.trailers[i][key]==nil,
                  !value.isEmpty, value.utf8.count<=128,
                  value.range(of:"^[a-zA-Z0-9_.-]+$",options:.regularExpression) != nil,
                  !value.contains(where: \.isNewline) else { throw error }
            plugin.trailers[i][key]=value
            continue
        }
        if !settings.isEmpty {
            let i = settings.count - 1
            guard ["name", "default", "help", "control", "options", "min", "max", "step"].contains(key), settings[i][key] == nil else { throw error }
            if key == "options" {
                _ = try decode([String].self)
                settings[i][key] = raw
            } else if ["default", "min", "max", "step"].contains(key), !raw.hasPrefix("\"") {
                if raw == "true" || raw == "false" { settings[i][key] = raw }
                else if let integer = Int64(raw) { settings[i][key] = String(integer) }
                else if let number = Double(raw), number.isFinite {
                    settings[i][key] = String(format: "%g", locale: Locale(identifier: "en_US_POSIX"), number)
                } else { throw error }
            } else { settings[i][key] = try decode(String.self) }
            continue
        }
        guard headers.insert(key).inserted else { throw error }
        switch key {
        case "enabled": enabled = try decode(Bool.self)
        case "events": plugin.events = try decode([String].self)
        case "needs": plugin.needs = try decode([String].self)
        case "requires": plugin.requires = try decode([String].self).map { $0.lowercased() }
        case "game":
            let list = raw.hasPrefix("[") ? try decode([String].self) : [try decode(String.self)]
            guard !list.isEmpty else { throw error }
            plugin.games = list.map { $0.lowercased() }
        case "loader":
            // Community Loader 4.0.12 accepts veilednet's numbering through 4.1.x.
            let version = try decode(String.self)
            let parts = version.split(separator: ".", omittingEmptySubsequences: false)
            guard (2...3).contains(parts.count), parts.allSatisfy({ UInt($0) != nil }),
                  let major = UInt(parts[0]), let minor = UInt(parts[1]),
                  major < 4 || (major == 4 && minor <= 1) else {
                throw LaunchError("\(id): unsupported loader requirement \(version) (expected up to 4.1.x)")
            }
        case "name", "description", "version", "author": _ = try decode(String.self)
        default: throw error
        }
    }
    guard pending.isEmpty else { throw LaunchError("\(id): unterminated array") }
    guard enabled else { return nil }
    guard plugin.trailers.allSatisfy({ $0["trailer"] != nil }) else { throw LaunchError("\(id): missing trailer id") }
    guard windows || (plugin.needs.contains(binary.lastPathComponent) && headers.contains("game")) else { throw LaunchError("\(id): missing game or native library in needs") }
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
                if !explicit && parts.isEmpty && ["mod.toml","readme.txt","readme.md","docs","loader","official","sites"].contains(name) { continue }
                let info = try url.resourceValues(forKeys: [.isSymbolicLinkKey,.isDirectoryKey,.isRegularFileKey,.fileSizeKey])
                guard info.isSymbolicLink != true else { throw LaunchError("\(mod.id): symlink in override tree") }
                let path = parts + [name]
                if info.isDirectory == true { try collect(url,path); continue }
                if ["dll","dylib","so","exe","zip"].contains(url.pathExtension.lowercased()) {
                    if explicit { throw LaunchError("\(mod.id): binaries and packages are not overrides") }
                    continue
                }
                let rel = path.joined(separator:"/")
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
        if mod.dataOnly && names.isEmpty && mod.trailers.isEmpty { throw LaunchError("\(mod.id): no loose data files") }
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
    guard var spec = try manifest(contents.hasPrefix("\u{feff}") ? String(contents.dropFirst()) : contents, id: id, binary: binary, windows: windows) else { return nil }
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
    if !overrides.isEmpty {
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
        print("Preflight only: arm64 \(uuid), mode=\(mode), manifests=\(mods.map(\.id).joined(separator: ",")) overrides=\(overrides.count)")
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
