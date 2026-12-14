# Build PRISM on Windows

Use x64 Developer PowerShell for Visual Studio with the C++ desktop workload
and a Windows SDK. Install CMake 3.24 or newer, Ninja, and the shared Qt 6.12.1 SDK
for MSVC x64 with Qt SVG and Qt Image Formats. The three stb headers
used by the build are included in [third_party/stb](third_party/stb).

From the repository root, set `$qt` to your Qt SDK directory and run:

```powershell
$qt = 'C:/Qt/6.12.1/msvc2022_64'
$stb = (Resolve-Path -LiteralPath 'third_party/stb').Path
cmake -S sources/FERRUM/COMPLETE/prism -B build/portable -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_PREFIX_PATH=$qt" `
  "-DARMISTICE_STB_INCLUDE_DIR=$stb" `
  -DPRISM_STATIC=OFF `
  -DARMISTICE_PORTABLE_DEFAULT=ON `
  -DARMISTICE_CORE_RESOURCE_PROFILE=EXTERNAL `
  -DARMISTICE_CANONICAL_PATH_FALLBACK=OFF `
  -DARMISTICE_PUBLISH_ARTIFACTS=OFF `
  -DARMISTICE_MIND=OFF `
  -DARMISTICE_DIFFUSION=OFF `
  -DBUILD_TESTING=ON
cmake --build build/portable
$env:PATH = "$qt/bin;$env:PATH"
ctest --test-dir build/portable --output-on-failure --no-tests=error
& '.\build\portable\prism.exe'
```

The EXTERNAL profile builds with the bundled UI assets. Qt's installation
determines which image codecs are available when running a development build.

## Package for Windows

The release uses PowerShell 7 and Qt's Windows deployment tool. From the same
repository root, run the packager with a fresh output directory.

```powershell
& '.\tools\package-windows.ps1' -BuildDirectory '.\build\portable' `
  -Repository (Get-Location).Path -OutputDirectory '.\build\package' `
  -QtDirectory $qt
```

The ZIP contains PRISM, the selected Qt libraries and plugins, and their notices.
The [release](https://github.com/OstellaDesign/prism/releases/tag/v0.1.0) carries
the matching PRISM source and Qt publisher archives.
