########################################################################
# Copyright 2014-2026 ADVENTURE Project
# All Rights Reserved
########################################################################
macro(BuildOptions_set_platform)
  if(NOT DEFINED PLATFORM)
    set(PLATFORM ${CMAKE_SYSTEM_NAME})
  endif()
  string(TOLOWER "${PLATFORM}" PLATFORM)

  if(${PLATFORM} STREQUAL "windows")
    if(${CYGWIN})
      set(PLATFORM "cygwin")
    elseif(${MINGW})
      set(PLATFORM "mingw")
    endif()
  endif()

  message("PLATFORM: ${PLATFORM}")
endmacro()

#======================================================================
macro(BuildOptions_set_build_type)
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "release")
  endif()
  string(TOLOWER "${CMAKE_BUILD_TYPE}" CMAKE_BUILD_TYPE)

  if(${CMAKE_BUILD_TYPE} STREQUAL "winnative"
      AND NOT ${PLATFORM} STREQUAL "cygwin"
      AND NOT ${PLATFORM} STREQUAL "mingw")
    message(WARNING
      "winnative mode is only valid on cygwin or mingw platform")
    set(PLATFORM "mingw")
    set(CMAKE_BUILD_TYPE "release")
  endif()
  
  message("CMAKE_BUILD_TYPE: ${CMAKE_BUILD_TYPE}")
endmacro()
    
#======================================================================
macro(BuildOptions_set_compiler)
  if(NOT DEFINED CMAKE_BUILD_TYPE)
    message(FATAL_ERROR "CMAKE_BUILD_TYPE not defined.")
  endif()
  
  if(${CMAKE_BUILD_TYPE} STREQUAL "winnative"
      AND ${PLATFORM} STREQUAL "cygwin")
    set(CMAKE_C_COMPILER i686-w64-mingw32-gcc)
    set(CMAKE_CXX_COMPILER i686-w64-mingw32-g++)
  else()
    set(CMAKE_C_COMPILER   gcc)
    set(CMAKE_CXX_COMPILER g++)
  endif()

  # use ccache if available
  option(CCACHE_ENABLE "Using ccache" ON)
  if (CCACHE_ENABLE)
    find_program(CCACHE_EXE ccache)
    message("Finding ccache ... ${CCACHE_EXE}")
    if(CCACHE_EXE)
      set_property(GLOBAL PROPERTY RULE_LAUNCH_COMPILE "${CCACHE_EXE}")
    endif()
  endif()
endmacro()

#======================================================================
macro(BuildOptions_set_compile_options)
  if(NOT DEFINED CMAKE_BUILD_TYPE)
    message(FATAL_ERROR "CMAKE_BUILD_TYPE not defined.")
  endif()

  message(STATUS "configuring for ${CMAKE_BUILD_TYPE} ...")

  # check c++11 compiler option
  include(CheckCXXCompilerFlag)
  check_cxx_compiler_flag("-std=c++11" COMPILER_SUPPORTS_CXX11)
  check_cxx_compiler_flag("-std=c++0x" COMPILER_SUPPORTS_CXX0X)

  if(COMPILER_SUPPORTS_CXX11)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -std=c++11")
  elseif(COMPILER_SUPPORTS_CXX0X)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -std=c++0x")
  else()
    message("The compiler ${CMAKE_CXX_COMPILER} has no C++11 support.")
    message("Please use a different C++ compiler.")
  endif()

  # options for release build
  set(CMAKE_C_FLAGS_RELEASE   "-DNDEBUG -O3 -Wno-sign-compare")
  set(CMAKE_CXX_FLAGS_RELEASE "-DNDEBUG -O3 -Wno-sign-compare")

  # options for profile build
  set(CMAKE_C_FLAGS_PROFILE   "-O3 -pg -Wno-sign-compare")
  set(CMAKE_CXX_FLAGS_PROFILE "-O3 -pg -Wno-sign-comapre")

  # options for debug build
  set(CMAKE_C_FLAGS_DEBUG   "-DDEBUG=1 -O0 -g -Wall -Wno-sign-compare")
  set(CMAKE_CXX_FLAGS_DEBUG "-DDEBUG=1 -O0 -g -Wall -Wno-sign-compare")

  # options for windows native application
  set(CMAKE_C_FLAGS_WINNATIVE
    "-O3 -Wno-sign-compare -mwindows -static-libgcc -static")
  set(CMAKE_CXX_FLAGS_WINNATIVE
    "-O3 -Wno-sign-compare -mwindows -static-libgcc -static-libstdc++ -static")
endmacro()

#======================================================================
macro(BuildOptions_set_compile_options_for_windows)
  if(${PLATFORM} STREQUAL "cygwin")
    set(CMAKE_LEGACY_CYGWIN_WIN32 TRUE)

    if(BUILD_MATES_SIM)
      set(CMAKE_C_FLAGS_RELEASE
        "${CMAKE_C_FLAGS_RELEASE} -DUSE_OPENGL32")
      set(CMAKE_CXX_FLAGS_RELEASE
        "${CMAKE_CXX_FLAGS_RELEASE} -DUSE_OPENGL32")
      set(CMAKE_C_FLAGS_DEBUG
        "${CMAKE_C_FLAGS_DEBUG} -DUSE_OPENGL32")
      set(CMAKE_CXX_FLAGS_DEBUG
        "${CMAKE_CXX_FLAGS_DEBUG} -DUSE_OPENGL32")
    endif()

    if(${CMAKE_BUILD_TYPE} STREQUAL "winnative")
      add_definitions("-DUSE_MINGW")
    endif()

  elseif(${PLATFORM} STREQUAL "mingw")
    add_definitions("-DUSE_MINGW")
  endif()

endmacro()
