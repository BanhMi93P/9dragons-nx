/* android_fs.h -- map Android filesystem paths onto the SD card
 *
 * The game believes it is an installed Android app (/data/user/0/<pkg>/files,
 * /storage/emulated/0/Android/obb/<pkg>, the APK under /data/app/...). Every
 * path-taking libc shim runs its argument through android_path() first.
 *
 * This software may be modified and distributed under the terms of the MIT
 * license. See the LICENSE file for details.
 */
#ifndef __ANDROID_FS_H__
#define __ANDROID_FS_H__

#include <stddef.h>
#include <stdio.h>
#include <sys/types.h>

#define ANDROID_PATH_MAX 512

/* Virtual (Android-side) locations handed to the game through JNI. */
const char *android_apk_path(void);        /* /data/app/.../base.apk        */
const char *android_lib_dir(void);         /* /data/app/.../lib/arm64        */
const char *android_files_dir(void);       /* /data/user/0/<pkg>/files       */
const char *android_cache_dir(void);       /* /data/user/0/<pkg>/cache       */
const char *android_ext_files_dir(void);   /* /storage/emulated/0/Android/data/<pkg>/files */
const char *android_obb_dir(void);         /* /storage/emulated/0/Android/obb/<pkg> */
const char *android_data_dir(void);        /* /data/user/0/<pkg>             */

/* Create the SD-card side of the layout. Call after read_config(). */
void android_fs_init(void);

/* Returns: buf (remapped), `in` (unchanged, relative or already real), or
 * NULL when the path must not exist (e.g. /system/..., /dev/...). */
const char *android_path(const char *in, char *buf, size_t cap);

/* Path-taking wrappers used directly by the import table. */
int   nx_mkdir(const char *path, unsigned mode);
int   nx_rmdir(const char *path);
int   nx_unlink(const char *path);
int   nx_remove(const char *path);
int   nx_rename(const char *a, const char *b);
void *nx_opendir(const char *path);
int   nx_truncate(const char *path, off_t len);
int   nx_statfs(const char *path, void *buf);
int   nx_readlink(const char *path, char *buf, size_t n);

#endif
