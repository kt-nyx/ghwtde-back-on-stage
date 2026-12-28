# Back on Stage: Controller Reconnect
**For Guitar Hero World Tour: Definitive Edition**

Keep playing when your guitar or controller briefly disconnects. Back on Stage reconnects it to the same player slot without restarting the game. Offline songs pause automatically so you can reconnect and choose Resume.

## Install

Requires **GHWT:DE 1.4.3.5 on Windows** and a **32-bit [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader#installation)**, which starts plugin mods. If you already have a compatible loader, keep it.

1. Download **Back-on-Stage-GHWTDE-0.3.0.zip** from [Releases](https://github.com/kt-nyx/ghwtde-back-on-stage/releases).
2. Close the game. Open the ZIP and copy **DATA** and **plugins** into the folder containing `GHWT_Definitive.exe`.
3. Start the game normally.

That's it. There is no installer to run. Updates use the same two folders and keep your settings.

**Need the loader?** The [official 32-bit download](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/Win32-latest/winmm-Win32.zip) contains `winmm.dll`. Put it beside `GHWT_Definitive.exe` only if that filename is unused. If it already exists, keep it and follow the loader's instructions rather than overwriting another mod.

**Upgrading from 0.2.0 or earlier?** Remove only the old `dinput8.dll` that came from Back on Stage/Controller Recovery before installing this version. Do not remove a DLL supplied by another mod. Keep your existing settings. Never rename the old DLL to `.asi` or `dinput8Hooked.dll`.

## Use

Reconnect the controller, release held buttons, and choose the game's usual **Resume**. Reconnection does not resume the song automatically.

If several controllers could belong to the missing player, pause and press **F10**. Choose the missing player and controller, then follow the confirmation prompts. F10 also opens recovery from menus.

Guitars, drums, gamepads and other controllers supported by GHWT:DE can use recovery. Microphone audio capture is not included. Automatic pausing applies to offline play.

## Optional settings

Automatic pausing is on by default. Existing `GHWTDEControllerRecovery.ini` settings beside the game executable still work. For a new configuration, copy the example from `DATA\MODS\GHWTDEControllerRecovery` beside the executable and remove `.example` from its name.

- `AutoPauseOnDisconnect=0`: reconnect without automatic pausing.
- `Enabled=0`: disable recovery.

Make changes with the game closed. Logs are at `%LOCALAPPDATA%\GHWTDEControllerRecovery\recovery.log`.

## Remove

Close the game and delete **plugins\BackOnStage.asi** and **DATA\MODS\GHWTDEControllerRecovery**. Keep your settings if you plan to reinstall. Leave the shared ASI loader and other plugins in place.

## License

[GNU GPL version 3 or later](https://github.com/kt-nyx/ghwtde-back-on-stage/blob/main/LICENSE). [Credits](https://github.com/kt-nyx/ghwtde-back-on-stage/blob/main/NOTICE.md).
