#pragma once
#include "core/joaat.h"
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vise/game_ui.hpp>

// Móvil de mentira con las reglas documentadas de VISE 1.1.0: textos del juego, filas de Ajustes, foco, ocupaciones contadas.
// La pantalla lee las dos primeras filas al construirse; la tercera es un campo que se puede cambiar en vivo.
struct FakePhone {
    static constexpr uint32_t kWall = 0xBF03BCA5, kTone = 0x26806143, kPlugin = 0x3C540F2D, kStock = 0xA4FEB6F7;
    std::map<uint32_t, std::string> title{{kWall, "Fondo"}, {kTone, "Tono"}, {kPlugin, "cop_scanner"}}, served;
    std::map<uint32_t, int> selects, watches;
    std::map<uint32_t, uint32_t> presses;
    uint32_t clone_of = 0, tile = 0, next = 900, focus = 0, kind = 0, overlay = 0, launch = 0, field = 0;
    uint64_t fills = 0;
    int rows = 0, slot = 0, stock_actions = 0, writes = 0, bad = 0;
    bool open = false, screen = false, lands = true, bind = true; // bind: el juego escribe el texto de la tercera fila
    vise_status_t clone_status = VISE_OK, select_status = VISE_OK, text_status = VISE_OK, rows_status = VISE_OK;
    std::string line[2];
    std::string text(uint32_t h) { if (served.count(h)) return served[h]; return title.count(h) ? title[h] : ""; }
    std::string third() { return rows && screen ? text(field) : ""; }
    void build() { screen = true; line[0] = text(kWall); line[1] = text(kTone); field = bind ? kPlugin : 0; }
    void focus_clone() { focus = tile; kind = VISE_GAMEUI_PHONE_FOCUS_VISE_APP; slot = 6; }
    void focus_stock() { focus = kStock; kind = VISE_GAMEUI_PHONE_FOCUS_STOCK_APP; slot = 7; }
    void press_tile() { if (kind == VISE_GAMEUI_PHONE_FOCUS_VISE_APP) launch = tile; build(); }
    void press(const char* row) { const uint32_t h = va::joaat(row); if (selects[h] > 0) ++presses[h]; else ++stock_actions; }
    bool clean() { // nada nuestro en ninguna parte
        for (auto& [h, n] : selects) if (n) return false;
        for (auto& [h, n] : watches) if (n) return false;
        return served.empty() && !rows && (!screen || !field || field == kPlugin) && !bad;
    }
};
static FakePhone* fp = nullptr;
static void fake_phone_table(vise_gameui_api_v1& t) { // quien lo incluye define in_tick
    t.phone_app_add = [](void*, const char*, const char*, uint64_t, uint32_t* id) { fp->clone_of = 0; *id = fp->tile = ++fp->next; return VISE_OK; };
    t.phone_app_add_clone = [](void*, const char*, const char*, uint64_t k, uint32_t stock, uint32_t* id) {
        if (!in_tick || k != 77 || stock != FakePhone::kStock) ++fp->bad;
        if (fp->clone_status != VISE_OK) { *id = 0; return fp->clone_status; }
        fp->clone_of = stock; *id = fp->tile = ++fp->next; return VISE_ERR_UNAVAILABLE; // móvil cerrado: en espera, con número
    };
    t.phone_app_remove = [](void*, uint32_t id) { if (id != fp->tile) ++fp->bad; fp->tile = fp->clone_of = 0; return VISE_OK; };
    t.phone_app_poll = [](void*, uint32_t id, uint32_t* o) { *o = fp->launch == id ? std::exchange(fp->launch, 0u) : 0; return VISE_OK; };
    t.phone_home_apps = [](void*, vise_gameui_phone_home_v1* h) { *h = {}; h->page_count = 1; h->count = fp->lands ? 1 : 0; h->apps[0].id = fp->tile; h->apps[0].tile_id = fp->clone_of; return VISE_OK; };
    t.phone_is_open = [](void*, int32_t* o) { *o = fp->open; return VISE_OK; };
    t.phone_overlay_set = [](void*, uint32_t token, int32_t on, const char*) { fp->overlay = on ? token : 0; return VISE_OK; };
    t.phone_screen_state = [](void*, vise_gameui_phone_state_v1* s) {
        if (s->size != sizeof *s) ++fp->bad;
        s->home_active = fp->open; s->home_fill_generation = fp->fills;
        s->focused_app_id = !fp->open ? 0 : fp->overlay ? fp->overlay : fp->focus;
        s->focused_app_kind = !fp->open ? 0 : fp->overlay ? VISE_GAMEUI_PHONE_FOCUS_NATIVE_OVERLAY : fp->kind;
        s->focused_slot = fp->open ? fp->slot : -1; return VISE_OK;
    };
    t.text_set = [](void*, uint32_t h, const char* s) { if (!*s || std::strlen(s) > 255) ++fp->bad; if (fp->text_status != VISE_OK) return fp->text_status; if (fp->title.count(h)) return VISE_ERR_INVALID_ARG; fp->served[h] = s; return VISE_OK; };
    t.text_override = [](void*, uint32_t h, const char* s) { if (!*s) ++fp->bad; if (fp->text_status != VISE_OK) return fp->text_status; fp->served[h] = s; return VISE_OK; };
    t.text_clear = [](void*, uint32_t h) { return fp->served.erase(h) ? VISE_OK : VISE_ERR_NOT_FOUND; };
    t.phone_select_watch = [](void*, uint32_t h, int32_t on) {
        if (fp->select_status != VISE_OK && on) return fp->select_status;
        int& n = fp->selects[h]; if (!on && !n) { ++fp->bad; return VISE_ERR_NOT_FOUND; }
        n += on ? 1 : -1; if (!n) fp->presses.erase(h); return VISE_OK;
    };
    t.phone_select_poll = [](void*, uint32_t h, uint32_t* o) { if (!fp->selects[h]) { ++fp->bad; return VISE_ERR_NOT_FOUND; } *o = std::exchange(fp->presses[h], 0u); return VISE_OK; };
    t.phone_label_watch = [](void*, uint32_t h, int32_t on) { int& n = fp->watches[h]; n += on ? 1 : -1; if (n < 0) ++fp->bad; if (!n) fp->rows = 0; return VISE_OK; };
    t.phone_label_show = [](void*, uint32_t h, uint32_t other) { if (!in_tick) return VISE_ERR_UNAVAILABLE; if (!fp->watches[h]) { ++fp->bad; return VISE_ERR_NOT_FOUND; } if (!fp->screen || !fp->field) return VISE_ERR_UNAVAILABLE; if (fp->field != other) { fp->field = other; ++fp->writes; } return VISE_OK; };
    t.phone_label_rows = [](void*, uint32_t h, int32_t on) { if (!fp->watches[h]) { ++fp->bad; return VISE_ERR_NOT_FOUND; } if (on && fp->rows_status != VISE_OK) return fp->rows_status; fp->rows = on; return VISE_OK; };
}
