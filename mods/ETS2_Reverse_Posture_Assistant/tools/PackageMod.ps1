$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'LicensePackaging.ps1')
$licenseProjectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..')).TrimEnd('\','/')
$null = Get-LicensePackageFiles -ProjectRoot $licenseProjectRoot

Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = Split-Path -Parent $PSScriptRoot
$version = 'v' + (Get-Content -LiteralPath "$root/LICENSE_PACKAGE.json" -Raw | ConvertFrom-Json).release_version
$mod = Join-Path $root 'src/mod'
$expected = @('manifest.sii','mod_icon.jpg','description.txt','automat/7f/7fca5e15a5fe7bac.mat','automat/f5/f57370b76733c5aa.mat')
foreach ($name in 'guide_color.dds','guide_color.tobj','guide_blue.dds','guide_blue.tobj','sweep_edge.pmd','sweep_edge.pmg','sweep_edge_blue.pmd','sweep_edge_blue.pmg') {
    $expected += "model/reverse_assist/$name"
}
$actual = @(Get-ChildItem -LiteralPath $mod -Recurse -Force -File | ForEach-Object { $_.FullName.Substring($mod.Length + 1).Replace('\','/') })
$diff = Compare-Object -ReferenceObject $expected -DifferenceObject $actual -CaseSensitive
if ($diff) { throw "Unexpected/missing game assets: $($diff.InputObject -join ', ')" }

if (Get-ChildItem -LiteralPath (Join-Path $mod 'model') -Recurse -File |
    Where-Object { $_.FullName -match '[\\/]symbol[\\/]' }) {
    throw 'Base-game symbol overrides are forbidden in the release package.'
}
$release = Join-Path $root "build/release_$version"
New-Item -ItemType Directory -Path $release -Force | Out-Null
$archive = Join-Path $release "ETS2_Reverse_Posture_Assistant_$version.scs"
if (Test-Path -LiteralPath $archive) { Remove-Item -LiteralPath $archive }
# Create archive names with forward slashes for the game resource filesystem.
$zip = [IO.Compression.ZipFile]::Open($archive, 'Create')
try {
    Get-ChildItem -LiteralPath $mod -Recurse -File | ForEach-Object {
        $name = $_.FullName.Substring($mod.Length + 1).Replace('\', '/')
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $zip, $_.FullName, $name, 'Optimal') | Out-Null
    }
} finally { $zip.Dispose() }
Add-LicenseFilesToArchive -ProjectRoot $licenseProjectRoot -Archive $archive
$zip = [IO.Compression.ZipFile]::OpenRead($archive)
try {
    foreach ($required in @('manifest.sii', 'model/reverse_assist/sweep_edge.pmg', 'model/reverse_assist/sweep_edge_blue.pmg',
            'model/reverse_assist/sweep_edge.pmd', 'model/reverse_assist/sweep_edge_blue.pmd')) {
        if (-not $zip.GetEntry($required)) { throw "Missing resource: $required" }
    }
    if ($zip.Entries.FullName -match '^model/symbol/') { throw 'Native symbol override found' }
    Write-Output "Package verified: $($zip.Entries.Count) entries; native symbols supplied by base game."
} finally { $zip.Dispose() }
Write-Output $archive
