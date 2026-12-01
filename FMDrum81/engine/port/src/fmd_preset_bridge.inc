/* FMDrum81 desktop port: included at the end of presetManager.c (same translation unit) to reach
 * its static kit reader/writer for importing and exporting single LXR-02 kit files.
 * SPDX-License-Identifier: GPL-3.0-only */
#include <string.h>
static void fmd_splitPath(const char* path, char* dir, size_t dn, const char** base)
{
    const char* s = strrchr(path, '/');
    { const char* s2 = strrchr(path, '\\'); if (s2 && (!s || s2 > s)) s = s2; } /* Windows paths use backslashes */
    if (!s) { snprintf(dir, dn, "."); *base = path; return; }
    size_t n = (size_t)(s - path); if (n >= dn) n = dn - 1;
    memcpy(dir, path, n); dir[n] = 0; *base = s + 1;
}
int fmd_fileImportKit(const char* path, int slot, const char* dataRoot)
{
    char dir[1024]; const char* base; unsigned int br;
    fmd_splitPath(path, dir, sizeof dir, &base);
    fmd_fs_set_root(dir);
    FRESULT res = f_open((FIL*)&SDFile, base, FA_OPEN_EXISTING | FA_READ);
    if (res == FR_OK) {
        res = f_read((FIL*)&SDFile, (void*)savefileNames[slot][KIT_NAMES], 8, &br);
        if (res == FR_OK && br == 8) res = preset_readDrumsetData((uint8_t)slot, 0); else res = FR_DISK_ERR;
        f_close((FIL*)&SDFile);
    }
    fmd_fs_set_root(dataRoot);
    return res == FR_OK;
}
int fmd_fileExportKit(const char* path, int slot, const char* dataRoot)
{
    char dir[1024]; const char* base; unsigned int bw;
    fmd_splitPath(path, dir, sizeof dir, &base);
    fmd_fs_set_root(dir);
    FRESULT res = f_open((FIL*)&SDFile, base, FA_CREATE_ALWAYS | FA_WRITE);
    if (res == FR_OK) {
        res = f_write((FIL*)&SDFile, (void*)savefileNames[slot][KIT_NAMES], 8, &bw);
        if (res == FR_OK) preset_writeDrumsetData((uint8_t)slot, 0);
        f_close((FIL*)&SDFile);
    }
    fmd_fs_set_root(dataRoot);
    return res == FR_OK;
}
