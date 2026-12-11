// Background hwmon sampler. hwmon reads are slow hardware transactions (nvme
// ~11 ms, EC ~15 ms), so resolve each requested sensor to a concrete input file
// once, then read those files on a worker thread and deliver snapshots to the
// UI thread. Ported from src/metrics.rs `spawn_temps`.

#pragma once

#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <QObject>
#include <QVector>

#include "sensors.h"

namespace xerotop {

/// Which sensor a row wants. Named variants are auto-detected defaults; `Chip`
/// is an explicitly configured (chip, input) pair.
struct TempKey {
    enum class Kind { Cpu, Gpu, Ssd, Fan, Chip };

    Kind kind = Kind::Cpu;
    std::string chip;
    std::string input;
};

struct TempRequest {
    std::vector<TempKey> keys;
    double intervalS = 1.0;
};

class TempSampler : public QObject {
    Q_OBJECT

public:
    explicit TempSampler(TempRequest request, QObject *parent = nullptr);
    ~TempSampler() override;

    /// Re-resolve the sensors (e.g. after a config edit) and restart the cadence.
    void setRequest(TempRequest request);

signals:
    /// One value per requested key, in order; NaN means the reading is missing.
    void snapshotReady(QVector<double> values);

private:
    struct Resolved {
        bool missing = true;
        std::string path;
        SensorKind kind = SensorKind::Temp;
    };

    void run();
    std::vector<Resolved> resolve(const TempRequest &request) const;

    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stop = false;
    bool m_dirty = false;
    TempRequest m_request;
};

} // namespace xerotop
