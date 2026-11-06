#pragma once

// Inspector：演员/屏风/道具编辑名称、位置、朝向和颜色，屏风另含大小，空对象仅名称；
// 多选/无选中显示占位，空名/重名拒绝并回显。位置/朝向回显 TimelinePlayer 当前时刻
// 插值，提交按游标处关键帧规则走命令。
// 路径选中优先于对象表单：编辑连线类型、逐段圆心角和选中点弧长比例 t，显示派生
// 名称及段时长/弧长；圆心角行仅在段或行数变化时重建，避免输入抖动。
// 道具另含 0.1~100 倍缩放（步进 0.1）、X/Y 同增量绑定、站立开关、ShapeEditDialog
// 和只读实际尺寸；形状确定后提交一条命令。资源选中优先显示图片缓存预览或音频试听。

#include <QWidget>

#include <QList>
#include <QString>

#include "business/EditorCore.h" // SegmentRef

class EditorCore;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;
class ResourcePreviewLabel;
struct ObjectData;

class InspectorPanel : public QWidget {
    Q_OBJECT
public:
    explicit InspectorPanel(EditorCore* editorCore, QWidget* parent = nullptr);

private:
    void refresh();          // 选中或数据变化时刷新表单
    void commitName();       // 改名（重名/空名拒绝并提示、恢复原名）
    void commitTransform();  // 位置/朝向数值框提交
    void commitSize();       // 屏风大小
    void pickColor();        // 色块按钮 + QColorDialog

    // ---- 路径页 ----
    void refreshPathPage();  // 按 activePath 回显（名称/类型/圆心角行/t/段时长弧长）
    void rebuildPathAngleRows(int legCount); // 结构变化才重建圆心角行（防输入抖动）
    void commitPathType(int index);          // 连线下拉：直线/弧线
    void commitPathPointT();                 // 选中路径点 t 提交（滑动重定位）
    // ---- 道具页 ----
    void commitPropScale();    // scaleX/scaleY 提交（绑定时另一方同步增减同一增量）
    void commitPropStandable(); // 可供站立开关提交
    void editPropShape();      // 编辑形状：模态编辑器 → 确定一条命令入撤销栈
    double propShapeWidth(const ObjectData& object) const;  // 未缩放形状包围盒宽
    double propShapeDepth(const ObjectData& object) const;  // 未缩放形状包围盒深
    // ---- 资源页 ----
    void refreshResourcePage();   // 资源信息/预览（图片按 id+路径缓存，音频交播放器）
    void commitResourceName();    // 别名编辑：空名/重名拒绝并恢复
    void updateAudioControls();   // 播放器状态/位置/时长 → 按钮与文本（轻量）
    void playActiveResource();    // 首次播放前确保播放器已加载当前音频
    void clearResourcePreviewCache(); // 离开资源页/资源变化时清缓存（不重启试听）

    const ObjectData* currentObject() const; // 当前单选对象，否则空
    void updateColorButton(QPushButton* button, const QColor& color) const;

    EditorCore* m_editorCore = nullptr; // 不拥有

    QStackedWidget* m_stack = nullptr;
    QLabel* m_emptyLabel = nullptr;     // 多选/无选中占位页

    // 演员表单
    QLineEdit* m_actorName = nullptr;
    QDoubleSpinBox* m_actorX = nullptr;
    QDoubleSpinBox* m_actorY = nullptr;
    QDoubleSpinBox* m_actorRotation = nullptr;
    QPushButton* m_actorColor = nullptr;

    // 屏风表单
    QLineEdit* m_screenName = nullptr;
    QDoubleSpinBox* m_screenX = nullptr;
    QDoubleSpinBox* m_screenY = nullptr;
    QDoubleSpinBox* m_screenRotation = nullptr;
    QDoubleSpinBox* m_screenW = nullptr;
    QDoubleSpinBox* m_screenH = nullptr;
    QPushButton* m_screenColor = nullptr;

    // 空对象表单（纯组织节点：只有名称）
    QLineEdit* m_groupName = nullptr;

    // 路径页
    QWidget* m_pathPage = nullptr;
    QLineEdit* m_pathName = nullptr;          // pathNameEdit（派生只读）
    QComboBox* m_pathType = nullptr;          // pathTypeCombo（直线/弧线）
    QList<QLabel*> m_pathAngleLabels;         // 圆心角行标签（结构重建时换）
    QList<QDoubleSpinBox*> m_pathAngleSpins;  // pathLegAngleSpin%1（逐段）
    QWidget* m_pathPointTRow = nullptr;       // 选中路径点 t 行（无选中点隐藏）
    QDoubleSpinBox* m_pathPointT = nullptr;   // pathPointTSpin（弧长百分比 0~1）
    QLabel* m_pathMetrics = nullptr;          // pathMetricsLabel（段时长/弧长只读）
    QVBoxLayout* m_pathAnglesLayout = nullptr; // 圆心角行容器（结构重建时清空重排）
    SegmentRef m_pathAngleSegment;            // 圆心角行结构对应的段（变了才重建）
    bool m_pathAngleSegmentValid = false;
    int m_pathAngleLegCount = -1;

    // 道具页
    QWidget* m_propPage = nullptr;
    QLineEdit* m_propName = nullptr;              // propNameEdit
    QDoubleSpinBox* m_propX = nullptr;            // propXSpin
    QDoubleSpinBox* m_propY = nullptr;            // propYSpin
    QDoubleSpinBox* m_propRotation = nullptr;     // propRotSpin
    QPushButton* m_propColor = nullptr;           // propColorButton
    QDoubleSpinBox* m_propScaleX = nullptr;       // propScaleXSpin
    QDoubleSpinBox* m_propScaleY = nullptr;       // propScaleYSpin
    QPushButton* m_propScaleLink = nullptr;       // propScaleLinkButton（checkable 绑定切换）
    QCheckBox* m_propStandable = nullptr;         // propStandableCheck
    QPushButton* m_propEditShape = nullptr;       // propEditShapeButton（打开形状编辑器）
    QLabel* m_propActualSize = nullptr;           // propActualSizeLabel（只读实际尺寸）

    // 资源页
    QWidget* m_resourcePage = nullptr;
    QLineEdit* m_resourceName = nullptr;          // resourceNameEdit（可编辑别名）
    QLabel* m_resourceType = nullptr;             // resourceTypeLabel
    QLabel* m_resourceOriginalName = nullptr;     // resourceOriginalNameLabel
    QLabel* m_resourceRelativePath = nullptr;     // resourceRelativePathLabel
    QLabel* m_resourceFileSize = nullptr;         // resourceFileSizeLabel
    QLabel* m_resourceFileStatus = nullptr;       // resourceFileStatusLabel
    QStackedWidget* m_resourceMediaStack = nullptr; // resourceMediaStack（图片页/音频页）
    QWidget* m_resourceImagePage = nullptr;
    ResourcePreviewLabel* m_resourceImagePreview = nullptr; // resourceImagePreview
    QLabel* m_resourceImageInfo = nullptr;        // resourceImageInfoLabel
    QWidget* m_resourceAudioPage = nullptr;
    QLabel* m_resourceAudioStatus = nullptr;      // resourceAudioStatusLabel
    QLabel* m_resourceAudioTime = nullptr;        // resourceAudioTimeLabel
    QPushButton* m_resourcePlay = nullptr;        // resourcePlayButton
    QPushButton* m_resourcePause = nullptr;       // resourcePauseButton
    QPushButton* m_resourceStop = nullptr;        // resourceStopButton
    QString m_resourceShownId;                    // 图片缓存对应的资源 id
    QString m_resourceShownPath;                  // 图片缓存对应的绝对路径
    bool m_resourceImageValid = false;

    bool m_updating = false; // 刷新表单期间屏蔽提交槽，防信号回环
};
