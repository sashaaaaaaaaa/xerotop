// The in-process preferences window. Phase 3 provides the window/activation
// shell (so `--prefs` and the bar menu work in one process); the pages move in
// from qt-prefs when the prefs cutover lands.

#pragma once

#include <QMainWindow>

namespace xerotop {

class BarController;

class PrefsWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit PrefsWindow(BarController *controller, QWidget *parent = nullptr);

private:
    BarController *m_controller = nullptr;
};

} // namespace xerotop
