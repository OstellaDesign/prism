/*
 * prism_engine.cpp -- Implementation.
 *
 * ARMISTICE Protocol // PRISMA // THE PRISM
 */

#include "prism_engine.h"

#include "armistice/armistice_parallel.h"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSaveFile>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>

namespace prism {

namespace {

/* Deterministic RNG seed — matches Python's behavior where the same
 * input produces the same palette on repeat extraction (scipy kmeans
 * isn't seeded, but we want reproducibility). */
constexpr uint32_t KMEANS_SEED = 0x9E3779B9u;

/* Lloyd's algorithm for RGB k-means. Points are flattened 3-channel
 * floats in [0, 255]. Returns (centroids, assignments). Runs until
 * convergence or maxIter; typical convergence in 15-30 iterations. */
struct KMeansOut {
    std::vector<std::array<double, 3>> centroids;
    std::vector<int>                    assign;
};
KMeansOut lloyds(const std::vector<std::array<uint8_t, 3>> &pts,
                 int k, int maxIter = 80) {
    KMeansOut out;
    if (pts.empty() || k <= 0) return out;
    k = std::min<int>(k, static_cast<int>(pts.size()));

    /* Seed: k distinct random point indices as initial centroids. Avoids
       the degenerate case where scipy's default random seed picks
       duplicates in a low-variance image. */
    std::mt19937 rng(KMEANS_SEED);
    std::vector<size_t> idx(pts.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
    std::shuffle(idx.begin(), idx.end(), rng);

    out.centroids.assign(k, {0.0, 0.0, 0.0});
    for (int ci = 0; ci < k; ++ci) {
        const auto &p = pts[idx[ci]];
        out.centroids[ci] = {double(p[0]), double(p[1]), double(p[2])};
    }
    // No point has been assigned yet. Zero falsely reports convergence when
    // every initial centroid has the same colour and all points choose slot 0.
    out.assign.assign(pts.size(), -1);

    std::vector<std::array<double, 3>> sums(k);
    std::vector<int>                   counts(k);

    for (int iter = 0; iter < maxIter; ++iter) {
        /* Assignment step. */
        bool changed = false;
        for (size_t i = 0; i < pts.size(); ++i) {
            const double pr = pts[i][0], pg = pts[i][1], pb = pts[i][2];
            int    best     = 0;
            double bestDist = std::numeric_limits<double>::infinity();
            for (int ci = 0; ci < k; ++ci) {
                const double dr = pr - out.centroids[ci][0];
                const double dg = pg - out.centroids[ci][1];
                const double db = pb - out.centroids[ci][2];
                const double d2 = dr * dr + dg * dg + db * db;
                if (d2 < bestDist) { bestDist = d2; best = ci; }
            }
            if (out.assign[i] != best) { out.assign[i] = best; changed = true; }
        }

        /* Update step. */
        std::fill(sums.begin(), sums.end(), std::array<double, 3>{0.0, 0.0, 0.0});
        std::fill(counts.begin(), counts.end(), 0);
        for (size_t i = 0; i < pts.size(); ++i) {
            const int a = out.assign[i];
            sums[a][0] += pts[i][0];
            sums[a][1] += pts[i][1];
            sums[a][2] += pts[i][2];
            counts[a]++;
        }
        for (int ci = 0; ci < k; ++ci) {
            if (counts[ci] > 0) {
                out.centroids[ci] = {
                    sums[ci][0] / counts[ci],
                    sums[ci][1] / counts[ci],
                    sums[ci][2] / counts[ci]
                };
            }
        }

        if (!changed) break;
    }
    return out;
}

QString hexOf(const QColor &c) {
    return QString::asprintf("#%02x%02x%02x", c.red(), c.green(), c.blue());
}

} // namespace

std::vector<Swatch> extractPalette(const QString &imagePath, int k) {
    if (k <= 0) return {};
    return extractPaletteFromThumbnail(makePaletteThumbnail(QImage(imagePath)), k);
}

QImage makePaletteThumbnail(const QImage &source) {
    QImage img = source;
    if (img.isNull()) return {};

    /* Thumbnail to max 200px on the longer edge — matches PIL's
       img.thumbnail((200, 200)) which preserves aspect ratio. */
    if (img.width() > 200 || img.height() > 200) {
        img = img.scaled(200, 200, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return img.convertToFormat(QImage::Format_RGB888);
}

std::vector<Swatch> extractPaletteFromThumbnail(const QImage &img, int k) {
    if (k <= 0 || img.isNull() || img.format() != QImage::Format_RGB888 ||
        img.width() > 200 || img.height() > 200) return {};

    std::vector<std::array<uint8_t, 3>> pts;
    pts.reserve(static_cast<size_t>(img.width()) * img.height());
    for (int y = 0; y < img.height(); ++y) {
        const uchar *line = img.constScanLine(y);
        for (int x = 0; x < img.width(); ++x) {
            pts.push_back({ line[x * 3 + 0], line[x * 3 + 1], line[x * 3 + 2] });
        }
    }
    if (pts.empty()) return {};

    const auto km = lloyds(pts, k);
    if (km.centroids.empty()) return {};

    std::vector<int> counts(km.centroids.size(), 0);
    for (int a : km.assign) counts[a]++;
    const double total = static_cast<double>(pts.size());

    std::vector<Swatch> out;
    out.reserve(km.centroids.size());
    for (size_t ci = 0; ci < km.centroids.size(); ++ci) {
        if (counts[ci] == 0) continue;       // empty cluster — drop
        const QColor c = QColor::fromRgb(
            std::clamp<int>(static_cast<int>(std::round(km.centroids[ci][0])), 0, 255),
            std::clamp<int>(static_cast<int>(std::round(km.centroids[ci][1])), 0, 255),
            std::clamp<int>(static_cast<int>(std::round(km.centroids[ci][2])), 0, 255));
        out.push_back({ c, counts[ci] / total });
    }
    std::sort(out.begin(), out.end(),
              [](const Swatch &a, const Swatch &b) { return a.weight > b.weight; });
    return out;
}

QString paletteExportPath(const QString &sourcePath, const QString &directory,
                          const QString &extension) {
    const QString base = QFileInfo(sourcePath).completeBaseName();
    return QDir(directory).filePath(QStringLiteral("%1_PALETTE.%2").arg(base, extension));
}

QString exportSpecSheet(const std::vector<Swatch> &palette,
                        const QString &sourcePath,
                        const QString &outDir) {
    if (palette.empty()) return {};
    constexpr int W = 800;
    constexpr int startY = 300, rowH = 90;
    // The UI allows 24 swatches. Keep the original six-colour sheet size,
    // but reserve a complete row and footer for every larger palette.
    const int H = std::max(1000, startY + static_cast<int>(palette.size()) * rowH + 100);
    QImage canvas(W, H, QImage::Format_RGB888);
    canvas.fill(QColor(5, 4, 4));  // THEME['VOID']

    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor textColor(210, 215, 220);
    const QColor dimColor(120, 120, 120);

    QFont fontHeader("Consolas", 28, QFont::Bold);
    fontHeader.setStyleHint(QFont::Monospace);
    QFont fontSub("Consolas", 10);
    fontSub.setStyleHint(QFont::Monospace);
    QFont fontMono("Consolas", 13);
    fontMono.setStyleHint(QFont::Monospace);
    QFont fontSmall("Consolas", 9);
    fontSmall.setStyleHint(QFont::Monospace);

    /* Header. */
    p.setFont(fontHeader);
    p.setPen(textColor);
    p.drawText(40, 70, "ARMISTICE // PRISM");

    p.setFont(fontSub);
    p.setPen(dimColor);
    p.drawText(40, 100, QString("SOURCE: %1").arg(QFileInfo(sourcePath).fileName().toUpper()));

    /* Stacked proportional bar. */
    const int barX0 = 40, barY = 140, barH = 100;
    const int totalW = W - 80;
    int cursorX = barX0;
    for (const auto &s : palette) {
        const int w = static_cast<int>(totalW * s.weight);
        p.fillRect(cursorX, barY, w, barH, s.color);
        cursorX += w;
    }

    /* Per-swatch rows: color chip + hex + rgb + thin weight bar. */
    for (size_t i = 0; i < palette.size(); ++i) {
        const Swatch &s = palette[i];
        const int y = startY + static_cast<int>(i) * rowH;

        /* 70x70 chip, thin dim outline. */
        p.fillRect(40, y, 70, 70, s.color);
        p.setPen(dimColor);
        p.drawRect(40, y, 70, 70);

        /* Hex + RGB labels. */
        p.setFont(fontMono);
        p.setPen(textColor);
        p.drawText(140, y + 25, hexOf(s.color).toUpper());
        p.setFont(fontSmall);
        p.setPen(dimColor);
        p.drawText(140, y + 47, QString("RGB: (%1, %2, %3)")
                                    .arg(s.color.red())
                                    .arg(s.color.green())
                                    .arg(s.color.blue()));

        /* Weight bar + percentage. */
        const int barLen = static_cast<int>(300 * s.weight);
        p.fillRect(140, y + 55, barLen, 3, s.color);
        p.drawText(140 + barLen + 10, y + 60, QString("%1%").arg(static_cast<int>(s.weight * 100)));
    }

    /* Footer. */
    p.setPen(dimColor);
    p.drawLine(40, H - 60, W - 40, H - 60);
    p.setFont(fontSmall);
    p.drawText(40, H - 45, "GENERATED BY THE ARMISTICE SUITE");
    p.end();

    QDir().mkpath(outDir);
    const QString outPath = paletteExportPath(sourcePath, outDir, QStringLiteral("png"));
    QSaveFile out(outPath);
    out.setDirectWriteFallback(false);
    if (!out.open(QIODevice::WriteOnly) || !canvas.save(&out, "PNG") || !out.commit())
        return {};
    return outPath;
}

QString exportASE(const std::vector<Swatch> &palette,
                  const QString &sourcePath,
                  const QString &outDir) {
    if (palette.empty()) return {};

    QDir().mkpath(outDir);
    const QString outPath = paletteExportPath(sourcePath, outDir, QStringLiteral("ase"));

    QSaveFile f(outPath);
    f.setDirectWriteFallback(false);
    if (!f.open(QIODevice::WriteOnly)) return {};

    QDataStream s(&f);
    s.setByteOrder(QDataStream::BigEndian);
    s.setFloatingPointPrecision(QDataStream::SinglePrecision);

    /* ASE header: magic 'ASEF', version 1.0, block count. */
    s.writeRawData("ASEF", 4);
    s << quint16(1) << quint16(0);              // major, minor
    s << quint32(static_cast<uint32_t>(palette.size()));

    for (const auto &sw : palette) {
        const QString hexName = hexOf(sw.color).toUpper() + QChar(u'\u0000');
        const int nameLen = hexName.size();          // Python: len(hex_name) includes the NUL
        const int nameBytes = nameLen * 2;           // UTF-16BE = 2 bytes per char
        const quint32 blockLen = 2 + nameBytes + 4 + 12 + 2;

        /* Block type 0x0001 = color entry. */
        s << quint16(0x0001) << blockLen;
        s << quint16(nameLen);
        /* UTF-16BE encoded name. */
        for (const QChar &c : hexName) s << quint16(c.unicode());
        s.writeRawData("RGB ", 4);
        s << float(sw.color.redF())
          << float(sw.color.greenF())
          << float(sw.color.blueF());
        s << quint16(2);                             // color type: Global
    }

    if (s.status() != QDataStream::Ok) {
        f.cancelWriting();
        return {};
    }
    if (!f.commit()) return {};
    return outPath;
}

QString exportJSON(const std::vector<Swatch> &palette,
                   const QString &sourcePath,
                   const QString &outDir) {
    if (palette.empty()) return {};

    QJsonObject root;
    root["source"] = QFileInfo(sourcePath).fileName();
    QJsonArray colors;
    for (const auto &sw : palette) {
        QJsonObject o;
        o["hex"] = hexOf(sw.color).toUpper();
        QJsonArray rgb;
        rgb.append(sw.color.red());
        rgb.append(sw.color.green());
        rgb.append(sw.color.blue());
        o["rgb"] = rgb;
        o["weight"] = std::round(sw.weight * 10000.0) / 10000.0;
        colors.append(o);
    }
    root["colors"] = colors;

    QDir().mkpath(outDir);
    const QString outPath = paletteExportPath(sourcePath, outDir, QStringLiteral("json"));

    QSaveFile f(outPath);
    f.setDirectWriteFallback(false);
    if (!f.open(QIODevice::WriteOnly)) return {};
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (f.write(bytes) != bytes.size()) {
        f.cancelWriting();
        return {};
    }
    if (!f.commit()) return {};
    return outPath;
}

} // namespace prism
