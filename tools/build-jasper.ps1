param(
    [Parameter(Mandatory)][string]$Archive,
    [Parameter(Mandatory)][string]$BuildRoot
)

$ErrorActionPreference = 'Stop'
$inputArchive = (Resolve-Path -LiteralPath $Archive).Path
$digest = 'f71cf643937a5fcaedcfeb30a22ba406912948ad4413148214df280afc425454'
if ((Get-FileHash -LiteralPath $inputArchive).Hash -ine $digest) {
    throw 'JasPer 4.2.9 source archive differs from the official release asset.'
}
$root = [IO.Path]::GetFullPath($BuildRoot)
New-Item -ItemType Directory -Path $root -Force | Out-Null
$source = Join-Path $root 'jasper-4.2.9'
$pathMap = '/experimental:deterministic "/pathmap:' + $source + '=jasper-4.2.9" "/pathmap:' + $source.Replace('\', '/') + '=jasper-4.2.9"'
$build = Join-Path $root 'build'
$sdk = Join-Path $root 'sdk'
$entries = @(tar.exe -tf $inputArchive)
if ($LASTEXITCODE -ne 0 -or !$entries -or @($entries | Where-Object {
    $_ -notmatch '^jasper-4\.2\.9(?:/|$)' -or $_ -match '(^|/)\.\.(/|$)'
}).Count) {
    throw 'Unexpected JasPer archive inventory.'
}
tar.exe -xf $inputArchive -C $root
if ($LASTEXITCODE -ne 0) { throw 'JasPer extraction failed.' }

$options = @(
    '-S', $source, '-B', $build, '-G', 'Ninja'
    '-DCMAKE_BUILD_TYPE=Release'
    '-DCMAKE_POLICY_DEFAULT_CMP0091=NEW'
    '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded'
    "-DCMAKE_C_FLAGS=$pathMap"
    "-DCMAKE_INSTALL_PREFIX=$sdk"
    '-DBUILD_SHARED_LIBS=OFF'
    '-DJAS_ENABLE_SHARED=OFF'
    '-DJAS_ENABLE_LIBJPEG=OFF'
    '-DJAS_ENABLE_LIBHEIF=OFF'
    '-DJAS_ENABLE_OPENGL=OFF'
    '-DJAS_ENABLE_PROGRAMS=OFF'
    '-DJAS_ENABLE_DOC=OFF'
    '-DJAS_ENABLE_CONFORMANCE_TESTS=OFF'
)
cmake.exe @options
if ($LASTEXITCODE -ne 0) { throw 'JasPer configuration failed.' }
cmake.exe --build $build --parallel 8
if ($LASTEXITCODE -ne 0) { throw 'JasPer compilation failed.' }
cmake.exe --install $build
if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath (Join-Path $sdk 'lib\jasper.lib'))) {
    throw 'JasPer static library install failed.'
}
