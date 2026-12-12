#include "header_panel.h"

#include <algorithm>
#include <array>
#include <ctime>

#include <QFile>
#include <QGridLayout>
#include <QLabel>
#include <QLayout>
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
///
/// Mirrors GtkCenterBox: the start/end children hug the edges and the centre
/// child is centred, so the row's size request is the *maximum* of the three
/// children rather than their sum. On a narrow bar the flanks overlap the
/// centre instead of squeezing it — a QGridLayout would clip the clock text
/// ("01:3…") when the two header buttons and the time do not fit.
class CenterRowLayout : public QLayout {
public:
    CenterRowLayout(QWidget *start, QWidget *center, QWidget *end) {
        setContentsMargins(0, 0, 0, 0);
        if (start)
            m_start = addSlot(start);
        if (center)
            m_center = addSlot(center);
        if (end)
            m_end = addSlot(end);
    }

    void addItem(QLayoutItem *item) override { m_items.append(item); }
    int count() const override { return m_items.size(); }
    QLayoutItem *itemAt(int index) const override { return m_items.value(index); }
    QLayoutItem *takeAt(int index) override {
        return index >= 0 && index < m_items.size() ? m_items.takeAt(index) : nullptr;
    }

    QSize sizeHint() const override { return rowHint(); }
    QSize minimumSize() const override { return rowHint(); }

    void setGeometry(const QRect &rect) override {
        QLayout::setGeometry(rect);
        const auto place = [&](QLayoutItem *item, int x) {
            if (!item)
                return;
            const QSize hint = item->sizeHint();
            item->setGeometry(
                QRect(x, rect.y() + (rect.height() - hint.height()) / 2, hint.width(),
                      hint.height()));
        };
        place(m_start, rect.x());
        if (m_center)
            place(m_center, rect.x() + (rect.width() - m_center->sizeHint().width()) / 2);
        if (m_end)
            place(m_end, rect.x() + rect.width() - m_end->sizeHint().width());
    }

private:
    QLayoutItem *addSlot(QWidget *widget) {
        addChildWidget(widget);
        auto *item = new QWidgetItem(widget);
        addItem(item);
        return item;
    }

    QSize rowHint() const {
        QSize hint;
        for (const QLayoutItem *item : m_items) {
            const QSize size = item->sizeHint();
            hint = hint.expandedTo(size);
        }
        return hint;
    }

    QList<QLayoutItem *> m_items;
    QLayoutItem *m_start = nullptr;
    QLayoutItem *m_center = nullptr;
    QLayoutItem *m_end = nullptr;
};

QWidget *centeredRow(QWidget *left, QWidget *center, QWidget *right) {
    auto *row = new QWidget;
    row->setLayout(new CenterRowLayout(left, center, right));
    return row;
}

/// A row that optically centres differently sized labels against each other.
///
/// Aligning the AM/PM suffix to the time's glyph baseline (GTK's
/// `valign = Baseline`) leaves it sitting visibly low, because the smaller font
/// has a smaller ascent. Centre each label's ascent box instead so the suffix
/// sits against the middle of the clock digits.
class CenteredTextRowLayout : public QLayout {
public:
    explicit CenteredTextRowLayout(int spacing) : m_spacing(spacing) {
        setContentsMargins(0, 0, 0, 0);
    }
    ~CenteredTextRowLayout() override {
        while (QLayoutItem *item = takeAt(0))
            delete item;
    }

    void addItem(QLayoutItem *item) override { m_items.append(item); }
    int count() const override { return m_items.size(); }
    QLayoutItem *itemAt(int index) const override { return m_items.value(index); }
    QLayoutItem *takeAt(int index) override {
        return index >= 0 && index < m_items.size() ? m_items.takeAt(index) : nullptr;
    }
    Qt::Orientations expandingDirections() const override { return {}; }

    QSize sizeHint() const override {
        QSize hint;
        for (int i = 0; i < m_items.size(); ++i) {
            const QSize item = m_items.at(i)->sizeHint();
            hint.setWidth(hint.width() + item.width() + (i > 0 ? m_spacing : 0));
            hint.setHeight(std::max(hint.height(), item.height()));
        }
        return hint;
    }
    QSize minimumSize() const override { return sizeHint(); }

    void setGeometry(const QRect &rect) override {
        QLayout::setGeometry(rect);
        if (m_items.isEmpty())
            return;
        const int contentTop = rect.y() + (rect.height() - sizeHint().height()) / 2;
        int maxAscent = 0;
        for (const QLayoutItem *item : m_items) {
            if (const QWidget *widget = item->widget())
                maxAscent = std::max(maxAscent, widget->fontMetrics().ascent());
        }
        int x = rect.x();
        for (QLayoutItem *item : m_items) {
            const QSize hint = item->sizeHint();
            const QWidget *widget = item->widget();
            const int ascent = widget ? widget->fontMetrics().ascent() : maxAscent;
            const int top = contentTop + (maxAscent - ascent) / 2;
            item->setGeometry(QRect(x, top, hint.width(), hint.height()));
            x += hint.width() + m_spacing;
        }
    }

private:
    QList<QLayoutItem *> m_items;
    int m_spacing;
};

struct ClockWidgets {
    QWidget *timeRow = nullptr;
    QWidget *dateRow = nullptr;
    QLabel *time = nullptr;
    QLabel *ampm = nullptr;
    QGridLayout *dateLayout = nullptr;
};

/// The config keeps Rust/GLib strftime formats (`%I:%M %p`, `%a %d %b`).
/// Qt's QDateTime::toString uses a different mini-language, so format with the
/// C library to preserve the documented schema.
///
/// GLib renders `%p` as uppercase `AM`/`PM` regardless of `LC_TIME`, while
/// glibc's strftime returns the locale's lowercase `am`/`pm` (en_GB). Emit the
/// GLib spelling ourselves so the clock matches the original bar.
QString formatLocalTime(const QString &format) {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    if (!localtime_r(&now, &local))
        return {};

    QString result;
    QString chunk;
    const auto flush = [&] {
        if (chunk.isEmpty())
            return;
        std::array<char, 512> buffer{};
        const QByteArray pattern = chunk.toUtf8();
        const std::size_t length =
            std::strftime(buffer.data(), buffer.size(), pattern.constData(), &local);
        if (length != 0)
            result += QString::fromUtf8(buffer.data(), static_cast<qsizetype>(length));
        chunk.clear();
    };

    for (qsizetype i = 0; i < format.size(); ++i) {
        if (format.at(i) == QLatin1Char('%') && i + 1 < format.size()) {
            const QChar directive = format.at(i + 1);
            if (directive == QLatin1Char('p')) {
                flush();
                result += local.tm_hour < 12 ? QStringLiteral("AM") : QStringLiteral("PM");
                ++i;
                continue;
            }
            chunk += format.at(i);
            chunk += directive;
            ++i;
            continue;
        }
        chunk += format.at(i);
    }
    flush();
    return result;
}

void setClockTime(QLabel *time, QLabel *ampm, const QString &format) {
    const QString text = formatLocalTime(format).trimmed();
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

void setClockDate(QGridLayout *layout, const QString &format) {
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            delete widget;
        delete item;
    }

    const QString text = formatLocalTime(format);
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
}

ClockWidgets buildClockWidgets(const std::optional<HeaderButton> &leftButton,
                               const std::optional<HeaderButton> &rightButton,
                               const std::optional<HeaderButton> &dateLeftButton,
                               const std::optional<HeaderButton> &dateRightButton,
                               const LiveConfig &liveConfig) {
    ClockWidgets clock;

    auto *time = panelLabel("clock-time", QStringLiteral("--:--"));
    time->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    auto *ampm = panelLabel("clock-ampm");
    ampm->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    auto *timeWidget = new QWidget;
    auto *timeLayout = new CenteredTextRowLayout(3);
    timeWidget->setLayout(timeLayout);
    timeLayout->addWidget(time);
    timeLayout->addWidget(ampm);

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
                    timeFormat, dateFormat] {
        setClockTime(time, ampm, timeFormat);
        setClockDate(dateLayout, dateFormat);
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
