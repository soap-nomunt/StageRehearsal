#pragma once

// 软件自身常量与 QSettings 持久化设置，和文件数据（FileData）零交叉。

#include <QByteArray>
#include <QColor>
#include <QList>
#include <QSettings>
#include <QStringList>

class AppSettings {
public:
    AppSettings();

    // ---- 常量（单位 cm / 度） ----
    static constexpr double actorRadiusCm         = 30.0;
    static constexpr double screenDefaultWidthCm  = 100.0;
    static constexpr double screenDefaultHeightCm = 10.0;
    static constexpr double arrowKeyStepCm        = 10.0;
    static constexpr double rotationSnapDegrees   = 15.0;

    // 默认值仅作常量保存，用户改动后才写入 QSettings。
    static constexpr bool defaultGridSnapEnabled         = true;
    static constexpr bool defaultGridVisible             = true;
    static constexpr bool defaultKeyframePromptSuppressed = false;
    static constexpr double defaultGridSizeCm            = 100.0;
    static constexpr double defaultSnapRangeCm           = 20.0;

    // 对象默认调色板（创建演员、屏风和道具时按顺序轮转取色）
    static QList<QColor> defaultPalette();

    // 应用级舞台颜色默认值（浅灰：比网格线 #d3d3d3 深、比画布底色 #242424 浅）。
    // 所有舞台共用；默认仅作常量保存，用户在设置页改色后才写入 QSettings。
    static QColor defaultStageColor();

    // ---- 用户设置（QSettings 持久化，setter 立即写入） ----
    bool gridSnapEnabled() const;
    void setGridSnapEnabled(bool enabled);

    bool gridVisible() const;                     // 仅影响显示，不影响吸附
    void setGridVisible(bool visible);

    bool keyframePromptSuppressed() const;
    void setKeyframePromptSuppressed(bool suppressed);

    double gridSizeCm() const;                    // cm
    void setGridSizeCm(double sizeCm);            // ≤ 0 拒绝（除零保护）

    double snapRangeCm() const;                   // cm
    void setSnapRangeCm(double rangeCm);          // ≤ 0 拒绝

    QByteArray windowGeometry() const;
    void setWindowGeometry(const QByteArray& geometry);

    QByteArray windowState() const;
    void setWindowState(const QByteArray& state);

    QColor stageColor() const;                        // 应用级舞台颜色（默认 #a0a0a0），非存档数据
    void setStageColor(const QColor& color);

    // ---- 最近使用列表 ----
    static constexpr int kMaxRecentFiles = 10;        // MRU 上限
    QStringList recentFiles() const;                  // 新 → 旧
    // 去重后置顶：Windows 路径按大小写不敏感比较（保留本次写入的写法），超限截断最旧
    void addRecentFile(const QString& path);
    void removeRecentFile(const QString& path);       // 按同一比较移除（含失效条目清理）

private:
    QSettings m_settings;
};
