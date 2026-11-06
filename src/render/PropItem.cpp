#include "PropItem.h"

#include "RenderUtil.h"
#include "business/PathGeometry.h"

#include <QPainter>

PropItem::PropItem(const ObjectData& data, QGraphicsItem* parent)
    : StageObjectItem(data, parent)
    , m_color(data.color)
{
    setPos(data.transform.x, data.transform.y);
    setRotation(RenderUtil::toQtRotation(data.transform.rotation));

    const PropShape shape = data.shape.value_or(defaultPropShape());
    m_outline = PathGeometry::shapePath(shape, data.scaleX, data.scaleY);
}

QRectF PropItem::boundingRect() const
{
    // 为高亮描边留出余量
    return m_outline.boundingRect().adjusted(-2.0, -2.0, 2.0, 2.0);
}

QPainterPath PropItem::shape() const
{
    return m_outline;
}

void PropItem::paint(QPainter* painter, const QStyleOptionGraphicsItem* /*option*/,
                     QWidget* /*widget*/)
{
    // 填充 + 1px 深色描边（不随缩放变化）；道具不画朝向标记
    QPen pen(QColor(QStringLiteral("#202020")));
    pen.setCosmetic(true);
    painter->setPen(pen);
    painter->setBrush(m_color.isValid() ? m_color : QColor(QStringLiteral("#b0814e")));
    painter->drawPath(m_outline);

    drawHighlight(painter, m_outline);
    drawBlockedOverlay(painter, m_outline);
}

bool PropItem::hitRotationHandle(const QPointF& /*scenePos*/) const
{
    return false; // 道具无朝向手柄
}
