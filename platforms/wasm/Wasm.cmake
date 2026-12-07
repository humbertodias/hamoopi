# WebAssembly link step for the root CMake build.
# The root CMakeLists.txt includes this file and calls the macro below.

macro(hamoopi_wasm_link)
        # Output HAMOOPI.html/.js/.wasm/.data. The game loop is a plain while();
        # ASYNCIFY lets SDL_Delay and each present yield back to the browser.
        set_target_properties(HAMOOPI PROPERTIES SUFFIX ".html")
        target_link_options(HAMOOPI PRIVATE
                -sASYNCIFY
                -sASYNCIFY_STACK_SIZE=65536
                -sSTACK_SIZE=1048576
                -sALLOW_MEMORY_GROWTH=1
                -sINITIAL_MEMORY=134217728
                "--preload-file=${CMAKE_SOURCE_DIR}/data@/data"
                "--preload-file=${CMAKE_SOURCE_DIR}/SETUP.lua@/SETUP.lua"
                "--shell-file=${CMAKE_SOURCE_DIR}/platforms/wasm/shell.html"
        )
        set_property(TARGET HAMOOPI APPEND PROPERTY LINK_DEPENDS
                "${CMAKE_SOURCE_DIR}/platforms/wasm/shell.html" ${HAMOOPI_LUA_PACKAGE_DEPS})
endmacro()
