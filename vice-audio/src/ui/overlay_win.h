#pragma once
#include "core/view.h"
#include <filesystem>
#include <functional>
#include <memory>

namespace va {

// Ventana por encima del juego, transparente al ratón y sin foco. Es un proceso de dibujo
// aparte: no engancha DXGI ni D3D12, por lo que no toca la cadena de presentación del port.
class Overlay {
public:
    explicit Overlay(std::function<View()> source);
    ~Overlay();
    void wake(); // llamar cuando haya algo que mostrar; barato
    bool failed() const; // no se pudo crear la ventana
private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

// Dibuja una vista en un PNG con el mismo código que la ventana.
bool render_view_png(const View& v, int game_w, int game_h, const std::filesystem::path& out);

} // namespace va
