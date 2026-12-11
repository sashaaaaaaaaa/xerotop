// The single central scheduler: a 250 ms base tick updates each panel when its
// (possibly fractional) interval has elapsed, stretched by the battery
// multiplier on battery. One QTimer for the whole bar; no per-panel timers.

#pragma once

#include <chrono>
#include <vector>

#include <QObject>
#include <QTimer>

#include "panels/panel.h"

namespace xerotop {

class PanelScheduler : public QObject {
    Q_OBJECT

public:
    explicit PanelScheduler(QObject *parent = nullptr);

    /// Begin scheduling the given panels. The vector must outlive `stop()`.
    void start(std::vector<Panel> *panels, double batteryMultiplier, bool smoothOnAc,
               bool smoothOnBattery);
    void stop();

signals:
    /// Emitted at the start of every base tick (used for cheap relayout).
    void ticked();

private:
    void onTick();

    QTimer m_timer;
    std::vector<Panel> *m_panels = nullptr;
    std::vector<std::chrono::steady_clock::time_point> m_last;
    double m_multiplier = 2.0;
    bool m_smoothAc = true;
    bool m_smoothBattery = false;
    bool m_wasBattery = false;
};

} // namespace xerotop
