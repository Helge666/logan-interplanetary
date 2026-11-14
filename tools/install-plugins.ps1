# Make the Windows builds of the LOGAN Interplanetary instruments visible to the DAW: links
#
#   C:\Program Files\Common Files\VST3\<Name>.vst3  ->  instruments\<slug>\deploy\<Name>.vst3
#
# Every build copies the plugin to deploy\, so after linking once each build reaches the DAW
# without another step. Links under names an instrument had before are removed, so that a host
# does not find the same plugin twice. Writing to Program Files needs administrator rights:
# the script runs its link step once more with them (one UAC prompt).
#
#   tools\install-plugins.ps1 [-Instruments string-theory-2] [-DryRun]

param(
    [string[]]$Instruments = @(),
    [switch]$DryRun,
    [string]$StepList = ""          # internal: the link step, run with administrator rights
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$ProgramFiles = if ($env:ProgramW6432) { $env:ProgramW6432 } else { $env:ProgramFiles }
$Vst3Dir = Join-Path $ProgramFiles "Common Files\VST3"

# Names an instrument's VST3 had before; their links or copies are removed.
$Retired = @{
    "string-theory-2" = @("Logan Runs.vst3")
    "acacias-axe" = @("AlesiasAxe.vst3")
}

# ---- the link step: "link`t<path>`t<target>" or "remove`t<path>" per line ------------------
if ($StepList -ne "") {
    $ok = $true
    $out = foreach ($line in Get-Content $StepList) {
        $f = $line -split "`t"
        try {
            if ($f[0] -eq "remove" -or $f[0] -eq "link") {
                if (Test-Path -LiteralPath $f[1]) {
                    $item = Get-Item -LiteralPath $f[1] -Force
                    if ($item.LinkType) {
                        # rmdir removes only the link, never the folder it points to.
                        & cmd.exe /c rmdir "$($f[1])"
                    } else {
                        Remove-Item -LiteralPath $f[1] -Recurse -Force
                    }
                    Write-Output "  removed $($f[1])"
                }
            }
            if ($f[0] -eq "link") {
                New-Item -ItemType SymbolicLink -Path $f[1] -Target $f[2] | Out-Null
                Write-Output "  $($f[1]) -> $($f[2])"
            }
        } catch {
            Write-Output "  FAILED $($f[1]): $($_.Exception.Message)"; $ok = $false
        }
    }
    $out | Set-Content -Encoding utf8 "$StepList.log"
    if ($ok) { exit 0 } else { exit 1 }
}

# ---- plan, as the user ------------------------------------------------------------------
if ($Instruments.Count -eq 0) {
    $Slugs = Get-ChildItem -Directory (Join-Path $Root "instruments") | ForEach-Object { $_.Name }
} else {
    $Slugs = $Instruments
}

function Get-ProductName([string]$slug) {
    # A DPF instrument: the binary's name is NAME in plugin\Makefile.
    $mk = Join-Path $Root "instruments\$slug\plugin\Makefile"
    if (Test-Path $mk) {
        $line = Select-String -Path $mk -Pattern '^NAME\s*=\s*(\S+)' | Select-Object -First 1
        if ($line) { return $line.Matches[0].Groups[1].Value }
    }
    $cm = Join-Path $Root "instruments\$slug\src\plugin\CMakeLists.txt"
    if (-not (Test-Path $cm)) { return $null }
    $line = Select-String -Path $cm -Pattern 'PRODUCT_NAME\s+"([^"]+)"' | Select-Object -First 1
    if ($line) { return $line.Matches[0].Groups[1].Value } else { return $null }
}

$steps = @()
$missing = @()
foreach ($slug in $Slugs) {
    $name = Get-ProductName $slug
    if (-not $name) { continue }    # no plugin yet (research only)
    $target = Join-Path $Root "instruments\$slug\deploy\$name.vst3"
    if (-not (Test-Path $target)) {
        Write-Host "${slug}: $target does not exist yet (build the instrument first)"
        $missing += $slug
        continue
    }
    foreach ($old in $Retired[$slug]) {
        $p = Join-Path $Vst3Dir $old
        if (Test-Path -LiteralPath $p) { $steps += "remove`t$p" }
    }
    $link = Join-Path $Vst3Dir "$name.vst3"
    $current = if (Test-Path -LiteralPath $link) { [string]((Get-Item -LiteralPath $link -Force).Target | Select-Object -First 1) } else { "" }
    if ($current -ne $target) { $steps += "link`t$link`t$target" }
}

if ($DryRun) {
    foreach ($s in $steps) { $f = $s -split "`t"; Write-Host "  would $($f[0]) $($f[1])" }
    if ($missing.Count -gt 0) { exit 1 } else { exit 0 }
}
if ($steps.Count -eq 0) {
    Write-Host "Nothing to do: the links are in place."
    if ($missing.Count -gt 0) { exit 1 } else { exit 0 }
}

# ---- link, with administrator rights ----------------------------------------------------
$Stage = Join-Path $env:TEMP "logan-interplanetary-install"
New-Item -ItemType Directory -Force $Stage | Out-Null
$list = Join-Path $Stage "steps.txt"
$steps | Set-Content -Encoding utf8 $list
if (Test-Path "$list.log") { Remove-Item -Force "$list.log" }
$admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)
if ($admin) {
    & $PSCommandPath -StepList $list
    $code = $LASTEXITCODE
} else {
    Write-Host "Linking in $Vst3Dir needs administrator rights (Windows asks once)."
    try {
        $p = Start-Process -FilePath "powershell.exe" -Verb RunAs -Wait -PassThru -WindowStyle Hidden `
            -ArgumentList @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "`"$PSCommandPath`"", "-StepList", "`"$list`"")
        $code = $p.ExitCode
    } catch {
        Write-Host "Nothing changed: administrator rights were refused."
        exit 1
    }
}
if (Test-Path "$list.log") { Get-Content "$list.log" | Write-Host }
if ($code -ne 0) { Write-Host "Some steps failed."; exit 1 }
Write-Host "Done. Rescan plugins in the DAW (or restart it)."
if ($missing.Count -gt 0) { exit 1 }
