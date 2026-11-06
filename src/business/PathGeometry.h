#pragma once

// 移动路径几何纯函数（不依赖 Widgets）：复合曲线折线采样、累计弧长表及比例定位/投影。
// 渲染与 TimelinePlayer 的弧长匀速插值共用采样实现；弧边基础采样来自 ShapeGeometry。
//
// 每段（起点→P1→…→终点）独立一条圆弧，由圆心角 θ（度，有符号，正 = 沿行进方向
// 左侧鼓出）确定；弧半径 = 弦长 / (2·sin(θ/2))。|θ| < 0.1° 按直线处理以避免半径
// 爆炸；θ 钳制 ±350°。

#include "TimelinePlayer.h" // kTimeEpsilon
#include "data/DataTypes.h"
#include "data/ShapeGeometry.h"

#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QString>

#include <algorithm>
#include <cmath>
#include <limits>

namespace PathGeometry {

// 舞台/道具形状与路径弧边共用 ShapeGeometry；保留导出供既有业务调用使用。
using ShapeGeometry::clampLegAngle;
using ShapeGeometry::kMaxLegAngleDeg;
using ShapeGeometry::kMinLegAngleDeg;
using ShapeGeometry::kPi;
using ShapeGeometry::kSamplesPerLeg;
using ShapeGeometry::legIsArc;
using ShapeGeometry::sampleLeg;
using ShapeGeometry::sampleShapeOutline;
using ShapeGeometry::segmentsIntersect;
using ShapeGeometry::shapeBounds;
using ShapeGeometry::shapePath;
using ShapeGeometry::signedArea;
using ShapeGeometry::validatePropShape;
using ShapeGeometry::normalizePropShapeWinding;
using ShapeValidity = ShapeGeometry::ShapeValidity;

constexpr double kDefaultLegAngleDeg = 30.0; // 直线切弧线时各段的初始圆心角

// 段查找：对象 id + 起止时刻（kTimeEpsilon 判定）
inline const PathData* findPathData(const QList<PathData>& paths, const QString& objectId,
                                    double from, double to)
{
    for (const PathData& path : paths) {
        if (path.objectId == objectId
            && qAbs(path.from - from) <= TimelinePlayer::kTimeEpsilon
            && qAbs(path.to - to) <= TimelinePlayer::kTimeEpsilon)
            return &path;
    }
    return nullptr;
}

inline PathData* findPathData(QList<PathData>& paths, const QString& objectId,
                              double from, double to)
{
    for (PathData& path : paths) {
        if (path.objectId == objectId
            && qAbs(path.from - from) <= TimelinePlayer::kTimeEpsilon
            && qAbs(path.to - to) <= TimelinePlayer::kTimeEpsilon)
            return &path;
    }
    return nullptr;
}

// 复合曲线折线化：端点（两帧数据值）+ 路径点 + 每段圆心角 → 折线点列
// （含首尾；段间连接点不重复）。type=Line 时忽略角度（折线路径）。
inline QList<QPointF> samplePath(const PathData& path, const QPointF& from,
                                 const QPointF& to)
{
    QList<QPointF> result;
    QPointF legStart = from;
    for (int i = 0; i <= path.points.size(); ++i) {
        const QPointF legEnd = i < path.points.size()
            ? QPointF(path.points.at(i).x, path.points.at(i).y)
            : to;
        const double angle = (path.type == PathType::Arc && i < path.legAngles.size())
            ? path.legAngles.at(i)
            : 0.0;
        QList<QPointF> leg = sampleLeg(legStart, legEnd, angle);
        if (!result.isEmpty() && !leg.isEmpty())
            leg.removeFirst(); // 段间连接点不重复
        result += leg;
        legStart = legEnd;
    }
    return result;
}

// 累计弧长表（与折线点列等长，首元素 0；空输入 → 空表）
inline QList<double> cumulativeLengths(const QList<QPointF>& polyline)
{
    QList<double> cum;
    if (polyline.isEmpty())
        return cum;
    cum.reserve(polyline.size());
    cum.append(0.0);
    double total = 0.0;
    for (int i = 1; i < polyline.size(); ++i) {
        total += std::hypot(polyline.at(i).x() - polyline.at(i - 1).x(),
                            polyline.at(i).y() - polyline.at(i - 1).y());
        cum.append(total);
    }
    return cum;
}

// 弧长比例 → 位置（累计弧长表二分定位 + 段内线性插值；ratio 钳制 [0,1]）
inline QPointF pointAtRatio(const QList<QPointF>& polyline, const QList<double>& cum,
                            double ratio)
{
    if (polyline.isEmpty())
        return QPointF();
    if (polyline.size() == 1 || cum.isEmpty())
        return polyline.first();
    const double total = cum.last();
    if (total <= 0.0)
        return polyline.first();
    const double target = qBound(0.0, ratio, 1.0) * total;
    const auto it = std::lower_bound(cum.begin(), cum.end(), target);
    int index = int(it - cum.begin());
    if (index <= 0)
        return polyline.first();
    if (index >= polyline.size())
        return polyline.last();
    const double segLen = cum.at(index) - cum.at(index - 1);
    const double f = segLen > 0.0 ? (target - cum.at(index - 1)) / segLen : 0.0;
    return polyline.at(index - 1) + (polyline.at(index) - polyline.at(index - 1)) * f;
}

// 点到折线的投影 → 弧长比例（最近点所在段 + 段内比例；拖拽回显 t 用）
inline double projectToRatio(const QList<QPointF>& polyline, const QPointF& p)
{
    if (polyline.size() < 2)
        return 0.0;
    const QList<double> cum = cumulativeLengths(polyline);
    const double total = cum.last();
    if (total <= 0.0)
        return 0.0;
    double bestDist = std::numeric_limits<double>::max();
    double bestRatio = 0.0;
    for (int i = 0; i + 1 < polyline.size(); ++i) {
        const QPointF a = polyline.at(i);
        const QPointF ab = polyline.at(i + 1) - a;
        const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
        double f = 0.0;
        if (len2 > 0.0) {
            f = qBound(0.0,
                       ((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / len2,
                       1.0);
        }
        const QPointF proj = a + ab * f;
        const double dist = std::hypot(p.x() - proj.x(), p.y() - proj.y());
        if (dist < bestDist) {
            bestDist = dist;
            bestRatio = (cum.at(i) + std::sqrt(len2) * f) / total;
        }
    }
    return bestRatio;
}

// 折线总长（cm）
inline double totalLength(const QList<QPointF>& polyline)
{
    const QList<double> cum = cumulativeLengths(polyline);
    return cum.isEmpty() ? 0.0 : cum.last();
}

// ---- 站立阻挡判定（纯函数）----
// 障碍物 = 全部屏风（旋转矩形）∪ standable=false 道具（顶点×scale 后的实际
// 多边形，弧边采样折线化）；演员互不阻挡。段内 10 等分、共 11 个时刻扫掠：
// 每时刻障碍物按 TimelinePlayer 插值取位姿，路径采样折线（与渲染/插值同一实现）
// 的点（含两端点）落入障碍物多边形 或 折线与障碍物边相交 → 阻挡。
// 由五类路径几何编辑与 UpsertKeyframesCommand 的位置变更提交调用；不溯及既往。
struct ObstaclePolygon {
    QString objectId;
    QList<QPointF> localOutline; // 局部多边形顶点（未旋转/平移，原点 = 对象位置）
};

// 局部点 → 场景：数据层角度制旋转 + 平移。朝向向量 = (−sinθ, cosθ)（0°=+y 朝下，
// 逆时针增大），局部 +y = 前、+x = 右 = (−cosθ, −sinθ)（与 RenderUtil 同推导，
// 业务层自含实现，不依赖渲染层）
inline QPointF transformPoint(const QPointF& local, double x, double y, double rotationDeg)
{
    const double rad = rotationDeg * kPi / 180.0;
    const double s = std::sin(rad);
    const double c = std::cos(rad);
    return QPointF(x + local.x() * (-c) + local.y() * (-s),
                   y + local.x() * (-s) + local.y() * c);
}

// 障碍物集合（排除 excludeId——被编辑路径的对象自身不是自己的障碍物）
inline QList<ObstaclePolygon> collectObstacles(const FileData& data,
                                               const QString& excludeId)
{
    QList<ObstaclePolygon> result;
    for (const ObjectData& object : data.objects) {
        if (object.id == excludeId)
            continue;
        if (object.type == ObjectType::Screen) {
            // 屏风永远阻挡：旋转矩形 4 顶点（无开关）
            const double w = object.size ? object.size->width() : 100.0;
            const double h = object.size ? object.size->height() : 10.0;
            result.append(
                { object.id,
                  { { -w / 2.0, -h / 2.0 }, { -w / 2.0, h / 2.0 },
                    { w / 2.0, h / 2.0 }, { w / 2.0, -h / 2.0 } } });
        } else if (object.type == ObjectType::Prop && !object.standable) {
            // 不可站立道具阻挡：实际多边形（顶点×scale，弧边采样折线化）
            const PropShape shape = object.shape.value_or(defaultPropShape());
            result.append({ object.id,
                            sampleShapeOutline(shape, object.scaleX, object.scaleY) });
        }
    }
    return result;
}

// 段路径扫掠阻挡判定（纯函数）：polyline 为复合曲线采样折线；段内 10 等分、
// 共 11 个时刻（含两端），障碍物插值位姿下的多边形与路径点/折线相交 → true。
inline bool pathBlocked(const FileData& data, const QString& objectId, double from,
                        double to, const QList<QPointF>& polyline)
{
    if (polyline.size() < 2)
        return false;
    const QList<ObstaclePolygon> obstacles = collectObstacles(data, objectId);
    if (obstacles.isEmpty())
        return false;
    for (int k = 0; k <= 10; ++k) { // 10 等分，共 11 个时刻（含两端点）
        const double t = from + (to - from) * k / 10.0;
        for (const ObstaclePolygon& obstacle : obstacles) {
            const ObjectData* object = nullptr;
            for (const ObjectData& entry : data.objects) {
                if (entry.id == obstacle.objectId) {
                    object = &entry;
                    break;
                }
            }
            if (!object)
                continue;
            const Transform pose =
                TimelinePlayer::interpolate(*object, data.paths, t);
            // 障碍物该时刻位姿下的场景多边形
            QList<QPointF> scenePoly;
            for (const QPointF& p : obstacle.localOutline)
                scenePoly.append(transformPoint(p, pose.x, pose.y, pose.rotation));
            // 路径点（含两端点）落入障碍物
            QPainterPath obstaclePath;
            obstaclePath.moveTo(scenePoly.first());
            for (int i = 1; i < scenePoly.size(); ++i)
                obstaclePath.lineTo(scenePoly.at(i));
            obstaclePath.closeSubpath();
            for (const QPointF& p : polyline) {
                if (obstaclePath.contains(p))
                    return true;
            }
            // 路径折线与障碍物边相交
            for (int i = 0; i + 1 < polyline.size(); ++i) {
                for (int j = 0; j < scenePoly.size(); ++j) {
                    if (segmentsIntersect(polyline.at(i), polyline.at(i + 1),
                                          scenePoly.at(j),
                                          scenePoly.at((j + 1) % scenePoly.size())))
                        return true;
                }
            }
        }
    }
    return false;
}

} // namespace PathGeometry
