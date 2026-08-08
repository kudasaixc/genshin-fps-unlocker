param(
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $projectRoot "build-release"
$distDir = Join-Path $projectRoot "dist"

$cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue
if (-not $cmake) {
    $bundled = Get-ChildItem "C:\Program Files\Microsoft Visual Studio" -Recurse -Filter cmake.exe -ErrorAction SilentlyContinue |
        Where-Object FullName -Like "*CommonExtensions*Microsoft*CMake*" |
        Select-Object -First 1
    if (-not $bundled) { throw "CMake est introuvable." }
    $cmakePath = $bundled.FullName
} else {
    $cmakePath = $cmake.Source
}

& $cmakePath -S $projectRoot -B $buildDir -A x64
& $cmakePath --build $buildDir --config $Configuration --target GenshinFpsTray

New-Item -ItemType Directory -Force -Path $distDir | Out-Null
$exe = Join-Path $buildDir "$Configuration\GenshinFpsTray.exe"
$version = (Select-String -LiteralPath (Join-Path $projectRoot "CMakeLists.txt") -Pattern 'project\(GenshinFpsTray VERSION ([0-9.]+)').Matches.Groups[1].Value
if (-not $version) { throw "Impossible de lire la version depuis CMakeLists.txt." }
$target = Join-Path $distDir "GenshinFpsTray-$version-x64.exe"
Copy-Item -LiteralPath $exe -Destination $target -Force
$hash = Get-FileHash -Algorithm SHA256 -LiteralPath $target
"$($hash.Hash.ToLowerInvariant())  $([IO.Path]::GetFileName($target))" | Set-Content -Encoding ascii (Join-Path $distDir "SHA256SUMS.txt")

Write-Host "Release créée : $target"
Write-Host "SHA-256 : $($hash.Hash)"
