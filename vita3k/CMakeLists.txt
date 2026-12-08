include("${CMAKE_SOURCE_DIR}/cmake/version.cmake")
add_custom_target(vita3k_version
	COMMAND ${CMAKE_COMMAND} "-DVITA3K_BINARY_DIR=${CMAKE_BINARY_DIR}" "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}" -P "${CMAKE_SOURCE_DIR}/cmake/version.cmake"
	BYPRODUCTS "${CMAKE_BINARY_DIR}/vita3k/config/version.cpp" "${CMAKE_BINARY_DIR}/vita3k/config/gitver.h"
	VERBATIM)

include_directories(${CMAKE_BINARY_DIR}/vita3k/config)

if(${CMAKE_SYSTEM_NAME} MATCHES "Linux")
	set(LINUX TRUE)

	# The window systems are for the surface the standalone makes. The core
	# makes none - the frontend owns the window - and links neither, so it
	# loads where they are absent.
	if(NOT BUILD_LIBRETRO)
		find_package(X11)
		if(X11_FOUND)
			add_compile_definitions(HAVE_X11)
		endif()

		find_package(PkgConfig)
		if(PkgConfig_FOUND)
			pkg_check_modules(WAYLAND wayland-client)
			if(WAYLAND_FOUND)
				add_compile_definitions(HAVE_WAYLAND)
			endif()
		endif()
	endif()
endif()

get_boost()

include_directories(${Boost_INCLUDE_DIRS})

if (USE_DISCORD_RICH_PRESENCE)
	add_definitions(-DUSE_DISCORD)
endif()

if(BUILD_LIBRETRO)
	add_definitions(-DBUILD_LIBRETRO)
endif()

set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT MSVC)
	add_compile_options(-Wformat -Werror=format-security)
endif()

add_subdirectory(app)
add_subdirectory(audio)
add_subdirectory(camera)
add_subdirectory(cheat)
add_subdirectory(input)
add_subdirectory(config)
add_subdirectory(cpu)
add_subdirectory(ctrl)
add_subdirectory(codec)
add_subdirectory(compat)
add_subdirectory(dialog)
add_subdirectory(display)
add_subdirectory(features)
add_subdirectory(glutil)
add_subdirectory(gxm)
add_subdirectory(ime)
add_subdirectory(net)
add_subdirectory(ngs)
add_subdirectory(np)
add_subdirectory(emuenv)
add_subdirectory(http)
add_subdirectory(io)
add_subdirectory(kernel)
add_subdirectory(lang)
add_subdirectory(mem)
add_subdirectory(patch)
add_subdirectory(module)
add_subdirectory(modules)
add_subdirectory(motion)
add_subdirectory(nids)
add_subdirectory(overlay)
add_subdirectory(regmgr)
add_subdirectory(renderer)
add_subdirectory(rtc)
add_subdirectory(sdl-frontend)
add_subdirectory(shader)
add_subdirectory(threads)
add_subdirectory(touch)
add_subdirectory(util)
add_subdirectory(gdbstub)
add_subdirectory(packages)
add_subdirectory(vkutil)

# The libretro core; the standalone executable, the Android app and the Qt GUI
# are not part of this repository (.upstream-excluded)
add_subdirectory(libretro)
