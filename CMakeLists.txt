# SPDX-License-Identifier: GPL-3.0-or-later
# TommyGrand - VST3 for Windows 11. Build: pwsh -File ..\..\common\build.ps1 piano\TommyGrand
cmake_minimum_required(VERSION 3.25)
project(TommyGrand VERSION 0.1.0 LANGUAGES C CXX RC)
include(../../common/cmake/TommyInstrument.cmake)

# the soundboard, rim and air modes, computed from the geometry once per build folder (about 40 s; Python with NumPy)
find_package(Python3 REQUIRED COMPONENTS Interpreter NumPy)
set(model "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(OUTPUT "${model}/instrument_hd.inc"
  COMMAND Python3::Interpreter -B "${CMAKE_CURRENT_SOURCE_DIR}/engine/grand/model/solve.py" --detailed --output-dir "${model}"
  DEPENDS engine/grand/model/solve.py engine/grand/model/scale.csv COMMENT "Computing the soundboard" VERBATIM)

add_library(grand STATIC engine/grand/src/piano.cpp engine/grand/src/board.cpp engine/grand/src/flight.cpp engine/grand_engine.cpp
  "${model}/instrument_hd.inc")
target_include_directories(grand PRIVATE engine "${model}")
target_compile_definitions(grand PRIVATE GRAND_DETAILED=1) # the coarse table is silent at 44.1 kHz
tommy_engine_options(grand)
target_compile_options(grand PRIVATE /openmp:experimental) # "#pragma omp simd", as the upstream's GCC build has it

tommy_hybrid_engine(BANKS engine/banks/splendid.bank engine/banks/salamander.bank engine/banks/upright.bank)

# the Salamander Grand Piano (CC BY 3.0), made once into one file beside the plug-in's DLL (1.3 GB, half a minute; Python, ffmpeg)
set(SALAMANDER "${CMAKE_CURRENT_SOURCE_DIR}/../SalamanderGrandPiano" CACHE PATH "github.com/sfzinstruments/SalamanderGrandPiano")
set(pack "${CMAKE_CURRENT_BINARY_DIR}/salamander.pack")
add_custom_command(OUTPUT "${pack}"
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_salamander.py" "${SALAMANDER}" "${pack}"
  DEPENDS tools/make_salamander.py COMMENT "Making salamander.pack" VERBATIM)
# the Upright Piano KW (CC0), the same way
set(UPRIGHT "${CMAKE_CURRENT_SOURCE_DIR}/../UprightPianoKW" CACHE PATH "freepats.zenvoid.org/Piano/acoustic-grand-piano.html")
set(upright "${CMAKE_CURRENT_BINARY_DIR}/upright.pack")
add_custom_command(OUTPUT "${upright}"
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_upright.py" "${UPRIGHT}" "${upright}"
  DEPENDS tools/make_upright.py COMMENT "Making upright.pack" VERBATIM)
add_custom_target(salamander DEPENDS "${pack}" "${upright}")

add_library(sampled STATIC engine/sampled_engine.cpp)
tommy_engine_options(sampled)
add_dependencies(sampled salamander)

add_library(engines INTERFACE)
target_link_libraries(engines INTERFACE sampled grand hybrid)
tommy_instrument(TommyGrand CODE TmGr ENGINE engines SOURCES product/Product.cpp)

# a hard link: the build folder holds the 1.3 GB once
add_custom_command(TARGET TommyGrand_VST3 POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:TommyGrand_VST3>/../Resources"
  COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:TommyGrand_VST3>/../Resources/salamander.pack"
  COMMAND ${CMAKE_COMMAND} -E create_hardlink "${pack}" "$<TARGET_FILE_DIR:TommyGrand_VST3>/../Resources/salamander.pack"
  COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:TommyGrand_VST3>/../Resources/upright.pack"
  COMMAND ${CMAKE_COMMAND} -E create_hardlink "${upright}" "$<TARGET_FILE_DIR:TommyGrand_VST3>/../Resources/upright.pack" VERBATIM)
