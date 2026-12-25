# The native Paper Mario 64 Pit example, built with the game (CMakeLists.txt's code mods) through the mod SDK's
# papercut_add_mod: <build>/mods/native-pm64-pit.<ext>. On its own, with the SDK's script:
#   tools/mod_sdk/build.ps1 examples/mods/native-pm64-pit   (build.sh on macOS and Linux)
if(NOT COMMAND papercut_add_mod)
    cmake_minimum_required(VERSION 3.20)
    project(native_pm64_pit C)
    if(NOT PAPERCUT_SDK)
        set(PAPERCUT_SDK ${CMAKE_CURRENT_LIST_DIR}/../../../tools/mod_sdk)
    endif()
    include(${PAPERCUT_SDK}/cmake/PaperCutMod.cmake)
endif()
papercut_add_mod(native-pm64-pit SOURCES ${CMAKE_CURRENT_LIST_DIR}/src/pit.c MOD_DIR ${CMAKE_CURRENT_LIST_DIR})
