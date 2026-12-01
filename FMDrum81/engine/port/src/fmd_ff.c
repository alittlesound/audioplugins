/* FMDrum81 desktop port: FatFs subset on stdio. SPDX-License-Identifier: GPL-3.0-only */
#define _GNU_SOURCE
#ifdef _WIN32
/* Windows: paths are UTF-8 (as iPlug2 hands them over) and go through the wide-character API,
 * so folders and files with non-ASCII names work. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <direct.h>
#include <io.h>
#include <ctype.h>
typedef struct { HANDLE h; WIN32_FIND_DATAW fd; int pending; } HostDir;
#include "ff.h"
#include <string.h>
#include <stdlib.h>
#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#endif
typedef struct _stat64 host_stat_t;
static int to_wide(const char* s, wchar_t* w, int n) { return MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n) > 0; }
static FILE* host_fopen(const char* p, const char* m)
{
    wchar_t wp[1400], wm[8]; if (!to_wide(p, wp, 1400) || !to_wide(m, wm, 8)) return NULL;
    return _wfopen(wp, wm);
}
static int host_stat(const char* p, host_stat_t* st) { wchar_t wp[1400]; return to_wide(p, wp, 1400) ? _wstat64(wp, st) : -1; }
static int host_mkdir(const char* p) { wchar_t wp[1400]; return to_wide(p, wp, 1400) ? _wmkdir(wp) : -1; }
static int host_unlink(const char* p) { wchar_t wp[1400]; return to_wide(p, wp, 1400) ? _wunlink(wp) : -1; }
static int host_rmdir(const char* p) { wchar_t wp[1400]; return to_wide(p, wp, 1400) ? _wrmdir(wp) : -1; }
static HostDir* host_opendir(const char* p)
{
    wchar_t wp[1400]; char pat[1410]; snprintf(pat, sizeof pat, "%s/*", p);
    if (!to_wide(pat, wp, 1400)) return NULL;
    HostDir* d = (HostDir*)calloc(1, sizeof(HostDir)); if (!d) return NULL;
    d->h = FindFirstFileW(wp, &d->fd);
    if (d->h == INVALID_HANDLE_VALUE) { free(d); return NULL; }
    d->pending = 1; return d;
}
/* next entry name as UTF-8 into buf; 0 when there are no more */
static int host_readdir(HostDir* d, char* buf, int n)
{
    if (!d->pending && !FindNextFileW(d->h, &d->fd)) return 0;
    d->pending = 0;
    if (WideCharToMultiByte(CP_UTF8, 0, d->fd.cFileName, -1, buf, n, NULL, NULL) <= 0) snprintf(buf, n, "?");
    return 1;
}
static void host_closedir(HostDir* d) { FindClose(d->h); free(d); }
/* case-insensitive wildcard match ('*' and '?'), the subset of fnmatch(FNM_CASEFOLD) the firmware uses */
static int host_match(const char* pat, const char* s)
{
    if (!*pat) return !*s;
    if (*pat == '*') { for (;; s++) { if (host_match(pat + 1, s)) return 1; if (!*s) return 0; } }
    if (!*s) return 0;
    if (*pat != '?' && tolower((unsigned char)*pat) != tolower((unsigned char)*s)) return 0;
    return host_match(pat + 1, s + 1);
}
#else
#include <dirent.h>
typedef DIR HostDir;
#include "ff.h"
#include <string.h>
#include <sys/stat.h>
#include <fnmatch.h>
#include <unistd.h>
#include <stdlib.h>
typedef struct stat host_stat_t;
#define host_fopen fopen
#define host_stat stat
static int host_mkdir(const char* p) { return mkdir(p, 0755); }
#define host_unlink unlink
#define host_rmdir rmdir
#define host_opendir opendir
static int host_readdir(HostDir* d, char* buf, int n)
{
    struct dirent* e = readdir(d); if (!e) return 0;
    snprintf(buf, n, "%s", e->d_name); return 1;
}
#define host_closedir closedir
static int host_match(const char* pat, const char* s) { return fnmatch(pat, s, FNM_CASEFOLD) == 0; }
#endif

char SDPath[4] = "0:/";
FATFS SDFatFS;
FIL SDFile;

static char g_root[1024] = ".";
static char g_cwd[512] = "/";

void fmd_fs_set_root(const char* root) { strncpy(g_root, root, sizeof g_root - 1); strcpy(g_cwd, "/"); host_mkdir(g_root); }

/* Resolve a FatFs path (optionally "0:" prefixed, absolute or relative to cwd) to a host path. */
static void resolve(const char* in, char* out, size_t n)
{
    char rel[768];
    if (in[0] && in[1] == ':') in += 2;
    if (in[0] == '/') snprintf(rel, sizeof rel, "%s", in);
    else snprintf(rel, sizeof rel, "%s%s%s", g_cwd, (g_cwd[strlen(g_cwd) - 1] == '/') ? "" : "/", in);
    /* reject parent-directory escapes */
    if (strstr(rel, "..")) { snprintf(out, n, "%s/__invalid__", g_root); return; }
    snprintf(out, n, "%s%s", g_root, rel);
}

FRESULT f_mount(FATFS* fs, const TCHAR* path, BYTE opt) { (void)fs; (void)path; (void)opt; return FR_OK; }

FRESULT f_open(FIL* fp, const TCHAR* path, BYTE mode)
{
    char p[1400]; resolve(path, p, sizeof p);
    const char* m = "rb";
    if (mode & FA_CREATE_ALWAYS) m = (mode & FA_READ) ? "w+b" : "wb";
    else if (mode & FA_WRITE) m = "r+b";
    fp->fp = host_fopen(p, m);
    if (!fp->fp && (mode & FA_OPEN_ALWAYS)) fp->fp = host_fopen(p, "w+b");
    if (!fp->fp) return FR_NO_FILE;
    fseek(fp->fp, 0, SEEK_END); fp->obj_size = (FSIZE_t)ftell(fp->fp); fseek(fp->fp, 0, SEEK_SET);
    fp->fptr = 0;
    return FR_OK;
}
FRESULT f_close(FIL* fp) { if (fp->fp) { fclose(fp->fp); fp->fp = NULL; } return FR_OK; }
FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br)
{
    if (!fp->fp) { if (br) *br = 0; return FR_INVALID_OBJECT; }
    size_t r = fread(buff, 1, btr, fp->fp); fp->fptr += (FSIZE_t)r; if (br) *br = (UINT)r; return FR_OK;
}
FRESULT f_write(FIL* fp, const void* buff, UINT btw, UINT* bw)
{
    if (!fp->fp) { if (bw) *bw = 0; return FR_INVALID_OBJECT; }
    size_t w = fwrite(buff, 1, btw, fp->fp); fp->fptr += (FSIZE_t)w;
    if (fp->fptr > fp->obj_size) fp->obj_size = fp->fptr;
    if (bw) *bw = (UINT)w; return w == btw ? FR_OK : FR_DISK_ERR;
}
FRESULT f_lseek(FIL* fp, FSIZE_t ofs) { if (!fp->fp) return FR_INVALID_OBJECT; fseek(fp->fp, (long)ofs, SEEK_SET); fp->fptr = ofs; return FR_OK; }
FRESULT f_chdir(const TCHAR* path)
{
    char p[1400]; resolve(path, p, sizeof p);
    host_stat_t st; if (host_stat(p, &st) != 0 || !S_ISDIR(st.st_mode)) return FR_NO_PATH;
    const char* in = path; if (in[0] && in[1] == ':') in += 2;
    if (in[0] == '/') snprintf(g_cwd, sizeof g_cwd, "%s", in);
    else { char t[512]; snprintf(t, sizeof t, "%s%s%s", g_cwd, (g_cwd[strlen(g_cwd) - 1] == '/') ? "" : "/", in); strcpy(g_cwd, t); }
    return FR_OK;
}
FRESULT f_mkdir(const TCHAR* path) { char p[1400]; resolve(path, p, sizeof p); return host_mkdir(p) == 0 ? FR_OK : FR_EXIST; }
FRESULT f_unlink(const TCHAR* path)
{
    char p[1400]; resolve(path, p, sizeof p);
    if (host_unlink(p) == 0 || host_rmdir(p) == 0) return FR_OK; return FR_NO_FILE;
}
static void fill_info(const char* dir, const char* name, FILINFO* fno)
{
    char p[1700]; snprintf(p, sizeof p, "%s/%s", dir, name);
    host_stat_t st; memset(fno, 0, sizeof *fno);
    snprintf(fno->fname, sizeof fno->fname, "%s", name);
    snprintf(fno->altname, sizeof fno->altname, "%.12s", name);
    if (host_stat(p, &st) == 0) { fno->fsize = (FSIZE_t)st.st_size; if (S_ISDIR(st.st_mode)) fno->fattrib = AM_DIR; }
}
FRESULT f_stat(const TCHAR* path, FILINFO* fno)
{
    char p[1400]; resolve(path, p, sizeof p);
    host_stat_t st; if (host_stat(p, &st) != 0) return FR_NO_FILE;
    if (fno) { memset(fno, 0, sizeof *fno); fno->fsize = (FSIZE_t)st.st_size; fno->fattrib = S_ISDIR(st.st_mode) ? AM_DIR : 0;
        const char* b = strrchr(path, '/'); { const char* b2 = strrchr(path, '\\'); if (b2 && (!b || b2 > b)) b = b2; } snprintf(fno->fname, sizeof fno->fname, "%s", b ? b + 1 : path); }
    return FR_OK;
}
typedef struct { HostDir* h; char path[1400]; } FmdDir;
FRESULT f_opendir(DIR* dp, const TCHAR* path)
{
    FmdDir* d = (FmdDir*)calloc(1, sizeof(FmdDir)); if (!d) return FR_NOT_ENOUGH_CORE;
    resolve(path, d->path, sizeof d->path);
    d->h = host_opendir(d->path); if (!d->h) { free(d); return FR_NO_PATH; }
    dp->d = d; dp->pat[0] = 0; return FR_OK;
}
FRESULT f_closedir(DIR* dp) { FmdDir* d = (FmdDir*)dp->d; if (d) { host_closedir(d->h); free(d); dp->d = NULL; } return FR_OK; }
FRESULT f_readdir(DIR* dp, FILINFO* fno)
{
    FmdDir* d = (FmdDir*)dp->d; if (!d) return FR_INVALID_OBJECT;
    for (;;) {
        char name[512];
        if (!host_readdir(d->h, name, sizeof name)) { fno->fname[0] = 0; return FR_OK; }
        if (name[0] == '.') continue;
        if (dp->pat[0] && !host_match(dp->pat, name)) continue;
        fill_info(d->path, name, fno); return FR_OK;
    }
}
FRESULT f_findfirst(DIR* dp, FILINFO* fno, const TCHAR* path, const TCHAR* pattern)
{
    FRESULT r = f_opendir(dp, path); if (r != FR_OK) return r;
    snprintf(dp->pat, sizeof dp->pat, "%s", pattern); return f_readdir(dp, fno);
}
FRESULT f_findnext(DIR* dp, FILINFO* fno) { return f_readdir(dp, fno); }
