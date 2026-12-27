#pragma once
#include "audio/engine.h"
#include "core/config.h"
#include "core/links.h"
#include "core/shell.h"
#include "media/media_control.h"
#include <array>

namespace va {

enum class Setting {
    Station, SourceRow, Volume, Shuffle, RepeatRow, Crossfade, Exit, Spatial, CabinSound, OutputRow, Missions, DuckLevel, Wheel, PhoneIcon, AutoHide, Rescan, SpotifySound, RoomEcho, PhonesRadio, Cars, Popups, PhoneNative,
    First, Last = First + kMoments - 1 // una por Moment, en su orden
};

// Lo que Vice Music pide al resto del mod.
class MusicHost {
public:
    virtual ~MusicHost() = default;
    virtual Engine& engine() = 0;
    virtual const Config& config() const = 0;
    virtual const EngineStatus& local() const = 0;
    virtual const MediaStatus& remote() const = 0;
    virtual bool sounding() const = 0;                 // hay música en marcha en la fuente elegida
    virtual void toggle_play() = 0;
    virtual void skip(bool forward) = 0;
    virtual void seek(double seconds) = 0;
    // shuffle: activa el orden aleatorio.
    virtual void play(std::string key, std::filesystem::path song, bool shuffle = false) = 0; // de la biblioteca local; enciende la emisora
    virtual void list_renamed(const std::string& from, const std::string& to) = 0;
    virtual void change(Setting s, int dir) = 0;       // dir 0 = aceptar
    virtual Row row(Setting s) const = 0;
    virtual std::string help(Setting s) const = 0;
    virtual std::string status_line() const = 0;       // situación y estado de la fuente
    virtual float volume() const = 0;                  // el de la fuente elegida; -1 si no se controla desde aquí
    // Accesos a Spotify: abrirlos lleva a la aplicación oficial.
    virtual const std::vector<Link>& links() const = 0;
    virtual void add_link() = 0;                       // el enlace que haya en el portapapeles
    virtual void name_link(const std::string& uri, const std::string& name) = 0; // vacío: quitarlo
    virtual void open_outside(const std::string& uri) = 0;
};

// Vice Music: la aplicación de música del móvil. Solo navegación y contenido; el sonido es de Engine y el dibujo de scene.
class MusicApp final : public PhoneApp {
public:
    explicit MusicApp(MusicHost& host) : h_(host) { reset(); }
    const char* name() const override { return "Vice Music"; }
    void open(double now) override;
    void close() override;
    bool input(const Input& in, double now) override;
    void render(View& v, double now) override;
    void start_typing(double now) { typed_at_ = now; } // desde aquí las letras del teclado son texto, no controles
    bool typing(double now) const override { return wants_text() && now - typed_at_ < 8; }
    bool wants_text() const override;
    enum Tab { Home, Search, Library, Player, Settings, kTabs };
    void show(Tab t); // también para pruebas

private:
    enum class Kind { Home, Search, Library, Player, Settings, Rules, Songs, Artists, Albums, Lists, Tracks, History, Queue, SongMenu, PickList, ListMenu, Confirm, Name, Links, LinkMenu };
    struct Page {
        Kind kind;
        std::string key;            // lista, artista o álbum
        std::filesystem::path song;
        std::string what;           // Confirm y Name: qué se hará
        int selected = 0;
    };
    enum class Act {
        None, Go, Play, Shuffle, Set, PlaySong, PlayQueued, PlayNext, AddQueue, Favorite, AddTo, RemoveFrom, MoveUp, MoveDown, NewList, Rename, Delete,
        ClearHistory, ClearQueue, Unqueue, Yes, No, OpenPlayer, Resume, OpenLink, AddLink, DropLink,
    };
    struct Entry {
        Row row;
        Act act = Act::None;
        Page to{};                  // Go y Name
        std::string key;
        std::filesystem::path song;
        size_t at = 0;              // posición en la cola
        Setting set = Setting::Station;
        std::string help;
    };
    // Contenido de una pantalla. Solo se crean las filas que se ven.
    struct Content {
        int size = 0;
        std::function<Entry(int)> at;
    };
    Content content(const Page& p);
    Entry song_entry(const LibraryPtr& lib, size_t id, const std::string& key) const;
    Entry link_entry(const Link& l) const;
    Entry list_entry(const LibraryPtr& lib, const TrackList& l) const;
    static Entry go(Icon i, std::string label, Page to, std::string value = {});
    static Entry title(std::string text) { Entry e; e.row.label = std::move(text); e.row.title = true; return e; }

    void reset();
    Page& page() { return stacks_[size_t(tab_)].back(); }
    const Page& page() const { return stacks_[size_t(tab_)].back(); }
    void push(Page p);
    bool pop();
    void moved(int slide) { ++serial_; slide_ = slide; want_art(); }
    void want_art();
    void select(int row, int step);
    void run(const Entry& e, int dir);
    void options(const Entry& e);
    bool in_list(Nav n);
    bool in_player(Nav n);
    bool in_keys(Nav n);
    void press(int key);
    void edit_text(char c);
    void finish_name();
    std::string& text() { return page().kind == Kind::Search ? query_ : name_; }
    void transport(View& v) const;

    MusicHost& h_;
    std::array<std::vector<Page>, kTabs> stacks_;
    int tab_ = Home, slide_ = 0;
    uint32_t serial_ = 1;
    bool keys_ = false;             // el foco está en el teclado
    int key_ = 10;
    std::string query_, name_;
    double typed_at_ = -100, now_ = 0;
    int focus_ = 1, column_ = 2;    // reproductor
    double seek_to_ = 0, seek_at_ = -100;
};

} // namespace va
