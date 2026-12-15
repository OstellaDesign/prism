param([Parameter(Mandatory)][string]$BuildRoot)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $BuildRoot).Path

function Set-QtDiagnosticPaths([string]$Module, [string[]]$SourceFiles) {
    $build = Join-Path $root "build-$Module"
    $sourceName = "$Module-everywhere-src-6.12.1"
    $source = Join-Path $root $sourceName
    $ninja = Join-Path $build 'build.ninja'
    $lines = [IO.File]::ReadAllLines($ninja)
    $map = ' "/pathmap:' + $source + '=' + $sourceName + '" "/pathmap:' + $source.Replace('\', '/') + '=' + $sourceName + '"'
    foreach ($file in $SourceFiles) {
        $match = '^build [^:]+[/\\]' + [regex]::Escape("$file.obj") + ':'
        $objectLine = 0..($lines.Length - 1) | Where-Object { $lines[$_] -match $match }
        if (@($objectLine).Count -ne 1) { throw "Expected a single compiler rule for $file." }
        $flags = ($objectLine + 1)..($objectLine + 6) | Where-Object { $lines[$_].StartsWith('  FLAGS = ') }
        if (@($flags).Count -ne 1) { throw "Expected compiler flags for $file." }
        if (!$lines[$flags].Contains($map)) { $lines[$flags] += $map }
        if (!$lines[$flags].Contains('/experimental:deterministic')) { $lines[$flags] += ' /experimental:deterministic' }
        if ($lines[$flags].Contains('/Yu') -and !$lines[$flags].Contains('/Y-')) { $lines[$flags] += ' /Y-' }
    }
    [IO.File]::WriteAllLines($ninja, $lines)
}

$config = Join-Path $root 'build-qtbase\src\corelib\global\qconfig.cpp'
$old = 'qt_prfxpath=' + (Join-Path $root 'sdk').Replace('\', '/') + '"'
$content = [IO.File]::ReadAllText($config)
$portablePrefix = 'qt_prfxpath=."'
if ($content.Contains($old)) {
    [IO.File]::WriteAllText($config, $content.Replace($old, $portablePrefix))
} elseif (!$content.Contains($portablePrefix)) {
    throw 'The Qt compiled prefix differs from the selected SDK.'
}

Set-QtDiagnosticPaths 'qtbase' @('qabstractspinbox.cpp', 'qdatetimeedit.cpp')
Set-QtDiagnosticPaths 'qtimageformats' @('tif_dir.c')
