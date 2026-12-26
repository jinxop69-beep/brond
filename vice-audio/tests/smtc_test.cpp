// Prueba el control multimedia contra el SMTC real de Windows, sin Spotify: este mismo programa,
// copiado como Spotify.exe, hace de reproductor mudo que obedece los botones del sistema.
#include "core/cover.h"
#include "core/text.h"
#include "media/media_control.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>
#include <windows.h>
#include <systemmediatransportcontrolsinterop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

namespace wm = winrt::Windows::Media;
static constexpr wchar_t kClass[] = L"ViceAudioReproductorDePrueba";
enum : UINT { kSet = WM_APP + 1, kGet, kOrders, kShuffle, kRepeat, kSeek }; // poner estado, leer estado, órdenes recibidas

static wm::SystemMediaTransportControls smtc{nullptr};
static LRESULT CALLBACK player_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static int orders = 0;
    if (m == kSet) { smtc.PlaybackStatus(wm::MediaPlaybackStatus(w)); orders += int(l); return 0; }
    if (m == kGet) return LRESULT(smtc.PlaybackStatus());
    if (m == kOrders) return orders;
    if (m == kShuffle) { if (w) smtc.ShuffleEnabled(l != 0); return smtc.ShuffleEnabled(); }
    if (m == kRepeat) { if (w) smtc.AutoRepeatMode(wm::MediaPlaybackAutoRepeatMode(l)); return LRESULT(smtc.AutoRepeatMode()); }
    if (m == kSeek) { static LRESULT at = -1; if (w) at = l; return at; } // en segundos
    if (m == WM_DESTROY) PostQuitMessage(0);
    return DefWindowProcW(h, m, w, l);
}
static int player() {
    winrt::init_apartment();
    WNDCLASSW c{};
    c.lpfnWndProc = player_proc; c.lpszClassName = kClass; c.hInstance = GetModuleHandleW(nullptr);
    RegisterClassW(&c);
    const HWND h = CreateWindowW(kClass, kClass, WS_OVERLAPPEDWINDOW, 0, 0, 200, 100, nullptr, nullptr, c.hInstance, nullptr);
    const auto interop = winrt::get_activation_factory<wm::SystemMediaTransportControls, ISystemMediaTransportControlsInterop>();
    winrt::check_hresult(interop->GetForWindow(h, winrt::guid_of<wm::ISystemMediaTransportControls>(), winrt::put_abi(smtc)));
    smtc.IsEnabled(true); smtc.IsPlayEnabled(true); smtc.IsPauseEnabled(true); smtc.IsNextEnabled(true);
    smtc.ButtonPressed([h](auto&&, const wm::SystemMediaTransportControlsButtonPressedEventArgs& a) {
        if (a.Button() == wm::SystemMediaTransportControlsButton::Play) PostMessageW(h, kSet, WPARAM(wm::MediaPlaybackStatus::Playing), 1);
        if (a.Button() == wm::SystemMediaTransportControlsButton::Pause) PostMessageW(h, kSet, WPARAM(wm::MediaPlaybackStatus::Paused), 1);
    });
    smtc.ShuffleEnabledChangeRequested([h](auto&&, const wm::ShuffleEnabledChangeRequestedEventArgs& a) { PostMessageW(h, kShuffle, 1, a.RequestedShuffleEnabled()); });
    smtc.AutoRepeatModeChangeRequested([h](auto&&, const wm::AutoRepeatModeChangeRequestedEventArgs& a) { PostMessageW(h, kRepeat, 1, LPARAM(a.RequestedAutoRepeatMode())); });
    smtc.PlaybackPositionChangeRequested([h](auto&&, const wm::PlaybackPositionChangeRequestedEventArgs& a) {
        PostMessageW(h, kSeek, 1, LPARAM(std::chrono::duration_cast<std::chrono::seconds>(a.RequestedPlaybackPosition()).count()));
    });
    smtc.ShuffleEnabled(false);
    smtc.AutoRepeatMode(wm::MediaPlaybackAutoRepeatMode::None);
    wm::SystemMediaTransportControlsTimelineProperties line;
    line.EndTime(std::chrono::seconds(200)); line.MaxSeekTime(std::chrono::seconds(200)); line.Position(std::chrono::seconds(10));
    smtc.UpdateTimelineProperties(line);
    auto d = smtc.DisplayUpdater();
    d.Type(wm::MediaPlaybackType::Music);
    d.MusicProperties().Title(L"Tema de prueba");
    d.MusicProperties().Artist(L"Artista");
    d.MusicProperties().AlbumTitle(L"Disco de prueba");
    namespace ws = winrt::Windows::Storage::Streams;
    ws::InMemoryRandomAccessStream art;
    {
        static constexpr uint8_t png[] = {137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,32,0,0,0,32,8,2,0,0,0,252,24,237,163,0,0,0,42,73,68,65,84,120,218,99,176,189,211,66,83,196,48,106,193,168,5,163,22,140,90,48,106,193,168,5,163,22,140,90,48,106,193,168,5,163,22,12,21,11,0,123,0,116,91,73,126,13,23,0,0,0,0,73,69,78,68,174,66,96,130}; // 32 x 32, verde
        ws::DataWriter w(art);
        w.WriteBytes(png);
        w.StoreAsync().get();
        w.DetachStream();
        art.Seek(0);
    }
    d.Thumbnail(ws::RandomAccessStreamReference::CreateFromStream(art));
    d.Update();
    smtc.PlaybackStatus(wm::MediaPlaybackStatus::Paused);
    SetTimer(h, 1, 90000, [](HWND w, UINT, UINT_PTR, DWORD) { DestroyWindow(w); }); // nunca se queda huérfano
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
    return 0;
}

static int failures = 0;
#define CHECK(x) do { const bool ok = (x); std::printf("%s %s\n", ok ? "[ok]   " : "[FALLO]", #x); std::fflush(stdout); if (!ok) ++failures; } while (0)
static HWND window() { return FindWindowW(kClass, nullptr); }
static bool sounds() { return SendMessageW(window(), kGet, 0, 0) == LRESULT(wm::MediaPlaybackStatus::Playing); }
static int orders() { return int(SendMessageW(window(), kOrders, 0, 0)); }
static bool beat(va::MediaControl& c, va::MediaGoal g, const std::function<bool()>& f, int ms = 6000) {
    for (int t = 0; t < ms; t += 20) {
        c.set_goal(g, true);
        if (f()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}
static HANDLE launch(std::wstring exe) {
    exe = L"\"" + exe + L"\" --reproductor";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION p{};
    if (!CreateProcessW(nullptr, exe.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &p)) return nullptr;
    CloseHandle(p.hThread);
    for (int i = 0; i < 100 && !window(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    return p.hProcess;
}
static void close(HANDLE p) {
    PostMessageW(window(), WM_CLOSE, 0, 0);
    if (WaitForSingleObject(p, 5000) != WAIT_OBJECT_0) TerminateProcess(p, 1); // solo el que ha abierto esta prueba
    CloseHandle(p);
}

// Lo mismo sin el mod, para saber de quién es el fallo.
static void raw_thumbnail() {
    try {
        namespace wc = winrt::Windows::Media::Control;
        const auto m = wc::GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        for (const auto& s : m.GetSessions()) {
            const auto t = s.TryGetMediaPropertiesAsync().get().Thumbnail();
            std::printf("miniatura: %s\n", t ? "si" : "no");
            if (!t) continue;
            const auto r = t.OpenReadAsync().get();
            std::printf("tamano %llu, tipo %ls\n", static_cast<unsigned long long>(r.Size()), r.ContentType().c_str());
        }
    } catch (const winrt::hresult_error& e) { std::printf("error 0x%08X\n", unsigned(e.code())); }
}

int wmain(int argc, wchar_t** argv) {
    using G = va::MediaGoal;
    if (argc > 1 && std::wstring(argv[1]) == L"--reproductor") return player();
    SetConsoleOutputCP(CP_UTF8);
    std::wstring self(32768, L'\0');
    self.resize(GetModuleFileNameW(nullptr, self.data(), DWORD(self.size())));
    const std::wstring dir = self.substr(0, self.find_last_of(L'\\') + 1) + L"smtc", exe = dir + L"\\Spotify.exe";
    CreateDirectoryW(dir.c_str(), nullptr);
    if (!CopyFileW(self.c_str(), exe.c_str(), FALSE)) return 2;
    HANDLE p = launch(exe);
    if (!p || !window()) { std::puts("[FALLO] el reproductor de prueba no arranca"); return 1; }

    auto c = va::make_system_media_control();
    va::MediaStatus st;
    if (!beat(*c, G::Off, [&] { c->status(st); return st.available; }, 12000)) {
        std::printf("OMITIDA: este Windows no expone la sesion multimedia (fault=%d, running=%d)\n", int(st.fault), int(st.running));
        c.reset();
        close(p);
        return 77;
    }
    CHECK(st.track.title == "Tema de prueba" && st.track.artist == "Artista");
    CHECK(st.track.album == "Disco de prueba" && !st.cover);
    c->want_cover(true);
    CHECK(beat(*c, G::Off, [&] { c->status(st); return st.cover && va::cover_size(st.cover->data(), st.cover->size()).w == 32; }));
    if (!st.cover) raw_thumbnail();
    c->want_cover(false);
    CHECK(!st.playing && orders() == 0);                                  // mirar no ordena nada
    CHECK(beat(*c, G::Play, [] { return sounds(); }));
    CHECK(beat(*c, G::Play, [&] { c->status(st); return st.playing; }));
    CHECK(beat(*c, G::Hold, [] { return !sounds(); }));                   // carga o cinemática
    CHECK(beat(*c, G::Play, [] { return sounds(); }));
    CHECK(beat(*c, G::Play, [&] { c->status(st); return st.playing; }));
    CHECK(st.can_shuffle && st.can_repeat && st.can_seek);
    const auto ask = [&](va::MediaCommand k, double v, UINT m, LRESULT want) { c->ask(k, v); return beat(*c, G::Play, [&] { return SendMessageW(window(), m, 0, 0) == want; }); };
    CHECK(ask(va::MediaCommand::Shuffle, 1, kShuffle, 1));
    CHECK(beat(*c, G::Play, [&] { c->status(st); return st.shuffle; }));
    CHECK(ask(va::MediaCommand::Repeat, double(va::Repeat::One), kRepeat, LRESULT(wm::MediaPlaybackAutoRepeatMode::Track)));
    CHECK(ask(va::MediaCommand::Seek, 75, kSeek, 75));
    CHECK(sounds());
    for (int i = 0; i < 40 && sounds(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    CHECK(!sounds());                                                     // el juego deja de responder
    CHECK(beat(*c, G::Play, [] { return sounds(); }));
    beat(*c, G::Play, [] { return false; }, 1500);
    SendMessageW(window(), kSet, WPARAM(wm::MediaPlaybackStatus::Paused), 0); // el usuario pausa en la aplicación
    int n = orders();
    CHECK(beat(*c, G::Play, [&] { c->status(st); return st.user_paused; }));
    beat(*c, G::Hold, [] { return false; }, 1500);
    beat(*c, G::Play, [] { return false; }, 2500);
    CHECK(!sounds() && orders() == n);
    c->user_play(true);
    CHECK(beat(*c, G::Play, [] { return sounds(); }));
    beat(*c, G::Play, [] { return false; }, 1000);
    close(p);                                                             // se cierra y se vuelve a abrir
    CHECK(beat(*c, G::Play, [&] { c->status(st); return !st.available; }));
    p = launch(exe);
    CHECK(beat(*c, G::Play, [] { return sounds(); }, 10000));
    beat(*c, G::Play, [] { return false; }, 1000);
    const auto t0 = std::chrono::steady_clock::now();
    c.reset();                                                            // al descargar el mod, se calla lo que puso
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(2));
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    CHECK(!sounds());
    close(p);
    std::printf("smtc real: %d fallos\n", failures);
    return failures ? 1 : 0;
}
