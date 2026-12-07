<#
.SYNOPSIS
    Installs the UtilitiesForAlibre add-on into Alibre Design.

.DESCRIPTION
    1. Copies UtilitiesForAlibre.dll, UtilitiesForAlibre.adc and the icons from the build output to
       %ProgramData%\Alibre AddOns\UtilitiesForAlibre\
       and the help page from help\ into a help\ folder there
    2. Registers the add-on under HKLM\SOFTWARE\Alibre Design Add-Ons
       (value name = add-on GUID, data = install folder).

    Needs administrator rights; re-launches itself elevated if necessary.
    Close Alibre Design first (the DLL is locked while Alibre runs), and
    restart it afterwards - Alibre only reads add-ons at startup.

.PARAMETER Configuration
    Build configuration to install: Release (default) or Debug.
#>
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'

$AddOnName = 'UtilitiesForAlibre'
$AddOnGuid = '{D2244C35-F038-4490-917F-FE04D5AFF202}'   # must match UtilitiesForAlibre.adc
$RegKey    = 'SOFTWARE\Alibre Design Add-Ons'

# --- Elevation ---------------------------------------------------------------
$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host 'Administrator rights are required - relaunching elevated...'
    $argList = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Configuration', $Configuration)
    Start-Process -FilePath 'powershell.exe' -ArgumentList $argList -Verb RunAs -Wait
    exit
}

try {
    # --- Locate build output --------------------------------------------------
    $projectDir = Split-Path -Parent $PSScriptRoot
    $buildDir   = Join-Path $projectDir "bin\x64\$Configuration"
    $files      = @("$AddOnName.dll", "$AddOnName.adc", "$AddOnName.ico", "CopySketch.ico", "Help.ico", "Colours.ico")

    foreach ($f in $files) {
        if (-not (Test-Path (Join-Path $buildDir $f))) {
            throw "Missing '$f' in '$buildDir'. Build the $Configuration|x64 configuration first."
        }
    }

    # --- Alibre must not be running ------------------------------------------
    if (Get-Process -Name 'Alibre Design' -ErrorAction SilentlyContinue) {
        throw 'Alibre Design is running. Save your work, close Alibre Design, then run this again.'
    }

    # --- Copy files ------------------------------------------------------------
    $targetDir = Join-Path $env:ProgramData "Alibre AddOns\$AddOnName"
    New-Item -ItemType Directory -Path $targetDir -Force | Out-Null   # creates 'Alibre AddOns' too
    foreach ($f in $files) {
        Copy-Item -Path (Join-Path $buildDir $f) -Destination $targetDir -Force
    }
    $pdb = Join-Path $buildDir "$AddOnName.pdb"
    if (Test-Path $pdb) { Copy-Item -Path $pdb -Destination $targetDir -Force }
    Write-Host "Copied add-on files to $targetDir"

    # --- Help ----------------------------------------------------------------------
    # The help page, opened from the ? buttons, goes in a help folder beside the add-on.
    $helpDir = Join-Path $targetDir 'help'
    New-Item -ItemType Directory -Path $helpDir -Force | Out-Null
    if (Test-Path (Join-Path $projectDir 'help\*')) {
        Copy-Item -Path (Join-Path $projectDir 'help\*') -Destination $helpDir -Recurse -Force
    }
    Write-Host "Copied help to $helpDir"

    # --- Register --------------------------------------------------------------
    # Use the .NET API: New-Item -Force on HKLM:\SOFTWARE fails even when elevated.
    $key = [Microsoft.Win32.Registry]::LocalMachine.CreateSubKey($RegKey)
    try {
        $key.SetValue($AddOnGuid, $targetDir, [Microsoft.Win32.RegistryValueKind]::String)
    }
    finally {
        $key.Close()
    }
    Write-Host "Registered $AddOnGuid -> $targetDir under HKLM\$RegKey"

    Write-Host ''
    Write-Host 'Done. Start Alibre Design and look for the "Utilities" ribbon tab.' -ForegroundColor Green
}
catch {
    Write-Host "Install failed: $($_.Exception.Message)" -ForegroundColor Red
}

if ($Host.Name -eq 'ConsoleHost') {
    Write-Host ''
    Read-Host 'Press Enter to close'
}
