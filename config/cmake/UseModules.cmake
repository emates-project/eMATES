########################################################################
# Copyright 2014-2026 ADVENTURE Project
# All Rights Reserved
########################################################################
macro(UseModules_target_link_libraries_for_mates TARGET)
  if(NOT DEFINED MATES_LIBRARY_DIR)
    message(FATAL_ERROR "MATES_LIBRARY_DIR not defined.")
  endif()
  if(NOT DEFINED LIBMATES)
    message(FATAL_ERROR "LIBMATES not defined.")
  endif()

  add_dependencies(${TARGET} ${LIBMATES})
  target_link_libraries(${TARGET}
    ${LIBMATES}
    )
endmacro()

#######################################################################
macro(UseModules_target_link_libraries_for_matesgl TARGET)
  if(NOT DEFINED MATES_LIBRARY_DIR)
    message(FATAL_ERROR "MATES_LIBRARY_DIR not defined.")
  endif()
  if(NOT DEFINED LIBMATESGL)
    message(FATAL_ERROR "LIBMATESGL not defined.")
  endif()

  add_dependencies(${TARGET} ${LIBMATES})
  target_link_libraries(${TARGET}
    ${LIBMATESGL}
    )
endmacro()

######################################################################
macro(UseModules_target_link_libraries_for_matesutil TARGET)
  if(NOT DEFINED MATESUTIL_LIBRARY_DIR)
    message(FATAL_ERROR "MATESUTIL_LIBRARY_DIR not defined.")
  endif()
  if(NOT DEFINED LIBMATESUTIL)
    message(FATAL_ERROR "LIBMATESUTIL not defined.")
  endif()

  add_dependencies(${TARGET} ${LIBMATESUTIL})
  target_link_libraries(${TARGET}
    ${LIBMATESUTIL}
    )
endmacro()

#######################################################################
macro(UseModules_target_link_libraries_for_xsadd TARGET)
  if(NOT DEFINED XSADD_LIBRARY_DIR)
    message(FATAL_ERROR "XSADD_LIBRARY_DIR not defined.")
  endif()
  if(NOT DEFINED LIBXSADD)
    message(FATAL_ERROR "LIBXSADD not defined.")
  endif()

  add_dependencies(${TARGET} ${LIBXSADD})
  target_link_libraries(${TARGET}
    ${LIBXSADD}
    )
endmacro()

#######################################################################
macro(UseModules_find_packages_for_autogl)
  if(NOT DEFINED PLATFORM)
    message(FATAL_ERROR "PLATFORM not defined.")
  endif()

  set(USE_AUTOGL TRUE)
  if(${PLATFORM} STREQUAL "linux")
    #******************************************************************
    # for PLATFORM Linux
    #
    # OpenGL
    # The following variables will be defined:
    #   OPENGL_FOUND
    #   OPENGL_INCLUDE_DIR
    #   OPENGL_LIBRARIES
    set(OpenGL_GL_PREFERENCE GLVND)
    find_package(OpenGL)
    message("Finding OpenGL ... ${OPENGL_FOUND}")
    if(NOT OPENGL_FOUND)
      set(USE_AUTOGL FALSE)
    endif()

    # GTK2
    # The following variables will be defined:
    #   GTK2_FOUND
    #   GTK2_INCLUDE_DIRS
    #   GTK2_LIBRARIES
    find_package(GTK2)
    message("Finding GTK2 ... ${GTK2_FOUND}")
    if(NOT GTK2_FOUND)
      set(USE_AUTOGL FALSE)
    endif()
    
    # X11
    # The folloing variables will be defined:
    #   X11_FOUND
    #   X11_INCLUDE_DIR
    #   X11_LIBRARIES
    find_package(X11)
    message("Finding X11 ... ${X11_FOUND}")
    if(NOT X11_FOUND)
      set(USE_AUTOGL FALSE)
    endif()

  elseif(${PLATFORM} STREQUAL "unix")
    #******************************************************************
    # for PLATFORM Unix 
    # ... but not tested enough
    #
    # OpenGL
    # The following variables will be defined:
    #   OPENGL_FOUND
    #   OPENGL_INCLUDE_DIR
    #   OPENGL_LIBRARIES
    find_package(OpenGL)
    message("Finding OpenGL ... ${OPENGL_FOUND}")
    if(NOT OPENGL_FOUND)
      set(USE_AUTOGL FALSE)
    endif()
    
    # Motif
    # The folloing variables will be defined:
    #   MOTIF_FOUND
    #   MOTIF_INCLUDE_DIR
    #   MOTIF_LIBRARIES
    find_package(Motif)
    message("Finding Motif ... ${MOTIF_FOUND}")
    if(NOT MOTIF_FOUND)
      set(USE_AUTOGL FALSE)
    endif()
    
    # X11
    # The folloing variables will be defined:
    #   X11_FOUND
    #   X11_INCLUDE_DIR
    #   X11_LIBRARIES
    find_package(X11)
    message("Finding X11 ... ${X11_FOUND}")
    if(NOT X11_FOUND)
      set(USE_AUTOGL FALSE)
    endif()

  elseif(${PLATFORM} STREQUAL "darwin")
    #******************************************************************
    # for PLATFORM Darwin (OSX)
    # ... but not tested at all
    #
    # OpenGL
    # The following variables will be defined:
    #   OPENGL_FOUND
    #   OPENGL_INCLUDE_DIR
    #   OPENGL_LIBRARIES
    find_package(OpenGL)
    message("Finding OpenGL ... ${OPENGL_FOUND}")
    if(OPENGL_FOUND)
    else()
      set(USE_AUTOGL FALSE)
    endif()

    # GLUT
    # The following variables will be defined:
    #   GLUT_FOUND
    #   GLUT_INCLUDE_DIR
    #   GLUT_LIBRARIES
    find_package(GLUT)
    message("Finding glut ... ${GLUT_FOUND}")
    if(GLUT_FOUND)
    else()
      set(USE_AUTOGL FALSE)
    endif()

    # GTK2
    # The following variables will be defined:
    #   GTK2_FOUND
    #   GTK2_INCLUDE_DIRS
    #   GTK2_LIBRARIES
    find_package(GTK2)
    message("Finding GTK2 ... ${GTK2_FOUND}")
    if(GTK2_FOUND)
      include_directories(${GTK2_INCLUDE_DIRS})
    else()
      set(USE_AUTOGL FALSE)
    endif()

    # X11
    # The following variables will be defined:
    #   X11_FOUND
    #   X11_INCLUDE_DIR
    #   X11_LIBRARY_DIR
    #   X11_LIBRARIES
    find_package(X11)
    message("Finding X11 ... ${X11_FOUND}")
    if(X11_FOUND)
      include_directories(${X11_INCLUDE_DIR})
      link_directories(${X11_LIBRARY_DIR})
    else()
      set(USE_AUTOGL FALSE)
    endif()

  elseif(${PLATFORM} STREQUAL "cygwin")
    #******************************************************************
    # for PLATFORM Cygwin on Windows
    #
    set(CMAKE_LEGACY_CYGWIN_WIN32 TRUE)
    set(CMAKE_C_FLAGS_RELEASE
      "${CMAKE_C_FLAGS_RELEASE} -DUSE_OPENGL32")
    set(CMAKE_CXX_FLAGS_RELEASE
      "${CMAKE_CXX_FLAGS_RELEASE} -DUSE_OPENGL32")
    set(CMAKE_C_FLAGS_DEBUG
      "${CMAKE_C_FLAGS_DEBUG} -DUSE_OPENGL32")
    set(CMAKE_CXX_FLAGS_DEBUG
      "${CMAKE_CXX_FLAGS_DEBUG} -DUSE_OPENGL32")
    
    if(${CMAKE_BUILD_TYPE} STREQUAL "winnative")
      add_definitions("-DUSE_MINGW")
    endif()
    
  elseif(${PLATFORM} STREQUAL "mingw")
    #******************************************************************
    # for PLATFORM MinGW on Windows
    # ... but not tested enough
    
    # OpenGL
    find_package(OpenGL)
    message("Finding OpenGL ... ${OPENGL_FOUND}")

    add_definitions("-DUSE_MINGW")
    
  elseif(${PLATFORM} STREQUAL "software")
    #******************************************************************
    # for PLATFORM software emulation, off-line rendering
    
    # nothing to do
    
  endif()
endmacro()

#======================================================================
macro(UseModules_includes_for_autogl)
  if(NOT DEFINED PLATFORM)
    message(FATAL_ERROR "PLATFORM not defined.")
  endif()

  if(${PLATFORM} STREQUAL "linux")
    include_directories(
      ${OPENGL_INCLUDE_DIR}
      ${GTK2_INCLUDE_DIRS}
      ${X11_INCLUDE_DIR}
      )

  elseif(${PLATFORM} STREQUAL "unix")
    include_directories(
      ${OPENGL_INCLUDE_DIR}
      ${MOTIF_INCLUDE_DIR}
      ${X11_INCLUDE_DIR}
      )

  elseif(${PLATFORM} STREQUAL "darwin")
    include_directories(
      ${GTK2_INCLUDE_DIRS}
      ${X11_INCLUDE_DIR}
      )

  elseif(${PLATFORM} STREQUAL "cygwin")
    set(CMAKE_C_FLAGS_RELEASE
      "${CMAKE_C_FLAGS_RELEASE} -DUSE_OPENGL32")
    set(CMAKE_C_FLAGS_DEBUG
      "${CMAKE_C_FLAGS_DEBUG} -DUSE_OPENGL32")

  elseif(${PLATFORM} STREQUAL "mingw")
    # nothing to do

  elseif(${PLATFORM} STREQUAL "software")
    # nothing to do

  endif()
endmacro()

#======================================================================
macro(UseModules_target_link_libraries_for_autogl TARGET)
  if(NOT DEFINED PLATFORM)
    message(FATAL_ERROR "PLATFORM not defined.")
  endif()
  if(NOT DEFINED AUTOGL_LIBRARY_DIR)
    message(FATAL_ERROR "AUTOGL_LIBRARY_DIR not defined.")
  endif()
  if(NOT DEFINED LIBAUTOGL)
    message(FATAL_ERROR "LIBAUTOGL not defined.")
  endif()

  add_dependencies(${TARGET} ${LIBAUTOGL})
  target_link_libraries(${TARGET}
    ${LIBAUTOGL}
    )
  
  if(${PLATFORM} STREQUAL "linux")
    target_link_libraries(${TARGET}
      ${OPENGL_LIBRARIES}
      ${GTK2_LIBRARIES}
      ${X11_LIBRARIES}
      )

  elseif(${PLATFORM} STREQUAL "unix")
    target_link_libraries(${TARGET}
      ${OPENGL_LIBRARIES}
      ${MOTIF_LIBRARIES}
      ${X11_Xt_LIB}
      ${X11_Xmu_LIB}
      ${X11_Xext_LIB}
      ${X11_SM_LIB}
      ${X11_ICE_LIB}
      GLw
      )

  elseif(${PLATFORM} STREQUAL "darwin")
    set(EXTRA_LIBS GL X11 GLU glut)
    target_link_libraries(${TARGET}
      ${GTK2_LIBRARIES}
      ${EXTRA_LIBS}
      )

  elseif(${PLATFORM} STREQUAL "cygwin")
    target_link_libraries(${TARGET}
      glu32
      opengl32
      user32
      gdi32
      )

  elseif(${PLATFORM} STREQUAL "mingw")
    target_link_libraries(${TARGET}
      glu32
      opengl32
      user32
      gdi32
      )

  elseif(${PLATFORM} STREQUAL "software")
    # nothing to do

  endif()
endmacro()

#######################################################################
macro(UseModules_find_packages_for_zlib) 
  find_package(ZLIB)
  message("Finding zlib ... ${ZLIB_FOUND}")
  if(ZLIB_FOUND)
    add_definitions("-DUSE_ZLIB")
  endif(ZLIB_FOUND)
endmacro()

#======================================================================
macro(UseModules_includes_for_zlib)
  if(ZLIB_FOUND)
    include_directories(${ZLIB_INCLUDE_DIRS})
  endif()
endmacro()

#======================================================================
macro(UseModules_target_link_libraries_for_zlib TARGET)
  if(ZLIB_FOUND)
    target_link_libraries(${TARGET}
      ${ZLIB_LIBRARIES}
      )
  endif()
endmacro()

#######################################################################
macro(UseModules_find_packages_for_openmp)
  if(USE_OPENMP)
    find_package(OpenMP)
    message("Finding OpenMP ... ${OPENMP_FOUND}")
    if(OPENMP_FOUND)
      set(CMAKE_C_FLAGS
        "${CMAKE_C_FLAGS} ${OpenMP_C_FLAGS}")
      set(CMAKE_CXX_FLAGS
        "${CMAKE_CXX_FLAGS} ${OpenMP_CXX_FLAGS}")
    endif()
  endif()
endmacro()

#######################################################################
macro(UseModules_find_packages_for_opencv)
  if(NOT DEFINED PLATFORM)
    message(FATAL_ERROR "PLATFORM not defined.")
  endif()

  if (${CMAKE_BUILD_TYPE} STREQUAL "winnative")
    remove_definitions("-DUSE_OPENCV")
  else()
    # The following variables will be defined:
    #   OpenCV_FOUND
    #   OpenCV_INCLUDE_DIRS
    #   OpenCV_LIBS
    find_package(OpenCV 4.0.0 QUIET)
    message("Finding OpenCV4 ... ${OpenCV_FOUND}")
    if(OpenCV_FOUND)
      set(USE_OPENCV ON)
      add_definitions("-DUSE_OPENCV")    
    else()
      find_package(OpenCV QUIET)
      message("Finding OpenCV ... ${OpenCV_FOUND}")
      if(OpenCV_FOUND)
        set(USE_OPENCV ON)
        add_definitions("-DUSE_OPENCV")
      endif()
    endif()
  endif()
endmacro()

#======================================================================
macro(UseModules_includes_for_opencv)
  if(OpenCV_FOUND)
    include_directories(${OpenCV_INCLUDE_DIRS})
  endif()
endmacro()

#======================================================================
macro(UseModules_target_link_libraries_for_opencv TARGET)
  if(OpenCV_FOUND)
    target_link_libraries(${TARGET}
      ${OpenCV_LIBS}
      )
  endif()
endmacro()

#######################################################################
macro(UseModules_find_packages_for_doxygen)
  # The following variables will be defined:
  #   DOXYGEN_FOUND
  #   DOXYGEN_DOT_FOUND
  #   DOXYGEN_EXECUTABLE
  find_package(Doxygen)
  message("Finding doxygen ... ${DOXYGEN_FOUND}")
endmacro()

#======================================================================
