#include "prism_studio.h"
#include "prism_canvas.h"
#include "armistice/armistice_runtime.h"
#include <QApplication>
#include <QClipboard>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMessageBox>
#include <QSemaphore>
#include <QSettings>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFragment>
#include <QUrl>
#include <QTemporaryDir>
#include <QTimer>
#include <QWheelEvent>
#include <atomic>
#include <functional>
#ifdef QT_STATICPLUGIN
#include <QtPlugin>
Q_IMPORT_PLUGIN(QOffscreenIntegrationPlugin)
#endif

namespace prism {
struct PrismStudioProbe {
    static void prepare(PrismStudio &studio, PrismWorker::Extractor extractor) {
        QMutexLocker lock(&studio.m_worker->m_mutex);
        studio.m_worker->m_extractor = std::move(extractor);
    }
    static quint64 request(PrismStudio &studio, const QString &path) {
        studio.m_playlist = {path}; studio.m_index = 0;
        studio.loadImage(path);
        return studio.m_requestGeneration;
    }
    static bool ready(const PrismStudio &studio) { return studio.exportReady(); }
    static bool enabled(const PrismStudio &studio) { return studio.m_exportBtn->isEnabled(); }
    static bool failed(const PrismStudio &studio) {
        return studio.m_statusLabel->text().contains("extraction failed", Qt::CaseInsensitive);
    }
    static bool showsExportFolder(const PrismStudio &studio, const QString &folder) {
        QTextDocument status;
        status.setHtml(studio.m_statusLabel->text());
        if (!status.toPlainText().startsWith(QStringLiteral("Saved PNG, ASE and JSON."))) return false;
        for (auto block = status.begin(); block.isValid(); block = block.next()) {
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const auto part = it.fragment();
                if (part.text() != QStringLiteral("Open folder") || !part.charFormat().isAnchor()) continue;
                const auto link = QUrl::fromEncoded(part.charFormat().anchorHref().toUtf8());
                return link.isLocalFile() && QDir::cleanPath(link.toLocalFile()) == QDir::cleanPath(folder);
            }
        }
        return false;
    }
    static QColor color(const PrismStudio &studio) {
        return ready(studio) ? studio.m_committedPalette->palette.front().color : QColor{};
    }
    static void complete(PrismStudio &studio, quint64 generation, const QString &path) {
        studio.onExtracted(path, studio.m_k, generation, {{Qt::yellow, 1.0}});
    }
    static bool exportNow(PrismStudio &studio, const QString &out) {
        return studio.exportToDirectory(out);
    }
    static void clickExport(PrismStudio &studio) { studio.m_exportBtn->click(); }
    static void exportShortcut(PrismStudio &studio) {
        QKeyEvent event(QEvent::KeyPress, Qt::Key_E, Qt::NoModifier);
        studio.keyPressEvent(&event);
    }
    static void exportBlocked(PrismStudio &studio) {
        studio.onExport();
        exportShortcut(studio);
        clickExport(studio);
    }
    static void changeK(PrismStudio &studio) {
        QKeyEvent event(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
        studio.keyPressEvent(&event);
    }
    static void fit(PrismStudio &studio) { studio.m_fitBtn->click(); }
};
}

namespace {
int failures = 0;
void check(bool ok, const char *message) {
    if (!ok) { ++failures; qCritical() << "FAIL:" << message; }
}
bool pumpUntil(const std::function<bool()> &predicate) {
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < 4000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1);
    }
    return predicate();
}
bool saveSolid(const QString &path, QColor color) {
    QImage image(24, 16, QImage::Format_RGB32);
    image.fill(color);
    return image.save(path);
}

void driveFolderPicker(const std::function<void()> &trigger,
                       const std::function<void(QFileDialog &)> &drive) {
    bool seen = false;
    QTimer start;
    start.setSingleShot(true);
    QObject::connect(&start, &QTimer::timeout, &start, [&] {
        if (auto *picker = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
            seen = true;
            drive(*picker);
        }
    });
    QTimer watchdog;
    watchdog.setSingleShot(true);
    QObject::connect(&watchdog, &QTimer::timeout, &watchdog, [] {
        if (auto *dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) dialog->reject();
    });
    start.start(0);
    watchdog.start(6000);
    trigger();
    check(seen && watchdog.isActive(), "export did not complete through its folder picker");
}

void selectFolder(QFileDialog &picker, const QString &folder) {
    picker.setDirectory(folder);
    picker.selectFile(folder);
    QMetaObject::invokeMethod(&picker, "accept", Qt::DirectConnection);
}
}

int main(int argc, char **argv) {
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication application(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir temp;
    if (!temp.isValid()) return 2;
    // Run the full studio in the same portable mode as a standalone download.
    if (!Armistice::Runtime::initialize(QStringLiteral("prism_export_ownership_test"),
                                        temp.path(), true)
        || !Armistice::Runtime::isPortable()
        || Armistice::Runtime::portableDirectory(QStringLiteral("exports"))
            != temp.filePath(QStringLiteral("data/exports"))) {
        qCritical() << "PRISM test runtime isolation failed:" << Armistice::Runtime::error();
        return 2;
    }
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
    const QString sourceFolder = temp.filePath("source_images");
    const QString chosenFolder = temp.filePath("My palette & designer's exports");
    check(QDir().mkpath(sourceFolder) && QDir().mkpath(chosenFolder), "test folders could not be created");
    const QString first = QDir(sourceFolder).filePath("first.png");
    const QString second = QDir(sourceFolder).filePath("second.png");
    check(saveSolid(first, Qt::red) && saveSolid(second, Qt::blue), "fixture images could not be saved");
    QSemaphore started, release;
    std::atomic_bool blockNext{false}, failNext{false};
    prism::PrismStudio studio;
    using Probe = prism::PrismStudioProbe;
    Probe::prepare(studio, [&](const QImage &thumbnail, int k) {
        if (blockNext.exchange(false)) {
            started.release();
            if (!release.tryAcquire(1, 5000)) return std::vector<prism::Swatch>{};
        }
        if (failNext.exchange(false)) return std::vector<prism::Swatch>{};
        return prism::extractPaletteFromThumbnail(thumbnail, k);
    });

    const auto firstEpoch = Probe::request(studio, first);
    check(pumpUntil([&] { return Probe::ready(studio); }), "first palette did not commit");
    check(Probe::color(studio) == QColor(Qt::red), "first palette has wrong pixels");

    auto *swatch = studio.findChild<prism::SwatchRow*>();
    check(swatch && swatch->focusPolicy() == Qt::StrongFocus, "swatch is unreachable from the keyboard");
    if (swatch) {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
        QKeyEvent releaseKey(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
        QApplication::sendEvent(swatch, &press);
        QApplication::sendEvent(swatch, &releaseKey);
        check(QApplication::clipboard()->text() == QStringLiteral("#FF0000"), "keyboard swatch copy lost the exact hex");
    }

    auto *canvas = studio.findChild<prism::PrismCanvas*>();
    studio.resize(1280, 860);
    studio.show();
    QCoreApplication::processEvents();
    const auto artifactVisible = [canvas] {
        return canvas->viewport()->rect().contains(canvas->mapFromScene(canvas->sceneRect()).boundingRect());
    };
    check(artifactVisible(), "standard fit crops the artifact");
    studio.resize(960, 650);
    QCoreApplication::processEvents();
    check(artifactVisible(), "fit mode did not follow the compact viewport");
    const auto fitted = canvas->transform().m11();
    const auto center = canvas->viewport()->rect().center();
    QWheelEvent zoom(center, canvas->viewport()->mapToGlobal(center), {}, {0, 120},
                     Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(canvas->viewport(), &zoom);
    const auto zoomed = canvas->transform().m11();
    check(zoomed > fitted, "wheel zoom did not advance the scale");
    studio.resize(1280, 860);
    QCoreApplication::processEvents();
    check(qFuzzyCompare(zoomed, canvas->transform().m11()), "resizing reset manual zoom");
    Probe::fit(studio);
    check(artifactVisible(), "Fit did not restore the full artifact");

    blockNext.store(true);
    Probe::request(studio, second);
    check(started.tryAcquire(1, 2000), "blocked extraction did not start");
    check(!Probe::ready(studio) && !Probe::enabled(studio), "pending extraction retained export readiness");
    check(!studio.findChild<prism::SwatchRow*>(), "pending extraction left previous swatches active");
    Probe::exportBlocked(studio);

    Probe::request(studio, first);
    Probe::complete(studio, firstEpoch, first);
    check(!Probe::ready(studio), "same path/K ABA accepted a stale generation");
    release.release();
    check(pumpUntil([&] { return Probe::ready(studio); }), "latest extraction did not commit");
    check(Probe::color(studio) == QColor(Qt::red), "superseded worker result replaced current palette");

    // External replacement must not change the source of a K-only request:
    // the cached thumbnail represents the pixels already displayed.
    check(saveSolid(first, Qt::green), "fixture replacement failed");
    Probe::changeK(studio);
    check(!Probe::ready(studio), "K change must revoke export readiness");
    check(pumpUntil([&] { return Probe::ready(studio); }), "K-only extraction did not commit");
    check(Probe::color(studio) == QColor(Qt::red), "K-only extraction decoded changed file bytes");
    Probe::request(studio, first);
    check(pumpUntil([&] { return Probe::ready(studio); }), "same-path reopen did not commit");
    check(Probe::color(studio) == QColor(Qt::green), "same-path reopen reused obsolete thumbnail");

    bool eventRan = false;
    QTimer::singleShot(0, &studio, [&] { eventRan = true; });
    check(Probe::exportNow(studio, temp.filePath("stable")), "stable palette export failed");
    check(!eventRan, "export pumped mutable UI events between its format writers");
    QFile json(temp.filePath("stable/first_PALETTE.json"));
    check(json.open(QIODevice::ReadOnly), "JSON export missing");
    const auto object = QJsonDocument::fromJson(json.readAll()).object();
    const auto colors = object["colors"].toArray();
    check(object["source"].toString() == "first.png" &&
          !colors.isEmpty() && colors.first().toObject()["hex"].toString() == "#00FF00",
          "JSON source and colors do not belong to committed image");
    const QImage sheet(temp.filePath("stable/first_PALETTE.png"));
    check(!sheet.isNull() && sheet.pixelColor(75, 335) == QColor(Qt::green),
          "PNG and JSON exports disagree on committed palette");
    QFile ase(temp.filePath("stable/first_PALETTE.ase"));
    check(ase.open(QIODevice::ReadOnly) && ase.read(4) == "ASEF", "ASE export missing or malformed");

    const auto noPaletteFiles = [](const QString &folder) {
        return QDir(folder).entryList({QStringLiteral("*_PALETTE.*")}, QDir::Files).isEmpty();
    };
    const auto startsAtSource = [&](QFileDialog &picker) {
        check(picker.directory().absolutePath() == QDir(sourceFolder).absolutePath(),
              "export picker did not start in the source image's folder");
    };
    driveFolderPicker([&] { Probe::clickExport(studio); }, [&](QFileDialog &picker) {
        startsAtSource(picker);
        picker.reject();
    });
    check(noPaletteFiles(sourceFolder) && noPaletteFiles(chosenFolder), "cancelling created palette files");

    driveFolderPicker([&] { Probe::clickExport(studio); }, [&](QFileDialog &picker) {
        Probe::request(studio, second);
        check(pumpUntil([&] { return Probe::ready(studio); }), "changed palette did not finish while picker was open");
        selectFolder(picker, chosenFolder);
    });
    check(noPaletteFiles(chosenFolder), "accepting after a palette change wrote the wrong export");

    driveFolderPicker([&] { Probe::exportShortcut(studio); }, [&](QFileDialog &picker) {
        startsAtSource(picker);
        selectFolder(picker, chosenFolder);
    });
    const auto exported = QDir(chosenFolder).entryList({QStringLiteral("*_PALETTE.*")}, QDir::Files);
    check(exported == QStringList({"second_PALETTE.ase", "second_PALETTE.json", "second_PALETTE.png"}),
          "chosen folder did not receive all three exports for the visible image");
    check(Probe::showsExportFolder(studio, chosenFolder), "export result omitted the chosen folder");

    const QString protectedPath = QDir(chosenFolder).filePath(QStringLiteral("second_PALETTE.json"));
    QFile existing(protectedPath);
    if (existing.open(QIODevice::WriteOnly)) {
        check(existing.write("keep existing palette") == 21, "replacement fixture could not be written");
        existing.close();
    } else {
        check(false, "replacement fixture could not be opened");
    }
    bool overwriteAsked = false;
    driveFolderPicker([&] { Probe::exportShortcut(studio); }, [&](QFileDialog &picker) {
        startsAtSource(picker);
        selectFolder(picker, chosenFolder);
        QTimer::singleShot(0, &studio, [&] {
            if (auto *warning = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                overwriteAsked = true;
                warning->reject();
            }
        });
    });
    check(overwriteAsked && existing.open(QIODevice::ReadOnly) && existing.readAll() == "keep existing palette",
          "cancelling overwrite changed an existing palette export");
    existing.close();

    failNext.store(true);
    Probe::changeK(studio);
    check(pumpUntil([&] { return Probe::failed(studio); }), "failed extraction did not complete");
    check(!Probe::ready(studio), "failed extraction retained committed result");
    Probe::request(studio, temp.filePath("missing.png"));
    Probe::exportBlocked(studio);
    check(!Probe::ready(studio) && noPaletteFiles(sourceFolder),
          "decode failure retained committed export");
    auto *pixmap = qgraphicsitem_cast<QGraphicsPixmapItem*>(canvas->scene()->items().value(0));
    check(pixmap && pixmap->pixmap().isNull(), "decode failure retained the previous artifact preview");

    const QString longName = QStringLiteral("Long_Palette_Artifact_Reference_")
        .repeated(3) + QStringLiteral(".png");
    const QString longPath = temp.filePath(longName);
    check(saveSolid(longPath, Qt::blue), "long-name fixture could not be saved");
    Probe::request(studio, longPath);
    check(pumpUntil([&] { return Probe::ready(studio); }), "long-name fixture did not recover from a bad image");
    auto *filename = studio.findChild<QLabel*>(QStringLiteral("prismArtifactName"));
    check(filename && filename->accessibleName() == longName && filename->toolTip().contains(longName)
              && filename->text().contains(QChar(0x2026)) && filename->text().endsWith(QStringLiteral(".png")),
          "long artifact filename was not elided with full accessible metadata");
    release.release();
    if (!failures) qInfo() << "PRISM export ownership and thumbnail reuse: PASS";
    return failures ? 1 : 0;
}
