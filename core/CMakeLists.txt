add_library(tuff_core STATIC
  src/version.cpp
  src/sample.cpp
  src/engine.cpp
  src/kit.cpp
  src/library.cpp
  src/project.cpp
  src/sequencer.cpp
  src/slicer.cpp
  src/bounce.cpp
)

target_include_directories(tuff_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tuff_core PUBLIC dr_libs)
target_compile_definitions(tuff_core PRIVATE TUFF_VERSION_STRING="${PROJECT_VERSION}")
target_compile_options(tuff_core PRIVATE -Wall -Wextra)
