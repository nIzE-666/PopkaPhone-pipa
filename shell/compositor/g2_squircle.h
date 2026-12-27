#pragma once

#include <QLineF>
#include <QList>
#include <QPointF>
#include <QRectF>

#include <algorithm>
#include <cmath>
#include <vector>

namespace naomi::compositor {

// G2 superellipse quarter-corner contour (|x|^5 + |y|^5 = 1), shared across
// MonolithSurface, outline_cut.cpp, and desktop_screen.cpp.
// Default segments = 17 produces 17 points (16 steps) from (1, 0) to (0, 1).
inline std::vector<QPointF> buildG2SuperellipseCorner(int segments = 17)
{
    const int count = std::max(2, segments);
    std::vector<QPointF> pts;
    pts.reserve(size_t(count));
    constexpr double kHalfPi = 1.57079632679489661923;
    const double denom = double(count - 1);
    for (int j = 0; j < count; ++j) {
        const double t = (double(j) / denom) * kHalfPi;
        const double cx = std::pow(std::max(std::cos(t), 0.0), 0.4);
        const double sy = std::pow(std::max(std::sin(t), 0.0), 0.4);
        pts.emplace_back(cx, sy);
    }
    return pts;
}

// Builds a closed clockwise (y-down) convex polygon for a G2-rounded rectangle.
// When radius <= 0, returns the exact 4 rectangle corners without rounding.
inline QList<QPointF> buildG2RoundedRect(const QRectF &r, qreal radius, int segments = 17)
{
    QList<QPointF> raw;
    if (r.width() <= 0.0 || r.height() <= 0.0)
        return raw;

    const qreal e = std::min({radius, r.width() * 0.5, r.height() * 0.5});
    if (e <= 0.0) {
        raw = {r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()};
        return raw;
    }

    static const std::vector<QPointF> kDefaultUnit = buildG2SuperellipseCorner(17);
    const std::vector<QPointF> customUnit = (segments == 17) ? std::vector<QPointF>{} : buildG2SuperellipseCorner(segments);
    const std::vector<QPointF> &unit = (segments == 17) ? kDefaultUnit : customUnit;
    const int n = int(unit.size());

    struct Corner {
        qreal cx, cy;
        qreal sx, sy;
        bool down;
    };
    const Corner corners[] = {
        {r.right() - e, r.top() + e, 1.0, -1.0, true},
        {r.right() - e, r.bottom() - e, 1.0, 1.0, false},
        {r.left() + e, r.bottom() - e, -1.0, 1.0, true},
        {r.left() + e, r.top() + e, -1.0, -1.0, false},
    };

    raw.reserve(n * 4);
    for (const Corner &c : corners) {
        for (int j = 0; j < n; ++j) {
            const QPointF &u = unit[size_t(c.down ? (n - 1 - j) : j)];
            const QPointF p(c.cx + c.sx * e * u.x(), c.cy + c.sy * e * u.y());
            if (raw.isEmpty() || QLineF(raw.last(), p).length() > 1e-3)
                raw.append(p);
        }
    }
    if (raw.size() > 1 && QLineF(raw.last(), raw.first()).length() <= 1e-3)
        raw.removeLast();
    return raw;
}

// Computes mitered outward unit-scaled offset vectors for a convex polygon.
// Positive offset moves outward, negative moves inward.
inline QList<QPointF> offsetConvexPolygon(const QList<QPointF> &poly, qreal offset)
{
    const qsizetype n = poly.size();
    if (n < 3 || std::abs(offset) < 1e-6)
        return poly;

    qreal area = 0.0;
    for (qsizetype k = 0; k < n; ++k) {
        const QPointF &a = poly[k];
        const QPointF &b = poly[(k + 1) % n];
        area += a.x() * b.y() - b.x() * a.y();
    }
    const qreal sign = area >= 0.0 ? 1.0 : -1.0;

    auto edgeNormal = [&](qsizetype k) -> QPointF {
        const QPointF d = poly[(k + 1) % n] - poly[k];
        const qreal len = std::hypot(d.x(), d.y());
        if (len < 1e-6)
            return QPointF(0.0, 0.0);
        return QPointF(sign * d.y() / len, -sign * d.x() / len);
    };

    QList<QPointF> out;
    out.resize(n);
    for (qsizetype k = 0; k < n; ++k) {
        const QPointF a = edgeNormal((k + n - 1) % n);
        const QPointF b = edgeNormal(k);
        const qreal dot = a.x() * b.x() + a.y() * b.y();
        const QPointF miter = (a + b) / std::max(1.0 + dot, 0.5);
        out[k] = poly[k] + miter * offset;
    }
    return out;
}

// Triangulates a convex polygon into a list of triangle corner indices (fan from centroid or v0).
inline std::vector<int> triangulateConvexPolygon(int vertexCount)
{
    std::vector<int> indices;
    if (vertexCount < 3)
        return indices;
    const int triangles = vertexCount - 2;
    indices.reserve(size_t(triangles) * 3);
    for (int k = 0; k < triangles; ++k) {
        indices.push_back(0);
        indices.push_back(k + 1);
        indices.push_back(k + 2);
    }
    return indices;
}

} // namespace naomi::compositor
