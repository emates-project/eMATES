########################################################################
# Copyright 2014-2026 ADVENTURE Project
# All Rights Reserved
########################################################################
# cmake version
cmake_minimum_required(VERSION 3.5)
project(AdvMates_Doc)
set(PROJECT_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(CMAKE_CONFIG_DIR "${PROJECT_ROOT_DIR}/config/cmake")

#----------------------------------------------------------------------
# start cmake
#----------------------------------------------------------------------
include(${CMAKE_CONFIG_DIR}/ProcessCMake.cmake)
ProcessCMake_start_cmake()

#----------------------------------------------------------------------
# install directory
unset(CMAKE_INSTALL_PREFIX CACHE)
unset(INSTALL_PREFIX CACHE)
if(INSTALL_DIR)
  set(CMAKE_INSTALL_PREFIX "${INSTALL_DIR}")
else()
  set(CMAKE_INSTALL_PREFIX "$ENV{HOME}/ADVENTURE")
endif()
set(INSTALL_DIR "${CMAKE_INSTALL_PREFIX}")

message(STATUS "CMAKE_INSTALL_PREFIX: ${CMAKE_INSTALL_PREFIX}")

#----------------------------------------------------------------------
# install (copy) manuals
set(MATES_MANUAL_JP AdvMates-manual-jp)
set(MATES_MANUAL_EN AdvMates-manual-en)

install(FILES ${MATES_MANUAL_JP}.pdf DESTINATION doc/AdvMates)
install(FILES ${MATES_MANUAL_EN}.pdf DESTINATION doc/AdvMates)

#----------------------------------------------------------------------
# clear cache for next execution
unset(INSTALL_DIR CACHE)
