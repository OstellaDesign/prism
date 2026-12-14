/*
 * prism_engine.h -- K-means palette extraction + export (PNG, ASE, JSON).
 *
 * Port of ANIMA/COMPLETE/prism.py. Python uses scipy.cluster.vq.kmeans +
 * vq for clustering; here we roll Lloyd's algorithm by hand (scipy-free
 * keeps the onefile exe dependency-clean). Output is identical: k
 * cluster centers ordered by population weight (largest first), each
 * with its percent-of-total.
 *
 * Exports are byte-compatible with the Python versions:
 *   - PNG spec sheet (800px wide, grows with palette, stacked-bar header + swatches +
 *     hex/rgb/weight per color)
 *   - ASE (Adobe Swatch Exchange) binary format — 'ASEF' magic, big-
 *     endian structs, UTF-16BE color names, Global color-type flag (2)
 *   - JSON with source filename + list of {hex, rgb, weight}
 *
 * ARMISTICE Protocol // PRISMA // THE PRISM
 */

#pragma once

#include <QColor>
#include <QImage>
#include <QMetaType>
#include <QString>
#include <vector>

namespace prism {

struct Swatch {
    QColor color;      // swatch RGB
    double weight;     // 0..1, fraction of image pixels
};

/* Returns up to k swatches sorted descending by weight. Empty on failure
 * (image decode error, zero-size, or k == 0). Internally thumbnails the
 * image to ~200px max dimension to match Python's PIL.thumbnail((200,200))
 * so Lloyd's runs on a manageable point cloud. */
std::vector<Swatch> extractPalette(const QString &imagePath, int k);
// Reuse this immutable sampling image while changing K for one displayed image.
QImage makePaletteThumbnail(const QImage &source);
std::vector<Swatch> extractPaletteFromThumbnail(const QImage &thumbnail, int k);

QString paletteExportPath(const QString &sourcePath, const QString &directory,
                          const QString &extension);

/* PNG spec sheet, 800px wide and at least 1000px high, grows to fit all swatches.
 * Returns the saved path, empty on failure. */
QString exportSpecSheet(const std::vector<Swatch> &palette,
                        const QString &sourcePath,
                        const QString &outDir);

/* Adobe Swatch Exchange (.ase) binary file — byte-compatible with the
 * Python output. */
QString exportASE(const std::vector<Swatch> &palette,
                  const QString &sourcePath,
                  const QString &outDir);

/* JSON palette descriptor. */
QString exportJSON(const std::vector<Swatch> &palette,
                   const QString &sourcePath,
                   const QString &outDir);

} // namespace prism

/* Qt's queued signal/slot connections need metatypes for user-defined
 * types. The worker emits Swatch vectors across a thread boundary. */
Q_DECLARE_METATYPE(prism::Swatch)
Q_DECLARE_METATYPE(std::vector<prism::Swatch>)
