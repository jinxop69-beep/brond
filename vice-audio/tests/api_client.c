/* La interfaz para otros mods, usada como la usaria uno escrito en C: solo con la cabecera publica. */
#include <vice_music_api.h>
#include <string.h>

/* 0 si todo responde como dice la guia; si no, el numero del paso que falla. */
int client_steps(int on) {
    vice_music_client c = {0};
    vice_music_state_v1 s;
    int step = 0;
    memset(&s, 0, sizeof s);
    s.size = sizeof s;
    if (!vice_music_connect(&c)) return 1;
    if (c.api.version != VICE_MUSIC_API_VERSION || !c.api.mod_version || !c.api.mod_version[0]) step = 2;
    else if (c.api.get_state(&s) != VICE_MUSIC_OK || strcmp(s.station, "Vice Music")) step = 3;
    else if (on >= 0 && !!(s.flags & VICE_MUSIC_STATION_ON) != on) step = 4;
    else if (c.api.command("prueba", 99, 0) != VICE_MUSIC_BAD_ARGUMENT) step = 5;
    vice_music_disconnect(&c);
    return step;
}
int client_command(uint32_t command, double value) {
    vice_music_client c = {0};
    int r = -1;
    if (vice_music_connect(&c)) { r = c.api.command("prueba", command, value); vice_music_disconnect(&c); }
    return r;
}
/* Retiene el modulo mientras se descarga: debe responder NOT_RUNNING y no fallar. */
static vice_music_client held;
int client_hold(void) { return vice_music_connect(&held); }
int client_after_unload(void) {
    vice_music_state_v1 s;
    int r;
    memset(&s, 0, sizeof s);
    s.size = sizeof s;
    r = held.module ? held.api.get_state(&s) : -1;
    vice_music_disconnect(&held);
    return r;
}
