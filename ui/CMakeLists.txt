add_library(tuff_ui STATIC
  src/canvas.cpp
  src/art.cpp
  src/pads_screen.cpp
  src/chop_screen.cpp
  src/edit_screen.cpp
  src/seq_screen.cpp
  src/song_screen.cpp
  src/mix_screen.cpp
  src/bounce_panel.cpp
  src/picture.cpp
  src/cover_panel.cpp
  src/tabs.cpp
  src/app.cpp
)

target_include_directories(tuff_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tuff_ui PUBLIC tuff_core PRIVATE stb)
target_compile_options(tuff_ui PRIVATE -Wall -Wextra)
