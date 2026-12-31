#pragma once

#include "engine/Music.h"

#include <atomic>
#include <string>
#include <vector>

struct pa_context;
struct pa_ext_stream_restore_info;
struct pa_stream;
struct pa_threaded_mainloop;

namespace rig::app::audio
{
/// Records what other programs play into our output and hands it to the guitar engine. Also makes the sound server
/// forget that programs belong to the card we hold: it would send them back there, where they freeze.
class MusicStream
{
public:
    MusicStream() = default;
    ~MusicStream();
    MusicStream(const MusicStream&) = delete;
    MusicStream& operator=(const MusicStream&) = delete;
    MusicStream(MusicStream&&) = delete;
    MusicStream& operator=(MusicStream&&) = delete;

    /// Names as the sound server knows them. The card's own output may be empty.
    void start(std::string ours, std::string cardSink, unsigned rate, engine::Music& music);
    void stop(); // programs belong to the card again
    [[nodiscard]] bool running() const noexcept { return running_.load(std::memory_order_acquire); }
    /// True once when programs may come, and after one started playing or was moved, or other speakers were chosen.
    [[nodiscard]] bool takeNews() noexcept { return news_.exchange(false, std::memory_order_acq_rel); }

private:
    struct Remembered; // where one program plays
    static void contextChanged(pa_context* context, void* self);
    static void streamChanged(pa_stream* stream, void* self);
    static void arrived(pa_stream* stream, std::size_t bytes, void* self);
    static void remembered(pa_context* context, const pa_ext_stream_restore_info* info, int end, void* self);
    [[nodiscard]] bool connect();
    void sendPrograms(const std::string& from, const std::string& to);

    std::string ours_, cardSink_;
    std::string from_, to_; // for the answer that is on its way
    int sending_ = 0;       // answers still to come
    unsigned rate_ = 48000;
    engine::Music* music_ = nullptr;
    pa_threaded_mainloop* loop_ = nullptr;
    pa_context* context_ = nullptr;
    pa_stream* record_ = nullptr;
    std::atomic<bool> running_{false}, news_{false};
};
} // namespace rig::app::audio
