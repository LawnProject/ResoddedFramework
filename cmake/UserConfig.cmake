# Configure aspects of ResoddedFramework from here

set(SEXY_USE_DIRECTX ON CACHE BOOL "Enable the DirectX Renderer" FORCE)
set(SEXY_USE_OPENGL ON CACHE BOOL "Enable the OpenGL Renderer" FORCE)
set(SEXY_USE_IMGUI ON CACHE BOOL "Enable ImGui" FORCE)
set(SEXY_USE_CONTROLLER ON CACHE BOOL "Enable the use of a controller" FORCE)
set(SEXY_CRASH_HANDLER ON CACHE BOOL "Enable the use of the crash handler" FORCE)
set(LAWN_SHOW_TERMINAL_DEBUG ON CACHE BOOL "Show terminal output in debug mode when double-clicking to start the game" FORCE)
set(LAWN_SHOW_TERMINAL_RELEASE OFF CACHE BOOL "Show terminal output in release mode when double-clicking to start the game" FORCE)
set(LAWN_GAME_NAME "Plants vs. Zombies" CACHE STRING "Name of the executable and process")