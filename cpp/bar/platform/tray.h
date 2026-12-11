// System tray host: a StatusNotifierWatcher (or a viewer of an existing one)
// plus item/menu tracking over QtDBus. Mirrors src/tray.rs: item snapshots go
// out as a signal, and clicks come back as activate / menu-event calls.

#pragma once

#include <functional>
#include <optional>

#include <QDBusContext>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace xerotop {

struct TrayMenuEntry {
    int id = 0;
    QString label;
    bool enabled = true;
    bool visible = true;
    bool separator = false;
    QVector<TrayMenuEntry> children;

    bool operator==(const TrayMenuEntry &) const = default;
};

struct TrayItem {
    QString id; // "<service><object-path>"
    QString service;
    QString path;
    QString title;
    QString iconName;
    QString iconThemePath;
    QImage pixmap;
    QString menuPath;
    bool itemIsMenu = false;
    QVector<TrayMenuEntry> menu;
};

class TrayHost : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems READ registeredStatusNotifierItems)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered READ isStatusNotifierHostRegistered)
    Q_PROPERTY(int ProtocolVersion READ protocolVersion)

public:
    explicit TrayHost(QObject *parent = nullptr);
    ~TrayHost() override;

    QVector<TrayItem> items() const { return m_itemList; }
    std::optional<TrayItem> item(const QString &id) const;

    void activate(const TrayItem &item, int x = 0, int y = 0);
    void sendMenuClick(const TrayItem &item, int id);
    void sendAboutToShow(const TrayItem &item, int id);
    void requestMenu(const TrayItem &item, int parentId,
                     std::function<void(const QVector<TrayMenuEntry> &)> done = {});

    QStringList registeredStatusNotifierItems() const;
    bool isStatusNotifierHostRegistered() const { return m_hostRegistered; }
    int protocolVersion() const { return 0; }

public slots:
    // StatusNotifierWatcher interface (used when this process owns the name).
    void RegisterStatusNotifierItem(const QString &service);
    void RegisterStatusNotifierHost(const QString &service);
    void UnregisterStatusNotifierItem(const QString &service);

signals:
    void itemsChanged();
    void StatusNotifierItemRegistered(const QString &item);
    void StatusNotifierItemUnregistered(const QString &item);
    void StatusNotifierHostRegistered();

private:
    friend class TrayItemWatcher;

    void addItem(const QString &entry);
    void removeItem(const QString &entry);
    void fetchItem(const QString &id);
    void fetchMenu(const QString &id, int parentId,
                   std::function<void(const QVector<TrayMenuEntry> &)> done = {});
    void applyItemProperties(const QString &id, const QVariantMap &properties);
    void rebuildSnapshot();
    void observeExistingWatcher();

private slots:
    void onItemRegistered(const QString &entry);
    void onItemUnregistered(const QString &entry);
    void onNameOwnerChanged(const QString &name, const QString &oldOwner,
                            const QString &newOwner);

private:
    bool m_ownWatcher = false;
    bool m_hostRegistered = false;
    QString m_hostName;
    QHash<QString, TrayItem> m_items;
    QHash<QString, class TrayItemWatcher *> m_watchers;
    QVector<TrayItem> m_itemList;
};

} // namespace xerotop
