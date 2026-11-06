#pragma once

// 舞台与道具闭合形状的共享几何纯函数：弧边/轮廓采样、合围校验与绕向归一。
// 坐标及圆心角语义见 PropShape；每边固定细分折线采样，校验也基于该采样结果。

#include "DataTypes.h"

#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QString>

#include <cmath>

namespace ShapeGeometry {

constexpr double kMinLegAngleDeg = 0.1;
constexpr double kMaxLegAngleDeg = 350.0;
constexpr int kSamplesPerLeg = 32;
constexpr double kPi = 3.14159265358979323846;

inline double clampLegAngle(double angleDeg)
{
    return qBound(-kMaxLegAngleDeg, angleDeg, kMaxLegAngleDeg);
}

inline bool legIsArc(double angleDeg)
{
    return std::abs(angleDeg) >= kMinLegAngleDeg;
}

inline QList<QPointF> sampleLeg(const QPointF& a, const QPointF& b, double angleDeg)
{
    if (!legIsArc(angleDeg) || a == b)
        return { a, b };
    const QPointF chord = b - a;
    const double c = std::hypot(chord.x(), chord.y());
    const double theta = angleDeg * kPi / 180.0;
    const double radius = c / (2.0 * std::sin(theta / 2.0));
    const QPointF mid = (a + b) / 2.0;
    const QPointF normal(chord.y() / c, -chord.x() / c);
    const QPointF center = mid - normal * (radius * std::cos(theta / 2.0));
    const double r = std::abs(radius);
    const double startAngle = std::atan2(a.y() - center.y(), a.x() - center.x());
    QList<QPointF> points;
    points.reserve(kSamplesPerLeg + 1);
    for (int i = 0; i <= kSamplesPerLeg; ++i) {
        const double phi = startAngle + theta * double(i) / double(kSamplesPerLeg);
        points.append(center + QPointF(std::cos(phi), std::sin(phi)) * r);
    }
    return points;
}

inline QList<QPointF> sampleShapeOutline(const PropShape& shape,
                                         double scaleX = 1.0, double scaleY = 1.0)
{
    QList<QPointF> outline;
    const int count = shape.vertices.size();
    for (int i = 0; i < count; ++i) {
        const PathPoint& a = shape.vertices.at(i);
        const PathPoint& b = shape.vertices.at((i + 1) % count);
        const QPointF pa(a.x * scaleX, a.y * scaleY);
        const QPointF pb(b.x * scaleX, b.y * scaleY);
        const double angle = i < shape.edgeAngles.size() ? shape.edgeAngles.at(i) : 0.0;
        const QList<QPointF> leg = sampleLeg(pa, pb, angle);
        for (int j = (outline.isEmpty() ? 0 : 1); j < leg.size(); ++j)
            outline.append(leg.at(j));
    }
    return outline;
}

inline QPainterPath shapePath(const PropShape& shape, double scaleX = 1.0, double scaleY = 1.0)
{
    QPainterPath path;
    const QList<QPointF> outline = sampleShapeOutline(shape, scaleX, scaleY);
    if (outline.isEmpty())
        return path;
    path.moveTo(outline.first());
    for (int i = 1; i < outline.size(); ++i)
        path.lineTo(outline.at(i));
    path.closeSubpath();
    return path;
}

inline QRectF shapeBounds(const PropShape& shape)
{
    return shapePath(shape).boundingRect();
}

inline bool segmentsIntersect(const QPointF& p1, const QPointF& p2,
                              const QPointF& p3, const QPointF& p4)
{
    const auto cross = [](const QPointF& o, const QPointF& a, const QPointF& b) {
        return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
    };
    const auto onSegment = [](const QPointF& a, const QPointF& b, const QPointF& p) {
        return qMin(a.x(), b.x()) - 1e-9 <= p.x() && p.x() <= qMax(a.x(), b.x()) + 1e-9
            && qMin(a.y(), b.y()) - 1e-9 <= p.y() && p.y() <= qMax(a.y(), b.y()) + 1e-9;
    };
    const double d1 = cross(p3, p4, p1);
    const double d2 = cross(p3, p4, p2);
    const double d3 = cross(p1, p2, p3);
    const double d4 = cross(p1, p2, p4);
    if (((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0)))
        return true;
    if (qAbs(d1) < 1e-9 && onSegment(p3, p4, p1)) return true;
    if (qAbs(d2) < 1e-9 && onSegment(p3, p4, p2)) return true;
    if (qAbs(d3) < 1e-9 && onSegment(p1, p2, p3)) return true;
    if (qAbs(d4) < 1e-9 && onSegment(p1, p2, p4)) return true;
    return false;
}

inline double signedArea(const QList<QPointF>& polyline)
{
    double sum = 0.0;
    for (int i = 0; i < polyline.size(); ++i) {
        const QPointF& a = polyline.at(i);
        const QPointF& b = polyline.at((i + 1) % polyline.size());
        sum += a.x() * b.y() - b.x() * a.y();
    }
    return sum / 2.0;
}

struct ShapeValidity {
    bool valid = true;
    QString message;
};

inline ShapeValidity validatePropShape(const PropShape& shape,
                                       double minimumEdgeLength = 1.0,
                                       double minimumArea = 1.0)
{
    const int count = shape.vertices.size();
    if (count < 2)
        return { false, QStringLiteral("顶点数不足（至少 2 个）") };
    if (shape.edgeAngles.size() != count)
        return { false, QStringLiteral("边圆心角数量与顶点数不一致") };
    for (const PathPoint& point : shape.vertices) {
        if (!std::isfinite(point.x) || !std::isfinite(point.y))
            return { false, QStringLiteral("顶点坐标必须是有效数值") };
    }
    for (double angle : shape.edgeAngles) {
        if (!std::isfinite(angle))
            return { false, QStringLiteral("边圆心角必须是有效数值") };
    }
    if (count == 2) {
        const bool bothArc = legIsArc(shape.edgeAngles.value(0))
            && legIsArc(shape.edgeAngles.value(1));
        if (!bothArc)
            return { false, QStringLiteral("2 顶点的形状两条边都必须是弧线") };
    }
    for (int i = 0; i < count; ++i) {
        const PathPoint& a = shape.vertices.at(i);
        const PathPoint& b = shape.vertices.at((i + 1) % count);
        if (std::hypot(b.x - a.x, b.y - a.y) <= minimumEdgeLength)
            return { false, QStringLiteral("边 %1 长度为零或过短").arg(i + 1) };
    }
    QList<QList<QPointF>> edgePolys;
    edgePolys.reserve(count);
    for (int i = 0; i < count; ++i) {
        const PathPoint& a = shape.vertices.at(i);
        const PathPoint& b = shape.vertices.at((i + 1) % count);
        edgePolys.append(sampleLeg(QPointF(a.x, a.y), QPointF(b.x, b.y),
                                   shape.edgeAngles.at(i)));
    }
    for (int i = 0; i < count; ++i) {
        for (int j = i + 2; j < count; ++j) {
            if (i == 0 && j == count - 1)
                continue;
            for (int s = 0; s + 1 < edgePolys.at(i).size(); ++s) {
                for (int t = 0; t + 1 < edgePolys.at(j).size(); ++t) {
                    if (segmentsIntersect(edgePolys.at(i).at(s), edgePolys.at(i).at(s + 1),
                                          edgePolys.at(j).at(t), edgePolys.at(j).at(t + 1))) {
                        return { false, QStringLiteral("边 %1 与边 %2 相交").arg(i + 1).arg(j + 1) };
                    }
                }
            }
        }
    }
    const QList<QPointF> outline = sampleShapeOutline(shape);
    const double area = signedArea(outline);
    if (!std::isfinite(area) || std::abs(area) <= qMax(minimumArea, 1e-6))
        return { false, QStringLiteral("形状退化（面积过小或顶点共线）") };
    return {};
}

inline void normalizePropShapeWinding(PropShape& shape)
{
    const int count = shape.vertices.size();
    if (count < 3)
        return;
    while (shape.edgeAngles.size() < count)
        shape.edgeAngles.append(0.0);
    QList<QPointF> points;
    for (const PathPoint& v : shape.vertices)
        points.append(QPointF(v.x, v.y));
    if (signedArea(points) <= 0.0)
        return;
    QList<PathPoint> reversedVertices;
    QList<double> reversedAngles;
    for (int i = 0; i < count; ++i) {
        reversedVertices.append(shape.vertices.at(count - 1 - i));
        reversedAngles.append(-shape.edgeAngles.at((count - 2 - i + count) % count));
    }
    shape.vertices = reversedVertices;
    shape.edgeAngles = reversedAngles;
}

} // namespace ShapeGeometry
