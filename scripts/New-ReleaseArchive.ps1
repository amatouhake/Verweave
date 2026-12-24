# Builds the release assets of one side from its built package folder: the file people install and, beside it,
# the symbols. The client's is a .mcmod for LeviLauncher (a ZIP with manifest.json at its root, lip.toml(5)). The
# server's is a plain ZIP holding a Verweave folder, to extract into the server's mods folder.
# CI runs it on every build, so a version or layout mistake shows before the tag.
param(
    [Parameter(Mandatory)][ValidateSet('client', 'server')][string]$Side,
    [string]$OutputDirectory = (Join-Path $PSScriptRoot '../bin/release')
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
. (Join-Path $PSScriptRoot 'PdbIdentity.ps1')
$root = Split-Path $PSScriptRoot -Parent
$packagePath = if ($Side -eq 'client') { 'bin/Verweave' } else { 'server/bin/Verweave' }
$package = (Resolve-Path -LiteralPath (Join-Path $root $packagePath)).Path

function Get-Version([string]$File, [string]$Pattern) {
    $match = [regex]::Match((Get-Content -LiteralPath (Join-Path $root $File) -Raw), $Pattern)
    if (-not $match.Success) { throw "No version found in $File." }
    $match.Groups[1].Value
}

# The mod index reads lip.toml at the tag, so every place that names the version must agree.
$version = Get-Version 'xmake.lua' 'local\s+verweaveVersion\s*=\s*"([^"]+)"'
$others = [ordered]@{
    'server/xmake.lua' = Get-Version 'server/xmake.lua' 'local\s+verweaveVersion\s*=\s*"([^"]+)"'
    'lip.toml' = Get-Version 'lip.toml' '(?m)^version = "([^"]+)"'
    'the built manifest.json' = (Get-Content -LiteralPath (Join-Path $package 'manifest.json') -Raw | ConvertFrom-Json).version
}
foreach ($place in $others.Keys) {
    if ($others[$place] -ne $version) { throw "The version in $place is $($others[$place]), but xmake.lua has $version." }
}
if ($env:GITHUB_REF_TYPE -eq 'tag' -and $env:GITHUB_REF_NAME -ne "v$version") {
    throw "Tag $env:GITHUB_REF_NAME does not match version v$version."
}
if (-not (Test-Path -LiteralPath (Join-Path $root "docs/releases/v$version.md"))) {
    throw "docs/releases/v$version.md is missing; it becomes the text of the release."
}

function New-Zip([string]$Path, [System.Collections.IDictionary]$Files) {
    if (Test-Path -LiteralPath $Path) { Remove-Item -LiteralPath $Path }
    $archive = [IO.Compression.ZipFile]::Open($Path, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($name in $Files.Keys) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $archive, $Files[$name], $name, [IO.Compression.CompressionLevel]::Optimal)
        }
    } finally { $archive.Dispose() }
}

$files = [ordered]@{}
foreach ($file in Get-ChildItem -LiteralPath $package -File -Recurse | Sort-Object FullName) {
    $relative = [IO.Path]::GetRelativePath($package, $file.FullName).Replace('\', '/')
    if ($relative -match '^(config|logs)/') { throw "Settings and logs must not be released: $relative" }
    if ($file.Extension -ine '.pdb') { $files[$relative] = $file.FullName }
}
foreach ($required in 'Verweave.dll', 'manifest.json', 'COPYING', 'COPYING.LESSER', 'THIRD_PARTY_NOTICES.md',
    'licenses/endweave-APACHE-2.0.txt') {
    if (-not $files.Contains($required)) { throw "The package has no $required." }
}
$pdb = Join-Path $package 'Verweave.pdb'
Assert-PdbMatchesDll ([IO.File]::ReadAllBytes((Join-Path $package 'Verweave.dll'))) $pdb "$Side symbols"

New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$output = (Resolve-Path -LiteralPath $OutputDirectory).Path
$name = "Verweave-$version-$Side-windows-x64"
$install = "$name.mcmod"
if ($Side -eq 'server') {
    $install = "$name.zip"
    $inFolder = [ordered]@{}
    foreach ($file in $files.Keys) { $inFolder["Verweave/$file"] = $files[$file] }
    $files = $inFolder
}
New-Zip (Join-Path $output $install) $files
New-Zip (Join-Path $output "$name.pdb.zip") ([ordered]@{ 'Verweave.pdb' = $pdb })
"${install}: $($files.Count) files"
