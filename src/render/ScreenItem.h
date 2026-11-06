#pragma once

// 屏风图元：以定位点为中心，尺寸取 ObjectData::size（缺省用 AppSettings 的 100×10cm），颜色取
// ObjectData::color；前端（局部 +y）中点带朝向凸点，支持选中高亮。手势由 StageView 实现。

#include "StageObjectItem.h"

class ScreenItem : public StageObjectItem {
public:
    explicit ScreenItem(const ObjectData& data, QGraphicsItem* parent = nullptr);

    QRectF boundingRect() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget = nullptr) override;

    // 前端中点朝向凸点（局部坐标多边形 + 容差描边）
    bool hitRotationHandle(const QPointF& scenePos) const override;

private:
    QPolygonF handlePolygon() const; // 局部坐标，与 paint 中绘制的一致

    QColor m_color;
    QSizeF m_size;
};
