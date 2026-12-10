<#
Builds a Windows package of Escape the Dungeon and zips it.
Players unzip Packaged\EscapeTheDungeon-Windows.zip and double-click EscapeTheDungeon.exe; they need no Unreal or Visual Studio.

Building needs Unreal Engine 5.7.4 and Visual Studio 2022 with the components in .vsconfig.
Easiest: double-click Scripts\Package-Windows.bat. Options:
  -EngineRoot <folder that contains Engine>   (default: $env:UE_ROOT, then the Epic Launcher's UE_5.7 install)
  -Configuration Development                  (default Shipping; Development keeps logs and the console)
Close the Unreal Editor first.
#>
param(
    [string]$EngineRoot = $env:UE_ROOT,
    [ValidateSet('Shipping', 'Development')][string]$Configuration = 'Shipping'
)
$ErrorActionPreference = 'Stop'

$ProjectDir = Split-Path -Parent $PSScriptRoot
$UProject   = Join-Path $ProjectDir 'EscapeTheDungeon.uproject'
$OutDir     = Join-Path $ProjectDir 'Packaged'
$StageDir   = Join-Path $OutDir 'Windows'            # where UAT archives a Win64 build
$GameDir    = Join-Path $OutDir 'EscapeTheDungeon'   # folder name players see after unzipping
$ZipPath    = Join-Path $OutDir 'EscapeTheDungeon-Windows.zip'

function Find-Engine {
    $dat = 'C:\ProgramData\Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path $dat) {
        $hit = (Get-Content $dat -Raw | ConvertFrom-Json).InstallationList |
            Where-Object { $_.AppName -eq 'UE_5.7' } | Select-Object -First 1
        if ($hit -and (Test-Path $hit.InstallLocation)) { return $hit.InstallLocation }
    }
    foreach ($p in 'E:\EpicLibrary\UE_5.7', 'C:\Program Files\Epic Games\UE_5.7') {
        if (Test-Path $p) { return $p }
    }
    return $null
}

if (-not $EngineRoot) { $EngineRoot = Find-Engine }
$RunUAT = $null
if ($EngineRoot) { $RunUAT = Join-Path $EngineRoot 'Engine\Build\BatchFiles\RunUAT.bat' }
if (-not $RunUAT -or -not (Test-Path $RunUAT)) {
    throw 'Unreal Engine 5.7 was not found. Set UE_ROOT to the engine folder (the one containing Engine), e.g. E:\EpicLibrary\UE_5.7'
}
# UE 5.7's precompiled engine libraries need MSVC 14.44+ to link a packaged game (older ones fail with
# "unresolved external symbol __std_mismatch_4"). The Editor itself still works with older toolchains.
$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path $vswhere) {
    $msvc = foreach ($vs in & $vswhere -products * -version '[17.0,18.0)' -property installationPath) {
        $dir = Join-Path $vs 'VC\Tools\MSVC'
        if (Test-Path $dir) {
            # A toolchain folder can be partial (compiler present, x64 headers/libs missing), so check for both.
            Get-ChildItem $dir -Directory | Where-Object {
                (Test-Path (Join-Path $_.FullName 'include\type_traits')) -and
                (Test-Path (Join-Path $_.FullName 'lib\x64\msvcprt.lib'))
            } | ForEach-Object { [version]$_.Name }
        }
    }
    if (-not ($msvc | Where-Object { $_ -ge [version]'14.44' })) {
        throw ("A complete Visual Studio 2022 C++ x64 toolchain 14.44 or newer is required (complete ones found: $(($msvc | Sort-Object -Unique) -join ', ')).`n" +
               'Open Visual Studio Installer > Visual Studio 2022 > More > Import configuration, choose this project''s .vsconfig, click Review details > Modify, then run this again.')
    }
}

if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) {
    throw 'Unreal Editor is running. Close it, then run this again.'
}

Write-Host "Engine : $EngineRoot"
Write-Host "Config : $Configuration"
Write-Host "Output : $ZipPath"
Write-Host 'The first build compiles C++ and shaders; it can take 20-40 minutes.'

# UBT caches its compiler choice in Makefile.bin and keeps using it after Visual Studio is updated.
# Removing the cached makefiles (generated, a few seconds to recreate) makes it pick the newest toolchain.
$buildDir = Join-Path $ProjectDir 'Intermediate\Build'
if (Test-Path $buildDir) {
    Get-ChildItem $buildDir -Recurse -Filter 'Makefile.bin' | Remove-Item -Force
}

foreach ($d in $StageDir, $GameDir) { if (Test-Path $d) { Remove-Item $d -Recurse -Force } }
if (Test-Path $ZipPath) { Remove-Item $ZipPath -Force }

# Maps to cook, the build configuration and the prerequisite installer come from Config/DefaultGame.ini.
& $RunUAT BuildCookRun "-project=$UProject" -noP4 -utf8output -unattended `
    -platform=Win64 "-clientconfig=$Configuration" `
    -build -cook -stage -pak -iostore -package -prereqs -nodebuginfo `
    -archive "-archivedirectory=$OutDir"
if ($LASTEXITCODE -ne 0) {
    throw "Packaging failed (exit code $LASTEXITCODE). Scroll up: the first 'Error' line names the problem."
}

Move-Item $StageDir $GameDir
if (-not (Test-Path (Join-Path $GameDir 'EscapeTheDungeon.exe'))) {
    throw "Build finished but $GameDir\EscapeTheDungeon.exe is missing."
}

@'
Escape the Dungeon
==================
Play: double-click EscapeTheDungeon.exe.
If Windows says a DLL (such as VCRUNTIME140.dll) is missing, run Engine\Extras\Redist\en-us\vc_redist.x64.exe once, then start the game again.

Controls
  WASD     move            Shift  sprint
  Space    sword attack    J      jump
  E        interact        Esc    pause (Enter resume, R restart level, M menu, Q quit)

Goal: find each level's key, open the key door, pull the lever, avoid the spikes and guards,
then use the exit. Escape all three levels to win.
'@ | Set-Content -Path (Join-Path $GameDir 'HOW TO PLAY.txt') -Encoding UTF8

# Write entries with '/' separators (Windows PowerShell's CreateFromDirectory uses '\', which breaks on other unzip tools).
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$rootLen = (Split-Path -Parent $GameDir).Length + 1
$zip = [System.IO.Compression.ZipFile]::Open($ZipPath, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($f in Get-ChildItem $GameDir -Recurse -File) {
        $entry = $f.FullName.Substring($rootLen).Replace('\', '/')
        [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $f.FullName, $entry, [System.IO.Compression.CompressionLevel]::Optimal)
    }
} finally {
    $zip.Dispose()
}

$sizeMB = [math]::Round((Get-Item $ZipPath).Length / 1MB, 1)
Write-Host ''
Write-Host "Done. Playable folder: $GameDir"
Write-Host "Share this file ($sizeMB MB): $ZipPath"
