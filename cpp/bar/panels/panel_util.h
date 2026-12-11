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

/// A vertical panel container with the standard 4 px horizontal padding.
QWidget *panelBox();

QLabel *panelLabel(const QString &text, const char *role);

QLabel *subLabel(const QString &text = {});

/// A header row: title on the left, value on the right. When `showLabel` is
/// false the row is hidden but the value label still updates.
std::pair<QWidget *, QLabel *> headerRow(const QString &title, bool showLabel);

/// Theme graph fill: background colour at the configured opacity.
QColor graphBackground(const Theme &theme);

QString fontSizeKey(FontSize size);
QString textColorKey(TextColor color);

} // namespace xerotop
