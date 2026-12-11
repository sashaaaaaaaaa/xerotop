#include "taskbar.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <deque>
#include <iostream>
#include <mutex>
#include <thread>
#include <utility>

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <QHash>
#include <QMetaObject>
#include <QMetaType>

#include <wayland-client-core.h>
#include <wayland-client-protocol.h>

#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"

namespace xerotop {
namespace {

struct Action {
    enum class Kind { Activate, ToggleMinimize } kind;
    quint64 id = 0;
};

struct HandleState {
    struct State *state = nullptr;
    quint64 id = 0;
};

struct State {
    wl_display *display = nullptr;
    wl_registry *registry = nullptr;
    zwlr_foreign_toplevel_manager_v1 *manager = nullptr;
    wl_seat *seat = nullptr;
    quint64 nextId = 0;
    bool dirty = false;
    QHash<quint64, zwlr_foreign_toplevel_handle_v1 *> handles;
    QHash<quint64, Toplevel> toplevels;
};

void handleTitle(void *data, zwlr_foreign_toplevel_handle_v1 *, const char *title) {
    auto *handle = static_cast<HandleState *>(data);
    auto it = handle->state->toplevels.find(handle->id);
    if (it != handle->state->toplevels.end())
        it->title = QString::fromUtf8(title ? title : "");
}

void handleAppId(void *data, zwlr_foreign_toplevel_handle_v1 *, const char *appId) {
    auto *handle = static_cast<HandleState *>(data);
    auto it = handle->state->toplevels.find(handle->id);
    if (it != handle->state->toplevels.end())
        it->appId = QString::fromUtf8(appId ? appId : "");
}

void handleOutputEnter(void *, zwlr_foreign_toplevel_handle_v1 *, wl_output *) {}

void handleOutputLeave(void *, zwlr_foreign_toplevel_handle_v1 *, wl_output *) {}

void handleState(void *data, zwlr_foreign_toplevel_handle_v1 *, wl_array *state) {
    auto *handle = static_cast<HandleState *>(data);
    auto it = handle->state->toplevels.find(handle->id);
    if (it == handle->state->toplevels.end())
        return;

    bool maximized = false;
    bool minimized = false;
    bool activated = false;
    const auto *values = static_cast<const quint32 *>(state->data);
    const std::size_t count = state->size / sizeof(quint32);
    for (std::size_t i = 0; i < count; ++i) {
        switch (values[i]) {
        case 0: maximized = true; break;
        case 1: minimized = true; break;
        case 2: activated = true; break;
        default: break;
        }
    }
    (void)maximized;
    it->activated = activated;
    it->minimized = minimized;
}

void handleDone(void *data, zwlr_foreign_toplevel_handle_v1 *) {
    auto *handle = static_cast<HandleState *>(data);
    handle->state->dirty = true;
}

void handleClosed(void *data, zwlr_foreign_toplevel_handle_v1 *toplevel) {
    auto *handle = static_cast<HandleState *>(data);
    State *state = handle->state;
    state->toplevels.remove(handle->id);
    state->handles.remove(handle->id);
    zwlr_foreign_toplevel_handle_v1_destroy(toplevel);
    delete handle;
    state->dirty = true;
}

void handleParent(void *, zwlr_foreign_toplevel_handle_v1 *, zwlr_foreign_toplevel_handle_v1 *) {}

const zwlr_foreign_toplevel_handle_v1_listener handleListener = {
    .title = handleTitle,
    .app_id = handleAppId,
    .output_enter = handleOutputEnter,
    .output_leave = handleOutputLeave,
    .state = handleState,
    .done = handleDone,
    .closed = handleClosed,
    .parent = handleParent,
};

void managerToplevel(void *data, zwlr_foreign_toplevel_manager_v1 *,
                     zwlr_foreign_toplevel_handle_v1 *toplevel) {
    auto *state = static_cast<State *>(data);
    const quint64 id = state->nextId++;
    auto *handle = new HandleState{state, id};
    zwlr_foreign_toplevel_handle_v1_set_user_data(toplevel, handle);
    zwlr_foreign_toplevel_handle_v1_add_listener(toplevel, &handleListener, handle);

    Toplevel entry;
    entry.id = id;
    state->handles.insert(id, toplevel);
    state->toplevels.insert(id, entry);
    state->dirty = true;
}

void managerFinished(void *data, zwlr_foreign_toplevel_manager_v1 *) {
    auto *state = static_cast<State *>(data);
    state->manager = nullptr;
    state->dirty = true;
}

const zwlr_foreign_toplevel_manager_v1_listener managerListener = {
    .toplevel = managerToplevel,
    .finished = managerFinished,
};

void seatCapabilities(void *, wl_seat *, quint32) {}
void seatName(void *, wl_seat *, const char *) {}

const wl_seat_listener seatListener = {
    .capabilities = seatCapabilities,
    .name = seatName,
};

void registryGlobal(void *data, wl_registry *registry, quint32 name, const char *interface,
                    quint32 version) {
    auto *state = static_cast<State *>(data);
    if (std::strcmp(interface, zwlr_foreign_toplevel_manager_v1_interface.name) == 0 &&
        !state->manager) {
        const quint32 bindVersion = std::min<quint32>(version, 3);
        state->manager = static_cast<zwlr_foreign_toplevel_manager_v1 *>(wl_registry_bind(
            registry, name, &zwlr_foreign_toplevel_manager_v1_interface, bindVersion));
        zwlr_foreign_toplevel_manager_v1_add_listener(state->manager, &managerListener, state);
    } else if (std::strcmp(interface, wl_seat_interface.name) == 0 && !state->seat) {
        const quint32 bindVersion = std::min<quint32>(version, 8);
        state->seat = static_cast<wl_seat *>(
            wl_registry_bind(registry, name, &wl_seat_interface, bindVersion));
        wl_seat_add_listener(state->seat, &seatListener, state);
    }
}

void registryGlobalRemove(void *, wl_registry *, quint32) {}

const wl_registry_listener registryListener = {
    .global = registryGlobal,
    .global_remove = registryGlobalRemove,
};

QVector<Toplevel> snapshot(const State &state) {
    QVector<Toplevel> list;
    list.reserve(state.toplevels.size());
    for (const Toplevel &toplevel : state.toplevels)
        list.push_back(toplevel);
    std::sort(list.begin(), list.end(), [](const Toplevel &a, const Toplevel &b) {
        return a.title.toLower() < b.title.toLower();
    });
    return list;
}

} // namespace

struct TaskbarHost::Impl {
    std::thread thread;
    std::atomic<bool> stop{false};
    int wake[2] = {-1, -1};
    std::mutex mutex;
    std::deque<Action> actions;
};

TaskbarHost::TaskbarHost(QObject *parent) : QObject(parent), m_impl(std::make_unique<Impl>()) {
    qRegisterMetaType<QVector<Toplevel>>("QVector<xerotop::Toplevel>");
    if (::pipe2(m_impl->wake, O_NONBLOCK | O_CLOEXEC) != 0) {
        m_impl->wake[0] = -1;
        m_impl->wake[1] = -1;
    }
    m_impl->thread = std::thread([this] { run(); });
}

TaskbarHost::~TaskbarHost() {
    m_impl->stop = true;
    if (m_impl->wake[1] >= 0) {
        const char byte = 1;
        (void)!::write(m_impl->wake[1], &byte, 1);
    }
    if (m_impl->thread.joinable())
        m_impl->thread.join();
    if (m_impl->wake[0] >= 0)
        ::close(m_impl->wake[0]);
    if (m_impl->wake[1] >= 0)
        ::close(m_impl->wake[1]);
}

void TaskbarHost::activate(quint64 id) { post(id, false); }

void TaskbarHost::toggleMinimize(quint64 id) { post(id, true); }

void TaskbarHost::post(quint64 id, bool minimize) {
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        m_impl->actions.push_back({minimize ? Action::Kind::ToggleMinimize : Action::Kind::Activate,
                                   id});
    }
    if (m_impl->wake[1] >= 0) {
        const char byte = 1;
        (void)!::write(m_impl->wake[1], &byte, 1);
    }
}

void TaskbarHost::publish(const QVector<Toplevel> &toplevels) {
    QMetaObject::invokeMethod(
        this,
        [this, toplevels] {
            m_latest = toplevels;
            emit toplevelsChanged(toplevels);
        },
        Qt::QueuedConnection);
}

void TaskbarHost::run() {
    State state;
    state.display = wl_display_connect(nullptr);
    if (!state.display) {
        std::cerr << "xerotop-qt: taskbar: no Wayland display\n";
        return;
    }

    state.registry = wl_display_get_registry(state.display);
    wl_registry_add_listener(state.registry, &registryListener, &state);
    wl_display_roundtrip(state.display);
    wl_display_roundtrip(state.display);

    if (!state.manager)
        std::cerr << "xerotop-qt: taskbar: wlr-foreign-toplevel-management is unavailable\n";

    if (state.dirty) {
        state.dirty = false;
        publish(snapshot(state));
    }

    const auto drainWake = [this] {
        char buffer[64];
        while (::read(m_impl->wake[0], buffer, sizeof buffer) > 0) {
        }
    };

    while (!m_impl->stop) {
        while (wl_display_prepare_read(state.display) != 0) {
            if (wl_display_dispatch_pending(state.display) < 0)
                goto done;
        }
        wl_display_flush(state.display);

        pollfd fds[2] = {{wl_display_get_fd(state.display), POLLIN, 0},
                         {m_impl->wake[0], POLLIN, 0}};
        const nfds_t count = m_impl->wake[0] >= 0 ? 2 : 1;
        const int timeout = count == 2 ? -1 : 200;
        if (::poll(fds, count, timeout) < 0) {
            wl_display_cancel_read(state.display);
            if (errno == EINTR)
                continue;
            break;
        }

        if (fds[0].revents & POLLIN) {
            if (wl_display_read_events(state.display) < 0)
                break;
        } else {
            wl_display_cancel_read(state.display);
        }
        if (wl_display_dispatch_pending(state.display) < 0)
            break;

        if (count == 2 && (fds[1].revents & POLLIN))
            drainWake();

        std::deque<Action> actions;
        {
            std::lock_guard<std::mutex> lock(m_impl->mutex);
            actions.swap(m_impl->actions);
        }
        for (const Action &action : actions) {
            const auto handleIt = state.handles.find(action.id);
            if (handleIt == state.handles.end())
                continue;
            zwlr_foreign_toplevel_handle_v1 *handle = *handleIt;
            if (action.kind == Action::Kind::Activate) {
                if (state.seat)
                    zwlr_foreign_toplevel_handle_v1_activate(handle, state.seat);
                continue;
            }
            const auto it = state.toplevels.find(action.id);
            if (it == state.toplevels.end())
                continue;
            if (it->minimized)
                zwlr_foreign_toplevel_handle_v1_unset_minimized(handle);
            else
                zwlr_foreign_toplevel_handle_v1_set_minimized(handle);
        }

        if (state.dirty) {
            state.dirty = false;
            publish(snapshot(state));
        }
        wl_display_flush(state.display);
    }

done:
    for (zwlr_foreign_toplevel_handle_v1 *handle : std::as_const(state.handles)) {
        auto *data = static_cast<HandleState *>(
            zwlr_foreign_toplevel_handle_v1_get_user_data(handle));
        zwlr_foreign_toplevel_handle_v1_destroy(handle);
        delete data;
    }
    state.handles.clear();
    if (state.manager) {
        zwlr_foreign_toplevel_manager_v1_destroy(state.manager);
        state.manager = nullptr;
    }
    if (state.seat)
        wl_seat_destroy(state.seat);
    if (state.registry)
        wl_registry_destroy(state.registry);
    wl_display_flush(state.display);
    wl_display_disconnect(state.display);
}

} // namespace xerotop
