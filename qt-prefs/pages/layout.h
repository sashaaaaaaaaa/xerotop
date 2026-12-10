#pragma once

#include <QHash>
#include <QListWidget>
#include <QString>
#include <toml.hpp>
#include <vector>

#include "page.h"

class QComboBox;
class QLabel;
class QPushButton;

namespace xerotop {

/// A list whose drop also reports the final order. `InternalMove` normally
/// emits `rowsMoved`, but reporting from `dropEvent` too keeps the document in
/// sync whichever way the view implements the move.
class PanelList : public QListWidget {
    Q_OBJECT
public:
    using QListWidget::QListWidget;

signals:
    void orderDropped();

protected:
    void dropEvent(QDropEvent *event) override;
};

/// Panel order and membership. The document itself is the source of truth:
/// each list row stores the index of its table in the document's `panel`
/// array, and any structural edit rewrites that array.
class LayoutPage : public PrefsPage {
    Q_OBJECT
public:
    explicit LayoutPage(PrefsWindow *window, QWidget *parent = nullptr);

    void reload() override;

private:
    void addPanel();
    void removePanel();
    void movePanel(int delta);
    void reorderFromList();
    void updateButtons();
    void updateSummary();
    QString labelFor(const QString &id);
    static QString panelType(const toml::table &table);
    void addRow(const QString &type, int documentIndex);

    PanelList *m_list = nullptr;
    QComboBox *m_kinds = nullptr;
    QPushButton *m_add = nullptr;
    QPushButton *m_remove = nullptr;
    QPushButton *m_up = nullptr;
    QPushButton *m_down = nullptr;
    QLabel *m_summary = nullptr;
    QHash<QString, QString> m_labels;
};

} // namespace xerotop
