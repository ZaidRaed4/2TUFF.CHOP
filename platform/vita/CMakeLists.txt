include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "2Tuff.chop")
set(VITA_TITLEID  "TUFF00001")
set(VITA_VERSION  "00.52")

set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d PARENTAL_LEVEL=1 -d ATTRIBUTE2=12")

add_executable(tuffchop
  src/main.cpp
  src/vita_renderer.cpp
  src/vita_audio.cpp
)

target_link_libraries(tuffchop PRIVATE
  tuff_ui
  tuff_core
  vita2d
  SceDisplay_stub
  SceGxm_stub
  SceSysmodule_stub
  SceCtrl_stub
  SceTouch_stub
  SceAudio_stub
  ScePower_stub
  ScePgf_stub
  ScePvf_stub
  SceCommonDialog_stub
  SceAppUtil_stub
  SceAppMgr_stub
  freetype
  png
  jpeg
  z
  m
  c
)

target_compile_options(tuffchop PRIVATE -Wall -Wextra)

vita_create_self(eboot.bin tuffchop UNSAFE)

set(TUFF_FONTS ${PROJECT_SOURCE_DIR}/assets/fonts)
set(TUFF_ART ${PROJECT_SOURCE_DIR}/assets/art)

vita_create_vpk(tuffchop.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  FILE
    ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/icon0.png sce_sys/icon0.png
    ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/bg0.png sce_sys/livearea/contents/bg0.png
    ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
    ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
    ${TUFF_FONTS}/SpaceGrotesk-Bold.ttf assets/fonts/SpaceGrotesk-Bold.ttf
    ${TUFF_FONTS}/SpaceMono-Regular.ttf assets/fonts/SpaceMono-Regular.ttf
    ${TUFF_FONTS}/SpaceMono-Bold.ttf assets/fonts/SpaceMono-Bold.ttf
    ${TUFF_FONTS}/OFL-SpaceGrotesk.txt assets/fonts/OFL-SpaceGrotesk.txt
    ${TUFF_FONTS}/OFL-SpaceMono.txt assets/fonts/OFL-SpaceMono.txt
    ${TUFF_ART}/cover_96.png assets/art/cover_96.png
    ${TUFF_ART}/cover_216.png assets/art/cover_216.png
)
