########################################################################### 
# Copyright (C) 2002-2014 Shinobu Yoshimura, University of Tokyo,         #
# the Japan Society for the Promotion of Science (JSPS)                   #
# All Rights Reserved                                                     #
########################################################################### 
#----------------------------------------------------------------------
#
# ADV_AutoGL : a simple graphics & GUI library 
#              for making your own viewer
# (pronounced as "O-te-ga-lu")
#
#----------------------------------------------------------------------
cmake_minimum_required(VERSION 3.5)
set(PROJECT_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(CMAKE_CONFIG_DIR "${PROJECT_ROOT_DIR}/config/cmake")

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
# set CMAKE_(C|CXX)_COMPILER
BuildOptions_set_compiler()
# set_CMAKE_(C|CXX)_FLAGS_$CMAKE_BUILD_TYPE
BuildOptions_set_compile_options()

#----------------------------------------------------------------------
# set path
include(${CMAKE_CONFIG_DIR}/SetPaths.cmake)

# set LIBAUTOGL
SetPaths_set_autogl()

#----------------------------------------------------------------------
# find packages
include(${CMAKE_CONFIG_DIR}/UseModules.cmake)

UseModules_find_packages_for_autogl()
UseModules_includes_for_autogl()

#----------------------------------------------------------------------
# build static library
set(AUTOGL_HDRS
  autogl_os.h
  autogl_math.h
  autogl_uims.h
  autogl_graphics.h
  autogl_gui.h
  autogl_cui.h
  autogl_utility.h
  autogl_contour.h
  autogl_vislow.h
  autogl_visualization.h
  autogl_utility2d.h
  autogl_utility3d.h
  autogl.h 
  )

set(AUTOGL_SRCS
  autogl_os.c
  autogl_math.c
  autogl_uims.c
  autogl_graphics.c
  autogl_gui.c
  autogl_callback.c
  autogl_cui.c
  autogl_utility.c
  autogl_contour.c
  autogl_vislow.c
  autogl_visualization.c
  autogl_utility2d.c
  autogl_utility3d.c
)

if(${PLATFORM} STREQUAL "linux")
  set(AUTOGL_SRCS
    ${AUTOGL_SRCS}
    autogl_graphics_opengl.c
    autogl_gui_gtk_glx.c
    )
elseif(${PLATFORM} STREQUAL "unix")
  set(AUTOGL_SRCS
    ${AUTOGL_SRCS}
    autogl_graphics_opengl.c
    autogl_gui_motif.c
    )
elseif(${PLATFORM} STREQUAL "darwin")
  set(AUTOGL_SRCS
    ${AUTOGL_SRCS}
    autogl_graphics_opengl.c
    autogl_gui_gtk_glx.c
    )
elseif(${PLATFORM} STREQUAL "cygwin")
  set(AUTOGL_SRCS
    ${AUTOGL_SRCS}
    autogl_graphics_opengl.c
    autogl_gui_windows.c
    )
elseif(${PLATFORM} STREQUAL "mingw")
  set(AUTOGL_SRCS
    ${AUTOGL_SRCS}
    autogl_graphics_opengl.c
    autogl_gui_windows.c
    )
elseif(${PLATFORM} STREQUAL "software")
  set(AUTOGL_SRCS
    ${AUTOGL_SRCS}
    autogl_graphics_software.c
    autogl_gui_software.c
    )
endif()

#----------------------------------------------------------------------
# build library
if(USE_AUTOGL)
  add_library(${LIBAUTOGL}
    STATIC
    ${AUTOGL_SRCS}
    )
endif()

#----------------------------------------------------------------------
# phony targets
ProcessCMake_set_clean_target()
ProcessCMake_set_check_syntax_target()

#----------------------------------------------------------------------
# print status
message("cmake status ...")
message("FM_FLAGS    : ${FM_FLAGS}")
message("FM_INCLUDES : ${FM_INCLUDES}")

#----------------------------------------------------------------------
# end cmake
ProcessCMake_end_cmake()
