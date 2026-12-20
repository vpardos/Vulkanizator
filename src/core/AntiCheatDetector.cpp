#include "core/AntiCheatDetector.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace vkiz {

bool AntiCheatDetector::loadSignatures(const QString& jsonPath, QString* errorMessage) {
    QFile file(jsonPath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to open anti-cheat signatures '%1': %2")
                                .arg(jsonPath, file.errorString());
        }
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Invalid anti-cheat signatures JSON: %1")
                                .arg(parseError.errorString());
        }
        return false;
    }

    const QJsonArray arr = doc.object().value(QStringLiteral("signatures")).toArray();
    QVector<AntiCheatSignature> loaded;
    loaded.reserve(arr.size());

    for (const QJsonValue& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        AntiCheatSignature sig;
        sig.name = obj.value(QStringLiteral("name")).toString();
        sig.severity = obj.value(QStringLiteral("severity")).toString(QStringLiteral("high"));
        sig.description = obj.value(QStringLiteral("description")).toString();
        for (const QJsonValue& pat : obj.value(QStringLiteral("patterns")).toArray()) {
            if (pat.isString()) {
                sig.patterns.append(pat.toString().toLower());
            }
        }
        if (!sig.name.isEmpty() && !sig.patterns.isEmpty()) {
            loaded.append(std::move(sig));
        }
    }

    m_signatures = std::move(loaded);
    return true;
}

bool AntiCheatDetector::loadDefaultSignatures() {
    const QString appDataCandidate =
        QCoreApplication::applicationDirPath() + QStringLiteral("/data/anticheat_signatures.json");
    if (QFileInfo::exists(appDataCandidate) && loadSignatures(appDataCandidate)) {
        return true;
    }
    return loadSignatures(QStringLiteral(":/data/anticheat_signatures.json"));
}

QVector<AntiCheatFinding> AntiCheatDetector::scanDirectory(const QString& gameRootDir,
                                                           int maxDepth) const {
    QVector<AntiCheatFinding> findings;
    if (m_signatures.isEmpty() || gameRootDir.isEmpty()) {
        return findings;
    }

    const QDir root(gameRootDir);
    if (!root.exists()) {
        return findings;
    }

    QSet<QString> matchedNames;

    auto scanLevel = [&](auto&& self, const QString& currentDir, int depth) -> void {
        if (depth > maxDepth) {
            return;
        }
        QDir dir(currentDir);
        const QFileInfoList entries =
            dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::NoSymLinks);

        for (const QFileInfo& entry : entries) {
            if (entry.isSymLink() || entry.isShortcut()) {
                continue;
            }
            const QString lowerName = entry.fileName().toLower();

            for (const AntiCheatSignature& sig : m_signatures) {
                if (matchedNames.contains(sig.name)) {
                    continue;
                }
                if (sig.patterns.contains(lowerName)) {
                    AntiCheatFinding f;
                    f.antiCheatName = sig.name;
                    f.severity = sig.severity;
                    f.matchedPath = entry.absoluteFilePath();
                    f.description = sig.description;
                    findings.append(std::move(f));
                    matchedNames.insert(sig.name);
                }
            }

            if (entry.isDir() && depth < maxDepth) {
                self(self, entry.absoluteFilePath(), depth + 1);
            }
        }
    };

    scanLevel(scanLevel, root.absolutePath(), 0);
    return findings;
}

} // namespace vkiz
