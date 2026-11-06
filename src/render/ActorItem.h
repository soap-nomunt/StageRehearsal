#pragma once

// 演员图元：以圆心为定位点，半径取 AppSettings::actorRadiusCm；圆外白色三角指向局部 +y。
// 朝向由 setRotation 表达（入口处经 RenderUtil 换算）；支持选中高亮和朝向手柄命中，
// 鼠标手势由 StageView 统一实现。

#include "StageObjectItem.h"

class ActorItem : public StageObjectItem {
public:
    explicit ActorItem(const ObjectData& data, QGraphicsItem* parent = nullptr);

    QRectF boundingRect() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget = nullptr) override;

    // 白三角朝向手柄（局部坐标多边形 + 容差描边）
    bool hitRotationHandle(const QPointF& scenePos) const override;

private:
    QPolygonF trianglePolygon() const; // 局部坐标，与 paint 中绘制的一致

    QColor m_color;
    double m_radius;
};
