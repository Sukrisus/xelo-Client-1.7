#include "skinlayers/game/GameModule.hpp"

#include <cstring>
#include <link.h>

namespace skinlayers::game {
namespace {

struct Search {
    GameModule* out;
};

bool endsWith(const char* s, const char* suffix) {
    const std::size_t a = std::strlen(s), b = std::strlen(suffix);
    return a >= b && std::memcmp(s + a - b, suffix, b) == 0;
}

std::string readBuildId(const dl_phdr_info* info) {
    static constexpr char kHex[] = "0123456789abcdef";
    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const ElfW(Phdr)& ph = info->dlpi_phdr[i];
        if (ph.p_type != PT_NOTE) continue;
        auto p = reinterpret_cast<const std::uint8_t*>(info->dlpi_addr + ph.p_vaddr);
        const std::uint8_t* end = p + ph.p_memsz;
        while (p + sizeof(ElfW(Nhdr)) <= end) {
            const auto* nh = reinterpret_cast<const ElfW(Nhdr)*>(p);
            const std::uint8_t* name = p + sizeof(ElfW(Nhdr));
            const std::uint8_t* desc = name + ((nh->n_namesz + 3u) & ~3u);
            const std::uint8_t* next = desc + ((nh->n_descsz + 3u) & ~3u);
            if (next > end) break;
            if (nh->n_type == NT_GNU_BUILD_ID && nh->n_namesz == 4 && std::memcmp(name, "GNU", 4) == 0) {
                std::string id;
                id.reserve(nh->n_descsz * 2);
                for (std::uint32_t k = 0; k < nh->n_descsz; ++k) {
                    id.push_back(kHex[desc[k] >> 4]);
                    id.push_back(kHex[desc[k] & 0xF]);
                }
                return id;
            }
            p = next;
        }
    }
    return {};
}

int onModule(dl_phdr_info* info, std::size_t, void* data) {
    auto* s = static_cast<Search*>(data);
    if (!info->dlpi_name || !endsWith(info->dlpi_name, "/libminecraftpe.so")) {
        if (!info->dlpi_name || std::strcmp(info->dlpi_name, "libminecraftpe.so") != 0) return 0;
    }
    s->out->base = info->dlpi_addr;
    s->out->path = info->dlpi_name;
    s->out->buildId = readBuildId(info);
    return 1;
}

} // namespace

GameModule GameModule::detect() {
    GameModule m;
    Search s{&m};
    dl_iterate_phdr(onModule, &s);
    if (m.base == 0) return m;
    for (const GameLayout* l : kKnownLayouts) {
        if (m.buildId == l->buildId) m.layout = l;
    }
    return m;
}

} // namespace skinlayers::game
