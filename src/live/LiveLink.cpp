#include "live/LiveLink.h"
#include "core/Patch.h"

#ifdef _WIN32
#include <windows.h>
#include <sddl.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <set>

namespace temple {
using json = nlohmann::json;

namespace {
constexpr size_t kMaxMessage = 1 << 20;
constexpr size_t kMaxNotes = 512;
}

std::string livePipeName() {
    const char* custom = std::getenv("TEMPLE_LIVE_PIPE");
    return std::string("\\\\.\\pipe\\") + (custom && *custom ? custom : "ancient-temple-live");
}

std::string LiveServer::answer(const std::string& line) {
    std::unique_lock lock(mutex_);
    request_ = line;
    waiting_ = true;
    ready_ = false;
    answered_.wait_for(lock, std::chrono::seconds(4), [&] { return ready_ || !running_.load(); });
    waiting_ = false;
    if (!ready_) return R"({"ok":false,"error":"The app is busy. Try again."})";
    return reply_;
}

void LiveServer::poll(const Handler& handler) {
    if (!running_.load()) return;
    std::string line;
    {
        std::lock_guard lock(mutex_);
        if (!waiting_ || ready_) return;
        line = request_;
    }
    json reply;
    try {
        reply = handler(json::parse(line));
    } catch (const std::exception& e) {
        reply = {{"ok", false}, {"error", e.what()}};
    }
    std::lock_guard lock(mutex_);
    if (!waiting_ || request_ != line) return; // The client gave up meanwhile
    reply_ = reply.dump(-1, ' ', false, json::error_handler_t::replace);
    ready_ = true;
    answered_.notify_all();
}

#ifdef _WIN32
namespace {
// Finish an overlapped call, or cancel it on timeout or shutdown.
bool finish(HANDLE pipe, OVERLAPPED& io, HANDLE stop, DWORD timeoutMs, DWORD& bytes) {
    const HANDLE events[2] = {io.hEvent, stop};
    if (WaitForMultipleObjects(2, events, FALSE, timeoutMs) != WAIT_OBJECT_0) {
        CancelIoEx(pipe, &io);
        GetOverlappedResult(pipe, &io, &bytes, TRUE);
        return false;
    }
    return GetOverlappedResult(pipe, &io, &bytes, FALSE);
}
}

bool LiveServer::start() {
    if (running_.load()) return true;
    if (thread_.joinable()) thread_.join();
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stopEvent_) return false;
    running_.store(true);
    thread_ = std::thread([this] { serve(); });
    return true;
}

void LiveServer::stop() {
    if (stopEvent_) SetEvent(stopEvent_);
    {
        std::lock_guard lock(mutex_);
        running_.store(false);
        answered_.notify_all();
    }
    if (thread_.joinable()) thread_.join();
    if (stopEvent_) CloseHandle(stopEvent_);
    stopEvent_ = nullptr;
}

void LiveServer::serve() {
    // Full access for the owner of the pipe, nobody else.
    SECURITY_ATTRIBUTES access{sizeof(SECURITY_ATTRIBUTES), nullptr, FALSE};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorA("D:P(A;;GA;;;OW)", SDDL_REVISION_1,
                                                              &access.lpSecurityDescriptor, nullptr)) {
        running_.store(false);
        return;
    }
    // FIRST_PIPE_INSTANCE fails if another copy of the app already listens.
    HANDLE pipe = CreateNamedPipeA(livePipeName().c_str(),
                                   PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                   PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                                   1, 65536, 65536, 0, &access);
    LocalFree(access.lpSecurityDescriptor);
    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    while (pipe != INVALID_HANDLE_VALUE && event && running_.load()) {
        OVERLAPPED io{};
        io.hEvent = event;
        DWORD bytes = 0;
        ResetEvent(event);
        bool connected = ConnectNamedPipe(pipe, &io);
        if (!connected) {
            const DWORD error = GetLastError();
            connected = error == ERROR_PIPE_CONNECTED ||
                        (error == ERROR_IO_PENDING && finish(pipe, io, stopEvent_, INFINITE, bytes));
        }
        if (connected) {
            std::string line;
            char chunk[16384];
            while (line.size() < kMaxMessage && line.find('\n') == std::string::npos) {
                io = {};
                io.hEvent = event;
                ResetEvent(event);
                if (!ReadFile(pipe, chunk, sizeof(chunk), nullptr, &io) && GetLastError() != ERROR_IO_PENDING) break;
                if (!finish(pipe, io, stopEvent_, 3000, bytes) || !bytes) break;
                line.append(chunk, bytes);
            }
            if (const auto end = line.find('\n'); end != std::string::npos) {
                const std::string reply = answer(line.substr(0, end)) + "\n";
                io = {};
                io.hEvent = event;
                ResetEvent(event);
                if (WriteFile(pipe, reply.data(), static_cast<DWORD>(reply.size()), nullptr, &io) ||
                    GetLastError() == ERROR_IO_PENDING) {
                    // Wait until the client has read it all. It closes its end afterwards.
                    if (finish(pipe, io, stopEvent_, 3000, bytes)) {
                        io = {};
                        io.hEvent = event;
                        ResetEvent(event);
                        if (ReadFile(pipe, chunk, 1, nullptr, &io) || GetLastError() == ERROR_IO_PENDING)
                            finish(pipe, io, stopEvent_, 1000, bytes);
                    }
                }
            }
        } else if (running_.load()) {
            WaitForSingleObject(stopEvent_, 200);
        }
        DisconnectNamedPipe(pipe);
    }
    if (event) CloseHandle(event);
    if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe);
    running_.store(false);
}

json liveRequest(const json& request) {
    const std::string name = livePipeName();
    HANDLE pipe = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 20; ++attempt) {
        // SECURITY_IDENTIFICATION keeps a stranger's pipe from acting in our name.
        pipe = CreateFileA(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                           SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) break;
        if (GetLastError() == ERROR_PIPE_BUSY) WaitNamedPipeA(name.c_str(), 200);
        else if (GetLastError() == ERROR_FILE_NOT_FOUND && attempt < 3) Sleep(50); // Between two clients
        else break;
    }
    if (pipe == INVALID_HANDLE_VALUE)
        throw std::runtime_error("The temple app is not running, or its AI link is switched off. "
                                 "Start temple_app.exe and try again.");
    const std::string line = request.dump() + "\n";
    std::string reply;
    DWORD bytes = 0;
    bool ok = line.size() <= kMaxMessage && WriteFile(pipe, line.data(), static_cast<DWORD>(line.size()), &bytes, nullptr);
    char chunk[16384];
    while (ok && reply.find('\n') == std::string::npos && reply.size() < 4 * kMaxMessage) {
        ok = ReadFile(pipe, chunk, sizeof(chunk), &bytes, nullptr) && bytes;
        if (ok) reply.append(chunk, bytes);
    }
    CloseHandle(pipe);
    if (!ok) throw std::runtime_error("The temple app closed the connection.");
    return json::parse(reply);
}
#else
bool LiveServer::start() { return false; }
void LiveServer::stop() {}
void LiveServer::serve() {}
json liveRequest(const json&) { throw std::runtime_error("The live link needs Windows."); }
#endif

json handleLiveRequest(AudioEngine& engine, const json& request) {
    try {
        const std::string command = request.value("cmd", "");
        json reply = {{"ok", true}};
        if (command == "apply" || command == "load" || command == "surprise") {
            const json patch = command == "surprise"
                ? surprisePatch(engine.temple(), request.value("seed", 1u))
                : request.at("patch");
            if (command == "apply") applyPatch(engine, patch);
            else loadPatch(engine, patch);
            reply["patch"] = patch;
        } else if (command == "play") {
            const float bpm = request.value("bpm", engine.lab().bpm);
            const auto& events = request.at("events");
            if (!(bpm >= 20 && bpm <= 300)) throw std::invalid_argument("bpm must be between 20 and 300");
            if (!events.is_array() || events.empty() || events.size() > kMaxNotes)
                throw std::invalid_argument("Send 1 to 512 events, or use a loop in a patch for longer music");
            struct Note { int index; float velocity, delay; int touch; };
            std::vector<Note> notes;
            for (const auto& e : events) {
                if (!e.is_array() || e.size() < 3 || e.size() > 4 || !e[0].is_number() || !e[1].is_number_integer() || !e[2].is_number())
                    throw std::invalid_argument("Each event must be [beat, pillar_id, velocity] or [beat, pillar_id, velocity, touch]");
                const double beat = e[0], velocity = e[2];
                const int index = engine.temple().findPillarIndexById(e[1].get<int>());
                if (index < 0) throw std::invalid_argument("This hall has no pillar " + e[1].dump());
                if (!(beat >= 0 && beat * 60 / bpm <= 120)) throw std::invalid_argument("Events must fall within two minutes");
                if (!(velocity > 0 && velocity <= 1)) throw std::invalid_argument("velocity must be above 0 and at most 1");
                const int touch = e.size() == 4 ? touchFromJson(e[3], &engine.temple().pillars()[index], "Event touch") : 0;
                notes.push_back({index, static_cast<float>(velocity), static_cast<float>(beat * 60 / bpm), touch});
            }
            float last = 0;
            for (const auto& n : notes) {
                engine.strikePillarByIndex(n.index, n.velocity, n.delay, n.touch);
                last = std::max(last, n.delay);
            }
            reply["events"] = notes.size();
            reply["seconds"] = last;
        } else if (command == "stop") {
            engine.silenceAll();
        } else if (command != "status") {
            throw std::invalid_argument("Unknown command " + command);
        }
        if (command == "status") {
            const auto t = engine.snapshotTelemetry();
            std::vector<std::pair<float, int>> loud;
            for (size_t i = 0; i < t.pillarEnvelopes.size(); ++i)
                if (t.pillarEnvelopes[i] > .002f) loud.push_back({t.pillarEnvelopes[i], static_cast<int>(i)});
            std::sort(loud.rbegin(), loud.rend());
            json ringing = json::array();
            for (size_t i = 0; i < std::min<size_t>(8, loud.size()); ++i) {
                const auto& p = engine.temple().pillars()[loud[i].second];
                ringing.push_back({{"pillar", p.id}, {"hz", engine.pillarHz(p)}, {"instrument", instrumentTypeName(p.instrument)}});
                // Single blocks that sound, counted from the floor
                std::set<int> tiers;
                for (const auto& r : t.ringingTiers) if (r.pillar == loud[i].second && r.tier >= 0) tiers.insert(r.tier + 1);
                if (!tiers.empty()) ringing.back()["tiers"] = tiers;
            }
            static constexpr const char* kLoop[] = {"empty", "waiting", "recording", "playing"};
            reply["patch"] = patchToJson(engine);
            reply["now"] = {{"peak", std::max(t.masterPeakL, t.masterPeakR)}, {"lab_running", t.lab.running},
                            {"beat", t.lab.beat}, {"loop", kLoop[static_cast<int>(t.lab.loop)]},
                            {"loop_notes", t.lab.loopNotes}, {"loudest_pillars", ringing},
                            {"singing_hz", t.micVoiced ? json(t.detectedMicHz) : json(nullptr)}};
        }
        return reply;
    } catch (const std::exception& e) {
        return {{"ok", false}, {"error", e.what()}};
    }
}

} // namespace temple
