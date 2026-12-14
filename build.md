# Build PRISM on Windows

Use PowerShell 7 in the x64 Visual Studio developer environment with the C++
desktop workload, Windows SDK, CMake 3.24 or newer, and Ninja. The three stb
headers used by the build are included in [third_party/stb](third_party/stb).

## Build the static Qt SDK

Extract `qt-source-6.12.1.zip` from the [release](https://github.com/OstellaDesign/prism/releases/tag/v0.1.1).
From the repository root, point `-Archives` at the folder containing the three
Qt `.tar.xz` files and choose a short, writable directory for the Qt build.

```powershell
$qtBuild = Join-Path $env:TEMP 'prism-qt6121-static'
& '.\tools\build-qt-static.ps1' -Archives 'C:/path/to/qt-archives' -BuildRoot $qtBuild
$qt = Join-Path $qtBuild 'sdk'
```

## Build and test PRISM

Run from the repository root with `$qt` set to the static Qt SDK you just built.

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
point `$qt` at the shared SDK directory, and set `-DPRISM_STATIC=OFF` in the
configure command above. Add `$qt/bin` to `PATH` before running tests and PRISM.

The `v0.1.0` ZIP was built this way. To reproduce its package layout, run the
packager with a fresh output directory.

```powershell
& '.\tools\package-windows.ps1' -BuildDirectory '.\build\portable' `
  -Repository (Get-Location).Path -OutputDirectory '.\build\package' `
  -QtDirectory $qt
```

The ZIP contains PRISM, the selected Qt libraries and plugins, and their notices.
