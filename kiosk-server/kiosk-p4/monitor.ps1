$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ports.ps1')
$cli = Join-Path $env:LOCALAPPDATA 'arduino-cli\arduino-cli.exe'
if (-not (Test-Path $cli)) {
    throw "arduino-cli tidak ketemu: $cli"
}
$port = Get-KioskP4SerialPort
if (-not $port) {
    throw 'Port serial tidak ketemu. Colok USB CH340 (biasanya COM13).'
}
Write-Host "Serial monitor $($port.DeviceID)  $($port.Name)  115200 baud  (Ctrl+C untuk keluar)"
& $cli monitor -p $port.DeviceID --config baudrate=115200 --config dtr=off --config rts=off