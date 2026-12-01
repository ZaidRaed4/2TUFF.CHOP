find_package(SDL2 REQUIRED)

add_executable(tuffchop_desktop
  src/main.cpp
  src/sdl_renderer.cpp
)

target_link_libraries(tuffchop_desktop PRIVATE tuff_ui tuff_core SDL2::SDL2)
target_compile_definitions(tuffchop_desktop PRIVATE TUFF_FONT_DIR="${PROJECT_SOURCE_DIR}/assets/fonts/")
target_compile_options(tuffchop_desktop PRIVATE -Wall -Wextra)
