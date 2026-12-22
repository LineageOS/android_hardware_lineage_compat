#include <unwindstack/Elf.h>
#include <unwindstack/MapInfo.h>

extern "C" uint64_t _ZNK11unwindstack3Elf8GetRelPcEmPNS_7MapInfoE(
        const unwindstack::Elf* thisptr, uint64_t pc,
        unwindstack::MapInfo* map_info);

extern "C" uint64_t _ZN11unwindstack3Elf8GetRelPcEmPNS_7MapInfoE(
        unwindstack::Elf* thisptr, uint64_t pc,
        unwindstack::MapInfo* map_info) {
    return _ZNK11unwindstack3Elf8GetRelPcEmPNS_7MapInfoE(
            thisptr, pc, map_info);
}
