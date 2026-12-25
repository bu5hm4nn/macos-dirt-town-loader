import Foundation
import Darwin

struct LaunchError: Error, CustomStringConvertible {
    let description: String
    init(_ text: String) { description = text }
}

struct Plugin: Encodable {
    let id: String
    let path: String
    var events: [String] = []
    var defaults: [String: String] = [:]
}
struct Plan: Encodable {
    let game: String
    let root: String
    let mods: [Plugin]
}

// A deliberately small TOML profile. Never silently skip an unsupported directive.
func manifest(_ text: String, id: String, binary: URL, windows: Bool) throws -> Plugin? {
    var plugin = Plugin(id: id, path: binary.path)
    var headers = Set<String>()
    var settings = [[String: String]]()
    var enabled = true
    let decoder = JSONDecoder()
    for (index, line) in text.split(omittingEmptySubsequences: false, whereSeparator: \.isNewline).enumerated() {
        let error = LaunchError("\(id)/mod.toml:\(index+1): unsupported or invalid entry")
        var quoted = false, escaped = false
        let content = line.prefix { ch in
            if escaped { escaped = false; return true }
            if quoted && ch == "\\" { escaped = true }
            else if ch == "\"" { quoted.toggle() }
            return quoted || ch != "#"
        }.trimmingCharacters(in: .whitespaces)
        if content.isEmpty { continue }
        if content == "[[setting]]" { settings.append([:]); continue }
        guard !quoted, let eq = content.firstIndex(of: "=") else { throw error }
        let key = content[..<eq].trimmingCharacters(in: .whitespaces)
        let raw = content[content.index(after: eq)...].trimmingCharacters(in: .whitespaces)
        func decode<T: Decodable>(_ type: T.Type) throws -> T {
            guard let result = try? decoder.decode(type, from: Data(raw.utf8)) else { throw error }
            return result
        }
        if !settings.isEmpty {
            let i = settings.count - 1
            guard ["name", "default", "help"].contains(key), settings[i][key] == nil else { throw error }
            settings[i][key] = try decode(String.self)
            continue
        }
        guard headers.insert(key).inserted else { throw error }
        switch key {
        case "enabled": enabled = try decode(Bool.self)
        case "events": plugin.events = try decode([String].self)
        case "needs":
            let needs = try decode([String].self)
            guard needs == [id + ".dylib"] || (windows && needs == [id + ".dll"]) else { throw error }
        case "game":
            guard try decode([String].self) == ["any"] else { throw error }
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
    guard enabled else { return nil }
    guard headers.contains("needs"), windows || headers.contains("game") else { throw LaunchError("\(id): missing game or needs") }
    for row in settings {
        guard let key = row["name"], let value = row["default"], !key.isEmpty,
              key == key.trimmingCharacters(in: .whitespaces), !key.hasPrefix("#"), !key.hasPrefix(";"),
              !key.contains("="), (key + value).rangeOfCharacter(from: CharacterSet(charactersIn: "\r\n\0")) == nil,
              plugin.defaults[key] == nil else { throw LaunchError("\(id): malformed or duplicate setting") }
        plugin.defaults[key] = value
    }
    return plugin
}

func plugin(root: URL, id: String, windows: Bool) throws -> Plugin? {
    guard !id.isEmpty, id.utf8.allSatisfy({ (48...57).contains($0) || (65...90).contains($0) || (97...122).contains($0) || $0 == 45 || $0 == 95 }) else {
        throw LaunchError("Invalid plugin ID: \(id)")
    }
    let folder = root.appendingPathComponent("mods/\(id)")
    let file = folder.appendingPathComponent("mod.toml")
    let binary = folder.appendingPathComponent("\(id).dylib")
    for url in [file, binary] {
        guard url.resolvingSymlinksInPath().path == url.path else { throw LaunchError("Unexpected symlink: \(url.path)") }
    }
    let spec = try manifest(String(contentsOf: file, encoding: .utf8), id: id, binary: binary, windows: windows)
    if spec != nil, try binary.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile != true {
        throw LaunchError("Not a regular file: \(binary.path)")
    }
    return spec
}

func launch() throws {
    let usage = "usage: dtm [--game PATH] [--root DIR] [--windows-manifest] MOD ... [--steam-command %command%]"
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
        case "--windows-manifest": windows = true
        case "--steam-command": steam = Array(args); args = []
        default:
            guard !arg.hasPrefix("-") else { throw LaunchError(usage) }
            if !names.contains(arg) { names.append(arg) }
        }
    }
    guard !names.isEmpty else { throw LaunchError(usage) }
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
    let mods = try names.compactMap { try plugin(root: root, id: $0, windows: windows) }
    guard !mods.isEmpty else { throw LaunchError("No enabled plugins") }
    let plan = try JSONEncoder().encode(Plan(game: game.path, root: root.path, mods: mods))
    let inherited = ProcessInfo.processInfo.environment["DYLD_INSERT_LIBRARIES"] ?? ""
    guard inherited.isEmpty || steam != nil else { throw LaunchError("Existing DYLD_INSERT_LIBRARIES") }
    let libraries = inherited.isEmpty ? loader.path : inherited + ":" + loader.path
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
