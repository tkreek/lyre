#pragma once

#include <QColor>
#include <QList>
#include <QPointF>
#include <QPointer>
#include <QQuickItem>

#include "spectrum.h"

// Draws a Spectrum as one flowing line: bass in the middle, spreading out to
// treble at both edges, with a soft fill beneath, a glow around it, and a
// fainter trace of the recent peaks. At rest it lies flat along the bottom.
//
// It's a scene-graph item rather than a QML Shape because it changes every
// frame: the curve is built here and handed to the GPU as one batch of
// triangles, with edges feathered for antialiasing, so a frame costs a few
// hundred points of arithmetic instead of re-running a path renderer.
class SpectrumLine : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(Spectrum *spectrum READ spectrum WRITE setSpectrum NOTIFY spectrumChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(qreal lineWidth READ lineWidth WRITE setLineWidth NOTIFY lineWidthChanged)

public:
    explicit SpectrumLine(QQuickItem *parent = nullptr);

    Spectrum *spectrum() const { return m_spectrum; }
    void setSpectrum(Spectrum *spectrum);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    qreal lineWidth() const { return m_lineWidth; }
    void setLineWidth(qreal width);

    // The line through `levels` across a width × height box: mirrored around
    // the middle and smoothed (Catmull-Rom, `steps` points per band), each
    // level lifting the line from `floor` up toward the top.
    static QList<QPointF> curve(const QList<qreal> &levels, qreal width, qreal height, qreal floor, int steps = 3);

signals:
    void spectrumChanged();
    void colorChanged();
    void lineWidthChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;

private:
    QPointer<Spectrum> m_spectrum;
    QMetaObject::Connection m_connection;
    QColor m_color = Qt::white;
    qreal m_lineWidth = 3;
    // Copies taken on the GUI thread, read while rendering.
    QList<qreal> m_levels;
    QList<qreal> m_peaks;
};
