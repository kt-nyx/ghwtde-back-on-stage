# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
 [string]$GameDirectory,
 [string]$QbcPath,
 [string]$BuildDirectory=(Join-Path $env:LOCALAPPDATA 'GHWTDEControllerRecovery/build'),
 [ValidateSet('Debug','Release')][string]$Configuration='Release'
)
$ErrorActionPreference='Stop'
$repo=Split-Path $PSScriptRoot -Parent
function Run([string]$Program,[string[]]$Arguments){ & $Program @Arguments; if($LASTEXITCODE -ne 0){throw "$Program failed ($LASTEXITCODE)"} }
if(!$QbcPath){
 $compiler=Join-Path $repo '.tools/nodeqbc'
 if(!(Test-Path -LiteralPath "$compiler/QBC.js")){
  New-Item -ItemType Directory -Force -Path (Split-Path $compiler -Parent)|Out-Null
  Run 'git' @('clone','https://gitgud.io/fretworks/nodeqbc.git',$compiler)
  Run 'git' @('-C',$compiler,'checkout','--detach','85500d5faa0d880ce721d884bf991453332fd371')
 }
 $QbcPath=Join-Path $compiler 'QBC.js'
}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if(!(Test-Path -LiteralPath $vswhere)){throw 'Install Visual Studio 2022 C++ Build Tools.'}
$vs=(& $vswhere -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
if(!$vs){throw 'Visual Studio 2022 with x86 C++ tools is required.'}
$cmake=Join-Path $vs 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
if(!(Test-Path -LiteralPath $cmake)){$cmake=(Get-Command cmake -ErrorAction Stop).Source}
$ctest=Join-Path (Split-Path $cmake -Parent) 'ctest.exe'
$BuildDirectory=[IO.Path]::GetFullPath($BuildDirectory)
$scripts=Join-Path $BuildDirectory 'scripts'
$dependencyArgs=@("$repo/tools/test_script_dependencies.cjs")
if($GameDirectory){$dependencyArgs+=$GameDirectory}
Run 'node' $dependencyArgs
Run 'node' @("$repo/tools/build_scripts.cjs",'--qbc',$QbcPath,'--out',$scripts)
Run 'node' @("$repo/tools/check_scripts.cjs",$scripts,'--qbc',$QbcPath)
$sdlTestDll=if($GameDirectory){Join-Path ([IO.Path]::GetFullPath($GameDirectory)) 'SDL2.dll'}else{''}
Run $cmake @('-S',$repo,'-B',$BuildDirectory,'-G','Visual Studio 17 2022','-A','Win32',"-DCMAKE_GENERATOR_INSTANCE=$vs","-DGCR_SDL_TEST_DLL=$sdlTestDll")
Run $cmake @('--build',$BuildDirectory,'--config',$Configuration,'--parallel','4')
Run $ctest @('--test-dir',$BuildDirectory,'-C',$Configuration,'--output-on-failure')
if($GameDirectory){
 Run (Join-Path $BuildDirectory "$Configuration/gcr_runtime_tests.exe") @('--check-script-dependencies',$GameDirectory)
}
Write-Output "Built and checked $Configuration. No installation or game launch occurred."
