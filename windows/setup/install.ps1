# Installs the Caelestia shell for this user: the program, its settings, GlazeWM's, the terminal's, and a start at sign-in.
# Everything it replaces is kept in the backup folder first, and restore.ps1 puts it back.
#   powershell -ExecutionPolicy Bypass -File install.ps1 [-NoStart]
param([switch]$NoStart)
$ErrorActionPreference = 'Stop'

$source = Split-Path $PSScriptRoot
$data = "$env:USERPROFILE\.local\share\caelestia"
$app = "$data\app"
$backup = "$data\backup"
$list = "$backup\files.json"
$utf8 = New-Object Text.UTF8Encoding $false

$entries = New-Object Collections.ArrayList
if (Test-Path $list) { foreach ($entry in (Get-Content $list -Raw | ConvertFrom-Json)) { [void]$entries.Add($entry) } }
New-Item -ItemType Directory -Force $backup | Out-Null

# Remembers a file as it was before the first install, or that there was none
function Protect-File($path) {
    if ($entries | Where-Object path -eq $path) { return }
    $copy = $null
    if (Test-Path -LiteralPath $path) {
        $copy = '{0:d2}-{1}' -f $entries.Count, (Split-Path $path -Leaf)
        Copy-Item -LiteralPath $path "$backup\$copy"
    }
    [void]$entries.Add([pscustomobject]@{ path = $path; copy = $copy })
    [IO.File]::WriteAllText($list, (ConvertTo-Json @($entries)), $utf8)
}

# Settings that are there already stay as they are
function Install-Setting($from, $to) {
    if (Test-Path -LiteralPath $to) { "Kept      $to"; return }
    Protect-File $to
    New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null
    Copy-Item -LiteralPath $from $to
    "Added     $to"
}

if (Test-Path "$app\bin\caelestia.exe") { & "$app\bin\caelestia.exe" shell stop; & "$app\bin\caelestia.exe" browser stop; Wait-Process caelestia -Timeout 15 -ErrorAction Ignore }
robocopy "$source\bin" "$app\bin" /MIR /R:15 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw 'Could not copy the program' }
robocopy "$source\share" "$app\share" /MIR /R:15 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
robocopy "$source\extension" "$app\extension" /MIR /R:15 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
robocopy "$source\setup" "$app\setup" /MIR /R:15 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
"Installed $app"

$config = "$env:USERPROFILE\.config"
$state = "$env:USERPROFILE\.local\state\caelestia"
foreach ($file in Get-ChildItem "$PSScriptRoot\config") { Install-Setting $file.FullName "$config\caelestia\$($file.Name)" }
Install-Setting "$app\bin\qml\qs\keybinds.json" "$config\caelestia\keybinds.json"
foreach ($file in Get-ChildItem "$PSScriptRoot\state") { Install-Setting $file.FullName "$state\$($file.Name)" }
Install-Setting "$PSScriptRoot\starship.toml" "$config\starship.toml"
$pictures = "$([Environment]::GetFolderPath('MyPictures'))\Wallpapers"
foreach ($file in Get-ChildItem "$PSScriptRoot\wallpapers") { Install-Setting $file.FullName "$pictures\$($file.Name)" }

$glazewm = "$env:USERPROFILE\.glzr\glazewm\config.yaml"
Protect-File $glazewm
New-Item -ItemType Directory -Force (Split-Path $glazewm) | Out-Null
Copy-Item "$PSScriptRoot\glazewm.yaml" $glazewm -Force
"Set       $glazewm"

# PowerShell 7 only. An existing profile gets one more line
$profile7 = "$([Environment]::GetFolderPath('MyDocuments'))\PowerShell\Microsoft.PowerShell_profile.ps1"
$line = ". `"$app\setup\profile.ps1`""
$text = if (Test-Path $profile7) { [IO.File]::ReadAllText($profile7) } else { '' }
if (-not $text.Contains($line)) {
    Protect-File $profile7
    New-Item -ItemType Directory -Force (Split-Path $profile7) | Out-Null
    [IO.File]::WriteAllText($profile7, ($text.TrimEnd() + "`r`n$line`r`n").TrimStart(), $utf8)
    "Set       $profile7"
}

# The look of every Windows Terminal profile. Which one opens by default stays the same
$terminal = "$env:LOCALAPPDATA\Packages\Microsoft.WindowsTerminal_8wekyb3d8bbwe\LocalState\settings.json"
if (Test-Path $terminal) {
    Protect-File $terminal
    $settings = [IO.File]::ReadAllText($terminal) | ConvertFrom-Json
    $look = [IO.File]::ReadAllText("$PSScriptRoot\terminal.json") | ConvertFrom-Json
    if (-not $settings.profiles.defaults) { $settings.profiles | Add-Member -Force defaults ([pscustomobject]@{}) }
    foreach ($property in $look.profiles.defaults.PSObject.Properties) {
        $settings.profiles.defaults | Add-Member -Force $property.Name $property.Value
    }
    $others = @($settings.schemes | Where-Object { $_ -and $_.name -ne 'Caelestia' })
    $settings | Add-Member -Force schemes ($others + $look.schemes)
    [IO.File]::WriteAllText($terminal, (ConvertTo-Json $settings -Depth 32), $utf8)
    "Set       $terminal"
}

$shortcut = "$([Environment]::GetFolderPath('Startup'))\Caelestia.lnk"
Protect-File $shortcut
$link = (New-Object -ComObject WScript.Shell).CreateShortcut($shortcut)
$link.TargetPath = "$app\bin\caelestia-shell.exe"
$link.WorkingDirectory = $env:USERPROFILE
$link.Description = 'Caelestia shell'
$link.Save()
"Set       $shortcut"

if (-not (Test-Path "$state\wallpaper\path.txt")) {
    $first = Get-ChildItem $pictures -File | Select-Object -First 1
    if ($first) { & "$app\bin\caelestia.exe" wallpaper set $first.FullName | Out-Null }
}

"`nTo undo all of this: powershell -ExecutionPolicy Bypass -File `"$app\setup\restore.ps1`""
if (-not $NoStart) { Start-Process "$app\bin\caelestia-shell.exe" -WorkingDirectory $env:USERPROFILE }
