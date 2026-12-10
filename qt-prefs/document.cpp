#include "document.h"

#include <sstream>
#include <utility>

namespace xerotop {

bool Document::parse(const QString &text, QString *error) {
    try {
        m_table = toml::parse(text.toStdString(), "config.toml");
    } catch (const toml::parse_error &e) {
        if (error)
            *error = QString::fromStdString(std::string(e.description()));
        return false;
    }
    return true;
}

QString Document::text() const {
    std::ostringstream out;
    out << m_table;
    return QString::fromStdString(out.str());
}

QStringList Document::split(std::string_view path) {
    return QString::fromLatin1(path.data(), static_cast<qsizetype>(path.size())).split(QLatin1Char('.'));
}

const toml::node *Document::lookup(std::string_view path) const {
    const toml::node *node = &m_table;
    for (const QString &part : split(path)) {
        if (part.isEmpty())
            return nullptr;
        const std::string key = part.toStdString();
        if (node->is_table()) {
            node = node->as_table()->get(key);
        } else if (node->is_array()) {
            bool ok = false;
            const int index = part.toInt(&ok);
            if (!ok || index < 0)
                return nullptr;
            node = node->as_array()->get(static_cast<std::size_t>(index));
        } else {
            return nullptr;
        }
        if (!node)
            return nullptr;
    }
    return node;
}

const toml::node *Document::find(std::string_view path) const {
    if (const toml::node *node = lookup(path))
        return node;
    return m_fallback ? m_fallback->lookup(path) : nullptr;
}

QString Document::getString(std::string_view path, const QString &fallback) const {
    if (const toml::node *node = find(path)) {
        if (const auto value = node->value<std::string>())
            return QString::fromStdString(*value);
    }
    return fallback;
}

qint64 Document::getInt(std::string_view path, qint64 fallback) const {
    if (const toml::node *node = find(path)) {
        if (const auto value = node->value<int64_t>())
            return static_cast<qint64>(*value);
    }
    return fallback;
}

double Document::getDouble(std::string_view path, double fallback) const {
    if (const toml::node *node = find(path)) {
        if (const auto value = node->value<double>())
            return *value;
        if (const auto value = node->value<int64_t>())
            return static_cast<double>(*value);
    }
    return fallback;
}

bool Document::getBool(std::string_view path, bool fallback) const {
    if (const toml::node *node = find(path)) {
        if (const auto value = node->value<bool>())
            return *value;
    }
    return fallback;
}

const toml::array *Document::getArray(std::string_view path) const {
    if (const toml::node *node = find(path)) {
        if (const auto *array = node->as_array())
            return array;
    }
    return nullptr;
}

toml::array *Document::panelArray() {
    if (toml::node *node = m_table.get("panel")) {
        if (node->is_array())
            return node->as_array();
        m_table.insert_or_assign("panel", toml::array{});
        return m_table.get("panel")->as_array();
    }
    if (m_fallback) {
        if (const toml::array *fallback = m_fallback->getArray("panel")) {
            m_table.insert_or_assign("panel", *fallback);
            return m_table.get("panel")->as_array();
        }
    }
    m_table.insert_or_assign("panel", toml::array{});
    return m_table.get("panel")->as_array();
}

void Document::setString(std::string_view path, const QString &value) {
    const auto parts = split(path);
    setNode(parts, toml::node_view<const toml::node>(toml::value<std::string>(value.toStdString())));
}

void Document::setInt(std::string_view path, qint64 value) {
    const auto parts = split(path);
    setNode(parts, toml::node_view<const toml::node>(toml::value<int64_t>(static_cast<int64_t>(value))));
}

void Document::setDouble(std::string_view path, double value) {
    const auto parts = split(path);
    setNode(parts, toml::node_view<const toml::node>(toml::value<double>(value)));
}

void Document::setBool(std::string_view path, bool value) {
    const auto parts = split(path);
    setNode(parts, toml::node_view<const toml::node>(toml::value<bool>(value)));
}

toml::table &Document::parent(const QStringList &parts) {
    toml::table *table = &m_table;
    for (qsizetype i = 0; i + 1 < parts.size(); ++i) {
        const std::string key = parts.at(i).toStdString();
        toml::node *node = table->get(key);
        if (!node || !node->is_table()) {
            table->insert_or_assign(key, toml::table{});
            node = table->get(key);
        }
        table = node->as_table();
    }
    return *table;
}

void Document::setNode(const QStringList &parts, toml::node_view<const toml::node> node) {
    if (parts.isEmpty())
        return;
    parent(parts).insert_or_assign(parts.last().toStdString(), node);
}

static void mergeTables(toml::table &destination, const toml::table &patch) {
    for (auto &&[key, value] : patch) {
        if (value.is_table()) {
            if (toml::node *existing = destination.get(key); existing && existing->is_table()) {
                mergeTables(*existing->as_table(), *value.as_table());
                continue;
            }
        }
        destination.insert_or_assign(key, toml::node_view<const toml::node>(value));
    }
}

void Document::merge(const toml::table &patch) {
    mergeTables(m_table, patch);
}

void Document::mergeBarOwned(const toml::table &barConfig, const QSet<QString> &dirty) {
    if (!dirty.contains(QStringLiteral("theme"))) {
        if (const toml::node *theme = barConfig.get("theme"))
            setNode(split("theme"), toml::node_view<const toml::node>(*theme));
    }
    if (!dirty.contains(QStringLiteral("temp.sensor"))) {
        if (const toml::node *temp = barConfig.get("temp"); temp && temp->is_table()) {
            if (const toml::node *sensors = temp->as_table()->get("sensor"))
                setNode(split("temp.sensor"), toml::node_view<const toml::node>(*sensors));
        }
    }
    if (!dirty.contains(QStringLiteral("header_button"))) {
        if (const toml::node *header = barConfig.get("header_button"))
            setNode(split("header_button"), toml::node_view<const toml::node>(*header));
    }
}

} // namespace xerotop
