// Taskbar backend: a dedicated Wayland client connection speaking
// wlr-foreign-toplevel-management, mirroring src/taskbar.rs. The protocol loop
// runs on its own thread and streams sorted snapshots to the UI thread; clicks
// are posted back as activate / toggle-minimize requests.

#pragma once

#include <cstdint>
#include <memory>

#include <QObject>
#include <QString>
#include <QVector>

namespace xerotop {

struct Toplevel {
    quint64 id = 0;
    QString title;
    QString appId;
    bool activated = false;
    bool minimized = false;
};

class TaskbarHost : public QObject {
    Q_OBJECT

public:
    explicit TaskbarHost(QObject *parent = nullptr);
    ~TaskbarHost() override;

    const QVector<Toplevel> &toplevels() const { return m_latest; }

    void activate(quint64 id);
    void toggleMinimize(quint64 id);

signals:
    void toplevelsChanged(const QVector<xerotop::Toplevel> &toplevels);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;

    void run();
    void publish(const QVector<Toplevel> &toplevels);
    void post(quint64 id, bool minimize);

    QVector<Toplevel> m_latest;
};

} // namespace xerotop

Q_DECLARE_METATYPE(xerotop::Toplevel)
