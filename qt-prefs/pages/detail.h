#pragma once

#include <QWidget>

namespace xerotop {

class PrefsWindow;

/// Build the configuration pane for the panel at `index` in the document's
/// `panel` array. The caller owns the returned widget.
QWidget *buildPanelDetail(PrefsWindow *window, int index, QWidget *parent = nullptr);

} // namespace xerotop
