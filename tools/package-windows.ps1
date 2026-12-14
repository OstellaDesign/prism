[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$BuildDirectory,
    [Parameter(Mandatory)][string]$Repository,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [Parameter(Mandatory)][string]$QtDirectory
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Assert-Amd64([string]$File) {
    $stream = [IO.File]::OpenRead($File)
    $reader = [IO.BinaryReader]::new($stream)
    try {
        if ($reader.ReadUInt16() -ne 0x5A4D) { throw "Expected a PE binary at $File" }
        $stream.Position = 0x3C
        $stream.Position = $reader.ReadUInt32()
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) {
            throw "Expected a Windows x64 binary at $File"
        }
    } finally {
        $reader.Dispose()
    }
}

function Get-Sha256([string]$File) {
    (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Copy-Notices([string]$From, [string]$To) {
    if (!(Test-Path -LiteralPath $From -PathType Container)) {
        throw "Required notice set is missing at $From"
    }
    foreach ($notice in Get-ChildItem -LiteralPath $From -Recurse -File -Filter '*.txt') {
        $relative = [IO.Path]::GetRelativePath($From, $notice.FullName)
        $target = Join-Path $To $relative
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
        Copy-Item -LiteralPath $notice.FullName -Destination $target
    }
}

$build = (Get-Item -LiteralPath $BuildDirectory).FullName
$repo = (Get-Item -LiteralPath $Repository).FullName
$qt = (Get-Item -LiteralPath $QtDirectory).FullName
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
if (Test-Path -LiteralPath $output) {
    throw 'Choose a new output directory.'
}
if ($output -match '[^\x00-\x7F]') { throw 'Choose an ASCII output path for windeployqt.' }

$appBinary = Join-Path $build 'prism.exe'
$qtBin = Join-Path $qt 'bin'
$deployQt = Join-Path $qtBin 'windeployqt.exe'
$qtPaths = Join-Path $qtBin 'qtpaths.exe'
if (!(Test-Path -LiteralPath $deployQt -PathType Leaf) -or !(Test-Path -LiteralPath $qtPaths -PathType Leaf)) {
    throw 'The selected Qt SDK must include windeployqt.exe and qtpaths.exe.'
}
Assert-Amd64 $appBinary
$appHash = Get-Sha256 $appBinary
$version = & $deployQt --version
if ($LASTEXITCODE -ne 0 -or $version -notmatch '\b6\.12\.1\b') {
    throw 'This package uses the Qt 6.12.1 notice and source set. Select a matching Qt SDK.'
}

$plugins = [ordered]@{
    'platforms/qwindows.dll' = Join-Path $qt 'plugins/platforms/qwindows.dll'
    'styles/qmodernwindowsstyle.dll' = Join-Path $qt 'plugins/styles/qmodernwindowsstyle.dll'
    'imageformats/qjpeg.dll' = Join-Path $qt 'plugins/imageformats/qjpeg.dll'
}
$formats = @('PNG', 'JPEG', 'BMP')
foreach ($imageFormat in @(@{ Name = 'WebP'; Binary = 'qwebp.dll' }, @{ Name = 'TIFF'; Binary = 'qtiff.dll' })) {
    $plugin = Join-Path $qt ('plugins/imageformats/' + $imageFormat.Binary)
    if (!(Test-Path -LiteralPath $plugin -PathType Leaf)) {
        throw "Install the matching Qt Image Formats add-on for $($imageFormat.Binary)."
    }
    $plugins['imageformats/' + $imageFormat.Binary] = (Get-Item -LiteralPath $plugin).FullName
    $formats += $imageFormat.Name
}
foreach ($plugin in $plugins.Values) { Assert-Amd64 $plugin }

$stage = Join-Path $output 'PRISM'
[void][IO.Directory]::CreateDirectory($stage)
$marker = Join-Path $output 'incomplete.txt'
[IO.File]::WriteAllText($marker, 'Private portable package assembly in progress.')
$stagedExe = Join-Path $stage 'prism.exe'
Copy-Item -LiteralPath $appBinary -Destination $stagedExe

$deploymentLog = Join-Path $output 'windeployqt.log'
$priorPath = $env:PATH
try {
    $env:PATH = "$qtBin;$priorPath"
    & $deployQt --qtpaths $qtPaths --release --no-plugins --no-translations `
        --no-compiler-runtime --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler `
        --no-ffmpeg --no-quick-import --no-network --dir $stage $stagedExe 2>&1 |
        Set-Content -LiteralPath $deploymentLog -Encoding utf8
    if ($LASTEXITCODE -ne 0) { throw "Qt deployment failed. See $deploymentLog" }
} finally {
    $env:PATH = $priorPath
}
if ((Get-Sha256 $stagedExe) -ne $appHash) { throw 'The staged app differs from the build.' }

$allowedQtDlls = @('Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll', 'Qt6Svg.dll', 'Qt6SvgWidgets.dll')
foreach ($file in Get-ChildItem -LiteralPath $stage -Recurse -File) {
    if ($file.FullName -ne $stagedExe -and
        ($file.DirectoryName -ne $stage -or $file.Name -notin $allowedQtDlls)) {
        throw "Unexpected file in Qt deployment inventory: $($file.Name)"
    }
}
foreach ($required in @('Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll')) {
    Assert-Amd64 (Join-Path $stage $required)
}
foreach ($entry in $plugins.GetEnumerator()) {
    $target = Join-Path $stage $entry.Key
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
    Copy-Item -LiteralPath $entry.Value -Destination $target
    if ((Get-Sha256 $target) -ne (Get-Sha256 $entry.Value)) {
        throw "Packaged plugin differs from its input: $($entry.Key)"
    }
}
[IO.File]::WriteAllText((Join-Path $stage 'qt.conf'), "[Paths]`nPrefix=.`nPlugins=.`n")

$notices = Join-Path $stage 'notices'
$thirdParty = Join-Path $repo 'third_party'
[void][IO.Directory]::CreateDirectory($notices)
Copy-Item -LiteralPath (Join-Path $repo 'license.txt') -Destination (Join-Path $stage 'license.txt')
Copy-Item -LiteralPath (Join-Path $thirdParty 'fonts/inter_ofl.txt') -Destination (Join-Path $notices 'inter_ofl.txt')
Copy-Notices (Join-Path $thirdParty 'qt/licenses') (Join-Path $notices 'qt/licenses')
Copy-Notices (Join-Path $thirdParty 'qt/attributions/qtbase') (Join-Path $notices 'qt/qtbase')
if (Test-Path -LiteralPath (Join-Path $stage 'Qt6Svg.dll') -PathType Leaf) {
    Copy-Notices (Join-Path $thirdParty 'qt/attributions/qtsvg') (Join-Path $notices 'qt/qtsvg')
}
Copy-Notices (Join-Path $thirdParty 'qt/attributions/qtimageformats') (Join-Path $notices 'qt/qtimageformats')
$stbNotices = foreach ($header in @('stb_image.h', 'stb_image_write.h', 'stb_truetype.h')) {
    $headerText = [IO.File]::ReadAllText((Join-Path $thirdParty "stb/$header"))
    $license = [regex]::Match($headerText, '(?s)This software is available under 2 licenses.*?(?=\*/\s*$)')
    if (!$license.Success) { throw "Could not locate the original dual-license text in $header." }
    $header, $license.Value.Trim()
}
Set-Content -LiteralPath (Join-Path $notices 'stb.txt') -Encoding utf8 -Value $stbNotices

$formatList = $formats -join ', '
$readme = @"
PRISM 0.1.0 preview for Windows x64

Extract the entire ZIP to a folder you can write to, then open prism.exe.
Keep the DLLs and plugin folders beside the executable. The Qt runtime
is included. Windows needs the Microsoft Visual C++ v14 x64 runtime,
which is often already installed. Get it directly from Microsoft if
Windows reports a missing runtime DLL.

https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist

Open an image, adjust the number of colors, and choose Export palette.
Select a folder for the PNG swatch sheet, Adobe ASE swatches, and JSON.

This package includes support for $formatList input images.
PRISM stores its settings under data beside the app.

See license.txt and notices for license and attribution materials.
"@
[IO.File]::WriteAllText((Join-Path $stage 'readme.txt'), $readme)

$sourceInfo = @"
PRISM licensing and upstream sources

See license.txt for the first-party project license and the notice
subdirectories for Qt, Inter, and stb licensing materials. Upstream
components retain their own terms.

PRISM source and Qt 6.12.1 source bundle

https://github.com/OstellaDesign/prism/releases/tag/v0.1.0

The release includes versioned PRISM source and the Qt base, Qt SVG,
and Qt Image Formats publisher sources. The Qt source bundle records
the exact SDK components and corresponding publisher source revisions.

Upstream Qt 6.12.1 publisher archives

https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/qtbase-everywhere-src-6.12.1.tar.xz
https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/qtsvg-everywhere-src-6.12.1.tar.xz
https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/qtimageformats-everywhere-src-6.12.1.tar.xz

"@
[IO.File]::WriteAllText((Join-Path $notices 'sources.txt'), $sourceInfo)

$zipPath = Join-Path $output 'prism-windows-x64-portable.zip'
$files = [string[]]@(Get-ChildItem -LiteralPath $stage -Recurse -File |
    ForEach-Object { [IO.Path]::GetRelativePath($stage, $_.FullName).Replace('\', '/') })
[Array]::Sort($files, [StringComparer]::Ordinal)
$hashes = [ordered]@{}
$zip = [IO.Compression.ZipFile]::Open($zipPath, [IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($name in $files) {
        $sourceFile = Join-Path $stage $name
        $hashes["PRISM/$name"] = Get-Sha256 $sourceFile
        $entry = $zip.CreateEntry("PRISM/$name", [IO.Compression.CompressionLevel]::Optimal)
        $entry.LastWriteTime = [DateTimeOffset]::new(2000, 1, 1, 0, 0, 0, [TimeSpan]::Zero)
        $sourceStream = [IO.File]::OpenRead($sourceFile)
        $entryStream = $entry.Open()
        try {
            $sourceStream.CopyTo($entryStream)
        } finally {
            $entryStream.Dispose()
            $sourceStream.Dispose()
        }
    }
} finally {
    $zip.Dispose()
}
$zip = [IO.Compression.ZipFile]::OpenRead($zipPath)
try {
    if ($zip.Entries.Count -ne $hashes.Count) { throw 'ZIP inventory differs from the staging folder.' }
    foreach ($entry in $zip.Entries) {
        $entryStream = $entry.Open()
        try {
            $zipHash = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($entryStream)).ToLowerInvariant()
            if ($zipHash -ne $hashes[$entry.FullName]) { throw "ZIP readback mismatch: $($entry.FullName)" }
        } finally {
            $entryStream.Dispose()
        }
    }
} finally {
    $zip.Dispose()
}

$archiveHash = Get-Sha256 $zipPath
Set-Content -LiteralPath "$zipPath.sha256" -Encoding ascii -Value "$archiveHash  prism-windows-x64-portable.zip"
$receipt = [ordered]@{
    schema = 'prism.portable_package/1'
    archive = [IO.Path]::GetFileName($zipPath)
    archive_sha256 = $archiveHash
    app_sha256 = $appHash
    qt_deploy_tool_sha256 = Get-Sha256 $deployQt
    image_formats = $formats
    zip_member_sha256 = $hashes
}
$receipt | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $output 'package-receipt.json') -Encoding utf8
Remove-Item -LiteralPath $marker
Get-Item -LiteralPath $zipPath
