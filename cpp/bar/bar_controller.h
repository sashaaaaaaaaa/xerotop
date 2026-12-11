// Owns the live bar state (typed config, resolved theme, revision) and the
// in-process apply contract that replaces the old D-Bus `Apply`/`GetState`.
//
// Prefs talks to this object directly: `apply()` validates the revision,
// classifies the lightest tier with `needs()`, mutates state atomically and
// emits `stateChanged()`. The bar listens and dispatches the tier.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <QObject>

#include "config.h"
#include "theme.h"
#include "tier.h"

namespace xerotop {

struct BarState {
    Config config;
    Theme theme;
    std::uint64_t revision = 0;

    bool operator==(const BarState &) const = default;
};

struct ApplyResult {
    bool ok = false;
    std::string error;
    std::uint64_t revision = 0;
    Needs needs;
};

class BarController : public QObject {
    Q_OBJECT

public:
    explicit BarController(Config config, Theme theme, QObject *parent = nullptr);

    const Config &config() const { return m_state.config; }
    const Theme &theme() const { return m_state.theme; }
    const BarState &state() const { return m_state; }
    std::uint64_t revision() const { return m_state.revision; }

    /// Classification of the last successful change (what the bar should apply).
    const Needs &pendingNeeds() const { return m_pendingNeeds; }

    bool ping() const { return true; }

    /// Atomic apply. A present `baseRevision` that does not match the current
    /// revision is rejected without touching state (stale prefs view).
    ApplyResult apply(Config config, Theme theme,
                      std::optional<std::uint64_t> baseRevision = std::nullopt);

    /// Bar-initiated theme switch (auto light/dark, theme picker in the bar).
    /// Bundled sensor/header tables are stamped into the config, mirroring the
    /// Rust `select_theme` helper.
    ApplyResult switchTheme(std::string_view name);

signals:
    void stateChanged();

private:
    ApplyResult commit(Config config, Theme theme, Needs needs);

    BarState m_state;
    Needs m_pendingNeeds;
};

} // namespace xerotop
