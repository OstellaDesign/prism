#include "prism_engine.h"
#include <QGuiApplication>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#ifdef QT_STATICPLUGIN
#include <QtPlugin>
Q_IMPORT_PLUGIN(QWindowsIntegrationPlugin)
Q_IMPORT_PLUGIN(QOffscreenIntegrationPlugin)
#endif

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir temp;
    if (!temp.isValid()) return 1;
    for (int whitePixels : {0, 1, 2, 5, 10, 20, 50, 100}) {
        QImage input(100, 1, QImage::Format_RGB32);
        input.fill(Qt::black);
        for (int x = 0; x < whitePixels; ++x) input.setPixelColor(x, 0, Qt::white);
        const auto path = temp.filePath("two_colors.png");
        if (!input.save(path)) return 2;
        const auto colors = prism::extractPalette(path, 6);
        const size_t expected = whitePixels == 0 || whitePixels == 100 ? 1 : 2;
        if (colors.size() != expected) return 3;
        double total = 0;
        for (const auto& sw : colors) {
            if (sw.color != QColor(Qt::black) && sw.color != QColor(Qt::white)) return 4;
            const double weight = (sw.color == QColor(Qt::white) ? whitePixels : 100 - whitePixels) / 100.0;
            if (std::abs(sw.weight - weight) > 1e-12) return 5;
            total += sw.weight;
        }
        if (std::abs(total - 1) > 1e-12) return 6;
    }
    for (int count : {6, 8, 24}) {
        std::vector<prism::Swatch> palette;
        for (int i = 0; i < count; ++i)
            palette.push_back({QColor::fromHsv(i * 15, 255, 255), 1.0 / count});
        QImage sheet(prism::exportSpecSheet(palette, "sample.png", temp.path()));
        if (sheet.isNull() || sheet.width() != 800) return 7;
        if (count == 6 && sheet.height() != 1000) return 8;
        for (int i = 0; i < count; ++i) {
            const int y = 300 + i * 90 + 35;
            if (y >= sheet.height() - 60 || sheet.pixelColor(75, y).rgb() != palette[i].color.rgb()) return 9;
        }
    }
    // Cached extraction must retain the legacy decode/scale/RGB conversion,
    // including transparent pixels and non-square images above 200px.
    QImage gradient(413, 237, QImage::Format_ARGB32);
    for (int y = 0; y < gradient.height(); ++y)
        for (int x = 0; x < gradient.width(); ++x)
            gradient.setPixel(x, y, qRgba(x % 256, y % 256, (x + y) % 256, (x * y) % 256));
    const auto gradientPath = temp.filePath("gradient.png");
    if (!gradient.save(gradientPath)) return 10;
    const auto thumbnail = prism::makePaletteThumbnail(QImage(gradientPath));
    if (thumbnail.width() != 200 || thumbnail.height() > 200 ||
        thumbnail.format() != QImage::Format_RGB888) return 11;
    for (int k : {3, 6, 24}) {
        const auto direct = prism::extractPalette(gradientPath, k);
        const auto cached = prism::extractPaletteFromThumbnail(thumbnail, k);
        if (direct.size() != cached.size()) return 12;
        for (size_t i = 0; i < direct.size(); ++i)
            if (direct[i].color != cached[i].color || direct[i].weight != cached[i].weight) return 13;
    }
    if (!prism::extractPaletteFromThumbnail(gradient, 6).empty() ||
        !prism::extractPaletteFromThumbnail(thumbnail, 0).empty()) return 14;
    std::puts("PASS: sparse colours, weights, solid images, and every exported swatch");
    return 0;
}
