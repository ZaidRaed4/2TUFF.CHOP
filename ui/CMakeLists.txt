add_library(tuff_ui STATIC
  src/canvas.cpp
  src/art.cpp
  src/pads_screen.cpp
)

target_include_directories(tuff_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tuff_ui PUBLIC tuff_core PRIVATE stb)
target_compile_options(tuff_ui PRIVATE -Wall -Wextra)
