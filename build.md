# Build PRISM on Windows

Use PowerShell 7 in the x64 Visual Studio developer environment with the C++
desktop workload, Windows SDK, CMake 3.24 or newer, and Ninja. The three stb
headers used by the build are included in [third_party/stb](third_party/stb).

## Build the static Qt SDK

Extract `qt-source-6.12.1.zip` from the [release](https://github.com/OstellaDesign/prism/releases/tag/v0.1.3).
From the repository root, point `$archives` at the extracted folder containing
the three Qt `.tar.xz` files and `jasper-4.2.9.tar.gz`. Choose short, writable
directories for both builds.

```powershell
$archives = 'C:/path/to/extracted-qt-source'
$jasperBuild = Join-Path $env:TEMP 'prism-jasper429-static'
& '.\tools\build-jasper.ps1' -Archive (Join-Path $archives 'jasper-4.2.9.tar.gz') `
  -BuildRoot $jasperBuild
$jasper = Join-Path $jasperBuild 'sdk'
$qtBuild = Join-Path $env:TEMP 'prism-qt6121-static'
& '.\tools\build-qt-static.ps1' -Archives $archives -BuildRoot $qtBuild -JasperPrefix $jasper
$qt = Join-Path $qtBuild 'sdk'
```

The SDK recipe builds JasPer for Qt's JPEG 2000 plugin. PRISM links the
existing subset of Qt image plugins and omits JPEG 2000. The SDK recipe also
makes Qt's compiled install prefix relative and maps diagnostic source paths
to public source directory names.

## Build and test PRISM

Run from the repository root with `$qt` and `$jasper` set by the previous steps.

```powershell
$stb = (Resolve-Path -LiteralPath 'third_party/stb').Path
cmake -S sources/FERRUM/COMPLETE/prism -B build/onefile -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_PREFIX_PATH=$qt" `
  "-DARMISTICE_STB_INCLUDE_DIR=$stb" `
  -DPRISM_STATIC=ON `
  -DARMISTICE_PORTABLE_DEFAULT=ON `
  -DARMISTICE_CORE_RESOURCE_PROFILE=EXTERNAL `
  -DARMISTICE_CANONICAL_PATH_FALLBACK=OFF `
  -DARMISTICE_PUBLIC_BUILD_PATHS=ON `
  "-DJASPER_INCLUDE_DIR:PATH=$jasper/include" `
  "-DJASPER_LIBRARY_RELEASE:FILEPATH=$jasper/lib/jasper.lib" `
  "-DJASPER_LIBRARIES:FILEPATH=$jasper/lib/jasper.lib" `
  -DARMISTICE_PUBLISH_ARTIFACTS=OFF `
  -DARMISTICE_MIND=OFF `
  -DARMISTICE_DIFFUSION=OFF `
  -DBUILD_TESTING=ON
cmake --build build/onefile
ctest --test-dir build/onefile --output-on-failure --no-tests=error
& '.\build\onefile\prism.exe'
```

The EXTERNAL profile uses the bundled UI assets. The Windows platform, style,
and image format plugins are linked into `prism.exe`.

## Shared Qt development build

To build with the shared Qt 6.12.1 SDK for MSVC x64, install its Qt SVG and Qt
Image Formats components. Use a fresh build directory such as `build/portable`,
point `$qt` at the shared SDK directory, set `-DPRISM_STATIC=OFF`, and omit the
three `JASPER_*` arguments in the configure command above. Add `$qt/bin` to
`PATH` before running tests and PRISM.

GitHub Actions runs the shared Qt build and every registered CTest test on
Windows x64. To match CI locally, use the Qt 6.8.3 MSVC x64 SDK with Qt SVG
and Qt Image Formats and use `build/ci` as the fresh build directory.
The static SDK procedure above covers the one-file release profile.

The `v0.1.0` ZIP was built this way. To reproduce its package layout, run the
packager with a fresh output directory.

```powershell
& '.\tools\package-windows.ps1' -BuildDirectory '.\build\portable' `
  -Repository (Get-Location).Path -OutputDirectory '.\build\package' `
  -QtDirectory $qt
```

The ZIP contains PRISM, the selected Qt libraries and plugins, and their notices.

## Desktop fonts and testing

The executable includes Inter, Cinzel Bold and JetBrains Mono Regular. Their SIL Open Font License notices are in [the font directory](sources/FERRUM/CORE/resources/fonts). The Windows icon is embedded in the executable. Keep `ARMISTICE_QA_HOOKS=OFF` for distribution. Local developers can enable it for automated captures and interaction tests.
