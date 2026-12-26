#pragma once
#include "core/types.h"
#include <memory>
#include <string_view>

namespace va {

enum class MediaCommand { Play, Pause, Next, Prev };

struct MediaStatus {
    bool available = false; // hay una sesión de Spotify
    bool running = false;   // la aplicación está abierta, aunque aún no tenga sesión
    bool can_next = true, can_prev = true; // Spotify lo permite ahora (anuncios, cuenta gratuita...)
    uint32_t refused = 0;   // aumenta cuando Spotify rechaza una orden
    bool playing = false;
    TrackInfo track;
    double position = 0, duration = 0;
};

// Cuánto se parece un identificador de sesión de Windows a la aplicación oficial:
// 2 = instalador o Microsoft Store, 1 = contiene "spotify", 0 = otra cosa.
int spotify_match(std::string_view app_id);

// Control remoto de otra aplicación. No recibe ni toca su audio.
class MediaControl {
public:
    virtual ~MediaControl() = default;
    virtual MediaStatus status() = 0;           // instantánea, no bloquea
    virtual void send(MediaCommand c) = 0;      // asíncrono
    virtual void set_enabled(bool on) = 0;      // en reposo no consulta nada
};

// Implementación con los controles multimedia de Windows; nullptr si no están disponibles.
std::unique_ptr<MediaControl> make_system_media_control();

} // namespace va
