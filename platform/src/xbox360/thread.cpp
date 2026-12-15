// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Threads on the Xbox 360: newlib's pthreads over the xsdk runtime, placed on
// one of the six hardware threads when asked (xsdk_thread_place) and given a
// priority when asked (xsdk_thread_set_priority).

#include "rac/platform/thread.h"

#include <pthread.h>

#include <atomic>

#include "xsdk/thread.h"

namespace rac::platform {
namespace {

struct Start {
    Thread::Entry entry;
    ThreadOptions options;
    std::atomic<int> hardware_thread{-1};
};

void* run(void* argument) {
    auto* start = static_cast<Start*>(argument);
    if (start->options.hardware_thread >= 0) {
        (void)xsdk_thread_place(XSDK_CURRENT_THREAD, static_cast<uint32_t>(start->options.hardware_thread));
    }
    if (start->options.priority != 0) {
        int previous = 0;
        (void)xsdk_thread_set_priority(XSDK_CURRENT_THREAD, start->options.priority, &previous);
    }
    start->hardware_thread = static_cast<int>(xsdk_thread_hardware_thread());
    start->entry();
    return nullptr;
}

}  // namespace

struct Thread::State {
    pthread_t thread{};
    Start* start = nullptr;
    bool joinable = false;
    int hardware_thread = -1;  // where it ran, kept after the start record is freed
};

Thread::Thread() : m_state(std::make_unique<State>()) {}

std::unique_ptr<Thread> Thread::start(Entry entry, ThreadOptions options, std::string* error) {
    auto thread = std::unique_ptr<Thread>(new Thread());
    auto* start = new Start{std::move(entry), options, {}};

    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    if (options.stack_bytes != 0) {
        (void)pthread_attr_setstacksize(&attributes, options.stack_bytes);
    }
    const int result = pthread_create(&thread->m_state->thread, &attributes, run, start);
    pthread_attr_destroy(&attributes);
    if (result != 0) {
        if (error != nullptr) {
            *error = "pthread_create failed";
        }
        delete start;
        return nullptr;
    }
    thread->m_state->start = start;
    thread->m_state->joinable = true;
    return thread;
}

Thread::~Thread() {
    join();
}

void Thread::join() {
    if (!m_state->joinable) {
        return;
    }
    (void)pthread_join(m_state->thread, nullptr);
    m_state->hardware_thread = m_state->start != nullptr ? m_state->start->hardware_thread.load() : -1;
    delete m_state->start;
    m_state->start = nullptr;
    m_state->joinable = false;
}

bool Thread::joinable() const {
    return m_state->joinable;
}

int Thread::hardware_thread() const {
    if (m_state->start != nullptr) {
        return m_state->start->hardware_thread.load();
    }
    return m_state->hardware_thread;
}

}  // namespace rac::platform
