################################################################################
# Copyright 2014-2024 ADVENTURE Project
# All Rights Reserved
################################################################################
#-------------------------------------------------------------------------------
# test codes for libmatesutil.a
#-------------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.5)
project(AdvMates_matesutil)
set(PROJECT_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../..")
set(CMAKE_CONFIG_DIR "${PROJECT_ROOT_DIR}/config/cmake")

#-------------------------------------------------------------------------------
# start cmake
include(${CMAKE_CONFIG_DIR}/ProcessCMake.cmake)
ProcessCMake_start_cmake()

#----------------------------------------------------------------------
# generate compile_commands.json
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

#-------------------------------------------------------------------------------
# platfom, build type, compile option
include(${CMAKE_CONFIG_DIR}/BuildOptions.cmake)

# set PLATFORM
BuildOptions_set_platform()
# set CMAKE_BUILD_TYPE
BuildOptions_set_build_type()
# set CMAKE_(C|CXX)_COMPILER
BuildOptions_set_compiler()
# set_CMAKE_(C|CXX)_FLAGS_$CMAKE_BUILD_TYPE
BuildOptions_set_compile_options()

#-------------------------------------------------------------------------------
# set path
include(${CMAKE_CONFIG_DIR}/SetPaths.cmake)
include(${CMAKE_CONFIG_DIR}/UseModules.cmake)

# set MATESUTL_(HEADER|LIBRARY)_DIR and LIBMATESUTL
SetPaths_set_matesutil_dirs()

#-------------------------------------------------------------------------------
# build test program
set(TEST_CLPARSER "test-clparser")
add_executable(${TEST_CLPARSER} testCLParser.cpp)
UseModules_target_link_libraries_for_matesutil(${TEST_CLPARSER})

#-------------------------------------------------------------------------------
# phony targets
ProcessCMake_set_clean_target()
ProcessCMake_set_check_syntax_target()
ProcessCMake_set_cppcheck_target()

#-------------------------------------------------------------------------------
# print status
message("cmake status ...")
message("FM_FLAGS    : ${FM_FLAGS}")
message("FM_INCLUDES : ${FM_INCLUDES}")

#-------------------------------------------------------------------------------
# end cmake
ProcessCMake_end_cmake()
