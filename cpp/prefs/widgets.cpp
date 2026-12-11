#include "widgets.h"

#include <QComboBox>
#include <QFont>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPainter>
#include <QPaintEvent>
#include <QSignalBlocker>

#include <utility>
#include <vector>

#include "slider_row.h"
#include "bridge.h"

namespace xerotop {
namespace {

constexpr int kCustomIndex = -2;

QFont glyphFont(const QString &family) {
    QFont font;
    font.setFamilies({family, QStringLiteral("monospace")});
    return font;
}

} // namespace

// ---- ColorSwatch -----------------------------------------------------------

ColorSwatch::ColorSwatch(const QColor &color, QWidget *parent)
    : QAbstractButton(parent), m_color(color) {
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(this, &QAbstractButton::clicked, this, [this] { emit picked(m_color); });
}

void ColorSwatch::setColor(const QColor &color) {
    if (m_color == color)
        return;
    m_color = color;
    update();
}

QSize ColorSwatch::sizeHint() const {
    return {44, 22};
}

void ColorSwatch::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event)
    QPainter painter(this);
    const QRect area = rect().adjusted(0, 0, -1, -1);

    // Alpha checkerboard first, so the swatch stays truthful even for a colour
    // an old theme still carries with alpha (the picker writes `#rrggbb`).
    painter.save();
    painter.setClipRect(area);
    constexpr int cell = 5;
    for (int y = area.top(); y <= area.bottom(); y += cell) {
        for (int x = area.left(); x <= area.right(); x += cell) {
            const bool odd = ((x - area.left()) / cell + (y - area.top()) / cell) % 2;
            painter.fillRect(QRect(x, y, cell, cell),
                             odd ? QColor(0x8a, 0x8a, 0x8a) : QColor(0xb8, 0xb8, 0xb8));
        }
    }
    painter.restore();

    painter.fillRect(area, m_color);
    painter.setPen(palette().color(QPalette::Mid));
    painter.drawRect(area);
    if (hasFocus()) {
        painter.setPen(palette().color(QPalette::Highlight));
        painter.drawRect(area.adjusted(1, 1, -1, -1));
    }
}

// ---- HeaderGlyphPicker -----------------------------------------------------

HeaderGlyphPicker::HeaderGlyphPicker(const QString &fontFamily, QWidget *parent)
    : QWidget(parent) {
    m_combo = new QComboBox;
    m_custom = new QLineEdit;
    m_custom->setMaxLength(4);
    m_custom->setPlaceholderText(tr("glyph"));
    m_custom->setFixedWidth(56);
    m_custom->hide();

    m_combo->addItem(tr("— none —"), QString());

    const auto glyphs = headerGlyphsList();
    for (const PrefsGlyphInfo &info : glyphs)
        m_combo->addItem(qs(info.glyph) + QStringLiteral("  ") + qs(info.name), qs(info.glyph));

    m_combo->addItem(tr("custom…"), QStringLiteral("custom"));

    // The font comes from the active theme (a Nerd Font), so the glyphs render
    // in the combo popup as well as the field.
    m_fontFamily = fontFamily.isEmpty() ? QStringLiteral("FiraCode Nerd Font Mono") : fontFamily;
    const QFont font = glyphFont(m_fontFamily);
    m_combo->setFont(font);
    m_custom->setFont(font);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(m_combo);
    layout->addWidget(m_custom);

    connect(m_combo, &QComboBox::currentIndexChanged, this, [this](int) {
        const QString data = m_combo->currentData().toString();
        m_custom->setVisible(data == QLatin1String("custom"));
        emit glyphChanged(glyph());
    });
    connect(m_custom, &QLineEdit::textChanged, this, [this](const QString &) {
        if (m_combo->currentData().toString() == QLatin1String("custom"))
            emit glyphChanged(glyph());
    });
}

QString HeaderGlyphPicker::glyph() const {
    const QString data = m_combo->currentData().toString();
    if (data == QLatin1String("custom"))
        return m_custom->text().left(4);
    return data;
}

void HeaderGlyphPicker::setGlyph(const QString &glyph) {
    const QSignalBlocker blockerCombo(m_combo);
    const QSignalBlocker blockerEdit(m_custom);

    if (glyph.isEmpty()) {
        m_combo->setCurrentIndex(0);
        m_custom->clear();
        m_custom->hide();
        return;
    }

    for (int i = 1; i < m_combo->count(); ++i) {
        const QString data = m_combo->itemData(i).toString();
        if (data == QLatin1String("custom"))
            break;
        if (data == glyph) {
            m_combo->setCurrentIndex(i);
            m_custom->clear();
            m_custom->hide();
            return;
        }
    }

    m_combo->setCurrentIndex(m_combo->count() - 1); // custom…
    m_custom->setText(glyph);
    m_custom->show();
}

} // namespace xerotop
