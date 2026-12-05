// Switch 2 (libounce): POSIX calls newlib does not have. One user, no
// signals, and sysconf answering what Vita3K asks it.

#include <cerrno>
#include <csignal>
#include <pthread.h>
#include <sys/types.h>
#include <unistd.h>

extern "C" {

uid_t getuid(void) { return 0; }
uid_t geteuid(void) { return 0; }
gid_t getgid(void) { return 0; }
gid_t getegid(void) { return 0; }

// no signals: nothing to mask, no stack to run handlers on
int pthread_sigmask(int how, const sigset_t *set, sigset_t *old) {
    (void)how;
    (void)set;
    if (old)
        sigemptyset(old);
    return 0;
}

int sigaltstack(const stack_t *ss, stack_t *old) {
    (void)ss;
    (void)old;
    errno = ENOSYS;
    return -1;
}

long sysconf(int name) {
    switch (name) {
#ifdef _SC_PAGESIZE
    case _SC_PAGESIZE:
#endif
#if defined(_SC_PAGE_SIZE) && (!defined(_SC_PAGESIZE) || _SC_PAGE_SIZE != _SC_PAGESIZE)
    case _SC_PAGE_SIZE:
#endif
        return 4096;
#ifdef _SC_PHYS_PAGES
    case _SC_PHYS_PAGES:
        // the 12 GB of the console; the application gets less
        return (12LL << 30) / 4096;
#endif
#ifdef _SC_NPROCESSORS_ONLN
    case _SC_NPROCESSORS_ONLN:
#endif
#ifdef _SC_NPROCESSORS_CONF
    case _SC_NPROCESSORS_CONF:
#endif
        return 6;
    default:
        errno = EINVAL;
        return -1;
    }
}

}
