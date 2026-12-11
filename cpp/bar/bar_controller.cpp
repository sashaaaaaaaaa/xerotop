#include "bar_controller.h"

#include <utility>

namespace xerotop {

BarController::BarController(Config config, Theme theme, QObject *parent)
    : QObject(parent), m_state{std::move(config), std::move(theme), 0} {}

ApplyResult BarController::apply(Config config, Theme theme,
                                 std::optional<std::uint64_t> baseRevision) {
    if (baseRevision && *baseRevision != m_state.revision) {
        ApplyResult result;
        result.ok = false;
        result.error = "stale revision " + std::to_string(*baseRevision) + " (current " +
                       std::to_string(m_state.revision) + ")";
        result.revision = m_state.revision;
        return result;
    }

    const Needs classification = needs(m_state.config, m_state.theme, config, theme);
    return commit(std::move(config), std::move(theme), classification);
}

ApplyResult BarController::switchTheme(std::string_view name) {
    Config nextConfig = m_state.config;
    const auto [nextTheme, classification] =
        selectTheme(nextConfig, m_state.theme, name);
    return commit(std::move(nextConfig), nextTheme, classification);
}

ApplyResult BarController::commit(Config config, Theme theme, Needs needs) {
    m_state.config = std::move(config);
    m_state.theme = std::move(theme);
    ++m_state.revision;
    m_pendingNeeds = needs;

    ApplyResult result;
    result.ok = true;
    result.revision = m_state.revision;
    result.needs = needs;
    emit stateChanged();
    return result;
}

} // namespace xerotop
