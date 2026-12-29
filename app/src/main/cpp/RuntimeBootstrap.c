#include <jni.h>
#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <android/log.h>

#define LOG_TAG "RuntimeBootstrap"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

struct AllocRedirects {
    const char *target_name;
    const char *names[8];
    void *funcs[8];
    size_t count;
    int patched;
};

static int is_in_relro(const struct dl_phdr_info *info, uintptr_t addr) {
    for (ElfW(Half) i = 0; i < info->dlpi_phnum; i++) {
        if (info->dlpi_phdr[i].p_type == PT_GNU_RELRO) {
            uintptr_t start = info->dlpi_addr + info->dlpi_phdr[i].p_vaddr;
            uintptr_t end = start + info->dlpi_phdr[i].p_memsz;
            if (addr >= start && addr < end) {
                return 1;
            }
        }
    }
    return 0;
}

static void patch_got_slot(const struct dl_phdr_info *info, void **slot, void *replacement) {
    long page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0) page_size = 4096;
    uintptr_t addr = (uintptr_t)slot;
    uintptr_t page_start = addr & ~((uintptr_t)page_size - 1);
    int relro = is_in_relro(info, addr);

    if (mprotect((void *)page_start, (size_t)page_size, PROT_READ | PROT_WRITE) != 0) {
        LOGE("mprotect(RW) failed for %p", slot);
        return;
    }
    *slot = replacement;
    if (relro) {
        mprotect((void *)page_start, (size_t)page_size, PROT_READ);
    }
}

static void patch_rela_table(
        const struct dl_phdr_info *info,
        const ElfW(Rela) *rela,
        size_t rela_size,
        const ElfW(Sym) *symtab,
        const char *strtab,
        struct AllocRedirects *ctx) {
    if (!rela || rela_size == 0) return;
    size_t num = rela_size / sizeof(ElfW(Rela));
    for (size_t i = 0; i < num; i++) {
        ElfW(Word) type = ELF64_R_TYPE(rela[i].r_info);
        if (type != R_AARCH64_JUMP_SLOT && type != R_AARCH64_GLOB_DAT) continue;

        ElfW(Word) sym_idx = ELF64_R_SYM(rela[i].r_info);
        const char *sym_name = strtab + symtab[sym_idx].st_name;
        for (size_t j = 0; j < ctx->count; j++) {
            if (ctx->funcs[j] && strcmp(sym_name, ctx->names[j]) == 0) {
                void **slot = (void **)(info->dlpi_addr + rela[i].r_offset);
                if (*slot != ctx->funcs[j]) {
                    patch_got_slot(info, slot, ctx->funcs[j]);
                    ctx->patched++;
                }
                break;
            }
        }
    }
}

static int redirect_cb(struct dl_phdr_info *info, size_t size, void *data) {
    (void)size;
    struct AllocRedirects *ctx = (struct AllocRedirects *)data;
    const char *name = info->dlpi_name ? info->dlpi_name : "";
    const char *base = strrchr(name, '/');
    base = base ? base + 1 : name;
    if (strcmp(base, ctx->target_name) != 0) return 0;

    const ElfW(Dyn) *dyn = NULL;
    for (ElfW(Half) i = 0; i < info->dlpi_phnum; i++) {
        if (info->dlpi_phdr[i].p_type == PT_DYNAMIC) {
            dyn = (const ElfW(Dyn) *)(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr);
            break;
        }
    }
    if (!dyn) return 1;

    const ElfW(Sym) *symtab = NULL;
    const char *strtab = NULL;
    const ElfW(Rela) *jmprel = NULL;
    size_t jmprelsz = 0;
    const ElfW(Rela) *rela = NULL;
    size_t relasz = 0;

    for (; dyn->d_tag != DT_NULL; dyn++) {
        switch (dyn->d_tag) {
            case DT_SYMTAB: symtab = (const ElfW(Sym) *)(info->dlpi_addr + dyn->d_un.d_ptr); break;
            case DT_STRTAB: strtab = (const char *)(info->dlpi_addr + dyn->d_un.d_ptr); break;
            case DT_JMPREL: jmprel = (const ElfW(Rela) *)(info->dlpi_addr + dyn->d_un.d_ptr); break;
            case DT_PLTRELSZ: jmprelsz = dyn->d_un.d_val; break;
            case DT_RELA: rela = (const ElfW(Rela) *)(info->dlpi_addr + dyn->d_un.d_ptr); break;
            case DT_RELASZ: relasz = dyn->d_un.d_val; break;
        }
    }
    if (!symtab || !strtab) return 1;

    patch_rela_table(info, jmprel, jmprelsz, symtab, strtab, ctx);
    patch_rela_table(info, rela, relasz, symtab, strtab, ctx);
    LOGI("Redirected %d allocator GOT slot(s) in %s -> libMallocRedirect.so", ctx->patched, base);
    return 1;
}

// Link the entire graph before Java initializes any of its libraries. In 26.70/26.71,
// libc++ must resolve allocation and deallocation through the same allocator.
JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_GamePackageManager_linkRuntime(
        JNIEnv *env, jobject self, jstring libraryPath) {
    (void)self;
    if (!env || !libraryPath) return;

    const char *path = (*env)->GetStringUTFChars(env, libraryPath, NULL);
    if (!path) return;

    dlerror(); // Clear previous errors
    void *handle = dlopen(path, RTLD_NOW | RTLD_GLOBAL);

    if (!handle) {
        const char *error = dlerror();
        LOGE("dlopen failed for %s: %s", path, error ? error : "unknown error");
        if (!(*env)->ExceptionCheck(env)) {
            jclass type = (*env)->FindClass(env, "java/lang/UnsatisfiedLinkError");
            if (type) {
                (*env)->ThrowNew(env, type, error ? error : "Minecraft runtime link failed");
            }
        }
    }
    (*env)->ReleaseStringUTFChars(env, libraryPath, path);
}

// Redirect allocator GOT slots of preloaded Minecraft support libraries
// (e.g. libfmod.so, libPlayFabMultiplayer.so, libMediaDecoders_Android.so)
// to libMallocRedirect.so so they cannot free game allocations via Scudo.
JNIEXPORT void JNICALL
Java_com_origin_launcher_Launcher_GamePackageManager_redirectAllocator(
        JNIEnv *env, jobject self, jstring libraryName) {
    (void)self;
    if (!env || !libraryName) return;

    void *redirect_handle = dlopen("libMallocRedirect.so", RTLD_NOLOAD);
    if (!redirect_handle) {
        LOGE("libMallocRedirect.so is not loaded; skipping allocator redirect");
        return;
    }

    const char *name = (*env)->GetStringUTFChars(env, libraryName, NULL);
    if (!name) return;

    struct AllocRedirects ctx = {
        .target_name = name,
        .names = {
            "malloc", "free", "calloc", "realloc",
            "malloc_usable_size", "memalign", "posix_memalign", "strdup"
        },
        .count = 8,
        .patched = 0
    };
    for (size_t i = 0; i < ctx.count; i++) {
        ctx.funcs[i] = dlsym(redirect_handle, ctx.names[i]);
    }

    dl_iterate_phdr(redirect_cb, &ctx);
    (*env)->ReleaseStringUTFChars(env, libraryName, name);
}
