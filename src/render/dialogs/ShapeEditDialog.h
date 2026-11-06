#pragma once

// 舞台与道具共用的模态 PropShape 编辑器：只编辑本地副本，取消零变更；确定后由
// 调用方提交（道具走一条撤销命令，舞台在设置页直接提交）。
// 顶部模板按 templateSize 生成矩形/圆形/梯形/三角形；中部 ShapeCanvas 支持 50cm
// 吸附拖顶点、选边改圆心角、边上加点（按弧长比例拆角保形）、Delete/右键删点
// （普通形状至少 3 顶点，2 顶点圆形不可删点）和右键平移（平移后不弹菜单）。采样与渲染共用 PathGeometry；
// 非法中间态可编辑，但合围校验显示首处原因并禁用确定。

#include "data/DataTypes.h"

#include <QDialog>
#include <QSizeF>

class QLabel;
class QDoubleSpinBox;
class QPushButton;
class ShapeCanvas;

class ShapeEditDialog : public QDialog {
    Q_OBJECT
public:
    // initial：进入时的形状；templateSize 控制基础模板尺寸，道具保持默认 100×100
    explicit ShapeEditDialog(const PropShape& initial, QWidget* parent = nullptr,
                             const QSizeF& templateSize = QSizeF(100.0, 100.0));

    PropShape resultShape() const; // accept 后读（= 画布最终形状）

    // 自测钩子：编辑中的本地形状 / 顶点·边中点的画布像素坐标（越界 (-1,-1)）
    PropShape currentShape() const;
    QPoint canvasVertexPos(int index) const;
    QPoint canvasEdgePos(int index) const;

private:
    void revalidate();      // 实时合围校验 → 状态行 + 确定可用性
    void refreshEdgeRow();  // 圆心角行随选中边显隐与回显

    ShapeCanvas* m_canvas = nullptr;
    QDoubleSpinBox* m_edgeAngleSpin = nullptr; // edgeAngleSpin
    QLabel* m_edgeRowLabel = nullptr;          // edgeRowLabel（"边 N（v→w）圆心角"）
    QWidget* m_edgeRow = nullptr;              // edgeAngleRow（无选中边隐藏）
    QLabel* m_statusLabel = nullptr;           // shapeStatusLabel
    QPushButton* m_okButton = nullptr;         // shapeOkButton
    QSizeF m_templateSize;
};
