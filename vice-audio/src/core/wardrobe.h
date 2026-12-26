#pragma once
// Vestuario del personaje, solo lectura: ¿lleva puestos unos auriculares?
// La forma de recorrerlo, la disposición de los registros y los identificadores proceden del menú oficial de VISE
// (plugins/vise-menu, licencia MIT; texto en third_party/vise-sdk/LICENSE).
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace va {

using ItemGuid = std::array<uint64_t, 2>;
struct alignas(16) InvRecord {
    uint8_t b[128]{};
    uint32_t u32(size_t at) const { uint32_t v; std::memcpy(&v, b + at, 4); return v; }
    ItemGuid guid() const { ItemGuid g; std::memcpy(g.data(), b, 16); return g; }
    ItemGuid parent() const { ItemGuid g; std::memcpy(g.data(), b + 0x14, 16); return g; }
    uint32_t item() const { return u32(0x10); }
    bool worn() const { return b[0x28] != 0; }
    uint32_t children() const { return u32(0x38); }
};

constexpr uint32_t kJason = 0x072B3FF4, kLucia = 0xD058819F;
constexpr uint32_t kInvCharacter = 0x4F31C2D3, kInvWardrobe = 0x350BCC77, kInvWardrobeSlot = 0x3DABBFA7;
constexpr uint32_t kBodyJason = 0x28B9713F, kBodyLucia = 0xF31883A7;
// "Clef Earbuds" y "Clef Headphones": seis colores de cada uno, para Jason y para Lucía.
constexpr uint32_t kHeadphones[] = {
    0x2B6BA4B2, 0x4389A18C, 0x70E4AFA7, 0xE2A45FC7, 0x3EC3CB62, 0x946EC35D, 0x1C9106FD, 0x8F1038A0,
    0x5D49550B, 0xF9FDC1D7, 0x4FC76D69, 0x672D68D3, 0xDE6DE310, 0xFD5152D1, 0x397E1933, 0xC645E4BB,
    0xAC1F7E74, 0xB45840E0, 0x58A3096F, 0x6CE98009, 0xD0B5479F, 0xEB352E99, 0x6AD3ADD0, 0x9BDFDDF5};
constexpr bool is_headphones(uint32_t item) { return std::find(std::begin(kHeadphones), std::end(kHeadphones), item) != std::end(kHeadphones); }

// Recorre el vestuario por partes, unas pocas consultas por fotograma, y después solo relee los auriculares que
// ha encontrado. Inv ofrece:
//   int32_t id();  bool find(int32_t inv, uint32_t item, uint32_t slot, ItemGuid& out);
//   bool item(int32_t inv, const ItemGuid&, InvRecord& out);  bool child(int32_t inv, const ItemGuid&, int32_t index, InvRecord& out);
class Wardrobe {
public:
    static constexpr int kBudget = 16; // consultas por fotograma mientras busca

    // 1 puestos, 0 no, -1 desconocido.
    template <class Inv> int step(Inv& inv, uint32_t character, double now) {
        if (character != who_) { reset(); who_ = character; }
        if (phase_ != Phase::Idle) scan(inv, now);
        else if (now >= next_scan_) begin(inv, now);
        else if (known_ && now >= next_look_) look(inv, now);
        return worn_;
    }
    bool scanning() const { return phase_ != Phase::Idle; }
    size_t owned() const { return owned_.size(); }

private:
    enum class Phase { Idle, Root, Characters, Items };
    struct Node { ItemGuid guid{}; uint32_t count = 0; };
    struct Found { Node node; int sex = 0; std::vector<ItemGuid> owned; bool worn = false; };

    void reset() { *this = Wardrobe{}; }
    void give_up(double now) { // el juego aún no lo tiene listo, o no es como se espera
        phase_ = Phase::Idle;
        known_ = false;
        worn_ = -1;
        next_scan_ = now + (++fails_ < 5 ? 2 : 60);
    }
    template <class Inv> void begin(Inv& inv, double now) {
        chars_.clear(); found_.clear();
        at_ = index_ = 0;
        id_ = inv.id();
        InvRecord r;
        ItemGuid g{};
        if (id_ == 0 || id_ == -1 || !inv.find(id_, kInvWardrobe, kInvWardrobeSlot, g) || !inv.item(id_, g, r)) return give_up(now);
        for (int up = 0; up < 8 && r.parent() != ItemGuid{}; ++up) {
            g = r.parent();
            if (!inv.item(id_, g, r)) return give_up(now);
        }
        root_ = {g, std::min(r.children(), 64u)};
        phase_ = Phase::Root;
    }
    template <class Inv> void scan(Inv& inv, double now) {
        InvRecord r;
        for (int n = 0; n < kBudget && phase_ != Phase::Idle; ++n) switch (phase_) {
            case Phase::Root:
                if (index_ >= root_.count) { phase_ = Phase::Characters; at_ = index_ = 0; break; }
                if (inv.child(id_, root_.guid, int32_t(index_++), r) && r.item() == kInvCharacter) chars_.push_back({r.guid(), std::min(r.children(), 256u)});
                break;
            case Phase::Characters:
                if (at_ >= chars_.size()) { phase_ = Phase::Items; at_ = index_ = 0; break; }
                if (index_ >= chars_[at_].count) { ++at_; index_ = 0; break; }
                if (inv.child(id_, chars_[at_].guid, int32_t(index_++), r) && r.item() == kInvWardrobe)
                    found_.push_back({{r.guid(), std::min(r.children(), 8192u)}, 0, {}, false});
                break;
            case Phase::Items: {
                if (at_ >= found_.size()) { finish(now); break; }
                Found& f = found_[at_];
                if (index_ >= f.node.count) { ++at_; index_ = 0; break; }
                if (!inv.child(id_, f.node.guid, int32_t(index_++), r)) break;
                if (r.item() == kBodyJason) f.sex = 1;
                else if (r.item() == kBodyLucia) f.sex = 2;
                else if (is_headphones(r.item())) { f.owned.push_back(r.guid()); f.worn = f.worn || r.worn(); }
                break;
            }
            case Phase::Idle: break;
            }
    }
    void finish(double now) {
        const int sex = who_ == kJason ? 1 : who_ == kLucia ? 2 : 0;
        Found* mine = nullptr;
        for (Found& f : found_) if (sex && f.sex == sex) { mine = &f; break; }
        if (!mine && found_.size() == 1 && !(sex && found_[0].sex)) mine = &found_[0];
        if (!mine) return give_up(now); // no se sabe de quién es: mejor no adivinar
        phase_ = Phase::Idle;
        closet_ = mine->node;
        owned_ = std::move(mine->owned);
        worn_ = mine->worn;
        known_ = true;
        fails_ = 0;
        next_look_ = now + 0.5;
        next_scan_ = now + 120;
    }
    template <class Inv> void look(Inv& inv, double now) {
        next_look_ = now + 0.5;
        InvRecord r;
        // Si ha comprado o vendido algo, se vuelve a recorrer.
        if (!inv.item(id_, closet_.guid, r) || std::min(r.children(), 8192u) != closet_.count) { next_scan_ = now; return; }
        bool on = false;
        for (const ItemGuid& g : owned_) {
            if (!inv.item(id_, g, r) || !is_headphones(r.item())) { next_scan_ = now; return; }
            on = on || r.worn();
        }
        worn_ = on;
    }

    uint32_t who_ = 0;
    Phase phase_ = Phase::Idle;
    int32_t id_ = 0;
    int worn_ = -1, fails_ = 0;
    bool known_ = false;
    double next_scan_ = 0, next_look_ = 0;
    size_t at_ = 0;
    uint32_t index_ = 0;
    Node root_, closet_;
    std::vector<Node> chars_;
    std::vector<Found> found_;
    std::vector<ItemGuid> owned_;
};

} // namespace va
