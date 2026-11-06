#include "JsonStore.h"

#include "ResourceFiles.h"
#include "ShapeGeometry.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace {

// ---- 序列化辅助 ----

QJsonObject transformToJson(const Transform& t)
{
    QJsonObject obj;
    obj[QStringLiteral("x")] = t.x;
    obj[QStringLiteral("y")] = t.y;
    obj[QStringLiteral("rotation")] = t.rotation;
    return obj;
}

QJsonObject keyframeToJson(const Keyframe& k)
{
    QJsonObject obj;
    obj[QStringLiteral("t")] = k.t;
    obj[QStringLiteral("x")] = k.x;
    obj[QStringLiteral("y")] = k.y;
    obj[QStringLiteral("rotation")] = k.rotation;
    return obj;
}

QJsonObject shapeToJson(const PropShape& value)
{
    QJsonObject obj;
    QJsonArray vertices;
    for (const PathPoint& point : value.vertices) {
        QJsonObject vertex;
        vertex[QStringLiteral("x")] = point.x;
        vertex[QStringLiteral("y")] = point.y;
        vertices.append(vertex);
    }
    obj[QStringLiteral("vertices")] = vertices;
    QJsonArray edgeAngles;
    for (double angle : value.edgeAngles)
        edgeAngles.append(angle);
    obj[QStringLiteral("edgeAngles")] = edgeAngles;
    return obj;
}

QJsonObject objectToJson(const ObjectData& o)
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = o.id;
    obj[QStringLiteral("type")] = objectTypeToString(o.type);
    obj[QStringLiteral("name")] = o.name;
    obj[QStringLiteral("parent")] = o.parentId; // 始终写出；空串 = 顶层
    obj[QStringLiteral("color")] = o.color.isValid() ? o.color.name(QColor::HexRgb) : QString();
    obj[QStringLiteral("transform")] = transformToJson(o.transform);
    if (o.size) {
        QJsonObject size;
        size[QStringLiteral("w")] = o.size->width();
        size[QStringLiteral("h")] = o.size->height();
        obj[QStringLiteral("size")] = size;
    }
    if (o.type == ObjectType::Prop) {
        // 道具字段（v5）：仅 type=prop 时写入；shape 缺省（默认矩形）不写字段
        obj[QStringLiteral("scaleX")] = o.scaleX;
        obj[QStringLiteral("scaleY")] = o.scaleY;
        obj[QStringLiteral("standable")] = o.standable;
        if (o.shape)
            obj[QStringLiteral("shape")] = shapeToJson(*o.shape);
    }
    QJsonArray keyframes;
    for (const Keyframe& k : o.keyframes)
        keyframes.append(keyframeToJson(k));
    obj[QStringLiteral("keyframes")] = keyframes;
    return obj;
}

QJsonObject stageToJson(const StageData& stage)
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = stage.id;
    obj[QStringLiteral("name")] = stage.name;
    obj[QStringLiteral("x")] = stage.x;
    obj[QStringLiteral("y")] = stage.y;
    obj[QStringLiteral("shape")] = shapeToJson(stage.shape);
    return obj;
}

QJsonObject prepAreaToJson(const PrepAreaData& p)
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = p.id;
    obj[QStringLiteral("name")] = p.name;
    obj[QStringLiteral("x")] = p.x;
    obj[QStringLiteral("y")] = p.y;
    obj[QStringLiteral("width")] = p.width;
    obj[QStringLiteral("height")] = p.height;
    // color 始终写出：有效 → "#rrggbb"，invalid（派生态）→ 空串
    obj[QStringLiteral("color")] = p.color.isValid() ? p.color.name(QColor::HexRgb) : QString();
    return obj;
}

QJsonObject pathToJson(const PathData& p)
{
    QJsonObject obj;
    obj[QStringLiteral("object")] = p.objectId;
    obj[QStringLiteral("from")] = p.from;
    obj[QStringLiteral("to")] = p.to;
    obj[QStringLiteral("type")] = pathTypeToString(p.type);
    QJsonArray points;
    for (const PathPoint& point : p.points) {
        QJsonObject pointObj;
        pointObj[QStringLiteral("x")] = point.x;
        pointObj[QStringLiteral("y")] = point.y;
        points.append(pointObj);
    }
    obj[QStringLiteral("points")] = points;
    QJsonArray legAngles;
    for (double angle : p.legAngles)
        legAngles.append(angle);
    obj[QStringLiteral("legAngles")] = legAngles;
    return obj;
}

QJsonObject resourceToJson(const ResourceData& r)
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = r.id;
    obj[QStringLiteral("type")] = resourceTypeToString(r.type);
    obj[QStringLiteral("name")] = r.name;
    obj[QStringLiteral("originalName")] = r.originalName;
    obj[QStringLiteral("relativePath")] = r.relativePath;
    return obj;
}

QJsonObject audioClipToJson(const AudioClipData& clip)
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = clip.id;
    obj[QStringLiteral("resource")] = clip.resourceId;
    obj[QStringLiteral("start")] = clip.start;
    obj[QStringLiteral("sourceStart")] = clip.sourceStart;
    obj[QStringLiteral("duration")] = clip.duration;
    return obj;
}

QJsonObject audioTrackToJson(const AudioTrackData& track)
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = track.id;
    obj[QStringLiteral("name")] = track.name;
    QJsonArray clips;
    for (const AudioClipData& clip : track.clips)
        clips.append(audioClipToJson(clip));
    obj[QStringLiteral("clips")] = clips;
    return obj;
}

// ---- 解析辅助（全部先查类型再取值，任何畸形输入都不崩溃） ----

LoadResult invalid(const QString& message)
{
    return { LoadError::InvalidData, message, {} };
}

bool readDouble(const QJsonObject& obj, const QString& key, double& out)
{
    const QJsonValue v = obj.value(key);
    if (!v.isDouble())
        return false;
    out = v.toDouble();
    return true;
}

bool readString(const QJsonObject& obj, const QString& key, QString& out)
{
    const QJsonValue v = obj.value(key);
    if (!v.isString())
        return false;
    out = v.toString();
    return true;
}

bool parsePropShape(const QJsonObject& obj, PropShape& out, double minimumEdgeLength = 1.0);

bool parseTransform(const QJsonValue& value, Transform& out)
{
    if (!value.isObject())
        return false;
    const QJsonObject obj = value.toObject();
    return readDouble(obj, QStringLiteral("x"), out.x)
        && readDouble(obj, QStringLiteral("y"), out.y)
        && readDouble(obj, QStringLiteral("rotation"), out.rotation);
}

bool parseKeyframe(const QJsonValue& value, Keyframe& out)
{
    if (!value.isObject())
        return false;
    const QJsonObject obj = value.toObject();
    return readDouble(obj, QStringLiteral("t"), out.t)
        && readDouble(obj, QStringLiteral("x"), out.x)
        && readDouble(obj, QStringLiteral("y"), out.y)
        && readDouble(obj, QStringLiteral("rotation"), out.rotation);
}

bool parseObject(const QJsonValue& value, ObjectData& out, QString& error)
{
    if (!value.isObject()) {
        error = QStringLiteral("objects 数组元素不是对象");
        return false;
    }
    const QJsonObject obj = value.toObject();

    QString typeStr;
    if (!readString(obj, QStringLiteral("id"), out.id)
        || !readString(obj, QStringLiteral("type"), typeStr)
        || !readString(obj, QStringLiteral("name"), out.name)) {
        error = QStringLiteral("对象缺少 id/type/name 字段");
        return false;
    }
    if (!objectTypeFromString(typeStr, out.type)) {
        error = QStringLiteral("未知对象类型：%1").arg(typeStr);
        return false;
    }

    // parent 缺省视为顶层（旧存档兼容）；存在则必须是字符串
    const QJsonValue parentValue = obj.value(QStringLiteral("parent"));
    if (parentValue.isString())
        out.parentId = parentValue.toString();
    else if (!parentValue.isUndefined()) {
        error = QStringLiteral("对象 %1 的 parent 字段非法").arg(out.id);
        return false;
    }

    if (!parseTransform(obj.value(QStringLiteral("transform")), out.transform)) {
        error = QStringLiteral("对象 %1 的 transform 缺失或非法").arg(out.id);
        return false;
    }

    const QJsonValue colorValue = obj.value(QStringLiteral("color"));
    if (colorValue.isString())
        out.color = QColor(colorValue.toString()); // 非法颜色保持 invalid，宽松处理

    const QJsonValue sizeValue = obj.value(QStringLiteral("size"));
    if (!sizeValue.isUndefined()) {
        if (!sizeValue.isObject()) {
            error = QStringLiteral("对象 %1 的 size 非法").arg(out.id);
            return false;
        }
        const QJsonObject size = sizeValue.toObject();
        double w = 0.0, h = 0.0;
        if (!readDouble(size, QStringLiteral("w"), w) || !readDouble(size, QStringLiteral("h"), h)) {
            error = QStringLiteral("对象 %1 的 size 缺少 w/h").arg(out.id);
            return false;
        }
        out.size = QSizeF(w, h);
    }

    // 道具字段（v5，仅 type=prop）：缺失或非法值回退缺省；形状基础结构非法时
    // 回退默认矩形（nullopt），包括顶点/边长/角度数量或 2 顶点双弧条件不符。
    if (out.type == ObjectType::Prop) {
        double scale = 1.0;
        if (readDouble(obj, QStringLiteral("scaleX"), scale)
            && scale >= 0.1 && scale <= 100.0)
            out.scaleX = scale;
        scale = 1.0;
        if (readDouble(obj, QStringLiteral("scaleY"), scale)
            && scale >= 0.1 && scale <= 100.0)
            out.scaleY = scale;
        const QJsonValue standableValue = obj.value(QStringLiteral("standable"));
        if (standableValue.isBool())
            out.standable = standableValue.toBool();
        const QJsonValue shapeValue = obj.value(QStringLiteral("shape"));
        if (shapeValue.isObject()) {
            PropShape shape;
            if (parsePropShape(shapeValue.toObject(), shape))
                out.shape = shape; // 非法形状保持 nullopt（默认矩形），不报错
        }
    }

    const QJsonValue keyframesValue = obj.value(QStringLiteral("keyframes"));
    if (!keyframesValue.isUndefined()) {
        if (!keyframesValue.isArray()) {
            error = QStringLiteral("对象 %1 的 keyframes 不是数组").arg(out.id);
            return false;
        }
        for (const QJsonValue& kfValue : keyframesValue.toArray()) {
            Keyframe kf;
            if (!parseKeyframe(kfValue, kf)) {
                error = QStringLiteral("对象 %1 存在非法关键帧").arg(out.id);
                return false;
            }
            out.keyframes.append(kf);
        }
    }
    return true;
}

bool parseAudioClip(const QJsonValue& value, AudioClipData& out)
{
    if (!value.isObject())
        return false;
    const QJsonObject obj = value.toObject();
    if (!readString(obj, QStringLiteral("id"), out.id)
        || !readString(obj, QStringLiteral("resource"), out.resourceId)
        || !readDouble(obj, QStringLiteral("start"), out.start)
        || !readDouble(obj, QStringLiteral("sourceStart"), out.sourceStart)
        || !readDouble(obj, QStringLiteral("duration"), out.duration))
        return false;
    return !out.id.isEmpty() && !out.resourceId.isEmpty()
        && std::isfinite(out.start) && std::isfinite(out.sourceStart)
        && std::isfinite(out.duration) && out.start >= 0.0 && out.sourceStart >= 0.0
        && out.duration > 0.0;
}

bool parseAudioTrack(const QJsonValue& value, AudioTrackData& out,
                     QSet<QString>& clipIds)
{
    if (!value.isObject())
        return false;
    const QJsonObject obj = value.toObject();
    if (!readString(obj, QStringLiteral("id"), out.id)
        || !readString(obj, QStringLiteral("name"), out.name))
        return false;
    out.name = out.name.trimmed();
    if (out.id.isEmpty() || out.name.isEmpty())
        return false;
    const QJsonValue clipsValue = obj.value(QStringLiteral("clips"));
    if (!clipsValue.isArray())
        return false;
    for (const QJsonValue& clipValue : clipsValue.toArray()) {
        AudioClipData clip;
        if (!parseAudioClip(clipValue, clip) || clipIds.contains(clip.id))
            return false;
        for (const AudioClipData& existing : out.clips) {
            if (clip.start < existing.end() - 1e-6
                && existing.start < clip.end() - 1e-6)
                return false;
        }
        clipIds.insert(clip.id);
        out.clips.append(clip);
    }
    std::stable_sort(out.clips.begin(), out.clips.end(),
                     [](const AudioClipData& a, const AudioClipData& b) {
                         return a.start < b.start;
                     });
    return true;
}

bool parseTimeline(const QJsonValue& value, TimelineData& out)
{
    if (!value.isObject())
        return false;
    const QJsonObject obj = value.toObject();
    if (!readDouble(obj, QStringLiteral("duration"), out.duration)
        || !std::isfinite(out.duration) || out.duration < 0.0)
        return false;

    const QJsonValue labelsValue = obj.value(QStringLiteral("labels"));
    if (!labelsValue.isUndefined()) {
        if (!labelsValue.isArray())
            return false;
        for (const QJsonValue& labelValue : labelsValue.toArray()) {
            if (!labelValue.isObject())
                return false;
            const QJsonObject labelObj = labelValue.toObject();
            SceneLabel label;
            if (!readDouble(labelObj, QStringLiteral("t"), label.t)
                || !readString(labelObj, QStringLiteral("name"), label.name))
                return false;
            out.labels.append(label);
        }
    }

    const QJsonValue tracksValue = obj.value(QStringLiteral("audioTracks"));
    if (tracksValue.isUndefined())
        return true;
    if (!tracksValue.isArray())
        return false;
    QSet<QString> trackIds;
    QSet<QString> clipIds;
    for (const QJsonValue& trackValue : tracksValue.toArray()) {
        AudioTrackData track;
        if (!parseAudioTrack(trackValue, track, clipIds) || trackIds.contains(track.id))
            return false;
        trackIds.insert(track.id);
        out.audioTracks.append(track);
    }
    return true;
}

// 形状基础解析：至少 2 顶点，边长 > minimumEdgeLength，edgeAngles 数量与顶点一致；
// 2 顶点时两边均须为弧。任一条件不符返回 false。
// 舞台由调用方再用 ShapeGeometry::validatePropShape 做完整合围校验；道具回退默认矩形。
bool parsePropShape(const QJsonObject& obj, PropShape& out, double minimumEdgeLength)
{
    const QJsonValue verticesValue = obj.value(QStringLiteral("vertices"));
    if (!verticesValue.isArray())
        return false;
    QList<PathPoint> vertices;
    for (const QJsonValue& vertexValue : verticesValue.toArray()) {
        if (!vertexValue.isObject())
            return false;
        PathPoint vertex;
        if (!readDouble(vertexValue.toObject(), QStringLiteral("x"), vertex.x)
            || !readDouble(vertexValue.toObject(), QStringLiteral("y"), vertex.y))
            return false;
        vertices.append(vertex);
    }
    if (vertices.size() < 2)
        return false;
    for (int i = 0; i < vertices.size(); ++i) {
        const PathPoint& a = vertices.at(i);
        const PathPoint& b = vertices.at((i + 1) % vertices.size());
        if (std::hypot(b.x - a.x, b.y - a.y) <= minimumEdgeLength)
            return false; // 零长或过短边
    }
    QList<double> edgeAngles;
    const QJsonValue anglesValue = obj.value(QStringLiteral("edgeAngles"));
    if (anglesValue.isArray()) {
        for (const QJsonValue& angleValue : anglesValue.toArray()) {
            if (!angleValue.isDouble())
                return false;
            edgeAngles.append(angleValue.toDouble());
        }
    }
    if (edgeAngles.size() != vertices.size())
        return false; // 形状角度数量不宽容修补
    if (vertices.size() == 2
        && (std::abs(edgeAngles.at(0)) < 0.1 || std::abs(edgeAngles.at(1)) < 0.1))
        return false;
    out.vertices = vertices;
    out.edgeAngles = edgeAngles;
    return true;
}

// v8 舞台必须含合法闭合形状；基础解析后经共享 ShapeGeometry 校验，非法即拒载。
bool parseStage(const QJsonValue& value, StageData& out, QString& error)
{
    if (!value.isObject()) {
        error = QStringLiteral("stages 数组元素不是对象");
        return false;
    }
    const QJsonObject obj = value.toObject();
    if (!readString(obj, QStringLiteral("id"), out.id)
        || !readString(obj, QStringLiteral("name"), out.name)
        || !readDouble(obj, QStringLiteral("x"), out.x)
        || !readDouble(obj, QStringLiteral("y"), out.y)) {
        error = QStringLiteral("舞台缺少 id/name/x/y 字段");
        return false;
    }
    out.name = out.name.trimmed();
    if (out.id.isEmpty() || out.name.isEmpty()
        || !std::isfinite(out.x) || !std::isfinite(out.y)) {
        error = QStringLiteral("舞台 id/name 不能为空，位置必须是有效数值");
        return false;
    }
    const QJsonValue shapeValue = obj.value(QStringLiteral("shape"));
    if (!shapeValue.isObject() || !parsePropShape(shapeValue.toObject(), out.shape, 0.0)
        || !ShapeGeometry::validatePropShape(out.shape, 0.0, 0.0).valid) {
        error = QStringLiteral("舞台 %1 的 shape 缺失或非法").arg(out.id);
        return false;
    }
    return true;
}

bool parsePrepArea(const QJsonValue& value, PrepAreaData& out, QString& error)
{
    if (!value.isObject()) {
        error = QStringLiteral("prepAreas 数组元素不是对象");
        return false;
    }
    const QJsonObject obj = value.toObject();
    if (!readString(obj, QStringLiteral("id"), out.id)
        || !readString(obj, QStringLiteral("name"), out.name)
        || !readDouble(obj, QStringLiteral("x"), out.x)
        || !readDouble(obj, QStringLiteral("y"), out.y)
        || !readDouble(obj, QStringLiteral("width"), out.width)
        || !readDouble(obj, QStringLiteral("height"), out.height)) {
        error = QStringLiteral("准备区缺少 id/name/x/y/width/height 字段");
        return false;
    }
    if (out.id.isEmpty() || out.name.isEmpty()) {
        error = QStringLiteral("准备区 id/name 不能为空");
        return false;
    }
    if (out.width <= 0.0 || out.height <= 0.0) {
        error = QStringLiteral("准备区 %1 的宽高必须 > 0").arg(out.id);
        return false;
    }
    // color（v3）：缺失/空串宽容为 invalid（派生态，用于 v2 迁移）；
    // 非空字符串按 QColor 解析，非法颜色同样保持 invalid，不报错。
    const QJsonValue colorValue = obj.value(QStringLiteral("color"));
    if (colorValue.isString() && !colorValue.toString().isEmpty())
        out.color = QColor(colorValue.toString());
    return true;
}

// 资源字段严格校验；relativePath 必须是资源根目录内的安全相对路径。
bool parseResourceData(const QJsonValue& value, ResourceData& out, QString& error)
{
    if (!value.isObject()) {
        error = QStringLiteral("resources 数组元素不是对象");
        return false;
    }
    const QJsonObject obj = value.toObject();
    QString typeStr;
    if (!readString(obj, QStringLiteral("id"), out.id)
        || !readString(obj, QStringLiteral("type"), typeStr)
        || !readString(obj, QStringLiteral("name"), out.name)
        || !readString(obj, QStringLiteral("originalName"), out.originalName)
        || !readString(obj, QStringLiteral("relativePath"), out.relativePath)) {
        error = QStringLiteral("资源缺少 id/type/name/originalName/relativePath 字段");
        return false;
    }
    out.name = out.name.trimmed();
    if (out.id.isEmpty() || out.name.isEmpty() || out.originalName.trimmed().isEmpty()) {
        error = QStringLiteral("资源 id/name/originalName 不能为空");
        return false;
    }
    if (out.originalName.contains(QLatin1Char('/'))
        || out.originalName.contains(QLatin1Char('\\'))) {
        error = QStringLiteral("资源 originalName 只能保存文件名，不能包含路径");
        return false;
    }
    if (!resourceTypeFromString(typeStr, out.type)) {
        error = QStringLiteral("未知资源类型：%1").arg(typeStr);
        return false;
    }
    if (!ResourceFiles::isSafeRelativePath(out.relativePath)) {
        error = QStringLiteral("资源 %1 的 relativePath 非法（必须是资源目录内的相对路径）")
                    .arg(out.id);
        return false;
    }
    return true;
}

// 路径宽容解析：type 非法回退 Line；legAngles 补 0/截断至 points.size()+1。
bool parsePathData(const QJsonValue& value, PathData& out, QString& error)
{
    if (!value.isObject()) {
        error = QStringLiteral("paths 数组元素不是对象");
        return false;
    }
    const QJsonObject obj = value.toObject();
    if (!readString(obj, QStringLiteral("object"), out.objectId)
        || !readDouble(obj, QStringLiteral("from"), out.from)
        || !readDouble(obj, QStringLiteral("to"), out.to)) {
        error = QStringLiteral("路径缺少 object/from/to 字段");
        return false;
    }
    if (out.objectId.isEmpty()) {
        error = QStringLiteral("路径 object 不能为空");
        return false;
    }
    const QJsonValue typeValue = obj.value(QStringLiteral("type"));
    if (typeValue.isString())
        out.type = pathTypeFromString(typeValue.toString()); // 非法宽容 Line

    const QJsonValue pointsValue = obj.value(QStringLiteral("points"));
    if (pointsValue.isArray()) {
        for (const QJsonValue& pointValue : pointsValue.toArray()) {
            if (!pointValue.isObject())
                continue; // 畸形点宽容跳过
            const QJsonObject pointObj = pointValue.toObject();
            PathPoint point;
            if (readDouble(pointObj, QStringLiteral("x"), point.x)
                && readDouble(pointObj, QStringLiteral("y"), point.y))
                out.points.append(point);
        }
    }

    QList<double> angles;
    const QJsonValue anglesValue = obj.value(QStringLiteral("legAngles"));
    if (anglesValue.isArray()) {
        for (const QJsonValue& angleValue : anglesValue.toArray()) {
            if (angleValue.isDouble())
                angles.append(angleValue.toDouble());
        }
    }
    // 长度不变式：补 0 / 截断到 points.size()+1
    while (angles.size() < out.points.size() + 1)
        angles.append(0.0);
    while (angles.size() > out.points.size() + 1)
        angles.removeLast();
    out.legAngles = angles;
    return true;
}

} // namespace

QJsonObject JsonStore::toJson(const FileData& data)
{
    QJsonObject root;
    root[QStringLiteral("version")] = data.version;

    QJsonArray stages;
    for (const StageData& stage : data.stages)
        stages.append(stageToJson(stage));
    root[QStringLiteral("stages")] = stages;

    QJsonArray objects;
    for (const ObjectData& o : data.objects)
        objects.append(objectToJson(o));
    root[QStringLiteral("objects")] = objects;

    // 集合字段即使为空也写空数组。
    QJsonArray prepAreas;
    for (const PrepAreaData& p : data.prepAreas)
        prepAreas.append(prepAreaToJson(p));
    root[QStringLiteral("prepAreas")] = prepAreas;

    QJsonArray paths;
    for (const PathData& p : data.paths)
        paths.append(pathToJson(p));
    root[QStringLiteral("paths")] = paths;

    QJsonArray resources;
    for (const ResourceData& r : data.resources)
        resources.append(resourceToJson(r));
    root[QStringLiteral("resources")] = resources;

    QJsonObject timeline;
    timeline[QStringLiteral("duration")] = data.timeline.duration;
    QJsonArray labels;
    for (const SceneLabel& label : data.timeline.labels) {
        QJsonObject labelObj;
        labelObj[QStringLiteral("t")] = label.t;
        labelObj[QStringLiteral("name")] = label.name;
        labels.append(labelObj);
    }
    timeline[QStringLiteral("labels")] = labels;
    QJsonArray audioTracks;
    for (const AudioTrackData& track : data.timeline.audioTracks)
        audioTracks.append(audioTrackToJson(track));
    timeline[QStringLiteral("audioTracks")] = audioTracks;
    root[QStringLiteral("timeline")] = timeline;

    return root;
}

LoadResult JsonStore::fromJson(const QJsonObject& root)
{
    // 受理 [1,currentVersion]，高版本拒载。旧档迁移：v1 无 prepAreas → 空列表；
    // v2 准备区无 color → 派生态 invalid；v3 及更早无 paths → 空列表；
    // v4 及更早无道具字段 → 缺省；v5 及更早无 resources → 空列表；
    // v6 及更早无 audioTracks → 空列表；v1~v7 stage → 单元素 stages。
    const QJsonValue versionValue = root.value(QStringLiteral("version"));
    if (!versionValue.isDouble() || versionValue.toDouble() < 1.0
        || versionValue.toDouble() > static_cast<double>(currentVersion)) {
        return { LoadError::UnsupportedVersion,
                 QStringLiteral("存档版本缺失或不受支持（当前支持 version 1～%1）")
                     .arg(currentVersion),
                 {} };
    }

    const int sourceVersion = static_cast<int>(versionValue.toDouble());
    FileData data;
    data.version = currentVersion;
    data.stages.clear();

    if (sourceVersion < 8) {
        const QJsonValue stageValue = root.value(QStringLiteral("stage"));
        if (!stageValue.isObject())
            return invalid(QStringLiteral("缺少 stage 节点或类型不符"));
        const QJsonObject stageObject = stageValue.toObject();
        double width = 0.0;
        double depth = 0.0;
        double centerOffset = 0.0;
        if (!readDouble(stageObject, QStringLiteral("width"), width)
            || !readDouble(stageObject, QStringLiteral("depth"), depth)
            || !readDouble(stageObject, QStringLiteral("centerOffset"), centerOffset))
            return invalid(QStringLiteral("stage 节点缺少 width/depth/centerOffset"));
        StageData stage;
        stage.x = centerOffset;
        stage.y = depth / 2.0;
        stage.shape = rectangleShape(width, depth);
        data.stages.append(stage);
    } else {
        const QJsonValue stagesValue = root.value(QStringLiteral("stages"));
        if (!stagesValue.isArray())
            return invalid(QStringLiteral("缺少 stages 数组或类型不符"));
        QSet<QString> ids;
        QSet<QString> names;
        for (const QJsonValue& entry : stagesValue.toArray()) {
            StageData stage;
            QString error;
            if (!parseStage(entry, stage, error))
                return invalid(error);
            if (ids.contains(stage.id) || names.contains(stage.name))
                return invalid(QStringLiteral("舞台 id/name 必须唯一"));
            ids.insert(stage.id);
            names.insert(stage.name);
            data.stages.append(stage);
        }
        if (data.stages.isEmpty())
            return invalid(QStringLiteral("至少需要一个舞台"));
    }

    const QJsonValue objectsValue = root.value(QStringLiteral("objects"));
    if (!objectsValue.isArray())
        return invalid(QStringLiteral("缺少 objects 数组或类型不符"));
    for (const QJsonValue& entry : objectsValue.toArray()) {
        ObjectData obj;
        QString error;
        if (!parseObject(entry, obj, error))
            return invalid(error);
        data.objects.append(obj);
    }

    // prepAreas 缺失时按旧档迁移为空列表；存在时必须是数组并逐项严格校验。
    const QJsonValue prepAreasValue = root.value(QStringLiteral("prepAreas"));
    if (!prepAreasValue.isUndefined()) {
        if (!prepAreasValue.isArray())
            return invalid(QStringLiteral("prepAreas 不是数组"));
        for (const QJsonValue& entry : prepAreasValue.toArray()) {
            PrepAreaData area;
            QString error;
            if (!parsePrepArea(entry, area, error))
                return invalid(error);
            data.prepAreas.append(area);
        }
    }

    // paths 缺失时按旧档迁移为空列表；存在时必须是数组。
    const QJsonValue pathsValue = root.value(QStringLiteral("paths"));
    if (!pathsValue.isUndefined()) {
        if (!pathsValue.isArray())
            return invalid(QStringLiteral("paths 不是数组"));
        for (const QJsonValue& entry : pathsValue.toArray()) {
            PathData path;
            QString error;
            if (!parsePathData(entry, path, error))
                return invalid(error);
            data.paths.append(path);
        }
    }

    // resources 缺失时按旧档迁移为空列表；存在时逐项校验，id/别名在库内唯一。
    const QJsonValue resourcesValue = root.value(QStringLiteral("resources"));
    if (!resourcesValue.isUndefined()) {
        if (!resourcesValue.isArray())
            return invalid(QStringLiteral("resources 不是数组"));
        QSet<QString> ids;
        QSet<QString> names;
        for (const QJsonValue& entry : resourcesValue.toArray()) {
            ResourceData resource;
            QString error;
            if (!parseResourceData(entry, resource, error))
                return invalid(error);
            if (ids.contains(resource.id))
                return invalid(QStringLiteral("资源 id 重复：%1").arg(resource.id));
            if (names.contains(resource.name))
                return invalid(QStringLiteral("资源别名重复：%1").arg(resource.name));
            ids.insert(resource.id);
            names.insert(resource.name);
            data.resources.append(resource);
        }
    }

    const QJsonValue timelineValue = root.value(QStringLiteral("timeline"));
    if (!timelineValue.isObject())
        return invalid(QStringLiteral("缺少 timeline 节点或类型不符"));
    if (!parseTimeline(timelineValue, data.timeline))
        return invalid(QStringLiteral("timeline 节点结构非法"));
    for (const AudioTrackData& track : data.timeline.audioTracks) {
        for (const AudioClipData& clip : track.clips) {
            for (const ResourceData& resource : data.resources) {
                if (resource.id == clip.resourceId && resource.type != ResourceType::Audio)
                    return invalid(QStringLiteral("音频片段 %1 引用了非音频资源").arg(clip.id));
            }
        }
    }

    return { LoadError::None, QString(), data };
}

LoadResult JsonStore::load(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return { LoadError::Io, QStringLiteral("无法打开文件：%1").arg(file.errorString()), {} };

    const QByteArray raw = file.readAll();
    if (file.error() != QFileDevice::NoError)
        return { LoadError::Io, QStringLiteral("读取文件失败：%1").arg(file.errorString()), {} };

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return { LoadError::Parse, QStringLiteral("JSON 解析失败：%1").arg(parseError.errorString()), {} };
    if (!doc.isObject())
        return { LoadError::Parse, QStringLiteral("存档根节点不是 JSON 对象"), {} };

    return fromJson(doc.object());
}

SaveResult JsonStore::save(const QString& path, const FileData& data)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return { false, QStringLiteral("无法写入文件：%1").arg(file.errorString()) };

    const QJsonDocument doc(toJson(data));
    if (file.write(doc.toJson(QJsonDocument::Indented)) < 0)
        return { false, QStringLiteral("写入文件失败：%1").arg(file.errorString()) };
    if (!file.commit())
        return { false, QStringLiteral("提交文件失败：%1").arg(file.errorString()) };

    return {};
}
