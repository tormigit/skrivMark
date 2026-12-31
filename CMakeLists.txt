cmake_minimum_required(VERSION 3.24)
project(skrivMark VERSION 0.1.0 LANGUAGES C CXX RC)

# The app name is defined here and nowhere else.
set(APP_NAME "skrivMark")
string(TOLOWER "${APP_NAME}" APP_EXE)

# Support links, shown in the menu and in About. An empty one is hidden.
if(NOT DEFINED COFFEE_URL)
  set(COFFEE_URL "https://buymeacoffee.com/seljesoft")
endif()

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Build with MSVC for x64.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00)
add_compile_options(/utf-8 /permissive- /Gy /Gw $<$<COMPILE_LANGUAGE:CXX>:/EHsc> $<$<COMPILE_LANGUAGE:C,CXX>:/guard:cf>)

# --- Pinned dependencies -----------------------------------------------------
include(FetchContent)
FetchContent_Declare(scintilla
  URL https://www.scintilla.org/scintilla570.zip
  URL_HASH SHA256=3c295e5d84694b35e5cb7094b78fad617fcc0287390935e381ec2b66d09bb32e
  SOURCE_SUBDIR none)
FetchContent_Declare(lexilla
  URL https://www.scintilla.org/lexilla560.zip
  URL_HASH SHA256=141f6b226e537205ae42ebbc847d912884aff7b6dc3a0b2b63a1225348ac2fb9
  SOURCE_SUBDIR none)
FetchContent_Declare(md4c
  URL https://github.com/mity/md4c/archive/refs/tags/v0.6.0.tar.gz
  URL_HASH SHA256=4d151298125a81da3b2efa2e0eed8bdb7a9318569804e4fa4d7a2375ab83ef70
  SOURCE_SUBDIR none)
FetchContent_Declare(webview2
  URL https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.4443.33/microsoft.web.webview2.1.0.4443.33.nupkg
  URL_HASH SHA256=a570cb0767db31c525040c4f889aa32cedbd71ff92d5fc2e0e98b85f9530d44b
  DOWNLOAD_NAME webview2.zip
  SOURCE_SUBDIR none)
FetchContent_MakeAvailable(scintilla lexilla md4c webview2)

file(GLOB SCINTILLA_SRC "${scintilla_SOURCE_DIR}/src/*.cxx" "${scintilla_SOURCE_DIR}/win32/*.cxx")
list(FILTER SCINTILLA_SRC EXCLUDE REGEX "ScintillaDLL\\.cxx$")
# Direct2D uses the graphics card by default, and starting its driver takes about
# 160 ms. Software drawing starts at once and is fast enough for text. Scintilla has
# no setting for this, so one constant is changed in a copy of the file.
file(READ "${scintilla_SOURCE_DIR}/win32/ScintillaWin.cxx" WIN_SRC)
set(WIN_OLD "D2D1_RENDER_TARGET_TYPE_DEFAULT,\n\t\t\t{ DXGI_FORMAT_B8G8R8A8_UNORM")
string(FIND "${WIN_SRC}" "${WIN_OLD}" WIN_FOUND)
if(WIN_FOUND EQUAL -1)
  message(FATAL_ERROR "ScintillaWin.cxx has changed: update the software drawing patch.")
endif()
string(REPLACE "${WIN_OLD}" "D2D1_RENDER_TARGET_TYPE_SOFTWARE,\n\t\t\t{ DXGI_FORMAT_B8G8R8A8_UNORM" WIN_SRC "${WIN_SRC}")
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/ScintillaWin.cxx" CONTENT "${WIN_SRC}" @ONLY)
list(FILTER SCINTILLA_SRC EXCLUDE REGEX "ScintillaWin\\.cxx$")
list(APPEND SCINTILLA_SRC "${CMAKE_BINARY_DIR}/generated/ScintillaWin.cxx")
# The Markdown lexer searches the rest of the line at every sign before it makes a cheap
# test. A long row of ` * or _ could stop the app for minutes, so the test comes first.
file(READ "${lexilla_SOURCE_DIR}/lexers/LexMarkdown.cxx" LEX_SRC)
set(LEX_OLD "bool IsCompleteStyleRegion(StyleContext &sc, const char *token) {\n")
string(FIND "${LEX_SRC}" "${LEX_OLD}" LEX_FOUND)
if(LEX_FOUND EQUAL -1)
  message(FATAL_ERROR "LexMarkdown.cxx has changed: update the long line patch.")
endif()
string(REPLACE "${LEX_OLD}" "${LEX_OLD}    if (!AtTermStart(sc)) return false;\n" LEX_SRC "${LEX_SRC}")
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/LexMarkdown.cxx" CONTENT "${LEX_SRC}" @ONLY)
# Only the Markdown lexer is compiled, which keeps the .exe small.
file(GLOB LEXLIB_SRC "${lexilla_SOURCE_DIR}/lexlib/*.cxx")
add_library(editor STATIC ${SCINTILLA_SRC} ${LEXLIB_SRC} "${CMAKE_BINARY_DIR}/generated/LexMarkdown.cxx")
target_include_directories(editor
  PUBLIC "${scintilla_SOURCE_DIR}/include" "${lexilla_SOURCE_DIR}/include" "${lexilla_SOURCE_DIR}/lexlib"
  PRIVATE "${scintilla_SOURCE_DIR}/src" "${scintilla_SOURCE_DIR}/win32")
target_link_libraries(editor PUBLIC imm32 ole32 oleaut32 user32 gdi32 advapi32 msimg32)

add_library(md4c STATIC "${md4c_SOURCE_DIR}/src/md4c.c" "${md4c_SOURCE_DIR}/src/entity.c")
target_include_directories(md4c PUBLIC "${md4c_SOURCE_DIR}/src")

# --- App ---------------------------------------------------------------------
configure_file(src/version.h.in "${CMAKE_BINARY_DIR}/generated/version.h" @ONLY)

add_library(core STATIC src/core/markdown.cpp src/core/textfile.cpp src/core/settings.cpp)
target_include_directories(core PUBLIC src/core)
target_link_libraries(core PRIVATE md4c)
target_compile_options(core PRIVATE /W4)

add_executable(app WIN32 src/app/main.cpp src/app/window.cpp src/app/editor.cpp src/app/document.cpp
  src/app/preview.cpp src/app/platform.cpp src/app/registration.cpp res/app.rc res/app.manifest)
set_target_properties(app PROPERTIES OUTPUT_NAME "${APP_EXE}")
target_include_directories(app PRIVATE src/app res "${CMAKE_BINARY_DIR}/generated"
  "${webview2_SOURCE_DIR}/build/native/include")
target_compile_options(app PRIVATE /W4)
target_link_libraries(app PRIVATE core editor "${webview2_SOURCE_DIR}/build/native/x64/WebView2LoaderStatic.lib"
  comctl32 comdlg32 shell32 shlwapi dwmapi uxtheme bcrypt version)
target_link_options(app PRIVATE /OPT:REF /OPT:ICF /INCREMENTAL:NO /DYNAMICBASE /NXCOMPAT /GUARD:CF /CETCOMPAT
  /DEPENDENTLOADFLAG:0x800)  # Windows DLLs only from System32, never from the folder of the .exe

# --- Tests -------------------------------------------------------------------
enable_testing()
add_executable(core_tests tests/tests.cpp src/app/registration.cpp)
target_include_directories(core_tests PRIVATE src/app "${CMAKE_BINARY_DIR}/generated")
target_link_libraries(core_tests PRIVATE core advapi32 shell32 ole32)
target_compile_options(core_tests PRIVATE /W4)
add_test(NAME core COMMAND core_tests)

# Built only when asked for: a stand-in DLL for tests/ui/hostile.py, and the fuzzer.
add_library(plant SHARED EXCLUDE_FROM_ALL tests/plant.cpp)
add_executable(fuzz EXCLUDE_FROM_ALL tests/fuzz.cpp src/core/markdown.cpp src/core/textfile.cpp src/core/settings.cpp
  "${md4c_SOURCE_DIR}/src/md4c.c" "${md4c_SOURCE_DIR}/src/entity.c")
target_include_directories(fuzz PRIVATE src/core "${md4c_SOURCE_DIR}/src")
target_compile_options(fuzz PRIVATE /fsanitize=address /fsanitize=fuzzer /Zi)
