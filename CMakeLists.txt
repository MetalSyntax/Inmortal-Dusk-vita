cmake_minimum_required(VERSION 3.14)

if (NOT DEFINED ENV{VITASDK} AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  message(FATAL_ERROR "Please define VITASDK env var to point to your SDK path or set CMAKE_TOOLCHAIN_FILE.")
endif ()

set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "Toolchain file")

project(immortal_dusk C CXX)

include("${VITASDK}/share/vita.cmake" REQUIRED)

# Vita application configuration
set(VITA_APP_NAME "Immortal Dusk")
set(VITA_TITLEID "IMMDUSK01")
set(VITA_VPKNAME "immortal_dusk")
set(VITA_VERSION "01.00")
set(VITA_MKSFOEX_FLAGS "-d ATTRIBUTE2=12")

# Optional: used for "send" and "dump" targets
set(PSVITAIP "192.168.3.15" CACHE STRING "PSVita IP (for FTP access)")
set(PARSECOREPATH "$ENV{PARSECOREPATH}" CACHE STRING "vita-parse-core main.py")

# Game-specific definitions
set(DATA_PATH "ux0:data/immortaldusk/" CACHE STRING "Path to data (with trailing /)")
set(SO_PATH "${DATA_PATH}libaist-jni.so" CACHE STRING "Path to .so")
add_definitions(-DDATA_PATH="${DATA_PATH}" -DSO_PATH="${SO_PATH}")

option(USE_SCELIBC_IO "Use SceLibcBridge for IO and some other std functions" ON)
if (USE_SCELIBC_IO)
  add_definitions(-DUSE_SCELIBC_IO)
endif()

set(SHADER_FORMAT "GLSL" CACHE STRING "Preferred shader format (one of 'GLSL', 'CG', 'GXP')")
if (${SHADER_FORMAT} STREQUAL "GLSL")
  add_definitions(-DUSE_GLSL_SHADERS)
elseif (${SHADER_FORMAT} STREQUAL "CG")
  add_definitions(-DUSE_CG_SHADERS)
elseif (${SHADER_FORMAT} STREQUAL "GXP")
  add_definitions(-DUSE_GXP_SHADERS)
else()
  message(FATAL_ERROR "SHADER_FORMAT option can only be one of: 'GLSL', 'CG', 'GXP'")
endif()

set(valid_dump_formats GLSL CG)
option(DUMP_COMPILED_SHADERS "When using GLSL or CG shader format, cache compiled shaders on disk" ON)
if (DUMP_COMPILED_SHADERS)
  if (SHADER_FORMAT IN_LIST valid_dump_formats)
    add_definitions(-DDUMP_COMPILED_SHADERS)
  else()
    message(WARNING "DUMP_COMPILED_SHADERS has no effect for the chosen shader format ${SHADER_FORMAT}")
  endif()
endif()

# Unique debug definition for loader's logging to not interfere with anything
if (CMAKE_BUILD_TYPE STREQUAL "Debug")
  add_definitions(-DDEBUG_SOLOADER)
  # Uncomment this for verbose FalsoJNI logging:
  #add_definitions(-DFALSOJNI_DEBUGLEVEL=0)
endif()

# makes sincos, sincosf, etc. visible
add_definitions(-D_GNU_SOURCE -D__POSIX_VISIBLE=999999)

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wl,-q -Wl,--allow-multiple-definition -O3 -g -ffast-math -mfloat-abi=softfp -Wno-deprecated")
set(CMAKE_CXX_FLAGS "${CMAKE_C_FLAGS} -std=gnu++20 -Wno-write-strings -Wno-psabi")

# vendored vitaGL header, before the vitasdk sysroot one
include_directories(BEFORE ${CMAKE_SOURCE_DIR}/lib/vitagl/source)

add_executable(${CMAKE_PROJECT_NAME}
               source/main.c
               source/menu.c
               source/accent_font.c
               source/dynlib.c
               source/java.c
               source/patch.c
               source/audio.cpp
               source/reimpl/bits/_ctype.c
               source/reimpl/egl.c
               source/reimpl/errno.c
               source/reimpl/io.c
               source/reimpl/log.c
               source/reimpl/mem.c
               source/reimpl/pthr.c
               source/reimpl/sys.c
               source/reimpl/time64.c
               source/reimpl/asset_manager.cpp
               source/utils/dialog.c
               source/utils/glutil.c
               source/utils/init.c
               source/utils/logger.c
               source/utils/settings.c
               source/utils/utils.c
               lib/falso_jni/FalsoJNI.c
               lib/falso_jni/FalsoJNI_ImplBridge.c
               lib/falso_jni/FalsoJNI_Logger.c
               lib/sha1/sha1.c
               lib/fios/fios.c
               lib/so_util/so_util.c)

add_subdirectory(lib/libc_bridge)
add_dependencies(${CMAKE_PROJECT_NAME} SceLibcBridge)

add_subdirectory("/Volumes/TOSHIBA EXT/PSVITA Develop/menu-extras-vita" vita_extras_menu)
target_include_directories(vita_extras_menu BEFORE PRIVATE ${CMAKE_SOURCE_DIR}/lib/vitagl/source)
add_dependencies(${CMAKE_PROJECT_NAME} vita_extras_menu)

target_include_directories(${CMAKE_PROJECT_NAME} SYSTEM
                           PUBLIC ${CMAKE_SOURCE_DIR}/lib
                           )

target_include_directories(${CMAKE_PROJECT_NAME}
                           PUBLIC ${CMAKE_SOURCE_DIR}/source
                           )

## vitaGL + vitaShaRK vendored in lib/ (copied from Zenonia2-vita, confirmed on hardware).
## The SDK's libvitaGL.a (replaced 2026-09-03) is not built with SOFTFP_ABI=1, which this
## softfp loader needs -> black screen. Sources already carry
## patches/vitagl-disable-system-app-mode.patch (second known black-screen cause).
set(VITAGL_MAKE_FLAGS_STR "SOFTFP_ABI=1 NO_SPLASHSCREEN=1 NO_DEBUG=1 TEXTURES_SPEEDHACK=1")
separate_arguments(VITAGL_MAKE_FLAGS UNIX_COMMAND "${VITAGL_MAKE_FLAGS_STR}")
set(VITAGL_STAMP "${CMAKE_BINARY_DIR}/vitagl.stamp")
add_custom_target(vitaGL_lib
  COMMAND bash "${CMAKE_SOURCE_DIR}/scripts/build_vitagl.sh" "${VITAGL_MAKE_FLAGS_STR}" "${VITAGL_STAMP}" "${CMAKE_SOURCE_DIR}/lib/vitagl" "${CMAKE_SOURCE_DIR}/patches"
  COMMAND make -C "${CMAKE_SOURCE_DIR}/lib/vitagl" ${VITAGL_MAKE_FLAGS}
  BYPRODUCTS "${CMAKE_SOURCE_DIR}/lib/vitagl/libvitaGL.a"
  COMMENT "Building vitaGL with ${VITAGL_MAKE_FLAGS_STR}..."
)
add_dependencies(${CMAKE_PROJECT_NAME} vitaGL_lib)
add_custom_target(vitashark_lib
  COMMAND make -C "${CMAKE_SOURCE_DIR}/lib/vitashark"
  BYPRODUCTS "${CMAKE_SOURCE_DIR}/lib/vitashark/libvitashark.a"
  COMMENT "Building vitaShaRK..."
)
add_dependencies(${CMAKE_PROJECT_NAME} vitashark_lib)

target_link_libraries(${CMAKE_PROJECT_NAME}
                      -Wl,--whole-archive pthread -Wl,--no-whole-archive
                      stdc++
                      ${CMAKE_SOURCE_DIR}/lib/vitagl/libvitaGL.a
                      ${CMAKE_SOURCE_DIR}/lib/vitashark/libvitashark.a
                      SceShaccCgExt
                      taihen_stub
                      SceShaccCg_stub
                      z
                      m
                      ScePgf_stub
                      mathneon
                      kubridge_stub
                      ${CMAKE_BINARY_DIR}/lib/libc_bridge/stubs/libSceLibcBridge_stub.a
                      SceHid_stub
                      SceTouch_stub
                      SceMotion_stub
                      SceAppMgr_stub
                      SceAppUtil_stub
                      SceAudio_stub
                      SceAudioIn_stub
                      SceCommonDialog_stub
                      SceDisplay_stub
                      SceKernelDmacMgr_stub
                      SceFios2_stub
                      SceCtrl_stub
                      SceGxm_stub
                      ScePower_stub
                      SceTouch_stub
                      SceVshBridge_stub
                      vita_extras_menu
                      )

vita_create_self(eboot.bin ${CMAKE_PROJECT_NAME} UNSAFE NOASLR)
vita_create_vpk(${VITA_VPKNAME}.vpk ${VITA_TITLEID} eboot.bin
                VERSION ${VITA_VERSION}
                NAME ${VITA_APP_NAME}
                FILE ${CMAKE_SOURCE_DIR}/extras/cpuinfo cpuinfo
                ${CMAKE_SOURCE_DIR}/extras/meminfo meminfo
                ${CMAKE_SOURCE_DIR}/extras/livearea/icon0.png sce_sys/icon0.png
                ${CMAKE_SOURCE_DIR}/extras/livearea/startup.png sce_sys/livearea/contents/startup.png
                ${CMAKE_SOURCE_DIR}/extras/livearea/bg0.png sce_sys/livearea/contents/bg0.png
                ${CMAKE_SOURCE_DIR}/extras/livearea/template.xml sce_sys/livearea/contents/template.xml
                ${CMAKE_SOURCE_DIR}/extras/manual/en/001.png sce_sys/manual/001.png
                ${CMAKE_SOURCE_DIR}/extras/manual/en/002.png sce_sys/manual/002.png
                ${CMAKE_SOURCE_DIR}/extras/manual/en/003.png sce_sys/manual/003.png
                ${CMAKE_SOURCE_DIR}/extras/manual/en/001.png sce_sys/manual/01/001.png
                ${CMAKE_SOURCE_DIR}/extras/manual/en/002.png sce_sys/manual/01/002.png
                ${CMAKE_SOURCE_DIR}/extras/manual/en/003.png sce_sys/manual/01/003.png
                ${CMAKE_SOURCE_DIR}/extras/manual/en/001.png sce_sys/manual/18/001.png
                ${CMAKE_SOURCE_DIR}/extras/manual/en/002.png sce_sys/manual/18/002.png
                ${CMAKE_SOURCE_DIR}/extras/manual/en/003.png sce_sys/manual/18/003.png
                ${CMAKE_SOURCE_DIR}/extras/manual/es/001.png sce_sys/manual/03/001.png
                ${CMAKE_SOURCE_DIR}/extras/manual/es/002.png sce_sys/manual/03/002.png
                ${CMAKE_SOURCE_DIR}/extras/manual/es/003.png sce_sys/manual/03/003.png
                ${CMAKE_SOURCE_DIR}/extras/manual/pt/001.png sce_sys/manual/07/001.png
                ${CMAKE_SOURCE_DIR}/extras/manual/pt/002.png sce_sys/manual/07/002.png
                ${CMAKE_SOURCE_DIR}/extras/manual/pt/003.png sce_sys/manual/07/003.png
                ${CMAKE_SOURCE_DIR}/extras/manual/pt/001.png sce_sys/manual/17/001.png
                ${CMAKE_SOURCE_DIR}/extras/manual/pt/002.png sce_sys/manual/17/002.png
                ${CMAKE_SOURCE_DIR}/extras/manual/pt/003.png sce_sys/manual/17/003.png
                )

add_custom_target(send
                  COMMAND echo destroy | nc ${PSVITAIP} 1338
                  COMMAND echo destroy | nc ${PSVITAIP} 1338
                  COMMAND curl -T eboot.bin ftp://${PSVITAIP}:1337/ux0:/app/${VITA_TITLEID}/
                  COMMAND echo launch ${VITA_TITLEID} | nc ${PSVITAIP} 1338
                  DEPENDS ${VITA_VPKNAME}.vpk-vpk
                  )

add_custom_target(send_kvdb
                  COMMAND echo destroy | nc ${PSVITAIP} 1338
                  COMMAND curl -T eboot.bin ftp://${PSVITAIP}:1337/ux0:/app/${VITA_TITLEID}/
                  COMMAND echo launch ux0:/app/${VITA_TITLEID}/eboot.bin | nc ${PSVITAIP} 1338
                  DEPENDS ${VITA_VPKNAME}.vpk-vpk
                  )

add_custom_target(dump
                  COMMAND ${CMAKE_SOURCE_DIR}/extras/scripts/get_dump.sh ${PSVITAIP}
                  COMMAND python3 ${PARSECOREPATH} coredump ${CMAKE_PROJECT_NAME}
                  )

add_custom_target(reboot
                  COMMAND echo reboot | nc ${PSVITAIP} 1338
                  )
