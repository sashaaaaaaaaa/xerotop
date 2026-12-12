// Exercises the in-process prefs window against a real BarController: live
// applies, theme edits and the comment-preserving save path.

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include <QApplication>

#include "bar_controller.h"
#include "bridge.h"
#include "config.h"
#include "prefs_window.h"
#include "theme.h"

namespace {

using namespace xerotop;

int g_failures = 0;

#define CHECK(condition)                                                                          \
    do {                                                                                         \
        if (!(condition)) {                                                                      \
            std::cerr << __FILE__ << ':' << __LINE__ << ": check failed: " #condition << '\n';  \
            ++g_failures;                                                                        \
        }                                                                                        \
    } while (false)

#define CHECK_EQ(a, b)                                                                            \
    do {                                                                                         \
        const auto &_a = (a);                                                                    \
        const auto &_b = (b);                                                                    \
        if (!(_a == _b)) {                                                                       \
            std::cerr << __FILE__ << ':' << __LINE__                                             \
                      << ": check failed: " #a " == " #b << '\n';                               \
            ++g_failures;                                                                        \
        }                                                                                        \
    } while (false)

std::string readFile(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

} // namespace

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");

    const std::filesystem::path root =
        std::filesystem::temp_directory_path() / "xerotop-qt-prefs-test";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    setenv("XDG_CONFIG_HOME", root.c_str(), 1);

    QApplication app(argc, argv);

    Diagnostics diagnostics;
    Config config = loadConfig(&diagnostics);
    CHECK(diagnostics.ok());
    const Theme theme = resolveTheme(config.theme);

    BarController controller(config, theme);
    PrefsWindow window(&controller);

    // A field edit goes straight to the in-process controller.
    window.doc().setDouble("bar.opacity", 0.5);
    window.markDirty(QStringLiteral("bar.opacity"));
    window.applyNow();
    CHECK_EQ(controller.revision(), std::uint64_t(1));
    CHECK(controller.config().bar.opacity == 0.5);
    CHECK(!window.isDirty(QStringLiteral("bar.opacity")));

    // Theme edits travel through the same apply path.
    window.themeDoc().setString("green", QStringLiteral("#00ff11"));
    window.themeEdited();
    window.applyNow();
    CHECK_EQ(controller.revision(), std::uint64_t(2));
    CHECK_EQ(controller.theme().green, std::string("#00ff11"));

    // Save merges into the original document, keeping the starter comments.
    window.doc().setInt("bar.thickness", 42);
    window.markDirty(QStringLiteral("bar.thickness"));
    window.save();

    const std::string saved = readFile(configPath());
    CHECK(saved.find("# xerotop-qt") != std::string::npos);
    CHECK(saved.find("thickness = 42") != std::string::npos);
    CHECK(std::filesystem::exists(backupPath()));

    // A stale base revision is rejected rather than applied out of order.
    controller.switchTheme("nyz");
    const std::uint64_t revision = controller.revision();
    Config stale = controller.config();
    stale.bar.thickness = 99;
    const ApplyResult rejected = controller.apply(stale, controller.theme(), revision - 1);
    CHECK(!rejected.ok);
    CHECK(rejected.error.find("stale") != std::string::npos);
    CHECK_EQ(controller.revision(), revision);

    // ---- theme packs ------------------------------------------------------
    const std::filesystem::path pack = themesDir() / "testpack";
    std::filesystem::create_directories(pack / "assets", error);
    {
        std::ofstream image(pack / "assets" / "panel.png", std::ios::binary | std::ios::trunc);
        image << "not decoded by the save path";
    }
    {
        std::ofstream out(pack / "theme.toml", std::ios::trunc);
        out << "background = \"#101014\"\n"
               "green = \"#00ff00\"\n"
               "[surfaces.panel]\n"
               "image = \"assets/panel.png\"\n"
               "mode = \"nine-slice\"\n"
               "slice = 4\n";
    }

    CHECK(themeHasSurfaces("testpack"));
    CHECK(!themeHasSurfaces("nyz"));
    const Theme packTheme = resolveTheme("testpack");
    CHECK(packTheme.surfaces.panel.has_value());
    CHECK_EQ(packTheme.assetDir, pack.lexically_normal().string());

    const std::string packToml = resolveThemeToml("testpack");
    CHECK(packToml.find("[surfaces.panel]") != std::string::npos);
    const ThemeSelection selection = selectThemeBundle("testpack");
    CHECK(selection.themeToml.find("[surfaces.panel]") != std::string::npos);
    CHECK(selection.patchToml.find("testpack") != std::string::npos);

    // Selecting a pack through prefs keeps its asset directory on the live
    // theme (the directory is not serialized in theme.toml).
    window.selectTheme(QStringLiteral("testpack"));
    window.applyNow();
    CHECK_EQ(controller.config().theme, std::string("testpack"));
    CHECK_EQ(controller.theme().assetDir, pack.lexically_normal().string());
    CHECK(controller.theme().surfaces.panel.has_value());

    // Saving the active pack writes its theme.toml in place.
    const PrefsSaveResult savedPack = saveThemeFile("testpack", packToml, "testpack");
    CHECK(savedPack.ok);
    CHECK_EQ(savedPack.path, (pack / "theme.toml").string());
    CHECK(readFile(pack / "theme.toml").find("[surfaces.panel]") != std::string::npos);

    // "Save as" copies the referenced assets into the new pack directory.
    const PrefsSaveResult copied = saveThemeFile("copiedpack", packToml, "testpack");
    CHECK(copied.ok);
    CHECK(std::filesystem::exists(themesDir() / "copiedpack" / "theme.toml"));
    CHECK(std::filesystem::exists(themesDir() / "copiedpack" / "assets" / "panel.png"));
    const Theme copiedTheme = resolveTheme("copiedpack");
    CHECK(copiedTheme.surfaces.panel.has_value());
    if (copiedTheme.surfaces.panel)
        CHECK_EQ(copiedTheme.surfaces.panel->image, std::string("assets/panel.png"));

    // A source pack whose asset is a symlink escaping the pack is not copied.
    const std::filesystem::path outside = root / "outside.png";
    {
        std::ofstream out(outside, std::ios::binary | std::ios::trunc);
        out << "outside";
    }
    const std::filesystem::path linkPack = themesDir() / "linkpack";
    std::filesystem::create_directories(linkPack / "assets", error);
    error.clear();
    std::filesystem::create_symlink(outside, linkPack / "assets" / "panel.png", error);
    if (!error) {
        {
            std::ofstream out(linkPack / "theme.toml", std::ios::trunc);
            out << "[surfaces.panel]\nimage = \"assets/panel.png\"\n";
        }
        const PrefsSaveResult refused =
            saveThemeFile("linkcopy", resolveThemeToml("linkpack"), "linkpack");
        CHECK(!refused.ok);
        CHECK(!std::filesystem::exists(themesDir() / "linkcopy" / "assets" / "panel.png"));
    }

    std::filesystem::remove_all(root, error);

    if (g_failures != 0) {
        std::cerr << g_failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "all prefs checks passed\n";
    return 0;
}
