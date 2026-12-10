#pragma once

#include <QWidget>

#include "prefs_window.h"

namespace xerotop {

/// Base class for a tab. The window owns the document; pages read values from
/// it in `reload()` and write back through `changed()`.
class PrefsPage : public QWidget {
    Q_OBJECT
public:
    explicit PrefsPage(PrefsWindow *window, QWidget *parent = nullptr)
        : QWidget(parent), m_window(window) {}

    virtual void reload() = 0;

protected:
    Document &doc() { return m_window->doc(); }
    void changed(const QString &path) { m_window->markDirty(path); }
    bool loading() const { return m_loading; }
    void setLoading(bool loading) { m_loading = loading; }

    PrefsWindow *m_window;

private:
    bool m_loading = false;
};
} // namespace xerotop
