#pragma once

// 非模态单例设置窗口：顶部搜索、左侧分类导航、右侧 QStackedWidget 设置页。
// 无 OK/Cancel，改动即时生效；关闭只隐藏并保留实例。搜索命中行重挂到专用结果页，
// 控件始终只有一份；清空后按创建顺序挂回原页并恢复导航选中的分类。
//
// 舞台页左侧为 PrepAreaCanvas，右侧为选中舞台/准备区的属性页。多舞台与准备区的布局
// 及属性属于文件数据；新建、删除、拖动和编辑在设置页直接提交，不入撤销栈，主视口只读。
// 舞台名称/位置与准备区数值在 editingFinished 提交；舞台和道具共用 PropShape 及
// ShapeEditDialog，舞台形状确定后直接提交。准备区颜色 invalid 表示跟随舞台色派生。
// 舞台颜色、网格与打帧询问属于 AppSettings，由 QSettings 持久化，不进存档或撤销栈。
// fileDataChanged 回显文件数据，刷新时屏蔽信号防回环。

#include <QColor>
#include <QDialog>
#include <QList>
#include <QRectF>
#include <QString>

class EditorCore;
class PrepAreaCanvas;
class RuntimeData;
class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;

class SettingsWindow : public QDialog {
    Q_OBJECT
public:
    // 分类：与左侧导航行号一一对应（菜单入口据此定位）
    enum class Category { Stage = 0, Canvas = 1, Timeline = 2 };

    SettingsWindow(RuntimeData* runtimeData, EditorCore* editorCore, QWidget* parent = nullptr);

    // 菜单入口统一走这里：清掉上次搜索、导航定位到目标分类，show/raise/activate
    // 复用已显示窗口（单例由 MainWindow 持有，懒创建）
    void openCategory(Category category);

signals:
    void stageColorChanged();      // 舞台颜色改动后立即发出，供主窗口重绘场景
    void gridVisibilityChanged();  // 显示网格开关切换后发出，供主窗口重绘场景
    void gridAppearanceChanged();  // 网格间距改动后发出，供主窗口重绘场景（吸附距离无需重绘）

private:
    // 一个设置行 = 行控件 + 所属分类页布局 + 搜索匹配用的标题/描述文本
    struct SettingRow {
        QWidget* widget = nullptr;
        QVBoxLayout* homeLayout = nullptr; // 所属分类页布局（行插到其末尾 stretch 前）
        QString title;
        QString description;
    };

    QWidget* createPage(const QString& objectName, QVBoxLayout*& layoutOut);
    // 创建 VSCode 风格三件套行并登记进 m_rows（调用方负责插入分类页）
    QWidget* createRow(QVBoxLayout* homeLayout, const QString& title,
                       const QString& description, QWidget* control);
    QDoubleSpinBox* makeStageSpin(double minimum, double maximum,
                                  const QString& objectName);

    void commitStageSpins();
    void commitStageName();
    void editStageShape();
    void refreshStageControls();
    void applySearchFilter();   // 搜索过滤 / 清空恢复
    void updateColorSwatch();   // 色块按钮底色与色值文本随当前设置刷新

    // ---- 舞台与准备区画布 / 右侧属性页 ----
    void feedPrepCanvas();      // fileDataChanged / 颜色改动后回喂画布内容
    void updatePrepInspector(); // 选中方块联动：Inspector 标题 + 切页 + 该页数值回显
    void updatePrepColorSwatch(); // 准备区色块按钮底色与色值文本随选中区刷新
    void commitPrepSpins();     // 准备区 X/Y/宽/高 editingFinished：组装列表走 setPrepAreas

    RuntimeData* m_runtimeData = nullptr; // 不拥有
    EditorCore* m_editorCore = nullptr;   // 不拥有

    QLineEdit* m_searchEdit = nullptr;     // settingsSearchEdit
    QListWidget* m_navTree = nullptr;      // settingsNavTree（平铺三项，用 QListWidget）
    QStackedWidget* m_pageStack = nullptr; // settingsPageStack
    QWidget* m_searchPage = nullptr;       // settingsSearchPage（搜索结果专用页）
    QLabel* m_noMatchLabel = nullptr;      // settingsNoMatchLabel（无匹配占位提示）
    QVBoxLayout* m_searchLayout = nullptr;

    QLineEdit* m_stageNameEdit = nullptr;
    QDoubleSpinBox* m_stageXSpin = nullptr;
    QDoubleSpinBox* m_stageYSpin = nullptr;
    QPushButton* m_stageShapeButton = nullptr;
    QPushButton* m_colorButton = nullptr;   // stageColorButton
    PrepAreaCanvas* m_prepCanvas = nullptr;     // prepAreaCanvas
    QLabel* m_prepInspectorTitle = nullptr;         // prepInspectorTitle（选中对象名）
    QStackedWidget* m_stageInspectorStack = nullptr; // stageInspectorStack（舞台页/准备区页）
    QWidget* m_stagePropsPage = nullptr;        // stagePropsPage（舞台属性页）
    QWidget* m_prepPropsPage = nullptr;         // prepPropsPage（准备区属性页）
    QDoubleSpinBox* m_prepXSpin = nullptr;      // prepXSpin
    QDoubleSpinBox* m_prepYSpin = nullptr;      // prepYSpin
    QDoubleSpinBox* m_prepWidthSpin = nullptr;  // prepWidthSpin
    QDoubleSpinBox* m_prepHeightSpin = nullptr; // prepHeightSpin
    QPushButton* m_prepColorButton = nullptr;   // prepColorButton
    QCheckBox* m_gridVisibleCheck = nullptr;    // gridVisibleCheck
    QCheckBox* m_gridSnapCheck = nullptr;       // gridSnapCheck
    QCheckBox* m_keyframePromptCheck = nullptr; // keyframePromptCheck
    QDoubleSpinBox* m_gridSizeSpin = nullptr;   // gridSizeSpin（网格间距，即改即生效）
    QDoubleSpinBox* m_snapRangeSpin = nullptr;  // snapRangeSpin（吸附距离，即改即生效）

    QList<SettingRow> m_rows; // 全部设置行（创建顺序 = 分类页内顺序 = 搜索页内顺序）
};
