# Undoes install.ps1: stops the shell and GlazeWM, brings the taskbar back and restores every file that was replaced.
#   powershell -ExecutionPolicy Bypass -File restore.ps1
# The programs from winget (GlazeWM, Starship, PowerShell 7, JetBrainsMono) stay installed.
$ErrorActionPreference = 'Stop'

$data = "$env:USERPROFILE\.local\share\caelestia"
$cli = "$data\app\bin\caelestia.exe"
$backup = "$data\backup"
$list = "$backup\files.json"

if (Test-Path $cli) {
    & $cli shell stop
    Wait-Process caelestia -Timeout 15 -ErrorAction Ignore # Ends once GlazeWM has
    & $cli restore-taskbar
    & $cli browser stop
}
foreach ($browser in 'Google\Chrome', 'Chromium') {
    Remove-Item "HKCU:\Software\$browser\NativeMessagingHosts\caelestia.dashboard" -ErrorAction Ignore
}

if (Test-Path $list) {
    # Nothing is lost: what is in place now moves here
    $removed = "$data\removed-$(Get-Date -Format yyyyMMdd-HHmmss)"
    New-Item -ItemType Directory -Force $removed | Out-Null
    $number = 0
    foreach ($entry in (Get-Content $list -Raw | ConvertFrom-Json)) {
        if (Test-Path -LiteralPath $entry.path) {
            Move-Item -LiteralPath $entry.path ('{0}\{1:d2}-{2}' -f $removed, $number++, (Split-Path $entry.path -Leaf)) -Force
        }
        if ($entry.copy) {
            Copy-Item -LiteralPath "$backup\$($entry.copy)" $entry.path
            "Restored  $($entry.path)"
        } else {
            "Removed   $($entry.path)"
        }
    }
    Remove-Item $list
    "`nThe files that were in place are in $removed"
}
"The program is still in $data\app and can be deleted"
