# HML Designer: native host (webview) + HTML/JS renderer. Built as part of the main project
# when HML_DESIGNER=ON (default on Windows). Needs the WebView2 runtime at run time on Windows
# (preinstalled on Windows 10/11) and libwebkit2gtk-4.1-dev at build time on Linux.
include(FetchContent)

set(WEBVIEW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(WEBVIEW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WEBVIEW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WEBVIEW_BUILD_SHARED_LIBRARY OFF CACHE BOOL "" FORCE)
set(WEBVIEW_BUILD_STATIC_LIBRARY OFF CACHE BOOL "" FORCE)
set(WEBVIEW_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
set(WEBVIEW_INSTALL_TARGETS OFF CACHE BOOL "" FORCE)
set(WEBVIEW_ENABLE_CHECKS OFF CACHE BOOL "" FORCE)
set(WEBVIEW_ENABLE_PACKAGING OFF CACHE BOOL "" FORCE)
set(WEBVIEW_USE_COMPAT_MINGW OFF CACHE BOOL "" FORCE)
# The WebView2 headers (Microsoft's NuGet package): webview fetches them itself, without a hash. Declared here
# first - the first declaration of a name is the one FetchContent uses - with the hash of the package.
if(WIN32)
  set(WEBVIEW_MSWEBVIEW2_VERSION "1.0.1150.38" CACHE STRING "MS WebView2 version" FORCE)
  FetchContent_Declare(microsoft_web_webview2
    URL https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/${WEBVIEW_MSWEBVIEW2_VERSION}
    URL_HASH SHA256=921c004bd1764b585496b2eb3eec0a59a9a98e698246f1d9a3f1c08d1d84ebd5
    CONFIGURE_COMMAND ""
  )
endif()
FetchContent_Declare(webview
  URL https://github.com/webview/webview/archive/refs/tags/0.12.0.tar.gz
  URL_HASH SHA256=e2c8d0bed3fcd13e624074448b7d3b1d0b0d03546a15839f17ee0013f2cba1db
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(webview)

# What a deploy over SSH runs on the target for a runtime it sent (host/runtime_swap.sh: shell functions, one per
# line; tests/ssh_runtime_swap.sh runs them on Linux): put into the host as one command line - every line that is not
# a comment, "; " after each.
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/host/runtime_swap.sh _hml_swap)
string(REPLACE "\r" "" _hml_swap "\n${_hml_swap}\n")
string(REGEX REPLACE "\n#[^\n]*" "" _hml_swap "${_hml_swap}")
string(REGEX REPLACE "\n+" "\n" _hml_swap "${_hml_swap}")
string(REGEX REPLACE "^\n" "" _hml_swap "${_hml_swap}")
string(REPLACE "\n" "; " _hml_swap "${_hml_swap}")
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/runtime_swap.inc CONTENT "R\"HMLSH(@_hml_swap@)HMLSH\"\n" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/host/runtime_swap.sh)

# (project_archive.cpp: the project file format, shared with the runtime)
# (deploy_link.cpp: deploying without SSH - the certificates and the TLS connection, shared with the runtime)
# (host/: one file per part of the host - host/host.hpp lists them)
# (the OS layer of those two: src/os/net*.cpp (sockets) and src/os/fs*.cpp (cache folder, rights of a key file),
#  those of this OS - the root CMakeLists.txt picks them)
set(HML_OS_NET_SOURCES ${HML_OS_SOURCES})
list(FILTER HML_OS_NET_SOURCES INCLUDE REGEX "/os/(net|fs)(_[a-z]+)?\\.cpp$")
add_executable(hml_designer WIN32
  host/main.cpp host/bindings.cpp host/project.cpp host/run.cpp host/deploy_ssh.cpp host/deploy_direct.cpp
  host/compare.cpp host/window.cpp host/util.cpp host/save.cpp host/host.hpp
  ${CMAKE_SOURCE_DIR}/src/project_archive.cpp ${CMAKE_SOURCE_DIR}/src/deploy_link.cpp ${HML_OS_NET_SOURCES})
hml_version_resource(hml_designer "Tsukuraku designer")
target_include_directories(hml_designer PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(hml_designer PRIVATE webview::core hml_json hml_miniz hml_mbedtls)
target_compile_definitions(hml_designer PRIVATE
  HML_DESIGNER_VERSION="${HML_VERSION}"
  HML_DESIGNER_RENDERER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/renderer"
  HML_DESIGNER_SKILL_DIR="${CMAKE_SOURCE_DIR}/tools/skill/hml-screens"
  HML_DESIGNER_FONTS_DIR="${CMAKE_SOURCE_DIR}/projects/demo/assets/fonts"
  HML_DESIGNER_EUROPE_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fonts"
  HML_DESIGNER_ICONS_DIR="${CMAKE_SOURCE_DIR}/tools/icons/png"
)
if(MSVC)
  target_compile_definitions(hml_designer PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING)
  target_compile_options(hml_designer PRIVATE /W4 /EHsc /wd4996)
  target_link_libraries(hml_designer PRIVATE comdlg32 shell32 ole32 ws2_32)
else()
  target_compile_options(hml_designer PRIVATE -Wall -Wextra -Wno-unused-parameter)
  find_package(Threads REQUIRED)
  target_link_libraries(hml_designer PRIVATE Threads::Threads)
endif()

# The host's checks that need no window (the command line of a program it starts, the folder a deploy goes
# into, which document is the designer's page): test/host_test.cpp, run by ctest (tests/CMakeLists.txt adds it).
if(HML_TESTS)
  add_executable(hml_designer_host_tests test/host_test.cpp host/util.cpp host/save.cpp host/host.hpp
    ${CMAKE_SOURCE_DIR}/src/project_archive.cpp ${CMAKE_SOURCE_DIR}/src/deploy_link.cpp ${HML_OS_NET_SOURCES})
  target_include_directories(hml_designer_host_tests PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_BINARY_DIR}/generated)
  target_link_libraries(hml_designer_host_tests PRIVATE webview::core hml_json hml_miniz hml_mbedtls)
  if(MSVC)
    target_compile_definitions(hml_designer_host_tests PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING)
    target_compile_options(hml_designer_host_tests PRIVATE /W4 /EHsc /wd4996)
    target_link_libraries(hml_designer_host_tests PRIVATE shell32 ole32 ws2_32)
  else()
    target_compile_options(hml_designer_host_tests PRIVATE -Wall -Wextra -Wno-unused-parameter)
  endif()
endif()

# The page is loaded from <exe dir>/designer (falls back to the source tree while developing).
# Copied on every build, not only when the host is relinked: most designer changes touch the
# HTML / JS only.
add_custom_target(hml_designer_renderer ALL
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/renderer $<TARGET_FILE_DIR:hml_designer>/designer
  # the AI skill (tools/skill): shipped with the designer so that both are the same version
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/tools/skill/hml-screens $<TARGET_FILE_DIR:hml_designer>/skills/hml-screens
  # a Japanese font (Noto Sans JP subset, SIL Open Font License) that the designer can put into a
  # project: the same file the demo uses, with its license
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/projects/demo/assets/fonts $<TARGET_FILE_DIR:hml_designer>/fonts
  # ... and one for the languages of Europe (Noto Sans subset: accented Latin, Greek, Cyrillic), into the same folder
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/fonts $<TARGET_FILE_DIR:hml_designer>/fonts
  # preset icons (tools/icons): white PNGs the designer can put into a project
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/tools/icons/png $<TARGET_FILE_DIR:hml_designer>/icons
  COMMENT "Copying designer renderer files")
add_dependencies(hml_designer_renderer hml_designer)

install(TARGETS hml_designer RUNTIME DESTINATION bin)
install(DIRECTORY renderer/ DESTINATION bin/designer)
install(DIRECTORY ${CMAKE_SOURCE_DIR}/tools/skill/hml-screens/ DESTINATION bin/skills/hml-screens)
install(DIRECTORY ${CMAKE_SOURCE_DIR}/projects/demo/assets/fonts/ DESTINATION bin/fonts)
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/fonts/ DESTINATION bin/fonts)
install(DIRECTORY ${CMAKE_SOURCE_DIR}/tools/icons/png/ DESTINATION bin/icons)
