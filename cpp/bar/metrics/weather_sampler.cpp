#include "weather_sampler.h"

#include <algorithm>

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStringList>
#include <QUrl>

namespace xerotop {
namespace {

constexpr int httpTimeoutMs = 10000;

} // namespace

WeatherSampler::WeatherSampler(WeatherRequest request, QObject *parent)
    : QObject(parent), m_request(std::move(request)) {
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &WeatherSampler::fetch);
    schedule(0.0);
}

void WeatherSampler::setRequest(WeatherRequest request) {
    if (request.location != m_request.location || request.units != m_request.units)
        m_last = {}; // another place/unit is not a fallback
    m_request = std::move(request);
    if (m_reply) {
        m_reply->abort();
        m_reply = nullptr;
    }
    schedule(0.0);
}

void WeatherSampler::schedule(double minutes) {
    m_timer.stop();
    if (minutes <= 0.0) {
        m_timer.start(0);
        return;
    }
    const auto ms = static_cast<int>(std::max(1.0, minutes) * 60.0 * 1000.0);
    m_timer.start(ms);
}

QString WeatherSampler::encodeLocation(const QString &location) {
    const QStringList words = location.trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QStringList encoded;
    encoded.reserve(words.size());
    for (const QString &word : words)
        encoded.push_back(QString::fromLatin1(QUrl::toPercentEncoding(word, "-._~")));
    return encoded.join(QLatin1Char('+'));
}

QString WeatherSampler::glyphFor(const QString &condition) {
    const QString c = condition.toLower();
    if (c.contains(QStringLiteral("thunder")) || c.contains(QStringLiteral("storm")))
        return QStringLiteral("\uE31D");
    if (c.contains(QStringLiteral("snow")) || c.contains(QStringLiteral("sleet")) ||
        c.contains(QStringLiteral("blizzard")) || c.contains(QStringLiteral("ice")))
        return QStringLiteral("\uE31A");
    if (c.contains(QStringLiteral("rain")) || c.contains(QStringLiteral("drizzle")) ||
        c.contains(QStringLiteral("shower")))
        return QStringLiteral("\uE318");
    if (c.contains(QStringLiteral("fog")) || c.contains(QStringLiteral("mist")) ||
        c.contains(QStringLiteral("haze")))
        return QStringLiteral("\uE313");
    if (c.contains(QStringLiteral("overcast")) || c.contains(QStringLiteral("cloud")))
        return QStringLiteral("\uE312");
    if (c.contains(QStringLiteral("clear")) || c.contains(QStringLiteral("sunny")) ||
        c.contains(QStringLiteral("sun")))
        return QStringLiteral("\uE30D");
    return QStringLiteral("\uE371");
}

QString WeatherSampler::colorFor(const QString &condition) {
    const QString c = condition.toLower();
    if (c.contains(QStringLiteral("thunder")) || c.contains(QStringLiteral("storm")))
        return QStringLiteral("#bb9af7");
    if (c.contains(QStringLiteral("snow")) || c.contains(QStringLiteral("sleet")) ||
        c.contains(QStringLiteral("blizzard")) || c.contains(QStringLiteral("ice")))
        return QStringLiteral("#e6f0ff");
    if (c.contains(QStringLiteral("rain")) || c.contains(QStringLiteral("drizzle")) ||
        c.contains(QStringLiteral("shower")))
        return QStringLiteral("#66ccff");
    if (c.contains(QStringLiteral("fog")) || c.contains(QStringLiteral("mist")) ||
        c.contains(QStringLiteral("haze")))
        return QStringLiteral("#9aa5b1");
    if (c.contains(QStringLiteral("overcast")) || c.contains(QStringLiteral("cloud")))
        return QStringLiteral("#c0caf5");
    if (c.contains(QStringLiteral("clear")) || c.contains(QStringLiteral("sunny")) ||
        c.contains(QStringLiteral("sun")))
        return QStringLiteral("#ffcc33");
    return QStringLiteral("#c0caf5");
}

void WeatherSampler::fetch() {
    const QString location = encodeLocation(m_request.location);
    QString unit;
    const QString units = m_request.units.toLower();
    if (units == QLatin1String("f"))
        unit = QStringLiteral("&u");
    else if (units == QLatin1String("c"))
        unit = QStringLiteral("&m");

    const QUrl url(QStringLiteral("https://wttr.in/%1?format=%C|%t|%l|%f|%h|%w%2")
                       .arg(location, unit));
    QNetworkRequest request(url);
    request.setTransferTimeout(httpTimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("xerotop-qt/0.1 (+https://xerotop.xeron.cc)"));

    QNetworkReply *reply = m_network.get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] { finished(reply); });
}

void WeatherSampler::finished(QNetworkReply *reply) {
    if (reply != m_reply) {
        reply->deleteLater();
        return;
    }
    m_reply = nullptr;

    WeatherData fetched;
    if (reply->error() == QNetworkReply::NoError) {
        const QString body = QString::fromUtf8(reply->readAll()).trimmed();
        if (!body.isEmpty() && !body.contains(QLatin1Char('<')) && body.size() <= 200) {
            const QStringList parts = body.split(QLatin1Char('|'));
            const auto field = [&parts](int index) {
                return index < parts.size() ? parts[index].trimmed() : QString();
            };
            const QString cond = field(0);
            const QString temp = field(1);
            const QString place = field(2);
            const QString feels = field(3);
            const QString humidity = field(4);
            const QString wind = field(5);
            if (!temp.isEmpty()) {
                QString report;
                if (!place.isEmpty())
                    report += place + QLatin1Char('\n');
                report += cond + QStringLiteral("  ") + temp;
                if (!feels.isEmpty())
                    report += QStringLiteral("  (feels ") + feels + QLatin1Char(')');
                if (!humidity.isEmpty() || !wind.isEmpty())
                    report += QStringLiteral("\n") + humidity + QStringLiteral("  \u00B7  ") + wind;
                fetched.icon = glyphFor(cond);
                fetched.iconColor = colorFor(cond);
                fetched.temp = temp;
                fetched.cond = cond;
                fetched.humidity = humidity;
                fetched.report = report;
                fetched.ok = true;
            }
        }
    }
    reply->deleteLater();

    // A transient failure keeps the last good reading instead of blanking.
    if (fetched.ok)
        m_last = fetched;
    emit weatherReady(m_last);

    schedule(m_request.intervalMin);
}

} // namespace xerotop
