add_library(dr_libs INTERFACE)
target_include_directories(dr_libs SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/dr_libs)

add_library(stb INTERFACE)
target_include_directories(stb SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/stb)
