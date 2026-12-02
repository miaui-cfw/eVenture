# eVenture: the reader core (NekoReader's loader + renderer, core/), eVenture Studio (the
# creator, studio/) and the web reader page (web/). One C code base for Linux, Windows,
# macOS and the browser (Emscripten: emcmake cmake ...).
#
#   cmake -B build && cmake --build build                    # desktop: eventure-studio
#   emcmake cmake -B build-web && cmake --build build-web     # web: build-web/site (Pages)
#
# NekoReader's sources come from NEKOREADER_DIR, else ../NekoReader (a working copy next to this
# one), else the third_party/NekoReader submodule (what CI and fresh clones use).
cmake_minimum_required(VERSION 3.21)
project(eVenture VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ---- Emscripten's cache ----------------------------------------------------------
# The first web build writes Emscripten's FreeType, zlib and SDL2 ports into its cache.
# Distribution packages (Debian's emscripten) keep that cache read-only under /usr/share and
# frozen: then the build uses a cache of its own, seeded once from the system one, through
# EM_CACHE / EM_FROZEN_CACHE=0 on every compile and link. An EM_CACHE of the user's own wins.
if(EMSCRIPTEN AND NOT DEFINED ENV{EM_CACHE})
    execute_process(COMMAND "${EMSCRIPTEN_ROOT_PATH}/em-config${EMCC_SUFFIX}" CACHE
                    OUTPUT_VARIABLE EM_SYSTEM_CACHE OUTPUT_STRIP_TRAILING_WHITESPACE)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E touch "${EM_SYSTEM_CACHE}/.eventure-write-test"
                    RESULT_VARIABLE em_not_writable OUTPUT_QUIET ERROR_QUIET)
    file(REMOVE "${EM_SYSTEM_CACHE}/.eventure-write-test")
    if(em_not_writable)
        if(DEFINED ENV{XDG_CACHE_HOME})
            set(EVENTURE_EM_CACHE "$ENV{XDG_CACHE_HOME}/emscripten" CACHE PATH "Emscripten cache for the web build")
        else()
            set(EVENTURE_EM_CACHE "$ENV{HOME}/.cache/emscripten" CACHE PATH "Emscripten cache for the web build")
        endif()
        if(NOT EXISTS "${EVENTURE_EM_CACHE}/sysroot")
            message(STATUS "Emscripten: seeding ${EVENTURE_EM_CACHE} from ${EM_SYSTEM_CACHE} (read-only)")
            file(MAKE_DIRECTORY "${EVENTURE_EM_CACHE}")
            file(COPY "${EM_SYSTEM_CACHE}/" DESTINATION "${EVENTURE_EM_CACHE}")
        endif()
        message(STATUS "Emscripten cache: ${EVENTURE_EM_CACHE}")
        set(em_env "${CMAKE_COMMAND}" -E env "EM_CACHE=${EVENTURE_EM_CACHE}" EM_FROZEN_CACHE=0)
        foreach(lang C CXX)
            set(CMAKE_${lang}_COMPILER_LAUNCHER ${em_env})
            set(CMAKE_${lang}_LINKER_LAUNCHER ${em_env})
        endforeach()
    endif()
endif()

option(EVENTURE_STUDIO "Build eVenture Studio (needs SDL2 and the cimgui submodule)" ON)
option(EVENTURE_TESTS "Build the native comparison tests (tests/)" OFF)

# ---- NekoReader ---------------------------------------------------------------
if(NOT NEKOREADER_DIR)
    if(EXISTS "${CMAKE_SOURCE_DIR}/../NekoReader/src/renderer.c")
        set(NEKOREADER_DIR "${CMAKE_SOURCE_DIR}/../NekoReader")
    else()
        set(NEKOREADER_DIR "${CMAKE_SOURCE_DIR}/third_party/NekoReader")
    endif()
endif()
if(NOT EXISTS "${NEKOREADER_DIR}/src/renderer.c")
    message(FATAL_ERROR "NekoReader not found in ${NEKOREADER_DIR}: git submodule update --init third_party/NekoReader")
endif()
message(STATUS "NekoReader: ${NEKOREADER_DIR}")
set(MR "${NEKOREADER_DIR}/src")
set(NEKOREADER_SOURCES ${MR}/renderer.c ${MR}/comic.c ${MR}/vecart.c ${MR}/events.c
                      ${MR}/book_loader.c ${MR}/epub.c ${MR}/zip.c ${MR}/json.c)

# ---- built-in files: NekoReader's fonts and themes -------------------------------
file(GLOB FONT_FILES CONFIGURE_DEPENDS "${NEKOREADER_DIR}/fonts/*.ttf" "${NEKOREADER_DIR}/fonts/*.otf")
file(GLOB THEME_FILES CONFIGURE_DEPENDS "${NEKOREADER_DIR}/themes/*.json")
list(SORT FONT_FILES)
list(SORT THEME_FILES)
set(EMBED_INPUTS "")
foreach(f IN LISTS FONT_FILES)
    get_filename_component(n "${f}" NAME)
    list(APPEND EMBED_INPUTS "fonts/${n}=${f}")
endforeach()
foreach(f IN LISTS THEME_FILES)
    get_filename_component(n "${f}" NAME)
    list(APPEND EMBED_INPUTS "themes/${n}=${f}")
endforeach()
# "|" separates the entries: an escaped ";" reaches CMake as is through cmd.exe on Windows.
string(REPLACE ";" "|" EMBED_ARG "${EMBED_INPUTS}")
add_custom_command(
    OUTPUT "${CMAKE_BINARY_DIR}/resources.c"
    COMMAND ${CMAKE_COMMAND} "-DOUT=${CMAKE_BINARY_DIR}/resources.c" "-DINPUTS=${EMBED_ARG}"
            -P "${CMAKE_SOURCE_DIR}/cmake/embed.cmake"
    DEPENDS ${FONT_FILES} ${THEME_FILES} "${CMAKE_SOURCE_DIR}/cmake/embed.cmake"
    COMMENT "Building in NekoReader's fonts and themes"
    VERBATIM)

# ---- dependencies: FreeType, zlib ------------------------------------------------
if(EMSCRIPTEN)
    set(PORTS -sUSE_FREETYPE=1 -sUSE_ZLIB=1)
    add_library(eventure_deps INTERFACE)
    target_compile_options(eventure_deps INTERFACE ${PORTS})
    target_link_options(eventure_deps INTERFACE ${PORTS})
else()
    find_package(Freetype REQUIRED)
    find_package(ZLIB REQUIRED)
    add_library(eventure_deps INTERFACE)
    target_link_libraries(eventure_deps INTERFACE Freetype::Freetype ZLIB::ZLIB)
    if(NOT WIN32)
        target_link_libraries(eventure_deps INTERFACE m)
    endif()
endif()

# ---- the reader core (on the SDL shim, the same pages on every platform) ---------
# An object library: every mw_* function stays in the WebAssembly builds.
add_library(eventure_core OBJECT core/reader.c core/shim/sdl_shim.c ${NEKOREADER_SOURCES}
                                 "${CMAKE_BINARY_DIR}/resources.c")
target_include_directories(eventure_core PUBLIC core PRIVATE core/shim ${MR})
if(WIN32)
    # comic.c includes <dlfcn.h> for the console's libwebp; Windows gets a stub (SDL2_image decodes WebP)
    target_include_directories(eventure_core PRIVATE core/shim/win32)
endif()
target_link_libraries(eventure_core PUBLIC eventure_deps)
if(MSVC)
    target_compile_definitions(eventure_core PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(eventure_core PRIVATE -Wall -Wno-unused-parameter)
endif()

# ---- the web reader page (WebAssembly) ------------------------------------------
if(EMSCRIPTEN)
    set(SITE "${CMAKE_BINARY_DIR}/site")
    add_executable(miaweb core/picture_web.c)
    target_link_libraries(miaweb PRIVATE eventure_core)
    set_target_properties(miaweb PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${SITE}")
    target_link_options(miaweb PRIVATE -sMODULARIZE=1 -sEXPORT_NAME=MiaWeb -sALLOW_MEMORY_GROWTH=1
        -sENVIRONMENT=web -sEXPORTED_FUNCTIONS=_malloc,_free
        -sEXPORTED_RUNTIME_METHODS=FS,ccall,cwrap,UTF8ToString,HEAPU8,HEAP32,HEAPU32)
    file(GLOB EXAMPLES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/examples/*.cyoa")
    file(GLOB OFL CONFIGURE_DEPENDS "${NEKOREADER_DIR}/fonts/*OFL.txt")
    add_custom_command(TARGET miaweb POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/web/index.html ${CMAKE_SOURCE_DIR}/web/app.js
                ${CMAKE_SOURCE_DIR}/web/pictures.js ${CMAKE_SOURCE_DIR}/web/style.css ${OFL} "${SITE}/")
    # the example books: copied again whenever one changes (not only when miaweb is linked)
    add_custom_command(OUTPUT "${SITE}/books/index.json"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${SITE}/books"
        COMMAND ${CMAKE_COMMAND} -E copy ${EXAMPLES} "${SITE}/books/"
        COMMAND ${CMAKE_COMMAND} "-DDIR=${SITE}/books" -P "${CMAKE_SOURCE_DIR}/cmake/book_index.cmake"
        DEPENDS ${EXAMPLES} "${CMAKE_SOURCE_DIR}/cmake/book_index.cmake" VERBATIM)
    add_custom_target(site_books ALL DEPENDS "${SITE}/books/index.json")
endif()

# ---- eVenture Studio (SDL2 + OpenGL + Dear ImGui through cimgui) ---------------
set(CIMGUI "${CMAKE_SOURCE_DIR}/third_party/cimgui")
if(EVENTURE_STUDIO AND NOT EXISTS "${CIMGUI}/imgui/imgui.cpp")
    message(WARNING "cimgui not found: git submodule update --init --recursive third_party/cimgui (Studio skipped)")
    set(EVENTURE_STUDIO OFF)
endif()
if(EVENTURE_STUDIO)
    add_library(cimgui STATIC ${CIMGUI}/cimgui.cpp ${CIMGUI}/cimgui_impl.cpp ${CIMGUI}/imgui/imgui.cpp
        ${CIMGUI}/imgui/imgui_draw.cpp ${CIMGUI}/imgui/imgui_widgets.cpp ${CIMGUI}/imgui/imgui_tables.cpp
        ${CIMGUI}/imgui/imgui_demo.cpp ${CIMGUI}/imgui/backends/imgui_impl_sdl2.cpp
        ${CIMGUI}/imgui/backends/imgui_impl_opengl3.cpp)
    target_include_directories(cimgui PUBLIC ${CIMGUI} ${CIMGUI}/imgui ${CIMGUI}/imgui/backends)
    target_compile_definitions(cimgui PUBLIC "IMGUI_IMPL_API=extern \"C\"" CIMGUI_USE_SDL2 CIMGUI_USE_OPENGL3
                                             "IMGUI_USER_CONFIG=\"../cimconfig.h\"" IMGUI_DISABLE_OBSOLETE_FUNCTIONS=1)
    if(EMSCRIPTEN)
        target_compile_options(cimgui PUBLIC -sUSE_SDL=2)
        target_link_options(cimgui PUBLIC -sUSE_SDL=2 -sMAX_WEBGL_VERSION=2 -sMIN_WEBGL_VERSION=2)
        target_compile_definitions(cimgui PUBLIC IMGUI_IMPL_OPENGL_ES3)
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2 SDL2_image)
        find_package(OpenGL REQUIRED)
        target_link_libraries(cimgui PUBLIC PkgConfig::SDL2 OpenGL::GL ${CMAKE_DL_LIBS})
    endif()

    file(GLOB STUDIO_SOURCES CONFIGURE_DEPENDS studio/*.c)
    list(APPEND STUDIO_SOURCES ${MR}/sound.c) # NekoReader's synthesizer: the console's sounds
    if(EMSCRIPTEN)
        list(APPEND STUDIO_SOURCES core/picture_web.c)
    else()
        list(APPEND STUDIO_SOURCES core/picture_sdl.c)
    endif()
    if(WIN32)
        list(APPEND STUDIO_SOURCES studio/studio.rc) # the manifest: UTF-8 paths
    endif()
    add_executable(eventure-studio WIN32 ${STUDIO_SOURCES})
    target_include_directories(eventure-studio PRIVATE studio ${MR})
    target_link_libraries(eventure-studio PRIVATE eventure_core cimgui)
    if(MSVC)
        target_compile_definitions(eventure-studio PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(eventure-studio PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation)
    endif()
    if(WIN32)
        target_link_libraries(eventure-studio PRIVATE comdlg32 ole32 shell32)
    endif()
    if(EMSCRIPTEN)
        set_target_properties(eventure-studio PROPERTIES OUTPUT_NAME studio SUFFIX ".js"
                              RUNTIME_OUTPUT_DIRECTORY "${SITE}/studio")
        target_link_options(eventure-studio PRIVATE -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=web
            -sEXPORTED_FUNCTIONS=_main,_malloc,_free,_plat_web_picked,_studio_open_path,_studio_picture_path,_studio_type_text,_studio_clipboard_text,_studio_selected_text
            -sEXPORTED_RUNTIME_METHODS=FS,ccall,HEAPU8,HEAP32)
        add_custom_command(TARGET eventure-studio POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/web/studio/index.html
                    ${CMAKE_SOURCE_DIR}/web/studio/studio-page.js "${SITE}/studio/")
    endif()
endif()

# ---- native comparison tests ----------------------------------------------------
if(EVENTURE_TESTS AND NOT EMSCRIPTEN)
    # the core on the shim (what every build uses), with no picture decoder
    add_executable(play_shim tests/play.c core/picture_none.c)
    target_link_libraries(play_shim PRIVATE eventure_core)
    # the reference: the same core on the real SDL2 / SDL_ttf / SDL_image (as the console and the Python creator)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDLREAL REQUIRED IMPORTED_TARGET sdl2 SDL2_ttf SDL2_image)
    add_executable(play_real tests/play.c core/reader.c ${NEKOREADER_SOURCES} "${CMAKE_BINARY_DIR}/resources.c")
    target_include_directories(play_real PRIVATE core ${MR})
    target_link_libraries(play_real PRIVATE PkgConfig::SDLREAL ZLIB::ZLIB m)
    add_executable(glyph_real tests/glyph_cmp.c)
    target_link_libraries(glyph_real PRIVATE PkgConfig::SDLREAL)
    add_executable(trace_cli tests/trace_cli.c studio/tracer.c ${MR}/vecart.c)
    target_include_directories(trace_cli PRIVATE studio ${MR})
    target_link_libraries(trace_cli PRIVATE PkgConfig::SDLREAL m)
    add_executable(jdoc_roundtrip tests/jdoc_roundtrip.c studio/jdoc.c)
    target_include_directories(jdoc_roundtrip PRIVATE studio)
    target_link_libraries(jdoc_roundtrip PRIVATE m)
    add_executable(glyph_shim tests/glyph_cmp.c core/shim/sdl_shim.c core/picture_none.c)
    target_include_directories(glyph_shim PRIVATE core core/shim)
    target_link_libraries(glyph_shim PRIVATE eventure_deps)
endif()
