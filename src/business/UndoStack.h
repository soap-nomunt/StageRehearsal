#pragma once

// 持有已执行命令，支持撤销/重做；仅 EditorCore::executeCommand 提交成功时入栈。
// undo/redo 只在 FileData 副本上 revert/apply，由 EditorCore 经 commitFileData 提交，
// 保证场景重建与选中剔除行为同正向命令一致。
// 栈为纯内存态，不入存档，新建/打开文件时清空；容量不设上限，命令持有撤销所需快照。

#include "Commands.h"

#include <memory>
#include <vector>

class UndoStack {
public:
    // 新命令入栈（取得所有权），并清空 redo 区
    void push(std::unique_ptr<Command> command);

    // 撤销栈顶命令：revert 到 data；无可撤销时返回 false 且不改 data
    bool undo(FileData& data);
    // 重做：apply 回 data；无可重做时返回 false 且不改 data
    bool redo(FileData& data);

    bool canUndo() const { return !m_undoables.empty(); }
    bool canRedo() const { return !m_redoables.empty(); }

    void clear();

private:
    std::vector<std::unique_ptr<Command>> m_undoables;
    std::vector<std::unique_ptr<Command>> m_redoables;
};
