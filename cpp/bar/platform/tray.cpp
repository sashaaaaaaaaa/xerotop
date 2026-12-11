#include "tray.h"

#include <algorithm>
#include <utility>

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDebug>
#include <QMetaType>
#include <QVariantMap>

namespace xerotop {
namespace {

constexpr int itemTimeoutMs = 2000;

QStringList peeledStringList(const QVariant &variant) {
    QVariant value = variant;
    while (value.userType() == qMetaTypeId<QDBusVariant>())
        value = value.value<QDBusVariant>().variant();
    return value.toStringList();
}

QVariantMap peeledMap(const QVariant &variant) {
    if (variant.userType() == qMetaTypeId<QDBusArgument>())
        return qdbus_cast<QVariantMap>(variant.value<QDBusArgument>());
    return variant.toMap();
}

QImage bestPixmap(const QVariant &variant) {
    if (variant.userType() != qMetaTypeId<QDBusArgument>())
        return {};
    const QDBusArgument argument = variant.value<QDBusArgument>();
    QImage best;
    argument.beginArray();
    while (!argument.atEnd()) {
        argument.beginStructure();
        int width = 0;
        int height = 0;
        QByteArray data;
        argument >> width >> height >> data;
        argument.endStructure();
        if (width <= 0 || height <= 0 || data.size() < width * height * 4)
            continue;
        if (!best.isNull() && width * height <= best.width() * best.height())
            continue;

        QImage image(width, height, QImage::Format_ARGB32);
        const auto *source = reinterpret_cast<const uchar *>(data.constData());
        for (int y = 0; y < height; ++y) {
            auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < width; ++x) {
                // SNI pixmaps are ARGB32 in network byte order.
                line[x] = qRgba(source[1], source[2], source[3], source[0]);
                source += 4;
            }
        }
        best = image;
    }
    argument.endArray();
    return best;
}

struct RawMenuEntry {
    int id = 0;
    QVariantMap properties;
    QVector<RawMenuEntry> children;
};

bool readLayout(const QDBusArgument &argument, RawMenuEntry &entry) {
    argument.beginStructure();
    argument >> entry.id >> entry.properties;
    argument.beginArray();
    while (!argument.atEnd()) {
        QDBusVariant wrapped;
        argument >> wrapped;
        const QVariant value = wrapped.variant();
        if (value.userType() == qMetaTypeId<QDBusArgument>()) {
            RawMenuEntry child;
            if (readLayout(value.value<QDBusArgument>(), child))
                entry.children.push_back(std::move(child));
        }
    }
    argument.endArray();
    argument.endStructure();
    return true;
}

TrayMenuEntry convertEntry(const RawMenuEntry &raw) {
    TrayMenuEntry entry;
    entry.id = raw.id;
    entry.label = raw.properties.value(QStringLiteral("label")).toString();
    entry.enabled = raw.properties.value(QStringLiteral("enabled"), true).toBool();
    entry.visible = raw.properties.value(QStringLiteral("visible"), true).toBool();
    entry.separator = raw.properties.value(QStringLiteral("type")).toString() ==
                      QLatin1String("separator");
    if (!entry.visible)
        return entry;
    for (const RawMenuEntry &child : raw.children) {
        TrayMenuEntry converted = convertEntry(child);
        if (converted.visible)
            entry.children.push_back(std::move(converted));
    }
    return entry;
}

std::optional<std::pair<QString, QString>> parseAddress(const QString &entry) {
    if (entry.isEmpty() || entry.startsWith(QLatin1Char('/')))
        return std::nullopt;
    const int slash = entry.indexOf(QLatin1Char('/'));
    if (slash < 0)
        return std::make_pair(entry, QStringLiteral("/StatusNotifierItem"));
    return std::make_pair(entry.left(slash), entry.mid(slash));
}

} // namespace

/// Watches one StatusNotifierItem and its DBusMenu, poking the host to refetch
/// on any change. Owned by TrayHost and deleted with the item.
class TrayItemWatcher : public QObject {
    Q_OBJECT

public:
    TrayItemWatcher(TrayHost *host, QString id, QString service, QString path,
                    QObject *parent = nullptr)
        : QObject(parent), m_host(host), m_id(std::move(id)), m_service(std::move(service)),
          m_path(std::move(path)) {
        auto bus = QDBusConnection::sessionBus();
        bus.connect(m_service, m_path, QStringLiteral("org.kde.StatusNotifierItem"),
                    QStringLiteral("NewTitle"), this, SLOT(itemChanged()));
        bus.connect(m_service, m_path, QStringLiteral("org.kde.StatusNotifierItem"),
                    QStringLiteral("NewIcon"), this, SLOT(itemChanged()));
        bus.connect(m_service, m_path, QStringLiteral("org.kde.StatusNotifierItem"),
                    QStringLiteral("NewMenu"), this, SLOT(itemChanged()));
        bus.connect(m_service, m_path, QStringLiteral("org.freedesktop.DBus.Properties"),
                    QStringLiteral("PropertiesChanged"), this,
                    SLOT(propertiesChanged(QString, QVariantMap, QStringList)));
    }

    void watchMenu(const QString &menuPath) {
        if (m_menuPath == menuPath)
            return;
        auto bus = QDBusConnection::sessionBus();
        if (!m_menuPath.isEmpty())
            bus.disconnect(m_service, m_menuPath, QStringLiteral("com.canonical.dbusmenu"),
                           QStringLiteral("LayoutUpdated"), this, SLOT(layoutUpdated(uint, int)));
        m_menuPath = menuPath;
        if (!m_menuPath.isEmpty())
            bus.connect(m_service, m_menuPath, QStringLiteral("com.canonical.dbusmenu"),
                        QStringLiteral("LayoutUpdated"), this, SLOT(layoutUpdated(uint, int)));
    }

public slots:
    void itemChanged() { m_host->fetchItem(m_id); }

    void propertiesChanged(const QString &interface, const QVariantMap &changed,
                           const QStringList &) {
        if (interface != QLatin1String("org.kde.StatusNotifierItem"))
            return;
        if (changed.contains(QStringLiteral("Title")) ||
            changed.contains(QStringLiteral("IconName")) ||
            changed.contains(QStringLiteral("IconPixmap")) ||
            changed.contains(QStringLiteral("IconThemePath")) ||
            changed.contains(QStringLiteral("Menu")))
            m_host->fetchItem(m_id);
    }

    void layoutUpdated(uint, int) { m_host->fetchMenu(m_id, 0); }

private:
    TrayHost *m_host;
    QString m_id;
    QString m_service;
    QString m_path;
    QString m_menuPath;
};

TrayHost::TrayHost(QObject *parent) : QObject(parent) {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qWarning() << "xerotop-qt: tray: no session bus";
        return;
    }

    const QString service = QStringLiteral("org.kde.StatusNotifierWatcher");
    const QString path = QStringLiteral("/StatusNotifierWatcher");
    bus.registerObject(path, this, QDBusConnection::ExportAllSlots |
                                      QDBusConnection::ExportAllProperties |
                                      QDBusConnection::ExportAllSignals);
    m_ownWatcher = bus.registerService(service);

    if (m_ownWatcher) {
        m_hostRegistered = true;
        m_hostName = QStringLiteral("org.freedesktop.StatusNotifierHost-%1")
                         .arg(QCoreApplication::applicationPid());
        bus.registerService(m_hostName);
        connect(this, &TrayHost::StatusNotifierItemRegistered, this, &TrayHost::onItemRegistered);
        connect(this, &TrayHost::StatusNotifierItemUnregistered, this,
                &TrayHost::onItemUnregistered);
        emit StatusNotifierHostRegistered();
    } else {
        observeExistingWatcher();
    }

    bus.connect(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
                QStringLiteral("org.freedesktop.DBus"), QStringLiteral("NameOwnerChanged"), this,
                SLOT(onNameOwnerChanged(QString, QString, QString)));
}

TrayHost::~TrayHost() {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    if (!m_hostName.isEmpty())
        bus.unregisterService(m_hostName);
    if (m_ownWatcher) {
        bus.unregisterService(QStringLiteral("org.kde.StatusNotifierWatcher"));
        bus.unregisterObject(QStringLiteral("/StatusNotifierWatcher"));
    }
}

void TrayHost::observeExistingWatcher() {
    auto bus = QDBusConnection::sessionBus();
    const QString service = QStringLiteral("org.kde.StatusNotifierWatcher");
    const QString path = QStringLiteral("/StatusNotifierWatcher");
    bus.connect(service, path, QStringLiteral("org.kde.StatusNotifierWatcher"),
                QStringLiteral("StatusNotifierItemRegistered"), this,
                SLOT(onItemRegistered(QString)));
    bus.connect(service, path, QStringLiteral("org.kde.StatusNotifierWatcher"),
                QStringLiteral("StatusNotifierItemUnregistered"), this,
                SLOT(onItemUnregistered(QString)));

    // Announce ourselves before asking for the current items so nothing that
    // registers in between is missed.
    m_hostName = QStringLiteral("org.freedesktop.StatusNotifierHost-%1")
                     .arg(QCoreApplication::applicationPid());
    bus.registerService(m_hostName);
    QDBusMessage reg = QDBusMessage::createMethodCall(
        service, path, QStringLiteral("org.kde.StatusNotifierWatcher"),
        QStringLiteral("RegisterStatusNotifierHost"));
    reg << m_hostName;
    bus.send(reg);
    m_hostRegistered = true;

    // The read must not block the UI thread: an unresponsive watcher would
    // otherwise stall panel construction.
    QDBusMessage get = QDBusMessage::createMethodCall(service, path,
                                                      QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("Get"));
    get << QStringLiteral("org.kde.StatusNotifierWatcher")
        << QStringLiteral("RegisteredStatusNotifierItems");
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(get, itemTimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *pending) {
                pending->deleteLater();
                if (pending->isError())
                    return;
                for (const QString &entry : peeledStringList(pending->reply().arguments().value(0)))
                    addItem(entry);
            });
}

void TrayHost::RegisterStatusNotifierItem(const QString &service) {
    QString entry = service;
    if (service.startsWith(QLatin1Char('/'))) {
        const QString sender = calledFromDBus() ? message().service() : QString();
        if (sender.isEmpty())
            return;
        entry = sender + service;
    }
    addItem(entry);
}

void TrayHost::RegisterStatusNotifierHost(const QString &) {
    m_hostRegistered = true;
    emit StatusNotifierHostRegistered();
}

void TrayHost::UnregisterStatusNotifierItem(const QString &service) {
    QString entry = service;
    if (service.startsWith(QLatin1Char('/'))) {
        const QString sender = calledFromDBus() ? message().service() : QString();
        if (sender.isEmpty())
            return;
        entry = sender + service;
    }
    removeItem(entry);
}

void TrayHost::onItemRegistered(const QString &entry) { addItem(entry); }

void TrayHost::onItemUnregistered(const QString &entry) { removeItem(entry); }

void TrayHost::addItem(const QString &entry) {
    const auto address = parseAddress(entry);
    if (!address)
        return;
    const QString &service = address->first;
    const QString &path = address->second;
    const QString key = service + path;
    if (m_items.contains(key))
        return;

    TrayItem item;
    item.id = key;
    item.service = service;
    item.path = path;
    m_items.insert(key, item);
    m_watchers.insert(key, new TrayItemWatcher(this, key, service, path, this));
    fetchItem(key);

    if (m_ownWatcher)
        emit StatusNotifierItemRegistered(key);
}

void TrayHost::removeItem(const QString &entry) {
    const QString key = [&entry] {
        const auto address = parseAddress(entry);
        return address ? address->first + address->second : entry;
    }();
    if (!m_items.contains(key))
        return;
    m_items.remove(key);
    if (TrayItemWatcher *watcher = m_watchers.take(key))
        watcher->deleteLater();
    rebuildSnapshot();
    if (m_ownWatcher)
        emit StatusNotifierItemUnregistered(key);
}

void TrayHost::onNameOwnerChanged(const QString &name, const QString &, const QString &newOwner) {
    if (!newOwner.isEmpty())
        return;
    const QStringList ids = m_items.keys();
    for (const QString &id : ids) {
        if (m_items.value(id).service == name)
            removeItem(id);
    }
}

QStringList TrayHost::registeredStatusNotifierItems() const {
    QStringList entries = m_items.keys();
    entries.sort();
    return entries;
}

std::optional<TrayItem> TrayHost::item(const QString &id) const {
    const auto it = m_items.constFind(id);
    if (it == m_items.constEnd())
        return std::nullopt;
    return *it;
}

void TrayHost::fetchItem(const QString &id) {
    const auto it = m_items.constFind(id);
    if (it == m_items.constEnd())
        return;
    const QString service = it->service;
    const QString path = it->path;

    QDBusMessage get = QDBusMessage::createMethodCall(
        service, path, QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("GetAll"));
    get << QStringLiteral("org.kde.StatusNotifierItem");
    auto *watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(get, itemTimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, id](QDBusPendingCallWatcher *call) {
                call->deleteLater();
                if (call->isError() || !m_items.contains(id))
                    return;
                applyItemProperties(id, peeledMap(call->reply().arguments().value(0)));
            });
}

void TrayHost::applyItemProperties(const QString &id, const QVariantMap &properties) {
    auto it = m_items.find(id);
    if (it == m_items.end())
        return;

    it->title = properties.value(QStringLiteral("Title")).toString();
    it->iconName = properties.value(QStringLiteral("IconName")).toString();
    it->iconThemePath = properties.value(QStringLiteral("IconThemePath")).toString();
    it->itemIsMenu = properties.value(QStringLiteral("ItemIsMenu")).toBool();
    it->pixmap = bestPixmap(properties.value(QStringLiteral("IconPixmap")));

    const QVariant menu = properties.value(QStringLiteral("Menu"));
    QString menuPath;
    if (menu.userType() == qMetaTypeId<QDBusObjectPath>())
        menuPath = menu.value<QDBusObjectPath>().path();
    else
        menuPath = menu.toString();
    if (menuPath == QLatin1String("/"))
        menuPath.clear();
    if (menuPath != it->menuPath) {
        it->menuPath = menuPath;
        it->menu.clear();
        if (TrayItemWatcher *watcher = m_watchers.value(id))
            watcher->watchMenu(menuPath);
    }
    if (!menuPath.isEmpty())
        fetchMenu(id, 0);

    rebuildSnapshot();
}

void TrayHost::fetchMenu(const QString &id, int parentId,
                         std::function<void(const QVector<TrayMenuEntry> &)> done) {
    const auto it = m_items.constFind(id);
    if (it == m_items.constEnd() || it->menuPath.isEmpty()) {
        if (done)
            done({});
        return;
    }
    const QString service = it->service;
    const QString menuPath = it->menuPath;

    QDBusMessage call = QDBusMessage::createMethodCall(
        service, menuPath, QStringLiteral("com.canonical.dbusmenu"), QStringLiteral("GetLayout"));
    call << parentId << -1 << QStringList{};
    auto *watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(call, itemTimeoutMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, id, parentId, done](QDBusPendingCallWatcher *pending) {
                pending->deleteLater();
                QVector<TrayMenuEntry> entries;
                if (!pending->isError()) {
                    const QVariant layout = pending->reply().arguments().value(1);
                    if (layout.userType() == qMetaTypeId<QDBusArgument>()) {
                        RawMenuEntry raw;
                        if (readLayout(layout.value<QDBusArgument>(), raw))
                            entries = convertEntry(raw).children;
                    }
                }
                if (parentId == 0 && m_items.contains(id)) {
                    m_items[id].menu = entries;
                    rebuildSnapshot();
                }
                if (done)
                    done(entries);
            });
}

void TrayHost::activate(const TrayItem &item, int x, int y) {
    QDBusMessage call = QDBusMessage::createMethodCall(
        item.service, item.path, QStringLiteral("org.kde.StatusNotifierItem"),
        QStringLiteral("Activate"));
    call << x << y;
    QDBusConnection::sessionBus().send(call);
}

void TrayHost::sendMenuClick(const TrayItem &item, int id) {
    if (item.menuPath.isEmpty())
        return;
    QDBusMessage call = QDBusMessage::createMethodCall(
        item.service, item.menuPath, QStringLiteral("com.canonical.dbusmenu"),
        QStringLiteral("Event"));
    call << id << QStringLiteral("clicked")
         << QVariant::fromValue(QDBusVariant(QVariant(0))) << quint32(0);
    QDBusConnection::sessionBus().send(call);
}

void TrayHost::sendAboutToShow(const TrayItem &item, int id) {
    if (item.menuPath.isEmpty())
        return;
    QDBusMessage call = QDBusMessage::createMethodCall(
        item.service, item.menuPath, QStringLiteral("com.canonical.dbusmenu"),
        QStringLiteral("AboutToShow"));
    call << id;
    QDBusConnection::sessionBus().asyncCall(call, itemTimeoutMs);
}

void TrayHost::requestMenu(const TrayItem &item, int parentId,
                           std::function<void(const QVector<TrayMenuEntry> &)> done) {
    fetchMenu(item.id, parentId, std::move(done));
}

void TrayHost::rebuildSnapshot() {
    QVector<TrayItem> list;
    list.reserve(m_items.size());
    for (const TrayItem &item : m_items)
        list.push_back(item);
    std::sort(list.begin(), list.end(),
              [](const TrayItem &a, const TrayItem &b) { return a.id < b.id; });
    m_itemList = std::move(list);
    emit itemsChanged();
}

} // namespace xerotop

#include "tray.moc"
