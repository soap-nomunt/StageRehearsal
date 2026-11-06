#include "PrepAreaCanvas.h"

#include "business/PathGeometry.h"
#include "data/AppSettings.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QTransform>

#include <cmath>

namespace {
constexpr double kMarginPx = 24.0;
}

PrepAreaCanvas::PrepAreaCanvas(const AppSettings* settings, QWidget* parent)
    : QWidget(parent)
    , m_settings(settings)
{
    setObjectName(QStringLiteral("prepAreaCanvas"));
    setMinimumHeight(280);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(false);
}

void PrepAreaCanvas::setContent(const QList<StageData>& stages,
                                const QList<PrepAreaData>& prepAreas)
{
    m_stages = stages;
    m_prepAreas = prepAreas;
    if (!hasBlock(m_selectedId)) {
        const QString previous = m_selectedId;
        m_selectedId = m_stages.isEmpty() ? QString() : stageKey(m_stages.first().id);
        if (previous != m_selectedId)
            emit selectionChanged();
    }
    updateTransform();
    update();
}

void PrepAreaCanvas::setSelectedId(const QString& id)
{
    if (id == m_selectedId || !hasBlock(id))
        return;
    m_selectedId = id;
    emit selectionChanged();
    update();
}

bool PrepAreaCanvas::hasBlock(const QString& id) const
{
    if (isStageKey(id)) {
        const QString rawId = idFromKey(id);
        for (const StageData& stage : m_stages) {
            if (stage.id == rawId)
                return true;
        }
        return false;
    }
    if (id.startsWith(QStringLiteral("prep:"))) {
        const QString rawId = idFromKey(id);
        for (const PrepAreaData& area : m_prepAreas) {
            if (area.id == rawId)
                return true;
        }
    }
    return false;
}

QRect PrepAreaCanvas::blockRectFor(const QString& id) const
{
    const QRectF sceneRect = blockSceneRect(id);
    return sceneRect.isNull() ? QRect() : canvasFromScene(sceneRect).toRect();
}

void PrepAreaCanvas::updateTransform()
{
    QRectF bbox;
    bool first = true;
    for (const StageData& stage : m_stages) {
        const QRectF bounds = blockSceneRect(stageKey(stage.id));
        bbox = first ? bounds : bbox.united(bounds);
        first = false;
    }
    for (const PrepAreaData& area : m_prepAreas) {
        const QRectF bounds = blockSceneRect(prepKey(area.id));
        bbox = first ? bounds : bbox.united(bounds);
        first = false;
    }
    if (first || bbox.isEmpty())
        bbox = QRectF(-1.0, -1.0, 2.0, 2.0);
    m_contentBBox = bbox;

    const double availW = qMax(1.0, width() - 2.0 * kMarginPx);
    const double availH = qMax(1.0, height() - 2.0 * kMarginPx);
    m_scale = qMin(availW / bbox.width(), availH / bbox.height());
    m_origin = QPointF((width() - bbox.width() * m_scale) / 2.0 - bbox.left() * m_scale,
                       (height() - bbox.height() * m_scale) / 2.0 - bbox.top() * m_scale);
    clampPanOffset();
}

void PrepAreaCanvas::clampPanOffset()
{
    if (m_contentBBox.isEmpty())
        return;
    const QRectF px = canvasFromScene(m_contentBBox);
    const QRectF view = QRectF(rect());
    if (px.right() <= view.left())
        m_panOffset.rx() += view.left() - px.right() + 1.0;
    else if (px.left() >= view.right())
        m_panOffset.rx() += view.right() - px.left() - 1.0;
    if (px.bottom() <= view.top())
        m_panOffset.ry() += view.top() - px.bottom() + 1.0;
    else if (px.top() >= view.bottom())
        m_panOffset.ry() += view.bottom() - px.top() - 1.0;
}

QPainterPath PrepAreaCanvas::blockScenePath(const QString& id) const
{
    if (isStageKey(id)) {
        const QString rawId = idFromKey(id);
        for (const StageData& stage : m_stages) {
            if (stage.id != rawId)
                continue;
            const QPointF center = (m_dragging && id == m_dragId)
                ? m_previewCenter : QPointF(stage.x, stage.y);
            return PathGeometry::shapePath(stage.shape).translated(center);
        }
        return QPainterPath();
    }
    const QString rawId = idFromKey(id);
    for (const PrepAreaData& area : m_prepAreas) {
        if (area.id != rawId)
            continue;
        const QPointF center = (m_dragging && id == m_dragId)
            ? m_previewCenter : QPointF(area.x, area.y);
        QPainterPath path;
        path.addRect(QRectF(center.x() - area.width / 2.0, center.y() - area.height / 2.0,
                            area.width, area.height));
        return path;
    }
    return QPainterPath();
}

QRectF PrepAreaCanvas::blockSceneRect(const QString& id) const
{
    return blockScenePath(id).boundingRect();
}

QPointF PrepAreaCanvas::blockAnchor(const QString& id) const
{
    if (m_dragging && id == m_dragId)
        return m_previewCenter;
    const QString rawId = idFromKey(id);
    if (isStageKey(id)) {
        for (const StageData& stage : m_stages) {
            if (stage.id == rawId)
                return QPointF(stage.x, stage.y);
        }
    } else {
        for (const PrepAreaData& area : m_prepAreas) {
            if (area.id == rawId)
                return QPointF(area.x, area.y);
        }
    }
    return QPointF();
}

QString PrepAreaCanvas::blockAt(const QPoint& canvasPos) const
{
    const QPointF scenePos = sceneFromCanvas(canvasPos);
    for (auto it = m_prepAreas.crbegin(); it != m_prepAreas.crend(); ++it) {
        if (blockScenePath(prepKey(it->id)).contains(scenePos))
            return prepKey(it->id);
    }
    for (auto it = m_stages.crbegin(); it != m_stages.crend(); ++it) {
        if (blockScenePath(stageKey(it->id)).contains(scenePos))
            return stageKey(it->id);
    }
    return QString();
}

QPointF PrepAreaCanvas::sceneFromCanvas(const QPointF& canvasPos) const
{
    return QPointF((canvasPos.x() - m_origin.x() - m_panOffset.x()) / m_scale,
                   (canvasPos.y() - m_origin.y() - m_panOffset.y()) / m_scale);
}

QRectF PrepAreaCanvas::canvasFromScene(const QRectF& sceneRect) const
{
    return QRectF(m_origin.x() + m_panOffset.x() + sceneRect.left() * m_scale,
                  m_origin.y() + m_panOffset.y() + sceneRect.top() * m_scale,
                  sceneRect.width() * m_scale, sceneRect.height() * m_scale);
}

QPainterPath PrepAreaCanvas::canvasFromScene(const QPainterPath& scenePath) const
{
    QTransform transform;
    transform.translate(m_origin.x() + m_panOffset.x(), m_origin.y() + m_panOffset.y());
    transform.scale(m_scale, m_scale);
    return transform.map(scenePath);
}

QPointF PrepAreaCanvas::snappedToGrid(const QPointF& posCm)
{
    return QPointF(std::round(posCm.x() / kSnapGridCm) * kSnapGridCm,
                   std::round(posCm.y() / kSnapGridCm) * kSnapGridCm);
}

void PrepAreaCanvas::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(QStringLiteral("#242424")));

    const QColor stageColor =
        m_settings ? m_settings->stageColor() : AppSettings::defaultStageColor();
    for (const StageData& stage : m_stages)
        drawBlock(&painter, stageKey(stage.id), stageColor, stage.name);
    for (const PrepAreaData& area : m_prepAreas) {
        drawBlock(&painter, prepKey(area.id),
                  area.color.isValid() ? area.color : stageColor.darker(160), area.name);
    }
}

void PrepAreaCanvas::drawBlock(QPainter* painter, const QString& id, const QColor& fill,
                               const QString& name) const
{
    const QPainterPath path = canvasFromScene(blockScenePath(id));
    const QRectF r = path.boundingRect();
    if (r.isEmpty())
        return;

    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    painter->drawPath(path);

    if (id == m_selectedId) {
        QPen underPen(QColor(QStringLiteral("#1a1a1a")));
        underPen.setWidth(5);
        painter->setPen(underPen);
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path);
        QPen pen(QColor(QStringLiteral("#4a90d9")));
        pen.setWidth(3);
        painter->setPen(pen);
        painter->drawPath(path);
    } else {
        QPen pen(QColor(QStringLiteral("#333333")));
        pen.setWidth(1);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path);
    }

    painter->setPen(QColor(QStringLiteral("#f0f0f0")));
    const QString dims = QStringLiteral("%1 × %2 cm")
        .arg(QString::number(blockSceneRect(id).width()),
             QString::number(blockSceneRect(id).height()));
    painter->drawText(r, Qt::AlignCenter, name + QLatin1Char('\n') + dims);
}

void PrepAreaCanvas::resizeEvent(QResizeEvent* event)
{
    updateTransform();
    QWidget::resizeEvent(event);
}

void PrepAreaCanvas::mousePressEvent(QMouseEvent* event)
{
    if (m_panning || !m_dragId.isEmpty()) {
        event->accept();
        return;
    }
    if (event->button() == Qt::RightButton) {
        m_panning = true;
        m_panMoved = false;
        m_panPressPos = event->pos();
        m_lastPanPos = m_panPressPos;
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        const QString hit = blockAt(event->pos());
        if (!hit.isEmpty()) {
            if (hit != m_selectedId) {
                m_selectedId = hit;
                emit selectionChanged();
                update();
            }
            m_dragId = hit;
            m_dragging = false;
            m_pressPos = event->pos();
            m_grabOffset = blockAnchor(hit) - sceneFromCanvas(event->pos());
            m_previewCenter = blockAnchor(hit);
        }
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void PrepAreaCanvas::mouseMoveEvent(QMouseEvent* event)
{
    if (m_panning) {
        const QPoint pos = event->pos();
        if (!m_panMoved
            && (pos - m_panPressPos).manhattanLength() >= QApplication::startDragDistance())
            m_panMoved = true;
        if (m_panMoved) {
            m_panOffset += QPointF(pos - m_lastPanPos);
            clampPanOffset();
            update();
        }
        m_lastPanPos = pos;
        event->accept();
        return;
    }
    if (!m_dragId.isEmpty()) {
        if (!m_dragging
            && (event->pos() - m_pressPos).manhattanLength() >= QApplication::startDragDistance())
            m_dragging = true;
        if (m_dragging) {
            m_previewCenter = snappedToGrid(sceneFromCanvas(event->pos()) + m_grabOffset);
            update();
        }
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void PrepAreaCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::RightButton && m_panning) {
        m_panning = false;
        unsetCursor();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && !m_dragId.isEmpty()) {
        const QString id = m_dragId;
        const bool moved = m_dragging;
        m_dragId.clear();
        m_dragging = false;
        if (moved) {
            if (isStageKey(id))
                emit stageMoveRequested(idFromKey(id), m_previewCenter.x(), m_previewCenter.y());
            else
                emit prepAreaMoveRequested(idFromKey(id), m_previewCenter.x(), m_previewCenter.y());
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void PrepAreaCanvas::contextMenuEvent(QContextMenuEvent* event)
{
    if (m_panMoved) {
        m_panMoved = false;
        event->accept();
        return;
    }

    const QString hit = blockAt(event->pos());
    const QPointF scenePos = snappedToGrid(sceneFromCanvas(event->pos()));
    if (hit.isEmpty()) {
        QMenu menu(this);
        QAction* addStageAction = menu.addAction(QStringLiteral("新建舞台"));
        QAction* addPrepAction = menu.addAction(QStringLiteral("新建准备区"));
        QAction* chosen = menu.exec(event->globalPos());
        if (chosen == addStageAction)
            emit stageAddRequested(scenePos.x(), scenePos.y());
        else if (chosen == addPrepAction)
            emit prepAreaAddRequested(scenePos.x(), scenePos.y());
        return;
    }

    QMenu menu(this);
    QAction* removeAction = menu.addAction(isStageKey(hit) ? QStringLiteral("删除舞台")
                                                           : QStringLiteral("删除准备区"));
    removeAction->setEnabled(!isStageKey(hit) || m_stages.size() > 1);
    if (menu.exec(event->globalPos()) == removeAction) {
        if (isStageKey(hit))
            emit stageRemoveRequested(idFromKey(hit));
        else
            emit prepAreaRemoveRequested(idFromKey(hit));
    }
}
