/* vapk.h -- virtual APK: presents the assets folder as a stored (uncompressed)
 * ZIP archive named like the Android base.apk, so Unity's
 * jar:file://<apk>!/assets/bin/Data reader works without a real APK.
 *
 * This software may be modified and distributed under the terms of the MIT
 * license. See the LICENSE file for details.
 */
#ifndef __VAPK_H__
#define __VAPK_H__

#include <stdio.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/stat.h>

int     vapk_is_path(const char *android_path);   /* is this the fake base.apk path? */
int     vapk_ready(void);                         /* assets indexed OK? (builds on first call) */
int     vapk_open(void);                          /* virtual fd or -1 */
int     vapk_is_fd(int fd);
ssize_t vapk_read(int fd, void *buf, size_t n);
ssize_t vapk_pread(int fd, void *buf, size_t n, off_t off);
off_t   vapk_lseek(int fd, off_t off, int whence);
int     vapk_close(int fd);
uint64_t vapk_size(void);
FILE   *vapk_fopen(void);
int     vapk_lookup_asset(const char *path, int *is_dir_out, uint64_t *size_out);

#endif
