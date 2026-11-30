/* FMDrum81 desktop port: FatFs subset on stdio. SPDX-License-Identifier: GPL-3.0-only */
#define _GNU_SOURCE
#include <dirent.h>
typedef DIR HostDir;
#include "ff.h"
#include <string.h>
#include <sys/stat.h>
#include <fnmatch.h>
#include <unistd.h>
#include <stdlib.h>

char SDPath[4] = "0:/";
FATFS SDFatFS;
FIL SDFile;

static char g_root[1024] = ".";
static char g_cwd[512] = "/";

void fmd_fs_set_root(const char* root) { strncpy(g_root, root, sizeof g_root - 1); strcpy(g_cwd, "/"); mkdir(g_root, 0755); }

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
    fp->fp = fopen(p, m);
    if (!fp->fp && (mode & FA_OPEN_ALWAYS)) fp->fp = fopen(p, "w+b");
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
    struct stat st; if (stat(p, &st) != 0 || !S_ISDIR(st.st_mode)) return FR_NO_PATH;
    const char* in = path; if (in[0] && in[1] == ':') in += 2;
    if (in[0] == '/') snprintf(g_cwd, sizeof g_cwd, "%s", in);
    else { char t[512]; snprintf(t, sizeof t, "%s%s%s", g_cwd, (g_cwd[strlen(g_cwd) - 1] == '/') ? "" : "/", in); strcpy(g_cwd, t); }
    return FR_OK;
}
FRESULT f_mkdir(const TCHAR* path) { char p[1400]; resolve(path, p, sizeof p); return mkdir(p, 0755) == 0 ? FR_OK : FR_EXIST; }
FRESULT f_unlink(const TCHAR* path)
{
    char p[1400]; resolve(path, p, sizeof p);
    if (unlink(p) == 0 || rmdir(p) == 0) return FR_OK; return FR_NO_FILE;
}
static void fill_info(const char* dir, const char* name, FILINFO* fno)
{
    char p[1700]; snprintf(p, sizeof p, "%s/%s", dir, name);
    struct stat st; memset(fno, 0, sizeof *fno);
    snprintf(fno->fname, sizeof fno->fname, "%s", name);
    snprintf(fno->altname, sizeof fno->altname, "%.12s", name);
    if (stat(p, &st) == 0) { fno->fsize = (FSIZE_t)st.st_size; if (S_ISDIR(st.st_mode)) fno->fattrib = AM_DIR; }
}
FRESULT f_stat(const TCHAR* path, FILINFO* fno)
{
    char p[1400]; resolve(path, p, sizeof p);
    struct stat st; if (stat(p, &st) != 0) return FR_NO_FILE;
    if (fno) { memset(fno, 0, sizeof *fno); fno->fsize = (FSIZE_t)st.st_size; fno->fattrib = S_ISDIR(st.st_mode) ? AM_DIR : 0;
        const char* b = strrchr(path, '/'); snprintf(fno->fname, sizeof fno->fname, "%s", b ? b + 1 : path); }
    return FR_OK;
}
typedef struct { HostDir* h; char path[1400]; } FmdDir;
FRESULT f_opendir(DIR* dp, const TCHAR* path)
{
    FmdDir* d = (FmdDir*)calloc(1, sizeof(FmdDir)); if (!d) return FR_NOT_ENOUGH_CORE;
    resolve(path, d->path, sizeof d->path);
    d->h = opendir(d->path); if (!d->h) { free(d); return FR_NO_PATH; }
    dp->d = d; dp->pat[0] = 0; return FR_OK;
}
FRESULT f_closedir(DIR* dp) { FmdDir* d = (FmdDir*)dp->d; if (d) { closedir(d->h); free(d); dp->d = NULL; } return FR_OK; }
FRESULT f_readdir(DIR* dp, FILINFO* fno)
{
    FmdDir* d = (FmdDir*)dp->d; if (!d) return FR_INVALID_OBJECT;
    for (;;) {
        struct dirent* e = readdir(d->h);
        if (!e) { fno->fname[0] = 0; return FR_OK; }
        if (e->d_name[0] == '.') continue;
        if (dp->pat[0] && fnmatch(dp->pat, e->d_name, FNM_CASEFOLD) != 0) continue;
        fill_info(d->path, e->d_name, fno); return FR_OK;
    }
}
FRESULT f_findfirst(DIR* dp, FILINFO* fno, const TCHAR* path, const TCHAR* pattern)
{
    FRESULT r = f_opendir(dp, path); if (r != FR_OK) return r;
    snprintf(dp->pat, sizeof dp->pat, "%s", pattern); return f_readdir(dp, fno);
}
FRESULT f_findnext(DIR* dp, FILINFO* fno) { return f_readdir(dp, fno); }
