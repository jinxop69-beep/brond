#pragma once
// Iconos propios de Vice Music sobre una rejilla de 24 x 24. M mover, L línea, C curva, O círculo (centro y radio), Z cerrar.
#include "core/view.h"
#include <cctype>
#include <cstdlib>

namespace va {

struct IconArt {
    const char* fill; // relleno
    const char* line; // trazo de 1,8
};

inline IconArt icon_art(Icon i) {
    switch (i) {
    case Icon::None: return {"", ""};
    case Icon::Home: return {"", "M 4 11 L 12 4 L 20 11 L 20 20 L 14.5 20 L 14.5 14 L 9.5 14 L 9.5 20 L 4 20 Z"};
    case Icon::Search: return {"", "O 10.5 10.5 6 M 15 15 L 20 20"};
    case Icon::Library: return {"", "M 5 4 L 5 20 M 10 4 L 10 20 M 14.5 5 L 19 19.5"};
    case Icon::Note: return {"O 7.5 17.5 3 O 17 15.5 3", "M 10.2 17.5 L 10.2 6 L 19.7 4 L 19.7 15.5"};
    case Icon::Gear: return {"O 9 7 2.6 O 15.5 17 2.6", "M 3.5 7 L 6 7 M 12 7 L 20.5 7 M 3.5 17 L 12.5 17 M 18.5 17 L 20.5 17"};
    case Icon::Heart: return {"", "M 12 20 C 4 14.5 3 11 3.5 8.5 C 4.3 4.5 9.5 3.5 12 7.5 C 14.5 3.5 19.7 4.5 20.5 8.5 C 21 11 20 14.5 12 20 Z"};
    case Icon::HeartFull: return {"M 12 20 C 4 14.5 3 11 3.5 8.5 C 4.3 4.5 9.5 3.5 12 7.5 C 14.5 3.5 19.7 4.5 20.5 8.5 C 21 11 20 14.5 12 20 Z", ""};
    case Icon::List: return {"O 5 6.5 1.4 O 5 12 1.4 O 5 17.5 1.4", "M 9.5 6.5 L 20 6.5 M 9.5 12 L 20 12 M 9.5 17.5 L 20 17.5"};
    case Icon::Clock: return {"", "O 12 12 8.2 M 12 7 L 12 12.4 L 15.6 14.4"};
    case Icon::Play: return {"M 7.5 4.5 L 19.5 12 L 7.5 19.5 Z", ""};
    case Icon::Pause: return {"M 6.5 5 L 10.3 5 L 10.3 19 L 6.5 19 Z M 13.7 5 L 17.5 5 L 17.5 19 L 13.7 19 Z", ""};
    case Icon::Next: return {"M 5 5.5 L 15 12 L 5 18.5 Z M 16.6 5.5 L 19 5.5 L 19 18.5 L 16.6 18.5 Z", ""};
    case Icon::Prev: return {"M 19 5.5 L 9 12 L 19 18.5 Z M 5 5.5 L 7.4 5.5 L 7.4 18.5 L 5 18.5 Z", ""};
    case Icon::Shuffle: return {"", "M 3.5 7 L 7.5 7 L 15 17 L 20 17 M 3.5 17 L 7.5 17 L 9.5 14.3 M 12.8 9.8 L 15 7 L 20 7 M 17.5 4.5 L 20 7 L 17.5 9.5 M 17.5 14.5 L 20 17 L 17.5 19.5"};
    case Icon::Repeat: return {"", "M 4 12 L 4 7 L 19 7 M 16.5 4.5 L 19 7 L 16.5 9.5 M 20 12 L 20 17 L 5 17 M 7.5 14.5 L 5 17 L 7.5 19.5"};
    case Icon::RepeatOne: return {"", "M 4 12 L 4 7 L 19 7 M 16.5 4.5 L 19 7 L 16.5 9.5 M 20 12 L 20 17 L 5 17 M 7.5 14.5 L 5 17 L 7.5 19.5 M 11 10.8 L 12.4 10 L 12.4 14.4"};
    case Icon::Queue: return {"M 15 12.5 L 21 16 L 15 19.5 Z", "M 4 6 L 20 6 M 4 11 L 12.5 11 M 4 16 L 11.5 16"};
    case Icon::Plus: return {"", "M 12 5 L 12 19 M 5 12 L 19 12"};
    case Icon::Person: return {"", "O 12 8 3.8 M 4.5 20 C 5 15.5 8 14 12 14 C 16 14 19 15.5 19.5 20"};
    case Icon::Disc: return {"O 12 12 2", "O 12 12 8.2"};
    case Icon::Chevron: return {"", "M 14.5 5 L 8 12 L 14.5 19"};
    case Icon::Check: return {"", "M 5 12.5 L 10 17.5 L 19.5 7"};
    case Icon::Trash: return {"", "M 4.5 7 L 19.5 7 M 9 7 L 9 4.5 L 15 4.5 L 15 7 M 6.5 7 L 7.5 20 L 16.5 20 L 17.5 7"};
    case Icon::Pencil: return {"", "M 4.5 19.5 L 5.5 15 L 15.5 5 L 19 8.5 L 9 18.5 Z"};
    case Icon::Car: return {"O 7.5 16.8 1.9 O 16.5 16.8 1.9", "M 3.5 16 L 3.5 11.5 L 6 11 L 8 6.5 L 16 6.5 L 18.5 11 L 20.5 12 L 20.5 16 M 6 11 L 18.5 11"};
    case Icon::Headphones: return {"M 3.5 13.5 L 7.5 13.5 L 7.5 20 L 3.5 20 Z M 16.5 13.5 L 20.5 13.5 L 20.5 20 L 16.5 20 Z", "M 4.4 14 C 3.5 2 20.5 2 19.6 14"};
    case Icon::Speaker: return {"M 3.5 9 L 7 9 L 12 4.5 L 12 19.5 L 7 15 L 3.5 15 Z", "M 15 9 C 16.7 10.5 16.7 13.5 15 15 M 17.5 6.5 C 21 9.5 21 14.5 17.5 17.5"};
    case Icon::Phone: return {"O 12 17.4 1", "M 7 3.5 L 17 3.5 L 17 20.5 L 7 20.5 Z"};
    case Icon::Refresh: return {"", "M 19 12 C 19 21 5 21 5 12 C 5 4 14 3 17.5 7.5 M 17.8 3.8 L 17.8 8 L 13.6 8"};
    case Icon::Up: return {"", "M 12 19.5 L 12 5 M 6 11 L 12 5 L 18 11"};
    case Icon::Down: return {"", "M 12 4.5 L 12 19 M 6 13 L 12 19 L 18 13"};
    case Icon::Cross: return {"", "M 6 6 L 18 18 M 18 6 L 6 18"};
    case Icon::Swim: return {"O 17 7.5 2.2", "M 3.5 13 L 9 8 L 14 13 M 3.5 17.5 C 6 15 8 20 11 17.5 C 14 15 16 20 20.5 17"};
    case Icon::Chat: return {"", "M 4 5 L 20 5 L 20 15.5 L 11 15.5 L 7 19.5 L 7 15.5 L 4 15.5 Z"};
    case Icon::Film: return {"", "M 4 5 L 20 5 L 20 19 L 4 19 Z M 8 5 L 8 19 M 16 5 L 16 19 M 4 12 L 8 12 M 16 12 L 20 12"};
    case Icon::Shield: return {"", "M 12 3.5 L 19 6 L 19 11.5 C 19 16 16 19 12 20.5 C 8 19 5 16 5 11.5 L 5 6 Z"};
    case Icon::Erase: return {"", "M 8.5 6 L 20 6 L 20 18 L 8.5 18 L 3.5 12 Z M 12 9.7 L 16.5 14.3 M 16.5 9.7 L 12 14.3"};
    case Icon::Space: return {"", "M 4 11 L 4 16 L 20 16 L 20 11"};
    }
    return {"", ""};
}

// f(orden, números). false si el texto no está bien formado.
template <class F> bool each_step(const char* p, F f) {
    while (*p) {
        if (*p == ' ') { ++p; continue; }
        const char op = *p++;
        const int n = op == 'M' || op == 'L' ? 2 : op == 'C' ? 6 : op == 'O' ? 3 : op == 'Z' ? 0 : -1;
        if (n < 0) return false;
        float v[6] = {};
        for (int i = 0; i < n; ++i) {
            char* end = nullptr;
            v[i] = std::strtof(p, &end);
            if (end == p) return false;
            p = end;
        }
        f(op, v);
    }
    return true;
}

} // namespace va
