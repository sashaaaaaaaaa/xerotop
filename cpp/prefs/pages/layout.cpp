#include "layout.h"

#include <QComboBox>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>
#include <utility>

#include "slider_row.h"
#include "bridge.h"
#include "prefs_window.h"

namespace xerotop {
namespace {

constexpr int kIndexRole = Qt::UserRole;

QPushButton *makeButton(const QString &iconName, const QString &text, const QString &tooltip) {
    auto *button = new QPushButton;
    const QIcon icon = QIcon::fromTheme(iconName);
    if (icon.isNull())
        button->setText(text);
    else
        button->setIcon(icon);
    button->setToolTip(tooltip);
    button->setAccessibleName(text);
    return button;
}

} // namespace

void PanelList::dropEvent(QDropEvent *event) {
    QListWidget::dropEvent(event);
    emit orderDropped();
}

LayoutPage::LayoutPage(PrefsWindow *window, QWidget *parent) : PrefsPage(window, parent) {
    auto *intro = new QLabel(
        tr("Panels appear in this order. Drag a row, or use the arrows, to move it.\n"
           "Structural changes rebuild the bar, so graph history restarts."));
    intro->setWordWrap(true);

    m_list = new PanelList;
    m_list->setDragDropMode(QAbstractItemView::InternalMove);
    m_list->setDefaultDropAction(Qt::MoveAction);
    m_list->setDragEnabled(true);
    m_list->setAcceptDrops(true);
    m_list->setDropIndicatorShown(true);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setAlternatingRowColors(true);

    m_kinds = new QComboBox;
    for (const PanelKindInfo &kind : panelKindsList())
        m_kinds->addItem(qs(kind.label), qs(kind.id));

    m_add = makeButton(QStringLiteral("list-add"), tr("Add"), tr("Add a panel of this kind"));
    m_remove = makeButton(QStringLiteral("list-remove"), tr("Remove"), tr("Remove the selected panel"));
    m_up = makeButton(QStringLiteral("go-up"), tr("Up"), tr("Move the selected panel up"));
    m_down = makeButton(QStringLiteral("go-down"), tr("Down"), tr("Move the selected panel down"));

    m_summary = new QLabel;
    m_summary->setWordWrap(true);

    auto *addRow = new QHBoxLayout;
    addRow->addWidget(m_kinds, 1);
    addRow->addWidget(m_add);

    auto *buttonColumn = new QVBoxLayout;
    buttonColumn->addWidget(m_up);
    buttonColumn->addWidget(m_down);
    buttonColumn->addWidget(m_remove);
    buttonColumn->addStretch(1);

    auto *middle = new QHBoxLayout;
    middle->addWidget(m_list, 1);
    middle->addLayout(buttonColumn);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(intro);
    layout->addLayout(middle, 1);
    layout->addWidget(m_summary);
    layout->addLayout(addRow);

    connect(m_add, &QPushButton::clicked, this, &LayoutPage::addPanel);
    connect(m_remove, &QPushButton::clicked, this, &LayoutPage::removePanel);
    connect(m_up, &QPushButton::clicked, this, [this] { movePanel(-1); });
    connect(m_down, &QPushButton::clicked, this, [this] { movePanel(1); });
    connect(m_list, &QListWidget::currentRowChanged, this, &LayoutPage::updateButtons);
    connect(m_list, &PanelList::orderDropped, this, [this] {
        reorderFromList();
        updateButtons();
    });
    connect(m_window, &PrefsWindow::reloadRequested, this, [this] { reload(); });

    updateButtons();
}

QString LayoutPage::panelType(const toml::table &table) {
    if (const toml::node *node = table.get("type")) {
        if (const auto type = node->value<std::string>())
            return QString::fromStdString(*type);
    }
    return {};
}

QString LayoutPage::labelFor(const QString &id) {
    if (m_labels.isEmpty()) {
        for (const PanelKindInfo &kind : panelKindsList())
            m_labels.insert(qs(kind.id), qs(kind.label));
    }
    return m_labels.value(id, id);
}

void LayoutPage::addRow(const QString &type, int documentIndex) {
    auto *item = new QListWidgetItem(labelFor(type), m_list);
    item->setData(kIndexRole, documentIndex);
    item->setToolTip(tr("type = %1").arg(type.isEmpty() ? tr("<missing>") : type));
    // No `ItemIsDropEnabled`: an "on item" drop is ambiguous and makes Qt skip
    // its own model-based row move, so let every item fall back to above/below.
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
}

void LayoutPage::reload() {
    setLoading(true);
    m_list->clear();

    if (const toml::array *panels = doc().getArray("panel")) {
        int index = 0;
        for (const toml::node &node : *panels) {
            if (const toml::table *table = node.as_table())
                addRow(panelType(*table), index);
            else
                addRow(QString(), index);
            ++index;
        }
    }

    setLoading(false);
    updateSummary();
    updateButtons();
}

void LayoutPage::addPanel() {
    const QString id = m_kinds->currentData().toString();
    toml::table panel;
    try {
        panel = toml::parse(qs(defaultPanelText(id.toStdString())).toStdString(), "panel");
    } catch (const toml::parse_error &e) {
        m_window->setStatus(tr("Cannot add panel: %1")
                                .arg(QString::fromStdString(std::string(e.description()))));
        return;
    }

    toml::array *panels = doc().panelArray();
    panels->push_back(std::move(panel));
    const int index = static_cast<int>(panels->size()) - 1;
    addRow(id, index);
    m_list->setCurrentRow(m_list->count() - 1);
    m_list->scrollToBottom();

    changed(QStringLiteral("panel"));
    updateSummary();
    updateButtons();
}

void LayoutPage::removePanel() {
    const int row = m_list->currentRow();
    if (row < 0)
        return;

    const int index = m_list->item(row)->data(kIndexRole).toInt();
    toml::array *panels = doc().panelArray();
    if (index >= 0 && index < static_cast<int>(panels->size()))
        panels->erase(panels->begin() + index);

    delete m_list->takeItem(row);
    // Later rows point one slot further into the array.
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem *item = m_list->item(i);
        const int value = item->data(kIndexRole).toInt();
        if (value > index)
            item->setData(kIndexRole, value - 1);
    }

    changed(QStringLiteral("panel"));
    updateSummary();
    updateButtons();
}

void LayoutPage::movePanel(int delta) {
    const int row = m_list->currentRow();
    const int target = row + delta;
    if (row < 0 || target < 0 || target >= m_list->count())
        return;

    QListWidgetItem *item = m_list->takeItem(row);
    m_list->insertItem(target, item);
    m_list->setCurrentRow(target);
    reorderFromList();
    updateButtons();
}

/// The list holds the new order; rewrite the document's array from it and
/// renumber the rows so the indices stay valid for the next edit.
void LayoutPage::reorderFromList() {
    // Rows renumber after every sync, so a drop that did not move anything
    // leaves the identity order and must not dirty the document.
    bool moved = false;
    for (int row = 0; row < m_list->count(); ++row) {
        if (m_list->item(row)->data(kIndexRole).toInt() != row) {
            moved = true;
            break;
        }
    }
    if (!moved)
        return;

    toml::array *panels = doc().panelArray();
    const toml::array source = *panels;

    std::vector<toml::table> tables;
    tables.reserve(m_list->count());
    for (int row = 0; row < m_list->count(); ++row) {
        const int index = m_list->item(row)->data(kIndexRole).toInt();
        if (const toml::node *node = source.get(static_cast<std::size_t>(index))) {
            if (const toml::table *table = node->as_table())
                tables.push_back(*table);
        }
    }

    panels->clear();
    for (toml::table &table : tables)
        panels->push_back(std::move(table));
    for (int row = 0; row < m_list->count(); ++row)
        m_list->item(row)->setData(kIndexRole, row);

    changed(QStringLiteral("panel"));
    updateSummary();
}

void LayoutPage::updateButtons() {
    const int row = m_list->currentRow();
    m_remove->setEnabled(row >= 0);
    m_up->setEnabled(row > 0);
    m_down->setEnabled(row >= 0 && row + 1 < m_list->count());
}

void LayoutPage::updateSummary() {
    const int count = m_list->count();
    m_summary->setText(count == 0 ? tr("No panels: the bar would be empty.")
                                  : count == 1 ? tr("1 panel in this order.")
                                               : tr("%1 panels in this order.").arg(count));
}

} // namespace xerotop
