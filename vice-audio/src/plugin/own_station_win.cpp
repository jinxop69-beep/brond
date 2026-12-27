#include "plugin/own_station_win.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <windows.h>

namespace va {
namespace {
bool read(const void* from, void* to, size_t n) {
    SIZE_T got = 0;
    return from && ReadProcessMemory(GetCurrentProcess(), from, to, n, &got) && got == n;
}

void call(const std::function<void()>& f) { f(); }
bool guarded(const std::function<void()>* f) {
#ifdef _MSC_VER
    __try { call(*f); } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) { return false; }
#else
    call(*f);
#endif
    return true;
}

// Dónde aparece, solo en las secciones de código. Se copia por trozos: una página ilegible no detiene nada.
std::vector<size_t> find_code(const uint8_t* base, size_t size, const char* pattern) {
    std::vector<size_t> out;
    uint8_t head[0x1000];
    if (!read(base, head, sizeof head)) return out;
    IMAGE_DOS_HEADER dos;
    std::memcpy(&dos, head, sizeof dos);
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 || size_t(dos.e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > sizeof head) return out;
    IMAGE_NT_HEADERS64 nt;
    std::memcpy(&nt, head + dos.e_lfanew, sizeof nt);
    if (nt.Signature != IMAGE_NT_SIGNATURE) return out;
    size_t at = size_t(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    constexpr size_t kChunk = 1 << 20, kOver = 64;
    std::vector<uint8_t> buf(kChunk + kOver);
    for (int s = 0; s < nt.FileHeader.NumberOfSections && at + sizeof(IMAGE_SECTION_HEADER) <= sizeof head; ++s, at += sizeof(IMAGE_SECTION_HEADER)) {
        IMAGE_SECTION_HEADER h;
        std::memcpy(&h, head + at, sizeof h);
        if (!(h.Characteristics & IMAGE_SCN_MEM_EXECUTE) || h.VirtualAddress >= size) continue;
        const size_t end = std::min(size, size_t(h.VirtualAddress) + h.Misc.VirtualSize);
        for (size_t o = h.VirtualAddress; o < end; o += kChunk) {
            const size_t n = std::min(kChunk + kOver, end - o);
            if (read(base + o, buf.data(), n)) { find_bytes(buf.data(), n, pattern, o, out); continue; }
            for (size_t p = 0; p < std::min(kChunk, n); p += 0x1000) { // hay páginas sin leer: una a una
                const size_t m = std::min(size_t(0x1000 + kOver), n - p);
                if (read(base + o + p, buf.data(), m) || read(base + o + p, buf.data(), std::min(size_t(0x1000), m))) find_bytes(buf.data(), std::min(size_t(0x1000), m), pattern, o + p, out);
            }
        }
    }
    std::sort(out.begin(), out.end()); // los trozos se solapan
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}
} // namespace

void scan_radio(RadioScan& out, uint64_t image, uint64_t size) noexcept {
    try {
        const auto* base = reinterpret_cast<const uint8_t*>(uintptr_t(image));
        const auto a = find_code(base, size_t(size), kManagerPattern), b = find_code(base, size_t(size), kBuildPattern);
        const auto jump = [&](size_t next) { // destino de una dirección relativa de 4 bytes que acaba en next
            int32_t rel = 0;
            const int64_t to = read(base + next - 4, &rel, 4) ? int64_t(next) + rel : -1;
            return to > 0 && uint64_t(to) + 8 <= size ? const_cast<uint8_t*>(base) + to : nullptr;
        };
        if (a.size() != 1 || b.size() != 1) out.trouble = "esta version del juego no tiene el codigo de radio conocido (" + std::to_string(a.size()) + " y " + std::to_string(b.size()) + " coincidencias)";
        else {
            uint8_t *m = jump(a[0] + 7), *alloc = jump(b[0] + 10), *build = jump(b[0] + 29);
            if (!m || !alloc || !build) out.trouble = "direcciones fuera del juego";
            out.code.manager = reinterpret_cast<uint8_t* const*>(m);
            std::memcpy(&out.code.alloc, &alloc, sizeof alloc);
            std::memcpy(&out.code.build, &build, sizeof build);
        }
    } catch (...) { out.trouble = "sin memoria para buscar"; }
    out.done = true;
}

OwnStation::Env own_station_env(std::function<void(const std::string&)> log) {
    return {read, [](size_t n) { return VirtualAlloc(nullptr, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); },
            [](const std::function<void()>& f) { return guarded(&f); }, std::move(log)};
}

} // namespace va
