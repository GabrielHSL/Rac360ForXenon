// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Threads on the PC: std::thread. The console options (hardware thread,
// priority) are hints here and ignored; hardware_thread() stays -1.

#include "rac/platform/thread.h"

#include <thread>

namespace rac::platform {

struct Thread::State {
    std::thread thread;
};

Thread::Thread() : m_state(std::make_unique<State>()) {}

std::unique_ptr<Thread> Thread::start(Entry entry, ThreadOptions, std::string* error) {
    (void)error;
    auto thread = std::unique_ptr<Thread>(new Thread());
    thread->m_state->thread = std::thread([entry = std::move(entry)] { entry(); });
    return thread;
}

Thread::~Thread() {
    if (m_state->thread.joinable()) {
        m_state->thread.join();
    }
}

void Thread::join() {
    if (m_state->thread.joinable()) {
        m_state->thread.join();
    }
}

bool Thread::joinable() const {
    return m_state->thread.joinable();
}

int Thread::hardware_thread() const {
    return -1;  // The PC has no hardware thread placement to report.
}

}  // namespace rac::platform
