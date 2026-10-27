<#
.SYNOPSIS
    Generates the self-signed code-signing certificate used for debug builds.

.DESCRIPTION
    Creates bosa_self_signed_test_cert.pfx (password "bosa") next to this script.
    The Makefile uses exactly this file and password when PRODUCTION is not set.
    No administrator rights needed: the certificate is created in the current
    user's store, exported, then removed from the store.

    Windows does not trust this certificate: signed files still show an
    "unknown publisher" warning. It is only meant for local testing.

.PARAMETER Force
    Overwrite an existing .pfx.

.EXAMPLE
    .\create_test_self_signed_cert.ps1
    .\create_test_self_signed_cert.ps1 -Force
#>
[CmdletBinding()]
param(
    [switch]$Force
)

$ErrorActionPreference = 'Stop'

# Must match the debug SIGN line in the Makefile.
$pfxPath  = Join-Path $PSScriptRoot 'bosa_self_signed_test_cert.pfx'
$password = 'bosa'

if ((Test-Path $pfxPath) -and -not $Force) {
    Write-Host "Already exists: $pfxPath (use -Force to regenerate)"
    return
}

$cert = New-SelfSignedCertificate -Type CodeSigningCert `
    -Subject 'CN=BoSa Test Self Signed Code Signing' `
    -FriendlyName 'BoSa Test Self Signed Code Signing' `
    -CertStoreLocation Cert:\CurrentUser\My `
    -NotAfter (Get-Date).AddYears(5)
try {
    $securePwd = ConvertTo-SecureString -String $password -Force -AsPlainText
    Export-PfxCertificate -Cert $cert -FilePath $pfxPath -Password $securePwd | Out-Null
}
finally {
    Remove-Item -Path "Cert:\CurrentUser\My\$($cert.Thumbprint)"
}

Write-Host "Created: $pfxPath (thumbprint $($cert.Thumbprint))"
