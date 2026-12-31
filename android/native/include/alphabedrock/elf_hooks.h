#pragma once

#include <cstdint>
#include <cstring>
#include <dlfcn.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>

namespace alphabedrock {

namespace detail {

struct PhdrMatchCtx {
    const char* target_sym;
    void* found_sym;
};

inline bool ends_with(const char* str, const char* suffix) {
    if (!str || !suffix) return false;
    size_t slen = std::strlen(str);
    size_t xlen = std::strlen(suffix);
    if (slen < xlen) return false;
    return std::strcmp(str + slen - xlen, suffix) == 0;
}

inline int find_sym_in_mc_phdr(struct dl_phdr_info* info, size_t, void* data) {
    auto* ctx = static_cast<PhdrMatchCtx*>(data);
    if (!info || !info->dlpi_name || !ctx || !ctx->target_sym) return 0;
    const char* path = info->dlpi_name;
    if (std::strcmp(path, "libminecraftpe.so") != 0 && !ends_with(path, "/libminecraftpe.so")) {
        return 0;
    }
    if (void* handle = dlopen(path, RTLD_NOLOAD | RTLD_LAZY)) {
        if (void* sym = dlsym(handle, ctx->target_sym)) {
            ctx->found_sym = sym;
            dlclose(handle);
            return 1;
        }
        dlclose(handle);
    }
    return 0;
}

#if defined(__aarch64__)
inline bool arm64_has_pc_relative(const uint8_t* code, size_t nbytes) {
    for (size_t i = 0; i + 4 <= nbytes; i += 4) {
        uint32_t insn = 0;
        std::memcpy(&insn, code + i, 4);
        // ADR / ADRP
        if ((insn & 0x1F000000u) == 0x10000000u) return true;
        // B / BL
        if ((insn & 0x7C000000u) == 0x14000000u) return true;
        // B.cond
        if ((insn & 0xFF000010u) == 0x54000000u) return true;
        // CBZ / CBNZ
        if ((insn & 0x7E000000u) == 0x34000000u) return true;
        // TBZ / TBNZ
        if ((insn & 0x7E000000u) == 0x36000000u) return true;
        // LDR (literal)
        if ((insn & 0x3B000000u) == 0x18000000u) return true;
    }
    return false;
}
#endif

}  // namespace detail

inline void* resolve_symbol(const char* name) {
    if (!name) {
        return nullptr;
    }
    void* sym = dlsym(RTLD_DEFAULT, name);
    if (!sym) {
        if (void* mc = dlopen("libminecraftpe.so", RTLD_NOLOAD | RTLD_LAZY)) {
            sym = dlsym(mc, name);
            dlclose(mc);
        }
    }
    if (!sym) {
        detail::PhdrMatchCtx ctx{name, nullptr};
        dl_iterate_phdr(detail::find_sym_in_mc_phdr, &ctx);
        sym = ctx.found_sym;
    }
    return sym;
}

inline uintptr_t get_symbol_module_base(const char* symbol_name) {
    void* sym = resolve_symbol(symbol_name);
    if (!sym) {
        return 0;
    }
    Dl_info info{};
    if (dladdr(sym, &info) != 0 && info.dli_fbase != nullptr) {
        return reinterpret_cast<uintptr_t>(info.dli_fbase);
    }
    return 0;
}

inline bool write_memory(uintptr_t addr, const void* data, size_t size) {
    if (addr == 0 || data == nullptr || size == 0) {
        return false;
    }
    long page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0) {
        page_size = 4096;
    }
    uintptr_t page_start = addr & ~static_cast<uintptr_t>(page_size - 1);
    uintptr_t page_end = (addr + size + page_size - 1) & ~static_cast<uintptr_t>(page_size - 1);
    size_t span = static_cast<size_t>(page_end - page_start);

    if (mprotect(reinterpret_cast<void*>(page_start), span, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) {
        if (mprotect(reinterpret_cast<void*>(page_start), span, PROT_READ | PROT_WRITE) != 0) {
            return false;
        }
    }
    std::memcpy(reinterpret_cast<void*>(addr), data, size);
    __builtin___clear_cache(reinterpret_cast<char*>(addr), reinterpret_cast<char*>(addr + size));
    mprotect(reinterpret_cast<void*>(page_start), span, PROT_READ | PROT_EXEC);
    return true;
}

class InlineHook {
public:
#if defined(__aarch64__)
    static constexpr size_t kMinStolenBytes = 16;
#else
    static constexpr size_t kMinStolenBytes = 14;
#endif

    InlineHook() = default;
    ~InlineHook() { uninstall(); }

    InlineHook(const InlineHook&) = delete;
    InlineHook& operator=(const InlineHook&) = delete;

    bool install(void* target, void* detour, size_t stolen_bytes = kMinStolenBytes) {
        if (installed_ || !target || !detour || stolen_bytes < kMinStolenBytes ||
            stolen_bytes > sizeof(orig_bytes_)) {
            return false;
        }
#if defined(__aarch64__)
        if ((stolen_bytes % 4) != 0) {
            return false;
        }
#endif

        std::memcpy(orig_bytes_, target, stolen_bytes);
#if defined(__aarch64__)
        if (detail::arm64_has_pc_relative(orig_bytes_, stolen_bytes)) {
            return false;
        }
#endif

        auto target_addr = reinterpret_cast<uintptr_t>(target);
        auto detour_addr = reinterpret_cast<uintptr_t>(detour);

        long page_size = sysconf(_SC_PAGESIZE);
        size_t alloc_sz = (page_size > 0) ? static_cast<size_t>(page_size) : 4096u;
        void* mem = mmap(nullptr, alloc_sz, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (mem == MAP_FAILED) {
            return false;
        }

        auto* tramp = static_cast<uint8_t*>(mem);
        std::memcpy(tramp, orig_bytes_, stolen_bytes);

        // Append absolute indirect jump back to target + stolen_bytes
        uintptr_t resume_addr = target_addr + stolen_bytes;
        write_abs_jmp(tramp + stolen_bytes, resume_addr);
        __builtin___clear_cache(reinterpret_cast<char*>(tramp),
                                reinterpret_cast<char*>(tramp + stolen_bytes + kMinStolenBytes));

        if (mprotect(mem, alloc_sz, PROT_READ | PROT_EXEC) != 0) {
            munmap(mem, alloc_sz);
            return false;
        }

        // Patch target prologue with absolute jump to detour (+ NOP pad)
        uint8_t patch[64];
        write_abs_jmp(patch, detour_addr);
#if defined(__aarch64__)
        const uint32_t arm64_nop = 0xD503201Fu;
        for (size_t i = kMinStolenBytes; i + 4 <= stolen_bytes; i += 4) {
            std::memcpy(patch + i, &arm64_nop, 4);
        }
#else
        for (size_t i = kMinStolenBytes; i < stolen_bytes; ++i) {
            patch[i] = 0x90;
        }
#endif

        // Publish trampoline fields BEFORE patching target entry bytes so concurrent
        // callers hitting the detour see valid trampoline_ immediately.
        target_ = target;
        trampoline_ = mem;
        tramp_size_ = alloc_sz;
        stolen_bytes_ = stolen_bytes;
        installed_ = true;
        __atomic_thread_fence(__ATOMIC_RELEASE);

        if (!write_memory(target_addr, patch, stolen_bytes)) {
            target_ = nullptr;
            trampoline_ = nullptr;
            tramp_size_ = 0;
            stolen_bytes_ = 0;
            installed_ = false;
            munmap(mem, alloc_sz);
            return false;
        }
        return true;
    }

    void uninstall() {
        if (!installed_) {
            return;
        }
        write_memory(reinterpret_cast<uintptr_t>(target_), orig_bytes_, stolen_bytes_);
        if (trampoline_) {
            munmap(trampoline_, tramp_size_ > 0 ? tramp_size_ : 4096u);
            trampoline_ = nullptr;
        }
        target_ = nullptr;
        tramp_size_ = 0;
        stolen_bytes_ = 0;
        installed_ = false;
    }

    bool is_installed() const { return installed_; }

    template <typename Fn>
    Fn trampoline() const {
        return reinterpret_cast<Fn>(trampoline_);
    }

private:
    static void write_abs_jmp(uint8_t* dst, uintptr_t addr) {
#if defined(__aarch64__)
        const uint32_t ldr_x16 = 0x58000050u;  // ldr x16, #8
        const uint32_t br_x16 = 0xD61F0200u;   // br x16
        const uint64_t addr64 = static_cast<uint64_t>(addr);
        std::memcpy(dst + 0, &ldr_x16, 4);
        std::memcpy(dst + 4, &br_x16, 4);
        std::memcpy(dst + 8, &addr64, 8);
#else
        dst[0] = 0xff;
        dst[1] = 0x25;
        dst[2] = 0x00;
        dst[3] = 0x00;
        dst[4] = 0x00;
        dst[5] = 0x00;
        std::memcpy(dst + 6, &addr, sizeof(addr));
#endif
    }

    void* target_ = nullptr;
    void* trampoline_ = nullptr;
    size_t tramp_size_ = 0;
    size_t stolen_bytes_ = 0;
    uint8_t orig_bytes_[64]{};
    bool installed_ = false;
};

}  // namespace alphabedrock
