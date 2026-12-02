<#
.SYNOPSIS
Build HoloAvatar for an ESP32-S3FH4R2 with 4 MB flash and 2 MB QSPI PSRAM.
.EXAMPLE
PS> .\esp32s3_holo\tools\build.ps1
.EXAMPLE
PS> .\esp32s3_holo\tools\build.ps1 -ArduinoCli 'D:\tools\arduino-cli.exe' -ArduinoData 'D:\Arduino15'
.NOTES
Run from any directory. Requires Arduino CLI and the esp32:esp32 core 3.x.
The sketch and the build script live under esp32s3_holo. Firmware binaries are in
esp32s3_holo/build/firmware. The build leaves the serial port free.

To restore a previously saved full-flash backup using esptool 5, first check
that its size is 4,194,304 bytes and its SHA-256 matches the original backup.
From the repository root, set $backup to that file and $port to the board's
current USB port. Restoring writes the whole flash, including saved settings.

    Get-Item -LiteralPath $backup | Select-Object Length
    Get-FileHash -LiteralPath $backup -Algorithm SHA256
    python -m esptool --chip esp32s3 --port $port write-flash 0x0 $backup
    python -m esptool --chip esp32s3 --port $port verify-flash 0x0 $backup
#>
[CmdletBinding()]
param(
    [string]$ArduinoCli,
    [string]$ArduinoData = (Join-Path $env:USERPROFILE 'AppData/Local/Arduino15')
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$sketch = Join-Path $projectRoot 'HoloAvatar'
if (-not (Test-Path -LiteralPath (Join-Path $sketch 'HoloAvatar.ino') -PathType Leaf)) {
    throw "Missing sketch at $sketch/HoloAvatar.ino"
}

if (-not $ArduinoCli) {
    $command = Get-Command arduino-cli -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($command) {
        $ArduinoCli = $command.Source
    } else {
        $ideBackend = 'Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe'
        $candidates = @(
            (Join-Path $env:USERPROFILE "AppData/Local/Programs/$ideBackend")
            (Join-Path $env:ProgramFiles $ideBackend)
        )
        $ArduinoCli = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
    }
}
if (-not $ArduinoCli) {
    throw 'Arduino CLI was not found. Pass the executable path with -ArduinoCli.'
}
$corePath = Join-Path $ArduinoData 'packages/esp32/hardware/esp32'
if (-not (Test-Path -LiteralPath $corePath -PathType Container)) {
    throw "Install the esp32:esp32 core 3.x or pass its Arduino data directory with -ArduinoData. Searched $corePath"
}

$build = Join-Path $projectRoot 'build'
$firmware = Join-Path $build 'firmware'
$cache = Join-Path $build 'cache'
$userLibraries = Join-Path $build 'arduino-user'
$downloads = Join-Path $build 'downloads'
foreach ($directory in @($firmware, $cache, $userLibraries, $downloads)) {
    [void][System.IO.Directory]::CreateDirectory($directory)
}
# JSON is valid YAML and keeps Windows paths quoted for Arduino CLI.
$configFile = Join-Path $build 'arduino-cli.yaml'
$config = @{
    directories = @{
        data = (Resolve-Path -LiteralPath $ArduinoData).Path
        user = $userLibraries
        downloads = $downloads
    }
    build_cache = @{ path = $cache }
}
[System.IO.File]::WriteAllText($configFile, ($config | ConvertTo-Json -Depth 3))

$target = 'esp32:esp32:esp32s3:FlashSize=4M,FlashMode=qio,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc'
& $ArduinoCli --config-file $configFile compile --fqbn $target --build-path $firmware $sketch
if ($LASTEXITCODE -ne 0) {
    throw "Arduino CLI compile failed (exit $LASTEXITCODE)."
}
Write-Host "HoloAvatar firmware: $firmware"
