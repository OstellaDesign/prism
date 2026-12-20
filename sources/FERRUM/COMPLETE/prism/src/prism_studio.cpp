/*
 * prism_studio.cpp -- Implementation.
 *
 * ARMISTICE Protocol // PRISMA // THE PRISM
 */

#include "prism_studio.h"
#include "armistice/armistice_export_notice.h"

#include "armistice/armistice_anim.h"
#include "armistice/armistice_bootstrap.h"
#include "armistice/armistice_theme.h"
#include "prism_canvas.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace prism {

using Armistice::ArmisticeIdentityHeader;
using Armistice::Palette;
using Armistice::toHex;

namespace {
constexpr int kMinimumColors = 3;
constexpr int kMaximumColors = 24;
constexpr int kControlHeight = 32;

QString actionStyle(const QColor &focus, bool emphasis = false) {
    return QStringLiteral(
        "QPushButton { font-family:'Inter','Segoe UI'; font-size:13px; font-weight:600; "
        "color:#E6E9F1; background:%1; border:1px solid %2; border-radius:4px; padding:0 8px; }"
        "QPushButton:hover { background:#272C3B; } QPushButton:pressed { background:#303C59; }"
        "QPushButton:focus { border-color:%3; }"
        "QPushButton:disabled { color:#828796; border-color:#353743; background:#14151A; }")
        .arg(emphasis ? QStringLiteral("#232B42") : QStringLiteral("#181A21"),
             emphasis ? toHex(focus) : QStringLiteral("#525761"), toHex(focus.lighter(134)));
}

constexpr auto kMonoText =
    "font-family:'JetBrains Mono','Consolas',monospace; font-size:12px; color:#B5BBC8; background:transparent;";
} // namespace

class PrismArtifactLabel : public QLabel {
public:
    explicit PrismArtifactLabel(QWidget *parent = nullptr) : QLabel(parent) {
        setObjectName(QStringLiteral("prismArtifactName"));
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

    void setPath(const QString &path) {
        m_filename = QFileInfo(path).fileName();
        setVisible(!m_filename.isEmpty());
        setAccessibleName(m_filename);
        setToolTip(path.isEmpty() ? QString() : QStringLiteral("<span>%1</span>").arg(path.toHtmlEscaped()));
        updateText();
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QLabel::resizeEvent(event);
        updateText();
    }

private:
    void updateText() {
        setText(fontMetrics().elidedText(m_filename, Qt::ElideMiddle, contentsRect().width()));
    }

    QString m_filename;
};

class PrismPaletteStrip : public QWidget {
public:
    explicit PrismPaletteStrip(QWidget *parent = nullptr) : QWidget(parent) {
        setFixedHeight(12);
        setAccessibleName(QStringLiteral("Palette proportions"));
        setToolTip(QStringLiteral("Relative image coverage of the extracted colors."));
    }

    void setSwatches(const std::vector<Swatch> &swatches) {
        m_swatches = swatches;
        setVisible(!m_swatches.empty());
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        if (m_swatches.empty()) return;
        QPainter painter(this);
        qreal edge = 0.0;
        for (auto it = m_swatches.begin(); it != m_swatches.end(); ++it) {
            const qreal next = std::next(it) == m_swatches.end() ? width()
                : qMin(qreal(width()), edge + it->weight * width());
            painter.fillRect(QRectF(edge, 0, next - edge, height()), it->color);
            edge = next;
        }
        painter.setPen(QColor("#6C6E7A"));
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }

private:
    std::vector<Swatch> m_swatches;
};

SwatchRow::SwatchRow(const QString &hex, const QString &pctText,
                     const QColor &focusColor, QWidget *parent)
    : QPushButton(parent), m_hex(hex) {
    setFixedHeight(kControlHeight);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setStyleSheet(actionStyle(focusColor) + QStringLiteral(
        "QPushButton { background:#131419; border-color:#32343E; padding:0; }"));
    setAccessibleName(QStringLiteral("Copy %1").arg(hex));
    setAccessibleDescription(QStringLiteral("Image coverage: %1").arg(pctText));
    setToolTip(accessibleName());

    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(8, 0, 8, 0);
    lay->setSpacing(8);

    auto *chip = new QFrame;
    chip->setFixedSize(36, 18);
    chip->setAttribute(Qt::WA_TransparentForMouseEvents);
    chip->setStyleSheet(QStringLiteral(
        "background:%1; border:1px solid rgba(218,225,239,90); border-radius:2px;").arg(hex));
    lay->addWidget(chip, 0, Qt::AlignVCenter);

    auto *lblHex = new QLabel(hex);
    lblHex->setAttribute(Qt::WA_TransparentForMouseEvents);
    lblHex->setStyleSheet(QString::fromLatin1(kMonoText) + " color:#E6E9F1;");
    lay->addWidget(lblHex, 1);

    auto *lblPct = new QLabel(pctText);
    lblPct->setAttribute(Qt::WA_TransparentForMouseEvents);
    lblPct->setStyleSheet(QString::fromLatin1(kMonoText));
    lblPct->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    lay->addWidget(lblPct, 0);
    connect(this, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(m_hex);
        emit hexCopied(m_hex);
    });
}

/* ── PrismWorker ────────────────────────────────────────────────────── */

PrismWorker::PrismWorker(QObject *parent) : QThread(parent) {}

PrismWorker::~PrismWorker() {
    shutdown();
    wait();
}

void PrismWorker::requestExtract(const QString &path, const QImage &thumbnail,
                                int k, quint64 generation) {
    QMutexLocker lock(&m_mutex);
    m_pendingPath = path;
    m_pendingThumbnail = thumbnail;
    m_pendingGeneration = generation;
    m_pendingK    = k;
    m_hasPending  = true;
    m_cond.wakeOne();
}

void PrismWorker::cancelPending() {
    QMutexLocker lock(&m_mutex);
    m_hasPending = false;
    m_pendingThumbnail = {};
}

void PrismWorker::shutdown() {
    QMutexLocker lock(&m_mutex);
    m_running = false;
    m_cond.wakeAll();
}

void PrismWorker::run() {
    for (;;) {
        QString path;
        int k = 6;
        QImage thumbnail;
        quint64 generation = 0;
        Extractor extractor;
        {
            QMutexLocker lock(&m_mutex);
            while (m_running && !m_hasPending) m_cond.wait(&m_mutex);
            if (!m_running) return;
            path = m_pendingPath;
            k = m_pendingK;
            thumbnail = m_pendingThumbnail;
            generation = m_pendingGeneration;
            extractor = m_extractor;
            m_hasPending = false;
        }
        auto palette = extractor(thumbnail, k);
        emit extracted(path, k, generation, palette);
    }
}

/* ── PrismStudio ────────────────────────────────────────────────────── */

PrismStudio::PrismStudio(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("PRISM // The Prism");
    applyWindowPreset(this, WindowPreset::Compact);
    setAcceptDrops(true);
    armisticeFramelessSetup(this);
    setStatusBar(nullptr);
    /* QA-swarm fix: free the studio (and join its worker thread via
       ~PrismStudio) on close instead of leaking the window + a thread
       blocked in m_cond.wait until process exit. The destructor's
       shutdown()+wait() makes this safe — the worker is joined before
       the heap allocation is freed. */
    setAttribute(Qt::WA_DeleteOnClose, true);

    auto *container = new QWidget;
    container->setObjectName(QStringLiteral("prismSurface"));
    setCentralWidget(container);
    auto *rootLayout = new QVBoxLayout(container);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_titleBar = new ArmisticeTitleBar(this, "PRISM", IDENTITY_LAT);
    rootLayout->addWidget(m_titleBar);
    connect(m_titleBar, &ArmisticeTitleBar::minimizeClicked, this, [this]() {
        ArmisticeAnim::minimize(this);
    });
    connect(m_titleBar, &ArmisticeTitleBar::maximizeClicked, this, [this]() {
        if (isMaximized()) ArmisticeAnim::unmaximize(this);
        else               ArmisticeAnim::maximize(this);
    });
    connect(m_titleBar, &ArmisticeTitleBar::closeClicked, this, [this]() {
        ArmisticeAnim::closeFade(this);   // fade-to-void, mirror of minimize
    });

    auto *content = new QWidget;
    auto *contentLayout = new QHBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    rootLayout->addWidget(content, 1);

    const auto [accent, blue] = Armistice::identityColors(IDENTITY_LAT);
    m_focusColor = blue;

    auto *stage = new QWidget;
    auto *stageLayout = new QVBoxLayout(stage);
    stageLayout->setContentsMargins(0, 0, 0, 0);
    stageLayout->setSpacing(0);
    m_canvas = new PrismCanvas;
    stageLayout->addWidget(m_canvas, 1);
    contentLayout->addWidget(stage, 1);

    auto *canvasControls = new QFrame;
    canvasControls->setObjectName(QStringLiteral("prismCanvasControls"));
    canvasControls->setStyleSheet(QStringLiteral(
        "QFrame#prismCanvasControls {background:#111218; border-top:1px solid #2C2F3A;}"));
    auto *canvasControlsLayout = new QHBoxLayout(canvasControls);
    canvasControlsLayout->setContentsMargins(16, 6, 16, 6);
    canvasControlsLayout->setSpacing(10);
    m_dimensionsLabel = new QLabel;
    m_dimensionsLabel->setStyleSheet(QString::fromLatin1(kMonoText));
    canvasControlsLayout->addWidget(m_dimensionsLabel);
    canvasControlsLayout->addStretch(1);
    m_zoomLabel = new QLabel;
    m_zoomLabel->setStyleSheet(QString::fromLatin1(kMonoText));
    canvasControlsLayout->addWidget(m_zoomLabel);
    m_fitBtn = new QPushButton(QStringLiteral("Fit"));
    m_fitBtn->setFixedHeight(kControlHeight);
    m_fitBtn->setStyleSheet(actionStyle(blue));
    m_fitBtn->setToolTip(QStringLiteral("Fit the artifact to the preview"));
    m_fitBtn->setEnabled(false);
    connect(m_fitBtn, &QPushButton::clicked, m_canvas, &PrismCanvas::fitToView);
    connect(m_canvas, &PrismCanvas::zoomChanged, this, [this](int percent) {
        m_zoomLabel->setText(percent > 0 ? QStringLiteral("%1%").arg(percent) : QString());
        m_zoomLabel->setAccessibleName(percent > 0 ? QStringLiteral("Zoom %1 percent").arg(percent) : QString());
        m_fitBtn->setEnabled(percent > 0);
    });
    canvasControlsLayout->addWidget(m_fitBtn);
    stageLayout->addWidget(canvasControls);

    auto *sidebar = new ArmisticeSidebar(IDENTITY_LAT, 288);
    sidebar->setObjectName(QStringLiteral("prismRail"));
    sidebar->setStyleSheet(QStringLiteral(
        "QFrame#prismRail { background:qlineargradient(x1:0,y1:0,x2:0,y2:1,"
        "stop:0 %1,stop:0.58 #101116,stop:1 #0B0B0F); border:none; border-left:1px solid #353A4A; }")
        .arg(toHex(Armistice::blend(QColor("#111116"), blue, .10))));
    auto *sideLayout = sidebar->contentLayout();
    sideLayout->setSpacing(8);
    contentLayout->addWidget(sidebar);
    buildSidebar(sideLayout, accent);

    container->setStyleSheet(QStringLiteral("QWidget#prismSurface { background:%1; }")
                             .arg(toHex(Palette::STYGIAN)));

    m_worker = new PrismWorker(this);
    connect(m_worker, &PrismWorker::extracted,
            this, &PrismStudio::onExtracted, Qt::QueuedConnection);
    m_worker->start();

    refreshControls();
#if ARMISTICE_QA_HOOKS
    if (qEnvironmentVariableIsSet("ARMISTICE_AUTO_GRAB")) {
        const QString fixture = qEnvironmentVariable("ARMISTICE_PRISM_PREVIEW_INPUT");
        if (QFileInfo(fixture).isFile()) openArtifacts({fixture});
    }
#endif

}

PrismStudio::~PrismStudio() {
    if (m_worker) { m_worker->shutdown(); m_worker->wait(); }
}

void PrismStudio::buildSidebar(QVBoxLayout *lay, const QColor &accent) {
    lay->addWidget(new ArmisticeIdentityHeader("PRISM", IDENTITY_LAT));

    auto makeAction = [&](const QString &text, const QString &hint, bool emphasis = false) {
        auto *action = new QPushButton(text);
        action->setFixedHeight(kControlHeight);
        action->setStyleSheet(actionStyle(m_focusColor, emphasis));
        action->setToolTip(hint);
        action->setCursor(Qt::PointingHandCursor);
        return action;
    };
    auto makeStep = [&](const QString &glyph, const QString &name, const QString &hint) {
        auto *action = makeAction(glyph, hint);
        action->setAccessibleName(name);
        action->setFixedWidth(kControlHeight);
        return action;
    };

    m_openBtn = makeAction(QStringLiteral("Open images…"), QStringLiteral("Open one or more images (O)"));
    connect(m_openBtn, &QPushButton::clicked, this, &PrismStudio::onOpen);
    lay->addWidget(m_openBtn);

    m_artifactLabel = new PrismArtifactLabel;
    m_artifactLabel->setStyleSheet(QStringLiteral("font-family:'Inter','Segoe UI'; font-size:13px; color:%1; background:transparent;")
                                   .arg(toHex(accent)));
    lay->addWidget(m_artifactLabel);

    m_navHost = new QWidget;
    auto *navRow = new QHBoxLayout(m_navHost);
    navRow->setContentsMargins(0, 0, 0, 0);
    navRow->setSpacing(6);
    m_prevBtn = makeStep(QStringLiteral("‹"), QStringLiteral("Previous image"), QStringLiteral("Previous image (Left arrow)"));
    m_nextBtn = makeStep(QStringLiteral("›"), QStringLiteral("Next image"), QStringLiteral("Next image (Right arrow)"));
    m_positionLabel = new QLabel;
    m_positionLabel->setAlignment(Qt::AlignCenter);
    m_positionLabel->setStyleSheet(QString::fromLatin1(kMonoText));
    navRow->addWidget(m_prevBtn);
    navRow->addWidget(m_positionLabel, 1);
    navRow->addWidget(m_nextBtn);
    connect(m_prevBtn, &QPushButton::clicked, this, &PrismStudio::onPrev);
    connect(m_nextBtn, &QPushButton::clicked, this, &PrismStudio::onNext);
    lay->addWidget(m_navHost);

    auto *paletteRow = new QHBoxLayout;
    paletteRow->setSpacing(6);
    auto *paletteLabel = new QLabel(QStringLiteral("Palette"));
    paletteLabel->setStyleSheet(QStringLiteral(
        "font-family:'Inter','Segoe UI'; font-size:13px; font-weight:600; color:#E6E9F1; background:transparent;"));
    m_fewerBtn = makeStep(QStringLiteral("−"), QStringLiteral("Fewer colors"), QStringLiteral("Extract one fewer color (Down arrow)"));
    m_moreBtn = makeStep(QStringLiteral("+"), QStringLiteral("More colors"), QStringLiteral("Extract one more color (Up arrow)"));
    m_countLabel = new QLabel;
    m_countLabel->setStyleSheet(QString::fromLatin1(kMonoText));
    m_countLabel->setAlignment(Qt::AlignCenter);
    m_countLabel->setMinimumWidth(20);
    paletteRow->addWidget(paletteLabel, 1);
    paletteRow->addWidget(m_fewerBtn);
    paletteRow->addWidget(m_countLabel);
    paletteRow->addWidget(m_moreBtn);
    connect(m_fewerBtn, &QPushButton::clicked, this, [this] { changeColorCount(-1); });
    connect(m_moreBtn, &QPushButton::clicked, this, [this] { changeColorCount(1); });
    lay->addLayout(paletteRow);

    m_paletteStrip = new PrismPaletteStrip;
    m_paletteStrip->hide();
    lay->addWidget(m_paletteStrip);

    m_swatchScroll = new QScrollArea;
    m_swatchScroll->setWidgetResizable(true);
    m_swatchScroll->setFrameShape(QFrame::NoFrame);
    m_swatchScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_swatchScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_swatchScroll->setStyleSheet("QScrollArea { background: transparent; border: none; } "
                                  + Armistice::scrollBarCss());

    m_swatchHost = new QWidget;
    m_swatchHost->setStyleSheet("background: transparent; border: none;");
    m_swatchLayout = new QVBoxLayout(m_swatchHost);
    m_swatchLayout->setContentsMargins(0, 0, 0, 0);
    m_swatchLayout->setSpacing(4);
    m_swatchLayout->addStretch();
    m_swatchScroll->setWidget(m_swatchHost);
    m_swatchScroll->setMinimumHeight(104);
    lay->addWidget(m_swatchScroll, 1);

    m_exportBtn = makeAction(QStringLiteral("Export palette…"), QStringLiteral("Choose a folder for the PNG spec sheet, ASE swatches and JSON (E)"), true);
    m_exportBtn->setEnabled(false);
    connect(m_exportBtn, &QPushButton::clicked, this, &PrismStudio::onExport);
    lay->addWidget(m_exportBtn);
    m_statusLabel = new QLabel;
    m_statusLabel->setTextFormat(Qt::PlainText);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setOpenExternalLinks(false);
    m_statusLabel->setStyleSheet(QString::fromLatin1(kMonoText));
    m_statusLabel->setMinimumHeight(18);
    m_statusLabel->setAccessibleName(QStringLiteral("Palette status"));
    connect(m_statusLabel, &QLabel::linkActivated, this, [this](const QString &link) {
        const QUrl url = QUrl::fromEncoded(link.toUtf8());
        if (!url.isLocalFile() || !QFileInfo(url.toLocalFile()).isDir()
            || !QDesktopServices::openUrl(url)) {
            setStatus(QStringLiteral("Could not open the export folder."));
        }
    });
    lay->addWidget(m_statusLabel);
}

void PrismStudio::dragEnterEvent(QDragEnterEvent *ev) {
    if (ev->mimeData()->hasUrls()) ev->acceptProposedAction();
    else                           ev->ignore();
}

void PrismStudio::dropEvent(QDropEvent *ev) {
    QStringList files;
    for (const QUrl &u : ev->mimeData()->urls()) {
        const QString p = u.toLocalFile();
        if (!p.isEmpty() && QFileInfo::exists(p)) files << p;
    }
    if (!files.isEmpty()) {
        openArtifacts(files);
        ev->acceptProposedAction();
    }
}

void PrismStudio::onOpen() {
    const QStringList files = QFileDialog::getOpenFileNames(
        this, "PRISM // SELECT ARTIFACTS", QString(),
        "Images (*.png *.jpg *.jpeg *.webp *.bmp *.tif *.tiff)");
    openArtifacts(files);
}

void PrismStudio::openArtifacts(const QStringList &paths) {
    if (paths.isEmpty()) return;
    m_playlist = paths;
    m_index = 0;
    loadImage(m_playlist[m_index]);
}

void PrismStudio::onPrev() {
    if (!m_playlist.isEmpty() && m_index > 0) {
        m_index--;
        loadImage(m_playlist[m_index]);
    }
}

void PrismStudio::onNext() {
    if (!m_playlist.isEmpty() && m_index < m_playlist.size() - 1) {
        m_index++;
        loadImage(m_playlist[m_index]);
    }
}

void PrismStudio::loadImage(const QString &path, bool skipPixmap) {
    m_extracting = false;
    ++m_requestGeneration;
    m_committedPalette.reset();
    m_exportBtn->setEnabled(false);
    rebuildSwatches({});
    if (!skipPixmap) {
        const QImage source(path);
        m_sourcePath = path;
        m_sourceThumbnail = makePaletteThumbnail(source);
        if (source.isNull() || m_sourceThumbnail.isNull()) {
            m_canvas->setPixmap({});
            m_dimensionsLabel->clear();
            setStatus(QStringLiteral("This image could not be opened."));
            refreshControls();
            return;
        }
        m_canvas->setPixmap(QPixmap::fromImage(source));
        m_dimensionsLabel->setText(QStringLiteral("%1 × %2 px").arg(source.width()).arg(source.height()));
    }
    refreshControls();
    if (m_sourcePath != path || m_sourceThumbnail.isNull()) return;

    setStatus(QStringLiteral("Extracting palette…"));
    m_extracting = true;
    m_worker->requestExtract(path, m_sourceThumbnail, m_k, m_requestGeneration);
}

void PrismStudio::refreshControls() {
    m_navHost->setVisible(m_playlist.size() > 1);
    m_prevBtn->setEnabled(m_index > 0);
    m_nextBtn->setEnabled(m_index + 1 < m_playlist.size());
    m_positionLabel->setText(QStringLiteral("%1 / %2").arg(m_index + 1).arg(m_playlist.size()));
    m_countLabel->setText(QString::number(m_k));
    m_countLabel->setAccessibleName(QStringLiteral("Requested colors: %1").arg(m_k));
    const bool haveImage = !m_sourceThumbnail.isNull();
    m_fewerBtn->setEnabled(haveImage && m_k > kMinimumColors);
    m_moreBtn->setEnabled(haveImage && m_k < kMaximumColors);
    m_artifactLabel->setPath(m_sourcePath);
}

void PrismStudio::changeColorCount(int delta) {
    if (m_sourceThumbnail.isNull() || m_playlist.isEmpty()) return;
    const int requested = qBound(kMinimumColors, m_k + delta, kMaximumColors);
    if (requested == m_k) return;
    m_k = requested;
    loadImage(m_playlist[m_index], /*skipPixmap=*/true);
}

void PrismStudio::onExtracted(QString path, int k, quint64 generation,
                              std::vector<Swatch> palette) {
    // The epoch also rejects A -> B -> A and K changes that return to old K.
    if (generation != m_requestGeneration ||
        path != m_playlist.value(m_index) || k != m_k) return;
    m_extracting = false;
    if (palette.empty()) {
        m_committedPalette.reset();
        setStatus(QStringLiteral("Palette extraction failed."));
        m_exportBtn->setEnabled(false);
        rebuildSwatches({});
        return;
    }
    m_committedPalette = std::make_shared<const CommittedPalette>(
        CommittedPalette{path, k, generation, palette});
    rebuildSwatches(palette);
    m_exportBtn->setEnabled(true);
    setStatus(palette.size() == 1 ? QStringLiteral("1 color extracted.")
        : QStringLiteral("%1 colors extracted.").arg(palette.size()));
}

void PrismStudio::rebuildSwatches(const std::vector<Swatch> &palette) {
    m_paletteStrip->setSwatches(palette);
    while (m_swatchLayout->count() > 0) {
        QLayoutItem *item = m_swatchLayout->takeAt(0);
        if (QWidget *w = item->widget()) { w->setParent(nullptr); w->deleteLater(); }
        delete item;
    }

    for (const Swatch &s : palette) {
        const QString hex = QString::asprintf("#%02X%02X%02X",
                                              s.color.red(), s.color.green(), s.color.blue());
        const double coverage = s.weight * 100.0;
        const QString pct = coverage > 0 && coverage < 0.1 ? QStringLiteral("<0.1%")
            : QStringLiteral("%1%").arg(coverage, 0, 'f', 1);
        auto *row = new SwatchRow(hex, pct, m_focusColor, m_swatchHost);
        connect(row, &SwatchRow::hexCopied, this, [this](const QString &copied) {
            const QString notice = QStringLiteral("Copied %1.").arg(copied);
            setStatus(notice);
            QTimer::singleShot(1400, this, [this, notice] {
                if (m_statusLabel->text() == notice) m_statusLabel->clear();
            });
        });
        m_swatchLayout->addWidget(row);
    }
    m_swatchLayout->addStretch();
    m_swatchScroll->verticalScrollBar()->setValue(0);
}

void PrismStudio::onExport() {
    if (!exportReady()) return;
    const auto requested = m_committedPalette;
    const QString sourceFolder = QFileInfo(requested->path).absolutePath();
    const QString directory = QFileDialog::getExistingDirectory(this, QStringLiteral("Export palette to folder"),
        QFileInfo(sourceFolder).isDir() ? sourceFolder : QDir::homePath(), QFileDialog::ShowDirsOnly);
    if (directory.isEmpty()) return;

    const QStringList extensions{QStringLiteral("png"), QStringLiteral("ase"), QStringLiteral("json")};
    const bool replacing = std::any_of(extensions.cbegin(), extensions.cend(), [&](const QString &extension) {
        return QFileInfo(paletteExportPath(requested->path, directory, extension)).exists();
    });
    if (replacing && requested == m_committedPalette && exportReady()) {
        QMessageBox warning(QMessageBox::Question, QStringLiteral("Replace palette files?"),
            QStringLiteral("This folder already contains a palette export for this image."),
            QMessageBox::Cancel, this);
        auto *replace = warning.addButton(QStringLiteral("Replace"), QMessageBox::AcceptRole);
        warning.setDefaultButton(QMessageBox::Cancel);
        warning.exec();
        if (warning.clickedButton() != replace) return;
    }

    if (requested != m_committedPalette || !exportReady()) {
        setStatus(QStringLiteral("The palette changed. Choose Export palette again."));
        return;
    }
    exportToDirectory(directory);
}

bool PrismStudio::exportReady() const {
    return m_committedPalette && !m_committedPalette->palette.empty() &&
           m_committedPalette->generation == m_requestGeneration &&
           m_committedPalette->path == m_playlist.value(m_index) &&
           m_committedPalette->k == m_k;
}

bool PrismStudio::exportToDirectory(const QString &outDir) {
    if (!exportReady()) return false;
    if (outDir.isEmpty()) {
        setStatus(QStringLiteral("Export folder unavailable."));
        return false;
    }
    const auto snapshot = m_committedPalette;
    const auto &sourcePath = snapshot->path;
    const auto &palette = snapshot->palette;
    setStatus(QStringLiteral("Exporting palette…"));

    /* QA-swarm fix: the engine returns an empty path on any failure
       (unwritable outDir, full disk, locked file). Honor those returns
       instead of unconditionally claiming success — a silent partial or
       total write failure must not read as EXPORT COMPLETE. */
    const bool okPng  = !exportSpecSheet(palette, sourcePath, outDir).isEmpty();
    const bool okAse  = !exportASE      (palette, sourcePath, outDir).isEmpty();
    const bool okJson = !exportJSON     (palette, sourcePath, outDir).isEmpty();

    if (okPng && okAse && okJson) {
        setStatus(QStringLiteral("Saved PNG, ASE and JSON."), outDir);
    } else if (!okPng && !okAse && !okJson) {
        setStatus(QStringLiteral("Export failed. Check the destination."));
    } else {
        QStringList saved;
        if (okPng) saved << QStringLiteral("PNG");
        if (okAse) saved << QStringLiteral("ASE");
        if (okJson) saved << QStringLiteral("JSON");
        setStatus(QStringLiteral("Partial export. Saved %1.").arg(saved.join(QStringLiteral(", "))), outDir);
    }
    return okPng && okAse && okJson;
}

void PrismStudio::setStatus(const QString &message, const QString &exportDirectory) {
    const bool linked = !exportDirectory.isEmpty();
    m_statusLabel->setTextFormat(linked ? Qt::RichText : Qt::PlainText);
    m_statusLabel->setTextInteractionFlags(linked ? Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard
                                                : Qt::NoTextInteraction);
    if (!linked) {
        m_statusLabel->setToolTip({});
        m_statusLabel->setText(message);
        return;
    }
    const QString folder = QFileInfo(exportDirectory).absoluteFilePath();
    // Qt rich text can retain HTML entities inside an href. Encode these
    // path characters at the URL layer so the clicked URL round-trips.
    auto encoded = QUrl::fromLocalFile(folder).toEncoded();
    encoded.replace("&", "%26");
    encoded.replace("'", "%27");
    const QString link = QString::fromLatin1(encoded);
    m_statusLabel->setToolTip(QStringLiteral("<span>%1</span>").arg(QDir::toNativeSeparators(folder).toHtmlEscaped()));
    m_statusLabel->setText(QStringLiteral("%1<br><a style='color:#AFC5F9' href='%2'>Open folder</a>")
                           .arg(message.toHtmlEscaped(), link.toHtmlEscaped()));
}

void PrismStudio::keyPressEvent(QKeyEvent *ev) {
    switch (ev->key()) {
    case Qt::Key_Escape:
        if (ev->isAutoRepeat()) return;
        if (m_extracting) {
            m_worker->cancelPending();
            ++m_requestGeneration; // Discard an extraction already running on a thumbnail.
            m_extracting = false;
            setStatus(tr("Extraction cancelled."));
            return;
        }
        Armistice::confirmEscape(this, ev);
        return;
    case Qt::Key_X:
        if (ev->modifiers() == Qt::NoModifier) close();
        return;
    case Qt::Key_O:   onOpen(); return;
    case Qt::Key_E:
        onExport();
        return;
    case Qt::Key_Left:  onPrev(); return;
    case Qt::Key_Right: onNext(); return;
    case Qt::Key_Up: changeColorCount(1); return;
    case Qt::Key_Down: changeColorCount(-1); return;
    default: break;
    }
    QMainWindow::keyPressEvent(ev);
}

} // namespace prism
