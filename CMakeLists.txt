########################################################################
# Copyright 2014-2026 ADVENTURE Project
# All Rights Reserved
########################################################################
cmake_minimum_required(VERSION 3.5)
set(PROJECT_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(CMAKE_CONFIG_DIR "${PROJECT_ROOT_DIR}/config/cmake")

# project
project(AdvMates)
option(BUILD_TESTING "Build and register solver regression tests" OFF)
if(BUILD_TESTING)
  enable_testing()
endif()
set(serial "0.8b")

#----------------------------------------------------------------------
# start cmake
include(${CMAKE_CONFIG_DIR}/ProcessCMake.cmake)
ProcessCMake_start_cmake()

#----------------------------------------------------------------------
# platfom, build type, compile option
include(${CMAKE_CONFIG_DIR}/BuildOptions.cmake)

# set PLATFORM
BuildOptions_set_platform()
# set CMAKE_BUILD_TYPE
BuildOptions_set_build_type()

#----------------------------------------------------------------------
# install directory
include(${CMAKE_CONFIG_DIR}/SetPaths.cmake)

SetPaths_set_install_dir()

#----------------------------------------------------------------------
# duplicate custom targets
set_property(GLOBAL PROPERTY ALLOW_DUPLICATE_CUSTOM_TARGETS TRUE)

#----------------------------------------------------------------------
# generate compile_commands.json
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

#----------------------------------------------------------------------
# subdirectories
# - build libraries before solvers
if(NOT ${PLATFORM} STREQUAL "novis")
  add_subdirectory(lib/autogl)
endif()
add_subdirectory(lib/matesutil)
add_subdirectory(lib/XSadd)
add_subdirectory(solver)
add_subdirectory(doc)

#----------------------------------------------------------------------
# end cmake
ProcessCMake_end_cmake()
