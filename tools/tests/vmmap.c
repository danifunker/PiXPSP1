// vmmap.c: the large regions of the address space of processes, by name: vmmap NAME... [MB]
// For each process whose image name is one of NAME (services.exe, svchost.exe), every allocation (the regions
// that share an allocation base) of at least MB megabytes (default 32): its base, its size, how much of it is
// committed, whether it is private memory, a mapped view or an image, and how long the VirtualQueryEx calls over
// it took. Written to find what reserved 68 GB in the hosts of ESENT on the ARM64 port (2026-12-17), where one
// thread spent minutes in NtQueryVirtualMemory. The output goes to vmmap.log beside the program.
//   cl vmmap.c
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <string.h>

static FILE *g_Log;

static void Walk(DWORD pid, const char *name, SIZE_T minBytes)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    MEMORY_BASIC_INFORMATION mbi;
    unsigned char *p = NULL;
    void *base = NULL;
    unsigned __int64 size = 0, commit = 0, total = 0;
    DWORD type = 0, calls = 0, t0, ms = 0, slow = 0, tStart = GetTickCount();

    if (!h) {
        fprintf(g_Log, "%s (%lu): cannot open, error %lu\n", name, pid, GetLastError());
        return;
    }
    fprintf(g_Log, "%s (%lu)\n", name, pid);
    for (;;) {
        SIZE_T n;
        t0 = GetTickCount();
        n = VirtualQueryEx(h, p, &mbi, sizeof(mbi));
        t0 = GetTickCount() - t0;
        if (n < sizeof(mbi) || mbi.AllocationBase != base || mbi.State == MEM_FREE) {
            if (base != NULL && size >= minBytes)
                fprintf(g_Log, "  %016I64x  %9I64u MB  committed %7I64u MB  %-7s  %lu queries, %lu ms (slowest %lu ms)\n",
                        (unsigned __int64)(ULONG_PTR)base, size >> 20, commit >> 20,
                        type == MEM_PRIVATE ? "private" : type == MEM_MAPPED ? "mapped" : type == MEM_IMAGE ? "image" : "?",
                        calls, ms, slow);
            base = NULL; size = commit = 0; calls = ms = slow = 0;
        }
        if (n < sizeof(mbi))
            break;
        if (mbi.State != MEM_FREE) {
            base = mbi.AllocationBase; type = mbi.Type;
            size += mbi.RegionSize; total += mbi.RegionSize;
            if (mbi.State == MEM_COMMIT)
                commit += mbi.RegionSize;
            calls++; ms += t0;
            if (t0 > slow)
                slow = t0;
        }
        p = (unsigned char *)mbi.BaseAddress + mbi.RegionSize;
        if (p < (unsigned char *)mbi.BaseAddress)
            break;
    }
    fprintf(g_Log, "  in all %I64u MB reserved or committed; the walk took %lu ms\n", total >> 20, GetTickCount() - tStart);
    fflush(g_Log);
    CloseHandle(h);
}

int main(int argc, char **argv)
{
    char path[MAX_PATH], *dot;
    HANDLE snap;
    PROCESSENTRY32 pe;
    SIZE_T minBytes = 32u << 20;
    MEMORYSTATUS ms;
    int i;

    GetModuleFileNameA(NULL, path, MAX_PATH);
    dot = strrchr(path, '.');
    strcpy(dot ? dot : path + strlen(path), ".log");
    g_Log = fopen(path, "a");
    if (!g_Log)
        return 1;
    if (argc > 2 && atoi(argv[argc - 1]) > 0) {
        minBytes = (SIZE_T)atoi(argv[argc - 1]) << 20;
        argc--;
    }
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);
    fprintf(g_Log, "== GlobalMemoryStatus: physical %I64u MB, virtual %I64u MB (available %I64u MB), page file %I64u MB\n",
            (unsigned __int64)ms.dwTotalPhys >> 20, (unsigned __int64)ms.dwTotalVirtual >> 20,
            (unsigned __int64)ms.dwAvailVirtual >> 20, (unsigned __int64)ms.dwTotalPageFile >> 20);
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    pe.dwSize = sizeof(pe);
    if (snap != INVALID_HANDLE_VALUE && Process32First(snap, &pe)) {
        do {
            for (i = 1; i < argc; i++)
                if (!_stricmp(pe.szExeFile, argv[i]))
                    Walk(pe.th32ProcessID, pe.szExeFile, minBytes);
        } while (Process32Next(snap, &pe));
    }
    fclose(g_Log);
    return 0;
}
