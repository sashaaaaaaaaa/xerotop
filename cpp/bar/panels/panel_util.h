// Small shared helpers for panel builders: the vertical panel container,
// label roles, the header row, and graph background derivation.

#pragma once

#include <utility>

#include <QColor>
#include <QLabel>
#include <QString>
#include <QWidget>

#include "config.h"
#include "theme.h"

namespace xerotop {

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

/// A vertical panel container with the theme's inner padding and spacing.
QWidget *panelBox(const ThemeMetrics &metrics = ThemeMetrics{});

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
