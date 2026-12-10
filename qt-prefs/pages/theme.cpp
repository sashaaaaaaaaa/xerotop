#include "theme.h"

#include <QColorDialog>
#include <QComboBox>
#include <QFont>
#include <QFontDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPaintEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QVBoxLayout>

#include "bindings.h"
#include "prefs_window.h"

namespace xerotop {
namespace {

QColor parseColor(const QString &value) {
    const QColor color(value.trimmed());
    return color.isValid() ? color : QColor(0x80, 0x80, 0x80);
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

// ---- ThemePage -------------------------------------------------------------

ThemePage::ThemePage(PrefsWindow *window, QWidget *parent) : PrefsPage(window, parent) {
    auto *content = new QWidget;
    auto *form = new QFormLayout(content);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setContentsMargins(12, 12, 12, 12);

    m_selector = new QComboBox;
    m_selector->setToolTip(
        tr("Themes are palette + fonts; a theme made with \"Save + panel colours\"\n"
           "also restores sensor colours and header buttons."));
    form->addRow(tr("Theme"), m_selector);

    auto *fontRow = new QWidget;
    auto *fontLayout = new QHBoxLayout(fontRow);
    fontLayout->setContentsMargins(0, 0, 0, 0);
    m_font = new QLabel;
    m_font->setTextInteractionFlags(Qt::TextSelectableByMouse);
    fontLayout->addWidget(m_font, 1);
    m_fontButton = new QPushButton(tr("Choose font…"));
    fontLayout->addWidget(m_fontButton);
    form->addRow(tr("Font family"), fontRow);

    auto *sizeNote = new QLabel(
        tr("Sizes below override the theme and persist across theme switches. "
           "Values start at the active theme's size."));
    sizeNote->setWordWrap(true);
    form->addRow(sizeNote);

    m_small = new QSpinBox;
    m_normal = new QSpinBox;
    m_large = new QSpinBox;
    for (QSpinBox *spin : {m_small, m_normal, m_large}) {
        spin->setRange(4, 96);
        spin->setSuffix(tr(" px"));
    }
    form->addRow(tr("Small (sub-values, date)"), m_small);
    form->addRow(tr("Normal (labels, values)"), m_normal);
    form->addRow(tr("Large (clock)"), m_large);

    auto *separator = new QFrame;
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Sunken);
    form->addRow(separator);

    // Two label/swatch pairs per row, as in the GTK prefs.
    auto *gridWidget = new QWidget;
    m_grid = new QGridLayout(gridWidget);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setHorizontalSpacing(10);
    m_grid->setVerticalSpacing(6);
    m_grid->setColumnStretch(1, 1);
    m_grid->setColumnStretch(3, 1);

    // The field list is fixed, so build the grid once and only refresh the
    // fill on reload. Re-creating swatches here would destroy the widget that
    // owns an open colour dialog when the bar reports a state change.
    const auto initialFields = color_fields();
    const int columns = 2;
    for (int i = 0; i < static_cast<int>(initialFields.size()); ++i) {
        const ColorField &field = initialFields[static_cast<size_t>(i)];
        const QString key = qs(field.key);
        const QString label = qs(field.label);
        auto *swatch = new ColorSwatch(parseColor(QStringLiteral("#808080")));
        swatch->setAccessibleName(label);
        swatch->setToolTip(label);
        connect(swatch, &ColorSwatch::picked, this, [this, key, label](const QColor &current) {
            if (loading())
                return;
            const QColor chosen = QColorDialog::getColor(current, this, tr("Choose %1").arg(label));
            if (!chosen.isValid())
                return;
            m_window->themeDoc().setString(key.toStdString(), chosen.name());
            m_window->themeEdited();
        });

        auto *text = new QLabel(label);
        text->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_grid->addWidget(text, i / columns, (i % columns) * 2, Qt::AlignLeft);
        m_grid->addWidget(swatch, i / columns, (i % columns) * 2 + 1, Qt::AlignLeft);
        m_swatches.push_back(swatch);
    }

    form->addRow(gridWidget);

    m_graphOpacity = new SliderRow(0.0, 1.0, 0.01, 2);
    form->addRow(tr("Graph background opacity"), m_graphOpacity);

    auto *separator2 = new QFrame;
    separator2->setFrameShape(QFrame::HLine);
    separator2->setFrameShadow(QFrame::Sunken);
    form->addRow(separator2);

    auto *saveRow = new QWidget;
    auto *saveLayout = new QHBoxLayout(saveRow);
    saveLayout->setContentsMargins(0, 0, 0, 0);
    m_name = new QLineEdit;
    m_name->setPlaceholderText(tr("theme name"));
    m_name->setToolTip(tr("Letters, digits, '-' or '_'; \"default\" is reserved"));
    saveLayout->addWidget(m_name, 1);
    auto *saveButton = new QPushButton(tr("Save theme"));
    saveButton->setToolTip(tr("Write palette + fonts to themes/<name>.toml"));
    auto *savePanelsButton = new QPushButton(tr("Save + panel colours"));
    savePanelsButton->setToolTip(
        tr("Also bundle the current sensor colours and header buttons, so selecting\n"
           "this theme restores the whole look"));
    saveLayout->addWidget(saveButton);
    saveLayout->addWidget(savePanelsButton);
    form->addRow(tr("Save as"), saveRow);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(scroll);

    // ---- live edits -------------------------------------------------------
    connect(m_selector, &QComboBox::activated, this, [this](int index) {
        if (loading() || index < 0)
            return;
        m_window->selectTheme(m_selector->itemData(index).toString());
    });
    connect(m_fontButton, &QPushButton::clicked, this, &ThemePage::chooseFont);
    connect(m_small, &QSpinBox::valueChanged, this, [this](int value) {
        if (loading())
            return;
        doc().setInt("font.small", value);
        changed(QStringLiteral("font.small"));
    });
    connect(m_normal, &QSpinBox::valueChanged, this, [this](int value) {
        if (loading())
            return;
        doc().setInt("font.normal", value);
        changed(QStringLiteral("font.normal"));
    });
    connect(m_large, &QSpinBox::valueChanged, this, [this](int value) {
        if (loading())
            return;
        doc().setInt("font.large", value);
        changed(QStringLiteral("font.large"));
    });
    connect(m_graphOpacity, &SliderRow::valueChanged, this, [this](double value) {
        if (loading())
            return;
        m_window->themeDoc().setDouble("graph_background_opacity", value);
        m_window->themeEdited();
    });
    connect(saveButton, &QPushButton::clicked, this, [this] { saveTheme(false); });
    connect(savePanelsButton, &QPushButton::clicked, this, [this] { saveTheme(true); });

    connect(m_window, &PrefsWindow::reloadRequested, this, [this] { reload(); });
    connect(m_window, &PrefsWindow::barKeysChanged, this, [this] { reload(); });
}

void ThemePage::refreshNames() {
    const QString current = doc().getString("theme", QStringLiteral("default"));

    QStringList names;
    for (const rust::String &name : list_theme_names())
        names.append(qs(name));
    if (!names.contains(current)) {
        // The config names a theme that is not on disk or embedded (yet).
        names.append(current);
    }

    const QSignalBlocker blocker(m_selector);
    bool same = m_selector->count() == names.size();
    for (int i = 0; same && i < names.size(); ++i)
        same = m_selector->itemText(i) == names[i];
    if (!same) {
        m_selector->clear();
        for (const QString &name : names)
            m_selector->addItem(name, name);
    }
    if (const int index = m_selector->findData(current); index >= 0)
        m_selector->setCurrentIndex(index);
}

void ThemePage::reload() {
    setLoading(true);

    refreshNames();

    const Document &theme = m_window->themeDoc();
    const QString family = theme.getString("font_family", QStringLiteral("FiraCode Nerd Font Mono"));
    m_font->setText(family);
    {
        // Preview the family on the label without changing the window font.
        QFont preview(family);
        preview.setFamilies({family, QStringLiteral("monospace")});
        preview.setPointSize(11);
        m_font->setFont(preview);
    }

    // A size spin shows the config override when one exists, else the theme's
    // default. Editing writes the override, which is what the GTK prefs did.
    m_small->setValue(static_cast<int>(
        doc().getInt("font.small", theme.getInt("font_small", 10))));
    m_normal->setValue(static_cast<int>(
        doc().getInt("font.normal", theme.getInt("font_normal", 12))));
    m_large->setValue(static_cast<int>(
        doc().getInt("font.large", theme.getInt("font_large", 18))));

    const auto fields = color_fields();
    for (int i = 0; i < static_cast<int>(fields.size()) && i < static_cast<int>(m_swatches.size());
         ++i) {
        const ColorField &field = fields[static_cast<size_t>(i)];
        m_swatches[static_cast<size_t>(i)]->setColor(parseColor(theme.getString(
            qs(field.key).toStdString(), QStringLiteral("#808080"))));
    }

    m_graphOpacity->setValue(theme.getDouble("graph_background_opacity", 0.25));

    setLoading(false);
}

void ThemePage::chooseFont() {
    bool ok = false;
    QFont initial(m_font->text());
    if (initial.pointSize() <= 0)
        initial.setPointSize(11);
    const QFont chosen = QFontDialog::getFont(&ok, initial, this, tr("Bar font"));
    if (!ok)
        return;
    m_window->themeDoc().setString("font_family", chosen.family());
    m_window->themeEdited();
    reload();
}

void ThemePage::saveTheme(bool withPanels) {
    const QString name = m_name->text().trimmed();
    if (name.isEmpty()) {
        m_window->setStatus(tr("Enter a name for the theme first"));
        m_name->setFocus();
        return;
    }

    const SaveResult result =
        withPanels
            ? save_theme_with_panels(m_window->doc().text().toStdString(),
                                     m_window->themeDoc().text().toStdString(),
                                     name.toStdString())
            : save_theme_file(name.toStdString(), m_window->themeDoc().text().toStdString());
    if (!result.ok) {
        m_window->setStatus(tr("Save theme failed: %1").arg(qs(result.error)));
        return;
    }

    m_name->clear();
    // Making it active re-resolves the just-written file through Rust, so the
    // window and the bar share the bundle it may now carry.
    m_window->selectTheme(name);
    m_window->setStatus(tr("Theme saved to %1").arg(qs(result.path)));
    reload();
}

} // namespace xerotop
