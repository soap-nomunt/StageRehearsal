#include "StageScene.h"

#include "ActorItem.h"
#include "PropItem.h"
#include "RenderUtil.h"
#include "ScreenItem.h"
#include "StageObjectItem.h"
#include "business/PathGeometry.h"
#include "business/SelectionModel.h"
#include "business/TimelinePlayer.h"
#include "data/AppSettings.h"
#include "data/RuntimeData.h"

#include <QGraphicsEllipseItem>
#include <QGraphicsPathItem>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

StageScene::StageScene(RuntimeData* runtimeData, SelectionModel* selection,
                       TimelinePlayer* player, QObject* parent)
    : QGraphicsScene(parent)
    , m_runtimeData(runtimeData)
    , m_selection(selection)
    , m_player(player)
{
    connect(m_runtimeData, &RuntimeData::fileDataChanged, this, &StageScene::rebuild);
    connect(m_selection, &SelectionModel::selectionChanged,
            this, &StageScene::applySelectionHighlight);
    // 游标移动/播放 tick/数据重算后，图元跟随当前时刻插值结果
    connect(m_player, &TimelinePlayer::currentTimeChanged,
            this, [this](double) { applyDisplayTransforms(); });
    rebuild();
}

void StageScene::rebuild()
{
    clear();
    // clear() 连幽灵/路径/标记一起删了：重置覆盖物句柄，末尾按段引用重铺
    m_segmentGhosts.clear();
    m_segmentPathItem = nullptr;
    m_pointMarkers.clear();

    const FileData& file = m_runtimeData->fileData();
    for (const ObjectData& object : file.objects) {
        switch (object.type) {
        case ObjectType::Actor:
            addItem(new ActorItem(object));
            break;
        case ObjectType::Screen:
            addItem(new ScreenItem(object));
            break;
        case ObjectType::Prop:
            addItem(new PropItem(object));
            break;
        case ObjectType::Group:
            break; // 空对象：纯组织节点，不进视口
        }
    }

    m_stageVisuals.clear();
    for (const StageData& stage : file.stages) {
        m_stageVisuals.append({ stage.name,
                                PathGeometry::shapePath(stage.shape).translated(stage.x, stage.y) });
    }

    // 舞台与准备区总包围盒四周留出平移余量，稳定滚动条范围。
    const QRectF content = contentRect();
    const double margin = qMax(content.width(), content.height());
    setSceneRect(content.adjusted(-margin, -margin, margin, margin));

    applySelectionHighlight();
    applyDisplayTransforms();
    refreshSegmentOverlay();

    update(); // 重绘依赖文件数据与软件设置的背景
}

void StageScene::applyDisplayTransforms()
{
    const FileData& file = m_runtimeData->fileData();
    for (const ObjectData& object : file.objects) {
        if (object.type == ObjectType::Group)
            continue; // 空对象不进视口（演员/屏风/道具按当前时刻插值驱动）
        StageObjectItem* item = itemById(object.id);
        if (!item)
            continue;
        const Transform value =
            TimelinePlayer::interpolate(object, file.paths, m_player->currentTime());
        item->setPos(value.x, value.y);
        item->setRotation(RenderUtil::toQtRotation(value.rotation));
    }
}

QList<QPainterPath> StageScene::stagePaths() const
{
    QList<QPainterPath> paths;
    for (const StageVisual& stage : m_stageVisuals)
        paths.append(stage.path);
    return paths;
}

QRectF StageScene::contentRect() const
{
    QRectF content;
    bool first = true;
    for (const StageVisual& stage : m_stageVisuals) {
        const QRectF bounds = stage.path.boundingRect();
        if (bounds.isEmpty())
            continue;
        content = first ? bounds : content.united(bounds);
        first = false;
    }
    for (const PrepAreaData& area : m_runtimeData->fileData().prepAreas) {
        const QRectF bounds(area.x - area.width / 2.0, area.y - area.height / 2.0,
                            area.width, area.height);
        content = first ? bounds : content.united(bounds);
        first = false;
    }
    return first ? QRectF(-1.0, -1.0, 2.0, 2.0) : content;
}

StageObjectItem* StageScene::itemById(const QString& id) const
{
    for (QGraphicsItem* item : items()) {
        if (auto* stageItem = dynamic_cast<StageObjectItem*>(item)) {
            if (!stageItem->isGhost() && stageItem->objectId() == id)
                return stageItem;
        }
    }
    return nullptr;
}

StageObjectItem* StageScene::topStageItemAt(const QPointF& scenePos) const
{
    // items() 返回按叠放次序自上而下排列；幽灵不参与命中
    for (QGraphicsItem* item : items(scenePos)) {
        if (auto* stageItem = dynamic_cast<StageObjectItem*>(item)) {
            if (!stageItem->isGhost())
                return stageItem;
        }
    }
    return nullptr;
}

QList<StageObjectItem*> StageScene::stageItems() const
{
    QList<StageObjectItem*> result;
    for (QGraphicsItem* item : items()) {
        if (auto* stageItem = dynamic_cast<StageObjectItem*>(item)) {
            if (!stageItem->isGhost()) // 幽灵不进选中/高亮/框选等对象遍历
                result.append(stageItem);
        }
    }
    return result;
}

void StageScene::applySelectionHighlight()
{
    for (StageObjectItem* item : stageItems())
        item->setHighlighted(m_selection->isSelected(item->objectId()));
}

// ---- 双帧选中态可视化----

void StageScene::setActiveSegment(const std::optional<SegmentRef>& segment)
{
    m_segment = segment;
    refreshSegmentOverlay();
}

void StageScene::setActivePath(const std::optional<ActivePathRef>& path)
{
    m_activePath = path;
    refreshSegmentOverlay();
}

void StageScene::setPathPointPreview(const std::optional<QPair<int, QPointF>>& preview)
{
    m_pathPointPreview = preview;
    refreshSegmentOverlay();
}

void StageScene::setPathPreviewBlocked(bool blocked)
{
    if (m_pathPreviewBlocked == blocked)
        return;
    m_pathPreviewBlocked = blocked;
    refreshSegmentOverlay();
}

QList<QPointF> StageScene::pathPointMarkerPositions() const
{
    QList<QPointF> positions;
    for (const QGraphicsEllipseItem* marker : m_pointMarkers)
        positions.append(marker->pos());
    return positions;
}

void StageScene::refreshSegmentOverlay()
{
    // 先清旧覆盖物（QGraphicsItem 析构自动离场景）
    for (StageObjectItem* ghost : m_segmentGhosts)
        delete ghost;
    m_segmentGhosts.clear();
    delete m_segmentPathItem;
    m_segmentPathItem = nullptr;
    for (QGraphicsEllipseItem* marker : m_pointMarkers)
        delete marker;
    m_pointMarkers.clear();
    m_segmentPolyline.clear();

    if (!m_segment)
        return;

    // 解析对象与两帧（防御：对象/帧缺失则整体不画；态清除由 TimelineCanvas 侧保证）
    const ObjectData* target = nullptr;
    for (const ObjectData& object : m_runtimeData->fileData().objects) {
        if (object.id == m_segment->objectId) {
            target = &object;
            break;
        }
    }
    if (!target)
        return;
    const Keyframe* fromKey = nullptr;
    const Keyframe* toKey = nullptr;
    for (const Keyframe& key : target->keyframes) {
        if (qAbs(key.t - m_segment->from) <= TimelinePlayer::kTimeEpsilon)
            fromKey = &key;
        if (qAbs(key.t - m_segment->to) <= TimelinePlayer::kTimeEpsilon)
            toKey = &key;
    }
    if (!fromKey || !toKey)
        return;
    const QPointF fromPos(fromKey->x, fromKey->y);
    const QPointF toPos(toKey->x, toKey->y);

    // 路径数据工作副本：拖拽预览中的路径点取预览位置（不写数据）
    PathData pathWorking;
    const PathData* pathData = PathGeometry::findPathData(
        m_runtimeData->fileData().paths, m_segment->objectId, m_segment->from,
        m_segment->to);
    if (pathData) {
        pathWorking = *pathData;
        if (m_pathPointPreview && m_pathPointPreview->first >= 0
            && m_pathPointPreview->first < pathWorking.points.size()) {
            pathWorking.points[m_pathPointPreview->first] =
                PathPoint { m_pathPointPreview->second.x(), m_pathPointPreview->second.y() };
        }
    }

    // 路径折线：段内有 PathData → 复合曲线采样（与插值同一实现）；否则直线
    if (pathData)
        m_segmentPolyline = PathGeometry::samplePath(pathWorking, fromPos, toPos);
    else
        m_segmentPolyline = { fromPos, toPos };

    // 直线/弧线统一画为恒宽折线，置于对象与幽灵之下；阻挡预览改红色。
    QPainterPath linePath(m_segmentPolyline.first());
    for (int i = 1; i < m_segmentPolyline.size(); ++i)
        linePath.lineTo(m_segmentPolyline.at(i));
    QPen linePen(m_pathPreviewBlocked ? QColor(QStringLiteral("#e74c3c"))
                                      : QColor(Qt::white));
    linePen.setCosmetic(true);
    linePen.setWidth(2);
    m_segmentPathItem = addPath(linePath, linePen);
    m_segmentPathItem->setZValue(-2.0);

    // 路径点标记：仅选中路径（activePath 命中当前段）时显示；缩放恒定尺寸
    // （ItemIgnoresTransformations），选中点蓝色高亮；预览拖拽随动
    if (pathData && m_activePath && m_activePath->segment == *m_segment) {
        for (int i = 0; i < pathWorking.points.size(); ++i) {
            const bool selected = m_activePath->pointIndex == i;
            auto* marker = new QGraphicsEllipseItem(-5.0, -5.0, 10.0, 10.0);
            marker->setFlag(QGraphicsItem::ItemIgnoresTransformations);
            marker->setPos(pathWorking.points.at(i).x, pathWorking.points.at(i).y);
            QPen markerPen(QColor(QStringLiteral("#202020")));
            markerPen.setCosmetic(true);
            marker->setPen(markerPen);
            marker->setBrush(selected ? QColor(QStringLiteral("#4a90d9")) // 选中高亮蓝
                                      : QColor(Qt::white));
            marker->setZValue(-0.5); // 路径线之上、幽灵与对象之下
            addItem(marker);
            m_pointMarkers.append(marker);
        }
    }

    // 幽灵复用对象图元但取关键帧位姿；setGhost 使其被选中、命中和显示值遍历跳过。
    const auto makeGhost = [this, target](const Keyframe& key, qreal opacity) {
        StageObjectItem* ghost = nullptr;
        switch (target->type) {
        case ObjectType::Actor:  ghost = new ActorItem(*target);  break;
        case ObjectType::Screen: ghost = new ScreenItem(*target); break;
        case ObjectType::Prop:   ghost = new PropItem(*target);   break;
        default: return static_cast<StageObjectItem*>(nullptr); // 空对象不渲染
        }
        ghost->setGhost(true);
        ghost->setPos(key.x, key.y);
        ghost->setRotation(RenderUtil::toQtRotation(key.rotation));
        ghost->setOpacity(opacity);
        ghost->setZValue(-1.0); // 路径线之上、正常对象之下
        addItem(ghost);
        return ghost;
    };
    if (StageObjectItem* ghost = makeGhost(*fromKey, 1.0))
        m_segmentGhosts.append(ghost);
    if (StageObjectItem* ghost = makeGhost(*toKey, 0.4))
        m_segmentGhosts.append(ghost);
}

void StageScene::drawBackground(QPainter* painter, const QRectF& rect)
{
    painter->fillRect(rect, QColor(QStringLiteral("#242424")));
    for (const StageVisual& stage : m_stageVisuals)
        painter->fillPath(stage.path, m_runtimeData->settings().stageColor());

    // 舞台与准备区仅在设置页编辑，主视口背景层只读；准备区独立色优先，
    // invalid 回退舞台色深色变体（与 PrepAreaCanvas 同式），填充压在网格之下。
    for (const PrepAreaData& area : m_runtimeData->fileData().prepAreas) {
        const QColor fill = area.color.isValid() ? area.color
            : m_runtimeData->settings().stageColor().darker(160);
        painter->fillRect(QRectF(area.x - area.width / 2.0, area.y - area.height / 2.0,
                                 area.width, area.height),
                          fill);
    }

    // 网格：间距读用户设置（设置窗口可调，默认 100cm）；浅灰 cosmetic 笔宽恒为 1px，
    // 不随缩放变化；可见性由设置开关控制（仅影响显示，不影响吸附）
    if (m_runtimeData->settings().gridVisible()) {
        const double grid = m_runtimeData->settings().gridSizeCm();
        QPen gridPen(QColor(QStringLiteral("#d3d3d3")));
        gridPen.setCosmetic(true);
        painter->setPen(gridPen);
        for (double x = std::floor(rect.left() / grid) * grid; x <= rect.right(); x += grid)
            painter->drawLine(QPointF(x, rect.top()), QPointF(x, rect.bottom()));
        for (double y = std::floor(rect.top() / grid) * grid; y <= rect.bottom(); y += grid)
            painter->drawLine(QPointF(rect.left(), y), QPointF(rect.right(), y));
    }

    QPen stagePen(QColor(QStringLiteral("#333333")));
    stagePen.setCosmetic(true);
    painter->setBrush(Qt::NoBrush);
    const double deviceScale = painter->worldTransform().m11();
    for (const StageVisual& stage : m_stageVisuals) {
        painter->setPen(stagePen);
        painter->drawPath(stage.path);
        painter->save();
        painter->translate(stage.path.boundingRect().topLeft());
        if (deviceScale > 1e-9)
            painter->scale(1.0 / deviceScale, 1.0 / deviceScale);
        painter->setPen(QColor(QStringLiteral("#e8e8e8")));
        painter->drawText(QPointF(6.0, 18.0), stage.name);
        painter->restore();
    }

    // 准备区描边 + 名称标签（左上角）压在网格之上；标签字号恒定（抵消视图缩放）
    QPen prepPen(QColor(QStringLiteral("#4a4a4a")));
    prepPen.setCosmetic(true);
    for (const PrepAreaData& area : m_runtimeData->fileData().prepAreas) {
        const QRectF areaRect(area.x - area.width / 2.0, area.y - area.height / 2.0,
                              area.width, area.height);
        painter->setPen(prepPen);
        painter->drawRect(areaRect);
        painter->save();
        painter->translate(areaRect.topLeft());
        if (deviceScale > 1e-9)
            painter->scale(1.0 / deviceScale, 1.0 / deviceScale);
        painter->setPen(QColor(QStringLiteral("#e8e8e8")));
        painter->drawText(QPointF(6.0, 18.0), area.name);
        painter->restore();
    }

    // 原点标记：红十字 + 小圆（项目固定参考原点 (0,0)）
    QPen originPen(QColor(QStringLiteral("#c0392b")));
    originPen.setCosmetic(true);
    painter->setPen(originPen);
    constexpr double armCm = 25.0;
    painter->drawLine(QPointF(-armCm, 0.0), QPointF(armCm, 0.0));
    painter->drawLine(QPointF(0.0, -armCm), QPointF(0.0, armCm));
    painter->drawEllipse(QPointF(0.0, 0.0), 5.0, 5.0);
}
