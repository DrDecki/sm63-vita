cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
	if(DEFINED ENV{VITASDK})
		set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
	else()
		message(FATAL_ERROR "Please set VITASDK")
	endif()
endif()

project(sm63_vita C)
include("${VITASDK}/share/vita.cmake" REQUIRED)

if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()

set(VITA_APP_NAME "Super Mario 63")
set(VITA_TITLEID "SMSX00063")
set(VITA_VERSION "01.00")
set(GAME_VERSION "1.2.0")
set(SM63_PAK "${CMAKE_BINARY_DIR}/sm63.pak" CACHE FILEPATH "Data made by vita/tools/build_assets.py")

execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR} OUTPUT_VARIABLE BUILD_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)

file(GLOB GAME_SOURCES source/*.c source/qr/*.c)
list(REMOVE_ITEM GAME_SOURCES ${CMAKE_SOURCE_DIR}/source/heap.c ${CMAKE_SOURCE_DIR}/source/ldcam.c)
file(GLOB VITA_SOURCES vita/src/*.c)

add_executable(sm63 ${GAME_SOURCES} ${VITA_SOURCES})
target_include_directories(sm63 PRIVATE vita/include include source)
target_compile_definitions(sm63 PRIVATE
	SM63_VITA _GNU_SOURCE
	APP_VERSION="${GAME_VERSION}" BUILD_COMMIT="${BUILD_COMMIT}"
	SD_ROOT="ux0:data" SD_DIR="ux0:data/sm63")
target_compile_options(sm63 PRIVATE -std=gnu17 -O2 -g -mtune=cortex-a9 -mfpu=neon -ffunction-sections -fdata-sections -Wall)
target_link_options(sm63 PRIVATE -Wl,-q -Wl,--gc-sections -Wl,--wrap=fopen -Wl,--wrap=fmemopen -Wl,--wrap=fclose)
target_link_libraries(sm63
	vitaGL vitashark SceShaccCgExt SceShaccCg_stub taihen_stub mathneon
	SceAppMgr_stub SceAppUtil_stub SceAudio_stub SceCamera_stub SceCommonDialog_stub SceCtrl_stub
	SceDisplay_stub SceGxm_stub SceIme_stub SceKernelDmacMgr_stub SceKernelModulemgr_stub
	SceLibKernel_stub SceMotion_stub ScePower_stub ScePvf_stub SceRtc_stub SceSysmodule_stub SceTouch_stub
	stdc++ pthread m)

vita_create_self(eboot.bin sm63 UNSAFE)
vita_create_vpk(sm63.vpk ${VITA_TITLEID} eboot.bin
	VERSION ${VITA_VERSION}
	NAME ${VITA_APP_NAME}
	FILE vita/sce_sys sce_sys
	FILE ${SM63_PAK} sm63.pak)
