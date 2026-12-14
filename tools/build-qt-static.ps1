param(
    [Parameter(Mandatory)][string]$Archives,
    [Parameter(Mandatory)][string]$BuildRoot,
    [ValidateRange(1, 32)][int]$Jobs = 16
)

$ErrorActionPreference = 'Stop'
$archivesPath = (Resolve-Path -LiteralPath $Archives).Path
$root = [IO.Path]::GetFullPath($BuildRoot)
New-Item -ItemType Directory -Path $root -Force | Out-Null
$cmake = (Get-Command cmake.exe -ErrorAction Stop).Source
$ninja = (Get-Command ninja.exe -ErrorAction Stop).Source
$sdk = Join-Path $root 'sdk'
$modules = @(
    @{ Name = 'qtbase'; Hash = 'cd837bb9fd631e20439a04eaa0c2f252f19ad92fdf5adf10229d0fbc2fab2d53' }
    @{ Name = 'qtsvg'; Hash = '6a7157a9a0556a129ae6582c7fbe57a0d6c0b83083cfcbd38d5d4a93b30c46e1' }
    @{ Name = 'qtimageformats'; Hash = '20a40732228cf0734c5b2335d4a816c1cab97dcdcc6d13073c0b1065e1c6c608' }
)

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
            '-DFEATURE_printsupport=OFF'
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
            '-DFEATURE_jasper=OFF'
            '-DFEATURE_mng=OFF'
        )
    }
    "Configuring Qt 6.12.1 $name."
    & $cmake @options *> (Join-Path $root "$name-configure.log")
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath (Join-Path $root "$name-configure.log") -Tail 50
        throw "Qt configure failed: $name"
    }
    "Building Qt 6.12.1 $name with $Jobs workers."
    & $cmake --build $build --parallel $Jobs *> (Join-Path $root "$name-build.log")
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath (Join-Path $root "$name-build.log") -Tail 50
        throw "Qt build failed: $name"
    }
    & $cmake --install $build *> (Join-Path $root "$name-install.log")
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath (Join-Path $root "$name-install.log") -Tail 50
        throw "Qt install failed in the isolated SDK: $name"
    }
    "Installed $name into the isolated static SDK."
}
