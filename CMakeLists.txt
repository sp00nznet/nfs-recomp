# =============================================================================
# The Need for Speed - static recompilation host (64-bit, clang-cl)
#
#   py -3 run_lift.py    # -> src/recomp/gen/tnfs/
#   build.cmd            # -> build/nfs.exe
# =============================================================================
cmake_minimum_required(VERSION 3.20)
project(nfs C CXX)

set(PCRECOMP ${CMAKE_SOURCE_DIR}/../pcrecomp CACHE PATH "pcrecomp checkout")
if(NOT EXISTS ${PCRECOMP}/runtime/dos32/dos32.c)
  message(FATAL_ERROR "pcrecomp at ${PCRECOMP} has no runtime/dos32; set -DPCRECOMP=")
endif()
if(NOT EXISTS ${PCRECOMP}/runtime/present/present.h)
  message(FATAL_ERROR "pcrecomp at ${PCRECOMP} has no runtime/present, the window (pcrecomp#213): git -C ${PCRECOMP} pull")
endif()
include(${PCRECOMP}/cmake/pcrecomp_present.cmake)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
set(DOS32 ${PCRECOMP}/runtime/dos32)

set(G ${CMAKE_SOURCE_DIR}/src/recomp/gen/tnfs)
file(GLOB GEN ${G}/recomp_*.c)
if(NOT GEN)
  message(FATAL_ERROR "src/recomp/gen is empty: run `py -3 run_lift.py` first")
endif()
# The Sound Blaster's FM chip: ymfm's OPL3.
set(YMFM ${PCRECOMP}/third_party/ymfm)
add_library(ymfm STATIC ${YMFM}/ymfm_opl.cpp ${YMFM}/ymfm_adpcm.cpp ${YMFM}/ymfm_pcm.cpp)
target_include_directories(ymfm PUBLIC ${YMFM})
add_executable(nfs ${GEN} ${G}/image_data.c src/runtime/main.c src/runtime/view.c ${DOS32}/dos32.c ${DOS32}/audio.c
  ${DOS32}/sb.c ${DOS32}/opl3.cpp)
pcrecomp_present(nfs)
target_include_directories(nfs PRIVATE src/runtime ${G} ${DOS32} ${PCRECOMP}/runtime/recomp32)
target_compile_definitions(nfs PRIVATE _CRT_SECURE_NO_WARNINGS RECOMP_YIELD_EVERY=256u RECOMP_DOS32_VGA)
set_source_files_properties(${GEN} ${G}/image_data.c PROPERTIES
  COMPILE_OPTIONS "/w;-fno-strict-aliasing;/clang:-fwrapv;/O1")
target_link_libraries(nfs PRIVATE ymfm winmm)
