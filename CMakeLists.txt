cmake_minimum_required(VERSION 3.24)
project(Test_1)

set(CMAKE_CXX_STANDARD 17)

include(FetchContent)

# SDL2
FetchContent_Declare(
        SDL2
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG SDL2
)
set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SDL2)

# ImGui
FetchContent_Declare(
        imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.92.8
)
FetchContent_MakeAvailable(imgui)

# Build ImGui as a static library (core + SDL2 & OpenGL3 backends)
add_library(imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui PUBLIC
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends
        ${sdl2_SOURCE_DIR}/include
        ${sdl2_BINARY_DIR}/include-config-release
)
target_link_libraries(imgui PUBLIC SDL2::SDL2)

# Your executable
add_executable(Test_1 main.cpp)
target_include_directories(Test_1 PRIVATE
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends
        ${sdl2_SOURCE_DIR}/include
        ${sdl2_BINARY_DIR}/include-config-release
)

add_custom_command(TARGET Test_1 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/Assets
        $<TARGET_FILE_DIR:Test_1>/Assets
)
target_link_libraries(Test_1 PRIVATE imgui SDL2::SDL2 GL)