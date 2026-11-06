#pragma once

// 演员/屏风/道具图元公共基座：对象 id、选中高亮、朝向手柄命中与预览状态。
// 图元不接收鼠标按键，手势由 StageView 统一处理。双帧幽灵复用本类渲染，但不参与
// 选中、命中或显示值驱动，场景与视口遍历据 isGhost() 跳过。

#include "data/DataTypes.h"

#include <QGraphicsItem>
#include <QString>

class QPainter;
class QPainterPath;

class StageObjectItem : public QGraphicsItem {
public:
    explicit StageObjectItem(const ObjectData& data, QGraphicsItem* parent = nullptr);

    QString objectId() const { return m_id; }

    // 选中高亮（加粗实线描边，paint 中按此标记绘制）；由场景按 SelectionModel 恢复
    void setHighlighted(bool highlighted);
    bool isHighlighted() const { return m_highlighted; }

    // 幽灵标记：双帧态投影图元，不参与选中/命中/显示值驱动
    void setGhost(bool ghost) { m_ghost = ghost; }
    bool isGhost() const { return m_ghost; }

    // 拖拽穿入禁区时由 StageView 置位，提交/回弹后清除
    void setBlockedPreview(bool blocked);
    bool isBlockedPreview() const { return m_blockedPreview; }

    // 朝向手柄（演员白三角 / 屏风前端凸点）命中测试，scenePos 为场景坐标
    virtual bool hitRotationHandle(const QPointF& scenePos) const = 0;

protected:
    // 加粗实线高亮描边（深色垫底 + 亮蓝主线，cosmetic 笔不随缩放变粗变细）
    void drawHighlight(QPainter* painter, const QPainterPath& shape) const;
    // 阻挡预览标红覆盖层（红描边 + 半透明红填充；未置位不画）
    void drawBlockedOverlay(QPainter* painter, const QPainterPath& shape) const;

    QString m_id;
    bool m_highlighted = false;
    bool m_ghost = false;
    bool m_blockedPreview = false;
};
