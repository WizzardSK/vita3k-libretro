/* Forced into every source of the Switch 2 (libounce, newlib) build. */
#ifndef VITA3K_SWITCH2_COMPAT_H
#define VITA3K_SWITCH2_COMPAT_H

/* newlib hides fileno, setenv, strnlen, fseeko, the *_unlocked stdio calls
 * and the rest of POSIX/GNU behind these under strict -std=c++ */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif

/* a Unix as far as moodycamel's semaphores go (POSIX semaphore.h) */
#ifndef __unix__
#define __unix__ 1
#endif

/* no large-file variants: off_t is already 64-bit */
#define stat64 stat
#define fstat64 fstat
#define lstat64 lstat
#define off64_t off_t

/* newlib's struct tm has no UTC offset: times are UTC */
#define tm_gmtoff tm_isdst * 0

/* Vulkan comes from the frontend (libretro HW render interface), never
 * from a library loaded by vulkan.hpp */
#define VULKAN_HPP_ENABLE_DYNAMIC_LOADER_TOOL 0

#endif
