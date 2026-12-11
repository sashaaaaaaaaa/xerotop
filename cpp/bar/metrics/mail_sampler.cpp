#include "mail_sampler.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>

#include <QMetaObject>

namespace xerotop {
namespace {

namespace fs = std::filesystem;

fs::path maildirPath(const std::string &dir) {
    const auto trimmed = [&dir] {
        const auto begin = dir.find_first_not_of(" \t\r\n");
        if (begin == std::string::npos)
            return std::string{};
        const auto end = dir.find_last_not_of(" \t\r\n");
        return dir.substr(begin, end - begin + 1);
    }();
    if (trimmed.empty()) {
        const char *home = std::getenv("HOME");
        return fs::path(home ? home : "") / ".maildir";
    }
    if (trimmed.rfind("~/", 0) == 0) {
        const char *home = std::getenv("HOME");
        return fs::path(home ? home : "") / trimmed.substr(2);
    }
    return fs::path(trimmed);
}

std::size_t countFiles(const fs::path &path) {
    std::error_code error;
    std::size_t count = 0;
    fs::directory_iterator it(path, error);
    if (error)
        return 0;
    for (const fs::directory_entry &entry : it) {
        std::error_code typeError;
        if (entry.is_regular_file(typeError) && !typeError)
            ++count;
    }
    return count;
}

MailCount sample(const std::string &dir) {
    const fs::path base = maildirPath(dir);
    std::error_code error;
    if (!fs::is_directory(base / "new", error))
        return {};
    const std::size_t unread = countFiles(base / "new");
    const std::size_t total = unread + countFiles(base / "cur");
    return {unread, total, true};
}

} // namespace

MailSampler::MailSampler(MailRequest request, QObject *parent)
    : QObject(parent), m_request(std::move(request)) {
    m_thread = std::thread([this] { run(); });
}

MailSampler::~MailSampler() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

void MailSampler::setRequest(MailRequest request) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_request = std::move(request);
        m_dirty = true;
    }
    m_wake.notify_all();
}

void MailSampler::run() {
    std::unique_lock<std::mutex> lock(m_mutex);
    MailRequest request = m_request;
    while (!m_stop) {
        lock.unlock();
        const MailCount count = sample(request.dir);
        QMetaObject::invokeMethod(
            this, [this, count] { emit countReady(count); }, Qt::QueuedConnection);
        lock.lock();

        const auto interval =
            std::chrono::duration<double>(std::max(1.0, request.intervalS));
        m_wake.wait_for(lock, interval, [this] { return m_stop || m_dirty; });
        if (m_stop)
            break;
        if (m_dirty) {
            request = m_request;
            m_dirty = false;
        }
    }
}

} // namespace xerotop
