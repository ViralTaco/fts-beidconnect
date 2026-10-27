<#
.SYNOPSIS
    Deletes the build output of make.ps1: the .msi and .wixpdb files in this folder.

.DESCRIPTION
    Removes every *.msi (prod and NOT_FOR_PROD_ builds) and *.wixpdb file next to this
    script. Subfolders are not touched.

.EXAMPLE
    .\cleanup_make.ps1
    .\cleanup_make.ps1 -WhatIf
#>
[CmdletBinding(SupportsShouldProcess = $true)]
param()

$ErrorActionPreference = 'Stop'

$files = @(Get-ChildItem -Path $PSScriptRoot -File | Where-Object { $_.Extension -in '.msi', '.wixpdb' })
if ($files.Count -eq 0) {
    Write-Host 'Nothing to delete.'
    return
}

foreach ($file in $files) {
    if ($PSCmdlet.ShouldProcess($file.Name, 'Delete')) {
        Remove-Item -LiteralPath $file.FullName
        Write-Host "Deleted: $($file.Name)"
    }
}
