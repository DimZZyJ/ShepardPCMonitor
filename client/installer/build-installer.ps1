<#
.SYNOPSIS
    Builds the ShepardPCMonitor client installer (MSI, WiX v6).

.DESCRIPTION
    Publishes a self-contained win-x64 build of the WPF client and packages it
    into an MSI installer. Requires .NET SDK 9+ (the project targets net9.0-windows);
    the produced installer does NOT require .NET on the target machine.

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
    [string]$Version = "1.0.0"
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path
$project = Join-Path $repoRoot "client/ShepardPCMonitor.Client/ShepardPCMonitor.Client.csproj"
$wxs = Join-Path $PSScriptRoot "ShepardPCMonitor.Client.wxs"
$publishDir = Join-Path $repoRoot "client/ShepardPCMonitor.Client/bin/$Configuration/net9.0-windows/$Runtime/publish"
$outDir = Join-Path $repoRoot "artifacts/installer"
$outMsi = Join-Path $outDir "ShepardPCMonitor.Client-$Version-$Runtime.msi"

if (-not (Test-Path $project)) { throw "Project not found: $project" }
if (-not (Test-Path $wxs)) { throw "Installer source not found: $wxs" }
if ($Version -notmatch '^\d+\.\d+\.\d+(\.\d+)?$') { throw "Version must be numeric (e.g. 1.2.3): $Version" }

Write-Host "==> Restoring local dotnet tools (WiX)..." -ForegroundColor Cyan
dotnet tool restore --tool-manifest (Join-Path $repoRoot ".config/dotnet-tools.json")
if ($LASTEXITCODE -ne 0) { throw "dotnet tool restore failed" }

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

Write-Host ""
Write-Host "Installer ready: $outMsi" -ForegroundColor Green
Write-Host "Install (per-user, no admin): double-click the MSI or run:" -ForegroundColor DarkGray
Write-Host "  msiexec /i `"$outMsi`"" -ForegroundColor DarkGray
