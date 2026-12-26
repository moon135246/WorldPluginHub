# Copies only integration dependencies. Existing files must match byte for byte.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)]
    [ValidateSet('Controls','Child','Window','Web')]
    [string]$Mode,
    [Parameter(Mandatory=$true)]
    [string]$IncludeDir,
    [string]$WebDir,
    [switch]$WithUnloadGuard
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Resolve-WphDestination([string]$Directory) {
    if ($Directory -notmatch '^[A-Za-z]:[\\/]') {
        throw "Supply an absolute local project directory: $Directory"
    }
    $path = [IO.Path]::GetFullPath($Directory)
    if ($path.TrimEnd('\') -eq [IO.Path]::GetPathRoot($path).TrimEnd('\')) {
        throw "Refusing a drive root: $path"
    }
    $cursor = [IO.DirectoryInfo]::new($path)
    while ($null -ne $cursor) {
        if ([IO.File]::Exists($cursor.FullName)) {
            throw "A file blocks the destination: $($cursor.FullName)"
        }
        $cursor = $cursor.Parent
    }
    return $path
}

function New-WphCopyPlan([string]$Relative, [string]$Directory) {
    $source = [IO.Path]::Combine($assets, $Relative)
    $target = [IO.Path]::Combine($Directory, [IO.Path]::GetFileName($Relative))
    if (-not [IO.File]::Exists($source)) { throw "Missing skill asset: $source" }
    if ([IO.Directory]::Exists($target)) { throw "Directory blocks file: $target" }
    $exists = [IO.File]::Exists($target)
    if ($exists -and ((Get-FileHash -LiteralPath $source).Hash -ne (Get-FileHash -LiteralPath $target).Hash)) {
        throw "Existing file differs. Review and merge manually: $target"
    }
    [pscustomobject]@{ Source=$source; Target=$target; Exists=$exists }
}

$assets = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\assets'))
$include = Resolve-WphDestination $IncludeDir
if ($Mode -ne 'Web' -and ($WebDir -or $WithUnloadGuard)) {
    throw 'WebDir and WithUnloadGuard apply to Web only.'
}
if ($WithUnloadGuard -and -not $WebDir) { throw 'WithUnloadGuard requires WebDir.' }
$plan = @(
    New-WphCopyPlan 'sdk\WorldPluginHub.h' $include
    New-WphCopyPlan 'sdk\WorldPluginHubLanguage.h' $include
    if ($Mode -eq 'Controls') { New-WphCopyPlan 'sdk\WorldPluginHubControls.h' $include }
    if ($Mode -eq 'Web') {
        New-WphCopyPlan 'sdk\WorldPluginHubWeb.h' $include
        if ($WebDir) {
            $web = Resolve-WphDestination $WebDir
            if ($include.TrimEnd('\') -eq $web.TrimEnd('\')) { throw 'Keep web assets separate from headers.' }
            New-WphCopyPlan 'sdk\web\bridge.js' $web
            if ($WithUnloadGuard) { New-WphCopyPlan 'unload-guard.mjs' $web }
        }
    }
)
foreach ($item in $plan) {
    if ($item.Exists) {
        Write-Output "Unchanged $($item.Target)"
        continue
    }
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($item.Target))
    [IO.File]::Copy($item.Source, $item.Target, $false)
    Write-Output "Added $($item.Target)"
}
