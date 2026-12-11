/* nd_datapack.h -- Single-file packed reader for assets/bin/data_pack.bin.
 *
 * Eliminates Switch fsdev_stat/fsdev_open linear scans over 8,594 flat files
 * in assets/bin/Data/ by serving read-only assets from a single open fd + RAM
 * hash table + LRU 512 KB block cache.
 */
#ifndef ND_DATAPACK_H
#define ND_DATAPACK_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/types.h>

#define ND_DPK_FD_BASE  700
#define ND_DPK_MAX_OPEN 196

int      nd_dpk_init(const char *game_root);
int      nd_dpk_ready(void);
int      nd_dpk_lookup(const char *path, uint64_t *size_out);
int      nd_dpk_open(const char *path);
FILE    *nd_dpk_fopen(const char *path);
int      nd_dpk_is_fd(int fd);
ssize_t  nd_dpk_read(int fd, void *buf, size_t n);
ssize_t  nd_dpk_pread(int fd, void *buf, size_t n, off_t off);
ssize_t  nd_dpk_pread_by_rel(const char *rel_after_assets, void *buf, size_t n, uint64_t off);
off_t    nd_dpk_lseek(int fd, off_t off, int whence);
int64_t  nd_dpk_fstat_size(int fd);
int      nd_dpk_dup(int fd);
int      nd_dpk_close(int fd);

void nd_dpk_get_stats(uint64_t *opens, uint64_t *cache_hits,
                      uint64_t *cache_fills, uint64_t *sd_bytes);
size_t nd_dpk_purge_cache(void);

#endif /* ND_DATAPACK_H */
