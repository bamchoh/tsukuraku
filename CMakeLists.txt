cmake_minimum_required(VERSION 3.24)
project(hml_runtime C CXX)
if(WIN32)
  enable_language(RC)
endif()

# The version the programs say they are ("hml_runtime --version", System > About). A release
# build is given it by the release workflow (the tag without its "v"); everything else is "dev".
set(HML_VERSION "dev" CACHE STRING "version of this build")
add_compile_definitions(HML_VERSION="${HML_VERSION}")

# The version information of a Windows program (product name, version, description): what
# Explorer shows under Properties > Details, and what a code signing service checks. The three
# numbers come from HML_VERSION ("0.1.0", "0.2.0-rc.1"); a build that is not a release is 0.0.0.
function(hml_version_resource target description)
  if(NOT WIN32)
    return()
  endif()
  set(HML_VER_MAJOR 0)
  set(HML_VER_MINOR 0)
  set(HML_VER_PATCH 0)
  if(HML_VERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)")
    set(HML_VER_MAJOR ${CMAKE_MATCH_1})
    set(HML_VER_MINOR ${CMAKE_MATCH_2})
    set(HML_VER_PATCH ${CMAKE_MATCH_3})
  endif()
  set(HML_RC_TARGET ${target})
  set(HML_RC_DESCRIPTION "${description}")
  configure_file(${CMAKE_SOURCE_DIR}/cmake/version.rc.in ${CMAKE_BINARY_DIR}/${target}_version.rc @ONLY)
  target_sources(${target} PRIVATE ${CMAKE_BINARY_DIR}/${target}_version.rc)
endfunction()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------- options
#   HML_BACKEND
#     sdl   : SDL2 window - Windows / Linux desktop / macOS (default)
#     fbdev : Linux framebuffer (/dev/fb0) + evdev input - Raspberry Pi console, no X11 needed
#     drm   : Linux DRM/KMS (/dev/dri/card0) + evdev input - Raspberry Pi, needs libdrm-dev
set(HML_BACKEND "sdl" CACHE STRING "Display backend: sdl | fbdev | drm")
set_property(CACHE HML_BACKEND PROPERTY STRINGS sdl fbdev drm)
string(TOLOWER "${HML_BACKEND}" HML_BACKEND)
if(NOT HML_BACKEND MATCHES "^(sdl|fbdev|drm)$")
  message(FATAL_ERROR "HML_BACKEND must be sdl, fbdev or drm (got '${HML_BACKEND}')")
endif()
if(NOT WIN32 AND HML_BACKEND MATCHES "^(fbdev|drm)$" AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "HML_BACKEND=${HML_BACKEND} is only available on Linux")
endif()

# On Windows SDL2 is built from source (static). On other systems the distro package is
# used (apt install libsdl2-dev); set HML_FETCH_SDL=ON to build it from source anyway.
if(WIN32)
  set(_hml_fetch_sdl_default ON)
else()
  set(_hml_fetch_sdl_default OFF)
endif()
option(HML_FETCH_SDL "Build SDL2 from source with FetchContent" ${_hml_fetch_sdl_default})
option(HML_OPCUA "Build the OPC UA server driver (open62541, MPL-2.0; needs Python 3 at build time)" ON)
if(WIN32)
  set(_hml_designer_default ON)
else()
  set(_hml_designer_default OFF)
endif()
option(HML_DESIGNER "Build the GUI project designer (hml_designer: webview + HTML/JS; Linux needs libwebkit2gtk-4.1-dev)" ${_hml_designer_default})
option(HML_TESTS "Build the unit tests (hml_tests, doctest; run with ctest)" ON)
option(HML_FUZZ "Build the libFuzzer targets of tests/fuzz (clang; see tests/fuzz/README.md)" OFF)

if(MSVC)
  add_compile_options(/utf-8)
endif()

include(FetchContent)
set(_hml_fetch_targets "")
# Every download below names the SHA-256 of the file (URL_HASH): a release that was replaced upstream, or a
# download that was tampered with on the way, stops the build instead of being compiled in. A new version of a
# library: change the URL, download the file once, compare it with what the project publishes (a checksum on the
# release page where there is one) and put its hash here:  cmake -E sha256sum <file>
# (the files GitHub makes for a tag - archive/refs/tags/... - have no published checksum: should GitHub make one
# anew with other bytes, the build stops here although nothing is wrong - compare the contents and renew the hash)

# ---------------------------------------------------------------- SDL2 (static, from source)
if(HML_BACKEND STREQUAL "sdl" AND HML_FETCH_SDL)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON  CACHE BOOL "" FORCE)
  set(SDL_TEST   OFF CACHE BOOL "" FORCE)
  set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
  FetchContent_Declare(sdl2
    URL https://github.com/libsdl-org/SDL/releases/download/release-2.32.8/SDL2-2.32.8.tar.gz
    URL_HASH SHA256=0ca83e9c9b31e18288c7ec811108e58bac1f1bb5ec6577ad386830eac51c787e
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  list(APPEND _hml_fetch_targets sdl2)
endif()

# ---------------------------------------------------------------- nlohmann/json (header only)
FetchContent_Declare(nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.11.3/include.zip
  URL_HASH SHA256=a22461d13119ac5c78f205d3df1db13403e58ce1bb1794edc9313677313f4a9d
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# ---------------------------------------------------------------- LVGL
set(LV_BUILD_CONF_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h CACHE PATH "" FORCE)
# LVGL 9.6 option names: do not compile examples / demos (big build-time saving on a Pi); ThorVG is built in (vector shapes, #542)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG ON CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL ON CACHE BOOL "" FORCE)
FetchContent_Declare(lvgl
  URL https://github.com/lvgl/lvgl/archive/refs/tags/v9.6.0.tar.gz
  URL_HASH SHA256=b20ee3acc1bba13c62d854f9ebd62e4c51e0b443b1e0225892e86442defa84df
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  # Japanese / Chinese line breaking: no "。" or "、" at the start of a line (see the script)
  PATCH_COMMAND ${CMAKE_COMMAND} -DLVGL_SRC=<SOURCE_DIR> -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/lvgl_kinsoku.cmake
  # the labels that wait for a layout: one list for a display, not one display event each (see the script; issue 424)
  COMMAND ${CMAKE_COMMAND} -DLVGL_SRC=<SOURCE_DIR> -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/lvgl_label_refr.cmake
  # a layout update goes only where something is marked, not through every widget (see the script; issue 424)
  COMMAND ${CMAKE_COMMAND} -DLVGL_SRC=<SOURCE_DIR> -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/lvgl_layout_walk.cmake
  # an input device that is deleted is not given out by lv_indev_active() any more (see the script; review 5 SEC2)
  COMMAND ${CMAKE_COMMAND} -DLVGL_SRC=<SOURCE_DIR> -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/lvgl_indev_delete.cmake
  # a word that does not fit in a line is not walked to its end for every line (see the script; review 5 FR9)
  COMMAND ${CMAKE_COMMAND} -DLVGL_SRC=<SOURCE_DIR> -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/lvgl_long_word.cmake
)

# ---------------------------------------------------------------- Lua 5.4 (scripts, MIT)
# The release tarball has no CMake project: the sources are compiled below as hml_lua.
FetchContent_Declare(lua
  URL https://www.lua.org/ftp/lua-5.4.8.tar.gz
  URL_HASH SHA256=4f18ddae154e793e46eeab727c59ef1c0c0c2b744e7b94219710d76f530629ae
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# ---------------------------------------------------------------- SQLite (system log, public domain)
# The amalgamation (one C file) is compiled below as hml_sqlite.
FetchContent_Declare(sqlite
  URL https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip
  URL_HASH SHA256=1d3049dd0f830a025a53105fc79fd2ab9431aea99e137809d064d8ee8356b032
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# ---------------------------------------------------------------- miniz (zip for project files, MIT)
# The amalgamation (one C file) is compiled below as hml_miniz.
FetchContent_Declare(miniz
  URL https://github.com/richgel999/miniz/releases/download/3.0.2/miniz-3.0.2.zip
  URL_HASH SHA256=ada38db0b703a56d3dd6d57bf84a9c5d664921d870d8fea4db153979fb5332c5
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# ---------------------------------------------------------------- mbedTLS (TLS for MQTT, Apache-2.0 / GPL-2.0+)
# The 3.6 LTS release archive has its generated sources: the library is compiled directly
# (SOURCE_SUBDIR points nowhere so that its own CMake project is not added).
FetchContent_Declare(mbedtls
  URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.4/mbedtls-3.6.4.tar.bz2
  URL_HASH SHA256=ec35b18a6c593cf98c3e30db8b98ff93e8940a8c4e690e66b41dfc011d678110
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR hml-no-cmake
)

# ---------------------------------------------------------------- open62541 (OPC UA, MPL-2.0)
# Built from the release source tarball with the reduced namespace zero (no git submodules
# needed). Needs Python 3 on the build host for the nodeset compiler.
if(HML_OPCUA)
  set(UA_NAMESPACE_ZERO "REDUCED" CACHE STRING "" FORCE)
  set(UA_MULTITHREADING 100 CACHE STRING "" FORCE)      # server API may be called from several threads
  set(UA_LOGLEVEL 300 CACHE STRING "" FORCE)
  # encryption (Sign / SignAndEncrypt, Basic256Sha256 ...) with the mbedTLS built below (hml_mbedtls):
  # its FindMbedTLS takes these cache entries as found
  set(UA_ENABLE_ENCRYPTION "MBEDTLS" CACHE STRING "" FORCE)
  set(UA_ENABLE_PUBSUB OFF CACHE BOOL "" FORCE)
  set(UA_ENABLE_PUBSUB_INFORMATIONMODEL OFF CACHE BOOL "" FORCE)
  set(UA_ENABLE_DISCOVERY OFF CACHE BOOL "" FORCE)
  set(UA_ENABLE_HISTORIZING OFF CACHE BOOL "" FORCE)
  set(UA_ENABLE_JSON_ENCODING OFF CACHE BOOL "" FORCE)
  set(UA_ENABLE_SUBSCRIPTIONS_EVENTS OFF CACHE BOOL "" FORCE)
  set(UA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(UA_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
  set(UA_BUILD_UNIT_TESTS OFF CACHE BOOL "" FORCE)
  set(UA_MSVC_FORCE_STATIC_CRT OFF CACHE BOOL "" FORCE) # keep the same CRT (/MD) as the runtime
  set(UA_ENABLE_DEBUG_SANITIZER OFF CACHE BOOL "" FORCE)
  set(UA_ENABLE_HARDENING OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(open62541
    URL https://github.com/open62541/open62541/archive/refs/tags/v1.4.22.tar.gz
    URL_HASH SHA256=47ac337ec0312c2ad5a6879a3f960311ac48618504b7d67dc71ca6a8f4ae168a
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
endif()

FetchContent_MakeAvailable(${_hml_fetch_targets} nlohmann_json lvgl lua sqlite)
# SDL built in on Linux: SDL leaves Wayland out without a word when the headers are missing, and the runtime then stops
# on the device with "wayland not available". Stop here instead (-DHML_SDL_WAYLAND=OFF: an X11-only runtime is wanted).
option(HML_SDL_WAYLAND "SDL built in on Linux: require Wayland" ON)
if(HML_BACKEND STREQUAL "sdl" AND HML_FETCH_SDL AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND HML_SDL_WAYLAND)
  get_directory_property(_hml_sdl_wayland DIRECTORY ${sdl2_SOURCE_DIR} DEFINITION HAVE_WAYLAND)
  if(NOT _hml_sdl_wayland)
    # SDL asks pkg-config for all of them at once: say which one is missing, and where pkg-config looked
    find_package(PkgConfig QUIET)
    set(_hml_missing "")
    if(NOT PKG_CONFIG_FOUND)
      set(_hml_missing "pkg-config itself (the program, on the build machine)")
    else()
      foreach(_m "wayland-client>=1.18" "wayland-egl" "wayland-cursor" "egl" "xkbcommon>=0.5.0")
        string(MAKE_C_IDENTIFIER "${_m}" _id)
        pkg_check_modules(_HMLWL_${_id} QUIET "${_m}")
        if(NOT _HMLWL_${_id}_FOUND)
          list(APPEND _hml_missing "${_m}")
        endif()
      endforeach()
      find_program(_hml_wl_scanner wayland-scanner)
      if(NOT _hml_wl_scanner)
        list(APPEND _hml_missing "wayland-scanner (a program of the build machine: libwayland-bin)")
      endif()
    endif()
    list(JOIN _hml_missing ", " _hml_missing)
    message(FATAL_ERROR "SDL found no Wayland on this machine, and the runtime would not open a window on a Wayland desktop.
"
      "Not found: ${_hml_missing}
"
      "pkg-config looked with PKG_CONFIG_LIBDIR='$ENV{PKG_CONFIG_LIBDIR}' PKG_CONFIG_SYSROOT_DIR='$ENV{PKG_CONFIG_SYSROOT_DIR}' "
      "PKG_CONFIG_PATH='$ENV{PKG_CONFIG_PATH}' (cross-compiling: the .pc files of the device's CPU; a Yocto / Buildroot sysroot has them "
      "in usr/lib/pkgconfig, Debian in usr/lib/<triplet>/pkgconfig; a vendor's EGL often comes without egl.pc).
"
      "Install: libwayland-dev libxkbcommon-dev wayland-protocols libegl1-mesa-dev (and libdecor-0-dev), then build again with --clean "
      "(./build.sh --sdl-builtin --clean; CMake keeps what it found).
"
      "Only X11 wanted: -DHML_SDL_WAYLAND=OFF.")
  endif()
  message(STATUS "SDL built in: Wayland found")
endif()

# Lua core + the sandbox-safe standard libraries (no io / os / package / debug). Compiled as C++
# so that Lua errors are exceptions and unwind the runtime's C++ frames properly.
set(_hml_lua_sources "")
foreach(_f lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstring ltable ltm
           lundump lvm lzio lauxlib lbaselib lcorolib lmathlib ltablib lutf8lib)
  list(APPEND _hml_lua_sources ${lua_SOURCE_DIR}/src/${_f}.c)
endforeach()
# Two of Lua's files are compiled with a line added (written into the build folder; the build stops when the place
# is not where it was - a new Lua version needs a look). Both are about the timeout of a script (src/lua_guard.hpp):
#  - lstrlib.c: the loops of a pattern that backtracks run without one VM instruction, where the count hook never
#    comes: each step of match() calls hml_lua_match_step.
#  - lstate.c: a coroutine that ended with the error of the hook keeps hooks switched off; closing it ran its
#    __close handlers where no timeout could reach them. A thread that is reset gets its hooks back.
# ltablib.c (table.move over 1e15 elements ...) reads and writes its elements through hml_lua_geti / hml_lua_seti
# (src/lua_guard.cpp, part of hml_core).
function(hml_patch_lua file anchor replacement)
  file(READ ${lua_SOURCE_DIR}/src/${file} _text)
  string(FIND "${_text}" "${anchor}" _pos)
  if(_pos EQUAL -1)
    message(FATAL_ERROR "${file}: '${anchor}' is not there (this Lua version needs a look: src/lua_guard.hpp)")
  endif()
  string(REPLACE "${anchor}" "${replacement}" _text "${_text}")
  set(_out ${CMAKE_BINARY_DIR}/hml_lua/${file})
  set(_old "")
  if(EXISTS ${_out})
    file(READ ${_out} _old)
  endif()
  if(NOT _old STREQUAL _text)
    file(WRITE ${_out} "${_text}")
  endif()
endfunction()
hml_patch_lua(lstrlib.c "static const char *match (MatchState *ms, const char *s, const char *p) {"
  "void hml_lua_match_step(lua_State *L, size_t subject_len);
static const char *match (MatchState *ms, const char *s, const char *p) {
  hml_lua_match_step(ms->L, (size_t)(ms->src_end - ms->src_init));")
hml_patch_lua(lstate.c "CallInfo *ci = L->ci = &L->base_ci;  /* unwind CallInfo list */"
  "CallInfo *ci = L->ci = &L->base_ci;  /* unwind CallInfo list */
  L->allowhook = 1;")
list(APPEND _hml_lua_sources ${CMAKE_BINARY_DIR}/hml_lua/lstrlib.c ${CMAKE_BINARY_DIR}/hml_lua/lstate.c)
set_source_files_properties(${lua_SOURCE_DIR}/src/ltablib.c PROPERTIES COMPILE_DEFINITIONS "lua_geti=hml_lua_geti;lua_seti=hml_lua_seti")
set_source_files_properties(${_hml_lua_sources} PROPERTIES LANGUAGE CXX)
add_library(hml_lua STATIC ${_hml_lua_sources})
target_include_directories(hml_lua PUBLIC ${lua_SOURCE_DIR}/src)
if(MSVC)
  target_compile_options(hml_lua PRIVATE /W0)
else()
  target_compile_options(hml_lua PRIVATE -w)
endif()

FetchContent_MakeAvailable(mbedtls)
file(GLOB _hml_mbedtls_sources ${mbedtls_SOURCE_DIR}/library/*.c)
add_library(hml_mbedtls STATIC ${_hml_mbedtls_sources})
target_include_directories(hml_mbedtls PUBLIC $<BUILD_INTERFACE:${mbedtls_SOURCE_DIR}/include> PRIVATE ${mbedtls_SOURCE_DIR}/library)
if(MSVC)
  target_compile_options(hml_mbedtls PRIVATE /W0)
  target_compile_definitions(hml_mbedtls PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(hml_mbedtls PRIVATE -w)
endif()
if(WIN32)
  target_link_libraries(hml_mbedtls PUBLIC bcrypt ws2_32 advapi32)     # entropy (BCryptGenRandom), sockets, file rights (keys)
endif()

FetchContent_MakeAvailable(miniz)
add_library(hml_miniz STATIC ${miniz_SOURCE_DIR}/miniz.c)
target_include_directories(hml_miniz PUBLIC ${miniz_SOURCE_DIR})
if(MSVC)
  target_compile_options(hml_miniz PRIVATE /W0)
  target_compile_definitions(hml_miniz PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(hml_miniz PRIVATE -w)
endif()

add_library(hml_sqlite STATIC ${sqlite_SOURCE_DIR}/sqlite3.c)
target_include_directories(hml_sqlite PUBLIC ${sqlite_SOURCE_DIR})
target_compile_definitions(hml_sqlite PRIVATE
  SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION SQLITE_OMIT_DEPRECATED SQLITE_OMIT_SHARED_CACHE
  SQLITE_DEFAULT_MEMSTATUS=0 SQLITE_DQS=0 SQLITE_MAX_EXPR_DEPTH=0)
if(MSVC)
  target_compile_options(hml_sqlite PRIVATE /W0)
else()
  target_compile_options(hml_sqlite PRIVATE -w)
  find_package(Threads REQUIRED)
  target_link_libraries(hml_sqlite PUBLIC Threads::Threads)
endif()

if(HML_OPCUA)
  # open62541's CMake appends its own warning flags to CMAKE_C_FLAGS *in the cache*; configure it
  # after LVGL and restore the flags afterwards so that nothing else is affected.
  set(_hml_saved_c_flags "${CMAKE_C_FLAGS}")
  set(MBEDTLS_INCLUDE_DIRS "${mbedtls_SOURCE_DIR}/include" CACHE PATH "" FORCE)
  foreach(_l MBEDTLS_LIBRARY MBEDX509_LIBRARY MBEDCRYPTO_LIBRARY)
    set(${_l} hml_mbedtls CACHE STRING "" FORCE)
  endforeach()
  # open62541 turns link-time optimization on for itself. The library clang makes of it is LLVM bitcode, which the
  # system's ld cannot read ("file format not recognized", #733); GCC and MSVC read their own.
  if(CMAKE_C_COMPILER_ID MATCHES "Clang" AND NOT DEFINED CMAKE_INTERPROCEDURAL_OPTIMIZATION)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)
    FetchContent_MakeAvailable(open62541)
    unset(CMAKE_INTERPROCEDURAL_OPTIMIZATION)
  else()
    FetchContent_MakeAvailable(open62541)
  endif()
  # open62541 links hml_mbedtls; its install and build-tree exports must hold it too (nothing is
  # installed from here, but CMake checks)
  install(TARGETS hml_mbedtls EXPORT open62541Targets ARCHIVE DESTINATION lib)
  export(TARGETS hml_mbedtls FILE ${CMAKE_BINARY_DIR}/hml_mbedtls_targets.cmake)
  set(CMAKE_C_FLAGS "${_hml_saved_c_flags}" CACHE STRING "Flags used by the C compiler during all build types." FORCE)
  set(CMAKE_C_FLAGS "${_hml_saved_c_flags}")
  if(MSVC)
    target_compile_options(open62541 PRIVATE /W0)
  else()
    target_compile_options(open62541 PRIVATE -w)
  endif()
endif()

add_library(hml_json INTERFACE)
target_include_directories(hml_json INTERFACE ${nlohmann_json_SOURCE_DIR}/include)

# ---------------------------------------------------------------- backend libraries
# The HML_BACKEND_* definition is PUBLIC on lvgl so that lv_conf.h (included by both LVGL
# and the runtime) enables the matching LVGL driver.
set(HML_BACKEND_LIBS "")
if(HML_BACKEND STREQUAL "sdl")
  target_compile_definitions(lvgl PUBLIC HML_BACKEND_SDL=1)
  if(HML_FETCH_SDL)
    set(HML_BACKEND_LIBS SDL2::SDL2-static)
  else()
    find_package(SDL2 REQUIRED)
    if(TARGET SDL2::SDL2)
      set(HML_BACKEND_LIBS SDL2::SDL2)
    else()
      set(HML_BACKEND_LIBS ${SDL2_LIBRARIES})
      target_include_directories(lvgl PUBLIC ${SDL2_INCLUDE_DIRS})
    endif()
  endif()
elseif(HML_BACKEND STREQUAL "fbdev")
  target_compile_definitions(lvgl PUBLIC HML_BACKEND_FBDEV=1)
elseif(HML_BACKEND STREQUAL "drm")
  target_compile_definitions(lvgl PUBLIC HML_BACKEND_DRM=1)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(DRM REQUIRED IMPORTED_TARGET libdrm)
  set(HML_BACKEND_LIBS PkgConfig::DRM)
endif()
target_link_libraries(lvgl PUBLIC ${HML_BACKEND_LIBS})
if(MSVC)
  target_compile_options(lvgl PRIVATE /wd4244 /wd4267 /wd4305 /wd4996 /wd5287)
else()
  target_compile_options(lvgl PRIVATE -Wno-unused-parameter)
endif()

# ---------------------------------------------------------------- runtime (C++17)
# The runtime's code but main.cpp and the platforms is one library, compiled once for the runtime and for the tests
# (each compiled it on its own: twice the time of a build). OBJECT, not STATIC: the drivers and widgets register
# themselves from objects nothing else refers to, and a linker would drop them out of a static library.
file(GLOB HML_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
# The OS layer (src/os/, issue #1005): os/<part>.hpp is the interface, the file's suffix says which OS it is for:
#   *_win.cpp Windows; *_posix.cpp Linux and macOS; *_linux.cpp Linux only; *_none.cpp an OS that has not got the part
#   (it answers "not available": macOS ... for what *_linux.cpp does). A file without one of these is for every OS.
file(GLOB HML_OS_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/os/*.cpp)
if(WIN32)
  list(FILTER HML_OS_SOURCES EXCLUDE REGEX "_(posix|linux|none)\\.cpp$")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  list(FILTER HML_OS_SOURCES EXCLUDE REGEX "_(win|none)\\.cpp$")
else()
  list(FILTER HML_OS_SOURCES EXCLUDE REGEX "_(win|linux)\\.cpp$")
endif()
list(APPEND HML_SOURCES ${HML_OS_SOURCES})
set(HML_CORE_SOURCES ${HML_SOURCES})
list(FILTER HML_CORE_SOURCES EXCLUDE REGEX "/(main|platform_[a-z]+)\\.cpp$")
set(HML_APP_SOURCES ${HML_SOURCES})
list(FILTER HML_APP_SOURCES INCLUDE REGEX "/(main|platform_[a-z]+)\\.cpp$")

add_library(hml_core OBJECT ${HML_CORE_SOURCES})
target_include_directories(hml_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(hml_core PUBLIC lvgl hml_json hml_lua hml_sqlite hml_miniz hml_mbedtls)
if(HML_OPCUA)
  target_link_libraries(hml_core PUBLIC open62541)
  target_compile_definitions(hml_core PUBLIC HML_WITH_OPCUA=1)
endif()
if(WIN32)
  target_link_libraries(hml_core PUBLIC ws2_32 setupapi winmm crypt32 winscard)
endif()
if(MSVC)
  # (the same for the code that uses the library: its headers include <windows.h>)
  target_compile_definitions(hml_core PUBLIC _CRT_SECURE_NO_WARNINGS NOMINMAX)
  target_compile_options(hml_core PRIVATE /W4 /EHsc)
else()
  target_compile_options(hml_core PRIVATE -Wall -Wextra)
  find_package(Threads REQUIRED)
  target_link_libraries(hml_core PUBLIC m Threads::Threads ${CMAKE_DL_LIBS})
endif()

add_executable(hml_runtime ${HML_APP_SOURCES})
hml_version_resource(hml_runtime "Tsukuraku runtime")
if(WIN32)
  target_sources(hml_runtime PRIVATE ${CMAKE_SOURCE_DIR}/cmake/utf8.manifest)   # (UTF-8 command line and file names)
endif()
target_link_libraries(hml_runtime PRIVATE hml_core)
if(MSVC)
  target_compile_options(hml_runtime PRIVATE /W4 /EHsc)
else()
  target_compile_options(hml_runtime PRIVATE -Wall -Wextra)
endif()

install(TARGETS hml_runtime RUNTIME DESTINATION bin)

# ---------------------------------------------------------------- designer (optional)
if(HML_DESIGNER)
  add_subdirectory(tools/designer)
endif()

# ---------------------------------------------------------------- unit tests (optional)
if(HML_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
if(HML_FUZZ)
  add_subdirectory(tests/fuzz)
endif()

message(STATUS "Tsukuraku - backend: ${HML_BACKEND}  OPC UA: ${HML_OPCUA}  designer: ${HML_DESIGNER}  tests: ${HML_TESTS}  (system: ${CMAKE_SYSTEM_NAME}/${CMAKE_SYSTEM_PROCESSOR})")
