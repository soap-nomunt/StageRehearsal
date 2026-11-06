#pragma once

// 主场景：多舞台 PropShape 轮廓、网格、固定原点、台下准备区与对象 Item。
// 舞台和准备区画在背景层，主视口只读，只能经设置页编辑；对象按 FileData 全量重建，
// 重建后按 SelectionModel 恢复高亮。1 场景单位 = 1cm，x 向右、y 向下，原点固定。
// 图元显示 TimelinePlayer 当前时刻插值而非静态 transform；命令被拒时由 StageView
// 调 applyDisplayTransforms 回弹。sceneRect/resetView 使用舞台与准备区的总包围盒。
// 双帧段绘制前帧不透明、后帧 0.4 透明的幽灵和恒宽路径线；PathGeometry 同时供
// 路径渲染与插值采样。幽灵位姿取关键帧数据，不参与选中、命中或显示值驱动。
// activePath 叠加缩放恒定尺寸的路径点标记；拖拽只改本地预览，松开提交后重建回喂，
// 阻挡预览标红并在手势结束时清除。

#include <QGraphicsScene>
#include <QPainterPath>
#include <QRectF>

#include <optional>

#include <QPair>

#include "business/EditorCore.h" // SegmentRef / ActivePathRef

class RuntimeData;
class SelectionModel;
class StageObjectItem;
class TimelinePlayer;
class QGraphicsPathItem;
class QGraphicsEllipseItem;

class StageScene : public QGraphicsScene
{
    Q_OBJECT

public:
    explicit StageScene(RuntimeData* runtimeData, SelectionModel* selection,
                        TimelinePlayer* player, QObject* parent = nullptr);

    QList<QPainterPath> stagePaths() const;
    QRectF contentRect() const;

    // 按 RuntimeData::fileData() 全量重建（fileDataChanged 触发），并恢复选中高亮
    void rebuild();

    // 按 TimelinePlayer 当前时刻值刷新全部图元的位置/朝向（不改数据）
    void applyDisplayTransforms();

    // 视口手势用的命中查询
    StageObjectItem* itemById(const QString& id) const;
    StageObjectItem* topStageItemAt(const QPointF& scenePos) const; // 最上层演员/屏风/道具，无则空
    QList<StageObjectItem*> stageItems() const;

    // 双帧段选中态：设置/清除幽灵与路径覆盖物；nullopt = 态消失移除
    void setActiveSegment(const std::optional<SegmentRef>& segment);
    // 选中路径：路径点标记随其显隐；nullopt = 仅段可视化（无标记）
    void setActivePath(const std::optional<ActivePathRef>& path);
    // 路径点拖拽预览（只动本地预览不写数据，松开提交后由重建回喂正式值）
    void setPathPointPreview(const std::optional<QPair<int, QPointF>>& preview);
    // 阻挡预览标红：拖拽预览穿入禁区时路径线变红；松开回弹清除
    void setPathPreviewBlocked(bool blocked);

    // 自测钩子：段路径折线（场景坐标 cm，含采样点；无段 = 空表）
    QList<QPointF> segmentPathPolyline() const { return m_segmentPolyline; }
    // 自测钩子：路径点标记位置（场景坐标 cm；无选中路径 = 空表）
    QList<QPointF> pathPointMarkerPositions() const;
    // 自测钩子：当前路径线是否阻挡标红
    bool pathPreviewBlocked() const { return m_pathPreviewBlocked; }

protected:
    void drawBackground(QPainter* painter, const QRectF& rect) override;

private:
    void applySelectionHighlight(); // 按 SelectionModel 的 id 刷新全部图元高亮
    void refreshSegmentOverlay();   // 按 m_segment/m_activePath 重建幽灵与路径覆盖物

    RuntimeData* m_runtimeData = nullptr; // 不拥有
    SelectionModel* m_selection = nullptr; // 不拥有
    TimelinePlayer* m_player = nullptr;    // 不拥有
    struct StageVisual {
        QString name;
        QPainterPath path;
    };
    QList<StageVisual> m_stageVisuals;

    std::optional<SegmentRef> m_segment;         // 双帧段引用（运行时状态）
    std::optional<ActivePathRef> m_activePath;   // 选中路径（运行时状态）
    QList<StageObjectItem*> m_segmentGhosts;     // 前帧（不透明）+ 后帧（0.4）幽灵
    QGraphicsPathItem* m_segmentPathItem = nullptr; // 恒宽路径折线（阻挡预览红色，否则白色）
    QList<QGraphicsEllipseItem*> m_pointMarkers;    // 路径点标记（选中路径时）
    QList<QPointF> m_segmentPolyline;               // 最近一次渲染的折线（视口命中测试共享）
    std::optional<QPair<int, QPointF>> m_pathPointPreview; // 拖拽预览中的路径点（下标+位置）
    bool m_pathPreviewBlocked = false;              // 预览穿入禁区标红
};
