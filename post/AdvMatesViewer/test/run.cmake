# Use a fresh class path on each run, including after branch changes.
string(RANDOM LENGTH 12 suffix)
set(classes "${WORK}/classes-${suffix}")
file(MAKE_DIRECTORY "${classes}")
execute_process(COMMAND "${JAVAC}" -encoding MS932 -sourcepath "${VIEWER}/src"
  -classpath "${classes}" -d "${classes}" "${VIEWER}/test/TimelineTest.java"
  RESULT_VARIABLE result)
if(result EQUAL 0)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E tar xzf "${VIEWER}/sample/Data1.tar.gz"
    Data1/network.txt Data1/mapPosition.txt Data1/result/nodeShape.txt
    Data1/result/linkShape.txt Data1/result/signalCount.txt
    WORKING_DIRECTORY "${classes}" RESULT_VARIABLE result)
endif()
if(result EQUAL 0)
  execute_process(COMMAND "${JAVA}" -Djava.awt.headless=true -cp "${classes}"
    jp.ac.u_tokyo.t.q.adventure.mates.io.TimelineTest "${classes}"
    WORKING_DIRECTORY "${VIEWER}"
    RESULT_VARIABLE result)
endif()
file(REMOVE_RECURSE "${classes}")
if(NOT result EQUAL 0)
  message(FATAL_ERROR "Viewer regression failed (${result})")
endif()
