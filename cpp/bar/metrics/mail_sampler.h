// Maildir unread/total counts. `cur/` can hold tens of thousands of files, so
// counting runs on a worker thread and streams a snapshot to the UI thread.
// Ported from src/mail.rs.

#pragma once

#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <string>
#include <thread>

#include <QObject>

namespace xerotop {

struct MailCount {
    std::size_t unread = 0; // files in Maildir new/
    std::size_t total = 0;  // new + cur
    bool present = false;   // false -> no maildir, the panel hides
};

struct MailRequest {
    std::string dir; // empty -> ~/.maildir
    double intervalS = 15.0;
};

class MailSampler : public QObject {
    Q_OBJECT

public:
    explicit MailSampler(MailRequest request, QObject *parent = nullptr);
    ~MailSampler() override;

    void setRequest(MailRequest request);

signals:
    void countReady(xerotop::MailCount count);

private:
    void run();

    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stop = false;
    bool m_dirty = false;
    MailRequest m_request;
};

} // namespace xerotop

Q_DECLARE_METATYPE(xerotop::MailCount)
