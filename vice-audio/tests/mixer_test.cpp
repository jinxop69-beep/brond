// Prueba el volumen por aplicación contra el mezclador real de Windows, sin Spotify: este mismo programa, copiado
// como Spotify.exe, toca un tono propio. El efecto se mide en el medidor de nivel del dispositivo.
#include "core/text.h"
#include "media/level.h"
#include "miniaudio.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>
#include <windows.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>

#ifdef __MINGW32__ // sus cabeceras la nombran sin definirla
interface IAudioMeterInformation : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPeakValue(float*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMeteringChannelCount(UINT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetChannelsPeakValues(UINT32, float*) = 0;
    virtual HRESULT STDMETHODCALLTYPE QueryHardwareSupport(DWORD*) = 0;
};
__CRT_UUID_DECL(IAudioMeterInformation, 0xC02216F6, 0x8C67, 0x4B5B, 0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64)
#endif
using namespace va;
static int failures = 0;
#define CHECK(x) do { const bool ok = (x); std::printf("%s %s\n", ok ? "[ok]   " : "[FALLO]", #x); std::fflush(stdout); if (!ok) ++failures; } while (0)
static void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

static int tone() {
    ma_device_config c = ma_device_config_init(ma_device_type_playback);
    c.playback.format = ma_format_f32; c.playback.channels = 2; c.sampleRate = 48000;
    c.dataCallback = [](ma_device*, void* out, const void*, ma_uint32 n) {
        static float phase = 0;
        for (ma_uint32 i = 0; i < n; ++i) { phase = std::fmod(phase + 0.0576f, 6.2831853f); static_cast<float*>(out)[i * 2] = static_cast<float*>(out)[i * 2 + 1] = 0.5f * std::sin(phase); }
    };
    ma_device d;
    if (ma_device_init(nullptr, &c, &d) != MA_SUCCESS) return 3;
    ma_device_start(&d);
    WaitForSingleObject(GetCurrentProcess(), 60000); // nunca se queda huérfano
    ma_device_uninit(&d);
    return 0;
}
static HANDLE launch(std::wstring exe, const std::wstring& args = L"--tono") {
    exe = L"\"" + exe + L"\" " + args;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION p{};
    if (!CreateProcessW(nullptr, exe.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &p)) return nullptr;
    CloseHandle(p.hThread);
    return p.hProcess;
}
static void close(HANDLE p) { TerminateProcess(p, 0); WaitForSingleObject(p, 5000); CloseHandle(p); } // solo el que ha abierto esta prueba

struct Heard { float l = 0, r = 0; };
static IAudioMeterInformation* meter = nullptr;
static Heard hear() { // máximo durante 300 ms
    Heard h;
    for (int i = 0; i < 15; ++i, nap(20)) {
        float v[16] = {};
        UINT n = 0;
        meter->GetMeteringChannelCount(&n);
        if (n < 2 || n > 16 || FAILED(meter->GetChannelsPeakValues(n, v))) continue;
        h.l = std::max(h.l, v[0]); h.r = std::max(h.r, v[1]);
    }
    return h;
}

// El mezclador real, menos las subidas de volumen: así se ve una vuelta rechazada con la sesión activa.
struct NoWayBack : LevelBackend {
    std::unique_ptr<LevelBackend> real = make_mixer_backend();
    std::vector<LevelSession> last;
    std::vector<LevelSession> read(bool r) override { return last = real->read(r); }
    void write(size_t i, const Levels& v) override { if (v.volume > last.at(i).now.volume + 0.001f) throw 1; real->write(i, v); }
};
static int cut(const wchar_t* note) { // el juego: atenúa, termina la atenuación y lo matan sin despedida
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    LevelWorker w([] { return std::make_unique<NoWayBack>(); }, note);
    for (int t = 0; t < 1500; t += 16) { w.set({0.25f, 0, 0.05f}, false); nap(16); }
    for (int t = 0; t < 30000; t += 16) { w.set({1, 0, 0.05f}, false); nap(16); }
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc > 1 && std::wstring(argv[1]) == L"--tono") return tone();
    if (argc > 2 && std::wstring(argv[1]) == L"--corte") return cut(argv[2]);
    SetConsoleOutputCP(CP_UTF8);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = nullptr;
    IMMDevice* dev = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&en)))
        || FAILED(en->GetDefaultAudioEndpoint(eRender, eMultimedia, &dev))
        || FAILED(dev->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&meter)))) {
        std::puts("OMITIDA: este Windows no tiene salida de audio");
        return 77;
    }
    std::wstring self(32768, L'\0');
    self.resize(GetModuleFileNameW(nullptr, self.data(), DWORD(self.size())));
    const std::filesystem::path dir = std::filesystem::path(self).parent_path() / "mezclador", exe = dir / "Spotify.exe", other = dir / "Otra.exe", note = dir / "nota.txt";
    std::filesystem::create_directories(dir);
    std::error_code ec;
    std::filesystem::remove(note, ec);
    CopyFileW(self.c_str(), exe.c_str(), FALSE);
    CopyFileW(self.c_str(), other.c_str(), FALSE);
    HANDLE p = launch(exe.wstring()), q = nullptr;
    nap(1500);
    const auto mix = make_mixer_backend();
    auto all = mix->read(true);
    if (all.size() != 1) { std::printf("[FALLO] sesiones: %zu\n", all.size()); close(p); return 1; }
    const auto now = [&] { all = mix->read(false); return all.empty() ? Levels{-1, -1, -1} : all[0].now; };
    const auto near_ = [](float a, float b) { return std::fabs(a - b) < 0.02f; };
    mix->write(0, {0.8f, 1, 1}); // lo que tenía puesto el usuario
    nap(200);
    const Heard full = hear();
    std::printf("nivel normal %.3f %.3f\n", full.l, full.r);
    CHECK(full.l > 0.05f && full.r > 0.05f);
    {
        LevelWorker w([] { return make_mixer_backend(); }, note);
        const auto run = [&](LevelGoal g, int ms, bool fresh = false) { for (int t = 0; t < ms; t += 16) { w.set(g, fresh); fresh = false; nap(16); } };
        run({1, 0, 0.08f}, 600);
        CHECK(w.ready() && near_(now().volume, 0.8f) && !std::filesystem::exists(note)); // como lo tenía: nada que apuntar
        run({0.25f, 0, 0.08f}, 2500); // el medidor de Windows baja despacio
        CHECK(near_(now().volume, 0.2f) && std::filesystem::exists(note));
        const Heard far_ = hear();
        std::printf("lejos %.3f %.3f\n", far_.l, far_.r);
        run({0.25f, 0, 0.08f}, 50);
        CHECK(far_.l < full.l * 0.4f && far_.l > 0.005f);
        run({1, 0.7f, 0.08f}, 2500);
        const Heard right = hear();
        std::printf("a la derecha %.3f %.3f\n", right.l, right.r);
        CHECK(right.r > full.r * 0.8f && right.l < right.r * 0.5f);
        q = launch(other.wstring()); // otro programa no se toca
        nap(1200);
        run({0.1f, 0, 0.05f}, 2600);
        CHECK(near_(now().volume, 0.08f));
        const auto third = make_mixer_backend(L"Otra.exe")->read(true);
        CHECK(third.size() == 1 && third[0].now.volume == 1 && third[0].now.left == 1);
        close(q);
        const auto cpu = [] { FILETIME a, b, k, u; GetThreadTimes(GetCurrentThread(), &a, &b, &k, &u); GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
            return (double(k.dwLowDateTime) + double(u.dwLowDateTime)) / 1e7; };
        const double c0 = cpu();
        for (int i = 0; i < 125; ++i) { w.set({0.5f + 0.4f * std::sin(float(i) / 9), 0.5f * std::sin(float(i) / 7), 0.08f}, false); nap(16); }
        std::printf("dos segundos en movimiento: %.1f ms de procesador\n", (cpu() - c0) * 1000);
        run({1, 0, 0.05f}, 700);
        mix->write(0, {0.6f, 1, 1}); // el usuario lo mueve en el mezclador
        run({1, 0, 0.05f}, 2200);
        run({0.5f, 0, 0.05f}, 700);
        CHECK(near_(now().volume, 0.3f));
        nap(2000); // el juego deja de responder: se devuelve
        CHECK(near_(now().volume, 0.6f));
        run({0.5f, -0.5f, 0.05f}, 700);
        CHECK(near_(now().volume, 0.3f) && now().right < 0.9f);
    }
    CHECK(near_(now().volume, 0.6f) && now().left == 1 && now().right == 1 && !std::filesystem::exists(note));

    { // del todo a un lado y de vuelta: Windows no admite volúmenes ni una pizca por debajo de cero
        LevelWorker w([] { return make_mixer_backend(); }, note);
        for (float side : {1.0f, -1.0f}) {
            for (int t = 0; t < 900; t += 16) { w.set({0.5f, side, 0.05f}, false); nap(16); }
            const Levels n = now(); CHECK(near_(n.volume, 0.3f) && near_(side > 0 ? n.left : n.right, 0) && near_(side > 0 ? n.right : n.left, 1));
        }
        for (int t = 0; t < 900; t += 16) { w.set({1, 0, 0.05f}, false); nap(16); }
        const Levels n = now(); CHECK(near_(n.volume, 0.6f) && near_(n.left, 1) && near_(n.right, 1) && !std::filesystem::exists(note));
    }
    { // 80 %, atenuado al 20 %, vuelta rechazada con la sesión activa y proceso terminado de golpe
        mix->write(0, {0.8f, 1, 1});
        const HANDLE g = launch(self, L"--corte \"" + note.wstring() + L"\"");
        CHECK(g != nullptr);
        nap(4000);
        const Levels low = now();
        std::printf("con la vuelta rechazada: %.2f\n", low.volume);
        CHECK(near_(low.volume, 0.2f) && std::filesystem::exists(note));
        close(g);
        CHECK(near_(now().volume, 0.2f) && std::filesystem::exists(note));
        { LevelWorker w([] { return make_mixer_backend(); }, note); nap(1500); } // el siguiente arranque del juego
        CHECK(near_(now().volume, 0.8f) && now().left == 1 && !std::filesystem::exists(note));
        mix->write(0, {0.6f, 1, 1});
    }
    { // cierre inesperado: el apunte queda y el volumen también
        LevelKeeper k;
        const auto s = mix->read(true);
        const auto v = k.step(s[0].id, s[0].now, 0.1f, 0);
        std::FILE* f = _wfopen(note.c_str(), L"wb");
        const std::string t = k.note();
        std::fwrite(t.data(), 1, t.size(), f);
        std::fclose(f);
        CHECK(t.find("Spotify") == std::string::npos && t.find('\\') == std::string::npos);
        mix->write(0, *v);
        close(p);
        nap(500);
        p = launch(exe.wstring());
        nap(1500);
        all = mix->read(true);
        std::printf("Windows recuerda %.2f al volver a abrir\n", all.empty() ? -1.f : all[0].now.volume);
        CHECK(all.size() == 1 && restore_levels(*mix, note) && near_(now().volume, 0.6f) && !std::filesystem::exists(note));
    }
    mix->write(0, {1, 1, 1});
    close(p);
    std::printf("mezclador real: %d fallos\n", failures);
    return failures ? 1 : 0;
}
