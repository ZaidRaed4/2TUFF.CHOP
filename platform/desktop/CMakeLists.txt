find_package(SDL2 REQUIRED)

add_executable(tuffchop_desktop
  src/main.cpp
)

target_link_libraries(tuffchop_desktop PRIVATE tuff_core SDL2::SDL2)
target_compile_options(tuffchop_desktop PRIVATE -Wall -Wextra)
