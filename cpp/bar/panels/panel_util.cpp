#include "panel_util.h"

#include <algorithm>

#include <QHBoxLayout>
#include <QVBoxLayout>

namespace xerotop {

QWidget *panelBox() {
    auto *box = new QWidget;
    box->setProperty("role", "panel");
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(4, 0, 4, 0);
    layout->setSpacing(2);
    return box;
}

QLabel *panelLabel(const QString &text, const char *role) {
    auto *label = new QLabel(text);
    label->setProperty("role", role);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(false);
    return label;
}

QLabel *subLabel(const QString &text) {
    auto *label = panelLabel(text, "sub");
    label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return label;
}

std::pair<QWidget *, QLabel *> headerRow(const QString &title, bool showLabel) {
    auto *row = new QWidget;
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    auto *name = panelLabel(title, "label");
    name->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    name->setMinimumWidth(0);
    auto *value = panelLabel(QStringLiteral("--"), "value");
    value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    value->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    // Tabular digits keep a changing value from resizing the panel.
    QFont font = value->font();
    font.setStyleHint(QFont::Monospace);
    value->setFont(font);

    layout->addWidget(name, 1);
    layout->addWidget(value, 0);
    if (!showLabel)
        row->hide();
    return {row, value};
}

QColor graphBackground(const Theme &theme) {
    const auto [r, g, b] = parseHex(theme.graphBackground);
    QColor color(r, g, b);
    color.setAlphaF(std::clamp(theme.graphBackgroundOpacity, 0.0, 1.0));
    return color;
}

QString fontSizeKey(FontSize size) {
    switch (size) {
    case FontSize::Small: return QStringLiteral("s");
    case FontSize::Medium: return QStringLiteral("m");
    case FontSize::Large: return QStringLiteral("l");
    }
    return QStringLiteral("s");
}

QString textColorKey(TextColor color) {
    switch (color) {
    case TextColor::Muted: return QStringLiteral("muted");
    case TextColor::Label: return QStringLiteral("label");
    case TextColor::Value: return QStringLiteral("value");
    }
    return QStringLiteral("muted");
}

} // namespace xerotop
