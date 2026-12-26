// Control de Spotify mediante los controles multimedia del sistema (SMTC), la misma API
// pública que usan las teclas multimedia y el panel de Windows. Sin red, sin cuenta y sin audio.
#include "core/cover.h"
#include "core/text.h"
#include "media/media_control.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <windows.h>
#include <tlhelp32.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

namespace va {
namespace {
namespace mc = winrt::Windows::Media::Control;
using Mode = winrt::Windows::Media::MediaPlaybackAutoRepeatMode;
using Status = mc::GlobalSystemMediaTransportControlsSessionPlaybackStatus;

// Vive entero en el hilo de MediaWorker.
class Smtc final : public MediaBackend {
public:
    explicit Smtc(const std::atomic<bool>& quit) : quit_(quit) {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        try { mgr_ = wait(mc::GlobalSystemMediaTransportControlsSessionManager::RequestAsync()); }
        catch (...) { winrt::uninit_apartment(); throw; }
    }
    ~Smtc() override {
        art_ = nullptr;
        session_ = nullptr;
        mgr_ = nullptr;
        winrt::uninit_apartment();
    }
    // La miniatura que la propia aplicación entrega a Windows para mostrarla. No se guarda en disco.
    Cover cover() override {
        if (!art_) return nullptr;
        const auto stream = wait(art_.OpenReadAsync());
        const uint64_t size = stream ? stream.Size() : 0;
        if (!size || size > kMaxCover) return nullptr;
        winrt::Windows::Storage::Streams::DataReader in(stream);
        const uint32_t got = wait(in.LoadAsync(uint32_t(size)));
        std::vector<uint8_t> b(got);
        in.ReadBytes(b);
        return make_cover(std::move(b));
    }
    MediaStatus read() override {
        art_ = nullptr;
        session_ = spotify(mgr_);
        if (session_) return read(session_);
        const auto t = std::chrono::steady_clock::now();
        if (t >= next_scan_) { running_ = process_running(); next_scan_ = t + std::chrono::seconds(4); }
        MediaStatus r;
        r.running = running_;
        return r;
    }
    bool command(MediaCommand c, double v) override { // sobre la misma sesión que se acaba de leer
        if (!session_) return false;
        switch (c) {
        case MediaCommand::Play: return wait(session_.TryPlayAsync());
        case MediaCommand::Pause: return wait(session_.TryPauseAsync());
        case MediaCommand::Next: return wait(session_.TrySkipNextAsync());
        case MediaCommand::Prev: return wait(session_.TrySkipPreviousAsync());
        case MediaCommand::Shuffle: return wait(session_.TryChangeShuffleActiveAsync(v > 0));
        case MediaCommand::Repeat: return wait(session_.TryChangeAutoRepeatModeAsync(v == double(Repeat::One) ? Mode::Track : v == double(Repeat::List) ? Mode::List : Mode::None));
        case MediaCommand::Seek: return wait(session_.TryChangePlaybackPositionAsync(int64_t(v * 1e7) + start_)); // unidades de 100 ns
        }
        return false;
    }

private:
    // Espera acotada y que se rinde al cerrar: una llamada colgada no puede retener la salida del juego.
    template <class Op> auto wait(const Op& op) -> decltype(op.GetResults()) {
        for (int i = 0; i < 20; ++i) {
            const auto st = op.wait_for(std::chrono::milliseconds(100));
            if (st == winrt::Windows::Foundation::AsyncStatus::Completed) return op.GetResults();
            if (st != winrt::Windows::Foundation::AsyncStatus::Started || (quit_ && i >= 3)) break; // margen para la pausa de despedida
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
        const auto st = pb ? pb.PlaybackStatus() : Status::Closed;
        r.playing = st == Status::Playing;
        r.settled = st != Status::Changing && st != Status::Opened;
        if (const auto c = pb ? pb.Controls() : nullptr) {
            r.can_next = c.IsNextEnabled();
            r.can_prev = c.IsPreviousEnabled();
            r.can_shuffle = c.IsShuffleEnabled();
            r.can_repeat = c.IsRepeatEnabled();
            r.can_seek = c.IsPlaybackPositionEnabled();
        }
        if (pb) { // nulos si la aplicación no los publica
            if (const auto s = pb.IsShuffleActive()) r.shuffle = s.Value();
            if (const auto m = pb.AutoRepeatMode()) r.repeat = m.Value() == Mode::Track ? Repeat::One : m.Value() == Mode::List ? Repeat::List : Repeat::Off;
        }
        if (const auto p = wait(s.TryGetMediaPropertiesAsync())) {
            r.track.title = sanitize_utf8(winrt::to_string(p.Title()));
            r.track.artist = sanitize_utf8(winrt::to_string(p.Artist()));
            r.track.album = sanitize_utf8(winrt::to_string(p.AlbumTitle()));
            art_ = p.Thumbnail();
        }
        if (const auto t = s.GetTimelineProperties()) {
            start_ = t.StartTime().count();
            r.duration = std::chrono::duration<double>(t.EndTime() - t.StartTime()).count();
            r.position = std::chrono::duration<double>(t.Position() - t.StartTime()).count();
            if (r.playing && t.LastUpdatedTime().time_since_epoch().count() > 0)
                r.position += std::clamp(std::chrono::duration<double>(winrt::clock::now() - t.LastUpdatedTime()).count(), 0.0, 36000.0);
            if (r.duration > 0) r.position = std::clamp(r.position, 0.0, r.duration);
        }
        return r;
    }
    const std::atomic<bool>& quit_;
    mc::GlobalSystemMediaTransportControlsSessionManager mgr_{nullptr};
    mc::GlobalSystemMediaTransportControlsSession session_{nullptr};
    winrt::Windows::Storage::Streams::IRandomAccessStreamReference art_{nullptr};
    std::chrono::steady_clock::time_point next_scan_{};
    bool running_ = false;
    int64_t start_ = 0;
};
} // namespace

std::unique_ptr<MediaControl> make_system_media_control() {
    try { return std::make_unique<MediaWorker>([](const std::atomic<bool>& q) { return std::make_unique<Smtc>(q); }); } catch (...) { return nullptr; }
}
} // namespace va
