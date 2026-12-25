# Setup for Windows mod authors

This is a **source package**, not an installer. A Windows `.dll` cannot be dropped into the native Mac game. You can review the API on Windows and leave the Mac build and in-game checks to a tester. No AutoDump source or license is required to run the included examples.

## If you only have Windows

1. Extract the ZIP. Leave your existing Windows loader, game, mods and saves alone.
2. Compare `upstream/community/modloader.h` with your SDK. It is the original [Community Loader v4.0.12](https://github.com/Fabinext/DirtTownCommunityLoader/releases/tag/v4.0.12) header. The sibling `upstream/modloader.h` is veilednet v4.1.4. Both expose MLApi v5; only the first comment differs.
3. Review [the proposed Fleet API](docs/fleet.md) and `include/dtm_fleet.h`. It is **optional**, not something stock Community Loader already exports. Existing Windows builds can keep their existing backend. No changes are needed just to review the proposal.
4. To help with an actual port, describe any missing operations: **what the mod needs, inputs/outputs and units, when it must run, and whether it reads or writes state**. In particular, do the two hooks need different simulation phases? No game addresses, private source, DLLs or saves are needed for that discussion.

A Mac tester can run the steps below and send you just the `PASS:` lines and compiler errors. Windows, WSL and CrossOver do not run the native arm64 tests.

## Build and test on Apple Silicon (no Steam or game needed)

1. Double-click the ZIP in Finder. Open **Terminal** with Spotlight (Command-Space, type `Terminal`, press Return).
2. Type `cd ` including a trailing space, drag the extracted **folder containing Makefile** into Terminal, then press Return. Keep this folder in place if you later use it in Steam.
3. Check the toolchain:

   ```sh
   uname -m
   xcrun --sdk macosx clang++ --version
   xcrun --sdk macosx swiftc --version
   ```

   Expect `arm64`. If you see `x86_64`, use a native Terminal on an Apple Silicon Mac. If developer tools are missing, run `xcode-select --install`, follow Apple's prompt and recheck. If Swift is still missing, install current stable Xcode from Apple, open it once and select its Command Line Tools in **Xcode → Settings → Locations**. No Homebrew, Python, Windows SDK or third-party packages are needed.
4. Run:

   ```sh
   make test
   ```

   The `dtm:` rejection messages are deliberate invalid-input tests. A successful run ends with:

   ```text
   PASS: unchanged windows SDK example and manifest
   PASS: unchanged community SDK example and manifest
   PASS: native launch, Steam arguments, binding, settings, dispatch, subscriber limits and version checks
   ```

   `build/community/hello.dylib` is Fabi's unedited C++ example compiled against his header. `make build/community/hello.dylib` builds just that target. The test host provides synthetic callbacks. This proves compilation, initialization and subscription, **not** live game control. The original Windows example's Ctrl+H action is not expected to work in the Mac game yet.

## Optional Steam test on a Mac

This runs a **different example**, the Mac diagnostic panel in `examples/`. Use native macOS Steam and Dirt Town in the default Steam library, not the Windows copy in a bottle. Launch normally once to check the game works, then close it. Do not change branches or load a save for this test.

1. From the same Terminal folder run:

   ```sh
   make
   printf '"%s/build/dtm" --root "%s/build" hello --steam-command %%command%%\n' "$PWD" "$PWD"
   ```

2. Copy the **printed line**, including quotes and the literal `%command%`. In Steam → Library → right-click **Dirt Town** → **Properties → General → Launch Options**, save any existing value elsewhere and replace it with that one line. Do not paste the `printf` command itself.
3. Click **Play**. On the tested native game build `8bc760ee0dcf`, look for the DTM status panel at top left and Apple's Metal HUD at top right. Other builds may show neither. In Terminal:

   ```sh
   tail -n 10 build/mods/modloader.log
   ```

   Look for new lines `hello: initialized` and `AppKit panel attached`. `engine=0 tick=0 frame=0 fleet=unavailable` is expected. If Steam restarts the game, confirm the final process with `lsof -c 'Dirt Town' | grep -E 'libdtm\.dylib|hello\.dylib'`.
4. **Undo:** quit the game, restore the original Launch Options (empty if previously blank), then launch normally. Do this before moving or deleting the build folder. No game files need replacing. If launch fails, restore the previous options first; check paths, copied quotes and architecture. Do not disable macOS security controls.

Only load trusted native code. Run `make` again after source changes with the game closed. For the exact capability matrix and limitations, see [README](README.md).
