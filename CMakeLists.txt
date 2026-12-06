# =============================================================================
# Soldier of Fortune (Platinum Edition 1.07f) - static recompilation host
# (32-bit, MSVC or clang-cl x86, on pcrecomp's runtime/native32)
#
#   py -3 tools/modules.py && py -3 tools/catalog.py && py -3 run_lift.py
#   build.cmd                # vcvarsall amd64_x86 + CMake + Ninja -> build/sof.exe
#   build\sof.exe --run
# =============================================================================
cmake_minimum_required(VERSION 3.20)
# The C runtime linked in: a test VM has no 32-bit VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(sof C)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "the host must be 32-bit: use build.cmd (vcvarsall amd64_x86)")
endif()
if(NOT MSVC)
  message(FATAL_ERROR "runtime/native32 is MSVC x86 inline assembly (MSVC or clang-cl)")
endif()
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

set(PCRECOMP "${CMAKE_SOURCE_DIR}/../pcrecomp" CACHE PATH "pcrecomp checkout")
include(${PCRECOMP}/cmake/pcrecomp_gen.cmake)

add_executable(sof
  src/runtime/host.c
  src/runtime/remaster.c
  src/runtime/pad.c
  src/runtime/sound.c
  ${PCRECOMP}/runtime/native32/native32.c
  ${PCRECOMP}/runtime/native32/modules32.c
  ${PCRECOMP}/runtime/recomp32/image_loader.c
  ${PCRECOMP}/runtime/recomp32/recomp_trace.c
)
# The generated C at /Od (-DPCRECOMP_GEN_OPT=ON for /O2).
pcrecomp_gen_sources(sof)
target_include_directories(sof PRIVATE
  src/runtime src/recomp/gen ${PCRECOMP}/runtime ${PCRECOMP}/runtime/native32 ${PCRECOMP}/runtime/recomp32)
target_compile_definitions(sof PRIVATE RECOMP_RETADDR=0u _CRT_SECURE_NO_WARNINGS
                                       RECOMP_FLAT_MEMORY RECOMP_LOCAL_REGS)
# At the default 0x00400000, not relocatable: the guest is 0x20000000..0x6005B000,
# held from process start. /NXCOMPAT is load-bearing: a native call into guest
# code faults, and that fault is the callback trampoline. The first thread's
# 256 KB stack; the lifted code runs on a 16 MB one.
target_link_options(sof PRIVATE /BASE:0x00400000 /FIXED:NO /DYNAMICBASE:NO
                                /NXCOMPAT /LARGEADDRESSAWARE /STACK:0x40000
                                /MANIFESTUAC:NO)
set_source_files_properties(src/runtime/host.c src/runtime/remaster.c src/runtime/pad.c src/runtime/sound.c
                            PROPERTIES COMPILE_OPTIONS "/W3")
# The shared presenter (pcrecomp runtime/present): the game's window, F10, F11, the pad.
include(${PCRECOMP}/cmake/pcrecomp_present.cmake)
pcrecomp_present(sof)
target_link_libraries(sof PRIVATE user32 gdi32 kernel32 advapi32 winmm ole32)

option(SOF_TRACE "record a ring buffer of lifted function entries" OFF)
if(SOF_TRACE)
  target_compile_definitions(sof PRIVATE RECOMP_TRACE=1)
endif()
