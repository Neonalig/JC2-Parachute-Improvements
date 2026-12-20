cmake_minimum_required(VERSION 3.21)
project(JC2ParachuteMomentumFix VERSION 3.4.4 LANGUAGES CXX)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Build with MSVC for Win32.")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(/W4 /WX /permissive-)

add_library(JC2ParachuteMomentumFix MODULE src/Plugin.cpp)
include("../Asset Composition/sdk/JC2Logging.cmake")
target_compile_definitions(JC2ParachuteMomentumFix PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
    JC2_FIX_VERSION="${PROJECT_VERSION}")
target_link_options(JC2ParachuteMomentumFix PRIVATE "/PDBALTPATH:JC2ParachuteMomentumFix.pdb")
set_target_properties(JC2ParachuteMomentumFix PROPERTIES SUFFIX ".asi")
install(TARGETS JC2ParachuteMomentumFix LIBRARY DESTINATION .)
install(FILES LICENSE DESTINATION . RENAME JC2ParachuteImprovements-License.txt)

include(CTest)
if(BUILD_TESTING)
    foreach(test IN ITEMS MomentumTests RopeTests FlightHookTests FineAimTests SkinThrusterTests)
        add_executable(${test} tests/${test}.cpp)
        target_include_directories(${test} PRIVATE src "../Asset Composition/sdk")
        target_compile_definitions(${test} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
        add_test(NAME ${test} COMMAND ${test})
    endforeach()
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/../Asset Composition/sdk/JC2Settings.cmake")
jc2_install_settings("${CMAKE_CURRENT_SOURCE_DIR}/jc2.parachute-improvements.jc2settings.json")
