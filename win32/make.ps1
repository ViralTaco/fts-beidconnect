<#
.SYNOPSIS
    Builds beidconnect for Windows: sets up the Visual Studio environment, then runs nmake.

.DESCRIPTION
    1. If no Visual Studio developer environment is active, probes the installed
       Visual Studio editions (newest first), loads its VsDevCmd.bat environment into
       this PowerShell session and sets BEIDCONNECT_VS_PROJECTPATH accordingly.
    2. For targets that sign binaries/MSIs, shows the Visual Studio installation used to
       compile and asks which build to make:
         - debug (default): sign with the self-signed test certificate
           (bosa_self_signed_test_cert.pfx, created with create_test_self_signed_cert.ps1).
         - prod: sign with the official BOSA code-signing certificate (PRODUCTION=1).
       The script stops with a message if the chosen certificate is not available.
    3. Runs "nmake <Target>" with the Makefile in this folder.

.PARAMETER Target
    nmake target (default: the Makefile's first target, "all").

.PARAMETER Mode
    Prod or Debug. When omitted, the script asks (default Debug).

.EXAMPLE
    .\make.ps1
    .\make.ps1 pkgadmin
    .\make.ps1 pkg -Mode Prod
    .\make.ps1 clean
#>
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [string]$Target = '',

    [ValidateSet('Prod', 'Debug')]
    [string]$Mode
)

$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

# Targets that run $(SIGN) in the Makefile ('' = default target "all").
$signingTargets = @('', 'all', 'pkg', 'pkgadmin')

# --- Visual Studio environment ------------------------------------------------

# Runs a .bat in cmd and copies the resulting environment into this session.
function Import-BatchEnvironment([string]$BatchFile) {
    $output = cmd /c "`"$BatchFile`" >nul 2>&1 && set"
    if ($LASTEXITCODE -ne 0) { throw "Failed to run $BatchFile" }
    foreach ($line in $output) {
        if ($line -match '^([^=]+)=(.*)$') {
            Set-Item -Path "Env:$($Matches[1])" -Value $Matches[2]
        }
    }
}

if (-not $env:WindowsSdkDir) {
    Write-Host 'Setup Env...'
    $editions = @(
        @{ Label = '2026 Professional';  Path = 'C:\Program Files\Microsoft Visual Studio\18\Professional';     Project = 'VS_2026' }
        @{ Label = '2022 Professional';  Path = 'C:\Program Files\Microsoft Visual Studio\2022\Professional';   Project = 'VS_2022' }
        @{ Label = '2022 Community';     Path = 'C:\Program Files\Microsoft Visual Studio\2022\Community';      Project = 'VS_2022' }
        @{ Label = '2019 Professional';  Path = 'C:\Program Files (x86)\Microsoft Visual Studio\2019\Professional'; Project = 'VS_2019' }
        @{ Label = '2019 Community';     Path = 'C:\Program Files (x86)\Microsoft Visual Studio\2019\Community';    Project = 'VS_2019' }
        @{ Label = '2019 BuildTools';    Path = 'C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools';   Project = 'VS_2019' }
    )
    $vs = $editions | Where-Object { Test-Path (Join-Path $_.Path 'Common7\Tools\VsDevCmd.bat') } | Select-Object -First 1
    if (-not $vs) {
        throw 'No supported Visual Studio installation found.'
    }
    Write-Host "Found $($vs.Label)"
    Import-BatchEnvironment (Join-Path $vs.Path 'Common7\Tools\VsDevCmd.bat')
    $env:BEIDCONNECT_VS_PROJECTPATH = $vs.Project
}

# Visual Studio used to compile (VSINSTALLDIR is set by VsDevCmd.bat). When the
# environment was already active, the Makefile's default project folder applies.
$vsInstallDir = if ($env:VSINSTALLDIR) { $env:VSINSTALLDIR.TrimEnd('\') } else { '(unknown)' }
$vsProject    = if ($env:BEIDCONNECT_VS_PROJECTPATH) { $env:BEIDCONNECT_VS_PROJECTPATH } else { 'VS_2019 (Makefile default)' }

# --- Signing mode -------------------------------------------------------------

# Prints an error and stops the script.
function Stop-Build([string]$Message) {
    Write-Host ''
    Write-Host $Message -ForegroundColor Red
    exit 1
}

$nmakeArgs = @()
if ($Target -in $signingTargets) {
    Write-Host ''
    Write-Host "Visual Studio : $vsInstallDir"
    Write-Host "Project       : $vsProject"
    if (-not $Mode) {
        $answer = Read-Host 'Build mode: [P]rod (official BOSA certificate) / [D]ebug (self-signed certificate) [D]'
        $Mode = if ($answer.Trim().ToUpper() -in 'P', 'PROD') { 'Prod' } else { 'Debug' }
    }

    if ($Mode -eq 'Prod') {
        # Certificate subject taken from the prod SIGN line of the Makefile (signtool /n),
        # looked up where signtool looks by default: the current user's "My" store.
        $makefile = Get-Content (Join-Path $PSScriptRoot 'Makefile') -Raw
        $subject = [regex]::Match($makefile, 'signtool sign [^\r\n]*/n "([^"]+)"').Groups[1].Value
        $now = Get-Date
        $cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
            Where-Object { $_.Subject -like "*$subject*" -and $_.NotBefore -le $now -and $_.NotAfter -ge $now } |
            Select-Object -First 1
        if (-not $cert) {
            Stop-Build ("Official code-signing certificate not found: no valid code-signing certificate " +
                "matching `"$subject`" in Cert:\CurrentUser\My.`n" +
                'Connect the signing token / install the certificate, then try again.')
        }
        Write-Host "Signing: official BOSA certificate (prod) - $($cert.Subject), expires $($cert.NotAfter.ToString('yyyy-MM-dd'))" -ForegroundColor Yellow
        $nmakeArgs += 'PRODUCTION=1'
    }
    else {
        # Must match the debug SIGN line of the Makefile.
        $pfx = Join-Path $PSScriptRoot 'bosa_self_signed_test_cert.pfx'
        if (-not (Test-Path $pfx)) {
            Stop-Build ("Self-signed test certificate not found: $pfx`n" +
                'Create it with: .\create_test_self_signed_cert.ps1')
        }
        try {
            $cert = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new($pfx, 'bosa')
        }
        catch {
            Stop-Build ("Cannot open $pfx with the password 'bosa'.`n" +
                'Regenerate it with: .\create_test_self_signed_cert.ps1 -Force')
        }
        Write-Host "Signing: self-signed test certificate (debug) - $($cert.Subject), expires $($cert.NotAfter.ToString('yyyy-MM-dd'))" -ForegroundColor Cyan
    }
}

# --- Build --------------------------------------------------------------------

if ($Target) { $nmakeArgs += $Target }
Write-Host "Start Build... nmake $($nmakeArgs -join ' ')"
& nmake @nmakeArgs
exit $LASTEXITCODE
