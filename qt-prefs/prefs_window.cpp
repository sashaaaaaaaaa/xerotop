#include "prefs_window.h"

#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <utility>

#include "bindings.h"
#include "client.h"
#include "pages/general.h"
#include "pages/layout.h"
#include "pages/page.h"

namespace xerotop {

PrefsWindow::PrefsWindow(Client *client, QWidget *parent)
    : QMainWindow(parent), m_client(client) {
    setWindowTitle(tr("xerotop preferences"));
    m_defaults.parse(qs(default_config_toml()));
    m_doc.setFallback(&m_defaults);

    m_timer.setSingleShot(true);
    m_timer.setInterval(16);
    connect(&m_timer, &QTimer::timeout, this, &PrefsWindow::applyNow);

    buildUi();
    load();

    connect(m_client, &Client::stateChanged, this,
            [this](const QString &config, const QString &theme, const QString &name,
                   quint64 rev) { handleState(config, theme, name, rev); });

    addPage(new GeneralPage(this), tr("General"));
    addPage(new LayoutPage(this), tr("Layout"));
}

void PrefsWindow::buildUi() {
    m_tabs = new QTabWidget(this);
    setCentralWidget(m_tabs);

    m_status = new QLabel(this);
    statusBar()->addWidget(m_status, 1);

    auto *apply = new QPushButton(tr("Apply"), this);
    apply->setToolTip(tr("Send the current settings to the running bar now"));
    auto *save = new QPushButton(tr("Save"), this);
    save->setToolTip(tr("Write config.toml (comments are preserved)"));

    connect(apply, &QPushButton::clicked, this, &PrefsWindow::applyNow);
    connect(save, &QPushButton::clicked, this, &PrefsWindow::save);
    statusBar()->addPermanentWidget(apply);
    statusBar()->addPermanentWidget(save);
}

void PrefsWindow::addPage(PrefsPage *page, const QString &title) {
    m_tabs->addTab(page, title);
    page->reload();
}

void PrefsWindow::load() {
    m_dirty.clear();

    const LoadedConfig loaded = read_config_text();
    m_originalText = qs(loaded.text);
    QString error;
    if (!m_doc.parse(m_originalText, &error)) {
        m_originalText = qs(load_config_text());
        m_doc.parse(m_originalText);
        setStatus(tr("Config could not be parsed (%1); showing recovered values").arg(error));
    }
    m_loadedStamp = fileStamp();

    State state;
    m_live = m_client->ping() && m_client->getState(&state);
    if (m_live) {
        m_rev = state.rev;
        m_themeText = state.theme;
        patchBarOwned(state.config);
        setStatus(tr("Live: changes apply to the running bar"));
    } else {
        m_themeText = resolvedTheme();
        setStatus(tr("Bar not running: Save writes the file, live apply is off"));
    }
    if (loaded.salvaged)
        setStatus(tr("Recovered a config that did not parse; the original is in config.toml.bak"));
}

QString PrefsWindow::resolvedTheme() const {
    const QString name = m_doc.getString("theme", QStringLiteral("default"));
    return qs(resolve_theme(name.toStdString()));
}

QString PrefsWindow::fileStamp() const {
    const QFileInfo info(qs(config_file_path()));
    if (!info.exists())
        return {};
    return QStringLiteral("%1:%2").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
}

bool PrefsWindow::parseTable(const QString &text, toml::table *out) {
    try {
        *out = toml::parse(text.toStdString(), "bar-state.toml");
    } catch (const toml::parse_error &) {
        return false;
    }
    return true;
}

void PrefsWindow::patchBarOwned(const QString &barConfig) {
    toml::table bar;
    if (parseTable(barConfig, &bar))
        m_doc.mergeBarOwned(bar, m_dirty);
}

void PrefsWindow::handleState(const QString &config, const QString &theme, const QString &name,
                              quint64 rev) {
    Q_UNUSED(name)
    m_rev = rev;
    m_themeText = theme;

    // The bar only announces changes to the keys it owns (theme, sensor,
    // header button); everything else in the document is the user's. Rebase
    // just those, so a sparse config.toml stays sparse instead of adopting the
    // bar's fully-expanded serialisation.
    patchBarOwned(config);
    emit barKeysChanged();
    setStatus(m_dirty.isEmpty() ? tr("Updated from the bar")
                                : tr("Bar changed on its own; your edits were kept"));
}

void PrefsWindow::markDirty(const QString &path) {
    m_dirty.insert(path);
    scheduleApply();
}

void PrefsWindow::scheduleApply() {
    if (m_live)
        m_timer.start();
}

void PrefsWindow::reloadFromBar() {
    State state;
    if (!m_client->getState(&state)) {
        setStatus(tr("The bar is not responding"));
        return;
    }
    handleState(state.config, state.theme, state.themeName, state.rev);
}

void PrefsWindow::applyNow() {
    m_timer.stop();

    if (!m_live) {
        // The bar may have been started after this window; try once more.
        State state;
        if (m_client->ping() && m_client->getState(&state)) {
            m_live = true;
            m_rev = state.rev;
            m_themeText = state.theme;
        } else {
            setStatus(tr("Bar not running: nothing to apply"));
            return;
        }
    }

    // A stale rejection means the bar switched theme (or otherwise changed a
    // bar-owned key) while we were editing. Rebase those keys and retry once.
    for (int attempt = 0; attempt < 2; ++attempt) {
        QString error;
        quint64 newRev = 0;
        if (m_client->apply(m_doc.text(), m_themeText, m_rev, &newRev, &error)) {
            m_rev = newRev;
            m_dirty.clear();
            setStatus(tr("Applied (revision %1)").arg(newRev));
            return;
        }
        if (error != QLatin1String("stale") || attempt == 1) {
            setStatus(tr("Apply failed: %1").arg(error.isEmpty() ? tr("unknown error") : error));
            return;
        }
        State state;
        if (!m_client->getState(&state)) {
            setStatus(tr("Apply was rejected as stale and the bar did not respond"));
            return;
        }
        m_rev = state.rev;
        m_themeText = state.theme;
        patchBarOwned(state.config);
    }
}

void PrefsWindow::save() {
    const QString path = qs(config_file_path());
    const QString stamp = fileStamp();
    if (!m_loadedStamp.isEmpty() && stamp != m_loadedStamp) {
        QMessageBox box(this);
        box.setWindowTitle(tr("Config changed on disk"));
        box.setText(tr("config.toml was modified since this window loaded it."));
        box.setInformativeText(tr("Reload it and lose the edits here, or overwrite it?"));
        QPushButton *reload = box.addButton(tr("Reload"), QMessageBox::AcceptRole);
        QPushButton *overwrite = box.addButton(tr("Overwrite"), QMessageBox::DestructiveRole);
        box.addButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() == reload) {
            load();
            emit reloadRequested();
            return;
        }
        if (box.clickedButton() != overwrite)
            return;
    }

    const SaveResult result =
        save_config_text(m_originalText.toStdString(), m_doc.text().toStdString());
    if (!result.ok) {
        setStatus(tr("Save failed: %1").arg(qs(result.error)));
        return;
    }

    // The merge kept the old comments but may have changed formatting; adopt
    // what is actually on disk as the baseline for the next save.
    QFile file(path);
    if (file.open(QIODevice::ReadOnly))
        m_originalText = QString::fromUtf8(file.readAll());
    m_loadedStamp = fileStamp();
    m_dirty.clear();
    setStatus(tr("Saved to %1").arg(qs(result.path)));
}

void PrefsWindow::setStatus(const QString &text) {
    if (m_status)
        m_status->setText(text);
}

} // namespace xerotop
