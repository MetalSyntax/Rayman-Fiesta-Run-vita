cmake_minimum_required(VERSION 3.14)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "Minimum policy version for legacy SDK scripts")

if (NOT DEFINED ENV{VITASDK} AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  message(FATAL_ERROR "Define VITASDK (ej. export VITASDK=$HOME/vitasdk).")
endif ()
set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "Toolchain file")

project(raymanfiesta C ASM)
include("${VITASDK}/share/vita.cmake" REQUIRED)

# --- datos del port (el resto de source/ es común a los ports iOS de Gameloft 2009-2010)
set(VITA_APP_NAME "Rayman Fiesta Run")
set(VITA_TITLEID "PSVRFR001")
set(VITA_VPKNAME "raymanfiesta")
set(VITA_VERSION "01.00")
set(VITA_MKSFOEX_FLAGS "-d ATTRIBUTE2=12")

if (CMAKE_BUILD_TYPE STREQUAL "Debug")
  add_definitions(-DDEBUG_LOADER)
endif()

# El preset debug (psvita-toolkit build) añade -O0 tras el -O2: mantener -O3 en Debug.
set(CMAKE_C_FLAGS_DEBUG "-O3 -g")
set(CMAKE_ASM_FLAGS_DEBUG "-g")

## vitaGL vendorizada: SOFTFP_ABI=1 es OBLIGATORIO (iOS y nuestro código pasan floats en r0-r3).
set(VITAGL_VENDOR_DIR ${CMAKE_CURRENT_SOURCE_DIR}/vendor/vitaGL)
set(VITAGL_MAKE_FLAGS_STR "SOFTFP_ABI=1 NO_DEBUG=1 HAVE_SHADER_CACHE=1 NO_SPLASHSCREEN=1 HAVE_GLSL_UBOS=1 SAMPLERS_SPEEDHACK=1 DRAW_SPEEDHACK=2")
separate_arguments(VITAGL_MAKE_FLAGS UNIX_COMMAND "${VITAGL_MAKE_FLAGS_STR}")
include(ExternalProject)
ExternalProject_Add(
  vitaGL_vendored
  SOURCE_DIR ${VITAGL_VENDOR_DIR}
  BUILD_IN_SOURCE 1
  CONFIGURE_COMMAND ""
  # libvitaGL.a ya compilada (la misma fuente que Inotia2-vita): no recompilar si existe
  BUILD_COMMAND sh -c "test -f libvitaGL.a || make ${VITAGL_MAKE_FLAGS_STR}"
  BUILD_BYPRODUCTS ${VITAGL_VENDOR_DIR}/libvitaGL.a
  INSTALL_COMMAND ""
)
add_library(vitaGL_vendored_lib STATIC IMPORTED)
set_target_properties(vitaGL_vendored_lib PROPERTIES IMPORTED_LOCATION ${VITAGL_VENDOR_DIR}/libvitaGL.a)
add_dependencies(vitaGL_vendored_lib vitaGL_vendored)

include_directories(
  ${VITAGL_VENDOR_DIR}/source
  $ENV{VITASDK}/arm-vita-eabi/include/freetype2
  ${CMAKE_CURRENT_SOURCE_DIR}/source
)

# vita_extras_menu: central module, auto-updated from GitHub.
# A local sibling checkout (../menu-extras-vita) wins when present;
# otherwise FetchContent clones `main` at configure time.
if(NOT DEFINED VITA_EXTRAS_MENU_GIT_TAG)
    set(VITA_EXTRAS_MENU_GIT_TAG main)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../menu-extras-vita/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../menu-extras-vita" vita_extras_menu)
else()
    include(FetchContent)
    FetchContent_Declare(vita_extras_menu
        GIT_REPOSITORY https://github.com/MetalSyntax/menu-extras-vita.git
        GIT_TAG ${VITA_EXTRAS_MENU_GIT_TAG})
    FetchContent_MakeAvailable(vita_extras_menu)
endif()

# Detectar si VitaSDK usa ABI hardfp (2026.08+) o softfp (10.x)
set(VITASDK_IS_HARDFP FALSE)
if(EXISTS "$ENV{VITASDK}/arm-vita-eabi/lib/libm.a")
  execute_process(
    COMMAND "$ENV{VITASDK}/bin/arm-vita-eabi-readelf" -A "$ENV{VITASDK}/arm-vita-eabi/lib/libm.a"
    OUTPUT_VARIABLE _LIBM_ATTRS
    ERROR_QUIET
  )
  if(_LIBM_ATTRS MATCHES "Tag_ABI_VFP_args")
    set(VITASDK_IS_HARDFP TRUE)
  endif()
endif()

# -ffixed-r9: Darwin usa r9 como temporal sin guardarlo; nuestro código no debe tocarlo.
if(VITASDK_IS_HARDFP)
  set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wl,-q -Wl,--no-warn-mismatch -O3 -g -ffixed-r9 -mfloat-abi=softfp -DSKIP_SPLASHSCREEN -Wall -Wno-unused-function -Wno-pointer-sign -D_GNU_SOURCE")
else()
  set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wl,-q -O3 -g -ffixed-r9 -mfloat-abi=softfp -DSKIP_SPLASHSCREEN -Wall -Wno-unused-function -Wno-pointer-sign -D_GNU_SOURCE")
endif()
set(CMAKE_ASM_FLAGS "${CMAKE_ASM_FLAGS} -ffixed-r9 -mfloat-abi=softfp")

add_executable(${CMAKE_PROJECT_NAME}
  source/main.c
  source/log.c
  source/macho.c
  source/asm.S
  source/imports.c
  source/darwin.c
  source/darwin_printf.c
  source/objc.c
  source/foundation.c
  source/uikit.c
  source/gles.c
  source/vitagl_no_splash.c
  source/openal.c
  source/audio.c
  source/input.c
  source/options.c
  source/font8x8.c
  source/cgbi.c
  source/cxx_imports.c
  source/ios5.c
  source/patch.c
  source/hardfp_bridge.c
)

# Puente softfp -> hardfp para librerías de VitaSDK 2026.08 (sin --wrap para no romper libvorbis/libopenal).
# En VitaSDK softfp compila en modo aapcs manteniendo los símbolos sfp_* y el fix de _M_insert<double>.
if(VITASDK_IS_HARDFP)
  set_source_files_properties(source/hardfp_bridge.c PROPERTIES COMPILE_FLAGS "-mfloat-abi=hard -DVITASDK_HARDFP=1")
  target_link_options(${CMAKE_PROJECT_NAME} PRIVATE "-Wl,--wrap=sincosf_c")
endif()

target_link_libraries(${CMAKE_PROJECT_NAME}
  -Wl,--whole-archive pthread -Wl,--no-whole-archive
  vitaGL_vendored_lib
  vita_extras_menu
  vitashark
  SceShaccCgExt
  openal
  vorbisfile
  vorbis
  ogg
  stdc++
  supc++
  taihen_stub
  SceShaccCg_stub
  mathneon
  freetype
  png16
  z
  bz2
  m
  kubridge_stub
  SceAppMgr_stub
  SceCtrl_stub
  SceTouch_stub
  SceDisplay_stub
  SceSysmodule_stub
  ScePower_stub
  SceKernelDmacMgr_stub
  SceGxm_stub
  SceCommonDialog_stub
  SceAppUtil_stub
  SceAudio_stub
  SceAudioIn_stub
  SceAvPlayer_stub
  SceIofilemgr_stub
  SceIme_stub
  SceNet_stub
  SceSqlite_stub
)

vita_create_self(eboot.bin ${CMAKE_PROJECT_NAME} UNSAFE NOASLR)
vita_create_vpk(${VITA_VPKNAME}.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  FILE ${CMAKE_SOURCE_DIR}/extras/livearea/icon0.png sce_sys/icon0.png
  FILE ${CMAKE_SOURCE_DIR}/extras/livearea/bg0.png sce_sys/livearea/contents/bg0.png
  FILE ${CMAKE_SOURCE_DIR}/extras/livearea/startup.png sce_sys/livearea/contents/startup.png
  FILE ${CMAKE_SOURCE_DIR}/extras/livearea/template.xml sce_sys/livearea/contents/template.xml
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/en/001.png sce_sys/manual/001.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/en/002.png sce_sys/manual/002.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/en/003.png sce_sys/manual/003.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/en/001.png sce_sys/manual/01/001.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/en/002.png sce_sys/manual/01/002.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/en/003.png sce_sys/manual/01/003.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/en/001.png sce_sys/manual/18/001.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/en/002.png sce_sys/manual/18/002.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/en/003.png sce_sys/manual/18/003.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/es/001.png sce_sys/manual/03/001.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/es/002.png sce_sys/manual/03/002.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/es/003.png sce_sys/manual/03/003.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/pt/001.png sce_sys/manual/07/001.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/pt/002.png sce_sys/manual/07/002.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/pt/003.png sce_sys/manual/07/003.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/pt/001.png sce_sys/manual/17/001.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/pt/002.png sce_sys/manual/17/002.png
  FILE ${CMAKE_SOURCE_DIR}/extras/manual/pt/003.png sce_sys/manual/17/003.png
)
