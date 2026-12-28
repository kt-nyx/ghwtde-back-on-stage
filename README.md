# Back on Stage: Controller Reconnect
**For Guitar Hero World Tour: Definitive Edition**

Keep playing when your guitar or controller briefly disconnects. Back on Stage reconnects it to the same player slot without restarting the game. Offline songs pause automatically so you can reconnect and choose Resume.

## Install

Requires **Guitar Hero World Tour: Definitive Edition 1.4.3.5 on Windows**.

If your game folder already has a `dinput8.dll` from another mod, do not overwrite it. Extract this ZIP to a separate folder and run **Install.cmd** for a checked installation. It will stop if another mod conflicts.

1. Download the mod ZIP from [**Releases**](https://github.com/kt-nyx/ghwtde-back-on-stage/releases) (not the `-source.zip` file).
2. Close the game and extract the ZIP into the folder containing `GHWT_Definitive.exe`.
3. Start the game normally.

For manual installations, update by extracting the new ZIP into the same game folder. If you used Install.cmd, use it again from a separate extracted folder. Both methods keep your settings.

## Use

Reconnect the controller, release held buttons, and choose the game's usual **Resume**. Reconnection does not resume the song automatically.

If several controllers could belong to the missing player, pause and press **F10**. Choose the missing player and controller, then follow the confirmation prompts. F10 also opens recovery from menus.

Guitars, drums, gamepads and other controllers supported by GHWT:DE can use recovery. Microphone audio capture is not included. Automatic pausing applies to offline play.

## Settings

Automatic pausing is on by default. To change it, copy `GHWTDEControllerRecovery.ini.example` to `GHWTDEControllerRecovery.ini` beside the game executable, then edit it with the game closed.

- `AutoPauseOnDisconnect=0`: reconnect without automatic pausing.
- `Enabled=0`: disable recovery.

Logs are saved at `%LOCALAPPDATA%\GHWTDEControllerRecovery\recovery.log`.

## Remove

Close the game. If you used Install.cmd, run `tools\Remove-Recovery.ps1` with `-GameDirectory "your game folder" -Remove`.

For a manual installation, remove this mod's `dinput8.dll` and `DATA\MODS\GHWTDEControllerRecovery` folder. Keep your configuration if you plan to reinstall.

## License

[GNU GPL version 3 or later](LICENSE). [Credits](NOTICE.md).
