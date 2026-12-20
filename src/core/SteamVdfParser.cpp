#include "core/SteamVdfParser.h"

#include <QFile>
#include <QStringConverter>
#include <QTextStream>

namespace vkiz {

const VdfNode* VdfNode::child(const QString& key) const {
    if (!isObject) {
        return nullptr;
    }
    const auto it = children.constFind(key.toLower());
    return it == children.constEnd() ? nullptr : &it.value();
}

QString VdfNode::stringValue(const QString& key, const QString& defaultValue) const {
    const VdfNode* node = child(key);
    if (!node || node->isObject) {
        return defaultValue;
    }
    return node->value;
}

namespace {

class Cursor {
public:
    explicit Cursor(const QString& text) : m_text(text) {}

    void skipWhitespaceAndComments() {
        while (m_pos < m_text.size()) {
            const QChar ch = m_text[m_pos];
            if (ch.isSpace()) {
                ++m_pos;
                continue;
            }
            if (ch == QLatin1Char('/') && m_pos + 1 < m_text.size() &&
                m_text[m_pos + 1] == QLatin1Char('/')) {
                m_pos += 2;
                while (m_pos < m_text.size() && m_text[m_pos] != QLatin1Char('\n')) {
                    ++m_pos;
                }
                continue;
            }
            break;
        }
    }

    bool atEnd() {
        skipWhitespaceAndComments();
        return m_pos >= m_text.size();
    }

    QChar peek() {
        skipWhitespaceAndComments();
        return m_pos < m_text.size() ? m_text[m_pos] : QChar();
    }

    bool consume(QChar expected) {
        skipWhitespaceAndComments();
        if (m_pos < m_text.size() && m_text[m_pos] == expected) {
            ++m_pos;
            return true;
        }
        return false;
    }

    bool readToken(QString& out, QString* error) {
        skipWhitespaceAndComments();
        if (m_pos >= m_text.size()) {
            if (error) *error = QStringLiteral("Unexpected end of VDF input");
            return false;
        }

        if (m_text[m_pos] == QLatin1Char('"')) {
            ++m_pos;
            out.clear();
            while (m_pos < m_text.size()) {
                const QChar ch = m_text[m_pos++];
                if (ch == QLatin1Char('"')) {
                    return true;
                }
                if (ch == QLatin1Char('\\') && m_pos < m_text.size()) {
                    const QChar next = m_text[m_pos++];
                    switch (next.toLatin1()) {
                    case 'n':
                        out.append(QLatin1Char('\n'));
                        break;
                    case 't':
                        out.append(QLatin1Char('\t'));
                        break;
                    case 'r':
                        out.append(QLatin1Char('\r'));
                        break;
                    case '\\':
                        out.append(QLatin1Char('\\'));
                        break;
                    case '"':
                        out.append(QLatin1Char('"'));
                        break;
                    default:
                        out.append(next);
                        break;
                    }
                } else {
                    out.append(ch);
                }
            }
            if (error) *error = QStringLiteral("Unterminated quoted string in VDF");
            return false;
        }

        // Unquoted token
        out.clear();
        while (m_pos < m_text.size()) {
            const QChar ch = m_text[m_pos];
            if (ch.isSpace() || ch == QLatin1Char('{') || ch == QLatin1Char('}') ||
                ch == QLatin1Char('"')) {
                break;
            }
            out.append(ch);
            ++m_pos;
        }
        if (out.isEmpty()) {
            if (error) {
                *error = QStringLiteral("Unexpected character '%1' at offset %2")
                             .arg(m_text[m_pos])
                             .arg(m_pos);
            }
            return false;
        }
        return true;
    }

    bool parseObjectBody(VdfNode& obj, bool expectClosingBrace, QString* error, int depth) {
        if (depth > 64) {
            if (error) *error = QStringLiteral("VDF nesting depth limit exceeded");
            return false;
        }
        obj.isObject = true;

        while (!atEnd()) {
            if (peek() == QLatin1Char('}')) {
                if (!expectClosingBrace) {
                    if (error) *error = QStringLiteral("Unexpected closing brace '}' in VDF");
                    return false;
                }
                consume(QLatin1Char('}'));
                return true;
            }

            QString key;
            if (!readToken(key, error)) {
                return false;
            }

            if (atEnd()) {
                if (error) {
                    *error = QStringLiteral("Missing value for key '%1' in VDF").arg(key);
                }
                return false;
            }

            if (peek() == QLatin1Char('{')) {
                consume(QLatin1Char('{'));
                VdfNode childObj;
                if (!parseObjectBody(childObj, true, error, depth + 1)) {
                    return false;
                }
                obj.children.insert(key.toLower(), std::move(childObj));
            } else {
                QString val;
                if (!readToken(val, error)) {
                    return false;
                }
                VdfNode leaf;
                leaf.isObject = false;
                leaf.value = std::move(val);
                obj.children.insert(key.toLower(), std::move(leaf));
            }
        }

        if (expectClosingBrace) {
            if (error) *error = QStringLiteral("Unterminated object '{' in VDF");
            return false;
        }
        return true;
    }

private:
    const QString& m_text;
    qsizetype m_pos = 0;
};

} // namespace

bool SteamVdfParser::parse(const QString& content, VdfNode& root, QString* errorMessage) {
    root = VdfNode{};
    Cursor cursor(content);
    return cursor.parseObjectBody(root, false, errorMessage, 0);
}

bool SteamVdfParser::parseFile(const QString& filePath, VdfNode& root, QString* errorMessage) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to open VDF file '%1': %2")
                                .arg(filePath, file.errorString());
        }
        return false;
    }

    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    const QString content = stream.readAll();
    file.close();
    return parse(content, root, errorMessage);
}

} // namespace vkiz
