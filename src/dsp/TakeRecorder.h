#pragma once

#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>

namespace temple {

// One writer (audio callback), one controller (UI). Allocate and save on the UI
// thread only. Capture the actual post-limiter stereo mix, including any live input.
class TakeRecorder {
public:
    static constexpr unsigned maxSeconds = 180;

    void start(unsigned sampleRate) {
        std::lock_guard lock(mutex_);
        if (recording_) return;
        buffer_.resize(static_cast<size_t>(sampleRate) * 2 * maxSeconds);
        samples_ = 0;
        full_ = false;
        recording_ = true;
    }

    void capture(const float* stereo, size_t frames) {
        if (!recording_) return;
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock || !recording_) return;
        size_t used = samples_.load();
        size_t count = std::min(frames * 2, buffer_.size() - used);
        std::copy_n(stereo, count, buffer_.data() + used);
        samples_ = used + count;
        full_ = (used + count == buffer_.size());
    }

    std::vector<float> finish() {
        std::lock_guard lock(mutex_);
        recording_ = false;
        full_ = false;
        buffer_.resize(samples_.exchange(0));
        return std::move(buffer_);
    }

    bool recording() const { return recording_; }
    bool full() const { return full_; }
    size_t frames() const { return samples_.load() / 2; }

private:
    std::mutex mutex_;
    std::vector<float> buffer_;
    std::atomic<size_t> samples_{0};
    std::atomic<bool> recording_{false}, full_{false};
};

} // namespace temple
