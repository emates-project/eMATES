# Use a new class path and temporary input files on each run.
string(RANDOM LENGTH 12 suffix)
set(classes "${WORK}/classes-${suffix}")
set(package jp/ac/u_tokyo/t/q/adventure/mates/mapedit)
file(COPY "${MAPEDIT}/src/${package}/resource" DESTINATION "${classes}/${package}"
  FILES_MATCHING PATTERN "*.properties")
execute_process(COMMAND "${JAVAC}" -encoding UTF-8 -sourcepath "${MAPEDIT}/src"
  -classpath "${classes}" -d "${classes}" "${MAPEDIT}/test/OpenTest.java"
  RESULT_VARIABLE result)
if(result EQUAL 0)
  execute_process(COMMAND "${JAVA}" -Djava.awt.headless=true -cp "${classes}"
    jp.ac.u_tokyo.t.q.adventure.mates.mapedit.OpenTest "${classes}"
    WORKING_DIRECTORY "${MAPEDIT}" RESULT_VARIABLE result)
endif()
file(REMOVE_RECURSE "${classes}")
if(NOT result EQUAL 0)
  message(FATAL_ERROR "Map editor regression failed (${result})")
endif()
