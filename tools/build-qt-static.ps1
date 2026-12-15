param(
    [Parameter(Mandatory)][string]$Archives,
    [Parameter(Mandatory)][string]$BuildRoot,
    [Parameter(Mandatory)][string]$JasperPrefix,
    [ValidateRange(1, 32)][int]$Jobs = 16
)

$ErrorActionPreference = 'Stop'
$archivesPath = (Resolve-Path -LiteralPath $Archives).Path
$root = [IO.Path]::GetFullPath($BuildRoot)
New-Item -ItemType Directory -Path $root -Force | Out-Null
$cmake = (Get-Command cmake.exe -ErrorAction Stop).Source
$ninja = (Get-Command ninja.exe -ErrorAction Stop).Source
$jasper = (Resolve-Path -LiteralPath $JasperPrefix).Path
if (!(Test-Path -LiteralPath (Join-Path $jasper 'lib/jasper.lib') -PathType Leaf)) {
    throw 'JasPer static library is missing. Run build-jasper.ps1 first.'
}
$sdk = Join-Path $root 'sdk'
$modules = @(
    @{ Name = 'qtbase'; Hash = 'cd837bb9fd631e20439a04eaa0c2f252f19ad92fdf5adf10229d0fbc2fab2d53' }
    @{ Name = 'qtsvg'; Hash = '6a7157a9a0556a129ae6582c7fbe57a0d6c0b83083cfcbd38d5d4a93b30c46e1' }
    @{ Name = 'qtimageformats'; Hash = '20a40732228cf0734c5b2335d4a816c1cab97dcdcc6d13073c0b1065e1c6c608' }
)

function Install-QtModule([string]$Name, [string]$Build, [string]$LogPrefix) {
    "Building Qt 6.12.1 $Name with $Jobs workers."
    & $cmake --build $Build --parallel $Jobs *> (Join-Path $root "$LogPrefix-build.log")
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath (Join-Path $root "$LogPrefix-build.log") -Tail 50
        throw "Qt build failed: $Name"
    }
    & $cmake --install $Build *> (Join-Path $root "$LogPrefix-install.log")
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath (Join-Path $root "$LogPrefix-install.log") -Tail 50
        throw "Qt install failed in the isolated SDK: $Name"
    }
    "Installed $Name into the isolated static SDK."
}

foreach ($module in $modules) {
    $name = $module.Name
    $sourceName = "$name-everywhere-src-6.12.1"
    $archive = Join-Path $archivesPath "$sourceName.tar.xz"
    if ((Get-FileHash -LiteralPath $archive).Hash -ine $module.Hash) {
        throw "Qt publisher archive checksum differs: $name"
    }
    $source = Join-Path $root $sourceName
    if (!(Test-Path -LiteralPath $source -PathType Container)) {
        $entries = tar.exe -tf $archive
        if ($LASTEXITCODE -ne 0 -or !$entries -or @($entries | Where-Object {
            $_ -notmatch ('^' + [regex]::Escape($sourceName) + '(/|$)') -or $_ -match '(^|/)\.\.(/|$)'
        }).Count) {
            throw "Unexpected source archive layout: $name"
        }
        tar.exe -xf $archive -C $root
        if ($LASTEXITCODE -ne 0) { throw "Could not extract $name." }
    }
    $build = Join-Path $root "build-$name"
    $options = @(
        '-S', $source, '-B', $build, '-G', 'Ninja'
        "-DCMAKE_MAKE_PROGRAM=$ninja"
        "-DCMAKE_INSTALL_PREFIX=$sdk"
        '-DCMAKE_BUILD_TYPE=Release'
        '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded'
        '-DBUILD_SHARED_LIBS=OFF'
        '-DQT_BUILD_TESTS=OFF'
        '-DQT_BUILD_EXAMPLES=OFF'
    )
    if ($name -eq 'qtbase') {
        $options += @(
            '-DFEATURE_static_runtime=ON'
            '-DINPUT_opengl=desktop'
            '-DFEATURE_dbus=OFF'
            '-DFEATURE_openssl=OFF'
            '-DFEATURE_sql=OFF'
        )
    } else {
        $options += "-DCMAKE_PREFIX_PATH=$sdk"
    }
    if ($name -eq 'qtimageformats') {
        $options += @(
            '-DFEATURE_tiff=ON'
            '-DFEATURE_webp=ON'
            '-DFEATURE_system_tiff=OFF'
            '-DFEATURE_system_webp=OFF'
            '-DFEATURE_jasper=ON'
            "-DJASPER_INCLUDE_DIR=$jasper/include"
            "-DJASPER_LIBRARY_RELEASE=$jasper/lib/jasper.lib"
            '-DFEATURE_mng=OFF'
        )
    }
    "Configuring Qt 6.12.1 $name."
    & $cmake @options *> (Join-Path $root "$name-configure.log")
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath (Join-Path $root "$name-configure.log") -Tail 50
        throw "Qt configure failed: $name"
    }
    Install-QtModule $name $build $name
}

& (Join-Path $PSScriptRoot 'map-qt-build-paths.ps1') -BuildRoot $root
foreach ($name in @('qtbase', 'qtimageformats')) {
    Install-QtModule $name (Join-Path $root "build-$name") "$name-mapped"
}
