#pragma once

// 舞台道具图元：PropShape 局部顶点乘 scale 后由 PathGeometry 采样，与舞台、
// 阻挡判定和 ShapeEditDialog 共用几何实现；缺省为 100×100cm 矩形。
// 不画朝向手柄，朝向仅经 Inspector 修改；shape() 按采样轮廓命中，框选仍按中心点。
// 选中高亮、双帧幽灵和阻挡预览复用基座，鼠标手势由 StageView 统一实现。

#include "StageObjectItem.h"

#include <QPainterPath>

class PropItem : public StageObjectItem {
public:
    explicit PropItem(const ObjectData& data, QGraphicsItem* parent = nullptr);

    QRectF boundingRect() const override;
    // 命中判定用轮廓（采样后多边形）：点在多边形内即命中
    QPainterPath shape() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option,
               QWidget* widget = nullptr) override;

    // 道具无朝向手柄：恒 false
    bool hitRotationHandle(const QPointF& scenePos) const override;

private:
    QPainterPath m_outline; // 局部坐标已采样轮廓（顶点 × scale、弧边已折线化）
    QColor m_color;
};
