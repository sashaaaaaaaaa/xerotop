#include "prefs_window.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

#include "bar_controller.h"

namespace xerotop {

PrefsWindow::PrefsWindow(BarController *controller, QWidget *parent)
    : QMainWindow(parent), m_controller(controller) {
    setWindowTitle(QStringLiteral("xerotop-qt preferences"));

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(18, 18, 18, 18);
    layout->setSpacing(12);

    auto *title = new QLabel(QStringLiteral("Preferences"), central);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.3);
    title->setFont(titleFont);

    auto *body = new QLabel(
        QStringLiteral("The in-process preference pages are being ported from the Qt "
                       "prefs app.\n\n"
                       "For now, edit ~/.config/xerotop-qt/config.toml and restart the bar."),
        central);
    body->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, central);
    connect(buttons, &QDialogButtonBox::rejected, this, &QWidget::close);

    layout->addWidget(title);
    layout->addWidget(body, 1);
    layout->addWidget(buttons);
    setCentralWidget(central);
    resize(720, 420);
}

} // namespace xerotop
