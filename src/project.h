#pragma once
#include "model.h"
#include <QByteArray>

namespace sl {
// In-memory project paths are absolute. Relative file references belong to the codec.
// Version 2 adds explicitly typed node effects. Version 1 loads without effects;
// neither format assigns an encoding to the original training RGB automatically.
struct Project {
    Document document;
    Camera camera;
    QString assetPath;
};
class ProjectCodec {
public:
    static constexpr int Version = 2;
    static constexpr auto ColorModel = "training-rgb-sh0";
    static Project decode(const QByteArray &bytes, const QString &projectPath);
    static QByteArray encode(const Project &project, const QString &projectPath);
    static Project load(const QString &path);
    static void save(const QString &path, const Project &project);
};
}
