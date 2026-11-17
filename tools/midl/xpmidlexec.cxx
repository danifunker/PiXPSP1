/*
 * xpmidlexec.cxx - the routine of XP's MIDL driver (com\rpc\midl\driver\exec.cxx) that starts the
 * compiler, midlc.exe, with its command file, for MIDL as a host tool of the build
 * (build/make-xpmidl.sh): the driver runs on the 32-bit ARM Wine of the build, whose CreateProcess
 * of another Windows program does not return there, so midlc is started as tools/midlcpp starts the
 * C preprocessor, by Wine's Unix spawn, which waits for it: tools/host.sh midlc COMMANDFILE (the
 * command file by its Unix name).
 */

#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "errors.hxx"

typedef int (__cdecl *UNIX_SPAWNVP)(char *const argv[], int wait);
typedef char * (__cdecl *GET_UNIX_NAME)(LPCWSTR dos);

STATUS_T
Execute( char* szCmd, char* szCmdFile )
    {
    char root[MAX_PATH], host[MAX_PATH], file[MAX_PATH], *p, *unixfile, *argv[5];
    WCHAR wfile[MAX_PATH];
    UNIX_SPAWNVP spawn;
    GET_UNIX_NAME unixname;
    int i, status;

    (void)szCmd;
    spawn = (UNIX_SPAWNVP)GetProcAddress(GetModuleHandleA("ntdll.dll"), "__wine_unix_spawnvp");
    unixname = (GET_UNIX_NAME)GetProcAddress(GetModuleHandleA("kernel32.dll"), "wine_get_unix_file_name");
    if (spawn == NULL || unixname == NULL || !GetModuleFileNameA(NULL, root, sizeof(root)) ||
        !GetFullPathNameA(szCmdFile, sizeof(file), file, NULL))
        return SPAWN_ERROR;

    // the root of the build: three levels above the program (Z:\work\RASPI\obj\host\XPMIDL.EXE)
    for (i = 0; i < 3 && (p = strrchr(root, '\\')) != NULL; i++)
        *p = 0;
    for (p = root; *p; p++)
        if (*p == '\\')
            *p = '/';
    sprintf(host, "%s/tools/host.sh", root + 2);

    argv[0] = "/bin/bash";
    argv[1] = host;
    argv[2] = "midlc";
    // (the command file, in the temporary directory of the Wine prefix: by its Unix name)
    MultiByteToWideChar(CP_ACP, 0, file, -1, wfile, MAX_PATH);
    unixfile = unixname(wfile);
    if (unixfile == NULL)
        return SPAWN_ERROR;
    argv[3] = unixfile;
    argv[4] = NULL;
    status = spawn(argv, 1);
    return status == 0 ? STATUS_OK : (STATUS_T)status;
    }
