# Build a Mac test ZIP on GitHub Actions — no Mac required

A Windows mod author can compile **C++ source**, not a DLL, on GitHub’s Apple Silicon runner and send the resulting ZIP to a Mac tester. The tester needs the [arm64 runtime](https://github.com/bu5hm4nn/macos-dirt-town-loader/releases/tag/v4.1.7-rc.2) and native Steam Dirt Town `8bc760ee0dcf`. Neither Steam nor a game executable belongs in CI.

## Author: build a test mod

1. Start with the [Machine Info example](https://github.com/bu5hm4nn/macos-dirt-town-loader/tree/v4.1.7-rc.2/examples/machine_info). Put its two files at `examples/machine_info/machine_info.cpp` and `examples/machine_info/mod.toml` in your own repository. Keep the [MIT notice](https://github.com/bu5hm4nn/macos-dirt-town-loader/blob/v4.1.7-rc.2/LICENSE) when reusing the example. For a private mod, use a private repository; you do not need to publish your source to the tester.
2. Copy the full [workflow template](https://github.com/bu5hm4nn/macos-dirt-town-loader/blob/main/.github/workflows/build-mac-mod.yml) into **`.github/workflows/build-mac-mod.yml`**. For the sample, change nothing. For your own mod set the following values near the top:

   ```yaml
   MOD_ID: my_mod
   ENTRY: src/my_mod.cpp
   MANIFEST: mod/mod.toml
   DTM_SDK: veilednet
   ```

   `MOD_ID` must match the folder, the identifier passed to MLApi and `needs = ["my_mod.dll"]` if declared. **Keep the Windows manifest.** The Mac runtime resolves this name to `my_mod.dylib`. Use `community` instead of `veilednet` for the other header set. Add any extra assets required by `needs` and applicable license notices at the marked copy step. Do not copy secrets, player files or DLLs.
3. Commit the workflow to your **default branch**. Enable Actions if GitHub asks. Go to **Actions → Build macOS mod for testing → Run workflow**, select the branch containing your mod, and click **Run workflow**. The build uses `macos-26`, a pinned public SDK checkout, read-only repository permissions, and no additional secrets. Check your Actions allowance for private repos.
4. Open the successful run. Under **Artifacts**, download `<MOD_ID>-macOS-arm64-<run ID>`, or use the summary link. This is a ZIP, not the repository’s Source code archive. It contains `BUILD.txt`, `SHA256SUMS`, and `mods/<MOD_ID>/` with the signed arm64 dylib, manifest and notices. Send the tester this ZIP, the expected behavior and shortcut, and the commit SHA. GitHub’s artifact link requires a signed-in reader with repo access and expires after 14 days or earlier under repository policy. For a private repo, send the downloaded ZIP directly instead of giving access.

## Tester: install and report

1. Use only a trusted build. Quit Dirt Town. Extract the test ZIP **separately** from the runtime. In Terminal type `cd `, drag the folder containing `SHA256SUMS` into Terminal and press Return. Run:

   ```sh
   shasum -a 256 -c SHA256SUMS
   file mods/machine_info/machine_info.dylib
   codesign --verify --strict mods/machine_info/machine_info.dylib
   ```

   Substitute your ID in both places. Expect every checksum to say `OK`, `Mach-O` and `arm64` from `file`, and no signing error. The checksum detects damaged files, not a malicious author. The signature is local, not notarization. Do not disable macOS security controls.
2. Back up any existing folder for the same ID **outside** `mods/` (Machine Info is already bundled). Copy only `mods/<MOD_ID>/` from the ZIP into the runtime’s `mods/`. Do not copy the whole ZIP into `mods`, use `macloader/mods`, or overwrite your `mod_configs`.
3. In Terminal change to the **runtime folder containing `steam-options.sh`**. Run `bash steam-options.sh machine_info` for the sample, or `bash steam-options.sh my_mod` for your mod. Include any dependencies explicitly. Save the old Steam launch options, then paste only the printed line ending in `%command%` into **Dirt Town → Properties → General → Launch Options**.
4. Launch a disposable single-player site. For the sample, check the machine name and coordinates, change vehicles, then press **Control+Shift+M** to toggle the card (unless an existing INI remapped it). For other mods, follow the author’s test steps. An `initialized` line alone does not prove a feature works.
5. Report `BUILD.txt`, macOS version, game build, what you tried, expected vs actual behavior and relevant lines from `mods/modloader.log` and `macloader/macloader.log`. Redact personal paths and addresses. To undo, quit, restore the previous plugin folder and launch options, then restart.

## Limits and verification

The template builds one C++17 translation unit with `DllMain` and the SDK’s small entry adapter. For multiple files, force-include `dtm_windows_entry.hpp` only on the entry file and link all objects as a dylib. For ImGui mods use the [host-matched build recipe](https://github.com/bu5hm4nn/macos-dirt-town-loader/blob/main/tools/build-source-host.sh); this simple workflow does not link ImGui. Windows headers, OS calls, inline assembly and game-specific addresses require separate porting. Never rename a Windows DLL.

[Workflow run 52181200678](https://github.com/bu5hm4nn/macos-dirt-town-loader/actions/runs/52181200678) built and uploaded Machine Info using this template at commit `015e833`. The downloaded artifact matched GitHub’s SHA-256 digest. The extracted files passed `SHA256SUMS`, arm64, signature, manifest and `MLModInit` checks. The downloaded dylib initialized on a separate Apple Silicon Mac in the loader’s test host and reported both a walker and a vehicle. This verifies the artifact handoff, not live gameplay with this particular binary. [Reference CI](https://github.com/bu5hm4nn/macos-dirt-town-loader/actions/runs/52178318394) also compiled the shared example on Windows and tested both SDK header sets on macOS.
