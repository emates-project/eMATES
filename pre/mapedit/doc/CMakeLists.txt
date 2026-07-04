#####################################################
# Copyright 2014-2022 ADVENTURE Project
# All Rights Reserved
#####################################################
cmake_minimum_required(VERSION 3.5)
project(AdvMates_Mapedit_Doc)
set(PROJECT_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../..")
set(CMAKE_CONFIG_DIR "${PROJECT_ROOT_DIR}/config/cmake")

#----------------------------------------------------------------------
# start cmake
#----------------------------------------------------------------------
include(${CMAKE_CONFIG_DIR}/ProcessCMake.cmake)
ProcessCMake_start_cmake()

#----------------------------------------------------------------------
# install directory
#----------------------------------------------------------------------
unset(CMAKE_INSTALL_PREFIX CACHE)
unset(INSTALL_PREFIX CACHE)
if(INSTALL_PREFIX)
  set(CMAKE_INSTALL_PREFIX ${INSTALL_PREFIX})
else()
  set(CMAKE_INSTALL_PREFIX "$ENV{HOME}/ADVENTURE")
endif()

message(STATUS "CMAKE_INSTALL_PREFIX: ${CMAKE_INSTALL_PREFIX}")

#----------------------------------------------------------------------
# install (copy) manuals
set(MAPEDIT_MANUAL_JP mapedit-manual-jp)

install(FILES ${MAPEDIT_MANUAL_JP}.pdf DESTINATION doc/AdvMates)

#----------------------------------------------------------------------
# clear cache for next execution
unset(INSTALL_DIR CACHE)
