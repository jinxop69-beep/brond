// Control de Spotify mediante los controles multimedia del sistema (SMTC), la misma API
// pública que usan las teclas multimedia y el panel de Windows. Sin red, sin cuenta y sin audio.
#include "core/text.h"
#include "media/media_control.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <windows.h>
#include <tlhelp32.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>

namespace va {
namespace {
namespace mc = winrt::Windows::Media::Control;
using Status = mc::GlobalSystemMediaTransportControlsSessionPlaybackStatus;

class Smtc final : public MediaControl {
public:
    Smtc() : thread_([this] { run(); }) {}
    ~Smtc() override {
        { std::lock_guard l(mu_); quit_ = true; }
        cv_.notify_all();
        thread_.join();
    }
    MediaStatus status() override { std::lock_guard l(mu_); return st_; }
    void send(MediaCommand c) override {
        { std::lock_guard l(mu_); if (cmds_.size() < 8) cmds_.push_back(c); }
        cv_.notify_all();
    }
    void set_enabled(bool on) override {
        { std::lock_guard l(mu_); if (enabled_ == on) return; enabled_ = on; }
        cv_.notify_all();
    }

private:
    // Espera acotada y que se rinde al cerrar: una llamada colgada no puede retener la salida del juego.
    template <class Op> auto wait(const Op& op) -> decltype(op.GetResults()) {
        for (int i = 0; i < 20; ++i) {
            const auto st = op.wait_for(std::chrono::milliseconds(100));
            if (st == winrt::Windows::Foundation::AsyncStatus::Completed) return op.GetResults();
            if (st != winrt::Windows::Foundation::AsyncStatus::Started || quit_) break;
        }
        op.Cancel();
        throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    }
    static bool process_running() {
        const HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (h == INVALID_HANDLE_VALUE) return false;
        PROCESSENTRY32W e{};
        e.dwSize = sizeof e;
        bool found = false;
        for (BOOL ok = Process32FirstW(h, &e); ok && !found; ok = Process32NextW(h, &e)) found = _wcsicmp(e.szExeFile, L"Spotify.exe") == 0;
        CloseHandle(h);
        return found;
    }
    static mc::GlobalSystemMediaTransportControlsSession spotify(const mc::GlobalSystemMediaTransportControlsSessionManager& m) {
        // Puede haber varias (la aplicación y una pestaña del navegador): gana la oficial y, a igualdad, la que suena.
        mc::GlobalSystemMediaTransportControlsSession best{nullptr};
        int score = 0;
        for (const auto& s : m.GetSessions()) {
            int v = spotify_match(winrt::to_string(s.SourceAppUserModelId())) * 2;
            if (!v) continue;
            if (const auto pb = s.GetPlaybackInfo(); pb && pb.PlaybackStatus() == Status::Playing) ++v;
            if (v > score) { score = v; best = s; }
        }
        return best;
    }
    MediaStatus read(const mc::GlobalSystemMediaTransportControlsSession& s) {
        MediaStatus r;
        r.available = r.running = true;
        const auto pb = s.GetPlaybackInfo();
        r.playing = pb && pb.PlaybackStatus() == Status::Playing;
        if (const auto c = pb ? pb.Controls() : nullptr) { r.can_next = c.IsNextEnabled(); r.can_prev = c.IsPreviousEnabled(); }
        if (const auto p = wait(s.TryGetMediaPropertiesAsync())) {
            r.track.title = sanitize_utf8(winrt::to_string(p.Title()));
            r.track.artist = sanitize_utf8(winrt::to_string(p.Artist()));
        }
        if (const auto t = s.GetTimelineProperties()) {
            r.duration = std::chrono::duration<double>(t.EndTime() - t.StartTime()).count();
            r.position = std::chrono::duration<double>(t.Position() - t.StartTime()).count();
            if (r.playing && t.LastUpdatedTime().time_since_epoch().count() > 0)
                r.position += std::clamp(std::chrono::duration<double>(winrt::clock::now() - t.LastUpdatedTime()).count(), 0.0, 36000.0);
            if (r.duration > 0) r.position = std::clamp(r.position, 0.0, r.duration);
        }
        return r;
    }
    void run() {
        try { winrt::init_apartment(winrt::apartment_type::multi_threaded); } catch (...) { return; }
        {
            mc::GlobalSystemMediaTransportControlsSessionManager mgr{nullptr};
            std::chrono::steady_clock::time_point next_scan{};
            bool running = false;
            uint32_t refused = 0;
            int fails = 0;
            std::unique_lock l(mu_);
            while (!quit_) {
                if (!enabled_ && cmds_.empty()) { st_ = {}; cv_.wait(l, [&] { return quit_ || enabled_ || !cmds_.empty(); }); continue; }
                const bool had = !cmds_.empty();
                const MediaCommand c = had ? cmds_.front() : MediaCommand::Play;
                if (had) cmds_.pop_front();
                l.unlock();
                MediaStatus now;
                bool failed = false, accepted = true;
                try {
                    if (!mgr) mgr = wait(mc::GlobalSystemMediaTransportControlsSessionManager::RequestAsync());
                    if (const auto s = spotify(mgr)) {
                        if (had) switch (c) {
                            case MediaCommand::Play: accepted = wait(s.TryPlayAsync()); break;
                            case MediaCommand::Pause: accepted = wait(s.TryPauseAsync()); break;
                            case MediaCommand::Next: accepted = wait(s.TrySkipNextAsync()); break;
                            case MediaCommand::Prev: accepted = wait(s.TrySkipPreviousAsync()); break;
                            }
                        if (!accepted) ++refused;
                        now = read(s);
                    }
                } catch (...) { mgr = nullptr; failed = true; } // Spotify cerrado a mitad, servicio reiniciado...
                if (!now.available && !failed) {
                    const auto t = std::chrono::steady_clock::now();
                    if (t >= next_scan) { running = process_running(); next_scan = t + std::chrono::seconds(4); }
                    now.running = running;
                }
                now.refused = refused;
                fails = failed ? fails + 1 : 0;
                l.lock();
                // Un fallo suelto no borra lo último que se sabía; tres seguidos, sí.
                if (!failed || fails >= 3) st_ = now;
                if (cmds_.empty()) cv_.wait_for(l, std::chrono::milliseconds(had ? 250 : st_.available ? 750 : 1500), [&] { return quit_ || !cmds_.empty(); });
            }
        }
        winrt::uninit_apartment();
    }

    std::mutex mu_;
    std::condition_variable cv_;
    MediaStatus st_;
    std::deque<MediaCommand> cmds_;
    bool enabled_ = false;
    std::atomic<bool> quit_{false};
    std::thread thread_;
};
} // namespace

std::unique_ptr<MediaControl> make_system_media_control() {
    try { return std::make_unique<Smtc>(); } catch (...) { return nullptr; }
}
} // namespace va
