#include "temp_sampler.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <utility>

#include <QMetaObject>

namespace xerotop {
namespace {

namespace fs = std::filesystem;

std::string readText(const fs::path &path) {
    std::ifstream file(path);
    if (!file)
        return {};
    std::ostringstream out;
    out << file.rdbuf();
    return out.str();
}

std::string trim(std::string text) {
    const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    text.erase(text.begin(), std::find_if(text.begin(), text.end(), notSpace));
    text.erase(std::find_if(text.rbegin(), text.rend(), notSpace).base(), text.end());
    return text;
}

std::optional<double> readValue(const std::string &path) {
    const std::string text = readText(path);
    if (text.empty())
        return std::nullopt;
    try {
        return std::stod(text);
    } catch (...) {
        return std::nullopt;
    }
}

fs::path hwmonNamed(const std::vector<std::string> &names) {
    for (const fs::path &dir : hwmonDirs()) {
        const std::string name = trim(readText(dir / "name"));
        if (std::find(names.begin(), names.end(), name) != names.end())
            return dir;
    }
    return {};
}

fs::path firstTempFile(const fs::path &dir) {
    for (int i = 1; i <= 8; ++i) {
        const fs::path path = dir / ("temp" + std::to_string(i) + "_input");
        if (fs::exists(path))
            return path;
    }
    return {};
}

fs::path findFanInput() {
    for (const fs::path &dir : hwmonDirs()) {
        for (int i = 1; i <= 8; ++i) {
            const fs::path path = dir / ("fan" + std::to_string(i) + "_input");
            const auto value = readValue(path.string());
            if (value && *value > 0.0)
                return path;
        }
    }
    return {};
}

} // namespace

TempSampler::TempSampler(TempRequest request, QObject *parent)
    : QObject(parent), m_request(std::move(request)) {
    m_thread = std::thread([this] { run(); });
}

TempSampler::~TempSampler() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

void TempSampler::setRequest(TempRequest request) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_request = std::move(request);
        m_dirty = true;
    }
    m_wake.notify_all();
}

std::vector<TempSampler::Resolved> TempSampler::resolve(const TempRequest &request) const {
    std::vector<Resolved> out;
    out.reserve(request.keys.size());
    for (const TempKey &key : request.keys) {
        const auto named = [](const std::vector<std::string> &names) -> Resolved {
            const fs::path file = firstTempFile(hwmonNamed(names));
            if (file.empty())
                return {};
            return {false, file.string(), SensorKind::Temp};
        };
        switch (key.kind) {
        case TempKey::Kind::Cpu:
            out.push_back(named({"k10temp", "coretemp", "zenpower"}));
            break;
        case TempKey::Kind::Gpu:
            out.push_back(named({"amdgpu", "radeon", "nouveau", "nvidia"}));
            break;
        case TempKey::Kind::Ssd:
            out.push_back(named({"nvme", "drivetemp"}));
            break;
        case TempKey::Kind::Fan: {
            const fs::path file = findFanInput();
            out.push_back(file.empty() ? Resolved{} : Resolved{false, file.string(), SensorKind::Fan});
            break;
        }
        case TempKey::Kind::Chip: {
            Resolved resolved;
            for (const fs::path &dir : hwmonDirs()) {
                if (trim(readText(dir / "name")) != key.chip)
                    continue;
                resolved = {false, (dir / (key.input + "_input")).string(), inputKind(key.input)};
                break;
            }
            out.push_back(resolved);
            break;
        }
        }
    }
    return out;
}

void TempSampler::run() {
    TempRequest request;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        request = m_request;
        m_dirty = false;
    }
    std::vector<Resolved> resolved = resolve(request);

    std::unique_lock<std::mutex> lock(m_mutex);
    while (!m_stop) {
        lock.unlock();
        QVector<double> snapshot;
        snapshot.reserve(static_cast<int>(resolved.size()));
        for (const Resolved &sensor : resolved) {
            if (sensor.missing) {
                snapshot.push_back(std::numeric_limits<double>::quiet_NaN());
                continue;
            }
            const auto value = readValue(sensor.path);
            const double scaled = !value ? std::numeric_limits<double>::quiet_NaN()
                                         : (sensor.kind == SensorKind::Fan ? *value : *value / 1000.0);
            snapshot.push_back(scaled);
        }
        QMetaObject::invokeMethod(
            this, [this, snapshot] { emit snapshotReady(snapshot); }, Qt::QueuedConnection);
        lock.lock();

        const auto interval =
            std::chrono::duration<double>(std::max(0.5, request.intervalS));
        m_wake.wait_for(lock, interval, [this] { return m_stop || m_dirty; });
        if (m_stop)
            break;
        if (m_dirty) {
            request = m_request;
            m_dirty = false;
            lock.unlock();
            resolved = resolve(request);
            lock.lock();
        }
    }
}

} // namespace xerotop
