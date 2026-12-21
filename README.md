<a href="https://github.com/OstellaDesign/OstellaDesign/blob/main/gradus/prisma.md"><img src="https://raw.githubusercontent.com/OstellaDesign/OstellaDesign/main/assets/gradus/prisma.png" width="72" height="72" alt="PRISMA · The Prism" align="right"></a>

# PRISM

Pull a color palette from an image and export it as a PNG swatch sheet, Adobe Swatch Exchange (.ase), and JSON.

**[Download Prism for Windows x64](https://github.com/OstellaDesign/prism/releases/latest/download/prism.exe)** · [Release notes, source, and checksums](https://github.com/OstellaDesign/prism/releases/latest)

[Watch Prism in action](https://ostella.design/applications/prism/)

![Prism showing the Prismatic Field example beside its ranked swatches and color percentages](docs/prism.png)

## Run on Windows

Save `prism.exe` in a writable folder and open it. Press **1** to open the studio. Prism keeps its settings in the `data` folder beside the app.

The executable is unsigned. To check your download, run `Get-FileHash .\prism.exe -Algorithm SHA256` in PowerShell from the download folder and compare the result with [SHA256SUMS.txt](https://github.com/OstellaDesign/prism/releases/latest/download/SHA256SUMS.txt).

## Using Prism

Open or drop an image, use **Fit** to frame it, and adjust the color count. Click a swatch or focus it and press **Space** to copy its hex code.

Select **Export palette…** or press **Ctrl+E** and choose a folder. Press **Esc** to cancel a pending extraction, or twice while idle to close the studio. Prism asks before replacing an existing export. When it finishes, **Open folder** takes you to the PNG, ASE, and JSON files.

Try the [Prismatic Field example image](docs/examples/prismatic-field.png) and see the [PNG swatch sheet](docs/examples/prismatic-field_PALETTE.png), [Adobe ASE](docs/examples/prismatic-field_PALETTE.ase), or [JSON palette](docs/examples/prismatic-field_PALETTE.json) it produces.

## Build from source

See the [Windows build guide](build.md).

## Gradus identity

**[PRISMA](https://github.com/OstellaDesign/OstellaDesign/blob/main/gradus/prisma.md) · The Prism.** A Prism palette separates the colors of a single image into swatches you can reuse.

## About this project

I’m a graphic designer who builds software as a hobby with AI assistance. Try it on your own setup before relying on it for important work. Bug reports and constructive feedback are welcome.

Made by **OstellaDesign**. First-party code is available under [GPL-3.0-or-later](license.txt). [Third-party notices](third_party/index.md)
