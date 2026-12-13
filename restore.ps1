param([Parameter(Mandatory)][string]$BuildDir)
$ErrorActionPreference = 'Stop'
$release = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'VERSION')).Trim()
if ($release -notmatch '^\d+\.\d+\.\d+$') { throw 'Expected major.minor.patch in VERSION' }
$values = $release.Replace('.',',')
$header = @"
#define WPH_RELEASE "$release"
#define WPH_RELEASE_W L"$release"
#define WPH_RELEASE_NUM $values,0
"@
[IO.File]::WriteAllText((Join-Path $BuildDir 'wph_version.h'), $header + [Environment]::NewLine, [Text.Encoding]::ASCII)
$version = '1.0.3124.44'
$hash = '31D61A59A5D5AE2EF5DCB9F175B626C1D64218217F879701EC73ED8FD74B65AE'
$file = Join-Path $BuildDir 'sdk.zip'
$dest = Join-Path $BuildDir 'sdk'
if (!(Test-Path -LiteralPath $file)) {
    [Net.WebClient]::new().DownloadFile("https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/$version/microsoft.web.webview2.$version.nupkg", $file)
}
$sha = [Security.Cryptography.SHA256]::Create()
$actual = [BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes($file))).Replace('-', '')
if ($actual -ne $hash) { throw 'WebView2 SDK package hash mismatch' }
[void][Reflection.Assembly]::LoadWithPartialName('System.IO.Compression.FileSystem')
$archive = [IO.Compression.ZipFile]::OpenRead($file)
try {
    foreach ($name in 'build/native/include/WebView2.h','build/native/x64/WebView2LoaderStatic.lib','LICENSE.txt','NOTICE.txt') {
        $target = [IO.Path]::Combine($dest, $name)
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
        [IO.Compression.ZipFileExtensions]::ExtractToFile($archive.GetEntry($name), $target, $true)
    }
} finally { $archive.Dispose() }
