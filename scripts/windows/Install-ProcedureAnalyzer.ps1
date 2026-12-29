#Requires -Version 5.1
# Optional analyzer for C++ procedure contracts. This script never replaces
# an existing version. Verification is local and requires no network access.
[CmdletBinding()]
param([switch] $VerifyOnly)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$pin = (Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot '..\..\native\core\cpp_plan_analyzer.inc')).Trim()
if ($pin -cnotmatch '^LGAED_ANALYZER\("(\d+\.\d+\.\d+)", (\d+), "([0-9a-f]{64})"\)$') {
    throw 'Invalid analyzer manifest.'
}
$version = $Matches[1]
$expectedSize = [int64]$Matches[2]
$expectedHash = $Matches[3]
$parent = 'C:\LGAED-Dep\Clang'
$destination = Join-Path $parent $version
$licenseHash = '3340babe8ac7bc6ae294d93aa01c310a250d43d5b760e5c12954882d4e5c83c7'
$packageHash = 's3NfjaK0BcdNHjRDuZKZb1Nw/h++UDUg+Z5cubLCIHeHMOWj4hTiWgvhbZolDFpV6ZAjSq6sGVrsYuW5wDEsNQ=='

function Assert-ProcedureAnalyzerFiles([string] $Directory) {
    $dll = Join-Path $Directory 'libclang.dll'
    $license = Join-Path $Directory 'LICENSE.TXT'
    if (!(Test-Path -LiteralPath $dll -PathType Leaf) -or
        !(Test-Path -LiteralPath $license -PathType Leaf) -or
        (Get-Item -LiteralPath $dll).Length -ne $expectedSize -or
        (Get-FileHash -Algorithm SHA256 -LiteralPath $dll).Hash -ne $expectedHash -or
        (Get-FileHash -Algorithm SHA256 -LiteralPath $license).Hash -ne $licenseHash) {
        throw "Missing or incompatible analyzer in $Directory. Check the installation before continuing."
    }
}

if ($VerifyOnly -or (Test-Path -LiteralPath $destination)) {
    Assert-ProcedureAnalyzerFiles $destination
    Write-Output "Verified libclang $version and LICENSE.TXT in $destination"
    return
}

if (![Environment]::Is64BitOperatingSystem) { throw 'Requires 64-bit Windows.' }
$package = 'libclang.runtime.win-x64'
$url = "https://api.nuget.org/v3-flatcontainer/$package/$version/$package.$version.nupkg"
$client = [Net.WebClient]::new()
$hasher = [Security.Cryptography.SHA512]::Create()
try {
    $bytes = $client.DownloadData($url)
    if ([Convert]::ToBase64String($hasher.ComputeHash($bytes)) -cne $packageHash) {
        throw 'Unexpected NuGet package digest. No files were installed.'
    }
} finally {
    $client.Dispose()
    $hasher.Dispose()
}

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$files = @{
    'runtimes/win-x64/native/libclang.dll' = 'libclang.dll'
    'LICENSE.TXT' = 'LICENSE.TXT'
}
$staging = Join-Path $parent ('.install-' + [Guid]::NewGuid().ToString('N'))
$null = [IO.Directory]::CreateDirectory($parent)
$null = New-Item -Path $staging -ItemType Directory
$stream = [IO.MemoryStream]::new($bytes, $false)
try {
    $zip = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Read)
    try {
        foreach ($entry in $files.Keys) {
            $item = $zip.GetEntry($entry)
            if ($null -eq $item) { throw "Missing package entry $entry" }
            [IO.Compression.ZipFileExtensions]::ExtractToFile($item, (Join-Path $staging $files[$entry]))
        }
    } finally {
        $zip.Dispose()
    }
    Assert-ProcedureAnalyzerFiles $staging
    # Same volume, no merge and no overwriting a concurrent installation.
    $root = [IO.Path]::GetFullPath($parent)
    if ([IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($staging)) -ne $root -or
        [IO.Path]::GetDirectoryName([IO.Path]::GetFullPath($destination)) -ne $root) {
        throw 'Unexpected installation path.'
    }
    [IO.Directory]::Move($staging, $destination)
} finally {
    $stream.Dispose()
    if (Test-Path -LiteralPath $staging) {
        foreach ($name in $files.Values) {
            $file = Join-Path $staging $name
            if (Test-Path -LiteralPath $file -PathType Leaf) { Remove-Item -LiteralPath $file }
        }
        [IO.Directory]::Delete($staging, $false)
    }
}
Write-Output "Installed libclang $version and LICENSE.TXT in $destination"
