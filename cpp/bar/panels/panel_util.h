// Small shared helpers for panel builders: the vertical panel container,
// label roles, the header row, and graph background derivation.

#pragma once

#include <optional>
#include <utility>

#include <QColor>
#include <QLabel>
#include <QString>
#include <QWidget>

#include "config.h"
#include "theme.h"

namespace xerotop {

struct PanelContext;
class ThemeAssets;

/// A label that elides its stored text to the available width and keeps the
/// full text in a tooltip. Long `top` process names and weather conditions use
/// it so they cannot force a panel wider than the bar at 100 px thickness.
class ElidedLabel : public QLabel {
public:
    explicit ElidedLabel(QWidget *parent = nullptr);

    /// Set the full text; the visible text is derived from the current width.
    void setFullText(const QString &text);
    QString fullText() const { return m_full; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void updateElision();

    QString m_full;
};

/// A vertical panel container with the theme's inner padding and spacing. It
/// also paints the optional theme-pack panel surface and border behind its
/// contents; `BarWindow::restyle()` updates it in place.
class PanelFrame : public QWidget {
    Q_OBJECT

public:
    explicit PanelFrame(QWidget *parent = nullptr);

    void setTheme(const Theme &theme, ThemeAssets *assets);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    ThemeAssets *m_assets = nullptr;
    std::optional<ThemeSurface> m_surface;
    int m_border = 0;
    QColor m_borderColor;
};

PanelFrame *panelBox(const ThemeMetrics &metrics = ThemeMetrics{});
/// Panel container resolved from the live context (metrics + pack surfaces).
PanelFrame *panelBox(const PanelContext &context);

QLabel *panelLabel(const QString &text, const char *role);

QLabel *subLabel(const QString &text = {});

/// A header row: title on the left, value on the right. When `showLabel` is
/// false the row is hidden but the value label still updates.
std::pair<QWidget *, QLabel *> headerRow(const QString &title, bool showLabel, int spacing = 2);

/// Theme graph fill: background colour at the configured opacity.
QColor graphBackground(const Theme &theme);

QString fontSizeKey(FontSize size);
QString textColorKey(TextColor color);

} // namespace xerotop
