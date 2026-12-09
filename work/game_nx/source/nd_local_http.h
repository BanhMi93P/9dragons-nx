/* nd_local_http.h -- In-process virtual loopback TCP socket + local HTTP/1.1 backend
 *                    with atomic SD card save persistence for 9Dragons NX.
 */
#ifndef ND_LOCAL_HTTP_H
#define ND_LOCAL_HTTP_H

#include <stddef.h>
#include <stdint.h>

#define ND_VSOCK_FD_BASE 900
#define ND_VSOCK_MAX     32

int nd_net_is_fd(int fd);

int  nd_net_socket(int domain, int type, int protocol);
int  nd_net_connect(int fd, const void *addr, unsigned addrlen);
long nd_net_send(int fd, const void *buf, size_t len, int flags);
long nd_net_recv(int fd, void *buf, size_t len, int flags);
long nd_net_sendto(int fd, const void *buf, size_t len, int flags, const void *addr, unsigned alen);
long nd_net_recvfrom(int fd, void *buf, size_t len, int flags, void *addr, unsigned *alen);
int  nd_net_close(int fd);
int  nd_net_shutdown(int fd, int how);
int  nd_net_setsockopt(int fd, int level, int optname, const void *optval, unsigned optlen);
int  nd_net_getsockopt(int fd, int level, int optname, void *optval, unsigned *optlen);
int  nd_net_getsockname(int fd, void *addr, unsigned *addrlen);
int  nd_net_getpeername(int fd, void *addr, unsigned *addrlen);
int  nd_net_poll(void *fds, unsigned long nfds, int timeout);
int  nd_net_select(int nfds, void *rfds, void *wfds, void *efds, void *timeout);
int  nd_net_fcntl(int fd, int cmd, long arg);
int  nd_net_ioctl(int fd, unsigned long req, void *arg);

int  nd_net_getaddrinfo(const char *node, const char *service, const void *hints, void **res);
void nd_net_freeaddrinfo(void *res);
int  nd_net_inet_pton(int af, const char *src, void *dst);
const char *nd_net_inet_ntop(int af, const void *src, char *dst, unsigned size);
uint32_t nd_net_inet_addr(const char *cp);
int  nd_net_inet_aton(const char *cp, void *inp);
char *nd_net_inet_ntoa(uint32_t in_addr);

typedef struct {
  char    cat[32];
  int32_t id;
  int32_t qty;
  int32_t rec;
  int64_t gold;
} NdOfflineGrant;

void  nd_http_enqueue_grant(const char *cat, int32_t id, int32_t qty, int32_t rec, int64_t gold);
int   nd_http_pop_grant(NdOfflineGrant *out);
void  nd_http_wait_idle(int min_grace_ms, int max_wait_ms);
char *nd_http_read_char_save_by_name(const char *name, size_t *out_len);

#endif /* ND_LOCAL_HTTP_H */
