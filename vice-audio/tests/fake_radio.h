#pragma once
#include "plugin/own_station.h"
#include <cstring>
#include <memory>
#include <string>
#include <vector>
using namespace va;

// Memoria de radio de mentira con la disposición documentada. No demuestra cómo reacciona el juego.
constexpr uint32_t kMine = 0x4C41424D;
struct FakeRadio {
    alignas(8) uint8_t manager[0x2000] = {};
    uint8_t* slot = manager;
    std::vector<std::unique_ptr<uint8_t[]>> blocks;
    std::vector<uint8_t> names;
    std::vector<std::string> log;
    int writes = 0, built = 0;
    bool readable = true, build_ok = true;
    static inline FakeRadio* me = nullptr;
    template <class T> T get(size_t o) const { T v; std::memcpy(&v, manager + o, sizeof v); return v; }
    template <class T> void set(size_t o, T v) { std::memcpy(manager + o, &v, sizeof v); }
    uint8_t* block(size_t n) { blocks.push_back(std::make_unique<uint8_t[]>(n)); return blocks.back().get(); }
    explicit FakeRadio(int count = 141, int visible = 22, int named = 22) {
        me = this;
        names.resize(size_t(named) * 0x18);
        for (int i = 0; i < count; ++i) {
            uint8_t *o = block(0x660), *m = block(0x200);
            const uint32_t key = i == 3 ? 0x52D5C2C4 : i == 20 ? 0x8AA15692 : 0xE000 + uint32_t(i), order = uint32_t(i + 1) * 1000, flags = i < visible ? 0 : 4;
            for (int k = 0x14; k < 0x80; k += 4) std::memset(m + k, 0x5A, 4);
            m[0] = 0x10; std::memcpy(m + 1, &flags, 4); std::memcpy(m + 8, &key, 4); std::memcpy(m + 12, &order, 4);
            std::memcpy(o + 0x360, &m, 8);
            set(0x40 + size_t(i) * 8, o);
            if (i < named) { const uint64_t icon = 0x1000 + uint64_t(i); uint8_t* e = &names[size_t(i) * 0x18]; std::memcpy(e, &key, 4); std::memcpy(e + 4, &key, 4); std::memcpy(e + 8, &icon, 8); }
        }
        set(8, names.data()); set(0x10, uint16_t(named)); set(0x12, uint16_t(named));
        set(0x840, uint32_t(count)); set(0x964, uint32_t(visible));
    }
    uint32_t key(uint32_t i) const { const uint8_t* m; std::memcpy(&m, get<uint8_t*>(0x40 + i * 8) + 0x360, 8); uint32_t k; std::memcpy(&k, m + 8, 4); return k; }
    uint32_t order(uint32_t i) const { const uint8_t* m; std::memcpy(&m, get<uint8_t*>(0x40 + i * 8) + 0x360, 8); uint32_t k; std::memcpy(&k, m + 12, 4); return k; }
    void sort(bool show) { // lo que el juego hace con la marca: visibles primero, por orden
        const uint32_t n = get<uint32_t>(0x840);
        uint8_t* last = get<uint8_t*>(0x40 + (n - 1) * 8);
        set(0x978, uint8_t(0));
        if (!show || key(n - 1) != kMine) return;
        for (uint32_t i = n - 1; i > 22; --i) set(0x40 + i * 8, get<uint8_t*>(0x40 + (i - 1) * 8));
        set(0x40 + 22 * 8, last); set(0x964, uint32_t(23));
    }
    static void* alloc(size_t n) { return n == 0x660 ? me->block(n) : nullptr; }
    static void build(void* o, const void* m) { ++me->built; if (me->build_ok) std::memcpy(static_cast<uint8_t*>(o) + 0x360, &m, 8); }
    OwnStation station() {
        return OwnStation({[this](const void* p, void* o, size_t n) { if (!readable || !p) return false; std::memcpy(o, p, n); return true; }, [this](size_t n) { return block(n); },
                           [](const std::function<void()>& f) { f(); return true; }, [this](const std::string& l) { log.push_back(l); }, [this] { ++writes; }},
                          {&slot, alloc, build});
    }
    bool said(const char* t) const { for (auto& l : log) if (l.find(t) != std::string::npos) return true; return false; }
};
