#include "plugin/own_station.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace va {

// Patrones de ViceHook (MIT). El primero es la nativa que cuenta las emisoras: de ella sale dónde está el gestor.
const char kManagerPattern[] = "48 8B 05 ? ? ? ? 8B 80 64 09 00 00 C3";
const char kBuildPattern[] = "B9 60 06 00 00 E8 ? ? ? ? 49 89 C4 48 85 C0 74 ? 4C 89 E1 4C 89 FA E8 ? ? ? ? 48 63 87 40 08 00 00";

void find_bytes(const uint8_t* data, size_t size, const char* pattern, size_t base, std::vector<size_t>& out) {
    int p[64];
    size_t n = 0, anchor = 0;
    for (const char* c = pattern; *c && n < 64;) {
        if (*c == ' ') { ++c; continue; }
        if (*c == '?') { p[n++] = -1; ++c; continue; }
        char* end = nullptr;
        p[n++] = int(std::strtoul(c, &end, 16));
        c = end;
    }
    while (anchor < n && (p[anchor] < 0 || p[anchor] == 0x48 || p[anchor] == 0)) ++anchor; // un byte poco corriente
    if (!n || anchor == n || size < n) return;
    const uint8_t* const last = data + (size - n) + anchor;
    for (const uint8_t* at = data + anchor; at <= last; ++at) {
        at = static_cast<const uint8_t*>(std::memchr(at, p[anchor], size_t(last - at) + 1));
        if (!at) return;
        size_t i = 0;
        while (i < n && (p[i] < 0 || at[ptrdiff_t(i) - ptrdiff_t(anchor)] == p[i])) ++i;
        if (i == n) out.push_back(base + size_t(at - data) - anchor);
    }
}

namespace {
constexpr uint32_t kSymphony = 0x52D5C2C4; // radio_symphony_fm: su ficha sirve de molde, como en ViceHook
constexpr size_t kRecord = 0x200, kObject = 0x660, kEntry = 0x18, kRoom = 64;
constexpr size_t kNames = 0x08, kNamesCount = 0x10, kNamesRoom = 0x12, kTable = 0x40, kCount = 0x840, kUnlocked = 0x964, kSort = 0x978, kHeader = 0x980;
constexpr size_t kTableMax = (kCount - kTable) / sizeof(void*);
constexpr size_t kMeta = 0x360, kFlags = 0x01, kKey = 0x08, kOrder = 0x0C;

template <class T> T at(const uint8_t* p, size_t o) { T v; std::memcpy(&v, p + o, sizeof v); return v; }
template <class T> void put(uint8_t* p, size_t o, T v) { std::memcpy(p + o, &v, sizeof v); }
template <class... A> std::string text(const char* f, A... a) {
    char b[240];
    std::snprintf(b, sizeof b, f, a...);
    return b;
}
} // namespace

struct OwnStation::Radio {
    uint8_t* manager = nullptr;
    uint8_t head[kHeader];                          // copia del gestor
    uint32_t count = 0, unlocked = 0;
    uint16_t names = 0;
    uint8_t* table[kTableMax];
    uint8_t* meta[kTableMax];
    uint32_t key[kTableMax], order[kTableMax];
    std::vector<uint8_t> list;                      // copia de nombres e iconos
    int find(uint32_t k) const { for (uint32_t i = 0; i < count; ++i) if (key[i] == k) return int(i); return -1; }
    int name(uint32_t k) const { for (size_t i = 0; i < names; ++i) if (at<uint32_t>(list.data(), i * kEntry) == k) return int(i); return -1; }
};

void OwnStation::wait(const char* why) { if (told_ != why) { told_ = why; env_.log(std::string("Emisora propia: en espera, ") + why); } }
void OwnStation::fail(const std::string& why) { state_ = State::Failed; env_.log("Emisora propia: no se anade, " + why); }

// Lee y comprueba. No escribe nada. false: todavía no, o ha quedado en Failed.
bool OwnStation::look(Radio& r) {
    if (!env_.read(code_.manager, &r.manager, sizeof r.manager)) return fail("no se puede leer donde guarda el juego su radio"), false;
    if (!r.manager) return wait("el juego aun no ha creado la radio"), false;
    if (!env_.read(r.manager, r.head, sizeof r.head)) return wait("la radio aun no se puede leer"), false;
    r.count = at<uint32_t>(r.head, kCount);
    r.unlocked = at<uint32_t>(r.head, kUnlocked);
    r.names = at<uint16_t>(r.head, kNamesCount);
    uint8_t* const list = at<uint8_t*>(r.head, kNames);
    if (!r.count || !r.unlocked || !r.names || !list) return wait("la lista de emisoras esta vacia"), false;
    if (r.count >= kTableMax || r.unlocked > r.count || r.names > at<uint16_t>(r.head, kNamesRoom) || r.names > 1024)
        return fail(text("la radio no tiene la forma esperada (%u emisoras, %u visibles, %u nombres)", r.count, r.unlocked, unsigned(r.names))), false;
    for (uint32_t i = 0; i < r.count; ++i) {
        uint8_t m[16];
        r.table[i] = at<uint8_t*>(r.head, kTable + i * sizeof(void*));
        if (!r.table[i] || !env_.read(r.table[i] + kMeta, &r.meta[i], sizeof(void*)) || !r.meta[i] || !env_.read(r.meta[i], m, sizeof m))
            return wait("faltan datos de alguna emisora"), false;
        r.key[i] = at<uint32_t>(m, kKey);
        r.order[i] = at<uint32_t>(m, kOrder);
    }
    r.list.resize(r.names * kEntry);
    if (!env_.read(list, r.list.data(), r.list.size())) return wait("los nombres de las emisoras aun no se pueden leer"), false;
    return true;
}

// Nombre e icono: la tabla del juego no tiene sitio, así que se le da una copia con una línea más.
bool OwnStation::add_name(const Radio& r, uint64_t icon) {
    if (r.name(station_) >= 0) return true;
    const int model = r.name(kSymphony);
    if (!icon && model >= 0) icon = at<uint64_t>(r.list.data(), size_t(model) * kEntry + 8);
    const size_t room = std::max(kRoom, size_t(r.names) + 8);
    uint8_t* const list = static_cast<uint8_t*>(env_.keep(room * kEntry));
    if (!list) return false;
    std::memcpy(list, r.list.data(), r.list.size());
    uint8_t* const e = list + r.names * kEntry;
    put(e, 0, station_);
    put(e, 4, station_); // el texto con su nombre lleva el mismo identificador
    put(e, 8, icon);
    // Primero la tabla, que empieza igual que la anterior; después, que tiene una más.
    put(r.manager, kNames, list);
    std::atomic_thread_fence(std::memory_order_release);
    put(r.manager, kNamesRoom, uint16_t(room));
    put(r.manager, kNamesCount, uint16_t(r.names + 1));
    list_ = list;
    return true;
}

void OwnStation::add(uint32_t station, uint64_t icon) {
    Radio r;
    if (!look(r)) return;
    station_ = station;
    icon_ = icon;
    std::string trouble;
    if (const int mine = r.find(station); mine >= 0) { // la dejó una carga anterior del complemento
        if (!env_.guarded([&] { add_name(r, icon); })) return crashed_ = true, fail("excepcion al ponerle nombre");
        object_ = r.table[mine];
        state_ = State::Added;
        env_.log(text("Emisora propia: ya estaba en la rueda, puesto %d", mine));
        return;
    }
    const int model = r.find(kSymphony);
    uint8_t* const record = static_cast<uint8_t*>(model < 0 ? nullptr : env_.keep(kRecord));
    if (model < 0) return fail("no esta la emisora que sirve de molde");
    if (r.name(kSymphony) < 0) return wait("los nombres de las emisoras aun no estan");
    if (!record || !env_.read(r.meta[model], record, kRecord)) return fail("no se pudo copiar la ficha del molde");
    if (record[0] != 0x10 || (at<uint32_t>(record, kFlags) & 0x3C)) return fail("la ficha del molde no es la de una emisora visible");

    put(record, kKey, station);
    uint32_t top = 0;
    for (uint32_t i = 0; i < r.count; ++i) top = std::max(top, r.order[i]);
    if (top >= 0x7FFFFFFF - 1000) for (uint32_t i = top = 0; i < r.unlocked; ++i) top = std::max(top, r.order[i]);
    if (top && top < 0x7FFFFFFF - 1000) put(record, kOrder, top + 1000); // la última de la rueda
    // Sin música ni locutores: todas sus referencias, vacías, como las que el juego trae vacías.
    for (size_t o = 0x14; o < 0x34; o += 4) if (at<uint32_t>(record, o)) put(record, o, 0xFFFFFFFFu);
    for (size_t k = 0; k < 6; ++k) { put(record, 0x34 + k * 12, 0xFFFFFFFFu); put(record, 0x34 + k * 12 + 8, 0u); }

    if (env_.before) env_.before();
    const bool ok = env_.guarded([&] {
        uint8_t* const object = static_cast<uint8_t*>(code_.alloc(kObject));
        if (!object) { trouble = "el juego no dio memoria"; return; }
        code_.build(object, record);
        if (at<uint8_t*>(object, kMeta) != record) { trouble = "el juego no construyo la emisora como se esperaba"; return; }
        if (at<uint32_t>(r.manager, kCount) != r.count || at<uint8_t*>(r.manager, kNames) != at<uint8_t*>(r.head, kNames)) { trouble = "otro la estaba cambiando"; return; }
        if (!add_name(r, icon)) { trouble = "no hay memoria para su nombre"; return; }
        put(r.manager, kTable + r.count * sizeof(void*), object);
        std::atomic_thread_fence(std::memory_order_release);
        put(r.manager, kCount, r.count + 1);
        put(r.manager, kSort, uint8_t(1)); // el juego vuelve a contarlas y a ordenarlas
    });
    if (!ok) return crashed_ = true, fail("excepcion al anadirla; reinicia el juego");
    if (!trouble.empty()) return fail(trouble);
    object_ = at<uint8_t*>(r.manager, kTable + r.count * sizeof(void*));
    state_ = State::Added;
    env_.log(text("Emisora propia: anadida como 0x%08X, %s; habia %u emisoras, %u visibles y %u nombres", station, icon ? "con su icono" : "con icono prestado", r.count, r.unlocked, unsigned(r.names)));
}

// Solo lee, salvo que el juego haya rehecho la lista y nos hayamos quedado fuera.
void OwnStation::check(double now) {
    Radio r;
    { // lo normal: nada ha cambiado, y basta con una lectura
        uint8_t* m = nullptr;
        if (env_.read(code_.manager, &m, sizeof m) && m && env_.read(m, r.head, sizeof r.head)) {
            const uint32_t count = at<uint32_t>(r.head, kCount);
            uint64_t sum = at<uint32_t>(r.head, kUnlocked) * 2ull + (r.head[kSort] != 0) + (uint64_t(count) << 32);
            if (place_ < count && count < kTableMax && at<uint8_t*>(r.head, kTable + place_ * sizeof(void*)) == object_ && at<uint8_t*>(r.head, kNames) == list_ && sum == seen_ && place_ < at<uint32_t>(r.head, kUnlocked)) return;
            seen_ = sum;
        }
    }
    if (!look(r)) return;
    const int i = r.find(station_), n = r.name(station_);
    const bool sorted = !r.head[kSort];
    if (i >= 0) { place_ = uint32_t(i); object_ = r.table[i]; }
    if (n >= 0) list_ = at<uint8_t*>(r.head, kNames);
    const std::string t = text("Emisora propia: puesto %d de %u, %u visibles, nombre %s, orden %s", i, r.count, r.unlocked, n >= 0 ? "si" : "no", sorted ? "hecho" : "pendiente");
    if (told_ != t) { told_ = t; env_.log(t); }
    if (i < 0 || n < 0) {
        if (++again_ > 5) return fail("el juego la quita una y otra vez");
        env_.log("Emisora propia: el juego ha rehecho la rueda; se vuelve a poner");
        if (i < 0) { state_ = State::Waiting; next_ = now + 1; }
        else if (!env_.guarded([&] { add_name(r, icon_); })) crashed_ = true, fail("excepcion al reponer su nombre");
    } else if (sorted && uint32_t(i) >= r.unlocked && now - added_at_ > 5) {
        take_out();
        fail("el juego la cuenta, pero no la pone entre las visibles");
    }
}

// Deja la tabla como estaba. El objeto no se libera: la radio podría estar mirándolo.
void OwnStation::take_out() {
    Radio r;
    if (!look(r)) return;
    const int i = r.find(station_), n = r.name(station_);
    env_.guarded([&] {
        if (i >= 0) {
            put(r.manager, kCount, r.count - 1);
            for (uint32_t k = uint32_t(i); k + 1 < r.count; ++k) put(r.manager, kTable + k * sizeof(void*), r.table[k + 1]);
            put(r.manager, kTable + (r.count - 1) * sizeof(void*), static_cast<uint8_t*>(nullptr));
            put(r.manager, kSort, uint8_t(1));
        }
        if (n >= 0 && n == r.names - 1) put(r.manager, kNamesCount, uint16_t(n));
    });
}

OwnStation::State OwnStation::poll(double now, uint32_t station, uint64_t icon) {
    if (state_ == State::Failed || now < next_ || !station) return state_;
    if (state_ == State::Waiting) {
        next_ = now + 1;
        add(station, icon);
        if (state_ == State::Added) { added_at_ = now; next_ = now + 1; }
    } else {
        next_ = now + (now - added_at_ < 15 ? 1 : 10);
        check(now);
    }
    return state_;
}

} // namespace va
