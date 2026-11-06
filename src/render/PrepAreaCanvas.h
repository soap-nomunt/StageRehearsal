#pragma once

// 设置页的多舞台/准备区布置画布：只持数据副本，交互经信号交给 SettingsWindow 提交。
// 舞台按 PropShape 轮廓绘制，准备区为矩形；命中先取后添加的准备区，再取后添加的舞台。
// 左键拖拽只更新 50cm 吸附的本地预览，松开发一次移动请求；右键越阈值平移并吞掉菜单，
// 纯右键用于新建/删除。自适应缩放叠加平移偏移，内容始终与画布相交；至少保留一个舞台。

#include "data/DataTypes.h"

#include <QList>
#include <QPainterPath>
#include <QRectF>
#include <QString>
#include <QWidget>

class AppSettings;
class QContextMenuEvent;
class QMouseEvent;

class PrepAreaCanvas : public QWidget {
    Q_OBJECT
public:
    explicit PrepAreaCanvas(const AppSettings* settings, QWidget* parent = nullptr);

    static constexpr double kSnapGridCm = 50.0;
    static QString stageKey(const QString& id) { return QStringLiteral("stage:") + id; }
    static QString prepKey(const QString& id) { return QStringLiteral("prep:") + id; }
    static bool isStageKey(const QString& key) { return key.startsWith(QStringLiteral("stage:")); }
    static QString idFromKey(const QString& key) { return key.mid(key.indexOf(QLatin1Char(':')) + 1); }

    void setContent(const QList<StageData>& stages, const QList<PrepAreaData>& prepAreas);

    QString selectedBlockId() const { return m_selectedId; }
    void setSelectedId(const QString& id);
    QRect blockRectFor(const QString& id) const;

signals:
    void stageMoveRequested(const QString& id, double x, double y);
    void stageAddRequested(double x, double y);
    void stageRemoveRequested(const QString& id);
    void prepAreaMoveRequested(const QString& id, double x, double y);
    void prepAreaAddRequested(double x, double y);
    void prepAreaRemoveRequested(const QString& id);
    void selectionChanged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    void updateTransform();
    void clampPanOffset();
    void drawBlock(QPainter* painter, const QString& id, const QColor& fill,
                   const QString& name) const;
    bool hasBlock(const QString& id) const;
    QPainterPath blockScenePath(const QString& id) const;
    QRectF blockSceneRect(const QString& id) const;
    QPointF blockAnchor(const QString& id) const;
    QString blockAt(const QPoint& canvasPos) const;
    QPointF sceneFromCanvas(const QPointF& canvasPos) const;
    QRectF canvasFromScene(const QRectF& sceneRect) const;
    QPainterPath canvasFromScene(const QPainterPath& scenePath) const;
    static QPointF snappedToGrid(const QPointF& posCm);

    const AppSettings* m_settings = nullptr;
    QList<StageData> m_stages;
    QList<PrepAreaData> m_prepAreas;
    QString m_selectedId;

    QRectF m_contentBBox;
    double m_scale = 1.0;
    QPointF m_origin;
    QPointF m_panOffset;

    bool m_panning = false;
    bool m_panMoved = false;
    QPoint m_panPressPos;
    QPoint m_lastPanPos;

    QString m_dragId;
    bool m_dragging = false;
    QPoint m_pressPos;
    QPointF m_grabOffset;
    QPointF m_previewCenter;
};
