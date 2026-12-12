find_package(OpenGL REQUIRED)

set(CMAKE_DISABLE_FIND_PACKAGE_lunasvg TRUE)
set(CMAKE_DISABLE_FIND_PACKAGE_nfd TRUE)
set(USE_SYSTEM_PLUTOVG OFF CACHE BOOL "Use bundled plutovg" FORCE)

if(WIN32)
    include("${CMAKE_CURRENT_LIST_DIR}/sdl-windows.cmake")
    set(CMAKE_DISABLE_FIND_PACKAGE_Freetype TRUE)
endif()

set(ARBOR_BUILD_SDL ON)
set(ARBOR_BUILD_TESTS OFF)

FetchContent_Declare(
    arbor
    GIT_REPOSITORY https://github.com/mezleca/arbor.git
    GIT_TAG dff997bdb47487583a765d5ac730d1f31fd458d2
    GIT_PROGRESS TRUE
)
FetchContent_MakeAvailable(arbor)
