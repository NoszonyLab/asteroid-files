// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPointer>

#include <functional>

// Work that may take long or, on a broken file system, for ever: each in a thread of its own,
// so that the app can go on and leave without it.
namespace Jobs {

using Done = std::function<void()>;

// Runs work in a thread, then what it returned in the thread of the app unless the owner is gone by then.
// False if too many are running.
bool run(QObject *owner, std::function<Done()> work);

// No more calls; waits a moment for the running ones. False if one is still running.
bool shutdown();

int running();

}
