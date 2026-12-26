param(
    [Parameter(Mandatory)][string]$BuildDir,
    [Parameter(Mandatory)][string]$OutputDir
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$build = (Resolve-Path -LiteralPath $BuildDir).Path
$output = [IO.Directory]::CreateDirectory([IO.Path]::GetFullPath($OutputDir)).FullName
$version = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'VERSION')).Trim()
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw 'Expected major.minor.patch in VERSION' }
$dll = Get-Item -LiteralPath (Join-Path $build 'WorldPluginHub.dll')
$binary = [Text.Encoding]::Latin1.GetString([IO.File]::ReadAllBytes($dll.FullName))
$testMarker = [Text.Encoding]::Latin1.GetString([Text.Encoding]::Unicode.GetBytes('WPH_TEST_FAIL'))
if ($binary.Contains($testMarker)) { throw 'Refusing to package a fault simulation DLL' }
$info = $dll.VersionInfo
if ($info.FileVersion -ne $version -or $info.ProductVersion -ne $version -or
    "$($info.FileMajorPart).$($info.FileMinorPart).$($info.FileBuildPart).$($info.FilePrivatePart)" -ne "$version.0") {
    throw "Rebuild the v$version DLL before packaging"
}
foreach ($doc in 'README.md','README.en.md','CHANGELOG.md','使用说明.md','USER_GUIDE.en.md','sdk/接入指南.md','sdk/INTEGRATION.en.md',
        'sdk/网页接入.md','sdk/WEB_INTEGRATION.en.md','skills/world-plugin-hub/SKILL.md') {
    if (![IO.File]::ReadAllText((Join-Path $PSScriptRoot $doc)).Contains($version)) {
        throw "Check version in $doc before packaging"
    }
}
$playerName = "WorldPluginHub-v$version.zip"
$sdkName = "WorldPluginHub-SDK-v$version.zip"
$skillName = "WorldPluginHub-Codex-Skill-v$version.zip"

function Write-Package([string]$name, [System.Collections.IDictionary]$files) {
    $target = Join-Path $output $name
    $staging = "$target.$([Guid]::NewGuid().ToString('N')).tmp"
    try {
        $zip = [IO.Compression.ZipFile]::Open($staging,'Create')
        try {
            foreach ($entry in $files.GetEnumerator()) {
                [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,$entry.Value,$entry.Key,'Optimal')
            }
        } finally { $zip.Dispose() }
        $zip = [IO.Compression.ZipFile]::OpenRead($staging)
        try {
            if ($zip.Entries.Count -ne $files.Count) { throw 'Unexpected file count' }
            foreach ($entry in $zip.Entries) {
                $stream = $entry.Open()
                try { $actual = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
                finally { $stream.Dispose() }
                if ($actual -ne (Get-FileHash -LiteralPath $files[$entry.FullName]).Hash) {
                    throw "Package verification failed for $($entry.FullName)"
                }
            }
        } finally { $zip.Dispose() }
        Move-Item -LiteralPath $staging -Destination $target -Force
        Get-Item -LiteralPath $target | Select-Object FullName,Length
    } finally {
        if (Test-Path -LiteralPath $staging) { Remove-Item -LiteralPath $staging }
    }
}
foreach ($file in 'LICENSE.txt','NOTICE.txt') {
    $restored = (Get-FileHash -LiteralPath (Join-Path $build "sdk/$file")).Hash
    $bundled = (Get-FileHash -LiteralPath (Join-Path $PSScriptRoot "licenses/WebView2-$file")).Hash
    if ($restored -ne $bundled) { throw "WebView2 notice mismatch: $file" }
}
$player = [ordered]@{
    'nativePC/plugins/WorldPluginHub.dll' = $dll.FullName
    'nativePC/plugins/WorldPluginHub/使用说明.md' = Join-Path $PSScriptRoot '使用说明.md'
    'nativePC/plugins/WorldPluginHub/USER_GUIDE.en.md' = Join-Path $PSScriptRoot 'USER_GUIDE.en.md'
    'nativePC/plugins/WorldPluginHub/CHANGELOG.md' = Join-Path $PSScriptRoot 'CHANGELOG.md'
    'nativePC/plugins/WorldPluginHub/LICENSE.txt' = Join-Path $PSScriptRoot 'LICENSE'
    'nativePC/plugins/WorldPluginHub/LICENSE_STATUS.md' = Join-Path $PSScriptRoot 'LICENSE_STATUS.md'
    'nativePC/plugins/WorldPluginHub/THIRD_PARTY_NOTICES.md' = Join-Path $PSScriptRoot 'THIRD_PARTY_NOTICES.md'
    'nativePC/plugins/WorldPluginHub/licenses/WebView2-LICENSE.txt' = Join-Path $PSScriptRoot 'licenses/WebView2-LICENSE.txt'
    'nativePC/plugins/WorldPluginHub/licenses/WebView2-NOTICE.txt' = Join-Path $PSScriptRoot 'licenses/WebView2-NOTICE.txt'
}
$sdk = [ordered]@{
    'LICENSE.txt' = Join-Path $PSScriptRoot 'LICENSE'
    'WorldPluginHub.h' = Join-Path $PSScriptRoot 'sdk/WorldPluginHub.h'
    'WorldPluginHubControls.h' = Join-Path $PSScriptRoot 'sdk/WorldPluginHubControls.h'
    'controls.cpp' = Join-Path $PSScriptRoot 'sdk/controls.cpp'
    'example.cpp' = Join-Path $PSScriptRoot 'sdk/example.cpp'
    'WorldPluginHubLanguage.h' = Join-Path $PSScriptRoot 'sdk/WorldPluginHubLanguage.h'
    'WorldPluginHubWeb.h' = Join-Path $PSScriptRoot 'sdk/WorldPluginHubWeb.h'
    'web.cpp' = Join-Path $PSScriptRoot 'sdk/web.cpp'
    'web/index.html' = Join-Path $PSScriptRoot 'sdk/web/index.html'
    'web/app.js' = Join-Path $PSScriptRoot 'sdk/web/app.js'
    'web/style.css' = Join-Path $PSScriptRoot 'sdk/web/style.css'
    'web/bridge.js' = Join-Path $PSScriptRoot 'sdk/web/bridge.js'
    '网页接入.md' = Join-Path $PSScriptRoot 'sdk/网页接入.md'
    '接入指南.md' = Join-Path $PSScriptRoot 'sdk/接入指南.md'
    'INTEGRATION.en.md' = Join-Path $PSScriptRoot 'sdk/INTEGRATION.en.md'
    'WEB_INTEGRATION.en.md' = Join-Path $PSScriptRoot 'sdk/WEB_INTEGRATION.en.md'
}
$skill = [ordered]@{}
foreach ($path in 'LICENSE.txt','SKILL.md','agents/openai.yaml','assets/unload-guard.mjs','assets/window.cpp',
        'references/native.md','references/web.md','scripts/prepare-sdk.ps1','scripts/check_web.py') {
    $skill["world-plugin-hub/$path"] = Join-Path $PSScriptRoot "skills/world-plugin-hub/$path"
}
foreach ($path in $sdk.Keys) {
    if ($path.EndsWith('.md') -or $path -eq 'LICENSE.txt') { continue }
    $copy = Join-Path $PSScriptRoot "skills/world-plugin-hub/assets/sdk/$path"
    if ((Get-FileHash -LiteralPath $copy).Hash -ne (Get-FileHash -LiteralPath $sdk[$path]).Hash) {
        throw "Skill SDK is out of sync: $path"
    }
    $skill["world-plugin-hub/assets/sdk/$path"] = $copy
}
Write-Package $playerName $player
Write-Package $sdkName $sdk
Write-Package $skillName $skill
$hashes = foreach ($name in $playerName,$sdkName,$skillName) {
    $hash = (Get-FileHash -LiteralPath (Join-Path $output $name) -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $name"
}
[IO.File]::WriteAllLines((Join-Path $output "SHA256SUMS-v$version.txt"), [string[]]$hashes, [Text.Encoding]::ASCII)
