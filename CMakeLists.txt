# CMakeLists.txt
cmake_minimum_required(VERSION 3.28 FATAL_ERROR)

#todo for 1.3 - support for other compilers...

project(ResoddedFramework LANGUAGES C CXX)

if(MSVC)
    # hot reload!!!
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug>:EditAndContinue>")

    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>") # a stupid fix

    # Prevent PDB access conflicts when multiple CL.EXE instances compile in parallel.
    add_compile_options(/FS)
    add_compile_options(/MP) # parallel compilation (e.g. cmake --build -- /m:16)
endif()

option(GITHUB_ACTIONS "Building in GitHub Actions" OFF)

if(MSVC AND GITHUB_ACTIONS)
    message(STATUS "GitHub Actions, adding /SAFESEH:NO, screw you BASS")
    add_link_options(/SAFESEH:NO)
endif()

set(CMAKE_C_STANDARD 23)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_AUTORCC ON) 

# woohooo now we can use folder filters
set(CMAKE_USE_FOLDERS ON)

include(cmake/UserConfig.cmake)

add_subdirectory(src/ImageLib)
add_subdirectory(src/PakLib)
add_subdirectory(src/SexyAppFramework)

add_subdirectory(src/Lawn)
