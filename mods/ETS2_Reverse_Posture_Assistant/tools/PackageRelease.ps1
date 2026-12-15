param([string]$OutputRoot)
$ErrorActionPreference='Stop'
Set-StrictMode -Version 2
$root=Split-Path -Parent $PSScriptRoot
. "$PSScriptRoot\LicensePackaging.ps1"
$v=(Get-Content -LiteralPath "$root\LICENSE_PACKAGE.json" -Raw | ConvertFrom-Json).release_version
$stem="ETS2_Reverse_Posture_Assistant_v$v"
$profile=Get-Content -LiteralPath "$root\src\entity_runtime\build_profiles.hpp" -Raw
if (!$profile.Contains('"'+$v+'"') -or $profile -notmatch '"([A-F0-9]{64})"') {throw 'Game profile mismatch'}
$gameHash=$Matches[1]
$dll="$root\build\entity_runtime\ETS2ReverseEntityRuntime.dll"
$info=(Get-Item -LiteralPath $dll).VersionInfo
if ($info.ProductVersion -ne $v -or $info.FileVersion -ne $v -or $info.CompanyName -ne 'yyysheng') {throw 'DLL metadata mismatch'}
if (!(Get-Content -LiteralPath "$root\src\mod\manifest.sii" -Raw).Contains('compatible_versions[]: "'+$v+'"')) {throw 'Asset version mismatch'}
if (!$OutputRoot) {$OutputRoot=Join-Path $root ("build\releases\"+(Get-Date -Format 'yyyyMMdd_HHmmss_fff'))}
if (Test-Path -LiteralPath $OutputRoot) {throw "Use a new output directory: $OutputRoot"}
[IO.Directory]::CreateDirectory($OutputRoot) | Out-Null
& "$PSScriptRoot\PackageMod.ps1"
$scs="$root\build\release_v$v\$stem.scs"
function Write-Hashes([string]$Dir,[string]$Name,[switch]$ZipOnly) {
    $files=Get-ChildItem -LiteralPath $Dir -File -Recurse | Sort-Object FullName
    $rows=foreach ($file in $files) {
        if ($ZipOnly -and ($file.DirectoryName -ne $Dir -or $file.Extension -ne '.zip')) {continue}
        $rel=$file.FullName.Substring($Dir.Length+1).Replace('\','/')
        (Get-FileHash -LiteralPath $file.FullName).Hash.ToLowerInvariant()+'  '+$rel
    }
    $rows | Set-Content -LiteralPath "$Dir\$Name" -Encoding ascii
}
foreach ($variant in 'Full','Runtime_for_Workshop') {
    $stage="$OutputRoot\$variant"
    foreach ($folder in 'runtime','installer') {[IO.Directory]::CreateDirectory("$stage\$folder")|Out-Null}
    Copy-Item -LiteralPath $dll -Destination "$stage\runtime"
    Copy-Item -LiteralPath "$root\packaging\Setup.ps1" -Destination "$stage\installer"
    foreach ($name in 'Install-Update.cmd','Reinstall.cmd','Uninstall.cmd') { Copy-Item -LiteralPath "$root\packaging\$name" -Destination $stage }
    foreach ($name in 'README.md','SECURITY.md','UNINSTALL.md',"RELEASE_NOTES_v$v.md") {Copy-Item -LiteralPath "$root\$name" -Destination $stage}
    $assets=$null
    if ($variant -eq 'Full') {
        [IO.Directory]::CreateDirectory("$stage\mod")|Out-Null
        Copy-Item -LiteralPath $scs -Destination "$stage\mod\ETS2_Reverse_Posture_Assistant_$v.scs"
        $assets=(Get-FileHash -LiteralPath $scs).Hash
    }
    [ordered]@{version=$v;variant=$variant;game_sha256=$gameHash;dll_sha256=(Get-FileHash -LiteralPath $dll).Hash;scs_sha256=$assets;publisher=$info.CompanyName;signature='unsigned';status='release';license_mode='mixed-B1';scope='LICENSE_SCOPE.json'} | ConvertTo-Json | Set-Content -LiteralPath "$stage\package.json" -Encoding ascii
    Copy-LicenseFilesToDirectory $root $stage
    Write-Hashes $stage 'FILE_HASHES.txt'
    $archive="$OutputRoot\${stem}_$variant.zip"
    [IO.Compression.ZipFile]::CreateFromDirectory($stage,$archive)
    Assert-LicenseArchive $root $archive
}
$work="$OutputRoot\Workshop_Content"
$main="$work\162_content"
$desc="$work\universal_info"
[IO.Compression.ZipFile]::ExtractToDirectory($scs,$main)
[IO.Directory]::CreateDirectory($desc)|Out-Null
@"
SiiNunit
{
package_version_info : .universal {
 package_name: "universal_info"
 informational: true
}
package_version_info : .v162 {
 package_name: "162_content"
 compatible_versions[]: "$v"
}
}
"@ | Set-Content -LiteralPath "$work\versions.sii" -Encoding ascii
foreach ($part in $main,$desc) {
    @"
SiiNunit
{
mod_package : .package_name {
 package_version: "$v"
 author: "yyysheng"
 category[]: "interior"
 icon: "mod_icon.jpg"
 description_file: "description.txt"
}
}
"@ | Set-Content -LiteralPath "$part\manifest.sii" -Encoding ascii
    Copy-LicenseFilesToDirectory $root $part
}
Copy-Item -LiteralPath "$main\description.txt","$main\mod_icon.jpg" -Destination $desc
[IO.Compression.ZipFile]::CreateFromDirectory($work,"$OutputRoot\${stem}_Workshop_Content.zip")
Write-Hashes $OutputRoot 'SHA256SUMS.txt' -ZipOnly
Write-Output $OutputRoot
