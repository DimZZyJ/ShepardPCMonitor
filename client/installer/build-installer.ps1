<#
.SYNOPSIS
    Builds the ShepardPCMonitor Setup bundle and client-only MSI (WiX v6).

.DESCRIPTION
    Publishes a self-contained win-x64 build of the WPF client and packages it
    into an MSI and an offline Setup bundle with the official PawnIO driver.
    Requires .NET SDK 9+; .NET is not required on the target machine.

.PARAMETER PawnIOInstaller
    Optional path to the official PawnIO 2.2.0 installer (hash/signature checked).
    Otherwise downloads the pinned release into artifacts/installer/dependencies.

.PARAMETER Configuration
    Build configuration (default: Release).

.PARAMETER Runtime
    Target RID (default: win-x64).

.PARAMETER Version
    Installer/product version in Major.Minor.Build form (default: 1.0.0).

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File client/installer/build-installer.ps1
    powershell -ExecutionPolicy Bypass -File client/installer/build-installer.ps1 -Version 1.2.3
#>
[CmdletBinding()]
param(
    [string]$Configuration = "Release",
    [string]$Runtime = "win-x64",
    [string]$Version = "1.0.0",
    [string]$PawnIOInstaller = ""
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path
$project = Join-Path $repoRoot "client/ShepardPCMonitor.Client/ShepardPCMonitor.Client.csproj"
$wxs = Join-Path $PSScriptRoot "ShepardPCMonitor.Client.wxs"
$publishDir = Join-Path $repoRoot "client/ShepardPCMonitor.Client/bin/$Configuration/net9.0-windows/$Runtime/publish"
$outDir = Join-Path $repoRoot "artifacts/installer"
$outMsi = Join-Path $outDir "ShepardPCMonitor.Client-$Version-$Runtime.msi"
$outSetup = Join-Path $outDir "ShepardPCMonitor.Client-$Version-$Runtime-Setup.exe"
$bundleWxs = Join-Path $PSScriptRoot "ShepardPCMonitor.Bundle.wxs"
$pawnIOVersion = "2.2.0"
$pawnIOHash = "1F519A22E47187F70A1379A48CA604981C4FCF694F4E65B734AAA74A9FBA3032"
$wixVersion = "6.0.1"

if (-not (Test-Path $project)) { throw "Project not found: $project" }
if (-not (Test-Path $wxs)) { throw "Installer source not found: $wxs" }
if ($Version -notmatch '^\d+\.\d+\.\d+(\.\d+)?$') { throw "Version must be numeric (e.g. 1.2.3): $Version" }

if ($Runtime -ne "win-x64") { throw "The bundled installer currently supports win-x64 only." }
if (-not (Test-Path $bundleWxs)) { throw "Bundle source not found: $bundleWxs" }

New-Item -ItemType Directory -Force -Path $outDir | Out-Null
if ([string]::IsNullOrWhiteSpace($PawnIOInstaller)) {
    $cacheDir = Join-Path $outDir "dependencies"
    New-Item -ItemType Directory -Force -Path $cacheDir | Out-Null
    $PawnIOInstaller = Join-Path $cacheDir "PawnIO-$pawnIOVersion-setup.exe"
    if (-not (Test-Path $PawnIOInstaller)) {
        $download = "$PawnIOInstaller.download"
        try {
            Write-Host "==> Downloading official PawnIO $pawnIOVersion..." -ForegroundColor Cyan
            Invoke-WebRequest -UseBasicParsing `
                -Uri "https://github.com/namazso/PawnIO.Setup/releases/download/$pawnIOVersion/PawnIO_setup.exe" `
                -OutFile $download
            if ((Get-FileHash $download -Algorithm SHA256).Hash -ne $pawnIOHash) {
                throw "PawnIO download SHA-256 mismatch."
            }
            Move-Item $download $PawnIOInstaller -Force
        }
        finally {
            if (Test-Path $download) { Remove-Item $download -Force }
        }
    }
}
$PawnIOInstaller = (Resolve-Path $PawnIOInstaller).Path
if ((Get-FileHash $PawnIOInstaller -Algorithm SHA256).Hash -ne $pawnIOHash) {
    throw "PawnIO SHA-256 mismatch. Expected the official unmodified $pawnIOVersion installer."
}
$signature = Get-AuthenticodeSignature $PawnIOInstaller
if ($signature.Status -ne "Valid" -or $null -eq $signature.SignerCertificate -or
    $signature.SignerCertificate.Subject -notmatch 'CN=namazso\.eu(?:,|$)') {
    throw "PawnIO must have a valid official namazso.eu Authenticode signature."
}

Write-Host "==> Restoring local dotnet tools (WiX)..." -ForegroundColor Cyan
dotnet tool restore --tool-manifest (Join-Path $repoRoot ".config/dotnet-tools.json")
if ($LASTEXITCODE -ne 0) { throw "dotnet tool restore failed" }

Write-Host "==> Restoring WiX bundle extensions..." -ForegroundColor Cyan
foreach ($extension in @("WixToolset.BootstrapperApplications.wixext", "WixToolset.Util.wixext")) {
    dotnet tool run wix -- extension add "$extension/$wixVersion"
    if ($LASTEXITCODE -ne 0) { throw "Failed to restore $extension" }
}

Write-Host "==> Publishing client ($Configuration, $Runtime, self-contained)..." -ForegroundColor Cyan
if (Test-Path $publishDir) { Remove-Item -Recurse -Force $publishDir }
dotnet publish $project `
    -c $Configuration `
    -r $Runtime `
    --self-contained true `
    -p:PublishSingleFile=false `
    -p:DebugType=None `
    -p:DebugSymbols=false `
    -p:Version=$Version
if ($LASTEXITCODE -ne 0) { throw "dotnet publish failed" }

$exe = Join-Path $publishDir "ShepardPCMonitor.Client.exe"
if (-not (Test-Path $exe)) { throw "Published exe not found: $exe" }

New-Item -ItemType Directory -Force -Path $outDir | Out-Null
if (Test-Path $outMsi) { Remove-Item -Force $outMsi }

Write-Host "==> Building MSI -> $outMsi" -ForegroundColor Cyan
dotnet tool run wix -- build $wxs `
    -d PublishDir=$publishDir `
    -d ProductVersion=$Version `
    -o $outMsi
if ($LASTEXITCODE -ne 0) { throw "WiX build failed" }

Write-Host "==> Building Setup bundle -> $outSetup" -ForegroundColor Cyan
dotnet tool run wix -- build $bundleWxs `
    -arch x64 `
    -ext WixToolset.BootstrapperApplications.wixext `
    -ext WixToolset.Util.wixext `
    -d ProductVersion=$Version `
    -d ClientMsi=$outMsi `
    -d PawnIOInstaller=$PawnIOInstaller `
    -o $outSetup
if ($LASTEXITCODE -ne 0) { throw "WiX bundle build failed" }

Write-Host ""
Write-Host "Installer ready: $outSetup" -ForegroundColor Green
Write-Host "Client-only MSI: $outMsi" -ForegroundColor DarkGray
Write-Host "Setup installs PawnIO only when absent (UAC required for the driver)." -ForegroundColor DarkGray
