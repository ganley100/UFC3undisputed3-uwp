# UFC3MONS for Xbox One (Dev Mode, UWP), built with clang-cl for the Jaguar CPU.
#
# Builds three separate games from one shell (shell/main.cpp):
#   ufc3.exe        UFC Undisputed 3          D:\DevelopmentFiles\UFC3
#   ufc3reborn.exe  UFC Undisputed 3 Reborn   D:\DevelopmentFiles\UFC3Reborn
#   ufcforever.exe  UFC Undisputed Forever    D:\DevelopmentFiles\UFCForever
#
# Configure from a VS developer prompt set up for UWP (vcvarsall x64 uwp), so
# LIB points at MSVC's app-container CRT in lib\x64\store:
#   cmake -S xbox -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl
#
# UFC_CORE_LIB: a static library with the game core (see shell/ufc_core.h).
# Without it the games find and check their files but cannot play yet.

cmake_minimum_required(VERSION 3.25)

# The compiler check would link against desktop libraries, which the app CRT
# cannot (it wants RoInitialize from WindowsApp.lib). Compiling is enough.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

project(ufc3mons_xbox LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
# WindowsApp.lib is the umbrella for every API an app may call.
set(CMAKE_CXX_STANDARD_LIBRARIES "WindowsApp.lib")

set(UFC_CORE_LIB "" CACHE FILEPATH "Static library with the game core (optional)")

include(cmake/jaguar.cmake)

function(ufc_add_game target edition title folder)
  add_executable(${target} WIN32
    shell/main.cpp shell/font5x7.h shell/ufc_core.h shell/xbox_one_s.h)
  if(UFC_CORE_LIB)
    target_link_libraries(${target} PRIVATE "${UFC_CORE_LIB}")
  else()
    target_sources(${target} PRIVATE shell/core_stub.cpp)
  endif()
  target_compile_definitions(${target} PRIVATE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    WINAPI_FAMILY=WINAPI_FAMILY_APP
    UFC_EDITION=${edition}
    "UFC_TITLE=\"${title}\""
    "UFC_DATA_FOLDER=\"${folder}\"")
  target_compile_options(${target} PRIVATE /EHsc /W3 ${UFC_JAGUAR_FLAGS})
  target_link_options(${target} PRIVATE /APPCONTAINER)
  # kernel32.lib for GetModuleHandleW, which the app headers leave out.
  target_link_libraries(${target} PRIVATE d3d12.lib dxgi.lib xinputuap.lib kernel32.lib)
endfunction()

ufc_add_game(ufc3       0 "UFC UNDISPUTED 3"        "UFC3")
ufc_add_game(ufc3reborn 1 "UFC UNDISPUTED 3 REBORN" "UFC3Reborn")
ufc_add_game(ufcforever 2 "UFC UNDISPUTED FOREVER"  "UFCForever")
