#include "header_panel.h"

#include <algorithm>

#include <QDateTime>
#include <QFile>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QToolButton>
#include <QVBoxLayout>

#include "header.h" // shared glyph table / default header buttons

namespace xerotop {
namespace {

QWidget *panelBox() {
    auto *box = new QWidget;
    box->setProperty("role", "panel");
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(4, 0, 4, 0);
    layout->setSpacing(2);
    return box;
}

QLabel *panelLabel(const char *role, const QString &text = {}) {
    auto *label = new QLabel(text);
    label->setProperty("role", role);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(false);
    return label;
}

QVBoxLayout *panelLayout(QWidget *box) {
    return qobject_cast<QVBoxLayout *>(box->layout());
}

void runCommand(const QString &command) {
    if (command.isEmpty())
        return;
    QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), command});
}

QString readProcFile(const char *path) {
    QFile file(QString::fromLatin1(path));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(file.readAll()).trimmed();
}

QString fontSizeKey(FontSize size) {
    switch (size) {
    case FontSize::Small: return QStringLiteral("s");
    case FontSize::Medium: return QStringLiteral("m");
    case FontSize::Large: return QStringLiteral("l");
    }
    return QStringLiteral("s");
}

QString textColorKey(TextColor color) {
    switch (color) {
    case TextColor::Muted: return QStringLiteral("muted");
    case TextColor::Label: return QStringLiteral("label");
    case TextColor::Value: return QStringLiteral("value");
    }
    return QStringLiteral("muted");
}

using LiveConfig = std::function<const Config &()>;

Actions liveActions(const LiveConfig &liveConfig) {
    return liveConfig ? liveConfig().actions : Actions{};
}

QToolButton *headerButton(const HeaderButton &button, const LiveConfig &liveConfig) {
    auto *btn = new QToolButton;
    btn->setProperty("role", "hbtn");
    btn->setProperty("interactive", true);
    btn->setAutoRaise(true);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setToolButtonStyle(Qt::ToolButtonTextOnly);

    const std::string glyph = button.icon.empty() ? defaultGlyph(button.command) : button.icon;
    btn->setText(QString::fromStdString(glyph));
    if (!button.color.empty()) {
        btn->setStyleSheet(
            QStringLiteral("color: %1;").arg(QString::fromStdString(normalizeHex(button.color))));
    }

    // Commands are read live at click time, so a command-only header edit takes
    // effect without rebuilding panels (graph history survives). Glyph/color
    // edits still require a full rebuild, matching the Rust apply tiers.
    const LiveConfig live = liveConfig;
    const HeaderSlot slot = button.slot;
    const std::string fallback = button.command;
    const auto resolveCommand = [live, slot, fallback]() -> std::string {
        if (!live)
            return fallback;
        const Config &cfg = live();
        const std::vector<HeaderButton> buttons =
            cfg.header.empty() ? defaultHeaderButtons(cfg.actions) : cfg.header;
        for (const HeaderButton &candidate : buttons) {
            if (candidate.slot == slot &&
                (!candidate.icon.empty() || !candidate.command.empty()))
                return candidate.command;
        }
        return fallback;
    };

    QObject::connect(btn, &QToolButton::clicked, btn, [btn, live, resolveCommand] {
        const std::string command = resolveCommand();
        if (command == HEADER_MENU) {
            QMenu menu(btn);
            const Actions actions = liveActions(live);
            const auto add = [&menu](const QString &label, const std::string &cmd) {
                QAction *action = menu.addAction(label);
                QObject::connect(action, &QAction::triggered, &menu,
                                 [cmd] { runCommand(QString::fromStdString(cmd)); });
            };
            add(QStringLiteral("Logout"), actions.logout);
            add(QStringLiteral("Reboot"), actions.reboot);
            add(QStringLiteral("Shutdown"), actions.shutdown);
            menu.exec(btn->mapToGlobal(QPoint(0, btn->height())));
        } else {
            runCommand(QString::fromStdString(command));
        }
    });
    return btn;
}

std::optional<HeaderButton> slotButton(const std::vector<HeaderButton> &buttons,
                                       HeaderSlot slot) {
    for (const HeaderButton &button : buttons) {
        if (button.slot == slot && (!button.icon.empty() || !button.command.empty()))
            return button;
    }
    return std::nullopt;
}

/// A three-column row: left widget, centered content, right widget.
QWidget *centeredRow(QWidget *left, QWidget *center, QWidget *right) {
    auto *row = new QWidget;
    auto *grid = new QGridLayout(row);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(2);
    if (left)
        grid->addWidget(left, 0, 0, Qt::AlignLeft | Qt::AlignVCenter);
    grid->addWidget(center, 0, 1, Qt::AlignCenter);
    if (right)
        grid->addWidget(right, 0, 2, Qt::AlignRight | Qt::AlignVCenter);
    // Give both flanks equal stretch so the middle column stays screen-centred
    // (GTK CenterBox semantics) regardless of which side holds a button.
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(2, 1);
    return row;
}

struct ClockWidgets {
    QWidget *timeRow = nullptr;
    QWidget *dateRow = nullptr;
    QWidget *dateHost = nullptr;
    QLabel *time = nullptr;
    QLabel *ampm = nullptr;
    QGridLayout *dateLayout = nullptr;
};

void setClockTime(QLabel *time, QLabel *ampm, const QString &format) {
    const QString text = QDateTime::currentDateTime().toString(format).trimmed();
    const int split = text.lastIndexOf(QLatin1Char(' '));
    if (split > 0) {
        const QString suffix = text.mid(split + 1);
        bool alphabetic = !suffix.isEmpty();
        for (QChar c : suffix) {
            if (!c.isLetter()) {
                alphabetic = false;
                break;
            }
        }
        if (alphabetic) {
            time->setText(text.left(split).trimmed());
            ampm->setText(suffix);
            return;
        }
    }
    time->setText(text);
    ampm->clear();
}

void setClockDate(QGridLayout *layout, const QString &format, QWidget *host) {
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            delete widget;
        delete item;
    }

    const QString text = QDateTime::currentDateTime().toString(format);
    const QStringList tokens = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    int column = 0;
    for (const QString &token : tokens) {
        bool numeric = !token.isEmpty();
        for (QChar c : token) {
            if (!c.isDigit() || c.unicode() > 0x7f) {
                numeric = false;
                break;
            }
        }
        auto *label = panelLabel(numeric ? "clock-daynum" : "clock-date", token);
        layout->addWidget(label, 0, column++, Qt::AlignCenter);
    }
    if (column == 0)
        layout->addWidget(new QLabel, 0, 0);
    host->adjustSize();
}

ClockWidgets buildClockWidgets(const std::optional<HeaderButton> &leftButton,
                               const std::optional<HeaderButton> &rightButton,
                               const std::optional<HeaderButton> &dateLeftButton,
                               const std::optional<HeaderButton> &dateRightButton,
                               const LiveConfig &liveConfig) {
    ClockWidgets clock;

    auto *time = panelLabel("clock-time", QStringLiteral("--:--"));
    auto *ampm = panelLabel("clock-ampm");
    ampm->setAlignment(Qt::AlignLeading | Qt::AlignBottom);
    auto *timeWidget = new QWidget;
    auto *timeLayout = new QHBoxLayout(timeWidget);
    timeLayout->setContentsMargins(0, 0, 0, 0);
    timeLayout->setSpacing(3);
    timeLayout->addWidget(time);
    timeLayout->addWidget(ampm);
    timeLayout->addStretch();

    QToolButton *left = leftButton ? headerButton(*leftButton, liveConfig) : nullptr;
    QToolButton *right = rightButton ? headerButton(*rightButton, liveConfig) : nullptr;
    clock.timeRow = centeredRow(left, timeWidget, right);

    auto *dateHost = new QWidget;
    auto *dateLayout = new QGridLayout(dateHost);
    dateLayout->setContentsMargins(0, 0, 0, 0);
    dateLayout->setSpacing(4);
    dateHost->setMinimumHeight(20);
    QToolButton *dateLeft = dateLeftButton ? headerButton(*dateLeftButton, liveConfig) : nullptr;
    QToolButton *dateRight = dateRightButton ? headerButton(*dateRightButton, liveConfig) : nullptr;
    clock.dateRow = centeredRow(dateLeft, dateHost, dateRight);

    clock.time = time;
    clock.ampm = ampm;
    clock.dateHost = dateHost;
    clock.dateLayout = dateLayout;
    return clock;
}

QLabel *hostKernelLabel(const QString &text, FontSize font, TextColor color) {
    auto *label = panelLabel("sub", text);
    label->setProperty("fs", fontSizeKey(font));
    label->setProperty("fc", textColorKey(color));
    label->setAlignment(Qt::AlignHCenter);
    return label;
}

std::optional<Panel> buildClock(const PanelConfig &config, const PanelContext &context, bool header) {
    QWidget *box = panelBox();

    const Config &global = context.config;
    std::vector<HeaderButton> buttons = global.header.empty()
                                            ? defaultHeaderButtons(global.actions)
                                            : global.header;
    std::optional<HeaderButton> timeLeft;
    std::optional<HeaderButton> timeRight;
    std::optional<HeaderButton> dateLeft;
    std::optional<HeaderButton> dateRight;
    if (header) {
        timeLeft = slotButton(buttons, HeaderSlot::TimeLeft);
        timeRight = slotButton(buttons, HeaderSlot::TimeRight);
        dateLeft = slotButton(buttons, HeaderSlot::DateLeft);
        dateRight = slotButton(buttons, HeaderSlot::DateRight);
    }

    ClockWidgets clock = buildClockWidgets(timeLeft, timeRight, dateLeft, dateRight, context.currentConfig);

    QWidget *hostRow = nullptr;
    QWidget *kernelRow = nullptr;
    if (header && config.showHostname) {
        QString host = readProcFile("/proc/sys/kernel/hostname");
        if (config.shortHostname)
            host = host.section(QLatin1Char('.'), 0, 0);
        hostRow = hostKernelLabel(host, config.hostnameFont, config.hostnameColor);
    }
    if (header && config.showKernel) {
        const QString os = readProcFile("/proc/sys/kernel/ostype");
        const QString release = readProcFile("/proc/sys/kernel/osrelease");
        const QString shortRelease = release.section(QLatin1Char('-'), 0, 0);
        QString text;
        switch (config.kernelFormat) {
        case KernelFormat::OsFull: text = os + QLatin1Char(' ') + release; break;
        case KernelFormat::OsShort: text = os + QLatin1Char(' ') + shortRelease; break;
        case KernelFormat::OsOnly: text = os; break;
        case KernelFormat::Full: text = release; break;
        case KernelFormat::Short: text = shortRelease; break;
        }
        kernelRow = hostKernelLabel(text, config.kernelFont, config.kernelColor);
    }

    QVBoxLayout *layout = panelLayout(box);
    const auto appendHostRows = [&] {
        if (hostRow)
            layout->addWidget(hostRow);
        if (kernelRow)
            layout->addWidget(kernelRow);
    };
    if (header && config.hostAboveClock) {
        appendHostRows();
        layout->addWidget(clock.timeRow);
        layout->addWidget(clock.dateRow);
    } else {
        layout->addWidget(clock.timeRow);
        layout->addWidget(clock.dateRow);
        appendHostRows();
    }

    const QString timeFormat =
        QString::fromStdString(config.timeFormat.value_or("%I:%M %p"));
    const QString dateFormat =
        QString::fromStdString(config.dateFormat.value_or("%a %d %b"));

    Panel panel;
    panel.widget = box;
    panel.interval = std::max(0.1, config.interval);
    panel.update = [time = clock.time, ampm = clock.ampm, dateLayout = clock.dateLayout,
                    dateHost = clock.dateHost, timeFormat, dateFormat] {
        setClockTime(time, ampm, timeFormat);
        setClockDate(dateLayout, dateFormat, dateHost);
    };
    return panel;
}

} // namespace

std::optional<Panel> buildHeaderPanel(const PanelConfig &config, const PanelContext &context) {
    if (config.kind == "header")
        return buildClock(config, context, true);
    if (config.kind == "clock")
        return buildClock(config, context, false);
    return std::nullopt;
}

} // namespace xerotop
