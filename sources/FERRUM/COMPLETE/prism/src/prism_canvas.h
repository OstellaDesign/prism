/*
 * prism_canvas.h -- Scrollable/zoomable image viewer for Prism.
 *
 * QGraphicsView hosting a single pixmap item. Scroll-wheel zoom (±15%
 * per notch), drag-hand pan, and a fit mode that follows the viewport.
 *
 * ARMISTICE Protocol // PRISMA // THE PRISM
 */

#pragma once

#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QGraphicsView>

namespace prism {

class PrismCanvas : public QGraphicsView {
    Q_OBJECT
public:
    explicit PrismCanvas(QWidget *parent = nullptr);

    void setPixmap(const QPixmap &pix);
    void fitToView();

signals:
    void zoomChanged(int percent);

protected:
    void wheelEvent(QWheelEvent *ev) override;
    void keyPressEvent(QKeyEvent *ev) override;
    void resizeEvent(QResizeEvent *ev) override;
    void paintEvent(QPaintEvent *ev) override;

private:
    QGraphicsScene      *m_scene      = nullptr;
    QGraphicsPixmapItem *m_pixmapItem = nullptr;
    bool                 m_fitMode    = true;
    qreal                m_fitScale   = 1.0;
};

} // namespace prism
