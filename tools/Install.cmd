@echo off
setlocal DisableDelayedExpansion
set "GCR_BUNDLE=%~dp0"
echo Back on Stage - checked installation
echo Close Guitar Hero before continuing.
echo For conflict checks, run this from a separate extracted release folder.
echo.
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "try { $bundle=$env:GCR_BUNDLE; $game=''; if (Test-Path -LiteralPath (Join-Path $bundle 'GHWT_Definitive.exe') -PathType Leaf) { $game=$bundle }; $prompt='Game folder'; if ($game) { $prompt+=' [Enter for this folder]' }; $entered=Read-Host $prompt; if ($entered.Trim()) { $game=$entered.Trim().Trim([char]34) }; if (-not $game) { throw 'No game folder was selected. No files changed.' }; & (Join-Path $bundle 'tools/Install-Recovery.ps1') -GameDirectory $game -BundleDirectory $bundle -Install | Format-List; exit 0 } catch { Write-Host ('Installation stopped: '+$_.Exception.Message) -ForegroundColor Red; Write-Host 'Ownership checks protect existing files. Follow any rollback instructions above.'; exit 1 }"
set "GCR_EXIT=%ERRORLEVEL%"
echo.
pause
exit /b %GCR_EXIT%
