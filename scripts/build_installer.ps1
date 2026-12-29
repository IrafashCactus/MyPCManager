$ErrorActionPreference = "Stop"

$repoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$releaseExe = Join-Path $repoRoot "build\PCManager.exe"
$issFile = Join-Path $repoRoot "packaging\windows\installer.iss"
$distDir = Join-Path $repoRoot "dist"
$installerName = "ShineCactus-PCManager-Setup-1.0.0-beta.1.exe"
$installerPath = Join-Path $distDir $installerName

if (-not (Test-Path $releaseExe)) {
    throw "Release executable is missing: $releaseExe"
}

$releaseInfo = Get-Item $releaseExe
if ($releaseInfo.Length -le 0) {
    throw "Release executable is empty"
}

if (-not (Test-Path $issFile)) {
    throw "Inno Setup script is missing: $issFile"
}

$isccCandidates = @(
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe"
)
$iscc = $isccCandidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
if (-not $iscc) {
    throw "Inno Setup 6 ISCC.exe was not found"
}

New-Item -ItemType Directory -Force -Path $distDir | Out-Null
Remove-Item -Force -ErrorAction SilentlyContinue (Join-Path $distDir "$installerName.sha256")

& $iscc "/O$distDir" "/F$([IO.Path]::GetFileNameWithoutExtension($installerName))" $issFile
if ($LASTEXITCODE -ne 0) {
    throw "Inno Setup compilation failed with exit code $LASTEXITCODE"
}

if (-not (Test-Path $installerPath)) {
    throw "Installer was not produced: $installerPath"
}

$installerInfo = Get-Item $installerPath
if ($installerInfo.Length -le 0) {
    throw "Installer is empty"
}

$hash = (Get-FileHash -Algorithm SHA256 $installerPath).Hash.ToLowerInvariant()
$checksumPath = "$installerPath.sha256"
$hash | Set-Content -Encoding ascii -NoNewline $checksumPath

Write-Host "Installer: $installerPath"
Write-Host "Size: $($installerInfo.Length) bytes"
Write-Host "SHA-256: $hash"
