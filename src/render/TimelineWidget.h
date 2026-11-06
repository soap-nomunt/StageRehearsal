#pragma once

// 时间轴面板：工具行 + 画布（标尺、场次标签、可折叠对象轨道、音轨与游标）。
// 关键帧、标签、轨道、音轨和片段编辑均走 EditorCore 命令入撤销栈；音频片段仅在
// 左右边缘做本地裁剪预览，松开一次提交。轨道随 fileDataChanged 重建并保留折叠态。
// Ctrl+滚轮在 2~200px/s 间缩放；左侧名列按滚动偏移钉住。
//
// 画布局部选择互斥：游标、关键帧（Ctrl 多选）、标签、对象轨道、音轨、音频片段；
// 对象轨道与 SelectionModel 双向联动。恰好选中同对象相邻两帧时派生 SegmentRef，
// 驱动主视口幽灵与路径；选择变化、播放、文件替换或命令破坏相邻性时清除。
// ShortcutOverride 按画布选择与剪贴板状态仲裁 Delete/Ctrl+C/Ctrl+V，其它情况落回
// 主窗口对象语义；←/→ 按选择类型以 0.5s 步进。

#include <QWidget>

#include <QHash>
#include <QString>

#include <functional>

class EditorCore;
class QComboBox;
class QLabel;
class QPushButton;
class TimelineCanvas;

class TimelineWidget : public QWidget {
    Q_OBJECT
public:
    using SaveGate = std::function<bool()>;

    TimelineWidget(EditorCore* editorCore, SaveGate ensureSaved, QWidget* parent = nullptr);

    // 布局常量（名列宽/标尺高/标签行高；供自测换算坐标）
    static constexpr int kNameColW = 140;
    static constexpr int kRulerH = 22;
    static constexpr int kLabelRowH = 20;

    double pxPerSec() const;

    // 供自测：对象轨道上时刻 t 处的画布坐标（无轨道返回 (-1,-1)）
    QPoint canvasPosFor(const QString& objectId, double t) const;
    QPoint canvasPosForAudioClip(const QString& trackId, const QString& clipId) const;

private:
    struct ResourceProbeHandlers {
        std::function<void(qint64)> ready;
        std::function<void(const QString&)> failed;
    };

    void updateTransport(); // 播放按钮文案 / 时刻读数 / 打帧按钮可用性
    void addLabelAtCursor(); // “＋标签”：游标处添加，自动命名 第N幕（去重）
    void addAudioTrack();
    QString targetAudioTrackId();
    void importAudioAtCursor();
    void importAudioToTrack(const QString& trackId);
    void addExistingAudioToTrack(const QString& trackId);
    void beginAddExistingAudio(const QString& trackId, const QString& resourceId);
    void rebindAudioClip(const QString& trackId, const QString& clipId);

    EditorCore* m_editorCore = nullptr; // 不拥有
    SaveGate m_ensureSaved;

    QPushButton* m_keyframeButton = nullptr;
    QPushButton* m_playButton = nullptr;
    QComboBox* m_speedCombo = nullptr;
    QLabel* m_timeReadout = nullptr;
    QPushButton* m_addLabelButton = nullptr;
    QPushButton* m_addAudioTrackButton = nullptr;
    QPushButton* m_importAudioButton = nullptr;
    TimelineCanvas* m_canvas = nullptr;
    QHash<QString, std::function<void(qint64, const QString&)>> m_fileProbeHandlers;
    QHash<QString, QHash<QString, ResourceProbeHandlers>> m_resourceProbeHandlers;
    QHash<QString, QString> m_audioRebindTokens;
};
