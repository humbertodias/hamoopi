# PlayStation 4 host, SDL options, OpenOrbis SDL patches, and PKG link.
# The root CMakeLists.txt includes this file and calls the macros below.

macro(hamoopi_ps4_host)
    set(PLATFORM_HOST_SRC platforms/ps4/src/platform_ps4.c)
    set(HAMOOPI_SDL_GIT_REPOSITORY https://github.com/libsdl-org/SDL.git)
    set(HAMOOPI_SDL_GIT_TAG release-3.4.22)

    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_SYSTEM_ICONV OFF CACHE BOOL "" FORCE)
    set(SDL_DLOPEN_NOTES OFF CACHE BOOL "" FORCE)
    set(SDL_DEPS_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
    set(SDL_RENDER_GPU OFF CACHE BOOL "" FORCE)
    set(SDL_GPU OFF CACHE BOOL "" FORCE)
    set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
    set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
    set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
    set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
    set(SDL_DIALOG OFF CACHE BOOL "" FORCE)
    set(SDL_X11 OFF CACHE BOOL "" FORCE)
    set(SDL_WAYLAND OFF CACHE BOOL "" FORCE)
    set(SDL_KMSDRM OFF CACHE BOOL "" FORCE)
    set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
    set(SDL_OSS OFF CACHE BOOL "" FORCE)
    set(SDL_ALSA OFF CACHE BOOL "" FORCE)
    set(SDL_JACK OFF CACHE BOOL "" FORCE)
    set(SDL_PIPEWIRE OFF CACHE BOOL "" FORCE)
    set(SDL_PULSEAUDIO OFF CACHE BOOL "" FORCE)
    set(SDL_SNDIO OFF CACHE BOOL "" FORCE)
    set(SDL_DBUS OFF CACHE BOOL "" FORCE)
    set(SDL_IBUS OFF CACHE BOOL "" FORCE)
    set(SDL_LIBUDEV OFF CACHE BOOL "" FORCE)
    set(SDL_PTHREADS ON CACHE BOOL "" FORCE)
    # Upstream SDL3 has no Orbis video driver. The offscreen driver creates
    # the window the software renderer needs; VideoOut presents the frame.
    set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "" FORCE)
    set(HAVE_FDATASYNC OFF CACHE BOOL "" FORCE)
    set(HAVE_GETHOSTNAME OFF CACHE BOOL "" FORCE)
    set(HAVE_SYSCONF OFF CACHE BOOL "" FORCE)
    set(HAVE_GETPAGESIZE OFF CACHE BOOL "" FORCE)

    set(CMAKE_LINKER "${CMAKE_SOURCE_DIR}/platforms/ps4/ld-wrapper.sh" CACHE FILEPATH "" FORCE)
    # try_compile builds a static library, so ar rejects -Wl,--version-script
    # and SDL treats that as a missing linker. The real executable is linked
    # with ld.lld, which accepts the translated option.
    set(LINKER_SUPPORTS_VERSION_SCRIPT TRUE CACHE INTERNAL "" FORCE)
    if(DEFINED ENV{OO_PS4_TOOLCHAIN} AND IS_DIRECTORY "$ENV{OO_PS4_TOOLCHAIN}")
        link_directories("$ENV{OO_PS4_TOOLCHAIN}/lib")
        set(CMAKE_EXE_LINKER_FLAGS
            "-m elf_x86_64 -pie --script $ENV{OO_PS4_TOOLCHAIN}/link.x --eh-frame-hdr -L$ENV{OO_PS4_TOOLCHAIN}/lib $ENV{OO_PS4_TOOLCHAIN}/lib/crt1.o"
            CACHE STRING "" FORCE)
    endif()
    set(THREADS_HAVE_PTHREAD_ARG FALSE CACHE BOOL "" FORCE)
    set(CMAKE_SKIP_RPATH TRUE CACHE BOOL "" FORCE)
    set(CMAKE_SKIP_INSTALL_RPATH TRUE CACHE BOOL "" FORCE)
endmacro()

function(hamoopi_ps4_populate_sdl)
    FetchContent_GetProperties(SDL3)
    if(NOT sdl3_POPULATED)
        FetchContent_Populate(SDL3)
        FetchContent_GetProperties(SDL3)
    endif()
    set(_ps4_sdl_cmake "${sdl3_SOURCE_DIR}/CMakeLists.txt")
    file(READ "${_ps4_sdl_cmake}" _ps4_sdl_cmake_text)
    set(_ps4_virtual_old "dep_option(SDL_VIRTUAL_JOYSTICK    \"Enable the virtual-joystick driver\" ON SDL_HIDAPI OFF)")
    set(_ps4_virtual_new "set_option(SDL_VIRTUAL_JOYSTICK    \"Enable the virtual-joystick driver\" ON)")
    if(_ps4_sdl_cmake_text MATCHES "dep_option\\(SDL_VIRTUAL_JOYSTICK")
        string(REPLACE "${_ps4_virtual_old}" "${_ps4_virtual_new}" _ps4_sdl_cmake_text "${_ps4_sdl_cmake_text}")
        file(WRITE "${_ps4_sdl_cmake}" "${_ps4_sdl_cmake_text}")
    elseif(NOT _ps4_sdl_cmake_text MATCHES "set_option\\(SDL_VIRTUAL_JOYSTICK")
        message(FATAL_ERROR "SDL joystick option changed; the PS4 virtual pad patch does not apply")
    endif()
    set(sdl3_SOURCE_DIR "${sdl3_SOURCE_DIR}" PARENT_SCOPE)
    set(sdl3_BINARY_DIR "${sdl3_BINARY_DIR}" PARENT_SCOPE)
endfunction()

function(hamoopi_ps4_patch_sdl)
    if(NOT HAMOOPI_PS4)
        return()
    endif()

    set(_ps4_surface "${sdl3_SOURCE_DIR}/src/video/SDL_surface.c")
    if(EXISTS "${_ps4_surface}")
        file(READ "${_ps4_surface}" _ps4_surface_text)
        if(NOT _ps4_surface_text MATCHES "HAMOOPI_PS4_SURFACE_MALLOC")
            set(_ps4_surface_old
"        if (SDL_GetHintBoolean(\"SDL_SURFACE_MALLOC\", false)) {
            surface->pixels = SDL_malloc(size);
        } else {
            surface->flags |= SDL_SURFACE_SIMD_ALIGNED;
            surface->pixels = SDL_aligned_alloc(SDL_GetSIMDAlignment(), size);
        }")
            set(_ps4_surface_new
"#ifdef __ORBIS__
        /* HAMOOPI_PS4_SURFACE_MALLOC
           Aligned allocation faults on this libc. A plain block is enough
           for the software surfaces. */
        surface->pixels = SDL_malloc(size);
#else
        if (SDL_GetHintBoolean(\"SDL_SURFACE_MALLOC\", false)) {
            surface->pixels = SDL_malloc(size);
        } else {
            surface->flags |= SDL_SURFACE_SIMD_ALIGNED;
            surface->pixels = SDL_aligned_alloc(SDL_GetSIMDAlignment(), size);
        }
#endif")
            if(NOT _ps4_surface_text MATCHES "SDL_GetHintBoolean\\(\"SDL_SURFACE_MALLOC\"")
                message(FATAL_ERROR "SDL surface source changed; the PS4 malloc patch does not apply")
            endif()
            string(REPLACE "${_ps4_surface_old}" "${_ps4_surface_new}"
                _ps4_surface_text "${_ps4_surface_text}")
            file(WRITE "${_ps4_surface}" "${_ps4_surface_text}")
        endif()
    endif()

    # OpenOrbis pthread types exist, but the generic lock path faults when
    # SDL creates its first mutex. Keep SDL's ownership logic and send the
    # primitive operations to libkernel.
    set(_ps4_mutex "${sdl3_SOURCE_DIR}/src/thread/pthread/SDL_sysmutex.c")
    if(EXISTS "${_ps4_mutex}")
        file(READ "${_ps4_mutex}" _ps4_mutex_text)
        if(NOT _ps4_mutex_text MATCHES "HAMOOPI_PS4_MUTEX")
            if(NOT _ps4_mutex_text MATCHES "#include \"SDL_sysmutex_c.h\"")
                message(FATAL_ERROR "SDL mutex source changed; the PS4 mutex patch does not apply")
            endif()
            string(REPLACE
"#include \"SDL_sysmutex_c.h\""
"#include \"SDL_sysmutex_c.h\"

#ifdef __ORBIS__
#include <orbis/libkernel.h>
#define HAMOOPI_PS4_MUTEX 1
static int SDL_PS4_InitMutex(pthread_mutex_t *mutex)
{
    void *attr_storage = NULL;
    OrbisPthreadMutexattr *attr = (OrbisPthreadMutexattr *)&attr_storage;
    int rc = scePthreadMutexattrInit(attr);
    if (rc == 0) {
        rc = scePthreadMutexattrSettype(attr, PTHREAD_MUTEX_RECURSIVE);
    }
    if (rc == 0) {
        rc = scePthreadMutexInit((OrbisPthreadMutex *)mutex, attr, \"SDL mutex\");
    }
    if (attr_storage) {
        scePthreadMutexattrDestroy(attr);
    }
    return rc;
}
#define pthread_mutexattr_init(a) 0
#define pthread_mutexattr_destroy(a) 0
#define pthread_mutexattr_settype(a, t) 0
#define pthread_mutex_init(m, a) SDL_PS4_InitMutex(m)
#define pthread_mutex_destroy(m) scePthreadMutexDestroy((OrbisPthreadMutex *)(m))
#define pthread_mutex_lock(m) scePthreadMutexLock((OrbisPthreadMutex *)(m))
#define pthread_mutex_unlock(m) scePthreadMutexUnlock((OrbisPthreadMutex *)(m))
static int SDL_PS4_TryLockMutex(pthread_mutex_t *mutex)
{
    return scePthreadMutexTrylock((OrbisPthreadMutex *)mutex) == 0 ? 0 : EBUSY;
}
#define pthread_mutex_trylock(m) SDL_PS4_TryLockMutex(m)
#endif"
                _ps4_mutex_text "${_ps4_mutex_text}")
            file(WRITE "${_ps4_mutex}" "${_ps4_mutex_text}")
        endif()
    endif()

    # The process-wide property table takes a pthread rwlock that stalls
    # here. Entries keep their own mutexes. The game thread publishes the
    # table before any other thread reads it.
    set(_ps4_properties "${sdl3_SOURCE_DIR}/src/SDL_properties.c")
    if(EXISTS "${_ps4_properties}")
        file(READ "${_ps4_properties}" _ps4_properties_text)
        if(_ps4_properties_text MATCHES "SDL_CreateHashTable\\(0, true, SDL_HashID")
            string(REPLACE
                "SDL_CreateHashTable(0, true, SDL_HashID"
                "SDL_CreateHashTable(0, false, SDL_HashID"
                _ps4_properties_text "${_ps4_properties_text}")
            file(WRITE "${_ps4_properties}" "${_ps4_properties_text}")
        elseif(NOT _ps4_properties_text MATCHES "SDL_CreateHashTable\\(0, false, SDL_HashID")
            message(FATAL_ERROR "SDL properties source changed; the PS4 patch does not apply")
        endif()
    endif()

    foreach(_ps4_sdl_tgt SDL3-static SDL3_test SDL3-shared SDL3_image-static SDL3_mixer-static SDL3_ttf-static)
        if(TARGET ${_ps4_sdl_tgt})
            get_target_property(_ps4_lo ${_ps4_sdl_tgt} INTERFACE_LINK_OPTIONS)
            if(_ps4_lo AND NOT _ps4_lo STREQUAL "NOTFOUND")
                list(REMOVE_ITEM _ps4_lo "-pthread")
                set_property(TARGET ${_ps4_sdl_tgt} PROPERTY INTERFACE_LINK_OPTIONS "${_ps4_lo}")
            endif()
        endif()
    endforeach()
endfunction()

macro(hamoopi_ps4_link)
    set_target_properties(HAMOOPI PROPERTIES SUFFIX ".elf")
    target_link_libraries(HAMOOPI
        c
        kernel
        pthread
        ScePad
        SceUserService
        SceVideoOut
        SceAudioOut
        SceSystemService
        m
    )
endmacro()
