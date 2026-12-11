#include "detail_helpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFont>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QWidget>

#include <memory>
#include <utility>

#include "slider_row.h"
#include "bridge.h"
#include "prefs_window.h"

namespace xerotop {

QWidget *detailContainer(QFormLayout **form) {
    auto *content = new QWidget;
    auto *layout = new QFormLayout(content);
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setVerticalSpacing(6);
    if (form)
        *form = layout;
    return content;
}

void addSection(QFormLayout *form, const QString &title) {
    auto *label = new QLabel(title);
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    label->setContentsMargins(0, 10, 0, 2);
    form->addRow(label);
}

QSpinBox *addSpin(QFormLayout *form, const QString &label, int value, int minimum, int maximum,
                  const QString &suffix, const std::function<void(int)> &onEdit, int step) {
    auto *spin = new QSpinBox;
    spin->setRange(minimum, maximum);
    spin->setSingleStep(step);
    spin->setSuffix(suffix);
    spin->setValue(value);
    form->addRow(label, spin);
    QObject::connect(spin, &QSpinBox::valueChanged, spin, onEdit);
    return spin;
}

QDoubleSpinBox *addDoubleSpin(QFormLayout *form, const QString &label, double value,
                              double minimum, double maximum, double step, int decimals,
                              const QString &suffix, const std::function<void(double)> &onEdit) {
    auto *spin = new QDoubleSpinBox;
    spin->setRange(minimum, maximum);
    spin->setSingleStep(step);
    spin->setDecimals(decimals);
    spin->setSuffix(suffix);
    spin->setValue(value);
    form->addRow(label, spin);
    QObject::connect(spin, &QDoubleSpinBox::valueChanged, spin, onEdit);
    return spin;
}

QLineEdit *addLineEdit(QFormLayout *form, const QString &label, const QString &value,
                       const QString &placeholder,
                       const std::function<void(const QString &)> &onEdit) {
    auto *edit = new QLineEdit;
    edit->setText(value);
    edit->setPlaceholderText(placeholder);
    form->addRow(label, edit);
    // `editingFinished` fires on Enter and on focus-out, which is exactly the
    // GTK `activate` + focus-leave pair: typing a whole command does not apply
    // (and rebuild the bar) on every keystroke. Track the last committed text
    // so reverting to the original value is still written.
    auto last = std::make_shared<QString>(value);
    QObject::connect(edit, &QLineEdit::editingFinished, edit, [edit, last, onEdit] {
        if (edit->text() == *last)
            return;
        *last = edit->text();
        onEdit(edit->text());
    });
    return edit;
}

QCheckBox *addCheck(QFormLayout *form, const QString &label, bool checked,
                    const std::function<void(bool)> &onEdit) {
    auto *check = new QCheckBox(label);
    check->setChecked(checked);
    form->addRow(check);
    QObject::connect(check, &QCheckBox::toggled, check, onEdit);
    return check;
}

QComboBox *addCombo(QFormLayout *form, const QString &label,
                    const QList<QPair<QString, QString>> &items, const QString &current,
                    const std::function<void(const QString &)> &onEdit) {
    auto *combo = new QComboBox;
    for (const auto &[text, data] : items)
        combo->addItem(text, data);
    const int index = combo->findData(current);
    if (index >= 0)
        combo->setCurrentIndex(index);
    form->addRow(label, combo);
    QObject::connect(combo, &QComboBox::currentIndexChanged, combo,
            [combo, onEdit](int) { onEdit(combo->currentData().toString()); });
    return combo;
}

QString panelPath(int index, const QString &key) {
    return QStringLiteral("panel.%1.%2").arg(index).arg(key);
}

bool barIsHorizontal(PrefsWindow *window) {
    const QString edge = window->doc().getString("bar.edge", QStringLiteral("right"));
    return edge == QLatin1String("top") || edge == QLatin1String("bottom");
}

bool kindHasGraph(const QString &kind) {
    for (const PanelKindInfo &info : panelKindsList()) {
        if (qs(info.id) == kind)
            return info.graph;
    }
    return false;
}

bool kindHasLabelToggle(const QString &kind) {
    for (const PanelKindInfo &info : panelKindsList()) {
        if (qs(info.id) == kind)
            return info.labelToggle;
    }
    return false;
}

void addIntervalRow(PrefsWindow *window, QFormLayout *form, int index) {
    const QString path = panelPath(index, QStringLiteral("interval"));
    const double value = window->doc().getDouble(path.toStdString(), 1.0);
    addDoubleSpin(form, QObject::tr("Update interval"), value, 0.1, 600.0, 0.5, 1,
                  QObject::tr(" s"), [window, path](double v) {
                      window->doc().setDouble(path.toStdString(), v);
                      window->markDirty(QStringLiteral("panel"));
                  });
}

void addShowLabelRow(PrefsWindow *window, QFormLayout *form, int index) {
    const QString path = panelPath(index, QStringLiteral("show_label"));
    const bool value = window->doc().getBool(path.toStdString(), true);
    auto *check = addCheck(form, QObject::tr("Show label row"), value, [window, path](bool on) {
        window->doc().setBool(path.toStdString(), on);
        window->markDirty(QStringLiteral("panel"));
    });
    check->setToolTip(
        QObject::tr("Off: just the graphic, no label/value header (e.g. cores under cpu)"));
}

void addGraphRows(PrefsWindow *window, QFormLayout *form, int index, int defaultHeight) {
    const QString graphPath = panelPath(index, QStringLiteral("graph"));
    auto *graph = addCheck(form, QObject::tr("Show history graph"),
                           window->doc().getBool(graphPath.toStdString(), true),
                           [window, graphPath](bool on) {
                               window->doc().setBool(graphPath.toStdString(), on);
                               window->markDirty(QStringLiteral("panel"));
                           });
    graph->setToolTip(QObject::tr("The history graph below the label row"));

    const QString heightPath = panelPath(index, QStringLiteral("graph_height"));
    addSpin(form, QObject::tr("Graph height"), static_cast<int>(
                 window->doc().getInt(heightPath.toStdString(), defaultHeight)),
            6, 200, QObject::tr(" px"), [window, heightPath](int v) {
                window->doc().setInt(heightPath.toStdString(), v);
                window->markDirty(QStringLiteral("panel"));
            });

    const QString windowPath = panelPath(index, QStringLiteral("graph_window"));
    addSpin(form, QObject::tr("Graph window"),
            static_cast<int>(window->doc().getInt(windowPath.toStdString(), 60)), 10, 600,
            QObject::tr(" s"), [window, windowPath](int v) {
                window->doc().setInt(windowPath.toStdString(), v);
                window->markDirty(QStringLiteral("panel"));
            }, 5);

    if (barIsHorizontal(window)) {
        const QString widthPath = panelPath(index, QStringLiteral("graph_width"));
        addSpin(form, QObject::tr("Graph width"),
                static_cast<int>(window->doc().getInt(widthPath.toStdString(), 80)), 16, 400,
                QObject::tr(" px"), [window, widthPath](int v) {
                    window->doc().setInt(widthPath.toStdString(), v);
                    window->markDirty(QStringLiteral("panel"));
                }, 4);
    }
}

} // namespace xerotop
