#pragma once

// 存档读写（QJsonDocument）；损坏输入返回错误，不崩溃。
// version 受理区间为 [1, kFileDataVersion]（当前 8），高版本拒载。
// v8 读写有序多舞台 stages；v1～v7 的单一矩形 stage 迁移为一个等效具名舞台。

#include "DataTypes.h"

#include <QJsonObject>
#include <QString>

enum class LoadError {
    None,               // 成功
    Io,                 // 文件打不开 / 读写失败
    Parse,              // JSON 语法错误 / 根节点不是对象
    UnsupportedVersion, // version 缺失或不受支持
    InvalidData,        // JSON 合法但结构/字段类型不符 schema
};

struct LoadResult {
    LoadError error = LoadError::None;
    QString message;
    FileData data;

    bool ok() const { return error == LoadError::None; }
};

struct SaveResult {
    bool ok = true;
    QString message;
};

class JsonStore {
public:
    static constexpr int currentVersion = kFileDataVersion;

    static LoadResult load(const QString& path);
    static SaveResult save(const QString& path, const FileData& data);

    // fromJson 内含 version 检查、旧版迁移与结构校验
    static QJsonObject toJson(const FileData& data);
    static LoadResult fromJson(const QJsonObject& root);
};
