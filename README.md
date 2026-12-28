# Back on Stage: Controller Reconnect
**For Guitar Hero World Tour: Definitive Edition**

Keep playing when your guitar or controller briefly disconnects. Back on Stage reconnects it to the same player slot without restarting the game. Offline songs pause automatically so you can reconnect and choose Resume.

## Install

You'll need **Guitar Hero World Tour: Definitive Edition 1.4.3.5** on Windows.

1. Close the game and open the folder containing `GHWT_Definitive.exe`.
2. If you already use **32-bit Ultimate ASI Loader**, skip to step 3. Otherwise, [download the loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/Win32-latest/winmm-Win32.zip) and copy `winmm.dll` from its ZIP into the game folder. If that file already exists, **do not overwrite it**. Follow the [loader instructions](https://github.com/ThirteenAG/Ultimate-ASI-Loader#installation) to choose another filename.
3. Download **[Back-on-Stage-GHWTDE-0.3.0.zip](https://github.com/kt-nyx/ghwtde-back-on-stage/releases/download/v0.3.0/Back-on-Stage-GHWTDE-0.3.0.zip)**. Open the ZIP and copy both **DATA** and **plugins** into the game folder. Merge folders if prompted.
4. Start the game normally.

## Use

Reconnect the controller, release held buttons, and choose the game's usual **Resume**. Reconnection does not resume the song automatically.

If several controllers could belong to the missing player, pause and press **F10**. Choose the missing player and controller, then follow the confirmation prompts. F10 also opens recovery from menus.

Guitars, drums, gamepads and other controllers supported by GHWT:DE can use recovery. Microphone audio capture is not included. Automatic pausing applies to offline play.

## Optional settings

Automatic pausing is on by default. To change the settings, close the game and copy `GHWTDEControllerRecovery.ini.example` from `DATA\MODS\GHWTDEControllerRecovery` into the folder containing `GHWT_Definitive.exe`. Rename the copy to `GHWTDEControllerRecovery.ini` and edit it in a text editor.

- `AutoPauseOnDisconnect=0`: reconnect without automatic pausing.
- `Enabled=0`: disable recovery.

Logs are at `%LOCALAPPDATA%\GHWTDEControllerRecovery\recovery.log`.

## Remove

Close the game and delete **plugins\BackOnStage.asi** and **DATA\MODS\GHWTDEControllerRecovery**. Leave the shared ASI loader and other plugins in place.

## License

[GNU GPL version 3 or later](https://github.com/kt-nyx/ghwtde-back-on-stage/blob/main/LICENSE). [Credits](https://github.com/kt-nyx/ghwtde-back-on-stage/blob/main/NOTICE.md).
