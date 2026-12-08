/* android_fs.c -- Android path remapping + the SD-card layout
 *
 * This software may be modified and distributed under the terms of the MIT
 * license. See the LICENSE file for details.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>

#include "config.h"
#include "android_fs.h"
#include "util.h"

static char s_apk[ANDROID_PATH_MAX], s_lib[ANDROID_PATH_MAX], s_files[ANDROID_PATH_MAX],
            s_cache[ANDROID_PATH_MAX], s_ext[ANDROID_PATH_MAX], s_obb[ANDROID_PATH_MAX],
            s_data[ANDROID_PATH_MAX];
static char s_root[ANDROID_PATH_MAX];       /* install_root, no trailing slash */
static int  s_ready;

static void build(void) {
  if (s_ready) return;
  snprintf(s_root, sizeof(s_root), "%s", config.install_root);
  size_t n = strlen(s_root);
  while (n > 1 && s_root[n - 1] == '/') s_root[--n] = 0;
  const char *pkg = config.package;
  snprintf(s_apk,   sizeof(s_apk),   "/data/app/~~nx/%s-1/base.apk", pkg);
  snprintf(s_lib,   sizeof(s_lib),   "/data/app/~~nx/%s-1/lib/arm64", pkg);
  snprintf(s_data,  sizeof(s_data),  "/data/user/0/%s", pkg);
  snprintf(s_files, sizeof(s_files), "/data/user/0/%s/files", pkg);
  snprintf(s_cache, sizeof(s_cache), "/data/user/0/%s/cache", pkg);
  snprintf(s_ext,   sizeof(s_ext),   "/storage/emulated/0/Android/data/%s/files", pkg);
  snprintf(s_obb,   sizeof(s_obb),   "/storage/emulated/0/Android/obb/%s", pkg);
  s_ready = 1;
}

const char *android_apk_path(void)       { build(); return s_apk; }
const char *android_lib_dir(void)        { build(); return s_lib; }
const char *android_files_dir(void)      { build(); return s_files; }
const char *android_cache_dir(void)      { build(); return s_cache; }
const char *android_ext_files_dir(void)  { build(); return s_ext; }
const char *android_obb_dir(void)        { build(); return s_obb; }
const char *android_data_dir(void)       { build(); return s_data; }

static void mkdir_p(const char *path) {
  char tmp[ANDROID_PATH_MAX];
  snprintf(tmp, sizeof(tmp), "%s", path);
  for (char *p = tmp + 1; *p; p++) {
    if (*p == '/') { *p = 0; mkdir(tmp, 0777); *p = '/'; }
  }
  mkdir(tmp, 0777);
}

void android_fs_init(void) {
  s_ready = 0;
  build();
  char p[ANDROID_PATH_MAX + 32];
  const char *subs[] = { "data", "data/files", "data/cache", "data/ext", "obb", "sdcard" };
  for (unsigned i = 0; i < sizeof(subs) / sizeof(*subs); i++) {
    snprintf(p, sizeof(p), "%s/%s", s_root, subs[i]);
    mkdir_p(p);
  }
}

static int starts(const char *s, const char *prefix) {
  return !strncmp(s, prefix, strlen(prefix));
}

/* If `in` starts with `prefix` (a directory, with or without trailing slash),
 * return the remainder after it (no leading slash), else NULL. */
static const char *strip_dir(const char *in, const char *prefix) {
  size_t n = strlen(prefix);
  if (strncmp(in, prefix, n)) return NULL;
  if (in[n] == 0) return in + n;
  if (in[n] == '/') return in + n + 1;
  return NULL;
}

const char *android_path(const char *in, char *buf, size_t cap) {
  if (!in) return in;
  build();
  if (in[0] != '/') return in;                       /* relative or device-prefixed */

  const char *rest;

  /* the APK itself */
  if (!strcmp(in, s_apk)) { snprintf(buf, cap, "%s/assets", s_root); return buf; }
  if ((rest = strip_dir(in, s_lib))) { snprintf(buf, cap, "%s/%s", s_root, rest); return buf; }

  /* app-private storage */
  if ((rest = strip_dir(in, s_data)))  { snprintf(buf, cap, "%s/data/%s", s_root, rest); return buf; }
  {
    char alt[ANDROID_PATH_MAX];
    snprintf(alt, sizeof(alt), "/data/data/%s", config.package);
    if ((rest = strip_dir(in, alt))) { snprintf(buf, cap, "%s/data/%s", s_root, rest); return buf; }
  }

  /* shared storage, scoped dirs first */
  if ((rest = strip_dir(in, s_obb))) { snprintf(buf, cap, "%s/obb/%s", s_root, rest); return buf; }
  if ((rest = strip_dir(in, s_ext))) { snprintf(buf, cap, "%s/data/ext/%s", s_root, rest); return buf; }
  {
    char ext_root[ANDROID_PATH_MAX];
    snprintf(ext_root, sizeof(ext_root), "/storage/emulated/0/Android/data/%s", config.package);
    if ((rest = strip_dir(in, ext_root))) { snprintf(buf, cap, "%s/data/ext/%s", s_root, rest); return buf; }
  }
  if ((rest = strip_dir(in, "/storage/emulated/0")) || (rest = strip_dir(in, "/sdcard")) ||
      (rest = strip_dir(in, "/storage/self/primary"))) {
    snprintf(buf, cap, "%s/sdcard/%s", s_root, rest);
    return buf;
  }

  /* Android system font XML + TTF lookup -> <game_root>/fonts/ (Vietnamese TTF fallback) */
  if (!strcmp(in, "/etc/fonts.xml") || !strcmp(in, "/etc/system_fonts.xml") ||
      !strcmp(in, "/etc/fallback_fonts.xml") || !strcmp(in, "/vendor/etc/fallback_fonts.xml")) {
    snprintf(buf, cap, "%s/fonts/fonts.xml", s_root);
    return buf;
  }
  if ((rest = strip_dir(in, "/system/fonts"))) {
    if (!rest[0]) { snprintf(buf, cap, "%s/fonts", s_root); return buf; }
    snprintf(buf, cap, "%s/fonts/%s", s_root, rest);
    struct stat fst;
    if (stat(buf, &fst) == 0) return buf;
    snprintf(buf, cap, "%s/fonts/Roboto-Regular.ttf", s_root);
    return buf;
  }

  /* system probing (su binaries, /system/app/Superuser.apk, build.prop, ...) */
  if (starts(in, "/system/") || starts(in, "/vendor/") || starts(in, "/sbin/") ||
      starts(in, "/dev/") || starts(in, "/sys/") || starts(in, "/data/local/") ||
      starts(in, "/data/app/") || starts(in, "/apex/") || starts(in, "/odm/") ||
      starts(in, "/product/") || starts(in, "/mnt/"))
    return NULL;

  return in;   /* /proc handled by libc_shim, anything else: leave alone */
}

/* ---- wrappers ---------------------------------------------------------- */

#define REMAP(path)                                                   \
  char _b[ANDROID_PATH_MAX];                                          \
  const char *_p = android_path((path), _b, sizeof(_b));              \
  if (!_p) { errno = ENOENT; return -1; }

int nx_mkdir(const char *path, unsigned mode) { REMAP(path); return mkdir(_p, mode); }
int nx_rmdir(const char *path)                { REMAP(path); return rmdir(_p); }
int nx_unlink(const char *path)               { REMAP(path); return unlink(_p); }
int nx_remove(const char *path)               { REMAP(path); return remove(_p); }
int nx_truncate(const char *path, off_t len)  { REMAP(path); return truncate(_p, len); }

int nx_rename(const char *a, const char *b) {
  char ba[ANDROID_PATH_MAX], bb[ANDROID_PATH_MAX];
  const char *pa = android_path(a, ba, sizeof(ba));
  const char *pb = android_path(b, bb, sizeof(bb));
  if (!pa || !pb) { errno = ENOENT; return -1; }
  return rename(pa, pb);
}

extern void fs_log_skipped(const char *what, const char *path);

void *nx_opendir(const char *path) {
  char b[ANDROID_PATH_MAX];
  const char *p = android_path(path, b, sizeof(b));
  if (!p) { fs_log_skipped("opendir", path); errno = ENOENT; return NULL; }
  return opendir(p);
}

int nx_readlink(const char *path, char *buf, size_t n) {
  (void)path; (void)buf; (void)n;
  errno = EINVAL;          /* no symlinks on FAT/exFAT */
  return -1;
}

/* bionic arm64 `struct statfs` is all 64-bit fields */
struct bionic_statfs {
  long f_type, f_bsize, f_blocks, f_bfree, f_bavail, f_files, f_ffree;
  int  f_fsid[2];
  long f_namelen, f_frsize, f_flags, f_spare[4];
};

int nx_statfs(const char *path, void *buf) {
  (void)path;
  struct bionic_statfs *s = buf;
  memset(s, 0, sizeof(*s));
  s->f_type = 0xEF53;
  s->f_bsize = s->f_frsize = 4096;
  s->f_blocks = 8 * 1024 * 1024;           /* 32 GiB */
  s->f_bfree = s->f_bavail = 4 * 1024 * 1024;
  s->f_files = s->f_ffree = 1000000;
  s->f_namelen = 255;
  return 0;
}
