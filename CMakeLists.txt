cmake_minimum_required(VERSION 3.21)
project(JC2ParachuteMomentumFix VERSION 2.0.0 LANGUAGES CXX)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Build with MSVC for Win32.")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(/W4 /WX /permissive-)

add_library(JC2ParachuteMomentumFix MODULE src/Plugin.cpp)
target_compile_definitions(JC2ParachuteMomentumFix PRIVATE
    WIN32_LEAN_AND_MEAN NOMINMAX JC2_FIX_VERSION="${PROJECT_VERSION}-preview.1")
set_target_properties(JC2ParachuteMomentumFix PROPERTIES SUFFIX ".asi")
install(TARGETS JC2ParachuteMomentumFix LIBRARY DESTINATION .)
install(FILES INSTALL.md JC2ParachuteMomentumFix.ini DESTINATION .)

include(CTest)
if(BUILD_TESTING)
    add_executable(MomentumTests tests/MomentumTests.cpp)
    target_include_directories(MomentumTests PRIVATE src)
    add_test(NAME MomentumTests COMMAND MomentumTests)
    add_executable(RopeTests tests/RopeTests.cpp)
    target_include_directories(RopeTests PRIVATE src)
    add_test(NAME RopeTests COMMAND RopeTests)
endif()
