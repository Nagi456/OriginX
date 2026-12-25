#pragma once

namespace {
// PowerShell used by WriteSwitchScript for Windows game version switching.
constexpr const char* SwitchScript = R"ps(param([string]$Mode, [string]$Package, [string]$Helper, [string]$ExpectedId, [string]$Consent, [string]$Backup)
function Get-WorldCount {
    $total = 0
    foreach ($worlds in @(Get-ChildItem -Path (Join-Path $env:APPDATA 'Minecraft Bedrock\Users\*\games\com.mojang\minecraftWorlds') -Directory -ErrorAction SilentlyContinue)) {
        $total += @(Get-ChildItem -LiteralPath $worlds.FullName -Directory -ErrorAction SilentlyContinue).Count
    }
    return $total
}
function Get-MinecraftVersionId([version]$Version) {
    $parts = @($Version.Major, $Version.Minor, $Version.Build, $Version.Revision)
    if ($parts[0] -ge 26) { $parts = $parts[0..2] }
    elseif ($parts[3] -eq 0 -and $parts[2] -ge 100) {
        $parts = @($parts[0], $parts[1], [int][math]::Floor($parts[2] / 100), ($parts[2] % 100))
    }
    if ($parts.Count -eq 4 -and $parts[0] -eq 1 -and $parts[1] -ge 26) { $parts = $parts[1..3] }
    return ($parts -join '.')
}
$ErrorActionPreference = 'Stop'
function Set-SwitchStep([string]$Text) {
    try { [IO.File]::WriteAllText((Join-Path $PSScriptRoot 'switch-progress.txt'), $Text) } catch {}
}
try {
    if (-not (Get-AppxPackage -Name Microsoft.GamingServices)) { Write-Output 'Gaming Services is not installed.'; exit 2 }
    $game = Get-AppxPackage -Name Microsoft.MinecraftUWP | Select-Object -First 1
    if (-not $game) { Write-Output 'Minecraft is not installed.'; exit 3 }
    Write-Output ('Installed: ' + $game.Version + ' (' + $game.SignatureKind + ')')
    if ($Mode -eq 'query') { Write-Output ('NormalId: ' + (Get-MinecraftVersionId $game.Version)); exit 0 }
    # Not only the Xbox app / Store: Minecraft bought elsewhere (e.g. a code from Amazon) can report another kind.
    if ("$($game.SignatureKind)" -ne 'Store') { Write-Output ('Not from the Store: ' + $game.SignatureKind) }
    # A game registered from a plain folder (OderSo and similar launchers: SignatureKind None or Developer, or
    # IsDevelopmentMode) blocks every packaged install with 0x80073CFB (2026-11-18). Design 2026-11-19 section 5
    # (user, 2026-11-21): with the user's consent it is recorded, worlds and settings are backed up, it is
    # unregistered, and put back from its own AppxManifest.xml if the install fails (3-C, 2026-11-20).
    # Developer Mode is required for everyone (user, 2026-11-21): exit 12 before any download.
    Write-Output ('Development mode registration: ' + $game.IsDevelopmentMode)
    $developerMode = $false
    try {
        $unlock = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock' -ErrorAction Stop
        Write-Output ('Developer mode: ' + $unlock.AllowDevelopmentWithoutDevLicense)
        $developerMode = ("$($unlock.AllowDevelopmentWithoutDevLicense)" -eq '1')
    } catch { Write-Output 'Developer mode: unknown' }
    $loose = ("$($game.SignatureKind)" -eq 'None' -or "$($game.SignatureKind)" -eq 'Developer' -or "$($game.IsDevelopmentMode)" -eq 'True')
    if ($loose) { Write-Output ('Folder registration: ' + $game.InstallLocation) }
    if ($Mode -ne 'install') {
        if ($Mode -eq 'check' -and $ExpectedId -and (Get-MinecraftVersionId $game.Version) -eq $ExpectedId) {
            Write-Output ('Normal launch is already ' + $ExpectedId)
            exit 10
        }
        if (-not $developerMode) { Write-Output 'Developer Mode is off.'; exit 12 }
        if ($Mode -eq 'check' -and $loose -and $Consent -ne '1') { exit 11 }
        exit 0
    }
    if (-not $developerMode) { Write-Output 'Developer Mode is off.'; exit 12 }
    if ($loose -and $Consent -ne '1') { exit 11 }
    if (-not $ExpectedId) { throw 'Expected Minecraft version is missing.' }
    if (Get-Process -Name Minecraft.Windows -ErrorAction SilentlyContinue) { throw 'Close Minecraft before changing the normal-launch version.' }
    $manifest = $null
    Set-SwitchStep 'prepare'
    $worldsBefore = Get-WorldCount
    Write-Output ('Worlds before: ' + $worldsBefore)
    if ($loose) {
        $manifest = Join-Path $game.InstallLocation 'AppxManifest.xml'
        if (-not (Test-Path -LiteralPath $manifest)) { Write-Output ('No AppxManifest.xml at ' + $manifest + '; nothing was changed.'); exit 13 }
        # Record first, kept: how to register it again (section 5-4).
        try {
            New-Item -ItemType Directory -Force -Path $Backup | Out-Null
            $record = Join-Path (Split-Path $Backup -Parent) ('loose-registration-' + ((Split-Path $Backup -Leaf) -replace '^backup-', '') + '.txt')
            $game | Format-List * | Out-File -LiteralPath $record -Encoding utf8
            Add-Content -LiteralPath $record -Value ('Manifest: ' + $manifest) -Encoding utf8
            Write-Output ('Registration saved: ' + $record)
            Write-Output ('Manifest: ' + $manifest)
            # Back up worlds and settings (section 5-5, user 2026-11-19); any failure stops before unregistering.
            $users = Join-Path $env:APPDATA 'Minecraft Bedrock\Users'
            foreach ($mojang in @(Get-ChildItem -Path (Join-Path $users '*\games\com.mojang') -Directory -ErrorAction SilentlyContinue)) {
                $relative = $mojang.FullName.Substring($users.Length).TrimStart('\')
                foreach ($part in @('minecraftWorlds', 'minecraftpe')) {
                    $from = Join-Path $mojang.FullName $part
                    if (-not (Test-Path -LiteralPath $from)) { continue }
                    $to = Join-Path (Join-Path $Backup $relative) $part
                    New-Item -ItemType Directory -Force -Path (Split-Path $to -Parent) | Out-Null
                    & (Join-Path $env:SystemRoot 'System32\robocopy.exe') $from $to /E /COPY:DAT /DCOPY:T /R:1 /W:1 /XJ /NP /NFL /NDL /NJH /NJS |
                        ForEach-Object { Write-Output ('  robocopy: ' + $_) }
                    if ($LASTEXITCODE -ge 8) {
                        $code = $LASTEXITCODE
                        throw ('robocopy exit ' + $code + ': ' + $from)
                    }
                }
            }
            $size = (Get-ChildItem -LiteralPath $Backup -Recurse -File -ErrorAction SilentlyContinue | Measure-Object -Property Length -Sum).Sum
            Write-Output ('Backup: ' + $Backup + ' (' + [math]::Round(($size / 1MB), 1) + ' MB)')
        } catch { Write-Output ('Backup failed, nothing was unregistered: ' + $_.Exception.Message); exit 13 }
        try { Remove-AppxPackage -Package $game.PackageFullName -PreserveApplicationData -ErrorAction Stop }
        catch { Write-Output ('Could not unregister, nothing else was changed: ' + $_.Exception.Message); exit 13 }
        Write-Output ('Unregistered: ' + $game.PackageFullName)
    }
    function Restore-Registration {
        if (-not $manifest) { return }
        if (Get-AppxPackage -Name Microsoft.MinecraftUWP) { return }
        try { Add-AppxPackage -Register $manifest -ErrorAction Stop; Write-Output ('Registered again from ' + $manifest); exit 14 }
        catch { Write-Output ('Could not register again: ' + $_.Exception.Message); exit 15 }
    }
    # Add-AppxPackage runs in its own pipeline so its percent can be read while it works (design 2026-11-26):
    # the launcher reads switch-progress.txt beside this script ("install <percent>").
    try {
        Set-SwitchStep 'install 0'
        # Each new percent goes to the log with the seconds since the install began (2026-12-09: the author saw 0%
        # until the end), so one switch shows what Windows really reports.
        $installWatch = [Diagnostics.Stopwatch]::StartNew()
        $lastPercent = -1
        $deploy = [powershell]::Create()
        [void]$deploy.AddCommand('Add-AppxPackage').AddParameter('Path', $Package).AddParameter('ForceUpdateFromAnyVersion').AddParameter('ErrorAction', 'Stop')
        $running = $deploy.BeginInvoke()
        while (-not $running.IsCompleted) {
            $records = $deploy.Streams.Progress
            if ($records.Count -gt 0) {
                $percent = $records[$records.Count - 1].PercentComplete
                if ($percent -ge 0 -and $percent -ne $lastPercent) {
                    Write-Output ('Install progress ' + $percent + '% after ' + [int]$installWatch.Elapsed.TotalSeconds + ' s')
                    $lastPercent = $percent
                }
                if ($percent -ge 0) { Set-SwitchStep ('install ' + $percent) }
            }
            Start-Sleep -Milliseconds 300
        }
        try { [void]$deploy.EndInvoke($running) }
        catch {
            $failure = $_.Exception
            if ($failure -is [System.Management.Automation.MethodInvocationException] -and $failure.InnerException) { $failure = $failure.InnerException }
            if ($failure -is [System.Management.Automation.ActionPreferenceStopException] -and $failure.ErrorRecord) { $failure = $failure.ErrorRecord.Exception }
            throw $failure
        }
        if ($deploy.Streams.Error.Count -gt 0) { throw $deploy.Streams.Error[0].Exception }
        Write-Output ('Install finished after ' + [int]$installWatch.Elapsed.TotalSeconds + ' s')
        Set-SwitchStep 'install 100'
    }
    catch {
        # Windows' own reason: the error code and, through the ActivityId in the message, its install log.
        $message = $_.Exception.Message
        Write-Output $message
        Write-Output ('HRESULT: ' + ('0x{0:X8}' -f $_.Exception.HResult))
        if ($message -match '([0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12})') {
            $activity = $Matches[1]
            Write-Output ('ActivityId: ' + $activity)
            try {
                Get-AppPackageLog -ActivityID $activity -ErrorAction Stop | Select-Object -Last 25 |
                    ForEach-Object { Write-Output ('  [' + $_.Id + '] ' + ("$($_.Message)" -replace '\s+', ' ')) }
            } catch { Write-Output ('Could not read the Windows install log: ' + $_.Exception.Message) }
        }
        Restore-Registration
        exit 4
    }
    $game = Get-AppxPackage -Name Microsoft.MinecraftUWP | Select-Object -First 1
    if (-not $game -or (Get-MinecraftVersionId $game.Version) -ne $ExpectedId) {
        Write-Output ('Windows did not register the requested normal-launch version ' + $ExpectedId)
        Restore-Registration
        exit 1
    }
    Write-Output ('Now: ' + $game.Version + ' at ' + $game.InstallLocation)
    $worldsAfter = Get-WorldCount
    Write-Output ('Worlds after: ' + $worldsAfter)
    if ($worldsAfter -lt $worldsBefore) { Write-Output ('WARNING: fewer worlds than before (' + $worldsBefore + ' -> ' + $worldsAfter + '). Backup: ' + $Backup) }
    Set-SwitchStep 'finish'
    if ($Helper) {
        try { Copy-Item -LiteralPath $Helper -Destination (Join-Path $game.InstallLocation 'gamelaunchhelper.dll') -Force }
        catch { Write-Output ('Could not replace gamelaunchhelper.dll: ' + $_.Exception.Message); exit 5 }
        Write-Output 'Replaced gamelaunchhelper.dll'
    }
    exit 0
} catch {
    Write-Output $_.Exception.Message
    exit 1
}
)ps";
} // namespace
