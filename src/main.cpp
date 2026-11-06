#include <QApplication>
#include <QStringList>

#include "render/MainWindow.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("StageRehearsal"));
    QCoreApplication::setApplicationName(QStringLiteral("StageRehearsal"));
    QApplication::setApplicationDisplayName(QStringLiteral("舞台剧排练预演"));

    // --selftest-screenshot=<路径.png>：跳过启动页并打开示例存档，供截图自测使用。
    const QString prefix = QStringLiteral("--selftest-screenshot=");
    QString screenshotPath;
    for (const QString& arg : QCoreApplication::arguments()) {
        if (arg.startsWith(prefix)) {
            screenshotPath = arg.mid(prefix.size());
            break;
        }
    }

    MainWindow window;

    if (!screenshotPath.isEmpty()) {
        // 构造时可能已恢复用户窗口尺寸；打开存档前固定为 1440×900，保证截图尺寸一致。
        window.resize(1440, 900);
        window.openFromPath(QCoreApplication::applicationDirPath()
                            + QStringLiteral("/stage-demo.json"));
        window.show();
        window.dumpScreenshotForSelfTest(screenshotPath);
        return app.exec();
    }

    // 正常启动先选择项目；关闭启动页即退出。
    if (!window.runStartDialogLoop())
        return 0;

    window.show();
    return app.exec();
}
