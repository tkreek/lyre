#include "spectrumline.h"

#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
using Vertex = QSGGeometry::ColoredPoint2D;

// Vertex colours are premultiplied.
Vertex vertex(QPointF at, const QColor &color, qreal alpha) {
    const float a = float(std::clamp(color.alphaF() * alpha, 0.0, 1.0));
    Vertex v;
    v.set(float(at.x()), float(at.y()), uchar(color.redF() * a * 255 + 0.5), uchar(color.greenF() * a * 255 + 0.5),
          uchar(color.blueF() * a * 255 + 0.5), uchar(a * 255 + 0.5));
    return v;
}

void quad(std::vector<Vertex> &out, const Vertex &a, const Vertex &b, const Vertex &c, const Vertex &d) {
    // a–b along one edge, c–d along the other.
    out.insert(out.end(), {a, b, c, b, d, c});
}

// Unit normals along a polyline, from the neighbours on each side.
std::vector<QPointF> normals(const QList<QPointF> &points) {
    std::vector<QPointF> out(points.size());
    for (int i = 0; i < points.size(); ++i) {
        const QPointF d = points.at(std::min<int>(i + 1, points.size() - 1)) - points.at(std::max(i - 1, 0));
        const qreal length = std::hypot(d.x(), d.y());
        out[i] = length > 0 ? QPointF(-d.y() / length, d.x() / length) : QPointF(0, -1);
    }
    return out;
}

// A band along the line from offset `inner` to `outer` on both sides,
// fading from `alphaIn` to `alphaOut`.
void band(std::vector<Vertex> &out, const QList<QPointF> &points, const std::vector<QPointF> &n, const QColor &color,
          qreal inner, qreal outer, qreal alphaIn, qreal alphaOut) {
    for (int i = 0; i + 1 < points.size(); ++i) {
        for (int side : {-1, 1}) {
            const QPointF a = points[i] + n[i] * inner * side, b = points[i + 1] + n[i + 1] * inner * side;
            const QPointF c = points[i] + n[i] * outer * side, d = points[i + 1] + n[i + 1] * outer * side;
            quad(out, vertex(a, color, alphaIn), vertex(b, color, alphaIn), vertex(c, color, alphaOut),
                 vertex(d, color, alphaOut));
        }
    }
}

// A band reaching straight up or down from the line by `reach`, fading out.
// Unlike a band along the normals, it can't fold over itself where the line
// turns sharply, so it suits the wide glow.
void vband(std::vector<Vertex> &out, const QList<QPointF> &points, const QColor &color, qreal reach, qreal alpha) {
    for (int i = 0; i + 1 < points.size(); ++i)
        quad(out, vertex(points[i], color, alpha), vertex(points[i + 1], color, alpha),
             vertex(points[i] + QPointF(0, reach), color, 0), vertex(points[i + 1] + QPointF(0, reach), color, 0));
}

// A line `width` wide with a one-pixel feathered edge.
void stroke(std::vector<Vertex> &out, const QList<QPointF> &points, const QColor &color, qreal width, qreal alpha) {
    const auto n = normals(points);
    const qreal core = std::max(0.0, width / 2 - 0.5);
    band(out, points, n, color, 0, core, alpha, alpha);
    band(out, points, n, color, core, core + 1, alpha, 0);
}
}

SpectrumLine::SpectrumLine(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
}

void SpectrumLine::setSpectrum(Spectrum *spectrum) {
    if (spectrum == m_spectrum)
        return;
    disconnect(m_connection);
    m_spectrum = spectrum;
    if (spectrum) {
        m_connection = connect(spectrum, &Spectrum::levelsChanged, this, [this] {
            m_levels = m_spectrum->levels();
            m_peaks = m_spectrum->peaks();
            update();
        });
        m_levels = spectrum->levels();
        m_peaks = spectrum->peaks();
    }
    update();
    emit spectrumChanged();
}

void SpectrumLine::setColor(const QColor &color) {
    if (color == m_color)
        return;
    m_color = color;
    update();
    emit colorChanged();
}

void SpectrumLine::setLineWidth(qreal width) {
    if (qFuzzyCompare(width, m_lineWidth))
        return;
    m_lineWidth = width;
    update();
    emit lineWidthChanged();
}

QList<QPointF> SpectrumLine::curve(const QList<qreal> &levels, qreal width, qreal height, qreal floor, int steps) {
    QList<QPointF> points;
    if (levels.size() < 2 || width <= 0 || height <= 0 || steps < 1)
        return {QPointF(0, floor), QPointF(width, floor)};
    QList<qreal> ys;
    ys.reserve(levels.size() * 2);
    const qreal top = height - floor;
    for (auto i = levels.size() - 1; i >= 0; --i)
        ys << floor - std::clamp(levels.at(i), 0.0, 1.0) * (floor - top);
    for (const qreal level : levels)
        ys << floor - std::clamp(level, 0.0, 1.0) * (floor - top);
    const auto m = ys.size();
    const qreal step = width / qreal(m - 1);
    points.reserve((m - 1) * steps + 1);
    for (qsizetype i = 0; i + 1 < m; ++i) {
        const qreal y0 = ys.at(std::max<qsizetype>(0, i - 1)), y1 = ys.at(i), y2 = ys.at(i + 1),
                    y3 = ys.at(std::min<qsizetype>(m - 1, i + 2));
        for (int s = 0; s < steps; ++s) {
            const qreal t = qreal(s) / steps, t2 = t * t, t3 = t2 * t;
            const qreal y = 0.5 * (2 * y1 + (y2 - y0) * t + (2 * y0 - 5 * y1 + 4 * y2 - y3) * t2 +
                                   (3 * y1 - y0 - 3 * y2 + y3) * t3);
            points << QPointF((i + t) * step, std::clamp(y, top, floor));
        }
    }
    points << QPointF(width, ys.last());
    return points;
}

QSGNode *SpectrumLine::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
    auto *node = static_cast<QSGGeometryNode *>(old);
    if (!node) {
        node = new QSGGeometryNode;
        auto *geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0);
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);
        node->setMaterial(new QSGVertexColorMaterial);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    const qreal w = width(), h = height();
    const qreal glow = m_lineWidth * 4;
    // The line's resting height leaves room for its own width and glow.
    const qreal floor = h - m_lineWidth / 2 - 1;
    const QList<QPointF> line = curve(m_levels, w, h, floor);
    const QList<QPointF> peaks = curve(m_peaks, w, h, floor);

    std::vector<Vertex> vertices;
    vertices.reserve(line.size() * 6 * 9);
    // Fill: from the line down to the bottom, fading as it goes.
    for (int i = 0; i + 1 < line.size(); ++i) {
        auto shade = [&](QPointF p) { return 0.04 + 0.38 * (1 - p.y() / h); };
        quad(vertices, vertex(line[i], m_color, shade(line[i])), vertex(line[i + 1], m_color, shade(line[i + 1])),
             vertex(QPointF(line[i].x(), h), m_color, 0.03), vertex(QPointF(line[i + 1].x(), h), m_color, 0.03));
    }
    // Glow, then the peaks' trace, then the line on top.
    vband(vertices, line, m_color, -glow, 0.22);
    vband(vertices, line, m_color, glow * 0.6, 0.18);
    stroke(vertices, peaks, m_color, 1.5, 0.35);
    stroke(vertices, line, m_color, m_lineWidth, 1.0);

    QSGGeometry *geometry = node->geometry();
    geometry->allocate(int(vertices.size()));
    std::copy(vertices.begin(), vertices.end(), geometry->vertexDataAsColoredPoint2D());
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}
