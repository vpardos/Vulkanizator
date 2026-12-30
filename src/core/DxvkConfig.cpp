#include "core/DxvkConfig.h"

#include "core/LayerInstaller.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

namespace vkiz {

DxvkConfig::Line DxvkConfig::parseLine(const QString& rawLine) {
    Line line;
    line.raw = rawLine;
    const QString trimmed = rawLine.trimmed();
    if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))) {
        return line;
    }

    const int eqIdx = trimmed.indexOf(QLatin1Char('='));
    if (eqIdx <= 0) {
        return line;
    }

    const QString key = trimmed.left(eqIdx).trimmed();
    QString val = trimmed.mid(eqIdx + 1).trimmed();

    // Strip inline comment starting with '#' when outside quotes
    bool inQuotes = false;
    for (int i = 0; i < val.size(); ++i) {
        const QChar c = val.at(i);
        if (c == QLatin1Char('"')) {
            inQuotes = !inQuotes;
        } else if (c == QLatin1Char('#') && !inQuotes) {
            val = val.left(i).trimmed();
            break;
        }
    }

    if (key.isEmpty()) {
        return line;
    }

    line.isEntry = true;
    line.key = key;
    line.value = val;
    return line;
}

DxvkConfig DxvkConfig::parse(const QString& content) {
    DxvkConfig cfg;
    QString normalized = content;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));

    QStringList rawLines = normalized.split(QLatin1Char('\n'));
    // Drop single trailing empty split caused by terminating newline
    if (!rawLines.isEmpty() && rawLines.last().isEmpty()) {
        rawLines.removeLast();
    }

    cfg.m_lines.reserve(rawLines.size());
    for (const QString& raw : rawLines) {
        cfg.m_lines.append(parseLine(raw));
    }
    return cfg;
}

DxvkConfig DxvkConfig::loadFromFile(const QString& filePath, bool* ok) {
    if (ok) *ok = false;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QString content = QString::fromUtf8(file.readAll());
    if (ok) *ok = true;
    return parse(content);
}

bool DxvkConfig::saveToFile(const QString& filePath, QString* errorMessage) const {
    const QFileInfo fi(filePath);
    const QString dirPath = QDir::cleanPath(fi.absolutePath());
    if (LayerInstaller::isProtectedSystemDirectory(dirPath)) {
        if (errorMessage) {
            *errorMessage =
                QStringLiteral("Refusing to write dxvk.conf in protected system directory '%1'.")
                    .arg(dirPath);
        }
        return false;
    }

    QDir().mkpath(dirPath);
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to open '%1' for writing: %2")
                                .arg(filePath, file.errorString());
        }
        return false;
    }

    const QByteArray utf8 = serialize().toUtf8();
    if (file.write(utf8) != utf8.size()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to write '%1': %2")
                                .arg(filePath, file.errorString());
        }
        return false;
    }

    if (!file.commit()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to commit '%1': %2")
                                .arg(filePath, file.errorString());
        }
        return false;
    }
    return true;
}

bool DxvkConfig::hasKey(const QString& key) const {
    for (const Line& l : m_lines) {
        if (l.isEntry && l.key.compare(key, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

QString DxvkConfig::value(const QString& key, const QString& defaultValue) const {
    QString found = defaultValue;
    for (const Line& l : m_lines) {
        if (l.isEntry && l.key.compare(key, Qt::CaseInsensitive) == 0) {
            found = l.value;
        }
    }
    return found;
}

void DxvkConfig::setValue(const QString& key, const QString& value) {
    const QString trimmedKey = key.trimmed();
    const QString trimmedVal = value.trimmed();
    if (trimmedKey.isEmpty()) {
        return;
    }
    if (trimmedVal.isEmpty()) {
        removeKey(trimmedKey);
        return;
    }

    bool updated = false;
    QList<Line> nextLines;
    nextLines.reserve(m_lines.size() + 1);
    for (Line l : m_lines) {
        if (l.isEntry && l.key.compare(trimmedKey, Qt::CaseInsensitive) == 0) {
            if (!updated) {
                l.key = trimmedKey;
                l.value = trimmedVal;
                l.raw = QStringLiteral("%1 = %2").arg(trimmedKey, trimmedVal);
                nextLines.append(std::move(l));
                updated = true;
            }
            // Drop duplicate older assignments for the same key
            continue;
        }
        nextLines.append(std::move(l));
    }

    if (!updated) {
        Line added;
        added.isEntry = true;
        added.key = trimmedKey;
        added.value = trimmedVal;
        added.raw = QStringLiteral("%1 = %2").arg(trimmedKey, trimmedVal);
        nextLines.append(std::move(added));
    }
    m_lines = std::move(nextLines);
}

void DxvkConfig::removeKey(const QString& key) {
    QList<Line> nextLines;
    nextLines.reserve(m_lines.size());
    for (const Line& l : m_lines) {
        if (l.isEntry && l.key.compare(key, Qt::CaseInsensitive) == 0) {
            continue;
        }
        nextLines.append(l);
    }
    m_lines = std::move(nextLines);
}

QMap<QString, QString> DxvkConfig::allValues() const {
    QMap<QString, QString> map;
    for (const Line& l : m_lines) {
        if (l.isEntry) {
            map.insert(l.key, l.value);
        }
    }
    return map;
}

QString DxvkConfig::unknownAndCommentLines(const QStringList& knownKeys) const {
    QSet<QString> knownLower;
    for (const QString& k : knownKeys) {
        knownLower.insert(k.toLower());
    }
    QStringList out;
    for (const Line& l : m_lines) {
        if (l.isEntry && knownLower.contains(l.key.toLower())) {
            continue;
        }
        out.append(l.raw);
    }
    return out.join(QLatin1Char('\n'));
}

void DxvkConfig::setUnknownAndCommentLines(const QStringList& knownKeys,
                                           const QString& customLines) {
    QSet<QString> knownLower;
    for (const QString& k : knownKeys) {
        knownLower.insert(k.toLower());
    }

    // Preserve currently active known entries
    QList<Line> knownEntries;
    for (const Line& l : m_lines) {
        if (l.isEntry && knownLower.contains(l.key.toLower())) {
            knownEntries.append(l);
        }
    }

    const DxvkConfig parsedCustom = parse(customLines);
    QList<Line> merged;
    merged.reserve(knownEntries.size() + parsedCustom.m_lines.size());

    // Keep comments and unknown entries first, skipping any keys that collide with knownKeys
    for (const Line& l : parsedCustom.m_lines) {
        if (l.isEntry && knownLower.contains(l.key.toLower())) {
            continue;
        }
        merged.append(l);
    }
    for (const Line& l : knownEntries) {
        merged.append(l);
    }

    m_lines = std::move(merged);
}

QString DxvkConfig::serialize() const {
    if (m_lines.isEmpty()) {
        return {};
    }
    QStringList out;
    out.reserve(m_lines.size());
    for (const Line& l : m_lines) {
        out.append(l.raw);
    }
    return out.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QStringList DxvkConfig::parseHudTokens(const QString& hudValue) {
    QStringList tokens;
    const QStringList parts = hudValue.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& p : parts) {
        const QString t = p.trimmed();
        if (!t.isEmpty() && !tokens.contains(t, Qt::CaseInsensitive)) {
            tokens.append(t);
        }
    }
    return tokens;
}

QString DxvkConfig::formatHudTokens(const QStringList& tokens) {
    QStringList cleaned;
    for (const QString& p : tokens) {
        const QString t = p.trimmed();
        if (!t.isEmpty() && !cleaned.contains(t, Qt::CaseInsensitive)) {
            cleaned.append(t);
        }
    }
    return cleaned.join(QLatin1Char(','));
}

} // namespace vkiz
