/* Switch 2 (libounce): no Unix domain sockets; the address type only, for
 * code that declares one (OpenSSL's socket BIO) */
#ifndef VITA3K_SWITCH2_SYS_UN_H
#define VITA3K_SWITCH2_SYS_UN_H
#include <sys/socket.h>
struct sockaddr_un {
	sa_family_t sun_family;
	char sun_path[108];
};
#endif
