#pragma once

#include <QHash>
#include <QString>

#include "page.h"

class QLabel;
class QListWidget;
class QScrollArea;

namespace xerotop {

/// Master list of the configured panels plus the selected panel's detail pane.
/// Panel membership/order is owned by the Layout page; this page only edits the
/// fields of one existing panel, addressing it by its index in the `panel`
/// array (which stays stable while no structural edit happens).
class PanelsPage : public PrefsPage {
    Q_OBJECT
public:
    explicit PanelsPage(PrefsWindow *window, QWidget *parent = nullptr);

    void reload() override;

protected:
    void showEvent(QShowEvent *event) override;

private:
    void rebuildDetail();
    QString labelFor(const QString &kind);

    QListWidget *m_list = nullptr;
    QScrollArea *m_scroll = nullptr;
    QHash<QString, QString> m_labels;
};

} // namespace xerotop
