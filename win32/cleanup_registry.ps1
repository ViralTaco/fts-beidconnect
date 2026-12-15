<#
.SYNOPSIS
    Dumps, then deletes (after confirmation), the registry entries created by the
    BeIDConnect installers.

.DESCRIPTION
    1. Dump: every existing key (values + subkeys) is displayed, grouped by
       installation type (per-user / per-machine).
    2. Confirm: one [y/N] question per installation type (Enter alone = No).
    3. Delete: on Y, all keys of that installation type are deleted.
    -Force deletes without asking (the dump is still shown).

    Scopes:
      - HKCU: per-user installer (beidconnect.wxs).
      - HKLM: admin installer (beidconnect_admin.wxs), administrator rights required.

.PARAMETER Scope
    User | Machine | All (default).

.PARAMETER Force
    Delete without asking for confirmation.

.EXAMPLE
    .\cleanup_registry.ps1
    .\cleanup_registry.ps1 -Scope User
    .\cleanup_registry.ps1 -Scope Machine -Force

.NOTES
    ==== MAINTENANCE (notes for humans and AI assistants) ====
    This script is derived BY HAND from two WiX files; it must be updated
    whenever they change:
      - win32\beidconnect.wxs        -> per-user,    Root="HKCU"
      - win32\beidconnect_admin.wxs  -> per-machine, Root="HKLM"

    wxs -> script mapping:
      - Every <RegistryKey Root=".." Key=".."> and every <RegistryValue Root=".." Key="..">
        (KeyPath included) becomes one entry in $Targets below, with:
          Hive   = CurrentUser (HKCU) or LocalMachine (HKLM)
          SubKey = the Key attribute, as is
          Source = the .wxs file name (traceability)
      - A key present in both .wxs files gives two entries (one per hive).
      - The whole key is deleted (DeleteSubKeyTree), not just the value: every
        targeted key is specific to BeIDConnect. Never target a shared key
        (e.g. ...\NativeMessagingHosts itself).
      - Manufacturer-owned parent keys (Software\BOSA) go in $ParentsIfEmpty:
        deleted only when empty.

    32/64-bit views:
      - beidconnect_admin.wxs is built for x86 and x64:
          - x86 package: all keys in WOW6432Node.
          - x64 package: all keys in BOTH the 64-bit view and WOW6432Node (Chrome reads
            the Extensions key from WOW6432Node only; 32-bit browsers may read
            NativeMessagingHosts from WOW6432Node only).
        The script therefore processes every HKLM key in both the Registry32 AND
        Registry64 views.
      - HKCU\Software is not redirected: a single view (Default) is enough.

    Out of scope (verified):
      - The "beidconnect.exe -setup" custom action does not write to the registry;
        it generates chrome.json / firefox.json in INSTALLFOLDER (files, not registry).
      - The Windows Installer registration (ARP, Installer\Products) is not touched:
        use msiexec /x for a clean uninstall.

    Last synchronized with the .wxs files on: 2026-10-23
#>
[CmdletBinding()]
param(
    [ValidateSet('User', 'Machine', 'All')]
    [string]$Scope = 'All',

    [switch]$Force
)

$ErrorActionPreference = 'Stop'

# ---------------------------------------------------------------------------
# Keys to clean up (see NOTES > MAINTENANCE). Keep in sync with the .wxs files.
# ---------------------------------------------------------------------------
$Targets = @(
    # beidconnect.wxs (per-user)
    @{ Hive = 'CurrentUser';  SubKey = 'Software\BOSA\BeIDConnect';                                          Source = 'beidconnect.wxs' }
    @{ Hive = 'CurrentUser';  SubKey = 'Software\Google\Chrome\Extensions\pencgnkbgaekikmiahiaakjdgaibiipp'; Source = 'beidconnect.wxs' }
    @{ Hive = 'CurrentUser';  SubKey = 'Software\Google\Chrome\NativeMessagingHosts\be.bosa.beidconnect';    Source = 'beidconnect.wxs' }
    @{ Hive = 'CurrentUser';  SubKey = 'Software\Microsoft\Edge\NativeMessagingHosts\be.bosa.beidconnect';   Source = 'beidconnect.wxs' }
    @{ Hive = 'CurrentUser';  SubKey = 'Software\Mozilla\NativeMessagingHosts\be.bosa.beidconnect';          Source = 'beidconnect.wxs' }

    # beidconnect_admin.wxs (per-machine)
    @{ Hive = 'LocalMachine'; SubKey = 'Software\Google\Chrome\Extensions\pencgnkbgaekikmiahiaakjdgaibiipp'; Source = 'beidconnect_admin.wxs' }
    @{ Hive = 'LocalMachine'; SubKey = 'Software\Google\Chrome\NativeMessagingHosts\be.bosa.beidconnect';    Source = 'beidconnect_admin.wxs' }
    @{ Hive = 'LocalMachine'; SubKey = 'Software\Microsoft\Edge\NativeMessagingHosts\be.bosa.beidconnect';   Source = 'beidconnect_admin.wxs' }
    @{ Hive = 'LocalMachine'; SubKey = 'Software\Mozilla\NativeMessagingHosts\be.bosa.beidconnect';          Source = 'beidconnect_admin.wxs' }
)

# Manufacturer-owned parent keys: deleted only when empty.
$ParentsIfEmpty = @(
    @{ Hive = 'CurrentUser'; SubKey = 'Software\BOSA' }
)

# ---------------------------------------------------------------------------

function Get-Views([string]$Hive) {
    if ($Hive -eq 'LocalMachine' -and [Environment]::Is64BitOperatingSystem) {
        return @([Microsoft.Win32.RegistryView]::Registry64, [Microsoft.Win32.RegistryView]::Registry32)
    }
    return @([Microsoft.Win32.RegistryView]::Default)
}

function Format-KeyName([string]$Hive, [Microsoft.Win32.RegistryView]$View, [string]$SubKey) {
    $root = if ($Hive -eq 'LocalMachine') { 'HKLM' } else { 'HKCU' }
    if ($View -eq 'Registry32' -and [Environment]::Is64BitOperatingSystem -and $SubKey -like 'Software\*') {
        return "$root\Software\WOW6432Node\" + $SubKey.Substring('Software\'.Length)
    }
    return "$root\$SubKey"
}

function Show-Key([Microsoft.Win32.RegistryKey]$Key, [int]$Indent = 1) {
    $pad = '    ' * $Indent
    foreach ($name in $Key.GetValueNames()) {
        $kind = $Key.GetValueKind($name)
        $data = $Key.GetValue($name, $null, 'DoNotExpandEnvironmentNames')
        if ($data -is [array]) { $data = $data -join ', ' }
        $label = if ($name) { $name } else { '(Default)' }
        Write-Host ("{0}{1} [{2}] = {3}" -f $pad, $label, $kind, $data)
    }
    foreach ($sub in $Key.GetSubKeyNames()) {
        Write-Host "$pad[$sub]" -ForegroundColor DarkCyan
        $child = $Key.OpenSubKey($sub)
        try { Show-Key $child ($Indent + 1) } finally { $child.Close() }
    }
}

# Returns $true if the user confirms. Enter alone means No. -Force answers yes without asking.
function Confirm-Delete([string]$Question) {
    if ($Force) { return $true }
    while ($true) {
        switch ((Read-Host "$Question [y/N]").Trim().ToUpper()) {
            'Y' { return $true }
            { $_ -in '', 'N' } { return $false }
        }
    }
}

$installTypes = @(
    @{ Hive = 'CurrentUser';  Label = 'per-user installation (beidconnect.wxs, HKCU)' }
    @{ Hive = 'LocalMachine'; Label = 'per-machine installation (beidconnect_admin.wxs, HKLM)' }
)
$hives = switch ($Scope) {
    'User'    { @('CurrentUser') }
    'Machine' { @('LocalMachine') }
    'All'     { @('CurrentUser', 'LocalMachine') }
}

if ('LocalMachine' -in $hives) {
    $isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
        ).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
    if (-not $isAdmin) {
        Write-Warning 'HKLM skipped: administrator rights required (restart PowerShell as administrator).'
        $hives = @($hives | Where-Object { $_ -ne 'LocalMachine' })
    }
}
$installTypes = @($installTypes | Where-Object { $_.Hive -in $hives })

# Phase 1: dump every existing key, grouped by installation type.
$found = @{}
foreach ($type in $installTypes) {
    $found[$type.Hive] = @()
    Write-Host ''
    Write-Host "=== $($type.Label) ===" -ForegroundColor Cyan
    foreach ($t in $Targets | Where-Object { $_.Hive -eq $type.Hive }) {
        foreach ($view in Get-Views $t.Hive) {
            $name = Format-KeyName $t.Hive $view $t.SubKey
            $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey($t.Hive, $view)
            try {
                $key = $base.OpenSubKey($t.SubKey)
                if ($null -eq $key) {
                    Write-Host "Not found: $name" -ForegroundColor DarkGray
                    continue
                }
                Write-Host $name -ForegroundColor Yellow
                try { Show-Key $key } finally { $key.Close() }
                $found[$type.Hive] += @{ Hive = $t.Hive; View = $view; SubKey = $t.SubKey; Name = $name }
            }
            finally {
                $base.Close()
            }
        }
    }
}

# Phase 2: one confirmation per installation type, then delete all its keys.
$foundCount = 0; $deleted = 0
foreach ($type in $installTypes) {
    $keys = $found[$type.Hive]
    $foundCount += $keys.Count
    Write-Host ''
    if ($keys.Count -eq 0) {
        Write-Host "Nothing to delete for the $($type.Label)." -ForegroundColor DarkGray
        continue
    }
    if (-not (Confirm-Delete "Delete the $($keys.Count) key(s) of the $($type.Label)?")) {
        Write-Host '  -> kept'
        continue
    }
    foreach ($k in $keys) {
        $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey($k.Hive, $k.View)
        try {
            $base.DeleteSubKeyTree($k.SubKey, $false)
            $deleted++
            Write-Host "  Deleted: $($k.Name)" -ForegroundColor Green
        }
        finally {
            $base.Close()
        }
    }

    foreach ($p in $ParentsIfEmpty | Where-Object { $_.Hive -eq $type.Hive }) {
        foreach ($view in Get-Views $p.Hive) {
            $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey($p.Hive, $view)
            try {
                $key = $base.OpenSubKey($p.SubKey)
                if ($null -eq $key) { continue }
                $empty = ($key.SubKeyCount -eq 0 -and $key.ValueCount -eq 0)
                $key.Close()
                if ($empty) {
                    $base.DeleteSubKey($p.SubKey, $false)
                    Write-Host "  Deleted (empty): $(Format-KeyName $p.Hive $view $p.SubKey)" -ForegroundColor Green
                }
            }
            finally {
                $base.Close()
            }
        }
    }
}

Write-Host ''
Write-Host "Done: $foundCount key(s) found, $deleted deleted."
