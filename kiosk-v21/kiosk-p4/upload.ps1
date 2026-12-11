$ErrorActionPreference = 'Stop'
$cli = Join-Path $env:LOCALAPPDATA 'arduino-cli\arduino-cli.exe'
# ChipVariant harus cocok dengan revisi chip (cek: esptool chip_id). Rev v1.x = prev3, rev v3.x = postv3.
$fqbn = 'esp32:esp32:esp32p4:UploadSpeed=921600,USBMode=hwcdc,CDCOnBoot=cdc,FlashFreq=80,FlashMode=qio,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,DebugLevel=none,PSRAM=enabled,ChipVariant=prev3'
$sketch = Split-Path -Parent $MyInvocation.MyCommand.Path
$port = Get-CimInstance Win32_SerialPort | Where-Object { $_.DeviceID -eq 'COM15' } | Select-Object -First 1
if (-not $port) {
  $port = Get-CimInstance Win32_SerialPort | Where-Object { $_.PNPDeviceID -match 'VID_1A86&PID_7523' } | Select-Object -First 1
}
if (-not $port) {
  $pnp = Get-PnpDevice -Class Ports -ErrorAction SilentlyContinue |
    Where-Object { $_.Status -eq 'OK' -and $_.FriendlyName -match 'CH340 \((COM\d+)\)' } |
    Select-Object -First 1
  if ($pnp -and $pnp.FriendlyName -match 'CH340 \((COM\d+)\)') {
    $port = [pscustomobject]@{ DeviceID = $Matches[1]; Name = $pnp.FriendlyName }
  }
}
if (-not $port) {
  throw 'Port unggah tidak ketemu. Colok kabel ke USB-C yang muncul sebagai USB-SERIAL CH340.'
}
Write-Host "Unggah ke $($port.DeviceID)  $($port.Name)"
& $cli compile --fqbn $fqbn $sketch
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $cli upload -p $port.DeviceID --fqbn $fqbn $sketch
exit $LASTEXITCODE
