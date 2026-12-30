#include "core/Types.h"

#include <QJsonArray>
#include <QUrl>

namespace vkiz {

QString architectureToString(Architecture arch) {
    switch (arch) {
    case Architecture::X86:
        return QStringLiteral("x86 (32-bit)");
    case Architecture::X64:
        return QStringLiteral("x64 (64-bit)");
    case Architecture::Unknown:
    default:
        return QStringLiteral("Unknown");
    }
}

Architecture architectureFromString(const QString& str) {
    const QString lower = str.trimmed().toLower();
    if (lower == QStringLiteral("x64") || lower.contains(QStringLiteral("64"))) {
        return Architecture::X64;
    }
    if (lower == QStringLiteral("x86") || lower == QStringLiteral("x32") ||
        lower.contains(QStringLiteral("32"))) {
        return Architecture::X86;
    }
    return Architecture::Unknown;
}

QString graphicsApiToString(GraphicsApi api) {
    switch (api) {
    case GraphicsApi::DirectX8:
        return QStringLiteral("DX8");
    case GraphicsApi::DirectX9:
        return QStringLiteral("DX9");
    case GraphicsApi::DirectX10:
        return QStringLiteral("DX10");
    case GraphicsApi::DirectX11:
        return QStringLiteral("DX11");
    case GraphicsApi::DirectX12:
        return QStringLiteral("DX12");
    case GraphicsApi::OpenGL:
        return QStringLiteral("OpenGL");
    case GraphicsApi::Vulkan:
        return QStringLiteral("Vulkan");
    case GraphicsApi::Unknown:
    default:
        return QStringLiteral("Unknown");
    }
}

QString graphicsApiToDbString(GraphicsApi api) {
    switch (api) {
    case GraphicsApi::DirectX8:
        return QStringLiteral("dx8");
    case GraphicsApi::DirectX9:
        return QStringLiteral("dx9");
    case GraphicsApi::DirectX10:
        return QStringLiteral("dx10");
    case GraphicsApi::DirectX11:
        return QStringLiteral("dx11");
    case GraphicsApi::DirectX12:
        return QStringLiteral("dx12");
    case GraphicsApi::OpenGL:
        return QStringLiteral("opengl");
    case GraphicsApi::Vulkan:
        return QStringLiteral("vulkan");
    case GraphicsApi::Unknown:
    default:
        return QStringLiteral("unknown");
    }
}

GraphicsApi graphicsApiFromDbString(const QString& str) {
    const QString lower = str.trimmed().toLower();
    if (lower == QStringLiteral("dx8")) return GraphicsApi::DirectX8;
    if (lower == QStringLiteral("dx9")) return GraphicsApi::DirectX9;
    if (lower == QStringLiteral("dx10")) return GraphicsApi::DirectX10;
    if (lower == QStringLiteral("dx11")) return GraphicsApi::DirectX11;
    if (lower == QStringLiteral("dx12")) return GraphicsApi::DirectX12;
    if (lower == QStringLiteral("opengl")) return GraphicsApi::OpenGL;
    if (lower == QStringLiteral("vulkan")) return GraphicsApi::Vulkan;
    return GraphicsApi::Unknown;
}

QString layerTypeToString(LayerType layer) {
    switch (layer) {
    case LayerType::Dxvk:
        return QStringLiteral("DXVK");
    case LayerType::DxvkGplAsync:
        return QStringLiteral("DXVK-gplasync");
    case LayerType::DxvkSarek:
        return QStringLiteral("DXVK-Sarek");
    case LayerType::Vkd3dProton:
        return QStringLiteral("VKD3D-Proton");
    case LayerType::Zink:
        return QStringLiteral("Zink (Mesa3D)");
    }
    return QStringLiteral("Unknown");
}

QString layerTypeToId(LayerType layer) {
    switch (layer) {
    case LayerType::Dxvk:
        return QStringLiteral("dxvk");
    case LayerType::DxvkGplAsync:
        return QStringLiteral("dxvk-gplasync");
    case LayerType::DxvkSarek:
        return QStringLiteral("dxvk-sarek");
    case LayerType::Vkd3dProton:
        return QStringLiteral("vkd3d-proton");
    case LayerType::Zink:
        return QStringLiteral("zink");
    }
    return QStringLiteral("dxvk");
}

LayerType layerTypeFromId(const QString& id) {
    const QString lower = id.trimmed().toLower();
    if (lower == QStringLiteral("dxvk-gplasync")) return LayerType::DxvkGplAsync;
    if (lower == QStringLiteral("dxvk-sarek")) return LayerType::DxvkSarek;
    if (lower == QStringLiteral("vkd3d-proton")) return LayerType::Vkd3dProton;
    if (lower == QStringLiteral("zink")) return LayerType::Zink;
    return LayerType::Dxvk;
}

QString compatibilityStatusToString(CompatibilityStatus status) {
    switch (status) {
    case CompatibilityStatus::Verified:
        return QStringLiteral("Verified");
    case CompatibilityStatus::Playable:
        return QStringLiteral("Playable");
    case CompatibilityStatus::Issues:
        return QStringLiteral("Issues");
    case CompatibilityStatus::Broken:
        return QStringLiteral("Broken");
    case CompatibilityStatus::AntiCheatBlocked:
        return QStringLiteral("Anti-Cheat Blocked");
    case CompatibilityStatus::Unknown:
    default:
        return QStringLiteral("Unknown");
    }
}

QString compatibilityStatusToDbString(CompatibilityStatus status) {
    switch (status) {
    case CompatibilityStatus::Verified:
        return QStringLiteral("verified");
    case CompatibilityStatus::Playable:
        return QStringLiteral("playable");
    case CompatibilityStatus::Issues:
        return QStringLiteral("issues");
    case CompatibilityStatus::Broken:
        return QStringLiteral("broken");
    case CompatibilityStatus::AntiCheatBlocked:
        return QStringLiteral("anticheat_blocked");
    case CompatibilityStatus::Unknown:
    default:
        return QStringLiteral("unknown");
    }
}

CompatibilityStatus compatibilityStatusFromDbString(const QString& str) {
    const QString lower = str.trimmed().toLower();
    if (lower == QStringLiteral("verified")) return CompatibilityStatus::Verified;
    if (lower == QStringLiteral("playable")) return CompatibilityStatus::Playable;
    if (lower == QStringLiteral("issues")) return CompatibilityStatus::Issues;
    if (lower == QStringLiteral("broken")) return CompatibilityStatus::Broken;
    if (lower == QStringLiteral("anticheat_blocked")) return CompatibilityStatus::AntiCheatBlocked;
    return CompatibilityStatus::Unknown;
}

QString gameSourceToString(GameSource source) {
    switch (source) {
    case GameSource::Steam:
        return QStringLiteral("Steam");
    case GameSource::Epic:
        return QStringLiteral("Epic Games");
    case GameSource::Gog:
        return QStringLiteral("GOG Galaxy");
    case GameSource::Ubisoft:
        return QStringLiteral("Ubisoft Connect");
    case GameSource::EaApp:
        return QStringLiteral("EA App");
    case GameSource::CustomFolder:
        return QStringLiteral("Custom Folder");
    case GameSource::Manual:
    default:
        return QStringLiteral("Manual");
    }
}

CompatibilityEntry CompatibilityEntry::fromJson(const QJsonObject& obj) {
    CompatibilityEntry e;
    e.id = obj.value(QStringLiteral("id")).toString();
    e.title = obj.value(QStringLiteral("title")).toString();
    e.steamAppId = obj.value(QStringLiteral("steamAppId")).toString();
    e.epicAppName = obj.value(QStringLiteral("epicAppName")).toString();

    for (const QJsonValue& v : obj.value(QStringLiteral("executables")).toArray()) {
        if (v.isString()) {
            e.executables.append(v.toString());
        }
    }
    for (const QJsonValue& v : obj.value(QStringLiteral("graphicsApis")).toArray()) {
        const GraphicsApi api = graphicsApiFromDbString(v.toString());
        if (api != GraphicsApi::Unknown) {
            e.graphicsApis.append(api);
        }
    }

    e.status = compatibilityStatusFromDbString(obj.value(QStringLiteral("status")).toString());

    const QJsonObject ac = obj.value(QStringLiteral("antiCheat")).toObject();
    e.antiCheat.type = ac.value(QStringLiteral("type")).toString();
    e.antiCheat.blocksTranslationLayers =
        ac.value(QStringLiteral("blocksTranslationLayers")).toBool(false);
    e.antiCheat.offlineBypassPossible =
        ac.value(QStringLiteral("offlineBypassPossible")).toBool(false);
    e.antiCheat.details = ac.value(QStringLiteral("details")).toString();

    const QJsonValue recLayer = obj.value(QStringLiteral("recommendedLayer"));
    if (recLayer.isString() && !recLayer.toString().isEmpty()) {
        e.hasRecommendedLayer = true;
        e.recommendedLayer = layerTypeFromId(recLayer.toString());
    }

    for (const QJsonValue& v : obj.value(QStringLiteral("recommendedApis")).toArray()) {
        if (v.isString()) {
            e.recommendedApis.append(v.toString());
        }
    }

    const QJsonObject conf = obj.value(QStringLiteral("dxvkConf")).toObject();
    for (auto it = conf.constBegin(); it != conf.constEnd(); ++it) {
        e.dxvkConf.insert(it.key(), it.value().toString());
    }

    const QJsonObject env = obj.value(QStringLiteral("envVars")).toObject();
    for (auto it = env.constBegin(); it != env.constEnd(); ++it) {
        e.envVars.insert(it.key(), it.value().toString());
    }

    e.notes = obj.value(QStringLiteral("notes")).toString();
    return e;
}

QJsonObject InstalledLayerState::toJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("executablePath"), executablePath);
    obj.insert(QStringLiteral("layer"), layerTypeToId(layer));
    obj.insert(QStringLiteral("version"), version);
    obj.insert(QStringLiteral("architecture"),
               architecture == Architecture::X64   ? QStringLiteral("x64")
               : architecture == Architecture::X86 ? QStringLiteral("x86")
                                                   : QStringLiteral("unknown"));

    obj.insert(QStringLiteral("hasPairedDxvk"), hasPairedDxvk);
    if (hasPairedDxvk) {
        obj.insert(QStringLiteral("pairedDxvkLayer"), layerTypeToId(pairedDxvkLayer));
        obj.insert(QStringLiteral("pairedDxvkVersion"), pairedDxvkVersion);
    }

    QJsonObject installed;
    for (auto it = installedFiles.constBegin(); it != installedFiles.constEnd(); ++it) {
        installed.insert(it.key(), it.value());
    }
    obj.insert(QStringLiteral("installedFiles"), installed);

    QJsonObject backups;
    for (auto it = backupFiles.constBegin(); it != backupFiles.constEnd(); ++it) {
        backups.insert(it.key(), it.value());
    }
    obj.insert(QStringLiteral("backupFiles"), backups);

    QJsonArray generated;
    for (const QString& f : generatedFiles) {
        generated.append(f);
    }
    obj.insert(QStringLiteral("generatedFiles"), generated);
    obj.insert(QStringLiteral("installedAt"), installedAt.toUTC().toString(Qt::ISODate));
    return obj;
}

InstalledLayerState InstalledLayerState::fromJson(const QJsonObject& obj) {
    InstalledLayerState s;
    s.executablePath = obj.value(QStringLiteral("executablePath")).toString();
    s.layer = layerTypeFromId(obj.value(QStringLiteral("layer")).toString());
    s.version = obj.value(QStringLiteral("version")).toString();
    s.architecture = architectureFromString(obj.value(QStringLiteral("architecture")).toString());

    s.hasPairedDxvk = obj.value(QStringLiteral("hasPairedDxvk")).toBool(false);
    if (s.hasPairedDxvk) {
        s.pairedDxvkLayer = layerTypeFromId(obj.value(QStringLiteral("pairedDxvkLayer")).toString());
        s.pairedDxvkVersion = obj.value(QStringLiteral("pairedDxvkVersion")).toString();
    }

    const QJsonObject installed = obj.value(QStringLiteral("installedFiles")).toObject();
    for (auto it = installed.constBegin(); it != installed.constEnd(); ++it) {
        s.installedFiles.insert(it.key(), it.value().toString());
    }

    const QJsonObject backups = obj.value(QStringLiteral("backupFiles")).toObject();
    for (auto it = backups.constBegin(); it != backups.constEnd(); ++it) {
        s.backupFiles.insert(it.key(), it.value().toString());
    }

    for (const QJsonValue& v : obj.value(QStringLiteral("generatedFiles")).toArray()) {
        if (v.isString()) {
            s.generatedFiles.append(v.toString());
        }
    }

    s.installedAt =
        QDateTime::fromString(obj.value(QStringLiteral("installedAt")).toString(), Qt::ISODate);
    return s;
}

const ExecutableInfo* GameEntry::currentExecutable() const {
    for (const ExecutableInfo& info : executables) {
        if (info.absolutePath.compare(selectedExecutable, Qt::CaseInsensitive) == 0) {
            return &info;
        }
    }
    return executables.isEmpty() ? nullptr : &executables.first();
}

bool GameEntry::isAntiCheatBlocked() const {
    if (hasCompatibilityEntry &&
        (compatibility.status == CompatibilityStatus::AntiCheatBlocked ||
         compatibility.antiCheat.blocksTranslationLayers)) {
        return true;
    }
    for (const AntiCheatFinding& f : antiCheatFindings) {
        if (f.severity.compare(QStringLiteral("critical"), Qt::CaseInsensitive) == 0 ||
            f.severity.compare(QStringLiteral("high"), Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

bool GameEntry::hasAntiCheatWarning() const {
    return isAntiCheatBlocked() || !antiCheatFindings.isEmpty() ||
           (hasCompatibilityEntry && !compatibility.antiCheat.type.isEmpty());
}

} // namespace vkiz
