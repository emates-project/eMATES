########################################################################
# Copyright 2014-2026 ADVENTURE Project
# All Rights Reserved
########################################################################
macro(ProcessCMake_start_cmake)
  message("*** ${CMAKE_CURRENT_SOURCE_DIR} ***")
  set(CMAKE_VERBOSE_MAKEFILE TRUE)

  # clear cache of previous cmake
  unset(FM_FLAGS CACHE)
  unset(FM_INCLUDES CACHE)
endmacro()

#======================================================================
macro(ProcessCMake_set_clean_target)
  set(CLEAN_TARGETS
    ${CMAKE_CURRENT_BINARY_DIR}/CMakeCache.txt
    ${CMAKE_CURRENT_BINARY_DIR}/cmake_install.cmake
    )

  set_directory_properties(PROPERTIES
    ADDITIONAL_MAKE_CLEAN_FILES "${CLEAN_TARGETS}"
    )
endmacro()

#======================================================================
macro(ProcessCMake_set_check_syntax_target)
  get_directory_property(FM_INCLUDE_DIRECTORIES INCLUDE_DIRECTORIES)
  foreach(FM_INCLUDE_DIRECTORY ${FM_INCLUDE_DIRECTORIES})
    set(FM_INCLUDES ${FM_INCLUDES} -I${FM_INCLUDE_DIRECTORY})
  endforeach()

  get_directory_property(FM_DEFINITIONS COMPILE_DEFINITIONS)
  set(FM_FLAGS_TMP ${FM_FLAGS_TMP} "-Wno-unknown-pragmas")
  foreach(FM_DEFINITION ${FM_DEFINITIONS})
    set(FM_FLAGS_TMP ${FM_FLAGS_TMP} -D${FM_DEFINITION})
  endforeach()
  if (DEFINED CMAKE_CXX_FLAGS)
    string(REPLACE " " ";" CXX_FLAGS_REP ${CMAKE_CXX_FLAGS})
    set(FM_FLAGS_TMP "${FM_FLAGS_TMP}${CXX_FLAGS_REP}")
  endif()
  
  set(FM_FLAGS ${FM_FLAGS_TMP} CACHE STRING
    "Compile flags for flymake")
  set(FM_INCLUDES ${FM_INCLUDES} CACHE STRING "Includes for flymake")
  
  add_custom_target(check-syntax
    COMMAND ${CMAKE_CXX_COMPILER} ${FM_FLAGS} ${FM_INCLUDES}
    -Wall -Wextra -pedantic -fsyntax-only $(CHK_SOURCES)
    )
endmacro()

#======================================================================
macro(ProcessCMake_set_cppcheck_target)
  get_directory_property(CHK_INCLUDE_DIRECTORIES INCLUDE_DIRECTORIES)
  foreach(CHK_INCLUDE_DIRECTORY ${CHK_INCLUDE_DIRECTORIES})
    set(CHK_INCLUDES ${CHK_INCLUDES} -I${CHK_INCLUDE_DIRECTORY})
  endforeach()

  get_directory_property(CHK_DEFINITIONS COMPILE_DEFINITIONS)
  foreach(CHK_DEFINITION ${CHK_DEFINITIONS})
    set(CHK_FLAGS_TMP ${CHK_FLAGS_TMP} -D${CHK_DEFINITION})
  endforeach()
  if (DEFINED CMAKE_CXX_FLAGS)
    string(REPLACE " " ";" CXX_FLAGS_REP ${CMAKE_CXX_FLAGS})
    set(CHK_FLAGS_TMP "${CHK_FLAGS_TMP}${CXX_FLAGS_REP}")
  endif()

  include(ProcessorCount)
  ProcessorCount(NUM_PROCESSORS)
    
  set(CHK_FLAGS ${CHK_FLAGS_TMP} CACHE STRING
    "Compile flags for cppcheck")

  add_custom_target(cppcheck
    COMMAND cppcheck
    -j${NUM_PROCESSORS} --enable=warning,style
    --force --language=c++ *.cpp *.hpp *.c *.h
    2>CPPCHECK.log
    )
endmacro()

#======================================================================
macro(ProcessCMake_end_cmake)
  # clear cache for next execution
  unset(PROJECT_ROOT_DIR CACHE)
  unset(PLATFORM CACHE)
  unset(CMAKE_BUILD_TYPE CACHE)
  unset(INSTALL_DIR CACHE)
endmacro()

