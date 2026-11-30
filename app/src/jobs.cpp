// SPDX-License-Identifier: GPL-3.0-or-later
#include "jobs.h"

#include <QCoreApplication>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace Jobs {

namespace {

constexpr int Most = 12;

struct State
{
    std::mutex mutex;
    std::condition_variable changed;
    int running = 0;
    bool open = true;
};

// Never destroyed: a thread may outlive everything.
State &state()
{
    static State *s = new State;
    return *s;
}

}

bool run(QObject *owner, std::function<Done()> work)
{
    State &s = state();
    {
        const std::lock_guard<std::mutex> lock(s.mutex);
        if (!s.open || s.running >= Most)
            return false;
        ++s.running;
    }
    QPointer<QObject> guard(owner);
    try {
        std::thread([guard, work = std::move(work)]() mutable {
            State &s = state();
            Done done = work();
            work = nullptr;
            const std::lock_guard<std::mutex> lock(s.mutex);
            --s.running;
            if (s.open && qApp) {
                QMetaObject::invokeMethod(qApp, [guard, done = std::move(done)] {
                    if (guard && done)
                        done();
                }, Qt::QueuedConnection);
            }
            s.changed.notify_all();
        }).detach();
    } catch (const std::system_error &) {
        const std::lock_guard<std::mutex> lock(s.mutex);
        --s.running;
        return false;
    }
    return true;
}

bool shutdown()
{
    State &s = state();
    std::unique_lock<std::mutex> lock(s.mutex);
    s.open = false;
    return s.changed.wait_for(lock, std::chrono::seconds(1), [&s] { return s.running == 0; });
}

int running()
{
    State &s = state();
    const std::lock_guard<std::mutex> lock(s.mutex);
    return s.running;
}

}
