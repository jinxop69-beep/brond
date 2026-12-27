#pragma once
#include "core/config.h"
#include "core/view.h"

namespace va {

// Lee teclado y mando solo cuando el juego tiene el foco. Hilo de script.
class InputReader {
public:
    explicit InputReader(const Config& c);
    ~InputReader();
    // text: hay un campo de texto en pantalla y las letras van a él.
    Input poll(double now, bool menu_open, bool text = false);

private:
    bool key(int vk);
    uint32_t pad();
    void lmb_hold(bool open);
    const Config c_;
    const bool pad_on_;
    bool typing_ = false, keyboard_ = false;
    bool down_[256] = {};
    uint32_t pad_prev_ = 0;
    double next_pad_scan_ = 0, now_ = 0;
    int pad_index_ = -1;
    Nav held_ = Nav::None;
    double repeat_at_ = 0;
    TapHold menu_pad_;
    void* xinput_ = nullptr;
    void* get_state_ = nullptr;
    bool holding_ = false, waiting_release_ = false;
    double release_until_ = 0;
};

} // namespace va
