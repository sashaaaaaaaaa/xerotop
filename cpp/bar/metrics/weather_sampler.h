// Weather via wttr.in (no API key, no subprocess). A background timer fetches
// on a slow cadence — or immediately when the config changes — and emits a
// parsed snapshot. Ported from src/weather.rs, using Qt Network.

#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QTimer>

class QNetworkReply;

namespace xerotop {

struct WeatherData {
    QString icon;      // Nerd Font weather glyph
    QString iconColor; // hex accent for the glyph (sun=yellow, etc.)
    QString temp;      // e.g. "+72°F"
    QString cond;      // e.g. "Partly cloudy"
    QString humidity;  // e.g. "45%"
    QString report;    // multi-line detail for the tooltip
    bool ok = false;
};

struct WeatherRequest {
    QString location; // empty = auto (wttr.in geolocates by IP)
    QString units = QStringLiteral("auto"); // "auto" | "c" | "f"
    double intervalMin = 30.0;

    bool operator==(const WeatherRequest &) const = default;
};

class WeatherSampler : public QObject {
    Q_OBJECT

public:
    explicit WeatherSampler(WeatherRequest request, QObject *parent = nullptr);

    /// Refetch immediately (e.g. when the location or units change).
    void setRequest(WeatherRequest request);

signals:
    void weatherReady(xerotop::WeatherData data);

private:
    void fetch();
    void finished(QNetworkReply *reply);
    void schedule(double minutes);

    static QString encodeLocation(const QString &location);
    static QString glyphFor(const QString &condition);
    static QString colorFor(const QString &condition);

    QNetworkAccessManager m_network;
    QTimer m_timer;
    QNetworkReply *m_reply = nullptr;
    WeatherRequest m_request;
    WeatherData m_last;
};

} // namespace xerotop

Q_DECLARE_METATYPE(xerotop::WeatherData)
