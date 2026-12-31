# Dirt Town macOS runtime · v4.1.8-rc.1

For Apple Silicon and native macOS Steam Dirt Town 0.2.0 (`8bc760ee0dcf`, Steam 27535554). Single-player developer preview. No compiler, Python, CrossOver, Windows DLLs or separate host installation required. The Windows loader version is the SDK target, not a feature-parity claim.

## Upgrade from 4.1.7-rc.2

Install beside your existing runtime. Keep its folder, the previous Steam launch line and a save backup. Copy your third-party `mods/<id>/` folders and per-mod INIs into the new installation. Keep the new bundled examples, `mod_loader.ini`, `macloader/` and `source-host/` together. Recreate your launch line with all desired IDs. MLApi stays at v5; try existing native plugins before rebuilding. If F10 conflicts with a mod, remap or disable the Spawner below. To roll back, quit and restore the old launch line. Rolling back the loader does not undo autosaves.

## Install

1. Close Dirt Town and back up your saves. Download the **arm64 ZIP**, not the SDK or GitHub’s source archive. To verify it, download the matching `.sha256` beside it and run `shasum -a 256 -c DirtTown-macOS-4.1.8-rc.1-arm64.zip.sha256` from that folder.
2. Extract the ZIP to a permanent, writable folder. Keep its contents together. The binaries are locally signed, not notarized. If macOS blocks them, use the [source build](https://github.com/bu5hm4nn/macos-dirt-town-loader/blob/main/SETUP.md) instead of disabling security protections.
3. Open Terminal. Type `cd `, drag the extracted **folder** into Terminal and press Return. Run:

   ```sh
   bash steam-options.sh
   ```

   This checks the installation and prints one Steam launch line. It does not launch anything. Expect `mode=macloader` and both mod names. The default Steam library is `~/Library/Application Support/Steam/steamapps/common/Dirt Town`.
4. Copy only the line starting with the quoted path to `dtm-source` and ending in `%command%`. In Steam → Library → Dirt Town → Properties → General, save your previous **Launch Options** and replace them with that line. Do not combine loaders.
5. Press Play and open a single-player site. Use **Control**, not Command. Try the shortcuts during active gameplay, not in the pause menu.

| Plugin ID | Shortcut | What to expect |
| --- | --- | --- |
| `machine_info` | Ctrl+Shift+M | Toggle the model and position card. A saved binding overrides this default. |
| `rak_modsettings` | Ctrl+Shift+O (letter O) | Open or close Mod Settings. Select Machine Info, edit a shortcut and click Apply changes. |
| `telemetry` | Ctrl+Shift+T | Optional panel with FPS, simulation rate, estimated speed, heading, terrain height and a projected marker. |

## F10 Spawner

The Spawner is built into the runtime. No extra plugin is needed. Open a single-player site, get out of your vehicle and press **F10** (Fn+F10 on some keyboards) or **Ctrl+Shift+F**. Use Left/Right for actions, Tab for categories, S for stock models, Up/Down to select and Escape to go back. Workshop models appear first.

| Action | What it does |
| --- | --- |
| Bring to me | Order one **new** machine at the quoted in-game price. A delivery within 30 m stays there. Otherwise the game looks for nearby space. If the move fails, check the original delivery spot before ordering again. |
| At the station | Order one new machine at the forward station. Requires a station. |
| Send back | Review an owned on-site instance by slot and distance. Returning it to the depot can affect attached equipment. This is not permanent removal. |
| Relocate | Move an existing machine without ordering or paying. **Clicking a row or pressing Enter moves it immediately**. Pick an idle, unattached machine and clear ground. |

Orders and returns require **Confirm** or **Y** after review. Quotes expire after 15 seconds. Changes can autosave. Back up saves first. The developer-only `SPAWNER / PREVIEW` build cannot order or return machines. `SPAWNER / UNAVAILABLE` indicates an incompatible binding, not a game refusal. The normal runtime logs `integrated F10 + render runtime` and station capabilities in `macloader/macloader.log`.

To disable F10 set `spawner = false` in `mod_configs/mod_loader.ini` and restart. To change the shortcut edit `spawner menu = F10`. The Ctrl+Shift+F alternative applies to the default binding only.

## Change the mod list

Put native plugins in `mods/<id>/<id>.dylib` alongside `mod.toml`. Run the helper again with **all** desired IDs and replace the old launch line. Example:

```sh
bash steam-options.sh machine_info rak_modsettings telemetry
```

Only selected IDs load. Include dependencies explicitly. Do not place plugins in `macloader/mods/`; that directory belongs to the bridge. The loader creates editable `mod_configs/<id>.ini` files. Native plugins are not sandboxed. Developer hot reload is off by default. Keep it off for normal play: when both `modder mode` and `hot reload` are true in `mod_configs/mod_loader.ini`, the runtime automatically loads replacement builds of selected plugins. Restart after changing those flags.

## Loose data overrides

Use a trusted, unpacked folder such as `mods/terrain_test/override/props.toml`. The path inside `override/` is relative to the game data, **not** to the Steam folder. No dylib or manifest is required for this layout. Include `terrain_test` with your other IDs in `bash steam-options.sh terrain_test machine_info`. Preflight prints the number of selected override paths. Changes require a restart.

The runtime gives Dirt Town a private copy of `data.pack`; Steam's file is not edited. Check `macloader/macloader.log` for `data overrides on`. A normal exit removes the launch's temporary copy. Omit the ID and restart to remove its effects on game data. This does **not** reverse save changes. Back up saves before testing. Selected `[[site_edit]]` manifests can replace, delete or append text in the private copy. Check `macloader/macloader.log` for edited or skipped paths. Changes to Workshop subscriptions are never made by the loader.

## ZIP packages and profile content

Place a trusted data ZIP directly in `mods/`. Run `bash steam-options.sh my_mod` with the package ID, not the filename extension. A top-level `mod.toml` uses the ZIP stem; nested `my_mod/mod.toml` or `mods/my_mod/override/` uses `my_mod`. A folder wins over a ZIP. Park files with `_`. Preflight can populate a verified `mods/.unpacked/` cache. With the game closed you can move old cache entries out; they are rebuilt on demand. Extract native plugin ZIPs manually and review their contents before selecting a plugin.

**Sites and official machine wrappers:** Quit the game, back up your profile, and use the runtime folder in Terminal. Replace `12345` with the existing numeric folder under `~/Library/Application Support/Dirt Town/` and `my_mod` with the trusted package ID. First preview, then run the second command only if the targets are correct:

```sh
./dtm-source --root "$PWD" --install-content 12345 my_mod --check
./dtm-source --root "$PWD" --install-content 12345 my_mod
```

This copies `sites/<name>/<name>.toml` and companions into that profile's `sites/`, or flat `official/<name>/` format-2 packages into its `mods/`. Each folder is installed separately. A wrapper's outer plugins and overrides are ignored; do not put that wrapper in Steam options. For sites with additional overrides, include the package ID in Steam options too. Restart and check the game's Sites or MODS page. The game validates payloads.

Manual or edited destinations are not replaced. Unchanged managed packages can be updated by repeating the command. Previous versions remain at the backup path printed on update. Removing a ZIP or launch ID does **not** remove installed content. To uninstall, quit and move only the installed content folder to a backup outside the profile. Never move saves or Workshop folders.

## Troubleshooting and removal

- **No launch line:** check the reported path, game build and filenames. A mismatched host and launcher must be replaced as a pair. Do not rename a Windows DLL.
- **No panel:** check `macloader/macloader.log` for bridge registration and `mods/modloader.log` for `engine=1 tick=1 frame=1`, `machine_info: initialized` and `rak_modsettings: Ready`. Check your saved shortcuts. If a third-party plugin fails, regenerate the line without it.
- **Undo:** quit the game, restore your previous Steam launch options, then start normally. Do this before moving or deleting the runtime. No game executable replacement is needed.

See `CHANGELOG.md` for the Windows comparison. This candidate adds native timing measurements. The native draw-item, camera and cab bindings activate only for plugins declaring those events. None of the default plugins require them. The Windows `extended luau` option defaults to off. This runtime has no provider for the game's own script environments, so turning it on does not add script functions. The separate developer diagnostics are not in this ZIP. The Apply action and on-disk binding were verified in gameplay. Pause-menu and Escape behavior may differ from Windows. This runtime does not provide permanent Remove, seated ordering, driving controls, extended game Luau, multiplayer support or Windows binary compatibility. See the [project](https://github.com/bu5hm4nn/macos-dirt-town-loader) for the full capability table. Revision and licenses are included with the archive.
