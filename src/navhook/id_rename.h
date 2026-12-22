/*
 * id_rename.h - part of komo_hook: Audi's navigation gives its cockpit box and
 * head-up display windows a name the display manager does not take.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. With the turn animation our renderer puts a window of its own in place
 * of Audi's box window (Screen ID string "20") and, on cars with a head-up
 * display, of the window "60". The display manager shows the window that
 * registered last for a displayable, and Audi's window registers again
 * whenever the navigation makes its buffers anew: the box then showed Audi's
 * picture until our self-check took it back (1 to 2 s, S6 2026-12-03), and on
 * the head-up display ours never got its turn (Q8 and S6, anim9 and anim10).
 * The display manager takes a window for a displayable only when its ID string
 * is a number (read in its evtNewWindow, P2711, 2026-12-03). A window manager
 * context cannot rename another process's window (tried from the renderer on
 * an A6, 2026-12-03: the call returns 0 and the name stays). So the name is
 * changed where it is set.
 *
 * How. The navigation makes its windows through libdisplayinit.so
 * (dint_create_window), which sets the ID string with
 * screen_set_window_property_cv(window, SCREEN_PROPERTY_ID_STRING, ...). That
 * import of libdisplayinit.so is pointed at rename_set_cv() below, in this
 * process only: "20" goes on as "A20" and "60" as "A60", everything else
 * unchanged. No address of a navStartup build is used: the library is found
 * through one of its own symbols (dladdr), its import through its dynamic
 * section. The renderer knows Audi's windows by both names.
 *
 * Only with the switch file, and only while the turn animation is installed:
 * without our renderer nobody would show a box at all.
 *
 * RENAME_HUD 0 (defined before the include) leaves "60" alone: the Asian
 * firmware's navigation (komo_as.c) renames its box window only, our renderer
 * leaves the head-up display to it there.
 *
 * The including file provides say() and writable().
 */
#ifndef KOMO_ID_RENAME_H
#define KOMO_ID_RENAME_H

#include <dlfcn.h>
#include <stdint.h>
#include <string.h>

#define RENAME_PROP_ID_STRING 20    /* SCREEN_PROPERTY_ID_STRING */
#ifndef RENAME_HUD
#define RENAME_HUD 1
#endif

typedef int (*rename_fn_set_cv)(void *win, int pname, int len, const char *param);
static rename_fn_set_cv rename_real_set_cv;
static int rename_count;

/* In place of screen_set_window_property_cv for the calls libdisplayinit.so makes in this process. */
static int rename_set_cv(void *win, int pname, int len, const char *param)
{
    if (pname == RENAME_PROP_ID_STRING && param != NULL && len == 2 && param[1] == '0'
            && (param[0] == '2' || (RENAME_HUD && param[0] == '6'))) {
        char alias[4];
        int rc;
        alias[0] = 'A'; alias[1] = param[0]; alias[2] = param[1]; alias[3] = '\0';
        rc = rename_real_set_cv(win, pname, 3, alias);
        ++rename_count;
        say("window ID \"%c%c\" set as \"%s\" (%d so far), result %d", param[0], param[1], alias, rename_count, rc);
        return rc;
    }
    return rename_real_set_cv(win, pname, len, param);
}

/* ELF structures of the process's own word size (32 bit on the unit, 64 bit in the test on a PC) */
#if UINTPTR_MAX == 0xffffffffu
struct rn_ehdr { unsigned char ident[16]; uint16_t type, machine; uint32_t version, entry, phoff, shoff, flags;
                 uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx; };
struct rn_phdr { uint32_t type, offset, vaddr, paddr, filesz, memsz, flags, align; };
struct rn_dyn  { int32_t tag; uint32_t val; };
struct rn_sym  { uint32_t name, value, size; unsigned char info, other; uint16_t shndx; };
#define RN_REL_SYM(info) ((info) >> 8)
#define RN_CLASS 1
#else
struct rn_ehdr { unsigned char ident[16]; uint16_t type, machine; uint32_t version; uint64_t entry, phoff, shoff;
                 uint32_t flags; uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx; };
struct rn_phdr { uint32_t type, flags; uint64_t offset, vaddr, paddr, filesz, memsz, align; };
struct rn_dyn  { int64_t tag; uint64_t val; };
struct rn_sym  { uint32_t name; unsigned char info, other; uint16_t shndx; uint64_t value, size; };
#define RN_REL_SYM(info) ((info) >> 32)
#define RN_CLASS 2
#endif
#define RN_PT_DYNAMIC 2
#define RN_DT_PLTRELSZ 2
#define RN_DT_STRTAB 5
#define RN_DT_SYMTAB 6
#define RN_DT_RELA 7
#define RN_DT_PLTREL 20
#define RN_DT_JMPREL 23

/*
 * Points the import "import" of the loaded library that holds "lib_symbol" at replacement. Returns the
 * number of import slots changed (0: nothing done, the reason is logged).
 */
static int rename_patch_import(const char *lib_symbol, const char *import, uintptr_t replacement)
{
    Dl_info di;
    void *f = dlsym(RTLD_DEFAULT, lib_symbol);
    uintptr_t base, jmprel = 0, symtab = 0, strtab = 0, pltrelsz = 0, pltrel = 0, entsize, off;
    const struct rn_ehdr *eh;
    const struct rn_phdr *ph;
    const struct rn_dyn *dyn = NULL;
    int i, changed = 0;

    if (f == NULL || dladdr(f, &di) == 0 || di.dli_fbase == NULL) {
        say("rename: no library with %s in this process, nothing changed", lib_symbol);
        return 0;
    }
    base = (uintptr_t)di.dli_fbase;
    eh = (const struct rn_ehdr *)base;
    if (memcmp(eh->ident, "\177ELF", 4) != 0 || eh->ident[4] != RN_CLASS || eh->phentsize != sizeof(struct rn_phdr)) {
        say("rename: %s at %p does not start like a library of this process, nothing changed",
            di.dli_fname != NULL ? di.dli_fname : "?", (void *)base);
        return 0;
    }
    ph = (const struct rn_phdr *)(base + (uintptr_t)eh->phoff);
    for (i = 0; i < eh->phnum; ++i) {
        if (ph[i].type == RN_PT_DYNAMIC) {
            dyn = (const struct rn_dyn *)(base + (uintptr_t)ph[i].vaddr);
        }
    }
    if (dyn == NULL) {
        say("rename: %s has no dynamic section, nothing changed", di.dli_fname != NULL ? di.dli_fname : "?");
        return 0;
    }
    for (i = 0; dyn[i].tag != 0 && i < 200; ++i) {
        uintptr_t v = (uintptr_t)dyn[i].val;
        switch (dyn[i].tag) {
            case RN_DT_JMPREL:   jmprel = v; break;
            case RN_DT_SYMTAB:   symtab = v; break;
            case RN_DT_STRTAB:   strtab = v; break;
            case RN_DT_PLTRELSZ: pltrelsz = v; break;
            case RN_DT_PLTREL:   pltrel = v; break;
            default: break;
        }
    }
    if (jmprel == 0 || symtab == 0 || strtab == 0 || pltrelsz == 0) {
        say("rename: %s has no import table, nothing changed", di.dli_fname != NULL ? di.dli_fname : "?");
        return 0;
    }
    /* the addresses in the dynamic section: as linked (below the load address) or already moved by the loader */
    if (jmprel < base) jmprel += base;
    if (symtab < base) symtab += base;
    if (strtab < base) strtab += base;
    /* an entry: offset, info (, addend); the symbol's number sits above the type in info */
    entsize = (pltrel == RN_DT_RELA ? 3 : 2) * sizeof(uintptr_t);
    for (off = 0; off + entsize <= pltrelsz; off += entsize) {
        const uintptr_t *rel = (const uintptr_t *)(jmprel + off);
        const struct rn_sym *sym = (const struct rn_sym *)symtab + RN_REL_SYM(rel[1]);
        const char *name = (const char *)strtab + sym->name;
        if (strcmp(name, import) == 0) {
            uintptr_t *slot = (uintptr_t *)(base + rel[0]);
            if (!writable(slot)) {
                say("rename: the import slot of %s cannot be written, nothing changed", import);
                return changed;
            }
            *slot = replacement;
            ++changed;
        }
    }
    if (changed == 0) {
        say("rename: %s does not import %s, nothing changed", di.dli_fname != NULL ? di.dli_fname : "?", import);
    }
    return changed;
}

/* Once, when the library is loaded. Returns 1 when the names will be changed. */
static int rename_arm(const char *switch_file, const char *anim_file)
{
    int n;
    if (access(switch_file, F_OK) != 0) {
        return 0;       /* the usual case: no line */
    }
    if (access(anim_file, F_OK) != 0) {
        say("rename: switch %s is on, but the turn animation is not installed (%s): not armed", switch_file, anim_file);
        return 0;
    }
    rename_real_set_cv = (rename_fn_set_cv)dlsym(RTLD_DEFAULT, "screen_set_window_property_cv");
    if (rename_real_set_cv == NULL) {
        say("rename: no screen_set_window_property_cv in this process, not armed");
        return 0;
    }
    n = rename_patch_import("dint_create_window", "screen_set_window_property_cv", (uintptr_t)rename_set_cv);
    if (n > 0) {
        say("rename: armed, libdisplayinit's screen_set_window_property_cv goes through here (%d slot%s): %s",
            n, n == 1 ? "" : "s", RENAME_HUD ? "the windows \"20\" and \"60\" will be named \"A20\" and \"A60\""
            : "the window \"20\" will be named \"A20\", \"60\" stays");
    }
    return n > 0;
}

#endif
