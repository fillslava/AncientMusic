#pragma once

#include "dsp/AudioEngine.h"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <nlohmann/json.hpp>
#include <string>
#include <thread>

namespace temple {

// Lets the MCP server reach the app that is playing right now. One JSON line in, one
// JSON line out, over a named pipe that only the same Windows user can open and that
// refuses other machines. Set TEMPLE_LIVE_PIPE to use another pipe name.
std::string livePipeName();

class LiveServer {
public:
    using Handler = std::function<nlohmann::json(const nlohmann::json&)>;
    ~LiveServer() { stop(); }

    bool start();
    void stop();
    bool running() const { return running_.load(); }
    // Call often from the thread that owns the engine. Requests wait for it.
    void poll(const Handler& handler);

private:
    void serve();
    std::string answer(const std::string& line);

    std::thread thread_;
    std::atomic<bool> running_{false};
    void* stopEvent_ = nullptr;
    std::mutex mutex_;
    std::condition_variable answered_;
    std::string request_, reply_;
    bool waiting_ = false, ready_ = false;
};

// Client side. Throws std::runtime_error when no app is listening.
nlohmann::json liveRequest(const nlohmann::json& request);

// The commands both sides speak: status, apply, load, surprise, play and stop.
// Returns {"ok":true,...} or {"ok":false,"error":"..."}.
nlohmann::json handleLiveRequest(AudioEngine& engine, const nlohmann::json& request);

} // namespace temple
