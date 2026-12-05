/* Switch 2 (libounce): no interface list; getifaddrs fails, so the
 * network code finds no address to report */
#ifndef VITA3K_SWITCH2_IFADDRS_H
#define VITA3K_SWITCH2_IFADDRS_H
#include <errno.h>
#include <sys/socket.h>
struct ifaddrs {
	struct ifaddrs *ifa_next;
	char *ifa_name;
	unsigned int ifa_flags;
	struct sockaddr *ifa_addr;
	struct sockaddr *ifa_netmask;
	struct sockaddr *ifa_dstaddr;
	void *ifa_data;
};
static inline int getifaddrs(struct ifaddrs **ifap) { *ifap = 0; errno = ENOSYS; return -1; }
static inline void freeifaddrs(struct ifaddrs *ifa) { (void)ifa; }
#endif
