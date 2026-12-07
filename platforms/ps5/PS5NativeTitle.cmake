# Native title: relink the game with the ProsperoStore CRT, then sign eboot.bin.
# The home screen loader rejects the payload ELF (CE-100008-9).

set(PS5_NATIVE_TOOLS "/opt/ps5-native" CACHE PATH "PS5 native application tools")
if(DEFINED ENV{PS5_PAYLOAD_SDK})
    set(_ps5_native_sdk "$ENV{PS5_PAYLOAD_SDK}")
else()
    set(_ps5_native_sdk "/opt/ps5-payload-sdk")
endif()
set(_ps5_native_sdk_lib "${_ps5_native_sdk}/target/lib")
set(_ps5_native_libc "${CMAKE_CURRENT_BINARY_DIR}/libc-native.a")
set(_ps5_native_layout "${PS5_NATIVE_TOOLS}/ps5-pie.ld")
set(_ps5_native_symbols "${PS5_NATIVE_TOOLS}/app-symbols.map")
set(_ps5_native_crt "${PS5_NATIVE_TOOLS}/app_crt.cpp")

if(NOT EXISTS "${PS5_NATIVE_TOOLS}/ps5-native-tool")
    message(STATUS "PS5 native title tools not found; the package keeps the payload ELF")
    return()
endif()

foreach(_ps5_native_file IN ITEMS "${_ps5_native_crt}" "${_ps5_native_layout}"
        "${_ps5_native_symbols}" "${PS5_NATIVE_TOOLS}/ps5-native-tool"
        "${_ps5_native_sdk_lib}/libc.a")
    if(NOT EXISTS "${_ps5_native_file}")
        message(FATAL_ERROR "Missing PS5 native title toolchain file: ${_ps5_native_file}")
    endif()
endforeach()

add_custom_command(
        OUTPUT "${_ps5_native_libc}"
        COMMAND "${CMAKE_COMMAND}" -E copy "${_ps5_native_sdk_lib}/libc.a" "${_ps5_native_libc}"
        COMMAND "${CMAKE_AR}" d "${_ps5_native_libc}" syscalls.o mman.o
        DEPENDS "${_ps5_native_sdk_lib}/libc.a"
        VERBATIM
)
add_custom_target(HAMOOPI_ps5_native_libc DEPENDS "${_ps5_native_libc}")

# The game project is C. The native CRT is C++, and CMake drops that source
# unless CXX is enabled, which leaves eboot.bin without _start.
set(_ps5_native_try_compile "${CMAKE_TRY_COMPILE_TARGET_TYPE}")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
enable_language(CXX)
set(CMAKE_TRY_COMPILE_TARGET_TYPE "${_ps5_native_try_compile}")

add_library(HAMOOPI_ps5_native_crt OBJECT "${_ps5_native_crt}")
set_property(TARGET HAMOOPI_ps5_native_crt PROPERTY INCLUDE_DIRECTORIES "")
target_compile_features(HAMOOPI_ps5_native_crt PRIVATE cxx_std_20)
target_compile_options(HAMOOPI_ps5_native_crt PRIVATE
        -fno-exceptions -fno-rtti -fno-use-cxa-atexit)

add_executable(HAMOOPI_ps5_native_pie EXCLUDE_FROM_ALL
        src/game/main.c
        platforms/ps5/src/ps5_native_runtime.c
        platforms/ps5/src/ps5_native_heap.c
        $<TARGET_OBJECTS:HAMOOPI_ps5_native_crt>
)
add_dependencies(HAMOOPI_ps5_native_pie HAMOOPI_ps5_native_libc)
target_compile_definitions(HAMOOPI_ps5_native_pie PRIVATE
        SDL_MAIN_HANDLED
        HAMOOPI_PS5_NATIVE_TITLE=1)
target_link_libraries(HAMOOPI_ps5_native_pie PRIVATE
        HAMOOPI_LIB
        png_static
        zlibstatic
        kernel
        SceLibcInternal
        "${_ps5_native_libc}"
)
target_link_options(HAMOOPI_ps5_native_pie PRIVATE
        -nostartfiles -nodefaultlibs
        "LINKER:-T,${_ps5_native_layout}"
        "LINKER:--version-script,${_ps5_native_symbols}"
        "LINKER:--wrap=stat,--wrap=access,--wrap=exit,--wrap=_exit,--wrap=_Exit"
        "LINKER:--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=posix_memalign,--wrap=aligned_alloc,--wrap=strdup"
        "LINKER:--wrap=pthread_mutex_init,--wrap=pthread_mutex_lock,--wrap=pthread_mutex_unlock,--wrap=pthread_mutex_trylock,--wrap=pthread_mutex_destroy"
        "LINKER:--wrap=sceSystemServiceHideSplashScreen,--wrap=sceVideoOutOpen"
        "LINKER:--wrap=sceKernelAllocateMainDirectMemory,--wrap=sceKernelMapDirectMemory,--wrap=sceKernelCreateEqueue"
        "LINKER:--wrap=sceVideoOutAddFlipEvent,--wrap=sceVideoOutSetFlipRate,--wrap=sceVideoOutRegisterBuffers2"
        "LINKER:--wrap=sceUserServiceInitialize,--wrap=sceUserServiceGetForegroundUser,--wrap=scePadInit,--wrap=scePadOpen"
        "LINKER:--wrap=pthread_rwlock_init,--wrap=pthread_rwlock_destroy,--wrap=pthread_rwlock_rdlock,--wrap=pthread_rwlock_wrlock"
        "LINKER:--wrap=pthread_rwlock_tryrdlock,--wrap=pthread_rwlock_trywrlock,--wrap=pthread_rwlock_unlock"
        "LINKER:--wrap=sceUserServiceGetLoginUserIdList,--wrap=scePadSetVibrationMode,--wrap=scePadReadState"
        "LINKER:-e,_start,--eh-frame-hdr,--no-dynamic-linker,--as-needed,--gc-sections"
)
set_target_properties(HAMOOPI_ps5_native_pie PROPERTIES
        LINKER_LANGUAGE C
        SUFFIX ".elf"
        LINK_DEPENDS "${_ps5_native_layout};${_ps5_native_symbols}"
)

set(_ps5_native_elf "${CMAKE_BINARY_DIR}/HAMOOPI-native.elf")
set(_ps5_native_eboot "${CMAKE_BINARY_DIR}/eboot.bin")
add_custom_command(
        OUTPUT "${_ps5_native_eboot}"
        COMMAND "${PS5_NATIVE_TOOLS}/ps5-native-tool" link
            --in "$<TARGET_FILE:HAMOOPI_ps5_native_pie>" --out "${_ps5_native_elf}"
            --stub-dir "${_ps5_native_sdk_lib}" --file-name eboot.elf
            --module-sdk 0x02000009 --companion-sdk 0x08050001 --heap-size 0xffffffffffffffff
        COMMAND "${PS5_NATIVE_TOOLS}/ps5-native-tool" self --sign
            --in "${_ps5_native_elf}" --out "${_ps5_native_eboot}" --magic 0x1D3D154F
        DEPENDS HAMOOPI_ps5_native_pie "${PS5_NATIVE_TOOLS}/ps5-native-tool"
        BYPRODUCTS "${_ps5_native_elf}"
        VERBATIM
)
add_custom_target(HAMOOPI_ps5_native DEPENDS "${_ps5_native_eboot}")
