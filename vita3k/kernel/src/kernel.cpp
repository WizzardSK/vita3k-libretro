// Vita3K emulator project
// Copyright (C) 2026 Vita3K team
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

#ifdef TRACY_ENABLE
#include <tracy/Tracy.hpp>
#endif

#include <cpu/common.h>
#include <kernel/state.h>
#include <mem/functions.h>

#include <kernel/thread/thread_state.h>

#include <cpu/functions.h>
#include <mem/ptr.h>
#include <util/lock_and_find.h>
#include <util/log.h>

#include <SDL3/SDL_mutex.h>
#include <SDL3/SDL_thread.h>

#ifdef __SWITCH2__
#include <atomic>
#include <cstdint>
#include <cstdio>

// The two kernel calls, declared here rather than through <switch.h>: its
// Mutex and Event clash with Vita3K's own types of those names.
extern "C" {
uint32_t svcGetInfo(uint64_t *out, uint32_t id0, uint32_t handle, uint64_t id1);
uint32_t svcSetThreadCoreMask(uint32_t handle, int32_t preferred_core, uint64_t affinity_mask);
uint32_t svcGetThreadPriority(int32_t *out, uint32_t handle);
uint32_t svcQueryMemory(void *meminfo, uint32_t *pageinfo, uint64_t addr);
}
// libnx's MemoryInfo, under its own name (see above)
struct Switch2MemInfo {
    uint64_t addr, size;
    uint32_t type, attr, perm, ipc_refcount, device_refcount, padding;
};
extern std::atomic<bool> g_switch2_probe_mem_log;
extern void (*g_switch2_probe_device_check)(const char *where);
extern thread_local int g_switch2_probe_thread_no;

// Probe: the device is lost each time right after the game starts a burst of
// worker threads (one host thread each). What the process has used of its
// thread, memory, event and session limits as each one starts, and its priority.
static void switch2_probe_thread_limits(const std::string &name) {
    // The resource-limit calls ended the process (not allowed to homebrew):
    // the host threads the core has started, the process's memory use, and the
    // thread's priority instead.
    static std::atomic<unsigned> started{ 0 };
    const unsigned n = started.fetch_add(1) + 1;
    g_switch2_probe_thread_no = (int)n;
    if (!g_switch2_probe_mem_log)
        return;
    constexpr uint32_t info_total_memory = 6, info_used_memory = 7, cur_process = 0xFFFF8001, cur_thread = 0xFFFF8000;
    uint64_t total = 0, used = 0;
    svcGetInfo(&total, info_total_memory, cur_process, 0);
    svcGetInfo(&used, info_used_memory, cur_process, 0);
    int32_t prio = -1;
    svcGetThreadPriority(&prio, cur_thread);
    // where the kernel put this thread's stack (the regions beside it too)
    Switch2MemInfo mi = {}, below = {}, above = {};
    uint32_t pi = 0;
    const uint64_t sp = reinterpret_cast<uint64_t>(&mi);
    svcQueryMemory(&mi, &pi, sp);
    if (mi.addr)
        svcQueryMemory(&below, &pi, mi.addr - 1);
    svcQueryMemory(&above, &pi, mi.addr + mi.size);
    // the whole line with snprintf, handed to the log as one string: std::format with these
    // arguments pulled in basic_format_arg::_M_handle_unrecognized, which the Switch 2's
    // libstdc++ does not have
    char line[400];
    snprintf(line, sizeof(line), "Switch 2 probe: host thread #%d \"%s\" started (priority %d), process memory %llu of %llu MB, stack 0x%llX+0x%llX type %u (below 0x%llX+0x%llX type %u, above 0x%llX+0x%llX type %u)",
        (int)n, name.c_str(), (int)prio, (unsigned long long)(used >> 20), (unsigned long long)(total >> 20),
        (unsigned long long)mi.addr, (unsigned long long)mi.size, mi.type,
        (unsigned long long)below.addr, (unsigned long long)below.size, below.type,
        (unsigned long long)above.addr, (unsigned long long)above.size, above.type);
    LOG_INFO("{}", std::string(line));
    // Probe: does the thread's start alone lose the device (before it runs any guest code)?
    if (g_switch2_probe_device_check) {
        snprintf(line, sizeof(line), "host thread #%d start", (int)n);
        g_switch2_probe_device_check(line);
    }
}

// A Horizon thread runs only on the core it was made on unless its core mask
// says otherwise, so every guest thread (and RetroArch's own) shared one core,
// and the game's busy workers could starve the thread that keeps the GPU fed.
// Each guest thread may run on every core the process has, starting on a
// different one in turn.
static void switch2_use_all_cores() {
    constexpr uint32_t info_core_mask = 0, cur_process = 0xFFFF8001, cur_thread = 0xFFFF8000;
    uint64_t mask = 0;
    if (svcGetInfo(&mask, info_core_mask, cur_process, 0) != 0 || !mask)
        return;
    // Probe: the device is lost as the game starts its workers, and those busy
    // threads could land on core 3, where the system's own services run: keep
    // them to the application cores 0-2 when the process has any of them.
    const uint64_t all = mask;
    if (mask & 0x7)
        mask &= 0x7;
    static std::atomic<bool> said{ false };
    if (!said.exchange(true))
        LOG_INFO("Switch 2: process core mask 0x{:X}, guest threads on 0x{:X}", all, mask);
    static std::atomic<unsigned> next{ 1 };
    unsigned skip = next.fetch_add(1) % __builtin_popcountll(mask);
    int core = 0;
    for (uint64_t left = mask; left; left &= left - 1) {
        core = __builtin_ctzll(left);
        if (skip-- == 0)
            break;
    }
    const uint32_t rc = svcSetThreadCoreMask(cur_thread, core, mask);
    if (rc != 0)
        LOG_WARN("Switch 2: core mask 0x{:X} not set: 0x{:X}", mask, rc);
}
#endif

int CorenumAllocator::new_corenum() {
    const std::lock_guard<std::mutex> guard(lock);

    uint32_t size = 1;
    return alloc.allocate_from(0, size);
}

void CorenumAllocator::free_corenum(const int num) {
    const std::lock_guard<std::mutex> guard(lock);
    alloc.free(num, 1);
}

void CorenumAllocator::set_max_core_count(const std::size_t max) {
    const std::lock_guard<std::mutex> guard(lock);
    alloc.set_maximum(max);
}

// TODO implement cross platform debug thread name setter and eliminate SDL thread
struct ThreadParams {
    KernelState *kernel = nullptr;
    // Passed in rather than looked up, since the guest may delete the thread before it starts
    ThreadStatePtr thread;
    SDL_Semaphore *host_may_destroy_params = nullptr;
};

static int SDLCALL thread_function(void *data) {
    assert(data != nullptr);
    ThreadParams params = *static_cast<const ThreadParams *>(data);
    SDL_SignalSemaphore(params.host_may_destroy_params);
    ThreadStatePtr thread = std::move(params.thread);
#ifdef __SWITCH2__
    switch2_use_all_cores();
    switch2_probe_thread_limits(thread->name);
#endif
#ifdef TRACY_ENABLE
    if (!thread->name.empty()) {
        tracy::SetThreadName(thread->name.c_str());
    } else {
        std::string th_name = "TID:" + std::to_string(thread->id);
        tracy::SetThreadName(th_name.c_str());
    }
#endif

    thread->run_loop();
    const uint32_t r0 = read_reg(*thread->cpu, 0);
    const SceUID id = thread->id;
    const int processor_id = get_processor_id(*thread->cpu);
    // release our reference first so the erase below destroys the ThreadState before process_exit() is woken
    thread.reset();

    {
        std::lock_guard<std::mutex> lock(params.kernel->mutex);
        params.kernel->threads.erase(id);
        params.kernel->corenum_allocator.free_corenum(processor_id);
        params.kernel->thread_deleted_cond.notify_all();
    }

    return r0;
}

KernelState::KernelState()
    : debugger(*this) {
}

bool KernelState::init(MemState &mem, const CallImportFunc &call_import, bool cpu_opt) {
    corenum_allocator.set_max_core_count(MAX_CORE_COUNT);
    start_tick = rtc_get_ticks(rtc_base_ticks());
    base_tick = { rtc_base_ticks() };
    this->call_import = call_import;
    this->cpu_opt = cpu_opt;

    // Generate halt instruction (NOP + WFI)
    halt_instruction = alloc_block(mem, 4, "halt_instruction");
    const auto halt_ptr = halt_instruction.get_ptr<uint16_t>().get(mem);
    halt_ptr[0] = 0xBF00; // NOP
    halt_ptr[1] = 0xBF30; // WFI
    halt_instruction_pc = halt_instruction.get() | 1; // thumb mode pc

    return true;
}

void KernelState::load_process_param(MemState &mem, Ptr<uint32_t> ptr) {
    const SceProcessParam *param = ptr.cast<SceProcessParam>().get(mem);
    if (param->version == 0) {
        // Homebrews built with old vitasdk
        process_param = nullptr;
        return;
    }
    process_param = ptr.cast<SceProcessParam>();
    // VAR_NID(__sce_libcparam, 0xDF084DFA)
    // no memory leak because we don't allocate memory for this variable intially
    export_nids[0xDF084DFA] = process_param.get(mem)->sce_libc_param.address();
}

void KernelState::set_memory_watch(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex);
    for (const auto &thread : threads) {
        auto &cpu = *thread.second->cpu;
        if (enabled != get_log_mem(cpu)) {
            if (enabled)
                set_log_mem(cpu, true);
            else
                set_log_mem(cpu, false);
        }
    }
}

void KernelState::invalidate_jit_cache(Address start, size_t length) {
    std::lock_guard<std::mutex> lock(mutex);
    for (const auto &[_, thread] : threads) {
        ::invalidate_jit_cache(*thread->cpu, start, length);
    }
}

uint64_t KernelState::process_time_at(uint64_t clock_time) const {
    // The process started at the host clock time start_tick - base_tick.tick
    return clock_time - (start_tick - base_tick.tick);
}

ThreadStatePtr KernelState::get_thread(SceUID thread_id) {
    const ThreadStatePtr thread = lock_and_find(thread_id, threads, mutex);
    // A deleted thread stays in threads until its host thread ends, but guest calls can't find it
    if (thread && thread->is_deleted())
        return nullptr;
    return thread;
}

SceUID KernelState::create_callback(const ThreadStatePtr &thread, const char *name, Ptr<SceKernelCallbackFunction> func, Ptr<void> common) {
    const CallbackPtr cb = std::make_shared<Callback>(thread, name, func, common);
    const SceUID uid = objects.add(cb, get_next_uid());
    thread->add_callback(cb);
    return uid;
}

bool KernelState::delete_callback(SceUID id, SceUID deleter) {
    return objects.remove<Callback>(id, deleter);
}

ThreadStatePtr KernelState::create_thread(MemState &mem, const char *name, Ptr<const void> entry_point) {
    return create_thread(mem, name, entry_point, SCE_KERNEL_DEFAULT_PRIORITY, SCE_KERNEL_THREAD_CPU_AFFINITY_MASK_DEFAULT, SCE_KERNEL_STACK_SIZE_USER_MAIN, 0, nullptr);
}

ThreadStatePtr KernelState::create_thread(MemState &mem, const char *name, Ptr<const void> entry_point, int init_priority, SceInt32 affinity_mask, int stack_size, SceUInt32 attr, const SceKernelThreadOptParam *option) {
    const SceUID id = get_next_uid();
    int core_num = corenum_allocator.new_corenum();
    if (core_num < 0) {
        LOG_ERROR("Out of core number to allocate, use 0");
        core_num = 0;
    }
    CPUStatePtr cpu = init_cpu(cpu_opt, id, static_cast<std::size_t>(core_num), mem);
    if (!cpu)
        return nullptr;
    ThreadStatePtr thread = std::make_shared<ThreadState>(id, *this, mem, std::move(cpu), name, entry_point.address(), init_priority, affinity_mask, stack_size, attr, option);

    {
        const std::lock_guard<std::mutex> lock(mutex);
        threads.emplace(thread->id, thread);
        if (threads_paused)
            thread->pause();
        if (threads_suspended)
            thread->suspend();
    }

    ThreadParams params;
    params.kernel = this;
    params.thread = thread;

    params.host_may_destroy_params = SDL_CreateSemaphore(0);
    SDL_Thread *host = SDL_CreateThread(&thread_function, thread->name.c_str(), &params);
#ifdef __SWITCH2__
    // Probe: the device is lost about when the game has made its 25th host
    // thread; whether one could not be made at all
    if (!host) {
        LOG_ERROR("Switch 2 probe: host thread for '{}' not created: {}", thread->name, SDL_GetError());
        SDL_DestroySemaphore(params.host_may_destroy_params);
        return thread;
    }
#endif
    SDL_DetachThread(host);
    SDL_WaitSemaphore(params.host_may_destroy_params);
    SDL_DestroySemaphore(params.host_may_destroy_params);

    return thread;
}

Ptr<Ptr<void>> KernelState::get_thread_tls_addr(MemState &mem, SceUID thread_id, int key) {
    Ptr<Ptr<void>> address(0);
    // magic numbers taken from decompiled source. There is 0x400 unused bytes of unknown usage
    if (key <= 0x100 && key >= 0) {
        const ThreadStatePtr thread = get_thread(thread_id);
        address = thread->tls.get_ptr<Ptr<void>>() + key;
    } else {
        LOG_ERROR("Wrong tls slot index. TID:{} index:{}", thread_id, key);
    }
    return address;
}

void KernelState::request_process_exit(int res, std::optional<AppLaunchRequest> relaunch) {
    if (process_exit_callback)
        process_exit_callback(res, std::move(relaunch));
}

void KernelState::process_exit() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        for (auto &[_, thread] : threads)
            thread->remove();
    }

    std::unique_lock<std::mutex> lock(mutex);
    thread_deleted_cond.wait(lock, [this] { return threads.empty(); });
}

#ifdef BUILD_LIBRETRO
// Unloading the core, which is not a process exit: every guest thread is
// removed as process_exit() does, and the core waits for them a bounded time
// rather than for good.
void KernelState::exit_delete_all_threads() {
    const std::lock_guard<std::mutex> lock(mutex);
    for (auto &[_, thread] : threads)
        thread->remove();
}

bool KernelState::wait_for_all_threads_exit(uint32_t timeout_ms) {
    std::unique_lock<std::mutex> lock(mutex);
    if (!thread_deleted_cond.wait_for(lock, std::chrono::milliseconds(timeout_ms), [this] { return threads.empty(); })) {
        LOG_WARN("Kernel wait_for_all_threads_exit: timed out with {} guest threads still active", threads.size());
        return false;
    }
    return true;
}
#endif

void KernelState::pause_threads() {
    const std::lock_guard<std::mutex> lock(mutex);
    if (threads_paused)
        return;
    threads_paused = true;
    for (auto &[_, thread] : threads)
        thread->pause();
}

void KernelState::resume_threads() {
    const std::lock_guard<std::mutex> lock(mutex);
    for (auto &[_, thread] : threads)
        thread->resume_from_pause();
    threads_paused = false;
}

void KernelState::suspend_threads() {
    const std::lock_guard<std::mutex> lock(mutex);
    threads_suspended = true;
    for (auto &[_, thread] : threads)
        thread->suspend();
}

void KernelState::resume_suspended_threads() {
    const std::lock_guard<std::mutex> lock(mutex);
    threads_suspended = false;
    for (auto &[_, thread] : threads)
        thread->resume();
}

void KernelState::deinit(MemState &mem) {
    process_exit();
    threads.clear();

    objects.clear();

    loaded_modules.clear();
    loaded_sysmodules.clear();
    loaded_internal_sysmodules.clear();

    {
        std::lock_guard<std::mutex> lock(export_nids_mutex);
        export_nids.clear();
        export_nids_by_lib.clear();
        export_nid_owners.clear();
        func_binding_infos.clear();
        var_binding_infos.clear();
        module_uid_by_nid.clear();
    }

    corenum_allocator.alloc.reset();
    corenum_allocator.alloc.set_maximum(0);

    obj_store.clear();

    tls_address = Ptr<const void>(0);
    tls_psize = 0;
    tls_msize = 0;

    thread_event_start = Ptr<const void>(0);
    thread_event_start_arg = 0;
    thread_event_end = Ptr<const void>(0);
    thread_event_end_arg = 0;

    codec_blocks.clear();

    halt_instruction = nullptr;
    halt_instruction_pc = 0;

    process_param = nullptr;
    client_vtable = Ptr<void>(0);
    shellsvc_client = Ptr<Address>(0);
    libc_dso_handle_main = Ptr<void>(0);

    debugger.deinit();

    next_uid = 1;

    threads_paused = false;
}

SceKernelModuleInfo *KernelState::find_module_by_addr(Address address) {
    const auto lock = std::lock_guard(mutex);
    for (auto &[_, mod] : loaded_modules) {
        for (auto &seg : mod->info.segments) {
            if (!seg.size)
                continue;
            if (seg.vaddr.address() <= address && address <= seg.vaddr.address() + seg.memsz) {
                return &mod->info;
            }
        }
    }
    return nullptr;
}
