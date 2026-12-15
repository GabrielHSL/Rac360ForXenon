// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// Threads: a joinable thread with the options the console has and the PC does
// not (a hardware thread, a priority, a stack size). On the Xbox 360 the six
// hardware threads are the resource to place work on; on the PC the options
// are hints that are ignored.
//
// The game's own thread model (the EE's threads and semaphores) is the game
// layer's; this is what the platform gives it.

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace rac::platform {

// What a thread may ask of the platform. Defaults: whatever the platform does.
struct ThreadOptions {
    std::uint32_t stack_bytes = 0;  // 0: the platform's default.
    int hardware_thread = -1;      // 0..5 on the console; -1: any.
    int priority = 0;              // The console's -16..16, 0 default; ignored on the PC.
};

// One thread, started and then joined once.
class Thread {
public:
    using Entry = std::function<void()>;

    // Starts entry() on a new thread. Returns null, with the reason in
    // `error` (when given), if the thread could not start.
    static std::unique_ptr<Thread> start(Entry entry, ThreadOptions options = {}, std::string* error = nullptr);

    // Joins a thread still running, like join().
    ~Thread();
    Thread(const Thread&) = delete;
    Thread& operator=(const Thread&) = delete;

    // Waits for the thread to end. Only once.
    void join();

    // True until joined (or until join() returned).
    [[nodiscard]] bool joinable() const;

    // The hardware thread the thread runs on, as it reported when it started;
    // -1 when unknown (the PC) or before it started.
    [[nodiscard]] int hardware_thread() const;

private:
    Thread();
    struct State;
    std::unique_ptr<State> m_state;
};

}  // namespace rac::platform
