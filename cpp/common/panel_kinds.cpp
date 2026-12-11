#include "panel_kinds.h"

namespace xerotop {

const std::array<PanelKind, 19> &panelKinds() {
    static const std::array<PanelKind, 19> kinds = {{
        {"header", "Header / clock", false, false},
        {"clock", "Clock", false, false},
        {"cpu", "CPU", true, true},
        {"cores", "Per-core bars", false, true},
        {"memory", "Memory", true, true},
        {"gpu", "GPU", true, true},
        {"disk", "Disk", true, true},
        {"net", "Network", true, true},
        {"sensors", "Sensors", true, false},
        {"weather", "Weather", false, false},
        {"mail", "Mail", false, false},
        {"uptime", "Uptime", false, false},
        {"keyboard", "Keyboard LEDs", false, false},
        {"battery", "Battery", false, false},
        {"volume", "Volume", false, false},
        {"brightness", "Brightness", false, false},
        {"top", "Top processes", false, false},
        {"tasks", "Tasks", false, false},
        {"tray", "Tray", false, false},
    }};
    return kinds;
}

const PanelKind *panelKind(std::string_view id) {
    for (const PanelKind &kind : panelKinds()) {
        if (kind.id == id)
            return &kind;
    }
    return nullptr;
}

bool hasGraph(std::string_view id) {
    const PanelKind *kind = panelKind(id);
    return kind && kind->graph;
}

bool hasLabelToggle(std::string_view id) {
    const PanelKind *kind = panelKind(id);
    return kind && kind->labelToggle;
}

std::string defaultPanelToml(std::string_view id) {
    return "type = \"" + std::string(id) + "\"";
}

PanelConfig defaultPanel(std::string_view id) {
    PanelConfig panel = defaultPanelConfig();
    panel.kind = panelKind(id) ? std::string(id) : std::string("header");
    return panel;
}

} // namespace xerotop
