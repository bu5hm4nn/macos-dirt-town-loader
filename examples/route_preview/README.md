# Route Preview — one source, two platforms

This read-only example adapts the network format and route costs from [Follow Your Feet's Autopilot v0.13.0](https://github.com/follow-your-feet/Dirt-Town-Mod-Loader-macOS-/blob/cef1545088307da676145b22593a00eaa743406b/examples/autopilot/autopilot.cpp) under the [MIT license](LICENSE). It is not a port of the whole driving mod. It never writes game data, issues commands or restores jobs.

`preview.cpp` uses the ordinary Windows SDK entry point and `MLBind`, `Setting`, `Log`, and `Toast`. No `ml_*` interface, platform conditionals, extra loader, or Fleet API is required. Both builds use the same `network.hpp`, `preview.cpp`, `mod.toml` and inputs. Only the build command and output format differ.

## Build from the source repo or SDK folder

- **Apple Silicon:** `bash tools/build-mod.sh route_preview examples/route_preview/preview.cpp examples/route_preview/mod.toml build/mods`. Copy `network.txt`, `endpoints.txt` and `LICENSE` into `build/mods/route_preview` alongside the dylib. Copy that entire folder to the runtime's `mods/` directory. In the runtime's `mod_configs/route_preview.ini`, set `route directory = /absolute/path/to/mods/route_preview` using your actual path, without quotes. Include `route_preview` in the list passed to `bash steam-options.sh`. Paths otherwise start at the game directory.
- **Windows:** from an x64 Visual Studio Developer Command Prompt, run `cl /nologo /std:c++17 /EHsc /LD /Iupstream examples\route_preview\preview.cpp /Fe:route_preview.dll`. For Community Loader use `/Iupstream\community`. Put the DLL, `mod.toml`, `network.txt`, `endpoints.txt` and `LICENSE` together under `mods\route_preview`. The Windows build requires the Windows SDK and has not been run on the Mac test host.

The sample should log `Route 0 forward 1 reverse 2 (cost 55)`. The log is authoritative because a startup toast may expire before the first window appears.

## Inputs

`endpoints.txt` contains two zero-based node numbers. `network.txt` accepts modern `net`, `n` and `l` records. Link modes for each direction are 0 blocked, 1 forward, 2 reverse, 3 keep current gear. The planner starts in forward gear and tracks both possible arrival gears per node. Reverse distance costs three times forward distance; changing gear costs 20. Costs are not distances. Terrain-aware routing, curve fitting, job execution, UI editing and legacy files are outside this example.
