/* Interfaz de Vice Music para otros mods, version 1. C y C++; solo necesita windows.h.
 * Este archivo se puede copiar en cualquier mod para usar la interfaz. Guia: docs/API.md
 *
 *   vice_music_client vm = {0};
 *   if (vice_music_connect(&vm)) {
 *       vice_music_state_v1 s = {0};
 *       s.size = sizeof s;
 *       if (vm.api.get_state(&s) == VICE_MUSIC_OK && (s.flags & VICE_MUSIC_PLAYING)) { ... s.title ... }
 *       vice_music_disconnect(&vm);
 *   }
 *
 * Todas las funciones valen desde cualquier hilo, no esperan al juego y no lanzan excepciones.
 * No hay acceso al sonido: ni al de Spotify ni al local. */
#ifndef VICE_MUSIC_API_H
#define VICE_MUSIC_API_H
#include <stdint.h>

#ifdef _WIN32
#define VICE_MUSIC_CALL __cdecl
#else
#define VICE_MUSIC_CALL
#endif
#ifdef __cplusplus
extern "C" {
#endif

#define VICE_MUSIC_API_VERSION 1u

/* Respuestas */
#define VICE_MUSIC_OK 0            /* en command: aceptada; se cumple en el siguiente fotograma */
#define VICE_MUSIC_NOT_RUNNING 1   /* cerrado o recargandose: vuelve a conectar */
#define VICE_MUSIC_DENIED 2        /* el jugador lo ha desactivado en [interop] */
#define VICE_MUSIC_UNAVAILABLE 3   /* ahora no se puede: mira "can" */
#define VICE_MUSIC_BAD_ARGUMENT 4
#define VICE_MUSIC_BUSY 5          /* demasiadas peticiones pendientes */
#define VICE_MUSIC_BAD_VERSION 6

/* vice_music_state_v1.flags */
#define VICE_MUSIC_STATION_ON 0x001u   /* la emisora esta encendida */
#define VICE_MUSIC_PLAYING 0x002u      /* la fuente esta sonando */
#define VICE_MUSIC_PAUSED_BY_USER 0x004u
#define VICE_MUSIC_IN_VEHICLE 0x008u
#define VICE_MUSIC_HEADPHONES 0x010u   /* el personaje lleva auriculares */
#define VICE_MUSIC_UI_OPEN 0x020u
#define VICE_MUSIC_UI_HOSTED 0x040u    /* otro mod muestra la interfaz (host_ui) */
#define VICE_MUSIC_YIELDING 0x080u     /* espera: una mision, o la radio original de este vehiculo */
#define VICE_MUSIC_BLOCKED 0x100u      /* otro mod de radio impide encenderla */
#define VICE_MUSIC_GAME_STOPPED 0x200u /* el juego no avanza: menu de pausa o carga. El resto es lo ultimo que se supo */
#define VICE_MUSIC_QUIETED 0x400u      /* algun mod ha pedido bajarla (quiet) */

/* vice_music_state_v1.source */
#define VICE_MUSIC_LOCAL 0u
#define VICE_MUSIC_SPOTIFY 1u          /* la aplicacion oficial, controlada desde Windows */

/* vice_music_state_v1.route: por donde se oye */
#define VICE_MUSIC_SILENT 0u
#define VICE_MUSIC_CABIN 1u            /* dentro del coche */
#define VICE_MUSIC_EARS 2u             /* auriculares, o "te acompana" */
#define VICE_MUSIC_WORLD 3u            /* desde el coche, oida desde fuera */

/* Ordenes. En "can", el bit 1u << orden dice si ahora mismo se puede. */
#define VICE_MUSIC_PLAY 0u
#define VICE_MUSIC_PAUSE 1u
#define VICE_MUSIC_NEXT 2u
#define VICE_MUSIC_PREVIOUS 3u
#define VICE_MUSIC_SET_STATION 4u      /* value: 1 encender, 0 apagar */
#define VICE_MUSIC_SET_VOLUME 5u       /* value: de 0 a 1 (con Spotify, desde 0.05) */
#define VICE_MUSIC_SET_SOURCE 6u       /* value: VICE_MUSIC_LOCAL o VICE_MUSIC_SPOTIFY */
#define VICE_MUSIC_SEEK 7u             /* value: segundos */
#define VICE_MUSIC_OPEN_UI 8u
#define VICE_MUSIC_CLOSE_UI 9u

typedef struct vice_music_state_v1 {
    uint32_t size;          /* lo pone quien llama: sizeof(vice_music_state_v1) */
    uint32_t flags;
    uint32_t can;
    uint32_t source;
    uint32_t route;
    uint32_t track_serial;  /* cambia con cada cancion */
    uint32_t age_ms;        /* antiguedad de estos datos; lo normal, menos de 120 */
    float volume;           /* de 0 a 1; -1 si no se puede controlar */
    double position;        /* segundos */
    double duration;        /* 0: desconocida */
    char title[256];        /* UTF-8, siempre terminado en cero */
    char artist[256];
    char album[256];
    char station[64];       /* nombre elegido por el jugador */
} vice_music_state_v1;

typedef struct vice_music_api_v1 {
    uint32_t size;          /* lo pone quien llama: sizeof(vice_music_api_v1) */
    uint32_t version;
    const char* mod_version;
    int32_t(VICE_MUSIC_CALL* get_state)(vice_music_state_v1* out);
    /* client: el nombre de tu mod, de 1 a 31 caracteres ASCII visibles. Sirve para distinguir tus peticiones. */
    /* Para lo que pida el jugador en tu mod. No para bajarla en una escena: usa quiet. */
    int32_t(VICE_MUSIC_CALL* command)(const char* client, uint32_t command, double value);
    /* Baja la musica un rato: level de 0 (callada) a 1. Nunca la sube. Caduca a los ms indicados, 30000 como
     * mucho; se renueva repitiendo la llamada y se quita con ms = 0. Con varios mods, manda el mas bajo. */
    int32_t(VICE_MUSIC_CALL* quiet)(const char* client, float level, uint32_t ms);
    /* Tu mod muestra la interfaz de Vice Music: ella no abre su ventana, ni pone su icono en el movil, ni avisa de
     * las canciones. Caduca igual, 10000 ms como mucho: si tu mod falla, la suya vuelve. Solo un mod a la vez. */
    int32_t(VICE_MUSIC_CALL* host_ui)(const char* client, uint32_t ms);
} vice_music_api_v1;

/* La unica funcion que exporta ViceAudio.asi. Las versiones futuras solo anaden campos al final. */
typedef int32_t(VICE_MUSIC_CALL* vice_music_get_api_fn)(uint32_t version, vice_music_api_v1* out);

#ifdef __cplusplus
}
#endif

#if defined(_WIN32) && !defined(VICE_MUSIC_NO_CLIENT)
#include <windows.h>
#include <psapi.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct vice_music_client {
    HMODULE module; /* retenido: las funciones siguen siendo validas hasta vice_music_disconnect */
    vice_music_api_v1 api;
} vice_music_client;

static inline void vice_music_disconnect(vice_music_client* c) {
    if (c->module) FreeLibrary(c->module);
    ZeroMemory(c, sizeof *c);
}

/* Busca Vice Music entre los modulos cargados, se llame como se llame su archivo. 1 si la encuentra.
 * Recorre todos los modulos: si devuelve 0, no lo repitas mas de una vez cada pocos segundos. No llamar en DllMain. */
static inline int vice_music_connect(vice_music_client* c) {
    HMODULE all[1024];
    DWORD need = 0, i, n;
    vice_music_disconnect(c);
    if (!K32EnumProcessModules(GetCurrentProcess(), all, sizeof all, &need)) return 0;
    n = need / sizeof(HMODULE);
    if (n > 1024) n = 1024;
    for (i = 0; i < n; ++i) {
        HMODULE held = NULL;
        vice_music_get_api_fn get;
        vice_music_state_v1 s;
        /* Se retiene antes de mirar: podria descargarse a la vez. */
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)all[i], &held)) continue;
        get = (vice_music_get_api_fn)(void*)GetProcAddress(held, "vice_music_get_api");
        if (get) {
            c->api.size = sizeof c->api;
            ZeroMemory(&s, sizeof s);
            s.size = sizeof s;
            /* Tras una recarga puede quedar en memoria la copia anterior, ya cerrada. */
            if (get(VICE_MUSIC_API_VERSION, &c->api) == VICE_MUSIC_OK && c->api.get_state(&s) != VICE_MUSIC_NOT_RUNNING) {
                c->module = held;
                return 1;
            }
            ZeroMemory(&c->api, sizeof c->api);
        }
        FreeLibrary(held);
    }
    return 0;
}

#ifdef __cplusplus
}
#endif
#endif
#endif
