/* Forced into every source of the Switch 2 (libounce, newlib) build. */
#ifndef VITA3K_SWITCH2_COMPAT_H
#define VITA3K_SWITCH2_COMPAT_H

/* newlib hides fileno, setenv, strnlen, fseeko, the *_unlocked stdio calls
 * and the rest of POSIX/GNU behind these under strict -std=c++ */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif

/* no large-file variants: off_t is already 64-bit */
#define stat64 stat
#define fstat64 fstat
#define lstat64 lstat

/* newlib names the timestamps of struct stat st_atim etc. only */
#define st_atime st_atim.tv_sec
#define st_mtime st_mtim.tv_sec
#define st_ctime st_ctim.tv_sec

/* newlib's struct tm has no UTC offset: times are UTC */
#define tm_gmtoff tm_isdst * 0

/* Vulkan comes from the frontend (libretro HW render interface), never
 * from a library loaded by vulkan.hpp */
#define VULKAN_HPP_ENABLE_DYNAMIC_LOADER_TOOL 0

#endif
