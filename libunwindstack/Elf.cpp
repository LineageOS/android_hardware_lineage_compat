#include <unwindstack/Elf.h>
#include <unwindstack/MapInfo.h>

extern "C" uint64_t _ZN11unwindstack3Elf8GetRelPcEmPNS_7MapInfoE(
        unwindstack::Elf* thisptr, uint64_t pc,
        unwindstack::MapInfo* map_info) {
    return pc - map_info->start() +
            thisptr->GetLoadBias() + map_info->elf_offset();
}
