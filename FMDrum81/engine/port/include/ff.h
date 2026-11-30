/* FMDrum81 desktop port: the subset of the FatFs API the LXR firmware uses, mapped onto stdio.
 * All paths are resolved under a root folder set with fmd_fs_set_root().
 * SPDX-License-Identifier: GPL-3.0-only */
#ifndef FMD_FF_H
#define FMD_FF_H
#include <stdint.h>
#include <stdio.h>
typedef unsigned int UINT;
typedef unsigned char BYTE;
typedef uint32_t DWORD;
typedef uint16_t WORD;
typedef char TCHAR;
typedef DWORD FSIZE_t;
typedef enum { FR_OK = 0, FR_DISK_ERR, FR_INT_ERR, FR_NOT_READY, FR_NO_FILE, FR_NO_PATH, FR_INVALID_NAME,
  FR_DENIED, FR_EXIST, FR_INVALID_OBJECT, FR_WRITE_PROTECTED, FR_INVALID_DRIVE, FR_NOT_ENABLED,
  FR_NO_FILESYSTEM, FR_MKFS_ABORTED, FR_TIMEOUT, FR_LOCKED, FR_NOT_ENOUGH_CORE, FR_TOO_MANY_OPEN_FILES,
  FR_INVALID_PARAMETER } FRESULT;
#define FA_READ 0x01
#define FA_WRITE 0x02
#define FA_OPEN_EXISTING 0x00
#define FA_CREATE_NEW 0x04
#define FA_CREATE_ALWAYS 0x08
#define FA_OPEN_ALWAYS 0x10
#define AM_DIR 0x10
typedef struct { int dummy; } FATFS;
typedef struct { FILE* fp; FSIZE_t fptr; FSIZE_t obj_size; } FIL;
typedef struct { void* d; char pat[64]; } FF_DIR;
#define DIR FF_DIR
typedef struct { FSIZE_t fsize; WORD fdate, ftime; BYTE fattrib; TCHAR fname[256]; TCHAR altname[13]; } FILINFO;
void fmd_fs_set_root(const char* root);
FRESULT f_mount(FATFS* fs, const TCHAR* path, BYTE opt);
FRESULT f_open(FIL* fp, const TCHAR* path, BYTE mode);
FRESULT f_close(FIL* fp);
FRESULT f_read(FIL* fp, void* buff, UINT btr, UINT* br);
FRESULT f_write(FIL* fp, const void* buff, UINT btw, UINT* bw);
FRESULT f_lseek(FIL* fp, FSIZE_t ofs);
FRESULT f_chdir(const TCHAR* path);
FRESULT f_mkdir(const TCHAR* path);
FRESULT f_unlink(const TCHAR* path);
FRESULT f_stat(const TCHAR* path, FILINFO* fno);
FRESULT f_opendir(DIR* dp, const TCHAR* path);
FRESULT f_closedir(DIR* dp);
FRESULT f_readdir(DIR* dp, FILINFO* fno);
FRESULT f_findfirst(DIR* dp, FILINFO* fno, const TCHAR* path, const TCHAR* pattern);
FRESULT f_findnext(DIR* dp, FILINFO* fno);
#define _T(x) x
#define _FS_RPATH 2
#define f_tell(fp) ((fp)->fptr)
#define f_size(fp) ((fp)->obj_size)
#define f_eof(fp) ((int)((fp)->fptr == (fp)->obj_size))
#define f_unmount(path) f_mount(0, path, 0)
#endif
