/*
 * prism_canvas.cpp -- Implementation.
 *
 * ARMISTICE Protocol // PRISMA // THE PRISM
 */

#include "prism_canvas.h"

#include <QGraphicsDropShadowEffect>
#include <QKeyEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QWheelEvent>
#include <cmath>

namespace prism {

PrismCanvas::PrismCanvas(QWidget *parent) : QGraphicsView(parent) {
    setDragMode(QGraphicsView::ScrollHandDrag);
    setBackgroundBrush(QColor("#0C0C0E"));
    setAccessibleName(QStringLiteral("Artifact preview"));
    setAccessibleDescription(QStringLiteral("Wheel to zoom. Drag to pan. Drop images to open them."));
    setFrameShape(QFrame::NoFrame);
    setRenderHint(QPainter::Antialiasing);
    setRenderHint(QPainter::SmoothPixmapTransform);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setResizeAnchor(QGraphicsView::AnchorViewCenter);

    m_scene = new QGraphicsScene(this);
    setScene(m_scene);

    m_pixmapItem = new QGraphicsPixmapItem;
    m_pixmapItem->setTransformationMode(Qt::SmoothTransformation);
    m_scene->addItem(m_pixmapItem);

    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(50);
    shadow->setColor(QColor(0, 0, 0, 220));
    shadow->setOffset(0, 15);
    m_pixmapItem->setGraphicsEffect(shadow);
}

void PrismCanvas::setPixmap(const QPixmap &pix) {
    m_pixmapItem->setPixmap(pix);
    m_scene->setSceneRect(m_pixmapItem->boundingRect());
    viewport()->update();
    if (pix.isNull()) {
        resetTransform();
        emit zoomChanged(0);
        return;
    }
    fitToView();
}

void PrismCanvas::fitToView() {
    if (m_pixmapItem->pixmap().isNull() || viewport()->width() < 8 || viewport()->height() < 8) return;
    m_fitMode = true;
    resetTransform();
    const auto bounds = m_pixmapItem->boundingRect();
    m_fitScale = qMin((viewport()->width() - 4.0) / bounds.width(),
                      (viewport()->height() - 4.0) / bounds.height()) * 0.95;
    scale(m_fitScale, m_fitScale);
    centerOn(bounds.center());
    emit zoomChanged(qMax(1, qRound(m_fitScale * 100)));
}

void PrismCanvas::wheelEvent(QWheelEvent *ev) {
    const int angle = ev->angleDelta().y();
    const qreal steps = angle != 0 ? angle / 120.0 : ev->pixelDelta().y() / 120.0;
    if (steps == 0 || m_pixmapItem->pixmap().isNull()) {
        ev->ignore();
        return;
    }
    const qreal current = transform().m11();
    const qreal next = qBound(qMin(m_fitScale, 1.0) * 0.25,
                              current * std::pow(1.15, steps),
                              qMax(m_fitScale, 1.0) * 12.0);
    m_fitMode = false;
    scale(next / current, next / current);
    emit zoomChanged(qMax(1, qRound(next * 100)));
    ev->accept();
}

void PrismCanvas::resizeEvent(QResizeEvent *ev) {
    QGraphicsView::resizeEvent(ev);
    if (m_fitMode) fitToView();
}

void PrismCanvas::paintEvent(QPaintEvent *ev) {
    QGraphicsView::paintEvent(ev);
    if (!m_pixmapItem->pixmap().isNull()) return;
    QPainter painter(viewport());
    painter.setPen(QColor("#A5A4AE"));
    QFont heading(QStringLiteral("Inter"));
    heading.setPointSizeF(11);
    painter.setFont(heading);
    painter.drawText(viewport()->rect(), Qt::AlignCenter, QStringLiteral("Drop images here"));
}

void PrismCanvas::keyPressEvent(QKeyEvent *ev) {
    /* Canvas shouldn't swallow arrow keys — the studio uses them for
       playlist navigation and cluster count. Propagate up. */
    ev->ignore();
}

} // namespace prism
