/*
 * arm!32: what Box86's custommem.c keeps about the protection of memory, the port's way (included by the
 * port's variant of that file, third_party/box86/overlay/src/custommem.c, in place of its own).
 *
 * Box86 on Linux takes the write access from every page whose x86 code it translated, and learns of a
 * write from the fault. On NT that cannot be done to memory the x86 program shares with the kernel: a
 * system service that writes to such a page fails, it does not fault. So here the protection of the x86
 * program's memory is never changed. It is asked of NT (through arm32.dll):
 *   - code in memory that cannot be written is translated and trusted; arm32.dll sees every system service
 *     of the x86 side that changes protection or frees memory and tells the processor
 *     (Arm32CpuMemoryChanged), which marks or drops the translations there;
 *   - code in memory that can be written is given PROT_NEVERCLEAN: its translation is checked against the
 *     bytes each time it is entered (Box86's "always test" blocks).
 */
extern const struct _A32_HOST *a32_host;
unsigned pixp_query(uintptr_t addr, uintptr_t *end);       /* cpu/glue.c: A32_PROT_*, one region remembered */
void pixp_query_forget(void);

uint32_t getProtection(uintptr_t addr)
{
    unsigned p = pixp_query(addr, NULL);
    uint32_t prot = 0;
    if(p&1) prot |= PROT_READ;
    if(p&2) prot |= PROT_WRITE | PROT_NEVERCLEAN;
    if(p&4) prot |= PROT_EXEC;
    return prot;
}

void protectDB(uintptr_t addr, uintptr_t size) { (void)addr; (void)size; }

void unprotectDB(uintptr_t addr, uintptr_t size, int mark)
{
    if(mark)
        cleanDBFromAddressRange(addr, size, 0);
}

/* "protected": no byte of it can be written */
int isprotectedDB(uintptr_t addr, size_t size)
{
    uintptr_t end = addr+size;
    while(addr<end) {
        uintptr_t rend = 0;
        unsigned p = pixp_query(addr, &rend);
        if((p&2) || !p || rend<=addr)
            return 0;
        addr = rend;
    }
    return 1;
}

void updateProtection(uintptr_t addr, uintptr_t size, uint32_t prot) { (void)addr; (void)size; (void)prot; }
void setProtection(uintptr_t addr, uintptr_t size, uint32_t prot) { (void)addr; (void)size; (void)prot; }
void setProtection_mmap(uintptr_t addr, size_t size, uint32_t prot) { (void)addr; (void)size; (void)prot; }
void setProtection_elf(uintptr_t addr, size_t size, uint32_t prot) { (void)addr; (void)size; (void)prot; }
void refreshProtection(uintptr_t addr) { (void)addr; }
void freeProtection(uintptr_t addr, uintptr_t size) { (void)addr; (void)size; }
int getMmapped(uintptr_t addr) { (void)addr; return 0; }
void loadProtectionFromMap(void) { }
void* find32bitBlock(size_t size) { (void)size; return NULL; }
void* findBlockNearHint(void* hint, size_t size, uintptr_t mask) { (void)hint; (void)size; (void)mask; return NULL; }
void* find32bitBlockElf(size_t size, int mainbin, uintptr_t mask) { (void)size; (void)mainbin; (void)mask; return NULL; }
int isBlockFree(void* hint, size_t size) { (void)hint; (void)size; return 0; }
