/* FMDrum81 desktop port, Windows only: file and folder access for fmd_ff.c.
 * Paths arrive as UTF-8 and are converted for the wide-character API, so names with non-ASCII
 * letters work. Kept apart from fmd_ff.c because <windows.h> clashes with the FatFs type names.
 * SPDX-License-Identifier: GPL-3.0-only */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <direct.h>
#include <sys/types.h>
#include <sys/stat.h>

#define MAXW 1400
static int to_wide(const char* s, wchar_t* w) { return MultiByteToWideChar(CP_UTF8, 0, s, -1, w, MAXW) > 0; }

FILE* fmd_host_fopen(const char* path, const char* mode)
{
    wchar_t wp[MAXW], wm[16]; if (!to_wide(path, wp) || !MultiByteToWideChar(CP_UTF8, 0, mode, -1, wm, 16)) return NULL;
    return _wfopen(wp, wm);
}
int fmd_host_stat(const char* path, long long* size, int* isDir)
{
    wchar_t wp[MAXW]; struct _stat64 st;
    if (!to_wide(path, wp) || _wstat64(wp, &st) != 0) return -1;
    *size = (long long)st.st_size; *isDir = (st.st_mode & _S_IFMT) == _S_IFDIR; return 0;
}
int fmd_host_mkdir(const char* path) { wchar_t wp[MAXW]; return to_wide(path, wp) ? _wmkdir(wp) : -1; }
int fmd_host_unlink(const char* path) { wchar_t wp[MAXW]; return to_wide(path, wp) ? _wunlink(wp) : -1; }
int fmd_host_rmdir(const char* path) { wchar_t wp[MAXW]; return to_wide(path, wp) ? _wrmdir(wp) : -1; }

typedef struct FmdHostDir { HANDLE h; WIN32_FIND_DATAW fd; int pending; } FmdHostDir;
FmdHostDir* fmd_host_opendir(const char* path)
{
    char pat[MAXW + 8]; wchar_t wp[MAXW];
    snprintf(pat, sizeof pat, "%s/*", path);
    if (!to_wide(pat, wp)) return NULL;
    FmdHostDir* d = (FmdHostDir*)calloc(1, sizeof(FmdHostDir)); if (!d) return NULL;
    d->h = FindFirstFileW(wp, &d->fd);
    if (d->h == INVALID_HANDLE_VALUE) { free(d); return NULL; }
    d->pending = 1; return d;
}
/* the next entry's name as UTF-8; 0 when there are no more */
int fmd_host_readdir(FmdHostDir* d, char* buf, int n)
{
    if (!d->pending && !FindNextFileW(d->h, &d->fd)) return 0;
    d->pending = 0;
    if (WideCharToMultiByte(CP_UTF8, 0, d->fd.cFileName, -1, buf, n, NULL, NULL) <= 0) snprintf(buf, n, "?");
    return 1;
}
void fmd_host_closedir(FmdHostDir* d) { FindClose(d->h); free(d); }
#endif
