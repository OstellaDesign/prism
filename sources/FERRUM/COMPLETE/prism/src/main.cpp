/*
 * PRISM C++ EDITION -- Entry Point
 * Aesthetic extractor: k-means palette extraction from images, with
 * three export formats (PNG spec sheet, ASE binary, JSON). Drag-and-
 * drop or file-dialog ingest, ±1 cluster count via ↑/↓, swatch rows
 * copy their hex to the clipboard on click.
 *
 * ARMISTICE Protocol // PRISMA // THE PRISM
 * AUTHOR: Star Seeker
 */

#include <QApplication>
#include <QDebug>
#include "armistice/armistice_runtime.h"

#ifdef QT_STATICPLUGIN
#include <QtPlugin>
Q_IMPORT_PLUGIN(QWindowsIntegrationPlugin)
Q_IMPORT_PLUGIN(QModernWindowsStylePlugin)
Q_IMPORT_PLUGIN(QICOPlugin)
Q_IMPORT_PLUGIN(QJpegPlugin)
#endif

#include "armistice/armistice_launcher.h"
#include "armistice/armistice_logging.h"
#include "armistice/armistice_theme.h"
#include "prism_engine.h"
#include "prism_studio.h"

class PrismLauncher : public ArmisticeLauncher {
public:
    PrismLauncher() : ArmisticeLauncher(
        "ARMISTICE // PRISM",
        "OPTICS EXTRACTOR v5",
        "PRISMA",
        "[1] SPLIT THE LIGHT"
    ) {}

    void launchAction() override {
        emit launched(QString());
        close();
    }
};

int main(int argc, char *argv[]) {
    QApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QApplication app(argc, argv);
    app.setApplicationName("Prism");
    app.setOrganizationName("Armistice");
    if (!Armistice::Runtime::initialize(QStringLiteral("prism"))) {
        qCritical().noquote() << Armistice::Runtime::error();
        return 2;
    }
    app.setStyleSheet(Armistice::mundaneCss());
    Armistice::Logger::init("PRISM");

    /* Register metatypes for cross-thread signal payloads. Without this
       the worker's `extracted(...)` signal silently drops a Swatch-vector
       argument when crossing the queue boundary. */
    qRegisterMetaType<prism::Swatch>("prism::Swatch");
    qRegisterMetaType<std::vector<prism::Swatch>>("std::vector<prism::Swatch>");

    auto *launcher = new PrismLauncher;
    QObject::connect(launcher, &ArmisticeLauncher::launched,
                     [](const QString &) {
        auto *studio = new prism::PrismStudio;
        studio->show();
    });
    launcher->show();

    return app.exec();
}
