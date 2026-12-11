# Port CH340 kiosk P4: utamakan COM13, lalu COM15, lalu deteksi VID CH340.
function Get-KioskP4SerialPort {
    foreach ($id in @('COM13', 'COM15')) {
        $hit = Get-CimInstance Win32_SerialPort -ErrorAction SilentlyContinue |
            Where-Object { $_.DeviceID -eq $id } |
            Select-Object -First 1
        if ($hit) {
            return $hit
        }
    }
    $hit = Get-CimInstance Win32_SerialPort -ErrorAction SilentlyContinue |
        Where-Object { $_.PNPDeviceID -match 'VID_1A86&PID_7523' } |
        Select-Object -First 1
    if ($hit) {
        return $hit
    }
    $pnp = Get-PnpDevice -Class Ports -ErrorAction SilentlyContinue |
        Where-Object { $_.Status -eq 'OK' -and $_.FriendlyName -match 'CH340 \((COM\d+)\)' } |
        Select-Object -First 1
    if ($pnp -and $pnp.FriendlyName -match 'CH340 \((COM\d+)\)') {
        return [pscustomobject]@{ DeviceID = $Matches[1]; Name = $pnp.FriendlyName }
    }
    return $null
}