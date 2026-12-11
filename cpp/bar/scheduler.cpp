#include "scheduler.h"

#include <algorithm>

#include "platform/power.h"

namespace xerotop {
namespace {
constexpr int TICK_MS = 250;
}

PanelScheduler::PanelScheduler(QObject *parent) : QObject(parent) {
    m_timer.setInterval(TICK_MS);
    m_timer.setTimerType(Qt::CoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, &PanelScheduler::onTick);
}

void PanelScheduler::start(std::vector<Panel> *panels, double batteryMultiplier, bool smoothOnAc,
                           bool smoothOnBattery) {
    m_panels = panels;
    m_multiplier = std::max(1.0, batteryMultiplier);
    m_smoothAc = smoothOnAc;
    m_smoothBattery = smoothOnBattery;
    m_wasBattery = onBattery();
    m_last.assign(panels ? panels->size() : 0, std::chrono::steady_clock::now());
    if (panels && !panels->empty())
        m_timer.start();
    else
        m_timer.stop();
}

void PanelScheduler::stop() {
    m_timer.stop();
    m_panels = nullptr;
    m_last.clear();
}

void PanelScheduler::onTick() {
    emit ticked();
    if (!m_panels || m_last.size() != m_panels->size())
        return;

    const bool onBatteryNow = onBattery();
    if (onBatteryNow != m_wasBattery) {
        m_wasBattery = onBatteryNow;
        const bool smooth = onBatteryNow ? m_smoothBattery : m_smoothAc;
        for (Panel &panel : *m_panels) {
            if (panel.setSmooth)
                panel.setSmooth(smooth);
        }
    }

    const double multiplier = onBatteryNow ? m_multiplier : 1.0;
    const auto now = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < m_panels->size(); ++i) {
        const auto elapsed = std::chrono::duration<double>(now - m_last[i]).count();
        if (elapsed >= (*m_panels)[i].interval * multiplier) {
            if ((*m_panels)[i].update)
                (*m_panels)[i].update();
            m_last[i] = now;
        }
    }
}

} // namespace xerotop
