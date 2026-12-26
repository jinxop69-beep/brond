#pragma once
#include "core/types.h"
#include <filesystem>
#include <string_view>

namespace va {

struct Config {
    // [radio]
    std::string station_name = "Vice Audio";
    bool active = false; // la emisora estaba encendida al salir
    Source source = Source::Local;
    float volume = 0.8f;
    bool shuffle = true;
    int crossfade_ms = 900;
    std::string music_dir; // vacío: <datos>/music
    ExitMode exit_mode = ExitMode::World;
    bool spotify_enabled = true;
    // Experimental: ocupa un hueco de la rueda mediante la API gameui de VISE.
    bool wheel_station = false;

    // [spatial]
    bool spatial = true;
    bool use_doors_windows = true;
    float min_distance = 3.0f;
    float max_distance = 45.0f;
    float closed_gain = 0.38f;
    float open_gain = 0.85f;
    float closed_cutoff_hz = 480.0f;
    float open_cutoff_hz = 9000.0f;

    // [ui]
    bool ui_window = true;
    bool native_notices = true;
    float ui_scale = 1.0f;
    float ui_opacity = 0.86f;
    bool ui_animations = true;

    // [input] códigos de tecla virtual de Windows; 0 = sin asignar
    int key_menu = 0x75;   // F6
    int key_toggle = 0x72; // F3
    int key_next = 0;
    int key_prev = 0;
    bool pad_enabled = true;

    // Deja todos los valores dentro de rangos seguros.
    void clamp();
    static Config parse(std::string_view ini);
    std::string serialize() const;
    // false si el archivo no existe o no se puede leer (out queda por defecto).
    static bool load(const std::filesystem::path& file, Config& out);
    // Escritura atómica: temporal + rename.
    bool save(const std::filesystem::path& file) const;
};

int parse_key(std::string_view s);
std::string key_name(int vk);

} // namespace va
