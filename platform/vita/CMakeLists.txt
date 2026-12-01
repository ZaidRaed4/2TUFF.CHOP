include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "2Tuff.chop")
set(VITA_TITLEID  "TUFF00001")
set(VITA_VERSION  "00.01")

set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d PARENTAL_LEVEL=1 -d ATTRIBUTE2=12")

add_executable(tuffchop
  src/main.cpp
)

target_link_libraries(tuffchop PRIVATE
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

vita_create_vpk(tuffchop.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
)
