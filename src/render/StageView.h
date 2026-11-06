#pragma once

// 主视口：滚轮以鼠标为中心缩放，右键拖动平移（平移后不弹菜单），不做相机旋转。
// 默认比例 1:50：屏幕 1cm 对应场景 50cm，按逻辑 DPI 换算。
// 左键手势统一在此实现：单击/Ctrl 多选、空白框选（中心点判定）、网格吸附移动、
// 朝向手柄旋转与方向键微调；图元不接收鼠标按键。纯右键弹对象 Create/复制/粘贴/
// 删除菜单。悬停手柄/本体/空白分别显示旋转/移动/默认指针，拖拽期间保持并在结束后恢复。
// 双帧路径命中顺序为对象 > 路径点（7px）> 白线（5px）；点选设置 activePath，
// 路径点支持拖拽预览后一次提交、Delete 删除和方向键微调；右键可加点/恢复直线/删点。

#include <QGraphicsView>
#include <QHash>
#include <QPoint>
#include <QPointF>

#include <functional>

class EditorCore;
class QRubberBand;
class StageObjectItem;
class StageScene;

class StageView : public QGraphicsView
{
    Q_OBJECT

public:
    explicit StageView(StageScene* scene, EditorCore* editorCore, QWidget* parent = nullptr);

    // 恢复默认比例 1:50，并将视野中心对准内容包围盒（舞台 ∪ 准备区）中心
    void resetView();

protected:
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    enum class DragMode {
        None,      // 无手势
        MaybeMove, // 按下在对象上，待判定位移
        Moving,    // 拖拽移动中（只动图元不写数据，松开一次性提交命令）
        Rotating,  // 拖拽朝向手柄中
        MaybeBand, // 按下在空白处，待判定框选
        Banding,   // 框选中（自绘橡皮筋，中心点判定）
        MaybePathPoint,  // 按下在路径点上，待判定位移
        MovingPathPoint, // 拖拽路径点中（本地预览，松开一次性提交命令）
    };

    double defaultScale() const; // 1:50 换算结果（随屏幕 DPI）

    // 按 AppSettings 的网格间距与吸附范围逐轴吸附
    QPointF snappedPoint(const QPointF& posCm) const;

    StageObjectItem* itemAtViewPos(const QPoint& viewPos) const;
    // 悬停指针反馈：按 viewPos 命中结果设置指针（手柄 → 旋转意图，本体 → 移动意图，空白 → 箭头）
    void updateHoverCursor(const QPoint& viewPos);
    void showContextMenu(const QPoint& viewPos);
    // 双帧态路径命中（屏像素）——路径点（≤7px，返回下标，无命中 -1）
    // 优先于白线（≤5px）；命中数据取场景当前渲染的折线/标记（同一采样实现）
    int pathPointAtViewPos(const QPoint& viewPos) const;
    bool pathLineAtViewPos(const QPoint& viewPos) const;
    // 打帧询问回调：业务层只在需要询问时调用
    std::function<bool()> keyframeConfirmCallback() const;

    static constexpr double kScaleDenominator = 50.0; // 1:50
    static constexpr double kMinScale = 0.05;
    static constexpr double kMaxScale = 4.0;
    static constexpr double kZoomFactor = 1.2; // 每格滚轮

    StageScene* m_scene = nullptr;       // 不拥有
    EditorCore* m_editorCore = nullptr;  // 不拥有

    // 右键平移
    bool m_panning = false;              // 右键按住中
    bool m_panMoved = false;             // 已超过拖动阈值（区分纯右键点击）
    QPoint m_panPressPos;
    QPoint m_lastPanPos;

    // 左键手势
    DragMode m_dragMode = DragMode::None;
    QPoint m_pressPos;                   // 按下点（视图坐标）
    QPointF m_pressScenePos;             // 按下点（场景坐标，cm）
    bool m_pressCtrl = false;            // 按下时 Ctrl 状态
    QString m_pendingToggleId;           // Ctrl 按下已选中对象：松开未拖动才反选
    QString m_primaryId;                 // 拖拽主对象（吸附以其落点为准）
    QHash<QString, QPointF> m_dragStartPositions; // 拖拽起点位置（id → cm，取显示值）
    QString m_rotateId;
    double m_rotateStartRotation = 0.0; // 旋转手势起点的显示角度（数据角度制）
    QRubberBand* m_rubberBand = nullptr;
    int m_pathPointIndex = -1;          // 拖拽中的路径点下标
};
