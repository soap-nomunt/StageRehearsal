#pragma once

// 数据角度与 Qt 旋转的唯一换算点（不依赖 Qt Widgets，便于单测）。场景 x 向右、y 向下；
// 数据 0° 朝 +y，逆时针增大，
// 故 90° 朝 −x（左）。Qt setRotation 在该坐标系中顺时针为正，0° 时局部 +y 也朝场景 +y。
// 数据角 θ 的向量为 (−sinθ, cosθ)，Qt 角 φ 旋转后的局部 +y 为 (−sinφ, cosφ)，
// 因而 φ = θ，数值上是恒等映射。注意 90° 朝左而非朝右；业务/数据层不接触 Qt 角度。

#include <QPointF>

#include <cmath>

namespace RenderUtil {

inline constexpr double kPi = 3.14159265358979323846;

// 数据角度（度）→ Qt setRotation 角度（度）。恒等映射，见上方推导。
inline double toQtRotation(double requirementDegrees)
{
    return requirementDegrees;
}

// 数据角度 θ（度）对应的朝向单位向量（场景坐标：x 向右、y 向下）。
// θ=0 → (0,+1) 朝下；θ=90 → (−1,0) 朝左；θ=180 → (0,−1) 朝上；θ=270 → (+1,0) 朝右。
inline QPointF directionVector(double requirementDegrees)
{
    const double rad = requirementDegrees * kPi / 180.0;
    return QPointF(-std::sin(rad), std::cos(rad));
}

// directionVector 的反向换算：由朝向向量（无需归一化）得数据角度，归一化到 [0,360)。
// 由 (−sinθ, cosθ) = dir/|dir| 得 θ = atan2(−x, y)。零向量无朝向，返回 0。
inline double rotationFromVector(const QPointF& dir)
{
    if (std::abs(dir.x()) < 1e-12 && std::abs(dir.y()) < 1e-12)
        return 0.0;
    double degrees = std::atan2(-dir.x(), dir.y()) * 180.0 / kPi;
    degrees = std::fmod(degrees, 360.0);
    if (degrees < 0.0)
        degrees += 360.0;
    return degrees;
}

} // namespace RenderUtil
