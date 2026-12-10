#pragma once

#include <QMainWindow>
#include <QSet>
#include <QTimer>

#include "document.h"

class QLabel;
class QTabWidget;

namespace xerotop {

class Client;
class PrefsPage;
struct State;

/// The preferences window: owns the editable document, coalesces edits into
/// `Apply` calls and rebases bar-owned keys when the bar changes on its own.
class PrefsWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit PrefsWindow(Client *client, QWidget *parent = nullptr);

    Document &doc() { return m_doc; }
    const Document &doc() const { return m_doc; }

    /// The active theme document (palette + fonts). It is separate from the
    /// config file, so the Theme page edits it directly.
    Document &themeDoc() { return m_themeDoc; }
    const Document &themeDoc() const { return m_themeDoc; }

    quint64 rev() const { return m_rev; }
    bool live() const { return m_live; }

    void addPage(PrefsPage *page, const QString &title);

    /// Record a key path edited since the last successful Apply.
    void markDirty(const QString &path);
    bool isDirty(const QString &path) const { return m_dirty.contains(path); }

    /// A Theme-page widget changed the active theme document.
    void themeEdited();

    /// Resolve `name`, stamp the bundle it carries into the config and make it
    /// the active theme. Rust does the resolution, so bar and prefs agree.
    void selectTheme(const QString &name);

    /// 16 ms single-shot debounce -> one Apply per burst of edits.
    void scheduleApply();

    void setStatus(const QString &text);

public slots:
    void reloadFromBar();
    void save();
    void applyNow();

signals:
    /// The document was replaced wholesale (clean form): every page re-reads it.
    void reloadRequested();
    /// Only bar-owned keys were patched while the user has unsaved edits.
    void barKeysChanged();

private:
    void load();
    void buildUi();
    void handleState(const QString &config, const QString &theme, const QString &name,
                     quint64 rev);
    void patchBarOwned(const QString &barConfig);
    void setThemeText(const QString &text);
    QString resolvedTheme() const;

    /// Text to hand to the bar. With `theme_switch.auto` on, the bar's active
    /// theme wins over the configured one so an Apply cannot flip the palette.
    QString applyConfigText() const;
    /// Text to write on disk. With `theme_switch.auto` on, keep the configured
    /// theme name instead of the auto-resolved one, and leave a sparse config
    /// without a `theme` key sparse.
    QString saveConfigText() const;
    QString fileStamp() const;
    static bool parseTable(const QString &text, toml::table *out);

    Client *m_client;
    Document m_doc;
    Document m_defaults;
    Document m_themeDoc;
    QString m_originalText;
    QString m_loadedStamp;
    QString m_themeText;
    /// Configured theme name (the file's `theme`, or a Theme-page pick), kept
    /// apart from the bar's auto-resolved active theme below.
    QString m_configuredTheme;
    /// Active theme name reported by the bar's GetState/StateChanged.
    QString m_activeTheme;
    /// The loaded file mentions `theme`; used to avoid expanding sparse configs.
    bool m_themeKeyPresent = false;
    /// The user picked a theme explicitly, so Save should persist it.
    bool m_themeChosen = false;
    QTabWidget *m_tabs = nullptr;
    QLabel *m_status = nullptr;
    QTimer m_timer;
    QSet<QString> m_dirty;
    quint64 m_rev = 0;
    bool m_live = false;
    /// The Theme page edited the palette while the bar was possibly switching
    /// themes itself; keep the user's document until it has been applied.
    bool m_themeDirty = false;
};

} // namespace xerotop
