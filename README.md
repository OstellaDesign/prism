# PRISM

Pull a color palette from an image and export it as a PNG swatch sheet, Adobe Swatch Exchange (.ase), and JSON.

[Watch Prism in action](https://ostella.design/applications/prism/)

![PRISM showing the Prismatic Field example beside its ranked swatches and color percentages](docs/prism.png)

## Download for Windows

[Download PRISM for Windows x64](https://github.com/OstellaDesign/prism/releases/download/v0.1.7/prism.exe). Save `prism.exe` in a writable folder and open it. PRISM keeps its settings in the `data` folder beside the app.

[Release notes, source downloads, and checksums](https://github.com/OstellaDesign/prism/releases/tag/v0.1.7)

## Use PRISM

Open or drop an image, use **Fit** to frame it, and adjust the color count. Click a swatch or focus it and press **Space** to copy its hex code.

Select **Export palette…** or press **Ctrl+E** and choose a folder. Press **Esc** to cancel a pending extraction, or twice while idle to close the studio. PRISM asks before replacing an existing export. When it finishes, **Open folder** takes you to the PNG, ASE, and JSON files.

Try the [Prismatic Field example image](docs/examples/prismatic-field.png) and see the [PNG swatch sheet](docs/examples/prismatic-field_PALETTE.png), [Adobe ASE](docs/examples/prismatic-field_PALETTE.ase), or [JSON palette](docs/examples/prismatic-field_PALETTE.json) it produces.

## Build from source

See the [Windows build guide](build.md).

## Gradus identity

PRISM carries the Gradus identity **PRISMA (The Prism)**. It turns the colors in an image into a palette you can reuse.

[Explore the Gradus identities](https://github.com/OstellaDesign#gradus-identities)

## About this project

I’m a graphic designer by trade. I build software for fun in my spare time, and this is a hobby project I vibe-coded with AI assistance. I’m learning as I go, so expect the occasional bug or rough edge. Give it a try on your own setup before relying on it for important work. Bug reports and constructive feedback are welcome, and I’ll get to them as time allows.

Made by OstellaDesign. First-party code is available under [GPL-3.0-or-later](license.txt). [Third-party notices](third_party/index.md)
