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
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>

namespace va {
namespace {
namespace mc = winrt::Windows::Media::Control;
using Status = mc::GlobalSystemMediaTransportControlsSessionPlaybackStatus;

// Espera acotada: una llamada colgada no puede retener el cierre del juego.
template <class Op> auto wait(const Op& op) -> decltype(op.GetResults()) {
    if (op.wait_for(std::chrono::seconds(2)) != winrt::Windows::Foundation::AsyncStatus::Completed) {
        op.Cancel();
        throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    }
    return op.GetResults();
}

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
    static mc::GlobalSystemMediaTransportControlsSession spotify(const mc::GlobalSystemMediaTransportControlsSessionManager& m) {
        for (const auto& s : m.GetSessions()) // instalador: "Spotify.exe"; Store: "SpotifyAB.SpotifyMusic_...!Spotify"
            if (lower_ascii(winrt::to_string(s.SourceAppUserModelId())).find("spotify") != std::string::npos) return s;
        return nullptr;
    }
    static MediaStatus read(const mc::GlobalSystemMediaTransportControlsSession& s) {
        MediaStatus r;
        r.available = true;
        const auto pb = s.GetPlaybackInfo();
        r.playing = pb && pb.PlaybackStatus() == Status::Playing;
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
            std::unique_lock l(mu_);
            while (!quit_) {
                if (!enabled_ && cmds_.empty()) { st_ = {}; cv_.wait(l, [&] { return quit_ || enabled_ || !cmds_.empty(); }); continue; }
                const bool had = !cmds_.empty();
                const MediaCommand c = had ? cmds_.front() : MediaCommand::Play;
                if (had) cmds_.pop_front();
                l.unlock();
                MediaStatus now;
                try {
                    if (!mgr) mgr = wait(mc::GlobalSystemMediaTransportControlsSessionManager::RequestAsync());
                    if (const auto s = spotify(mgr)) {
                        if (had) switch (c) {
                            case MediaCommand::Play: wait(s.TryPlayAsync()); break;
                            case MediaCommand::Pause: wait(s.TryPauseAsync()); break;
                            case MediaCommand::Next: wait(s.TrySkipNextAsync()); break;
                            case MediaCommand::Prev: wait(s.TrySkipPreviousAsync()); break;
                            }
                        now = read(s);
                    }
                } catch (...) { mgr = nullptr; } // Spotify cerrado a mitad, servicio reiniciado...
                l.lock();
                st_ = now;
                if (cmds_.empty()) cv_.wait_for(l, std::chrono::milliseconds(had ? 250 : 750), [&] { return quit_ || !cmds_.empty(); });
            }
        }
        winrt::uninit_apartment();
    }

    std::mutex mu_;
    std::condition_variable cv_;
    MediaStatus st_;
    std::deque<MediaCommand> cmds_;
    bool enabled_ = false, quit_ = false;
    std::thread thread_;
};
} // namespace

std::unique_ptr<MediaControl> make_system_media_control() {
    try { return std::make_unique<Smtc>(); } catch (...) { return nullptr; }
}
} // namespace va
