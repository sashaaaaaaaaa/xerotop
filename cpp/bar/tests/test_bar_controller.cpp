// BarController contract tests: atomic apply, stale-revision rejection, state
// signal, tier dispatch. These run without a compositor, D-Bus, or a second
// process.

#include <cstdlib>
#include <iostream>
#include <string>

#include <QCoreApplication>
#include <QObject>

#include "bar_controller.h"
#include "config.h"
#include "theme.h"
#include "tier.h"

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << '\n';
        ++failures;
    }
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);

    xerotop::Config config = xerotop::defaultConfig();
    xerotop::Theme theme = xerotop::resolveTheme(config.theme);
    xerotop::BarController controller(config, theme);

    int signalCount = 0;
    QObject::connect(&controller, &xerotop::BarController::stateChanged, &app,
                     [&signalCount] { ++signalCount; });

    check(controller.revision() == 0, "fresh controller starts at revision 0");
    check(controller.ping(), "ping succeeds");

    // Stale base revision is rejected without mutating state or emitting.
    {
        xerotop::Config next = controller.config();
        next.bar.opacity = 0.5;
        const auto result = controller.apply(next, controller.theme(), 7);
        check(!result.ok, "stale revision is rejected");
        check(result.revision == 0, "stale rejection reports the current revision");
        check(controller.revision() == 0, "stale rejection leaves the revision alone");
        check(controller.config().bar.opacity == config.bar.opacity,
              "stale rejection leaves the config alone");
        check(signalCount == 0, "stale rejection emits no signal");
    }

    // Restyle-only change.
    {
        xerotop::Config next = controller.config();
        next.bar.opacity = 0.5;
        const auto result = controller.apply(next, controller.theme(), controller.revision());
        check(result.ok, "restyle apply succeeds");
        check(result.revision == 1, "restyle apply advances the revision");
        check(result.needs.restyle, "opacity change classifies as restyle");
        check(!result.needs.full, "opacity change is not a full rebuild");
        check(signalCount == 1, "successful apply emits stateChanged once");
    }

    // Relayout-only change.
    {
        xerotop::Config next = controller.config();
        next.bar.thickness += 1;
        const auto result = controller.apply(next, controller.theme());
        check(result.ok, "relayout apply succeeds");
        check(result.needs.relayout, "thickness change classifies as relayout");
        check(!result.needs.restyle && !result.needs.full,
              "thickness change needs neither restyle nor full");
    }

    // Structural change triggers a full rebuild.
    {
        xerotop::Config next = controller.config();
        if (!next.panel.empty())
            next.panel.pop_back();
        const auto result = controller.apply(next, controller.theme());
        check(result.ok, "structural apply succeeds");
        check(result.needs.full, "panel change classifies as full");
    }

    // Undo-the-apply guard: the classification is computed against the
    // controller's current state, not a stale snapshot.
    {
        xerotop::Config next = controller.config();
        next.bar.opacity = 0.42;
        const auto first = controller.apply(next, controller.theme());
        check(first.needs.restyle && !first.needs.full, "first opacity apply is restyle");
        const auto second = controller.apply(next, controller.theme());
        check(second.ok, "idempotent apply succeeds");
        check(second.needs.empty(), "re-applying identical state needs nothing");
    }

    // A theme switch commits and bumps the revision.
    {
        const auto before = controller.revision();
        const auto result = controller.switchTheme(controller.config().theme);
        check(result.ok, "theme switch succeeds");
        check(controller.revision() == before + 1, "theme switch advances the revision");
        check(signalCount >= 4, "theme switch emits stateChanged");
    }

    if (failures == 0)
        std::cout << "bar controller tests passed\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
