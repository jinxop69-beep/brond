#include "core/music_app.h"
#include "core/text.h"
#include <chrono>
#include <cstring>

namespace va {

static Icon output_icon(Output o) {
    static constexpr Icon i[] = {Icon::Speaker, Icon::Headphones, Icon::Car, Icon::Phone};
    return i[int(o)];
}

static uint32_t tint_of(std::string_view s) { // el mismo nombre, siempre el mismo color
    uint32_t h = 2166136261u;
    for (char c : s) h = (h ^ uint8_t(c)) * 16777619u;
    return h ? h : 1;
}
static std::string songs(size_t n) { return std::to_string(n) + (n == 1 ? " canción" : " canciones"); }
static std::string ago(int64_t when) {
    const int64_t s = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() - when;
    if (s < 60) return "ahora";
    if (s < 3600) return "hace " + std::to_string(s / 60) + " min";
    if (s < 86400) return "hace " + std::to_string(s / 3600) + " h";
    return s < 2 * 86400 ? "ayer" : "hace " + std::to_string(s / 86400) + " días";
}

void MusicApp::reset() {
    static constexpr Kind roots[kTabs] = {Kind::Home, Kind::Search, Kind::Library, Kind::Player, Kind::Settings};
    for (size_t i = 0; i < kTabs; ++i) { stacks_[i].clear(); stacks_[i].push_back({roots[i], {}, {}, {}, 0}); }
    tab_ = Home;
    keys_ = false;
    query_.clear();
    name_.clear();
    focus_ = 1;
    column_ = 2;
}

void MusicApp::open(double now) {
    if (now - now_ > 60) reset(); // tras un rato, desde el principio; si no, donde estaba
    now_ = now;
    typed_at_ = -100;
    if (page().kind == Kind::Search && query_.empty()) keys_ = true;
    moved(0);
}

void MusicApp::close() { h_.engine().want_art({}); }

bool MusicApp::wants_text() const { return page().kind == Kind::Search || page().kind == Kind::Name; }

void MusicApp::show(Tab t) {
    if (t == tab_) return;
    const int dir = t > tab_ ? 1 : -1;
    tab_ = t;
    keys_ = page().kind == Kind::Search;
    if (t == Player) { focus_ = 1; column_ = 100; } // en reproducir
    moved(dir);
}

void MusicApp::push(Page p) {
    if (p.kind == Kind::Player) { show(Player); return; }
    if (p.kind == Kind::Name) { name_ = p.what == "renombrar" ? h_.engine().library()->title_of(p.key) : ""; key_ = 10; }
    if (p.kind == Kind::Name && p.what == "acceso") for (auto& l : h_.links()) if (l.uri() == p.key) name_ = l.name;
    keys_ = p.kind == Kind::Name;
    if (keys_) typed_at_ = now_;
    auto& s = stacks_[size_t(tab_)];
    if (s.size() < 24) s.push_back(std::move(p)); // de artista a álbum y vuelta se puede navegar sin fin
    else s.back() = std::move(p);
    moved(1);
}

bool MusicApp::pop() {
    auto& s = stacks_[size_t(tab_)];
    if (s.size() < 2) return false;
    s.pop_back();
    keys_ = false;
    moved(-1);
    return true;
}

void MusicApp::want_art() {
    const Page& p = page();
    std::filesystem::path song;
    if (p.kind == Kind::Tracks && p.key.compare(0, 6, "album:") == 0) {
        const auto lib = h_.engine().library();
        if (const auto* v = lib->resolve(p.key); v && !v->empty()) song = lib->tracks[v->front()].path;
    }
    h_.engine().want_art(std::move(song));
}

// ---- Contenido --------------------------------------------------------------------------------

MusicApp::Entry MusicApp::go(Icon i, std::string label, Page to, std::string value) {
    Entry e;
    e.row.icon = i;
    e.row.label = std::move(label);
    e.row.value = std::move(value);
    e.act = Act::Go;
    e.to = std::move(to);
    return e;
}

MusicApp::Entry MusicApp::song_entry(const LibraryPtr& lib, size_t id, const std::string& key) const {
    const Track& t = lib->tracks[id];
    const EngineStatus& es = h_.local();
    Entry e;
    e.row.label = t.info.title;
    e.row.detail = t.info.artist.empty() ? t.info.album : t.info.artist;
    e.row.tint = tint_of(t.info.album.empty() ? t.info.title : t.info.album);
    e.row.heart = lib->favorite[id];
    e.row.mark = h_.config().source == Source::Local && es.has_track && es.epoch == lib->epoch && es.id == id;
    e.act = Act::PlaySong;
    e.key = key;
    e.song = t.path;
    e.help = "A: reproducir. X: opciones";
    return e;
}

MusicApp::Entry MusicApp::list_entry(const LibraryPtr& lib, const TrackList& l) const {
    Entry e = go(is_favorites(l) ? Icon::HeartFull : Icon::List, l.name, {Kind::Tracks, l.name, {}, {}, 0});
    e.row.detail = songs(l.items.size());
    e.row.mark = h_.config().source == Source::Local && h_.local().list == l.name;
    e.row.tint = is_favorites(l) ? 0 : tint_of(l.name);
    e.key = l.name;
    e.help = l.editable && !is_favorites(l) ? "A: abrir. X: cambiar el nombre o eliminar" : "";
    (void)lib;
    return e;
}

MusicApp::Entry MusicApp::link_entry(const Link& l) const {
    Entry e;
    e.row.label = l.name;
    e.row.detail = l.what();
    e.row.tint = tint_of(l.id);
    e.act = Act::OpenLink;
    e.key = l.uri();
    e.help = "A: abrirla en Spotify. X: cambiar el nombre o quitarla";
    return e;
}

MusicApp::Content MusicApp::content(const Page& p) {
    Engine& en = h_.engine();
    const LibraryPtr lib = en.library();
    const EngineStatus& es = h_.local();
    const bool sp = h_.config().source == Source::Spotify, ready = !lib->lists.empty();
    std::vector<Entry> v;
    const auto fixed = [](std::vector<Entry> e) {
        const int n = int(e.size());
        return Content{n, [e = std::move(e)](int i) { return e[size_t(i)]; }};
    };
    const auto setting = [&](Setting s, Icon i) {
        Entry e;
        e.row = h_.row(s);
        e.row.icon = i;
        e.act = Act::Set;
        e.set = s;
        v.push_back(std::move(e));
    };
    const auto action = [&](Icon i, std::string label, Act a) -> Entry& {
        Entry e;
        e.row.icon = i;
        e.row.label = std::move(label);
        e.act = a;
        e.key = p.key;
        e.song = p.song;
        v.push_back(std::move(e));
        return v.back();
    };
    const auto half = [&](Icon i, std::string label, Page to, std::string detail) {
        Entry e = go(i, std::move(label), std::move(to));
        e.row.half = true;
        e.row.detail = std::move(detail);
        v.push_back(std::move(e));
    };
    const auto tracks = [&](const std::vector<size_t>& ids, const std::string& key) { // las filas se crean al verse
        const int n = int(ids.size());
        if (!n) return Content{};
        return Content{n + 2, [this, lib, &ids, key](int i) {
            if (i >= 2) return song_entry(lib, ids[size_t(i - 2)], key);
            Entry e;
            e.row.half = true;
            e.row.icon = i ? Icon::Shuffle : Icon::Play;
            e.row.label = i ? "Aleatorio" : "Reproducir";
            e.act = i ? Act::Shuffle : Act::Play;
            e.key = key;
            return e;
        }};
    };

    switch (p.kind) {
    case Kind::Home: {
        const HistoryPtr h = en.history();
        const TrackInfo& t = sp ? h_.remote().track : es.track;
        if (!t.title.empty()) {
            Entry e;
            e.row.label = t.title;
            e.row.detail = t.artist;
            e.row.icon = h_.sounding() ? Icon::Pause : Icon::Play;
            e.act = Act::Resume;
            e.help = "A: reproducir o pausar";
            v.push_back(std::move(e));
        }
        if (sp) {
            v.push_back(title("Accesos de Spotify"));
            for (size_t i = 0; i < h_.links().size() && i < 4; ++i) v.push_back(link_entry(h_.links()[i]));
            v.push_back(go(Icon::List, h_.links().empty() ? "Añadir playlists" : "Ver todos", {Kind::Links, {}, {}, {}, 0}));
        }
        if (ready) {
            if (sp) v.push_back(title("Tu música"));
            const TrackList* f = lib->favorites();
            half(Icon::HeartFull, "Favoritos", {Kind::Tracks, f ? f->name : kFavorites, {}, {}, 0}, songs(f ? f->items.size() : 0));
            half(Icon::Clock, "Historial", {Kind::History, {}, {}, {}, 0}, songs(h->size()));
            half(Icon::List, "Playlists", {Kind::Lists, {}, {}, {}, 0}, std::to_string(lib->lists.size() - 1));
            Entry e;
            e.row.half = true;
            e.row.icon = Icon::Shuffle;
            e.row.label = "Mezclar todo";
            e.row.detail = songs(lib->lists[0].items.size());
            e.act = Act::Shuffle;
            e.key = lib->lists[0].name;
            v.push_back(std::move(e));
        }
        int n = 0;
        for (auto& x : *h) if (const size_t id = lib->find(x.path); id != kNone) {
            if (!n) v.push_back(title("Escuchado hace poco"));
            v.push_back(song_entry(lib, id, ""));
            if (++n == 4) break;
        }
        v.push_back(title("Radio"));
        setting(Setting::Station, Icon::Car);
        setting(Setting::SourceRow, Icon::Speaker);
        return fixed(std::move(v));
    }
    case Kind::Search: {
        const auto hits = en.hits();
        if (query_.empty()) return {};
        if (sp) {
            Entry& e = action(Icon::Search, "Buscar en Spotify", Act::OpenLink);
            e.key = search_uri(trim(query_));
            e.row.detail = query_;
            e.help = "Se abre Spotify con la búsqueda";
            for (auto& l : h_.links()) if (fold(l.name).find(fold(query_)) != std::string::npos) v.push_back(link_entry(l));
        }
        if (!hits->lib) return fixed(std::move(v));
        const LibraryPtr from = hits->lib;
        const auto groups = [&](const char* name, const std::vector<size_t>& ids, const std::vector<Group>& all, Icon icon) {
            if (!ids.empty()) v.push_back(title(name));
            for (size_t i : ids) {
                Entry e = go(icon, all[i].name, {Kind::Tracks, all[i].key, {}, {}, 0});
                e.row.detail = all[i].detail;
                e.row.tint = tint_of(all[i].name);
                v.push_back(std::move(e));
            }
        };
        if (!hits->songs.empty()) v.push_back(title("Canciones"));
        for (size_t i = 0; i < hits->songs.size() && i < 5; ++i) v.push_back(song_entry(from, hits->songs[i], ""));
        groups("Artistas", hits->artists, from->artists, Icon::Person);
        groups("Álbumes", hits->albums, from->albums, Icon::Disc);
        if (!hits->lists.empty()) v.push_back(title("Playlists"));
        for (size_t i : hits->lists) v.push_back(list_entry(from, from->lists[i]));
        if (hits->songs.size() > 5) v.push_back(title("Más canciones"));
        for (size_t i = 5; i < hits->songs.size(); ++i) v.push_back(song_entry(from, hits->songs[i], ""));
        return fixed(std::move(v));
    }
    case Kind::Library: {
        const auto n = [](size_t k) { return std::to_string(k); };
        if (sp) {
            v.push_back(title("Spotify"));
            v.push_back(go(Icon::List, "Accesos", {Kind::Links, {}, {}, {}, 0}, n(h_.links().size())));
            v.back().help = "Playlists, álbumes y artistas que abres en Spotify";
            v.push_back(title("Tu música"));
        }
        if (!ready) return fixed(std::move(v));
        const TrackList* f = lib->favorites();
        v.push_back(go(Icon::Note, "Canciones", {Kind::Songs, lib->lists[0].name, {}, {}, 0}, n(lib->lists[0].items.size())));
        v.push_back(go(Icon::Person, "Artistas", {Kind::Artists, {}, {}, {}, 0}, n(lib->artists.size())));
        v.push_back(go(Icon::Disc, "Álbumes", {Kind::Albums, {}, {}, {}, 0}, n(lib->albums.size())));
        v.push_back(go(Icon::List, "Playlists", {Kind::Lists, {}, {}, {}, 0}, n(lib->lists.size() - 1)));
        v.push_back(go(Icon::HeartFull, "Favoritos", {Kind::Tracks, f ? f->name : kFavorites, {}, {}, 0}, n(f ? f->items.size() : 0)));
        v.push_back(go(Icon::Clock, "Historial", {Kind::History, {}, {}, {}, 0}, n(en.history()->size())));
        v.push_back(go(Icon::Queue, "Cola", {Kind::Queue, {}, {}, {}, 0}, n(en.upcoming()->queue.size())));
        setting(Setting::Rescan, Icon::Refresh);
        return fixed(std::move(v));
    }
    case Kind::Player: return {};
    case Kind::Settings:
        v.push_back(title("Radio"));
        setting(Setting::Station, Icon::Car);
        setting(Setting::SourceRow, Icon::Note);
        setting(Setting::Volume, Icon::Speaker);
        setting(Setting::OutputRow, output_icon(h_.config().output));
        setting(Setting::Shuffle, Icon::Shuffle);
        setting(Setting::RepeatRow, h_.config().repeat == Repeat::One ? Icon::RepeatOne : Icon::Repeat);
        setting(Setting::Crossfade, Icon::Queue);
        v.push_back(title("En el coche"));
        setting(Setting::Cars, Icon::Car);
        setting(Setting::Exit, Icon::Car);
        setting(Setting::Spatial, Icon::Speaker);
        if (sp) setting(Setting::SpotifySound, Icon::Speaker);
        else setting(Setting::RoomEcho, Icon::Home);
        setting(Setting::CabinSound, Icon::Car);
        setting(Setting::Wheel, Icon::Refresh);
        v.push_back(title("En la vida diaria"));
        setting(Setting::PhonesRadio, Icon::Headphones);
        v.push_back(go(Icon::Shield, "Según la situación", {Kind::Rules, {}, {}, {}, 0}));
        v.back().help = "Conversaciones, misiones, combates, natación, cargas...";
        v.push_back(title("Aplicación"));
        setting(Setting::PhoneIcon, Icon::Phone);
        setting(Setting::PhoneNative, Icon::Phone);
        setting(Setting::AutoHide, Icon::Clock);
        setting(Setting::Popups, Icon::Chat);
        setting(Setting::Rescan, Icon::Refresh);
        return fixed(std::move(v));
    case Kind::Rules: {
        static constexpr Icon icons[kMoments] = {Icon::Swim, Icon::Chat, Icon::Phone, Icon::Film, Icon::Shield, Icon::Pause, Icon::Refresh, Icon::Person, Icon::Car};
        setting(Setting::Missions, Icon::Film);
        for (int i = 0; i < kMoments; ++i) setting(Setting(int(Setting::First) + i), icons[i]);
        setting(Setting::DuckLevel, Icon::Speaker);
        return fixed(std::move(v));
    }
    case Kind::Songs: case Kind::Tracks:
        if (const auto* ids = lib->resolve(p.key)) return tracks(*ids, p.key);
        return {};
    case Kind::Artists: case Kind::Albums: {
        const bool artists = p.kind == Kind::Artists;
        const auto& all = artists ? lib->artists : lib->albums;
        return {int(all.size()), [lib, artists, &all](int i) {
            const Group& g = all[size_t(i)];
            Entry e = go(artists ? Icon::Person : Icon::Disc, g.name, {Kind::Tracks, g.key, {}, {}, 0});
            e.row.detail = g.detail;
            e.row.tint = tint_of(g.name);
            return e;
        }};
    }
    case Kind::Lists: {
        Entry e = go(Icon::Plus, "Nueva playlist", {Kind::Name, {}, {}, "nueva", 0});
        v.push_back(std::move(e));
        for (size_t i = 1; i < lib->lists.size(); ++i) v.push_back(list_entry(lib, lib->lists[i]));
        return fixed(std::move(v));
    }
    case Kind::History: {
        const HistoryPtr h = en.history();
        for (auto& x : *h) if (const size_t id = lib->find(x.path); id != kNone) {
            v.push_back(song_entry(lib, id, ""));
            v.back().row.value = ago(x.when);
        }
        if (!h->empty()) v.push_back(go(Icon::Trash, "Borrar historial", {Kind::Confirm, {}, {}, "historial", 1}));
        return fixed(std::move(v));
    }
    case Kind::Queue: {
        const auto u = en.upcoming();
        if (!u->lib) return {};
        if (!u->queue.empty()) v.push_back(title("En la cola"));
        for (size_t i = 0; i < u->queue.size(); ++i) {
            v.push_back(song_entry(u->lib, u->queue[i], ""));
            v.back().act = Act::PlayQueued;
            v.back().at = i;
            v.back().row.mark = false;
            v.back().help = "A: reproducir ya. X: quitar de la cola";
        }
        if (!u->queue.empty()) action(Icon::Trash, "Vaciar la cola", Act::ClearQueue);
        if (!u->next.empty()) v.push_back(title("Después"));
        for (size_t i : u->next) v.push_back(song_entry(u->lib, i, es.list));
        return fixed(std::move(v));
    }
    case Kind::SongMenu: {
        const size_t id = lib->find(p.song);
        if (id == kNone) return {};
        const Track& t = lib->tracks[id];
        action(Icon::Next, "Reproducir a continuación", Act::PlayNext);
        action(Icon::Queue, "Añadir a la cola", Act::AddQueue);
        action(lib->favorite[id] ? Icon::HeartFull : Icon::Heart, lib->favorite[id] ? "Quitar de Favoritos" : "Añadir a Favoritos", Act::Favorite);
        v.push_back(go(Icon::Plus, "Añadir a una playlist", {Kind::PickList, {}, p.song, {}, 0}));
        if (const TrackList* l = lib->list(p.key); l && l->editable && std::find(l->items.begin(), l->items.end(), id) != l->items.end()) {
            action(Icon::Up, "Subir en la lista", Act::MoveUp);
            action(Icon::Down, "Bajar en la lista", Act::MoveDown);
            action(Icon::Cross, "Quitar de " + l->name, Act::RemoveFrom);
        }
        for (const std::string who = fold(t.info.artist); auto& g : lib->artists) if (g.words == who) { v.push_back(go(Icon::Person, "Ir al artista", {Kind::Tracks, g.key, {}, {}, 0})); break; }
        for (auto& g : lib->albums) if (std::find(g.items.begin(), g.items.end(), id) != g.items.end()) { v.push_back(go(Icon::Disc, "Ir al álbum", {Kind::Tracks, g.key, {}, {}, 0})); break; }
        return fixed(std::move(v));
    }
    case Kind::PickList: {
        const size_t id = lib->find(p.song);
        v.push_back(go(Icon::Plus, "Nueva playlist", {Kind::Name, {}, p.song, "nueva", 0}));
        for (auto& l : lib->lists) if (l.editable && !is_favorites(l)) {
            Entry& e = action(Icon::List, l.name, Act::AddTo);
            e.key = l.name;
            e.row.detail = songs(l.items.size());
            e.row.mark = std::find(l.items.begin(), l.items.end(), id) != l.items.end();
            e.help = e.row.mark ? "Ya la tiene. A: quitarla" : "A: añadirla";
        }
        return fixed(std::move(v));
    }
    case Kind::ListMenu:
        action(Icon::Play, "Reproducir", Act::Play);
        v.push_back(go(Icon::Pencil, "Cambiar el nombre", {Kind::Name, p.key, {}, "renombrar", 0}));
        v.push_back(go(Icon::Trash, "Eliminar", {Kind::Confirm, p.key, {}, "lista", 1}));
        return fixed(std::move(v));
    case Kind::Confirm:
        action(Icon::Trash, p.what == "historial" ? "Sí, borrarlo" : "Sí, eliminarla", Act::Yes);
        action(Icon::Cross, "Cancelar", Act::No);
        return fixed(std::move(v));
    case Kind::Name: return {};
    case Kind::Links:
        action(Icon::Plus, "Añadir enlace copiado", Act::AddLink).help = "En Spotify: Compartir, Copiar enlace. Después, pulsa aquí";
        for (auto& l : h_.links()) v.push_back(link_entry(l));
        return fixed(std::move(v));
    case Kind::LinkMenu:
        action(Icon::Play, "Abrir en Spotify", Act::OpenLink);
        v.push_back(go(Icon::Pencil, "Cambiar el nombre", {Kind::Name, p.key, {}, "acceso", 0}));
        action(Icon::Trash, "Quitar", Act::DropLink);
        return fixed(std::move(v));
    }
    return {};
}

// ---- Acciones ---------------------------------------------------------------------------------

void MusicApp::run(const Entry& e, int dir) {
    Engine& en = h_.engine();
    if (e.act == Act::Set) { h_.change(e.set, dir); return; }
    if (dir) return;
    switch (e.act) {
    case Act::Go: push(e.to); break;
    case Act::Resume: h_.toggle_play(); break;
    case Act::OpenPlayer: show(Player); break;
    case Act::Play: h_.play(e.key, {}); break;
    case Act::Shuffle: h_.play(e.key, {}, true); break;
    case Act::PlaySong:
        if (e.row.mark && h_.sounding()) show(Player);
        else h_.play(e.key, e.song);
        break;
    case Act::PlayQueued:
        if (h_.config().source != Source::Local) { en.unqueue(e.at, e.song); h_.play(h_.local().list, e.song); break; }
        en.play_queued(e.at, e.song);
        if (!h_.sounding()) h_.toggle_play();
        break;
    case Act::PlayNext: en.enqueue(e.song, true); pop(); break;
    case Act::AddQueue: en.enqueue(e.song, false); pop(); break;
    case Act::Favorite: en.toggle_favorite(e.song); pop(); break;
    case Act::AddTo: en.edit_list(e.key, e.song, !e.row.mark); break;
    case Act::RemoveFrom: en.edit_list(e.key, e.song, false); pop(); break;
    case Act::MoveUp: en.move_in_list(e.key, e.song, -1); break;
    case Act::MoveDown: en.move_in_list(e.key, e.song, 1); break;
    case Act::ClearQueue: en.clear_queue(); break;
    case Act::Yes:
        if (page().what == "historial") en.clear_history();
        else en.delete_list(page().key);
        pop();
        if (page().kind == Kind::ListMenu) pop();
        break;
    case Act::No: pop(); break;
    case Act::OpenLink: h_.open_outside(e.key); break;
    case Act::AddLink: h_.add_link(); break;
    case Act::DropLink: h_.name_link(e.key, ""); pop(); break;
    default: break;
    }
}

void MusicApp::options(const Entry& e) {
    if (e.act == Act::OpenLink) { if (page().kind != Kind::LinkMenu && e.key.compare(0, 15, "spotify:search:") != 0) push({Kind::LinkMenu, e.key, {}, {}, 0}); }
    else if (e.act == Act::PlayQueued) h_.engine().unqueue(e.at, e.song);
    else if (e.act == Act::PlaySong) push({Kind::SongMenu, page().kind == Kind::Tracks ? page().key : "", e.song, {}, 0});
    else if (e.act == Act::Go && !e.key.empty())
        if (const TrackList* l = h_.engine().library()->list(e.key); l && l->editable && !is_favorites(*l)) push({Kind::ListMenu, e.key, {}, {}, 0});
}

// ---- Navegación -------------------------------------------------------------------------------

bool MusicApp::in_list(Nav n) {
    Page& p = page();
    const Content c = content(p);
    if (n == Nav::Back) return pop();
    if (!c.size) { if (n == Nav::Up && p.kind == Kind::Search) keys_ = true; return true; }
    p.selected = std::clamp(p.selected, 0, c.size - 1);
    const auto row = [&](int i) { return i >= 0 && i < c.size ? c.at(i).row : Row{}; };
    int column = -1; // en filas dobles: 0 izquierda, 1 derecha
    if (row(p.selected).half) { int k = p.selected; while (row(k - 1).half) --k; column = (p.selected - k) % 2; }
    const auto settle = [&](int to, int step) { // salta encabezados y da la vuelta
        for (int guard = 0; guard < c.size + 2; ++guard) {
            if (to < 0 && p.kind == Kind::Search) { keys_ = true; return; }
            to = (to + c.size) % c.size;
            if (!c.at(to).row.title) { p.selected = to; return; }
            to += step;
        }
    };
    if (row(p.selected).title) settle(p.selected + 1, 1);
    switch (n) {
    case Nav::Up: {
        int to = p.selected - std::max(column, 0) - 1;
        if (column >= 0 && to >= 1 && row(to).half) to -= 1 - column;
        settle(to, -1);
        break;
    }
    case Nav::Down: {
        int to = p.selected + (column == 0 && row(p.selected + 1).half ? 2 : 1);
        if (column == 1 && row(to).half && row(to + 1).half) ++to;
        if (to >= c.size) to = 0;
        settle(to, 1);
        break;
    }
    case Nav::Left: case Nav::Right: {
        const int dir = n == Nav::Right ? 1 : -1;
        if (column >= 0) { if ((dir > 0) == (column == 0) && row(p.selected + dir).half) p.selected += dir; }
        else run(c.at(p.selected), dir);
        break;
    }
    case Nav::Accept: { const Entry e = c.at(p.selected); run(e, 0); break; }
    case Nav::Options: { const Entry e = c.at(p.selected); options(e); break; }
    default: break;
    }
    return true;
}

bool MusicApp::in_player(Nav n) {
    if (n == Nav::Back) return pop();
    View v;
    transport(v);
    const auto exists = [&](int f) { return f == 0 ? v.can_seek : f == 1 ? !v.transport.empty() : f == 2 ? !v.actions.empty() : v.volume >= 0; };
    const auto step = [&](int d) { for (int f = focus_ + d; f >= 0 && f <= 3; f += d) if (exists(f)) { focus_ = f; column_ = f == 1 ? 100 : 0; return; } };
    if (!exists(focus_)) { focus_ = 1; column_ = 100; }
    const auto& buttons = focus_ == 2 ? v.actions : v.transport;
    if (column_ == 100) for (size_t i = 0; i < buttons.size(); ++i) if (buttons[i].icon == Icon::Play || buttons[i].icon == Icon::Pause) column_ = int(i);
    const int last = std::max(0, int(buttons.size()) - 1);
    column_ = std::clamp(column_, 0, last);
    const int dir = n == Nav::Right ? 1 : n == Nav::Left ? -1 : 0;
    if (n == Nav::Up) step(-1);
    else if (n == Nav::Down) step(1);
    else if (n == Nav::Options && h_.config().source == Source::Local) {
        const auto lib = h_.engine().library();
        const EngineStatus& es = h_.local();
        if (es.has_track && es.epoch == lib->epoch && es.id < lib->tracks.size()) push({Kind::SongMenu, es.list, lib->tracks[es.id].path, {}, 0});
    }
    else if (dir && focus_ == 0) {
        const bool pending = now_ - seek_at_ < 0.9;
        const double from = pending ? seek_to_ : v.position;
        seek_to_ = std::clamp(from + dir * 10, 0.0, std::max(0.0, v.duration - 1));
        seek_at_ = now_;
        h_.seek(seek_to_);
    }
    else if (dir && focus_ == 3) h_.change(Setting::Volume, dir);
    else if (dir) column_ = std::clamp(column_ + dir, 0, last);
    else if (n == Nav::Accept && (focus_ == 1 || focus_ == 2) && !buttons.empty()) {
        const auto lib = h_.engine().library();
        const EngineStatus& es = h_.local();
        const bool known = es.has_track && es.epoch == lib->epoch && es.id < lib->tracks.size();
        const std::filesystem::path song = known ? lib->tracks[es.id].path : std::filesystem::path{};
        switch (buttons[size_t(column_)].icon) {
        case Icon::Play: case Icon::Pause: h_.toggle_play(); break;
        case Icon::Prev: h_.skip(false); break;
        case Icon::Next: h_.skip(true); break;
        case Icon::Shuffle: h_.change(Setting::Shuffle, 0); break;
        case Icon::Repeat: case Icon::RepeatOne: h_.change(Setting::RepeatRow, 0); break;
        case Icon::Heart: case Icon::HeartFull: if (known) h_.engine().toggle_favorite(song); break;
        case Icon::Plus: if (known) push({Kind::PickList, {}, song, {}, 0}); break;
        case Icon::Queue: push({Kind::Queue, {}, {}, {}, 0}); break;
        case Icon::List: push({Kind::Tracks, es.list, {}, {}, 0}); break;
        case Icon::Speaker: case Icon::Headphones: case Icon::Car: case Icon::Phone: h_.change(Setting::OutputRow, 0); break;
        default: break;
        }
    }
    return true;
}

void MusicApp::edit_text(char c) {
    std::string& t = text();
    if (c == '\b') {
        while (!t.empty() && (uint8_t(t.back()) & 0xC0) == 0x80) t.pop_back(); // un carácter entero
        if (!t.empty()) t.pop_back();
    } else if (t.size() < 40 && !(c == ' ' && (t.empty() || t.back() == ' '))) t += c;
    if (page().kind == Kind::Search) { page().selected = 0; h_.engine().search(query_); }
}

void MusicApp::finish_name() {
    const Page p = page();
    std::string n = trim(name_);
    if (!n.empty() && n[0] >= 'a' && n[0] <= 'z') n[0] = char(n[0] - 32);
    if (n.empty() && p.what != "nueva") { pop(); return; }
    if (p.what == "acceso") { h_.name_link(p.key, n); pop(); pop(); return; }
    if (p.what == "renombrar") {
        const std::string safe = safe_file_name(n);
        h_.engine().rename_list(p.key, n);
        if (!safe.empty() && !h_.engine().library()->list(safe)) h_.list_renamed(p.key, safe);
    } else h_.engine().create_list(n, p.song);
    pop();
    if (page().kind == Kind::ListMenu || page().kind == Kind::PickList) pop();
}

void MusicApp::press(int key) {
    if (key == kKeyErase) edit_text('\b');
    else if (key == kKeySpace) edit_text(' ');
    else if (key == kKeyDone) { if (page().kind == Kind::Name) finish_name(); else in_keys(Nav::None); }
    else edit_text(kKeys[key]);
}

bool MusicApp::in_keys(Nav n) {
    const auto to_results = [&] {
        const Content c = content(page());
        if (!c.size) return;
        keys_ = false;
        page().selected = 0;
        if (c.at(0).row.title && c.size > 1) page().selected = 1;
    };
    const int row = key_ / kKeyColumns, col = key_ % kKeyColumns;
    switch (n) {
    case Nav::Up: if (row) key_ -= kKeyColumns; break;
    case Nav::Down:
        if (row < kKeyRows - 1) key_ += kKeyColumns;
        else if (page().kind == Kind::Search) to_results();
        break;
    case Nav::Left: key_ = row * kKeyColumns + (col + kKeyColumns - 1) % kKeyColumns; break;
    case Nav::Right: key_ = row * kKeyColumns + (col + 1) % kKeyColumns; break;
    case Nav::Accept:
        if (key_ == kKeyDone && page().kind == Kind::Search) to_results();
        else press(key_);
        break;
    case Nav::Options: edit_text('\b'); break;
    case Nav::Play: edit_text(' '); break;
    case Nav::Back: return pop();
    default: break;
    }
    return true;
}

bool MusicApp::input(const Input& in, double now) {
    now_ = now;
    if (in.typed && wants_text()) {
        if (in.typed == '\b' && text().empty()) return pop();
        typed_at_ = now;
        keys_ = true;
        edit_text(in.typed);
        return true;
    }
    if (in.nav == Nav::None) return true;
    if (in.nav == Nav::TabPrev || in.nav == Nav::TabNext) {
        show(Tab((tab_ + (in.nav == Nav::TabNext ? 1 : kTabs - 1)) % kTabs));
        return true;
    }
    if (keys_) {
        if (in.nav == Nav::Accept && typing(now)) { // Intro tras escribir con el teclado físico
            typed_at_ = -100;
            if (page().kind == Kind::Name) finish_name(); else { key_ = kKeyDone; in_keys(Nav::Accept); }
            return true;
        }
        if (in.nav == Nav::Accept && in.keyboard) { start_typing(now); return true; } // sin pedirlo, WASD siguen siendo andar
        return in_keys(in.nav);
    }
    if (in.nav == Nav::Play) { h_.toggle_play(); return true; }
    return page().kind == Kind::Player ? in_player(in.nav) : in_list(in.nav);
}

// ---- Lo que se ve -----------------------------------------------------------------------------

// Botones del reproductor: solo los que harán algo con la fuente actual.
void MusicApp::transport(View& v) const {
    const Config& c = h_.config();
    const bool sounding = h_.sounding();
    const auto add = [](std::vector<Button>& b, Icon i, bool on = false) { b.push_back({i, on}); };
    if (c.source == Source::Spotify) {
        const MediaStatus& m = h_.remote();
        v.position = m.position;
        v.duration = m.duration;
        v.can_seek = m.available && m.can_seek && m.duration > 0;
        if (m.available && m.can_shuffle) add(v.transport, Icon::Shuffle, m.shuffle);
        if (m.available && m.can_prev) add(v.transport, Icon::Prev);
        add(v.transport, sounding ? Icon::Pause : Icon::Play);
        if (m.available && m.can_next) add(v.transport, Icon::Next);
        if (m.available && m.can_repeat) add(v.transport, m.repeat == Repeat::One ? Icon::RepeatOne : Icon::Repeat, m.repeat != Repeat::Off);
        add(v.actions, output_icon(c.output), c.output != Output::Auto);
        v.volume = h_.volume();
        return;
    }
    const EngineStatus& es = h_.local();
    v.position = es.position;
    v.duration = es.duration;
    v.can_seek = es.has_track && es.duration > 0;
    add(v.transport, Icon::Shuffle, c.shuffle);
    add(v.transport, Icon::Prev);
    add(v.transport, sounding ? Icon::Pause : Icon::Play);
    add(v.transport, Icon::Next);
    add(v.transport, c.repeat == Repeat::One ? Icon::RepeatOne : Icon::Repeat, c.repeat != Repeat::Off);
    if (es.has_track) {
        const auto lib = h_.engine().library();
        const bool fav = es.epoch == lib->epoch && es.id < lib->favorite.size() && lib->favorite[es.id];
        add(v.actions, fav ? Icon::HeartFull : Icon::Heart, fav);
        add(v.actions, Icon::Plus);
        add(v.actions, Icon::Queue);
        add(v.actions, Icon::List);
    }
    add(v.actions, output_icon(c.output), c.output != Output::Auto);
    v.volume = h_.volume();
}

void MusicApp::render(View& v, double now) {
    now_ = now;
    static const std::vector<Button> tabs{{Icon::Home, false}, {Icon::Search, false}, {Icon::Library, false}, {Icon::Note, false}, {Icon::Gear, false}};
    static const std::vector<std::string> names{"Inicio", "Buscar", "Biblioteca", "Sonando", "Ajustes"};
    Page& p = page();
    const LibraryPtr lib = h_.engine().library();
    const bool sp = h_.config().source == Source::Spotify;
    v.tabs = tabs;
    v.tab_names = names;
    v.tab = tab_;
    v.page = serial_;
    v.slide = slide_;
    v.can_back = stacks_[size_t(tab_)].size() > 1;
    transport(v);
    if (now - seek_at_ < 0.9) v.position = seek_to_; // hasta que el motor llegue allí
    const EngineStatus& es = h_.local();
    v.from = sp ? "Spotify" : es.from_queue ? "De la cola" : es.list.empty() ? "" : lib->title_of(es.list);

    const char* empty = nullptr;
    switch (p.kind) {
    case Kind::Home: v.heading = "Vice Music"; break;
    case Kind::Search: v.heading = "Buscar"; v.prompt = "Canción, artista, álbum o playlist"; if (!query_.empty()) empty = "Sin resultados"; break;
    case Kind::Library: v.heading = "Biblioteca"; empty = "Buscando música..."; break;
    case Kind::Player: v.heading = "Sonando"; break;
    case Kind::Settings: v.heading = "Ajustes"; break;
    case Kind::Rules: v.heading = "Según la situación"; break;
    case Kind::Songs: v.heading = "Canciones"; empty = "Pon música en ViceAudio\\music"; break;
    case Kind::Artists: v.heading = "Artistas"; empty = "Tus canciones no dicen de quién son"; break;
    case Kind::Albums: v.heading = "Álbumes"; empty = "Tus canciones no dicen de qué álbum son"; break;
    case Kind::Lists: v.heading = "Playlists"; break;
    case Kind::Tracks: v.heading = lib->title_of(p.key); empty = "Aún no hay canciones aquí"; break;
    case Kind::History: v.heading = "Historial"; empty = "Lo que escuches aparecerá aquí"; break;
    case Kind::Queue: v.heading = "Cola"; empty = "No hay nada más por sonar"; break;
    case Kind::SongMenu: case Kind::PickList: {
        const size_t id = lib->find(p.song);
        v.heading = p.kind == Kind::PickList ? "Añadir a" : id == kNone ? "" : lib->tracks[id].info.title;
        if (id != kNone) v.sub = p.kind == Kind::PickList ? lib->tracks[id].info.title : lib->tracks[id].info.artist;
        empty = "Esa canción ya no está";
        break;
    }
    case Kind::ListMenu: v.heading = p.key; break;
    case Kind::Confirm: v.heading = p.what == "historial" ? "¿Borrar el historial?" : "¿Eliminar la playlist?"; v.sub = p.key; break;
    case Kind::Links: v.heading = "Accesos de Spotify"; break;
    case Kind::LinkMenu: for (auto& l : h_.links()) if (l.uri() == p.key) { v.heading = l.name; v.sub = l.what(); } break;
    case Kind::Name: v.heading = p.what != "nueva" ? "Cambiar el nombre" : "Nueva playlist"; v.prompt = p.what != "nueva" ? "Nombre" : "Nombre, o Listo para uno automático"; break;
    }
    if (p.kind == Kind::Tracks) {
        if (const auto* ids = lib->resolve(p.key)) v.sub = songs(ids->size());
        if (p.key.compare(0, 6, "album:") == 0) if (const auto* ids = lib->resolve(p.key); ids && !ids->empty()) {
            v.head = h_.engine().art(lib->tracks[ids->front()].path);
            v.has_head = v.head != nullptr;
            v.sub = lib->tracks[ids->front()].info.artist + " · " + v.sub;
        }
    }

    if (p.kind == Kind::Player) {
        v.layout = View::Layout::Player;
        v.focus = focus_;
        v.column = column_;
        if ((focus_ == 0 && !v.can_seek) || (focus_ == 2 && v.actions.empty()) || (focus_ == 3 && v.volume < 0)) v.focus = 1;
        const auto& b = v.focus == 2 ? v.actions : v.transport;
        if (v.focus == 1 && column_ == 100) for (size_t i = 0; i < b.size(); ++i) if (b[i].icon == Icon::Play || b[i].icon == Icon::Pause) v.column = int(i);
        v.column = std::clamp(v.column, 0, std::max(0, int(b.size()) - 1));
        v.sub = h_.status_line();
        static constexpr std::pair<Icon, const char*> what[] = {{Icon::Shuffle, "Orden aleatorio"}, {Icon::Prev, "Anterior"}, {Icon::Play, "Reproducir"}, {Icon::Pause, "Pausar"},
            {Icon::Next, "Siguiente"}, {Icon::Repeat, "Repetir"}, {Icon::RepeatOne, "Repetir esta canción"}, {Icon::Heart, "Añadir a Favoritos"}, {Icon::HeartFull, "Quitar de Favoritos"},
            {Icon::Plus, "Añadir a una playlist"}, {Icon::Queue, "Ver la cola"}, {Icon::List, "Ver la lista que suena"}};
        if (v.focus == 0) v.hint = "Izquierda y derecha: 10 segundos";
        else if (v.focus == 3) v.hint = sp ? "Volumen de Spotify en el juego" : "Volumen";
        else if (!b.empty()) for (auto& [i, t] : what) if (i == b[size_t(v.column)].icon) v.hint = t;
        if (v.focus == 2 && v.column + 1 == int(b.size())) v.hint = "Salida: " + h_.row(Setting::OutputRow).value;
        return;
    }
    if (wants_text()) {
        v.layout = View::Layout::Keys;
        v.text = text();
        v.key = keys_ ? key_ : -1;
        v.hint = p.kind == Kind::Name || keys_ ? "Intro: escribir. X: borrar. Y: espacio" : "";
    }
    const Content c = content(p);
    v.total = c.size;
    v.list_focus = !keys_;
    if (!c.size) {
        if (p.kind == Kind::Library && !es.scanning) empty = "Pon música en ViceAudio\\music";
        if (empty) v.prompt = p.kind == Kind::Search ? v.prompt : empty;
        if (p.kind == Kind::Search && empty) v.hint = empty;
        return;
    }
    p.selected = std::clamp(p.selected, 0, c.size - 1);
    if (c.at(p.selected).row.title && p.selected + 1 < c.size) ++p.selected;
    v.selected = p.selected;
    const int reach = 14;
    v.first = c.size <= 60 ? 0 : std::clamp(p.selected - reach, 0, c.size);
    const int end = c.size <= 60 ? c.size : std::min(c.size, p.selected + reach + 1);
    for (int i = v.first; i < end; ++i) {
        Entry e = c.at(i);
        if (i == p.selected && !keys_) v.hint = e.act == Act::Set ? h_.help(e.set) : e.help;
        v.rows.push_back(std::move(e.row));
    }
}

} // namespace va
