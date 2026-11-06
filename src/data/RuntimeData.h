#pragma once

// 分别持有软件设置（AppSettings）与文件数据（FileData），二者零交叉。
// FileData 只能整体替换；保存由业务层显式调用 saveFile 触发。
// dirty 以最近一次保存/加载的 m_savedData 为基准做内容比较；撤销回已存内容即为干净，
// 状态翻转时发 dirtyChanged()。

#include "AppSettings.h"
#include "DataTypes.h"
#include "JsonStore.h"

#include <QObject>

class RuntimeData : public QObject {
    Q_OBJECT
public:
    explicit RuntimeData(QObject* parent = nullptr);

    AppSettings& settings();
    const AppSettings& settings() const;

    const FileData& fileData() const;
    QString currentFilePath() const;

    void newFile();                                        // 重置为默认值，清空路径
    LoadResult openFile(const QString& path);              // 成功则替换 fileData 并记录路径
    SaveResult saveFile(const QString& path, const FileData& data); // 成功后同步为已存内容

    // 替换内存数据并发 fileDataChanged()，按内容比较刷新 dirty；不改路径、不触发保存。
    // 多舞台与准备区的设置页直改也经此提交，不入撤销栈。
    void commitFileData(const FileData& data);

    // dirty =（内存 FileData ≠ 最近一次保存/加载的内容快照）；
    // newFile/openFile/saveFile 成功后 dirty=false。
    bool isDirty() const { return m_dirty; }

signals:
    // 文件整体替换（newFile / openFile 成功）时先于 fileDataChanged 发出；
    // commitFileData / saveFile 不发，撤销栈据此清空。
    void fileReplaced();
    void fileDataChanged();
    void dirtyChanged(); // 仅 dirty 状态翻转时发出

private:
    void updateDirty(); // 内容比较得出 dirty，翻转时发 dirtyChanged

    AppSettings m_settings;
    FileData m_fileData;
    FileData m_savedData; // 最近一次保存/加载的内容快照（dirty 判定基准）
    QString m_currentFilePath;
    bool m_dirty = false;
};
