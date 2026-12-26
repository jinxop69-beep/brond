// Volumen por aplicación con las API públicas de sesiones de audio de Windows (Core Audio), las mismas que usa el
// mezclador de volumen. No abre ningún flujo: no hay ni un byte de sonido en este archivo.
#include "media/level.h"
#include <windows.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <stdexcept>

namespace va {
namespace {
template <class T> class Ref {
public:
    Ref() = default;
    Ref(const Ref& o) : p_(o.p_) { if (p_) p_->AddRef(); }
    Ref(Ref&& o) noexcept : p_(std::exchange(o.p_, nullptr)) {}
    Ref& operator=(Ref o) noexcept { std::swap(p_, o.p_); return *this; }
    ~Ref() { if (p_) p_->Release(); }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
    T** out() { *this = Ref(); return &p_; }
    void** raw() { return reinterpret_cast<void**>(out()); }
    template <class U> Ref<U> as() const { Ref<U> r; if (p_) p_->QueryInterface(__uuidof(U), r.raw()); return r; }

private:
    T* p_ = nullptr;
};
void must(HRESULT hr) { if (FAILED(hr)) throw std::runtime_error("mezclador de Windows"); }

bool runs_as(DWORD pid, const std::wstring& exe) {
    if (!pid) return false;
    const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    wchar_t path[1024];
    DWORD n = 1024;
    const bool ok = QueryFullProcessImageNameW(h, 0, path, &n) != 0;
    CloseHandle(h);
    if (!ok) return false;
    const wchar_t* name = wcsrchr(path, L'\\');
    return _wcsicmp(name ? name + 1 : path, exe.c_str()) == 0;
}

std::string anonymous(const wchar_t* id) { // el identificador de Windows lleva la ruta del programa: solo se guarda su huella
    uint64_t h = 14695981039346656037ull;
    for (; id && *id; ++id) h = (h ^ uint16_t(*id)) * 1099511628211ull;
    char b[17];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(h));
    return b;
}

class Mixer final : public LevelBackend {
public:
    explicit Mixer(const wchar_t* exe) : exe_(exe) {
        must(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), devices_.raw()))) {
            CoUninitialize();
            throw std::runtime_error("mezclador de Windows");
        }
    }
    ~Mixer() override {
        found_.clear();
        devices_ = {};
        CoUninitialize();
    }
    std::vector<LevelSession> read(bool refresh) override {
        if (refresh) scan();
        std::vector<LevelSession> out;
        for (size_t i = 0; i < found_.size();) {
            LevelSession s;
            s.id = found_[i].id;
            AudioSessionState st{};
            if (FAILED(found_[i].control->GetState(&st)) || st == AudioSessionStateExpired || FAILED(found_[i].volume->GetMasterVolume(&s.now.volume))) {
                found_.erase(found_.begin() + std::ptrdiff_t(i)); // Spotify se ha cerrado o se ha quitado el dispositivo
                continue;
            }
            if (found_[i].channels) {
                must(found_[i].channel->GetChannelVolume(0, &s.now.left));
                must(found_[i].channel->GetChannelVolume(1, &s.now.right));
            }
            out.push_back(std::move(s));
            ++i;
        }
        return out;
    }
    void write(size_t i, const Levels& v) override {
        Session& s = found_.at(i);
        must(s.volume->SetMasterVolume(v.volume, nullptr));
        for (UINT32 c = 0; c < s.channels; ++c) { // estéreo y envolvente: los pares son de la izquierda; el centro y los graves no se tocan
            if (c == 2 || c == 3) continue;
            must(s.channel->SetChannelVolume(c, c % 2 ? v.right : v.left, nullptr));
        }
    }

private:
    struct Session {
        std::string id;
        Ref<IAudioSessionControl2> control;
        Ref<ISimpleAudioVolume> volume;
        Ref<IChannelAudioVolume> channel;
        UINT32 channels = 0; // 0: sin control por canal
    };
    void scan() {
        std::vector<Session> all;
        Ref<IMMDeviceCollection> list;
        UINT n = 0;
        must(devices_->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, list.out())); // Spotify puede sonar por otro que no sea el habitual
        must(list->GetCount(&n));
        for (UINT d = 0; d < n && d < 32; ++d) {
            Ref<IMMDevice> dev;
            Ref<IAudioSessionManager2> mgr;
            Ref<IAudioSessionEnumerator> it;
            int count = 0;
            if (FAILED(list->Item(d, dev.out())) || FAILED(dev->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, mgr.raw()))
                || FAILED(mgr->GetSessionEnumerator(it.out())) || FAILED(it->GetCount(&count))) continue;
            for (int i = 0; i < count; ++i) {
                Ref<IAudioSessionControl> c;
                if (FAILED(it->GetSession(i, c.out()))) continue;
                Session s;
                s.control = c.template as<IAudioSessionControl2>();
                DWORD pid = 0;
                AudioSessionState st{};
                if (!s.control || s.control->IsSystemSoundsSession() == S_OK || FAILED(s.control->GetProcessId(&pid)) || FAILED(s.control->GetState(&st))
                    || st == AudioSessionStateExpired || !runs_as(pid, exe_)) continue;
                s.volume = c.template as<ISimpleAudioVolume>();
                s.channel = c.template as<IChannelAudioVolume>();
                if (!s.volume) continue;
                if (!s.channel || FAILED(s.channel->GetChannelCount(&s.channels)) || s.channels < 2) s.channels = 0;
                LPWSTR id = nullptr;
                if (FAILED(s.control->GetSessionIdentifier(&id))) continue;
                s.id = anonymous(id);
                CoTaskMemFree(id);
                int twin = 0; // varias sesiones iguales: cada una con su apunte
                for (auto& o : all) twin += o.id.compare(0, 16, s.id) == 0;
                if (twin) s.id += "-" + std::to_string(twin);
                all.push_back(std::move(s));
            }
        }
        found_ = std::move(all);
    }
    std::wstring exe_;
    Ref<IMMDeviceEnumerator> devices_;
    std::vector<Session> found_;
};
} // namespace

std::unique_ptr<LevelBackend> make_mixer_backend(const wchar_t* exe) { return std::make_unique<Mixer>(exe); }
std::unique_ptr<LevelControl> make_system_level_control(std::filesystem::path note) {
    try { return std::make_unique<LevelWorker>([] { return make_mixer_backend(); }, std::move(note)); } catch (...) { return nullptr; }
}
} // namespace va
