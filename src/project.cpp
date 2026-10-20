#include "project.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <stdexcept>
#include <cmath>

namespace sl {
namespace {
[[noreturn]] void fail(const QString &message) { throw std::runtime_error(message.toStdString()); }
void validateStructure(const QJsonObject &document, int version) {
    if (!document.value("nodes").isArray()) fail("工程缺少有效的节点数组。");
    for (const auto &node : document.value("nodes").toArray()) {
        if (!node.isObject()) fail("工程包含无效的节点记录。");
        const auto object = node.toObject();
        // Version 1 readers ignore unknown fields. Never write a CST in that
        // envelope, or an older app could silently display a different grade.
        if (version == 1 && object.contains("cst"))
            fail("CST 效果需要版本 2 工程，不能按旧版工程解释。");
        if(version<4&&(object.contains("selection")||!object["alphaInputs"].toArray().empty()||object["alphaInvert"].toBool()||object["maskOnly"].toBool()))fail("Alpha selections require project version 4.");
        if (object.contains("extraWindows") && !object.value("extraWindows").isArray())
            fail("工程包含无效的 Window 数组。");
        for (const auto &window : object.value("extraWindows").toArray())
            if (!window.isObject()) fail("工程包含无效的 Window 记录。");
    }
}
}
Project ProjectCodec::decode(const QByteArray &bytes, const QString &projectPath) {
    QJsonParseError error;
    const auto parsed = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !parsed.isObject())
        fail("无效的 SplatLight 工程 JSON。");
    const auto object = parsed.object();
    if (object.value("format").toString() != "splatlight") fail("不是 SplatLight 工程。");
    const auto version = object.value("version");
    if (!version.isDouble() || (version.toDouble() != 1 && version.toDouble() != 2 && version.toDouble() != 3 && version.toDouble() != 4 && version.toDouble() != Version))
        fail("不支持此工程版本，请使用兼容的 SplatLight 版本打开。");
    // Early version-1 projects did not write this tag. Absence means legacy;
    // an explicit unknown tag must never silently adopt legacy color math.
    if (object.contains("colorModel") && object.value("colorModel") != QJsonValue(ColorModel) && object.value("colorModel") != QJsonValue("training-rgb-sh0"))
        fail("不支持此工程的颜色处理模型，未将其解释为旧版调色。");
    const auto asset = object.value("asset");
    if (!asset.isString() || asset.toString().trimmed().isEmpty()) fail("工程缺少素材路径。");
    if (!object.value("document").isObject()) fail("工程缺少调色文档。");
    if (object.contains("camera") && !object.value("camera").isObject()) fail("工程相机数据无效。");
    validateStructure(object.value("document").toObject(), version.toInt());
    Project project;
    if(object.contains("preview")){
        if(!object["preview"].isObject())fail("工程预览参数无效。");
        const auto value=object["preview"].toObject()["maxProjectedSigma"];
        if(!value.isDouble() || !std::isfinite(value.toDouble()) || value.toDouble()<0 || value.toDouble()>1)fail("工程屏幕上限无效。");
        project.maxSigma=float(value.toDouble());
    }
    project.document = Document::fromJson(object.value("document").toObject());
    project.camera = Camera::fromJson(object.value("camera").toObject());
    project.assetPath = QDir::cleanPath(QDir(QFileInfo(projectPath).absolutePath()).absoluteFilePath(asset.toString()));
    if(object.contains("analysis")){if(!object["analysis"].isString())fail("Invalid analysis path.");auto path=object["analysis"].toString();if(!path.isEmpty())project.analysisPath=QDir::cleanPath(QDir(QFileInfo(projectPath).absolutePath()).absoluteFilePath(path));}
    if(object.contains("selections")){
        if(version.toInt()<5||!object["selections"].isArray()||object["selections"].toArray().size()>MaxNodes)fail("Invalid saved selections.");
        QSet<QString> seen;
        for(auto v:object["selections"].toArray()){auto result=SelectionResult::fromJson(v.toObject());
            if(seen.contains(result.queryKey))fail("Duplicate saved selection.");seen.insert(result.queryKey);
            bool found=false;for(auto &n:project.document.nodes)if(n.selection&&selectionQueryKey(*n.selection)==result.queryKey)found=true;
            if(!found)fail("Stale saved selection.");project.selections.push_back(std::move(result));}
    }
    return project;
}
QByteArray ProjectCodec::encode(const Project &project, const QString &projectPath) {
    if (project.assetPath.isEmpty() || !QDir::isAbsolutePath(project.assetPath))
        fail("保存工程需要素材的绝对路径。");
    if (project.document.nodes.empty() || project.document.nodes.size() > MaxNodes)
        fail("工程节点数量超出当前版本支持范围。");
    if (project.document.selected < 0 || size_t(project.document.selected) >= project.document.nodes.size())
        fail("工程节点选择无效。");
    for (const auto &node : project.document.nodes) {
        if (node.extraWindows.size() >= MaxWindows || node.selectedWindow < 0 || node.selectedWindow >= node.windowCount())
            fail("工程 Window 数量或选择超出当前版本支持范围。");
    }
    if(!std::isfinite(project.maxSigma)||project.maxSigma<0||project.maxSigma>1)fail("工程屏幕上限无效。");
    alphaOrder(project.document);
    if(!project.analysisPath.isEmpty()&&!QDir::isAbsolutePath(project.analysisPath))fail("Analysis path must be absolute.");
    if(project.selections.size()>MaxNodes)fail("Too many saved selections.");
    QJsonArray selections;QSet<QString> seen;
    for(auto &s:project.selections){bool found=false;for(auto &n:project.document.nodes)if(n.selection&&selectionQueryKey(*n.selection)==s.queryKey)found=true;
        if(!found||seen.contains(s.queryKey))fail("Stale or duplicate saved selection.");seen.insert(s.queryKey);selections.append(s.json());}
    const QJsonObject object{{"selections",selections},{"analysis",project.analysisPath.isEmpty()?QString():QDir(QFileInfo(projectPath).absolutePath()).relativeFilePath(project.analysisPath)},{"format", "splatlight"}, {"version", Version}, {"colorModel", ColorModel},
        {"asset", QDir(QFileInfo(projectPath).absolutePath()).relativeFilePath(project.assetPath)},
        {"document", project.document.json()}, {"camera", project.camera.json()},
        {"preview",QJsonObject{{"maxProjectedSigma",project.maxSigma}}}};
    return QJsonDocument(object).toJson();
}
Project ProjectCodec::load(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) fail(file.errorString());
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) fail(file.errorString());
    return decode(bytes, path);
}
void ProjectCodec::save(const QString &path, const Project &project) {
    // Validate/serialize before opening the atomic replacement file.
    const auto bytes = encode(project, path);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        fail(file.errorString());
}
}
