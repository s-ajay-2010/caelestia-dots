# The Caelestia prompt. Starship's own script leaves out the right side of the prompt in PowerShell, so it's drawn here
$starship = (Get-Command starship -ErrorAction Ignore).Source
if (-not $starship) { $starship = "$env:ProgramFiles\starship\bin\starship.exe" }
if ($Host.UI.SupportsVirtualTerminal -and (Test-Path $starship)) {
    Invoke-Expression (& $starship init powershell | Out-String)
    $global:CaelestiaStarship = $starship
    $global:CaelestiaPrompt = $function:prompt

    function global:prompt {
        $left = & $global:CaelestiaPrompt
        $code = $global:LASTEXITCODE
        try {
            $width = $Host.UI.RawUI.WindowSize.Width
            $encoding = [Console]::OutputEncoding
            [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
            try {
                $right = (& $global:CaelestiaStarship prompt --right --path $PWD.ProviderPath --terminal-width $width) -join ''
            } finally { [Console]::OutputEncoding = $encoding }
            $length = ($right -replace '\x1b\[[0-9;]*m', '').Length
            if ($length -gt 0 -and $length -lt $width - 20) {
                $cut = $left.LastIndexOf("`n") + 1
                $left = $left.Substring(0, $cut) + "`e7`e[$($width - $length)G$right`e8" + $left.Substring($cut)
            }
        } catch { }
        $global:LASTEXITCODE = $code
        $left
    }
}

if (Get-Command zoxide -ErrorAction Ignore) { Invoke-Expression (& zoxide init powershell --cmd cd | Out-String) }
if (Get-Command eza -ErrorAction Ignore) {
    Remove-Item Alias:ls -ErrorAction Ignore
    function ls { eza --icons --group-directories-first -1 @args }
}
