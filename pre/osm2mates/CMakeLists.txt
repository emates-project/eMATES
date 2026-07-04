########################################################################
# Copyright 2014-2024 ADVENTURE Project
# All Rights Reserved
########################################################################
#----------------------------------------------------------------------
#
# Map Converter for ADVENTURE_Mates
# (MATES : Multi-Agent-based Traffic and Environment Simulator)
#
#----------------------------------------------------------------------
cmake_minimum_required(VERSION 3.5)
project(AdvMates_osm2mates)
set(PROJECT_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(CMAKE_CONFIG_DIR "${PROJECT_ROOT_DIR}/config/cmake")

#----------------------------------------------------------------------
# start cmake
#----------------------------------------------------------------------
include(${CMAKE_CONFIG_DIR}/ProcessCMake.cmake)
ProcessCMake_start_cmake()

#----------------------------------------------------------------------
# platform, build type, compile option
#----------------------------------------------------------------------
include(${CMAKE_CONFIG_DIR}/BuildOptions.cmake)

# set PLATFORM, CMAKE_BUILD_TYPE
BuildOptions_set_platform()
BuildOptions_set_build_type()

# set CMAKE_(C|CXX)_COMPILER, CMAKE_(C|CXX)_FLAGS_$CMAKE_BUILD_TYPE
BuildOptions_set_compiler()
BuildOptions_set_compile_options()

# make advmates-osm2mates (default: true)
set(BUILD_O2M TRUE)
set(MATES_O2M "advmates-osm2mates")

#----------------------------------------------------------------------
# set path
#----------------------------------------------------------------------
include(${CMAKE_CONFIG_DIR}/SetPaths.cmake)

# set MATESUTL_(HEADER|LIBRARY)_DIR and LIBMATESUTL
SetPaths_set_matesutil_dirs()

# install directory
SetPaths_set_install_dir()

#----------------------------------------------------------------------
# find packages
#----------------------------------------------------------------------
include(${CMAKE_CONFIG_DIR}/UseModules.cmake)

#
# Qt5Core
#
find_package(Qt5Core)
message(STATUS "Finding Qt5Core ... ${Qt5Core_FOUND}")
if(${Qt5Core_FOUND})
  include_directories(${Qt5Core_INCLUDE_DIRS})
  add_definitions(${Qt5Core_DEFINITIONS})
  set(CMAKE_CXX_FLAGS
    "${CMAKE_CXX_FLAGS} ${Qt5Core_EXECUTABLE_COMPILE_FLAGS}")
else()
  #
  # Qt4
  #
  find_package(Qt4 COMPONENTS QTCORE)
  message(STATUS "Finding Qt4... ${QT4_FOUND}")
  if(${QT4_FOUND})
    include(${QT_USE_FILE})
  else()
    message(STATUS "Try to use qmake-qt4")
    set(QT_QMAKE_EXECUTABLE "qmake-qt4")
    find_package(Qt4 COMPONENTS QTCORE)
    message(STATUS "Finding Qt4... ${QT4_FOUND}")
    if(${QT4_FOUND})
      include(${QT_USE_FILE})
    else()
      set(BUILD_O2M FALSE)
    endif()
  endif()
endif()

#######################################################################
# source
#######################################################################
set(O2M_SRCS
  app.cpp
  intsec.cpp
  main.cpp
  map.cpp
  merge.cpp
  matesFile.cpp
  osmFile.cpp
  road.cpp
  )

#######################################################################
# build advmates-osm2mates
#######################################################################
if(${BUILD_O2M})
    add_executable(${MATES_O2M} ${O2M_SRCS})
    if(${Qt5Core_FOUND})
      target_link_libraries(${MATES_O2M} ${Qt5Core_LIBRARIES})
    elseif(${QT4_FOUND})
      target_link_libraries(${MATES_O2M} ${QT_LIBRARIES})
    endif(${Qt5Core_FOUND})
    UseModules_target_link_libraries_for_matesutil(${MATES_O2M})
    install(TARGETS ${MATES_O2M} DESTINATION bin)
endif(${BUILD_O2M})

#----------------------------------------------------------------------
# phony targets
#----------------------------------------------------------------------
ProcessCMake_set_clean_target()
ProcessCMake_set_check_syntax_target()

#----------------------------------------------------------------------
# end cmake
#----------------------------------------------------------------------
ProcessCMake_end_cmake()
