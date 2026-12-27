#include "core/config.h"
#include "core/text.h"
#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <locale>
#include <sstream>
#include <vector>

namespace va {
namespace fs = std::filesystem;

int parse_key(std::string_view raw) {
    std::string s = lower_ascii(trim(raw));
    if (s.empty() || s == "none" || s == "0") return 0;
    if (s.size() == 1 && ((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= '0' && s[0] <= '9')))
        return s[0] >= 'a' ? s[0] - 32 : s[0];
    if (s[0] == 'f' && s.size() <= 3) {
        int n = 0;
        auto r = std::from_chars(s.data() + 1, s.data() + s.size(), n);
        if (r.ec == std::errc() && r.ptr == s.data() + s.size() && n >= 1 && n <= 24) return 0x6F + n;
    }
    static const std::pair<const char*, int> names[] = {
        {"pageup", 0x21}, {"pagedown", 0x22}, {"end", 0x23}, {"home", 0x24}, {"insert", 0x2D}, {"delete", 0x2E},
        {"medianext", 0xB0}, {"mediaprev", 0xB1}, {"mediaplay", 0xB3},
        {"num+", 0x6B}, {"num-", 0x6D}, {"num*", 0x6A}};
    if (s.size() == 4 && s.compare(0, 3, "num") == 0 && s[3] >= '0' && s[3] <= '9') return 0x60 + s[3] - '0'; // teclado numérico
    for (auto& [n, v] : names)
        if (s == n) return v;
    return -1;
}

std::string key_name(int vk) {
    if (vk >= 0x70 && vk <= 0x87) return "F" + std::to_string(vk - 0x6F);
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, char(vk));
    if (vk >= 0x60 && vk <= 0x69) return "Num" + std::to_string(vk - 0x60);
    switch (vk) {
    case 0x6A: return "Num*";
    case 0x6B: return "Num+";
    case 0x6D: return "Num-";
    case 0x21: return "PageUp";
    case 0x22: return "PageDown";
    case 0x23: return "End";
    case 0x24: return "Home";
    case 0x2D: return "Insert";
    case 0x2E: return "Delete";
    case 0xB0: return "MediaNext";
    case 0xB1: return "MediaPrev";
    case 0xB3: return "MediaPlay";
    }
    return "none";
}

static constexpr const char* kMomentKeys[kMoments] = {"swimming", "conversations", "calls", "cutscenes", "combat", "menus", "loading", "character_switch", "engine_off"};
static constexpr const char* kRuleNames[] = {"keep", "duck", "mute"};

static constexpr std::pair<const char*, uint32_t> kPadNames[] = {{"LB", Pad::LB}, {"RB", Pad::RB}, {"Up", Pad::Up}, {"Down", Pad::Down}, {"Left", Pad::Left},
    {"Right", Pad::Right}, {"A", Pad::A}, {"B", Pad::B}, {"X", Pad::X}, {"Y", Pad::Y}};

int64_t parse_pad(std::string_view raw) {
    std::string s = lower_ascii(trim(raw));
    if (s.empty() || s == "none" || s == "0") return 0;
    uint32_t r = 0;
    for (size_t at = 0; at <= s.size();) {
        const size_t end = std::min(s.find('+', at), s.size());
        const std::string one = trim(std::string_view(s).substr(at, end - at));
        uint32_t b = 0;
        for (auto& [n, v] : kPadNames) if (one == lower_ascii(n)) b = v;
        if (!b) return -1;
        r |= b;
        at = end + 1;
    }
    return std::popcount(r) < 2 ? -1 : int64_t(r); // un botón suelto ya hace algo en el juego
}

std::string pad_name(uint32_t b) {
    std::string s;
    for (auto& [n, v] : kPadNames) if (b & v) s += (s.empty() ? "" : "+") + std::string(n);
    return s.empty() ? "none" : s;
}

int pad_chord(uint32_t held, uint32_t pressed, const uint32_t* c, int n) {
    int best = -1;
    for (int i = 0; i < n; ++i)
        if (c[i] && (held & c[i]) == c[i] && (pressed & c[i]) && (best < 0 || std::popcount(c[i]) > std::popcount(c[best]))) best = i;
    return best;
}

void Config::clamp() {
    const Config d;
    auto fix = [](float& v, float lo, float hi, float def) { v = std::isfinite(v) ? std::clamp(v, lo, hi) : def; };
    station_name = sanitize_utf8(station_name, 48);
    if (station_name.empty() || station_name == "Vice Audio") station_name = d.station_name;
    fix(volume, 0, 1, d.volume);
    fix(spotify_volume, 0.05f, 1, d.spotify_volume);
    crossfade_ms = std::clamp(crossfade_ms, 0, 8000);
    fix(min_distance, 0.5f, 50, d.min_distance);
    fix(max_distance, min_distance + 1, 300, d.max_distance);
    fix(closed_gain, 0, 1, d.closed_gain);
    fix(open_gain, 0, 1, d.open_gain);
    fix(closed_cutoff_hz, 100, 20000, d.closed_cutoff_hz);
    fix(open_cutoff_hz, 100, 20000, d.open_cutoff_hz);
    fix(duck_level, 0.05f, 0.9f, d.duck_level);
    fix(ui_scale, 0.6f, 2.0f, d.ui_scale);
    fix(ui_opacity, 0.3f, 1.0f, d.ui_opacity);
    fix(ui_auto_hide, 0, 120, d.ui_auto_hide);
    if (ui_auto_hide > 0) ui_auto_hide = std::max(ui_auto_hide, 3.0f);
    playlist = sanitize_utf8(playlist, 400);
    if (music_dir.size() >= 2 && music_dir.front() == '"' && music_dir.back() == '"') music_dir = music_dir.substr(1, music_dir.size() - 2);
}

Config Config::parse(std::string_view ini) {
    Config c;
    bool rules_known = false; // 0.6.3 o posterior
    int kept = 0;
    if (ini.substr(0, 3) == "\xEF\xBB\xBF") ini.remove_prefix(3);
    std::string section;
    while (!ini.empty()) {
        auto nl = ini.find('\n');
        std::string line = trim(ini.substr(0, nl));
        ini = nl == std::string_view::npos ? std::string_view{} : ini.substr(nl + 1);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') { section = lower_ascii(line.substr(1, line.find(']') - 1)); continue; }
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = section + "." + lower_ascii(trim(std::string_view(line).substr(0, eq)));
        const std::string val = trim(std::string_view(line).substr(eq + 1)), lv = lower_ascii(val);
        auto b = [&](bool& o) {
            if (lv == "1" || lv == "true" || lv == "yes" || lv == "on") o = true;
            else if (lv == "0" || lv == "false" || lv == "no" || lv == "off") o = false;
        };
        auto f = [&](float& o) { // independiente de la configuración regional
            std::istringstream is(val);
            is.imbue(std::locale::classic());
            float v;
            if (is >> v) o = v;
        };
        auto pad = [&](uint32_t& o) { if (const int64_t v = parse_pad(val); v >= 0) o = uint32_t(v); };
        auto k = [&](int& o) { if (int v = parse_key(val); v >= 0) o = v; };
        if (key == "radio.station_name") c.station_name = val;
        else if (key == "radio.active") b(c.active);
        else if (key == "radio.source") c.source = lv == "spotify" ? Source::Spotify : Source::Local;
        else if (key == "radio.volume") f(c.volume);
        else if (key == "radio.shuffle") b(c.shuffle);
        else if (key == "radio.repeat") c.repeat = lv == "one" ? Repeat::One : lv == "off" ? Repeat::Off : Repeat::List;
        else if (key == "radio.crossfade_ms") { float v = float(c.crossfade_ms); f(v); c.crossfade_ms = std::isfinite(v) ? int(std::clamp(v, 0.f, 8000.f)) : 0; }
        else if (key == "radio.music_dir") c.music_dir = val;
        else if (key == "radio.on_exit") c.exit_mode = lv == "pause" ? ExitMode::Pause : lv == "follow" ? ExitMode::Follow : ExitMode::World;
        else if (key == "radio.spotify") b(c.spotify_enabled);
        else if (key == "radio.spotify_volume") f(c.spotify_volume);
        else if (key == "spatial.spotify") b(c.spotify_world);
        else if (key == "spatial.room_echo") b(c.room_echo);
        else if (key == "radio.playlist") c.playlist = val;
        else if (key == "radio.missions") c.missions = lv == "always" ? MissionMode::Always : lv == "never" ? MissionMode::Never : lv == "duck" ? MissionMode::Duck : MissionMode::Auto;
        else if (key == "radio.headphones") c.output = lv == "on" ? Output::Ears : lv == "off" ? Output::Car : Output::Auto; // hasta 0.6.1
        else if (key == "radio.vehicles") c.per_car = lv != "always";
        else if (section == "vehicles") {
            CarNote n;
            unsigned who = 0; unsigned long long model = 0; int end = 0;
            const std::string name = key.substr(9);
            if (std::sscanf(name.c_str(), "0x%8x-0x%16llx%n", &who, &model, &end) == 2 && size_t(end) == name.size() && who && model) {
                n.who = who; n.model = model;
                n.choice = lv == "original" ? CarChoice::Original : lv == "local" ? CarChoice::Local : lv == "spotify" ? CarChoice::Spotify : CarChoice::None;
                if (n.choice != CarChoice::None && c.cars.size() < kCarNotes) c.cars.push_back(n);
            }
        }
        else if (key == "radio.output") c.output = lv == "headphones" ? Output::Ears : lv == "vehicle" ? Output::Car : lv == "phone" ? Output::Phone : Output::Auto;
        else if (key == "radio.swim_pause") { bool mute = true; b(mute); c.rule(Moment::Swim) = mute ? Rule::Mute : Rule::Keep; } // 0.3.0
        else if (section == "situations") {
            for (int i = 0; i < kMoments; ++i) if (key.compare(11, std::string::npos, kMomentKeys[i]) == 0)
                for (int r = 0; r < 3; ++r) if (lv == kRuleNames[r]) { c.rules[size_t(i)] = Rule(r); if (!r && (i == int(Moment::Talk) || i == int(Moment::Call))) ++kept; }
            if (key == "situations.duck_level") f(c.duck_level);
            if (key == "situations.defaults") rules_known = true;
        }
        else if (key == "radio.wheel_carrier") {
            uint32_t v = 0;
            if (lv.size() > 2 && lv[0] == '0' && lv[1] == 'x') std::from_chars(lv.data() + 2, lv.data() + lv.size(), v, 16);
            c.wheel_carrier = v;
        }
        else if (key == "radio.headphones_radio") b(c.phones_radio);
        else if (key == "radio.own_station") c.own_station = lv == "add" ? OwnStation::Add : lv == "replace" ? OwnStation::Replace : lv == "off" ? OwnStation::Off : OwnStation::Auto;
        else if (key == "radio.wheel_plays") c.wheel_spotify = lv != "last";
        else if (key == "spatial.enabled") b(c.spatial);
        else if (key == "spatial.doors_windows") b(c.use_doors_windows);
        else if (key == "spatial.min_distance") f(c.min_distance);
        else if (key == "spatial.max_distance") f(c.max_distance);
        else if (key == "spatial.closed_gain") f(c.closed_gain);
        else if (key == "spatial.open_gain") f(c.open_gain);
        else if (key == "spatial.closed_cutoff_hz") f(c.closed_cutoff_hz);
        else if (key == "spatial.open_cutoff_hz") f(c.open_cutoff_hz);
        else if (key == "spatial.cabin_sound") b(c.cabin_sound);
        else if (key == "ui.window") b(c.ui_window);
        else if (key == "ui.native_notices") b(c.native_notices);
        else if (key == "ui.scale") f(c.ui_scale);
        else if (key == "ui.opacity") f(c.ui_opacity);
        else if (key == "ui.animations") b(c.ui_animations);
        else if (key == "ui.popups") b(c.ui_popups);
        else if (key == "ui.phone_icon") b(c.phone_app);
        else if (key == "ui.phone_native") b(c.phone_native);
        else if (key == "ui.auto_hide") f(c.ui_auto_hide);
        else if (key == "interop.share") b(c.interop_share);
        else if (key == "interop.control") b(c.interop_control);
        else if (key == "input.menu") k(c.key_menu);
        else if (key == "input.toggle") k(c.key_toggle);
        else if (key == "input.next") k(c.key_next);
        else if (key == "input.prev") k(c.key_prev);
        else if (key == "input.headphones") k(c.key_ears);
        else if (key == "input.play") k(c.key_play);
        else if (key == "input.volume_up") k(c.key_volume_up);
        else if (key == "input.volume_down") k(c.key_volume_down);
        else if (key == "input.search") k(c.key_search);
        else if (key == "input.library") k(c.key_library);
        else if (key == "input.pad_menu") pad(c.pad_menu);
        else if (key == "input.pad_next") pad(c.pad_next);
        else if (key == "input.pad_prev") pad(c.pad_prev);
        else if (key == "input.pad_toggle") pad(c.pad_toggle);
        else if (key == "input.pad_play") pad(c.pad_play);
        else if (key == "input.pad_volume_up") pad(c.pad_volume_up);
        else if (key == "input.pad_volume_down") pad(c.pad_volume_down);
        else if (key == "input.pad_headphones") pad(c.pad_ears);
        else if (key == "input.gamepad") b(c.pad_enabled);
        else if (key == "input.gamepad_quick") b(c.pad_quick);
        else if (key == "input.gamepad_shortcuts") b(c.pad_shortcuts);
    }
    // Hasta 0.6.2 las dos venían en "sigue" y el archivo lo guardaba igual que una elección. Si las dos siguen así se pasan
    // a "baja" una sola vez; si el jugador tocó alguna, se respetan las dos.
    if (!rules_known && kept >= 2) { c.rule(Moment::Talk) = c.rule(Moment::Call) = Rule::Duck; c.duck_new = true; }
    c.clamp();
    return c;
}

std::string Config::serialize() const {
    std::ostringstream o;
    o.imbue(std::locale::classic());
    auto b = [](bool v) { return v ? "true" : "false"; };
    char carrier[16] = "none";
    if (wheel_carrier) std::snprintf(carrier, sizeof carrier, "0x%08X", unsigned(wheel_carrier));
    o << "; Vice Audio. El menu del juego reescribe este archivo.\n[radio]\n"
      << "station_name = " << station_name << "\nactive = " << b(active)
      << "\n; local | spotify\nsource = " << (source == Source::Spotify ? "spotify" : "local") << "\nvolume = " << volume
      << "\nshuffle = " << b(shuffle) << "\n; list | one | off\nrepeat = " << (repeat == Repeat::One ? "one" : repeat == Repeat::Off ? "off" : "list") << "\ncrossfade_ms = " << crossfade_ms
      << "\n; vacio = carpeta music junto a este archivo\nmusic_dir = " << music_dir
      << "\n; world: sigue sonando en el coche | pause | follow: te acompana\non_exit = "
      << (exit_mode == ExitMode::Pause ? "pause" : exit_mode == ExitMode::Follow ? "follow" : "world")
      << "\nspotify = " << b(spotify_enabled) << "\n; volumen de Spotify en el juego, de 0.05 a 1, sobre el que tenga en Windows\nspotify_volume = " << spotify_volume
      << "\n; lista elegida; vacio = toda la musica\nplaylist = " << playlist
      << "\n; auto: calla en cinematicas y cuando el guion controla la radio | always: toda la mision | duck: la baja | never\nmissions = "
      << (missions == MissionMode::Always ? "always" : missions == MissionMode::Never ? "never" : missions == MissionMode::Duck ? "duck" : "auto")
      << "\n; por donde suena. auto: el coche, o a pie los auriculares del personaje | headphones | vehicle | phone: su altavoz\noutput = "
      << (output == Output::Ears ? "headphones" : output == Output::Car ? "vehicle" : output == Output::Phone ? "phone" : "auto")
      << "\n; remember: cada vehiculo recuerda lo ultimo que oiste y los demas conservan su radio | always: Vice Audio en todos\nvehicles = " << (per_car ? "remember" : "always")
      << "\n; emisora original que enciende Vice Audio al sintonizarla, si no esta la propia (se elige en el menu). No la modifica\nwheel_carrier = " << carrier
      << "\n; al encender la radio del juego a pie, con auriculares, suena Vice Audio\nheadphones_radio = " << b(phones_radio)
      << "\n; emisora propia en la rueda. auto: la anade sin quitar ninguna y, si no puede, ocupa WKTT hasta reiniciar | add: solo anadir | replace: ocupa WKTT | off\nown_station = "
      << (own_station == OwnStation::Add ? "add" : own_station == OwnStation::Replace ? "replace" : own_station == OwnStation::Off ? "off" : "auto")
      << "\n; que suena al elegirla en la rueda: spotify | last: lo ultimo que sonaba\nwheel_plays = " << (wheel_spotify ? "spotify" : "last")
      << "\n\n[situations]\n; keep: sigue | duck: la baja | mute: calla\n";
    for (int i = 0; i < kMoments; ++i) o << kMomentKeys[i] << " = " << kRuleNames[int(rules[size_t(i)])] << "\n";
    o << "; los valores de fabrica de 0.6.3 ya estan puestos: no la quites\ndefaults = 2\n; volumen mientras la baja, de 0.05 a 0.9\nduck_level = " << duck_level
      << "\n\n[spatial]\nenabled = " << b(spatial) << "\ndoors_windows = " << b(use_doors_windows)
      << "\nmin_distance = " << min_distance << "\nmax_distance = " << max_distance << "\nclosed_gain = " << closed_gain
      << "\nopen_gain = " << open_gain << "\nclosed_cutoff_hz = " << closed_cutoff_hz << "\nopen_cutoff_hz = " << open_cutoff_hz
      << "\n; dentro del coche, lo que esta abierto quita graves\ncabin_sound = " << b(cabin_sound) << "\n; en un garaje, el coche resuena (musica local)\nroom_echo = " << b(room_echo)
      << "\n; Spotify situado en el mundo con el volumen por aplicacion de Windows; false = no se toca su volumen\nspotify = " << b(spotify_world)
      << "\n\n[ui]\n; ventana externa: no intercepta DirectX\nwindow = " << b(ui_window) << "\nnative_notices = " << b(native_notices)
      << "\nscale = " << ui_scale << "\nopacity = " << ui_opacity << "\nanimations = " << b(ui_animations)
      << "\n; avisos flotantes cuando el juego no puede ensenarlos; false = la ventana solo sale al abrir el menu\npopups = " << b(ui_popups)
      << "\n; icono de Vice Music en el movil del personaje. Con LMB 0.9.1 necesita VISE 1.1.0 o posterior\nphone_icon = " << b(phone_app)
      << "\n; EXPERIMENTAL: el icono abre un reproductor de dos o tres filas en la pantalla Ajustes del movil, sin ventana encima. No probado dentro del juego\nphone_native = " << b(phone_native)
      << "\n; segundos sin uso antes de cerrar el menu; 0 = nunca\nauto_hide = " << ui_auto_hide
      << "\n\n[interop]\n; otros mods del juego: share, pueden ver que suena | control, tambien pausarla, bajarla o mostrar su propia interfaz\nshare = " << b(interop_share)
      << "\ncontrol = " << b(interop_control)
      << "\n\n[input]\n; F1..F24, A..Z, 0..9, PageUp, PageDown, Home, End, Insert, Delete, MediaNext, MediaPrev, MediaPlay, none\nmenu = "
      << key_name(key_menu) << "\ntoggle = " << key_name(key_toggle) << "\nnext = " << key_name(key_next)
      << "\nprev = " << key_name(key_prev) << "\n; poner o quitar los auriculares a mano\nheadphones = " << key_name(key_ears) << "\nplay = " << key_name(key_play)
      << "\nvolume_up = " << key_name(key_volume_up) << "\nvolume_down = " << key_name(key_volume_down)
      << "\n; abren Vice Music en Buscar y en Biblioteca\nsearch = " << key_name(key_search) << "\nlibrary = " << key_name(key_library)
      << "\n\ngamepad = " << b(pad_enabled) << "\n; combinaciones de al menos dos: LB, RB, Up, Down, Left, Right, A, B, X, Y, none\npad_menu = " << pad_name(pad_menu)
      << "\n; mantener esa combinacion medio segundo enciende o apaga la emisora sin abrir el menu\ngamepad_quick = " << b(pad_quick)
      << "\n; las siguientes solo funcionan con gamepad_shortcuts = true\ngamepad_shortcuts = " << b(pad_shortcuts)
      << "\npad_next = " << pad_name(pad_next) << "\npad_prev = " << pad_name(pad_prev) << "\npad_toggle = " << pad_name(pad_toggle)
      << "\npad_play = " << pad_name(pad_play) << "\npad_volume_up = " << pad_name(pad_volume_up) << "\npad_volume_down = " << pad_name(pad_volume_down)
      << "\npad_headphones = " << pad_name(pad_ears) << "\n";
    if (!cars.empty()) o << "\n; lo ultimo que oiste en cada vehiculo: personaje-modelo. Se puede borrar entero\n[vehicles]\n";
    for (auto& n : cars) {
        char key[48];
        std::snprintf(key, sizeof key, "0x%08x-0x%016llx", unsigned(n.who), static_cast<unsigned long long>(n.model));
        o << key << " = " << (n.choice == CarChoice::Original ? "original" : n.choice == CarChoice::Local ? "local" : "spotify") << "\n";
    }
    return o.str();
}

bool Config::load(const fs::path& file, Config& out) {
    out = Config{};
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    std::string s(256 * 1024, '\0');
    in.read(s.data(), std::streamsize(s.size()));
    s.resize(size_t(in.gcount()));
    out = parse(s);
    return true;
}

bool Config::save(const fs::path& file) const {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    fs::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
        o << serialize();
        o.flush();
        if (!o) return false;
    }
    return replace_file(tmp, file);
}

} // namespace va
