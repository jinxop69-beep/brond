#include "media/media_control.h"
#include "core/text.h"

namespace va {
int spotify_match(std::string_view app_id) {
    const std::string s = lower_ascii(app_id);
    if (s == "spotify.exe" || s == "spotify") return 2;
    if (s.compare(0, 23, "spotifyab.spotifymusic_") == 0) return 2; // familia de paquete de la Store
    return s.find("spotify") != std::string::npos ? 1 : 0;
}
} // namespace va
