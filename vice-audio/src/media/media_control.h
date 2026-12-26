#pragma once
#include "core/types.h"
#include <memory>

namespace va {

enum class MediaCommand { Play, Pause, Next, Prev };

struct MediaStatus {
    bool available = false; // hay una sesión de Spotify
    bool playing = false;
    TrackInfo track;
    double position = 0, duration = 0;
};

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
