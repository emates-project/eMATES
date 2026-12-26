# Use a fresh class path on each run, including after branch changes.
string(RANDOM LENGTH 12 suffix)
set(classes "${WORK}/classes-${suffix}")
file(MAKE_DIRECTORY "${classes}")
execute_process(COMMAND "${JAVAC}" -encoding MS932 -sourcepath "${VIEWER}/src"
  -classpath "${classes}" -d "${classes}" "${VIEWER}/test/TimelineTest.java"
  RESULT_VARIABLE result)
if(result EQUAL 0)
  execute_process(COMMAND "${JAVA}" -Djava.awt.headless=true -cp "${classes}"
    jp.ac.u_tokyo.t.q.adventure.mates.io.TimelineTest "${classes}"
    RESULT_VARIABLE result)
endif()
file(REMOVE_RECURSE "${classes}")
if(NOT result EQUAL 0)
  message(FATAL_ERROR "Viewer regression failed (${result})")
endif()
