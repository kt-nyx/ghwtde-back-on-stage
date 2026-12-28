# Back on Stage: contributing and releases

The current preview is 0.3.0. Version metadata lives in CMakeLists.txt; the package and Mod.ini must match it. Original project code is GPL-3.0-or-later. MinHook 1.3.4 is vendored unmodified with its BSD license.

The public name is Back on Stage. Existing `GHWTDEControllerRecovery` config,
mod-folder, callback and receipt identifiers remain stable for upgrade compatibility.

## Build

Install Git, Node.js 24, and Visual Studio 2022 with Desktop development with C++, the Windows SDK and CMake tools. Run from the repository:

```powershell
./tools/Build-Recovery.ps1 -Configuration Debug
./tools/Build-Recovery.ps1 -Configuration Release
powershell -NoProfile -File tools/test_package.ps1
```

The first build fetches the pinned NodeQBC compiler into ignored `.tools/nodeqbc`. No npm packages or game files are required. Build output defaults to LocalAppData, outside the checkout. Use `-BuildDirectory` or `-QbcPath` to override those paths.

The game-free build runs five native suites, script compilation, compiled-script behavior tests and dependency fixtures. For the additional isolated SDL virtual-device suite and current-installation dependency validation, supply `-GameDirectory`; this only reads the installation and loads SDL2 in an isolated test process. It never loads GHWTDE.dll or starts the game. Ordinary game-free CI cannot certify physical hardware or actual game menus.

## Make a release

Commit the source and run:

```powershell
./tools/Release.ps1 -OutputDirectory C:\build\back-on-stage-release
```

Use a fresh output directory. This builds/tests Release, creates the drop-in ZIP, complete source ZIP and SHA256SUMS.txt. Optional `-GameDirectory` runs the extra installation-specific checks. No installation or publishing occurs.

The player ZIP contains only the uniquely named plugins/BackOnStage.asi, original compiled scripts, private optional configuration/licensing files, and README. It supplies no standard-named DLL or installer. It contains no copied game menu functions or game libraries. Users open the recovery UI with F10; automatic reconnect and pause logic are unchanged.

## GitHub workflows

`build.yml` tests Debug and Release on Windows 2022 for main and pull requests. `release.yml` runs on a version tag or manual dispatch, rebuilds assets with the same local script, and creates a **draft prerelease** with one player ZIP. GitHub automatically provides the complete tag source archives, including the vendored MinHook source. Developer metadata, the extra source archive and checksums stay in workflow artifacts/local output, outside the player ZIP. Tag and CMake version must match. Review and publish the draft manually after gameplay acceptance. Never give pull-request builds write permission or access to game files.

The workflows are exercised on GitHub. The new ASI loading path and F10 screen still need user-run gameplay verification. Do not equate offline tests with gameplay verification.

## Compatibility maintenance

See [compatibility](docs/compatibility.txt) and [script integration](docs/script-integration.txt). Keep native binary, hook, import, layout and scoped function checks. A build must never automatically accept changed game functions. Preserve configuration, saves, bindings, other mods and rollback data. Do not launch or control the game in automated tests.

## Plugin loading and migration

The ASI exports InitializeASI for 32-bit Ultimate ASI Loader. No work runs in DllMain. A pinned worker waits for native modules with a bounded deadline, then installs the existing guarded runtime. A per-process gate prevents duplicate copies. The bootstrap refuses known or signature-identified legacy recovery proxies; unrelated dinput8 libraries are left alone. Configuration remains beside the EXE, not beside the plugin. Never install an ASI alongside an active old recovery proxy or rename that proxy to another loadable DLL/ASI. No automatic migration deletes user DLLs.
