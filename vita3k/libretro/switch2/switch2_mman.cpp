// Switch 2 (libounce): mmap and friends for Vita3K (see include/sys/mman.h).
//
// The guest's 4 GB address space is one PROT_NONE mapping (mem.cpp). It is
// reserved in the alias region, where svcMapPhysicalMemory maps free
// physical memory into a range made accessible, a run of pages at a time
// (the stack region has no room for 4 GB). Where that is refused, the
// region is in the stack region instead and gets heap memory mapped in with
// svcMapMemory. Each page is mapped once and stays until munmap.
// madvise(DONTNEED) zeroes. Other anonymous mappings are plain heap blocks.
#include <sys/mman.h>

#include <switch.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <cstring>
#include <mutex>
#include <vector>

namespace {

constexpr size_t PAGE = 0x1000;

struct Run {
    uintptr_t dst;
    void *src;
    size_t size;
};

struct Region {
    uintptr_t base;
    size_t size;
    VirtmemReservation *reservation; // stack region; null in the alias region
    bool physical;                   // svcMapPhysicalMemory
    std::vector<bool> mapped; // per page
    std::vector<Run> runs;
};

struct Block {
    void *ptr;
    size_t size;
};

std::mutex lock;

} // namespace

// what the last reservation and failed commit did, for Vita3K's error line
extern "C" char switch2_mman_status[512];
char switch2_mman_status[512];

namespace {

void note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void note(const char *fmt, ...) {
    const size_t at = strnlen(switch2_mman_status, sizeof(switch2_mman_status));
    if (at + 2 >= sizeof(switch2_mman_status))
        return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(switch2_mman_status + at, sizeof(switch2_mman_status) - at, fmt, ap);
    va_end(ap);
}
std::vector<Region> regions;
std::vector<Block> blocks;

Region *find_region(uintptr_t a) {
    for (auto &r : regions)
        if (a >= r.base && a < r.base + r.size)
            return &r;
    return nullptr;
}

// maps pages [first, last) of the region that are not mapped yet
bool commit(Region &r, size_t first, size_t last) {
    size_t p = first;
    while (p < last) {
        if (r.mapped[p]) {
            p++;
            continue;
        }
        size_t q = p;
        while (q < last && !r.mapped[q])
            q++;
        const size_t size = (q - p) * PAGE;
        const uintptr_t at = r.base + p * PAGE;
        if (r.physical) {
            const Result rc = svcMapPhysicalMemory(reinterpret_cast<void *>(at), size);
            if (R_FAILED(rc)) {
                note(" | MapPhysicalMemory(%#lx, %#zx) = %#x", (unsigned long)at, size, rc);
                return false;
            }
            memset(reinterpret_cast<void *>(at), 0, size);
            r.runs.push_back({ at, nullptr, size });
            for (size_t i = p; i < q; i++)
                r.mapped[i] = true;
            p = q;
            continue;
        }
        void *src = aligned_alloc(PAGE, size);
        if (!src) {
            note(" | heap %#zx: none", size);
            return false;
        }
        memset(src, 0, size);
        const uintptr_t dst = r.base + p * PAGE;
        const Result rc = svcMapMemory(reinterpret_cast<void *>(dst), src, size);
        if (R_FAILED(rc)) {
            note(" | MapMemory(%#lx, %#zx) = %#x", (unsigned long)dst, size, rc);
            free(src);
            return false;
        }
        r.runs.push_back({ dst, src, size });
        for (size_t i = p; i < q; i++)
            r.mapped[i] = true;
        p = q;
    }
    return true;
}

// A free range of len bytes in the alias region where svcMapPhysicalMemory
// works (tried with one page), or 0
uintptr_t alias_range(size_t len) {
    u64 base = 0, size = 0;
    if (R_FAILED(svcGetInfo(&base, InfoType_AliasRegionAddress, CUR_PROCESS_HANDLE, 0)) ||
        R_FAILED(svcGetInfo(&size, InfoType_AliasRegionSize, CUR_PROCESS_HANDLE, 0)) || size < len) {
        note(" | alias region %#lx+%#lx too small", (unsigned long)base, (unsigned long)size);
        return 0;
    }
    const u64 align = 0x200000;
    u64 at = (base + align - 1) & ~(align - 1);
    while (at + len <= base + size) {
        // the whole range unmapped, and not one of ours
        u64 a = at;
        bool free_range = true;
        while (a < at + len) {
            MemoryInfo mi;
            u32 pi;
            if (R_FAILED(svcQueryMemory(&mi, &pi, a)))
                return 0;
            if (mi.type != MemType_Unmapped) {
                free_range = false;
                at = (mi.addr + mi.size + align - 1) & ~(align - 1);
                break;
            }
            a = mi.addr + mi.size;
        }
        for (const auto &r : regions)
            if (at < r.base + r.size && r.base < at + len) {
                free_range = false;
                at = (r.base + r.size + align - 1) & ~(align - 1);
            }
        if (!free_range)
            continue;
        const Result rc = svcMapPhysicalMemory(reinterpret_cast<void *>(at), PAGE);
        if (R_FAILED(rc)) {
            note(" | alias probe at %#lx = %#x", (unsigned long)at, rc);
            return 0;
        }
        svcUnmapPhysicalMemory(reinterpret_cast<void *>(at), PAGE);
        return at;
    }
    return 0;
}

} // namespace

extern "C" {

void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off) {
    (void)addr;
    (void)off;
    if (!(flags & MAP_ANONYMOUS) || fd > 0 || len == 0) {
        errno = ENOSYS;
        return MAP_FAILED;
    }
    len = (len + PAGE - 1) & ~(PAGE - 1);
    std::lock_guard<std::mutex> guard(lock);
    if (prot == PROT_NONE) {
        {
            u64 total = 0, used = 0, sb = 0, ss = 0, hs = 0;
            svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
            svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
            svcGetInfo(&sb, InfoType_StackRegionAddress, CUR_PROCESS_HANDLE, 0);
            svcGetInfo(&ss, InfoType_StackRegionSize, CUR_PROCESS_HANDLE, 0);
            svcGetInfo(&hs, InfoType_HeapRegionSize, CUR_PROCESS_HANDLE, 0);
            note(" | memory %#lx used of %#lx, stack region %#lx+%#lx, heap region %#lx",
                 (unsigned long)used, (unsigned long)total, (unsigned long)sb, (unsigned long)ss, (unsigned long)hs);
        }
        if (const uintptr_t at = alias_range(len)) {
            note(" | %#zx reserved in the alias region at %#lx", len, (unsigned long)at);
            regions.push_back({ at, len, nullptr, true, std::vector<bool>(len / PAGE), {} });
            return reinterpret_cast<void *>(at);
        }
        virtmemLock();
        void *base = virtmemFindStack(len, PAGE);
        VirtmemReservation *rv = base ? virtmemAddReservation(base, len) : nullptr;
        virtmemUnlock();
        if (!rv) {
            note(" | %#zx: no room in the stack region", len);
            errno = ENOMEM;
            return MAP_FAILED;
        }
        note(" | %#zx reserved in the stack region at %p", len, base);
        regions.push_back({ reinterpret_cast<uintptr_t>(base), len, rv, false, std::vector<bool>(len / PAGE), {} });
        return base;
    }
    void *p = aligned_alloc(PAGE, len);
    if (!p) {
        errno = ENOMEM;
        return MAP_FAILED;
    }
    memset(p, 0, len);
    blocks.push_back({ p, len });
    return p;
}

int munmap(void *addr, size_t len) {
    (void)len;
    std::lock_guard<std::mutex> guard(lock);
    const uintptr_t a = reinterpret_cast<uintptr_t>(addr);
    for (size_t i = 0; i < regions.size(); i++) {
        Region &r = regions[i];
        if (r.base != a)
            continue;
        for (const Run &run : r.runs) {
            if (r.physical) {
                svcUnmapPhysicalMemory(reinterpret_cast<void *>(run.dst), run.size);
                continue;
            }
            svcUnmapMemory(reinterpret_cast<void *>(run.dst), run.src, run.size);
            free(run.src);
        }
        if (r.reservation) {
            virtmemLock();
            virtmemRemoveReservation(r.reservation);
            virtmemUnlock();
        }
        regions.erase(regions.begin() + i);
        return 0;
    }
    for (size_t i = 0; i < blocks.size(); i++) {
        if (blocks[i].ptr == addr) {
            free(addr);
            blocks.erase(blocks.begin() + i);
            return 0;
        }
    }
    errno = EINVAL;
    return -1;
}

int mprotect(void *addr, size_t len, int prot) {
    if (prot == PROT_NONE || len == 0)
        return 0;
    std::lock_guard<std::mutex> guard(lock);
    const uintptr_t a = reinterpret_cast<uintptr_t>(addr);
    Region *r = find_region(a);
    if (!r)
        return 0; // a heap block: always accessible
    const size_t first = (a - r->base) / PAGE;
    size_t last = (a - r->base + len + PAGE - 1) / PAGE;
    if (last > r->mapped.size())
        last = r->mapped.size();
    if (!commit(*r, first, last)) {
        errno = ENOMEM;
        return -1;
    }
    return 0;
}

int msync(void *, size_t, int) {
    return 0;
}

int madvise(void *addr, size_t len, int advice) {
    if (advice != MADV_DONTNEED)
        return 0;
    std::lock_guard<std::mutex> guard(lock);
    const uintptr_t a = reinterpret_cast<uintptr_t>(addr);
    Region *r = find_region(a);
    if (!r)
        return 0;
    const size_t first = (a - r->base) / PAGE;
    size_t last = (a - r->base + len + PAGE - 1) / PAGE;
    if (last > r->mapped.size())
        last = r->mapped.size();
    for (size_t p = first; p < last; p++)
        if (r->mapped[p])
            memset(reinterpret_cast<void *>(r->base + p * PAGE), 0, PAGE);
    return 0;
}

} // extern "C"
