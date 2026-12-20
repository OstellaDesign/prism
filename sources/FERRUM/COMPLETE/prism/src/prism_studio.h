/*
 * prism_studio.h -- Main window for Prism.
 *
 * Left: zoomable artifact canvas. Right: source navigation and extracted
 * swatches. The keyboard can cycle images, adjust the color count, and
 * copy or export the palette.
 *
 * ARMISTICE Protocol // PRISMA // THE PRISM
 */

#pragma once

#include <QFrame>
#include <QLabel>
#include <QMainWindow>
#include <QMutex>
#include <QPushButton>
#include <QScrollArea>
#include <QStringList>
#include <QThread>
#include <QVBoxLayout>
#include <QWaitCondition>
#include <functional>
#include <memory>

#include "armistice/armistice_chrome.h"
#include "armistice/armistice_widgets.h"
#include "prism_engine.h"

namespace prism {

class PrismCanvas;
class PrismArtifactLabel;
class PrismPaletteStrip;

class SwatchRow : public QPushButton {
    Q_OBJECT
public:
    SwatchRow(const QString &hex, const QString &pctText, const QColor &focusColor,
              QWidget *parent = nullptr);

signals:
    void hexCopied(const QString &hex);

private:
    QString m_hex;
};

/* Background worker: run extractPalette off the UI thread. */
class PrismWorker : public QThread {
    Q_OBJECT
public:
    explicit PrismWorker(QObject *parent = nullptr);
    ~PrismWorker() override;

    void requestExtract(const QString &path, const QImage &thumbnail, int k,
                        quint64 generation);
    void shutdown();
    void cancelPending();

signals:
    void extracted(QString path, int k, quint64 generation, std::vector<Swatch> palette);

protected:
    void run() override;

private:
    friend struct PrismStudioProbe;
    using Extractor = std::function<std::vector<Swatch>(const QImage&, int)>;
    Extractor m_extractor = extractPaletteFromThumbnail;
    QMutex         m_mutex;
    QWaitCondition m_cond;
    QString        m_pendingPath;
    QImage         m_pendingThumbnail;
    quint64        m_pendingGeneration = 0;
    int            m_pendingK  = 6;
    bool           m_hasPending = false;
    bool           m_running   = true;
};

class PrismStudio : public QMainWindow {
    Q_OBJECT
public:
    explicit PrismStudio(QWidget *parent = nullptr);
    ~PrismStudio() override;

    void keyPressEvent(QKeyEvent *ev) override;

protected:
    void dragEnterEvent(QDragEnterEvent *ev) override;
    void dropEvent(QDropEvent *ev) override;

private slots:
    void onOpen();
    void onPrev();
    void onNext();
    void onExport();
    void onExtracted(QString path, int k, quint64 generation, std::vector<Swatch> palette);

private:
    friend struct PrismStudioProbe;
    struct CommittedPalette {
        QString path;
        int k;
        quint64 generation;
        std::vector<Swatch> palette;
    };
    bool exportReady() const;
    bool exportToDirectory(const QString &directory);
    void setStatus(const QString &message, const QString &exportDirectory = {});
    static constexpr const char *IDENTITY_LAT = "PRISMA";

    void buildSidebar(QVBoxLayout *lay, const QColor &accent);
    void openArtifacts(const QStringList &paths);
    void loadImage(const QString &path, bool skipPixmap = false);
    void rebuildSwatches(const std::vector<Swatch> &palette);
    void refreshControls();
    void changeColorCount(int delta);

    ArmisticeTitleBar *m_titleBar = nullptr;
    PrismCanvas       *m_canvas   = nullptr;

    QLabel      *m_statusLabel  = nullptr;
    PrismArtifactLabel *m_artifactLabel = nullptr;
    QLabel      *m_positionLabel = nullptr;
    QLabel      *m_countLabel  = nullptr;
    QLabel      *m_dimensionsLabel = nullptr;
    QLabel      *m_zoomLabel = nullptr;
    QWidget     *m_navHost = nullptr;
    QScrollArea *m_swatchScroll = nullptr;
    QWidget     *m_swatchHost   = nullptr;
    QVBoxLayout *m_swatchLayout = nullptr;
    PrismPaletteStrip *m_paletteStrip = nullptr;
    QPushButton *m_prevBtn      = nullptr;
    QPushButton *m_nextBtn      = nullptr;
    QPushButton *m_fewerBtn     = nullptr;
    QPushButton *m_moreBtn      = nullptr;
    QPushButton *m_fitBtn       = nullptr;
    QPushButton *m_openBtn      = nullptr;
    QPushButton *m_exportBtn    = nullptr;
    QColor       m_focusColor;

    QStringList          m_playlist;
    int                  m_index        = 0;
    int                  m_k            = 6;
    bool                 m_extracting = false;
    quint64              m_requestGeneration = 0;
    QString              m_sourcePath;
    QImage               m_sourceThumbnail;
    std::shared_ptr<const CommittedPalette> m_committedPalette;

    PrismWorker *m_worker = nullptr;
};

} // namespace prism
