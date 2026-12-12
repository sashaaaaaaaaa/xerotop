#include "theme_import.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <vector>

#include <QByteArray>
#include <QColor>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QString>

#include "config.h"
#include "theme.h"

namespace xerotop {
namespace {

namespace fs = std::filesystem;

/// krellix caps theme.json at 256 KiB; keep the same limit.
constexpr std::uintmax_t maxThemeJsonBytes = 256 * 1024;

bool isInside(const fs::path &base, const fs::path &path) {
    auto baseIt = base.begin();
    auto pathIt = path.begin();
    for (; baseIt != base.end(); ++baseIt, ++pathIt) {
        if (pathIt == path.end() || *pathIt != *baseIt)
            return false;
    }
    return true;
}

std::string readThemeJson(const fs::path &path, std::string *error) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) {
        *error = "theme.json not found in the selected directory";
        return {};
    }
    const std::uintmax_t size = fs::file_size(path, ec);
    if (ec) {
        *error = "cannot read theme.json";
        return {};
    }
    if (size > maxThemeJsonBytes) {
        *error = "theme.json is larger than 256 KiB";
        return {};
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        *error = "cannot read theme.json";
        return {};
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    std::string text = buffer.str();
    if (text.empty())
        *error = "theme.json is empty";
    return text;
}

std::string jsonString(const QJsonObject &object, const char *key) {
    const QJsonValue value = object.value(QLatin1String(key));
    return value.isString() ? value.toString().toStdString() : std::string();
}

int jsonInt(const QJsonObject &object, const char *key, int fallback) {
    const QJsonValue value = object.value(QLatin1String(key));
    return value.isDouble() ? static_cast<int>(std::lround(value.toDouble())) : fallback;
}

double jsonDouble(const QJsonObject &object, const char *key, double fallback) {
    const QJsonValue value = object.value(QLatin1String(key));
    return value.isDouble() ? value.toDouble() : fallback;
}

/// A krellix colour value: either a CSS string or a gradient object whose stops
/// are [position, "#rrggbb"]. xerotop-qt paints flat colours, so a gradient is
/// approximated by the stop nearest the middle of the ramp.
QColor jsonColor(const QJsonValue &value) {
    if (value.isString())
        return QColor(value.toString());
    if (!value.isObject())
        return {};
    const QJsonArray stops = value.toObject().value(QStringLiteral("stops")).toArray();
    QColor best;
    double bestDistance = 2.0;
    for (const QJsonValue &stop : stops) {
        const QJsonArray pair = stop.toArray();
        if (pair.size() < 2)
            continue;
        const QColor color(pair.at(1).toString());
        if (!color.isValid())
            continue;
        const double distance = std::abs(pair.at(0).toDouble(0.5) - 0.5);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = color;
        }
    }
    return best;
}

/// A colour from `object[key]`, normalised to #rrggbb. Invalid or missing
/// values keep the built-in default.
QString hexColor(const QJsonObject &object, const char *key) {
    const QColor color = jsonColor(object.value(QLatin1String(key)));
    return color.isValid() ? color.name(QColor::HexRgb) : QString();
}

/// krellix screens are laid out in points; xerotop-qt font sizes are pixels.
int pointsToPixels(int points) {
    const int clamped = std::clamp(points, 1, 72);
    return std::clamp(static_cast<int>(std::lround(clamped * 4.0 / 3.0)), 1, 96);
}

std::string fontFamily(const QJsonObject &fonts) {
    const QString direct = QString::fromStdString(jsonString(fonts, "family"));
    if (!direct.isEmpty())
        return direct.toStdString();
    for (const char *key : {"label", "value", "panel_title"}) {
        const QJsonObject object = fonts.value(QLatin1String(key)).toObject();
        const QString family = QString::fromStdString(jsonString(object, "family"));
        if (!family.isEmpty())
            return family.toStdString();
    }
    return {};
}

/// A krellix `images.*` entry: a bare filename or an object with image, frames,
/// mode and slice.
struct ImageRef {
    std::string image;
    int frames = 1;
    SurfaceMode mode = SurfaceMode::Tile;
    int slice = 0;
};

std::optional<ImageRef> imageRef(const QJsonValue &value) {
    ImageRef ref;
    if (value.isString()) {
        ref.image = value.toString().toStdString();
    } else if (value.isObject()) {
        const QJsonObject object = value.toObject();
        ref.image = jsonString(object, "image");
        ref.frames = std::max(1, jsonInt(object, "frames", 1));
        ref.slice = std::clamp(jsonInt(object, "slice", 0), 0, 256);
        const std::string mode = jsonString(object, "mode");
        if (mode == "stretch")
            ref.mode = SurfaceMode::Stretch;
        else if (mode == "nine-slice" || ref.slice > 0)
            ref.mode = SurfaceMode::NineSlice;
    }
    if (ref.image.empty())
        return std::nullopt;
    return ref;
}

ThemeSurface surfaceFrom(const ImageRef &ref) {
    ThemeSurface surface;
    surface.image = ref.image;
    surface.mode = ref.mode;
    surface.slice = ref.slice;
    return surface;
}

/// Convert a krellix `surfaces.*` entry. `overlays` are ignored by the caller.
std::optional<ThemeSurface> objectSurface(const QJsonObject &object, SurfaceMode mode) {
    ThemeSurface surface;
    surface.image = jsonString(object, "image");
    if (surface.image.empty())
        return std::nullopt;
    surface.mode = mode;
    const int slice = std::clamp(jsonInt(object, "slice", 0), 0, 256);
    if (slice > 0) {
        surface.mode = SurfaceMode::NineSlice;
        surface.slice = slice;
    }
    surface.opacity = std::clamp(jsonDouble(object, "opacity", 1.0), 0.0, 1.0);
    const QColor tint(QString::fromStdString(jsonString(object, "tint")));
    if (tint.isValid()) {
        // krellix uses #AARRGGBB; split alpha into the surface tint opacity.
        surface.tint = tint.name(QColor::HexRgb).toStdString();
        surface.tintOpacity = tint.alphaF();
    }
    return surface;
}

std::string joinNotes(const std::set<std::string> &notes) {
    std::string out;
    for (const std::string &note : notes) {
        if (!out.empty())
            out += ", ";
        out += note;
    }
    return out;
}

} // namespace

std::string krellixThemeRoot() {
    std::vector<fs::path> roots;
    if (const char *config = std::getenv("XDG_CONFIG_HOME"); config && *config) {
        roots.emplace_back(fs::path(config) / "krellix" / "themes");
    } else if (const char *home = std::getenv("HOME"); home && *home) {
        roots.emplace_back(fs::path(home) / ".config" / "krellix" / "themes");
    }
    if (const char *data = std::getenv("XDG_DATA_HOME"); data && *data)
        roots.emplace_back(fs::path(data) / "krellix" / "themes");
    roots.emplace_back("/usr/share/krellix/themes");

    for (const fs::path &root : roots) {
        std::error_code ec;
        if (fs::is_directory(root, ec))
            return root.string();
    }
    return roots.empty() ? std::string() : roots.front().string();
}

std::string importedThemeName(const std::string &sourceDirectory) {
    const std::string base = fs::path(sourceDirectory).filename().string();
    std::string out;
    for (char raw : base) {
        const unsigned char c = static_cast<unsigned char>(raw);
        if (std::isalnum(c) || c == '_' || c == '-')
            out.push_back(static_cast<char>(std::tolower(c)));
        else if (out.empty() || out.back() != '-')
            out.push_back('-');
    }
    while (!out.empty() && out.back() == '-')
        out.pop_back();
    if (out.empty() || out == "default")
        out = "krellix-theme";
    if (out.size() > 64) {
        out.resize(64);
        while (!out.empty() && out.back() == '-')
            out.pop_back();
    }
    return out;
}

ThemeImportResult importKrellixTheme(const std::string &sourceDirectory,
                                     const std::string &preferredName) {
    ThemeImportResult result;
    result.name = preferredName.empty() ? importedThemeName(sourceDirectory) : preferredName;

    std::error_code ec;
    const fs::path source = fs::weakly_canonical(fs::path(sourceDirectory), ec);
    if (sourceDirectory.empty() || ec || !fs::is_directory(source, ec)) {
        result.error = "not a directory: " + sourceDirectory;
        return result;
    }

    std::string readError;
    const std::string text = readThemeJson(source / "theme.json", &readError);
    if (text.empty()) {
        result.error = readError;
        return result;
    }

    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(QByteArray::fromStdString(text), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        result.error = "theme.json is not valid JSON";
        return result;
    }
    const QJsonObject root = document.object();

    if (result.name == "default" || result.name.size() > 64 ||
        !isValidThemeName(result.name)) {
        result.error = "invalid theme name '" + result.name + "'";
        return result;
    }
    const fs::path pack = themesDir() / result.name;
    const fs::path flat = themesDir() / (result.name + ".toml");
    if (fs::exists(pack, ec) || fs::exists(flat, ec)) {
        result.nameTaken = true;
        result.error = "a theme named '" + result.name + "' already exists";
        return result;
    }

    Theme theme = defaultTheme();
    theme.surfaces = ThemeSurfaces{};
    std::set<std::string> ignored;

    // ---- colours ---------------------------------------------------------
    // v2 krellix themes carry the text colours in text_styles; colors wins when
    // both are present.
    const QJsonObject textStyles = root.value(QStringLiteral("text_styles")).toObject();
    const auto applyTextStyle = [&textStyles](const char *key, std::string *target) {
        const QJsonObject style = textStyles.value(QLatin1String(key)).toObject();
        const QString color = hexColor(style, "color");
        if (!color.isEmpty())
            *target = color.toStdString();
    };
    applyTextStyle("text_primary", &theme.foreground);
    applyTextStyle("text_secondary", &theme.label);

    const QJsonObject colors = root.value(QStringLiteral("colors")).toObject();
    const auto applyColor = [&colors](const char *key, std::string *target) {
        const QString color = hexColor(colors, key);
        if (!color.isEmpty())
            *target = color.toStdString();
    };
    applyColor("panel_bg", &theme.background);
    applyColor("text_primary", &theme.foreground);
    applyColor("text_secondary", &theme.label);
    applyColor("krell_track", &theme.meter.track);
    applyColor("krell_indicator", &theme.meter.indicator);
    applyColor("chart_line_cpu", &theme.green);
    applyColor("chart_line_mem", &theme.violet);
    applyColor("chart_line_net_rx", &theme.cyan);
    applyColor("chart_line_net_tx", &theme.amber);
    applyColor("chart_line_disk", &theme.red);
    if (const QString color = hexColor(colors, "chart_bg"); !color.isEmpty()) {
        theme.graphBackground = color.toStdString();
        theme.graphBackgroundOpacity = 1.0;
    }
    if (const QString color = hexColor(colors, "chart_grid"); !color.isEmpty())
        theme.graph.gridColor = color.toStdString();
    if (colors.contains(QStringLiteral("net_krell_track")) ||
        colors.contains(QStringLiteral("net_krell_indicator")))
        ignored.insert("network krell colours");
    if (colors.contains(QStringLiteral("panel_border")))
        ignored.insert("panel border colour");
    if (colors.contains(QStringLiteral("text_meter_bg")))
        ignored.insert("text meter background");
    if (colors.contains(QStringLiteral("text_clock")))
        ignored.insert("clock text colour");
    for (const QString &key : colors.keys()) {
        if (colors.value(key).toObject().contains(QStringLiteral("stops"))) {
            ignored.insert("gradient colours approximated");
            break;
        }
    }

    // ---- fonts -----------------------------------------------------------
    const QJsonObject fonts = root.value(QStringLiteral("fonts")).toObject();
    if (const std::string family = fontFamily(fonts); !family.empty())
        theme.fontFamily = family;
    const QJsonObject labelFont = fonts.value(QStringLiteral("label")).toObject();
    const int labelPoints = jsonInt(labelFont, "size", 0);
    if (labelPoints > 0)
        theme.fontSmall = pointsToPixels(labelPoints);
    const int valuePoints = jsonInt(fonts.value(QStringLiteral("value")).toObject(), "size", 0);
    if (valuePoints > 0)
        theme.fontNormal = pointsToPixels(valuePoints);
    // xerotop-qt's large size drives the clock; krellix keeps it in `time`.
    const int timePoints = jsonInt(fonts.value(QStringLiteral("time")).toObject(), "size", 0);
    const int titlePoints =
        jsonInt(fonts.value(QStringLiteral("panel_title")).toObject(), "size", 0);
    if (timePoints > 0)
        theme.fontLarge = pointsToPixels(timePoints);
    else if (titlePoints > 0)
        theme.fontLarge = pointsToPixels(titlePoints);
    else if (labelPoints > 0)
        theme.fontLarge = pointsToPixels(labelPoints + 2); // headings inherit label + 2pt

    // ---- metrics ---------------------------------------------------------
    const QJsonObject metrics = root.value(QStringLiteral("metrics")).toObject();
    theme.metrics.panelPadding = std::clamp(
        jsonInt(metrics, "panel_padding", theme.metrics.panelPadding), 0, 256);
    theme.metrics.panelSpacing = std::clamp(
        jsonInt(metrics, "panel_spacing", theme.metrics.panelSpacing), 0, 256);
    theme.metrics.panelBorder = std::clamp(
        jsonInt(metrics, "panel_border", theme.metrics.panelBorder), 0, 32);
    theme.metrics.chartHeight =
        std::clamp(jsonInt(metrics, "chart_height", theme.metrics.chartHeight), 1, 512);
    theme.metrics.chartGridLines = std::clamp(
        jsonInt(metrics, "chart_grid_lines", theme.metrics.chartGridLines), 0, 32);
    theme.metrics.chartGridWidth = std::clamp(
        jsonInt(metrics, "chart_grid_width", theme.metrics.chartGridWidth), 1, 4);
    theme.metrics.iconWidth =
        std::clamp(jsonInt(metrics, "panel_icon_size", theme.metrics.iconWidth), 8, 32);
    int meterHeight = jsonInt(metrics, "meter_height", 0);
    if (meterHeight <= 0)
        meterHeight = jsonInt(metrics, "krell_height", 0);
    if (meterHeight > 0)
        theme.metrics.meterHeight = std::clamp(meterHeight, 1, 64);

    // ---- surfaces --------------------------------------------------------
    const QJsonObject images = root.value(QStringLiteral("images")).toObject();
    const QJsonObject surfaces = root.value(QStringLiteral("surfaces")).toObject();

    if (surfaces.contains(QStringLiteral("panel_bg"))) {
        const QJsonObject object = surfaces.value(QStringLiteral("panel_bg")).toObject();
        if (auto surface = objectSurface(object, SurfaceMode::Stretch))
            theme.surfaces.panel = std::move(*surface);
        if (object.contains(QStringLiteral("overlays")))
            ignored.insert("panel surface overlays");
    } else if (auto ref = imageRef(images.value(QStringLiteral("panel_bg")))) {
        theme.surfaces.panel = surfaceFrom(*ref);
    }

    if (auto ref = imageRef(images.value(QStringLiteral("krell_track"))))
        theme.surfaces.meterTrack = surfaceFrom(*ref);

    if (auto ref = imageRef(images.value(QStringLiteral("krell")))) {
        ThemeSurface surface = surfaceFrom(*ref);
        surface.mode = SurfaceMode::Stretch;
        surface.frames = ref->frames;
        theme.surfaces.meterIndicator = std::move(surface);
    }

    if (surfaces.contains(QStringLiteral("chart_bg"))) {
        if (auto surface = objectSurface(surfaces.value(QStringLiteral("chart_bg")).toObject(),
                                         SurfaceMode::Stretch))
            theme.surfaces.chart = std::move(*surface);
    } else if (auto ref = imageRef(images.value(QStringLiteral("chart_bg")))) {
        theme.surfaces.chart = surfaceFrom(*ref);
    }

    for (const QString &key : surfaces.keys()) {
        if (key != QLatin1String("panel_bg") && key != QLatin1String("chart_bg")) {
            ignored.insert("extra surfaces");
            break;
        }
    }
    for (const QString &key : images.keys()) {
        if (key != QLatin1String("panel_bg") && key != QLatin1String("krell_track") &&
            key != QLatin1String("krell") && key != QLatin1String("chart_bg")) {
            ignored.insert("extra images");
            break;
        }
    }
    bool hasShadow = false;
    for (const QString &key : textStyles.keys()) {
        if (textStyles.value(key).toObject().contains(QStringLiteral("shadow")))
            hasShadow = true;
    }
    if (hasShadow)
        ignored.insert("text shadows");
    if (fs::is_regular_file(source / "animation.json", ec))
        ignored.insert("animation");

    // ---- assets ----------------------------------------------------------
    std::set<std::string> assets;
    for (const std::optional<ThemeSurface> *surface :
         {&theme.surfaces.bar, &theme.surfaces.panel, &theme.surfaces.chart,
          &theme.surfaces.meterTrack, &theme.surfaces.meterIndicator}) {
        if (!*surface)
            continue;
        const std::string &image = (*surface)->image;
        if (!isSafeThemeAssetPath(image)) {
            result.error = "theme.json references an unsafe asset path '" + image + "'";
            return result;
        }
        const fs::path full = fs::weakly_canonical(source / image, ec);
        if (ec || !fs::is_regular_file(full, ec) || !isInside(source, full)) {
            result.error = "theme.json references a missing asset '" + image + "'";
            return result;
        }
        assets.insert(image);
    }

    // ---- write the pack --------------------------------------------------
    fs::create_directories(pack, ec);
    if (ec) {
        result.error = "cannot create theme pack directory";
        return result;
    }
    const auto discard = [&pack]() {
        std::error_code cleanup;
        fs::remove_all(pack, cleanup);
    };
    for (const std::string &relative : assets) {
        const fs::path from = fs::weakly_canonical(source / relative, ec);
        const fs::path to = pack / relative;
        fs::create_directories(to.parent_path(), ec);
        if (ec) {
            discard();
            result.error = "cannot create theme asset directory";
            return result;
        }
        fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            discard();
            result.error = "cannot copy asset '" + relative + "'";
            return result;
        }
    }
    theme.assetDir = pack.string();
    {
        std::ofstream file(pack / "theme.toml", std::ios::binary | std::ios::trunc);
        if (!file) {
            discard();
            result.error = "cannot write theme.toml";
            return result;
        }
        file << toTomlText(theme);
        if (!file) {
            discard();
            result.error = "cannot write theme.toml";
            return result;
        }
    }

    result.ok = true;
    result.notes = joinNotes(ignored);
    return result;
}

} // namespace xerotop
