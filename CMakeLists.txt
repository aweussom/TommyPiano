# SPDX-License-Identifier: GPL-3.0-or-later
# TommyPiano - VST3 for Windows 11. Build: pwsh -File ..\..\common\build.ps1 piano\TommyPiano
cmake_minimum_required(VERSION 3.25)
project(TommyPiano VERSION 0.1.0 LANGUAGES C CXX RC)
include(../../common/cmake/TommyInstrument.cmake)

tommy_hybrid_engine(BANKS engine/banks/upright.bank)

find_package(Python3 REQUIRED COMPONENTS Interpreter NumPy)
# the modelled grand (engine/grand: Resonant Grand, MIT, with our CPU changes; engine/grand/README.md). Its soundboard, rim and air
# modes are computed from the geometry once per build folder (about 40 s; Python with NumPy)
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
# the Salamander Grand Piano (CC BY 3.0), made once into one file beside the plug-in's DLL (1.3 GB, half a minute; Python, ffmpeg)
set(SALAMANDER "${CMAKE_CURRENT_SOURCE_DIR}/../SalamanderGrandPiano" CACHE PATH "github.com/sfzinstruments/SalamanderGrandPiano")
set(pack "${CMAKE_CURRENT_BINARY_DIR}/salamander.pack")
add_custom_command(OUTPUT "${pack}"
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_salamander.py" "${SALAMANDER}" "${pack}"
  DEPENDS tools/make_salamander.py COMMENT "Making salamander.pack" VERBATIM)
# VSCO 2 CE's Upright Piano Nr. 1 (CC0) and the CP80 (CC BY 3.0), the same way
set(UPRIGHT "${CMAKE_CURRENT_SOURCE_DIR}/../../../ext/vsco2ce/VSCO-2-CE-1.1.0/Keys/Upright Nr1" CACHE PATH "github.com/sgossner/VSCO-2-CE")
set(UPRIGHT2 "${CMAKE_CURRENT_SOURCE_DIR}/../../../ext/vsco2ce/VSCO-2-CE-1.1.0/Keys/Upright Piano" CACHE PATH "github.com/sgossner/VSCO-2-CE")
set(CP80 "${CMAKE_CURRENT_SOURCE_DIR}/../GregSullivan.E-Pianos/CP80" CACHE PATH "github.com/sfzinstruments/GregSullivan.E-Pianos")
set(packs "${pack}")
foreach(set IN ITEMS upright upright2 cp80)
  string(TOUPPER ${set} folder)
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${set}.pack"
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_pack.py" ${set} "${${folder}}" "${CMAKE_CURRENT_BINARY_DIR}/${set}.pack"
    DEPENDS tools/make_pack.py COMMENT "Making ${set}.pack" VERBATIM)
  list(APPEND packs "${CMAKE_CURRENT_BINARY_DIR}/${set}.pack")
endforeach()
add_custom_target(salamander DEPENDS ${packs})

add_library(sampled STATIC engine/sampled_engine.cpp)
tommy_engine_options(sampled)
add_dependencies(sampled salamander)

add_library(engines INTERFACE)
target_link_libraries(engines INTERFACE sampled grand hybrid)
tommy_instrument(TommyPiano CODE TmGr ENGINE engines SOURCES product/Product.cpp product/Vorbis.cpp)

# hard links: the build folder holds the recordings once
foreach(file IN LISTS packs)
  cmake_path(GET file FILENAME name)
  add_custom_command(TARGET TommyPiano_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:TommyPiano_VST3>/../Resources"
    COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:TommyPiano_VST3>/../Resources/${name}"
    COMMAND ${CMAKE_COMMAND} -E create_hardlink "${file}" "$<TARGET_FILE_DIR:TommyPiano_VST3>/../Resources/${name}" VERBATIM)
endforeach()
