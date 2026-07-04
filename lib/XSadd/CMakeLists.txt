#----------------------------------------------------------------------
#
# XORSHIFT-ADD(xsadd) : a pseudorandom number generator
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

# compile options
message("configuring for ${CMAKE_BUILD_TYPE} ...")
set(CMAKE_C_FLAGS_RELEASE
  "-O3 -Wno-sign-compare -std=c99"
  )
set(CMAKE_C_FLAGS_WINNATIVE
  "-O3 -Wno-sign-compare -mwindows -static-libgcc -std=c99"
  )
set(CMAKE_C_FLAGS_DEBUG
  "-DDEBUG=1 -O0 -g -Wall -Wno-sign-compare -std=c99"
  )

#----------------------------------------------------------------------
# set path
include(${CMAKE_CONFIG_DIR}/SetPaths.cmake)
include(${CMAKE_CONFIG_DIR}/UseModules.cmake)

# set LIBXSADD
SetPaths_set_xsadd_dirs()

#----------------------------------------------------------------------
# build static library
set(XSADD_HDRS
  xsadd.h
  )

set(XSADD_SRCS
  xsadd.c
  )

add_library(${LIBXSADD}
  STATIC
  ${XSADD_SRCS}
  )

#----------------------------------------------------------------------
# build test program
set(XSADD_TEST_EXEC "test_xsadd")
set(XSADD_TEST_SRCS
  test_xsadd.c
  )

add_executable(${XSADD_TEST_EXEC}
  ${XSADD_TEST_SRCS}
  )
UseModules_target_link_libraries_for_xsadd(${XSADD_TEST_EXEC})

#----------------------------------------------------------------------
# phony targets
ProcessCMake_set_clean_target()

#----------------------------------------------------------------------
# end cmake
ProcessCMake_end_cmake()
