########################################################################
# Copyright 2014-2026 ADVENTURE Project
# All Rights Reserved
########################################################################
macro(SetPaths_set_install_dir)
  if(NOT DEFINED INSTALL_DIR)
    set(CMAKE_INSTALL_PREFIX "$ENV{HOME}/ADVENTURE")
  else()
    set(CMAKE_INSTALL_PREFIX "${INSTALL_DIR}")
  endif()
  set(INSTALL_DIR "${CMAKE_INSTALL_PREFIX}")
  message("CMAKE_INSTALL_PREFIX: ${CMAKE_INSTALL_PREFIX}")
endmacro()

#======================================================================
macro(SetPaths_set_mates)
  set(LIBMATES "mates")
endmacro()

#======================================================================
macro(SetPaths_set_matesgl)
  set(LIBMATESGL "matesgl")
endmacro()

#======================================================================
macro(SetPaths_set_mates_dirs)
  if(NOT DEFINED PROJECT_ROOT_DIR)
    message(FATAL_ERROR "PROJECT_ROOT_DIR not defined.")
  endif()

  set(MATES_HEADER_DIR  "${PROJECT_ROOT_DIR}/solver")
  set(MATES_LIBRARY_DIR "${PROJECT_ROOT_DIR}/solver")
  SetPaths_set_mates()
  SetPaths_set_matesgl()
  
  include_directories(${MATES_HEADER_DIR})
  link_directories(${MATES_LIBRARY_DIR})
endmacro()

#======================================================================
macro(SetPaths_set_matesutil)
  set(LIBMATESUTIL "matesutil")
endmacro()

#======================================================================
macro(SetPaths_set_matesutil_dirs)
  if(NOT DEFINED PROJECT_ROOT_DIR)
    message(FATAL_ERROR "PROJECT_ROOT_DIR not defined.")
  endif()

  set(MATESUTIL_HEADER_DIR  "${PROJECT_ROOT_DIR}/lib/matesutil")
  set(MATESUTIL_LIBRARY_DIR "${PROJECT_ROOT_DIR}/lib/matesutil")
  SetPaths_set_matesutil()
  
  include_directories(${MATESUTIL_HEADER_DIR})
  link_directories(${MATESUTIL_LIBRARY_DIR})
endmacro()

#======================================================================
macro(SetPaths_set_autogl)
  set(LIBAUTOGL "autogl")
endmacro()

#======================================================================
macro(SetPaths_set_autogl_dirs)
  if(NOT DEFINED PROJECT_ROOT_DIR)
    message(FATAL_ERROR "PROJECT_ROOT_DIR not defined.")
  endif()

  set(AUTOGL_HEADER_DIR  "${PROJECT_ROOT_DIR}/lib/autogl")
  set(AUTOGL_LIBRARY_DIR "${PROJECT_ROOT_DIR}/lib/autogl")
  SetPaths_set_autogl()

  include_directories(${AUTOGL_HEADER_DIR})
  link_directories(${AUTOGL_LIBRARY_DIR})
endmacro()

#======================================================================
macro(SetPaths_set_xsadd)
  set(LIBXSADD "xsadd")
endmacro()

#======================================================================
macro(SetPaths_set_xsadd_dirs)
  if(NOT DEFINED PROJECT_ROOT_DIR)
    message(FATAL_ERROR "PROJECT_ROOT_DIR not defined.")
  endif()

  set(XSADD_HEADER_DIR  "${PROJECT_ROOT_DIR}/lib/XSadd")
  set(XSADD_LIBRARY_DIR "${PROJECT_ROOT_DIR}/lib/XSadd")
  SetPaths_set_xsadd()

  include_directories(${XSADD_HEADER_DIR})
  link_directories(${XSADD_LIBRARY_DIR})
endmacro()

#======================================================================
macro(SetPaths_set_mt19937)
  set(LIBMT19937 "mt19937")
endmacro()

#======================================================================
macro(SetPaths_set_mt19937_dirs)
  if(NOT DEFINED PROJECT_ROOT_DIR)
    message(FATAL_ERROR "PROJECT_ROOT_DIR not defined.")
  endif()

  set(MT19937_HEADER_DIR  "${PROJECT_ROOT_DIR}/lib/mt19937")
  set(MT19937_LIBRARY_DIR "${PROJECT_ROOT_DIR}/lib/mt19937")
  SetPaths_set_mt19937()

  include_directories(${MT19937_HEADER_DIR})
  link_directories(${MT19937_LIBRARY_DIR})
endmacro()
