#pragma once

#include "dsp/core/Realtime.h"

#include <atomic>
#include <memory>

namespace rig::engine
{
/// Passes a ready-made object to the audio thread, and the old one back, so the audio thread never frees memory.
template <typename T> class Handover
{
public:
    Handover() = default;
    ~Handover() // both threads are done by now
    {
        delete next_.load();
        delete old_.load();
        delete current_;
    }
    Handover(const Handover&) = delete;
    Handover& operator=(const Handover&) = delete;
    Handover(Handover&&) = delete;
    Handover& operator=(Handover&&) = delete;

    /// Message thread. Also call collect() now and then.
    void give(std::unique_ptr<T> object)
    {
        delete next_.exchange(object.release(), std::memory_order_acq_rel);
        collect();
    }
    void collect() { delete old_.exchange(nullptr, std::memory_order_acq_rel); }

    /// Audio thread.
    [[nodiscard]] bool waiting() const noexcept RIG_NONBLOCKING
    {
        return next_.load(std::memory_order_relaxed) != nullptr && old_.load(std::memory_order_acquire) == nullptr;
    }
    void take() noexcept RIG_NONBLOCKING
    {
        if (waiting())
        {
            T* fresh = next_.exchange(nullptr, std::memory_order_acq_rel);
            old_.store(current_, std::memory_order_release);
            current_ = fresh;
        }
    }
    [[nodiscard]] T* current() const noexcept RIG_NONBLOCKING { return current_; }

private:
    std::atomic<T*> next_{nullptr}, old_{nullptr};
    T* current_ = nullptr;
};
} // namespace rig::engine
