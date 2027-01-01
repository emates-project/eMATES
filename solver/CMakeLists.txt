########################################################################
# Copyright 2014-2026 ADVENTURE Project
# All Rights Reserved
########################################################################
cmake_minimum_required(VERSION 3.5)
project(AdvMates_core)
set(PROJECT_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(CMAKE_CONFIG_DIR "${PROJECT_ROOT_DIR}/config/cmake")

#add_compile_options(-fsanitize=address)
#add_link_options(-fsanitize=address)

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

# make advmates-calc (default: true)
set(BUILD_MATES_CALC TRUE)

# make advmates-sim (default: true)
set(BUILD_MATES_SIM TRUE)
if(${PLATFORM} STREQUAL "novis")
  set(BUILD_MATES_SIM FALSE)
endif()

# using OpenMP (default: true w/o Cygwin, MinGW)
option(USE_OPENMP "Using OpenMP" ON)
if(${PLATFORM} STREQUAL "cygwin"
    OR ${PLATFORM} STREQUAL "mingw")
  set(USE_OPENMP OFF)
endif()

# additional build options for windows
BuildOptions_set_compile_options_for_windows()

#----------------------------------------------------------------------
# set path
#----------------------------------------------------------------------
include(${CMAKE_CONFIG_DIR}/SetPaths.cmake)

# set MATESUTL_(HEADER|LIBRARY)_DIR and LIBMATESUTL
SetPaths_set_matesutil_dirs()

# set AUTOGL_(HEADER|LIBRARY)_DIR and LIBAUTOGL
SetPaths_set_autogl_dirs()

# set XSADD_(HEADER|LIBRARY)_DIR and LIBXSADD
SetPaths_set_xsadd_dirs()

# install directory
SetPaths_set_install_dir()

#----------------------------------------------------------------------
# find packages
#----------------------------------------------------------------------
include(${CMAKE_CONFIG_DIR}/UseModules.cmake)

# zlib
#if(NOT ${CMAKE_BUILD_TYPE} STREQUAL "winnative")
  UseModules_find_packages_for_zlib()
  UseModules_includes_for_zlib()
#endif()

# OpenMP
if(NOT ${CMAKE_BUILD_TYPE} STREQUAL "winnative")
  UseModules_find_packages_for_openmp()
endif()

if(BUILD_MATES_SIM)
  # AutoGL
  # UseModules_includes_for_autogl() is called in autogl/CMaleLists.txt
  UseModules_find_packages_for_autogl()
  # OpenCV
  if(NOT ${CMAKE_BUILD_TYPE} STREQUAL "winnative")
    UseModules_find_packages_for_opencv()
    UseModules_includes_for_opencv()
  endif()
endif()

#######################################################################
# simulation settings
#######################################################################

# set bidirectional traffic rule
# - which side of two-way roads does a car drive on?
# (default: left)
if(NOT DEFINED BIDIRECTIONAL_TRAFFIC_RULE)
  set(BIDIRECTIONAL_TRTAFFIC_RULE "left")
else()
  string(TOLOWER "${BIDIRECTIONAL_TRAFFIC_RULE}"
    BIDIRECTIONAL_TRAFFIC_RULE)
  if (NOT ${BIDIRECTIONAL_TRAFFIC_RULE} STREQUAL "right")
    set(BIDIRECTIONAL_TRAFFIC_RULE "left")
  else()
    add_definitions("-DRIGHT_HAND_TRAFFIC")
  endif()
endif()

# whether to include vehicles
# (default: ON(yes))
option(INCLUDE_VEHICLES
  "Define INCLUDE_VEHICLES macro" ON)
if(INCLUDE_VEHICLES)
  add_definitions("-DINCLUDE_VEHICLES")
endif()

# whether to include trams
# (default: OFF(no))
option(INCLUDE_TRAMS
  "Define INCLUDE_TRAMS macro" OFF)
if(INCLUDE_TRAMS)
  add_definitions("-DINCLUDE_TRAMS")
endif()

# whether to include pedestrians
# (default: OFF(no))
option(INCLUDE_PEDESTRIANS
  "Define INCLUDE_PEDESTRIANS macro" OFF)
if(INCLUDE_PEDESTRIANS)
  add_definitions("-DINCLUDE_PEDESTRIANS")
endif()

# whether to generate vehicles with the speed of 0 [km/h]
# (defaultlt: ON(yes))
option(GENERATE_VEHICLE_VELOCITY_ZERO
  "Define GENERATE_VEHICLE_VELOCITY_ZERO macro" ON)
if(GENERATE_VEHICLE_VELOCITY_ZERO)
  add_definitions("-DGENERATE_VEHICLE_VELOCITY_ZERO")
endif()

# whether to permit only one connected network
# (default: ON(yes))
option(UNIQUE_NETWORK
  "Define UNIQUE_NETWORK macro" ON)
if(UNIQUE_NETWORK)
  add_definitions("-DUNIQUE_NETWORK")
endif()

# whether to model branch lanes as polylines
# (default: OFF(no))
option(POLYLINE_BRANCH_LANE
  "Define POLYLINE_BRANCH_LANE" OFF)
if(POLYLINE_BRANCH_LANE)
  add_definitions("-DPOLYLINE_BRANCH_LANE")
endif()

# whether to measure calculation time for function groups
# (default: OFF(no))
option(MEASURE_TIME
  "Define MEASURE_TIME macro" ON)
if(MEASURE_TIME)
  add_definitions("-DMEASURE_TIME")
endif()

# whether to enable logger
# (default: OFF(no))
option(ENABLE_LOGGER
  "Define ENABLE_LOGGER macro" OFF)
if(ENABLE_LOGGER)
  add_definitions("-DENABLE_LOGGER")
endif()

#######################################################################
# source
#######################################################################
set(MATES_COMMON_SRCS
  AppMates.cpp
  Blinker.cpp
  Border.cpp
  Clocker.cpp
  ClockerManager.cpp
  ConvoyMonitor.cpp
  CustomMessage.cpp
  GeneratingTable.cpp
  GVInitializer.cpp
  GVManager.cpp
  FileManager.cpp
  InflowMonitor.cpp
  Intersection.cpp
  Lane.cpp
  LaneBundle.cpp
  LaneInIntersection.cpp
  LaneInSection.cpp
  LaneQueue.cpp
  LinkFlowRecord.cpp
  LinkFlowMonitor.cpp
  LocalLaneRouter.cpp
  LoggerManager.cpp
  ManagerBase.cpp
  ManagerPool.cpp
  ObjectManager.cpp
  ODNode.cpp
  ODNodeGroup.cpp
  RandomNumberGenerator.cpp
  RelativeDirectionTable.cpp
  RoadMap.cpp
  Route.cpp
  RouteObservation.cpp
  RouteCache.cpp
  RouteCacheContainer.cpp
  RouteCacheFormat.cpp
  RouteKeyBase.cpp
  RouteKeyHierarchy.cpp
  RouterAStar.cpp
  RouterAStarHierarchy.cpp
  RouterBase.cpp
  RouterDijkstra.cpp
  RouterManager.cpp
  RoutingLink.cpp
  RoutingNetwork.cpp
  RoutingNode.cpp
  RoutingProbability.cpp
  RoutingRecorder.cpp
  ScheduleItemBase.cpp
  ScheduleManager.cpp
  Section.cpp
  Signal.cpp
  SignalAspect.cpp
  SignalCycle.cpp
  SignalSplit.cpp
  Simulator.cpp
  SpeedLimitItem.cpp
  SubIntersection.cpp
  SubLaneBundle.cpp
  SubSection.cpp
  TrafficCounter.cpp
  TrafficCounterComponent.cpp
  Vehicle.cpp
  VehicleActor.cpp
  VehicleBehavior.cpp
  VehicleBodyProperty.cpp
  VehicleDecision.cpp
  VehicleDeterminer.cpp
  VehicleGenerator.cpp
  VehicleGlobalRoute.cpp
  VehicleLaneChangeActor.cpp
  VehicleLaneChangeDeterminer.cpp
  VehicleLaneChangePerceiver.cpp
  VehicleLocalRoute.cpp
  VehicleLocation.cpp
  VehicleRestriction.cpp
  VehiclePerceiver.cpp
  VehicleScene.cpp
  VehicleTypeManager.cpp
  VirtualLeader.cpp
  io/ConvoyMonitorBuilder.cpp
  io/ConvoyMonitorWriter.cpp
  io/CSIntervalWriter.cpp
  io/GVReader.cpp
  io/InflowMonitorBuilder.cpp
  io/InflowMonitorWriter.cpp
  io/IntersectionBuildDirector.cpp
  io/IntersectionBuilder.cpp
  io/IntersectionBuilder_Border.cpp
  io/IntersectionBuilder_Lane.cpp
  io/IntersectionBuilder_RDTable.cpp
  io/IntersectionBuilder_RoadwayVertex.cpp
  io/IntersectionBuilder_Subsection.cpp
  io/IntersectionBuilder_Vertex.cpp
  io/IntersectionPropertyReader.cpp
  io/LaneBundleBuildDirector.cpp
  io/LaneBundleBuilder.cpp
  io/LinkFlowMonitorBuilder.cpp
  io/LinkFlowMonitorWriter.cpp
  io/Logger.cpp
  io/MonitorInput.cpp
  io/ODNodeBuilder.cpp
  io/RoadMapBuilder.cpp
  io/RoadMapShapeWriter.cpp
  io/RouteCacheReader.cpp
  io/RouteCacheWriter.cpp
  io/RoutingNetworkBuilder.cpp
  io/SectionBuildDirector.cpp
  io/SectionBuilder.cpp
  io/SectionBuilder_Lane.cpp
  io/SectionBuilder_Subsection.cpp
  io/SectionBuilder_Vertex.cpp
  io/SectionPropertyReader.cpp
  io/SignalBuilder.cpp
  io/SignalTimeSeriesWriter.cpp
  io/TrafficCounterBuilder.cpp
  io/TrafficCounterWriter.cpp
  io/VehicleTimeSeriesWriter.cpp
  io/VehicleGeneratorBuilder.cpp
  io/StopCauseWriter.cpp
  io/VehicleTripWriter.cpp
  io/VehicleTypeBuilder.cpp
  io/VehicleTypeWriter.cpp
  ped/InflowPedestrianMonitor.cpp
  ped/InflowPedestrianMonitorBuilder.cpp
  ped/InflowPedestrianMonitorWriter.cpp
  ped/IntersectionPedExt.cpp
  ped/LanePedExt.cpp
  ped/ObjectManagerPedExt.cpp
  ped/Pedestrian.cpp
  ped/PedestrianActor.cpp
  ped/PedestrianBehavior.cpp
  ped/PedestrianBodyProperty.cpp
  ped/PedestrianDeterminer.cpp
  ped/PedestrianGenerator.cpp
  ped/PedestrianGeneratorBuilder.cpp
  ped/PedestrianLocation.cpp
  ped/PedestrianPerceiver.cpp
  ped/PedestrianScene.cpp
  ped/PedestrianTimeSeriesWriter.cpp
  ped/SimulatorPedExt.cpp
  ped/VehiclePedExt.cpp
  ped/Zebra.cpp
  ped/ZebraODEdge.cpp
  tram/BorderTram.cpp
  tram/IntersectionBuilderTramExt.cpp
  tram/IntersectionTramExt.cpp
  tram/ObjectManager.cpp
  tram/ODNodeBuilderTramExt.cpp
  tram/ODNodeTramExt.cpp
  tram/SectionBuilderTramExt.cpp
  tram/SectionTramExt.cpp
  tram/TramLaneInIntersection.cpp
  tram/TramLaneInSection.cpp
  tram/TramRoute.cpp
  tram/TramRouteManager.cpp
  tram/VehicleTram.cpp

  # EV-related [EV]
  EVDrivetrain.cpp
  EVExternalCS.cpp
  VehicleEV.cpp
  VehicleEVRouting.cpp
  VehicleEVPlanning.cpp
  EVRouteSearch.cpp
  VehicleEVActor.cpp
  Charger.cpp
  CSNodeBase.cpp
  CSNodeFast.cpp
  CSNodeNormal.cpp
  io/CSNodeFastBuilder.cpp
  io/CSNodeNormalBuilder.cpp
)

set(MATES_CALC_SRCS
  AppCalc.cpp
)

set(MATES_SIM_SRCS
  AppSim.cpp
  Clocker.cpp
  ClockerManager.cpp
  ped/DrawerForPedestrian.cpp
  ped/GuiPedestrianView.cpp
  vis/BgImage.cpp
  vis/DrawerForIntersection.cpp
  vis/DrawerForLane.cpp
  vis/DrawerForMonitor.cpp
  vis/DrawerForRouting.cpp
  vis/DrawerForSection.cpp
  vis/DrawerForSignal.cpp
  vis/DrawerForSubLaneBundle.cpp
  vis/DrawerForVehicle.cpp
  vis/GLColor.cpp
  vis/GuiBackgroundView.cpp
  vis/GuiMapView.cpp
  vis/GuiObjectSearch.cpp
  vis/GuiRoutingTest.cpp
  vis/GuiSimulationControl.cpp
  vis/GuiViewControl.cpp
  vis/GuiVehicleGeneration.cpp
  vis/GuiVehicleView.cpp
  vis/Visualizer.cpp
  vis/autogl_mates.c
  CSNodeBase.cpp # NOTE 入れないとリンカがエラーになる?
)

#######################################################################
# build libraries
#######################################################################
SetPaths_set_mates()

add_library(${LIBMATES}
  STATIC
  ${MATES_COMMON_SRCS}
  )

add_executable(routing-probability-test EXCLUDE_FROM_ALL
  test/routing_probability.cpp
  )
target_link_libraries(routing-probability-test ${LIBMATES})

add_executable(vehicle-restriction-test EXCLUDE_FROM_ALL
  test/vehicle_restriction.cpp
  )
target_link_libraries(vehicle-restriction-test ${LIBMATES})
UseModules_target_link_libraries_for_matesutil(vehicle-restriction-test)
UseModules_target_link_libraries_for_xsadd(vehicle-restriction-test)
UseModules_target_link_libraries_for_zlib(vehicle-restriction-test)

add_executable(horizontal-expansion-test EXCLUDE_FROM_ALL
  test/horizontal_expansion.cpp
  )
target_link_libraries(horizontal-expansion-test ${LIBMATES})
UseModules_target_link_libraries_for_matesutil(horizontal-expansion-test)
UseModules_target_link_libraries_for_xsadd(horizontal-expansion-test)
UseModules_target_link_libraries_for_zlib(horizontal-expansion-test)

find_package(Threads REQUIRED)
add_executable(cache-approach-test EXCLUDE_FROM_ALL
  test/cache_approach.cpp
  )
target_link_libraries(cache-approach-test ${LIBMATES} Threads::Threads)
UseModules_target_link_libraries_for_matesutil(cache-approach-test)
UseModules_target_link_libraries_for_xsadd(cache-approach-test)
UseModules_target_link_libraries_for_zlib(cache-approach-test)

add_executable(charging-test EXCLUDE_FROM_ALL test/charging.cpp)
target_link_libraries(charging-test ${LIBMATES})
UseModules_target_link_libraries_for_matesutil(charging-test)
UseModules_target_link_libraries_for_xsadd(charging-test)
UseModules_target_link_libraries_for_zlib(charging-test)

SetPaths_set_matesgl()

if(BUILD_MATES_SIM)
  add_library(${LIBMATESGL}
    STATIC
    ${MATES_SIM_SRCS}
    )
endif()

#######################################################################
# build advmates-calc
#######################################################################
set(MATES_CALC "advmates-calc")
set(MATES_CALC_MAIN_SRC mainCalc.cpp)
if(BUILD_MATES_CALC)
  add_executable(${MATES_CALC}
    ${MATES_CALC_SRCS}
    ${MATES_CALC_MAIN_SRC}
    )
  target_link_libraries(
    ${MATES_CALC}
    ${LIBMATES}
    m
    )
  UseModules_target_link_libraries_for_matesutil(${MATES_CALC})
  UseModules_target_link_libraries_for_xsadd(${MATES_CALC})
  UseModules_target_link_libraries_for_zlib(${MATES_CALC})
  install(TARGETS ${MATES_CALC} DESTINATION bin)

  add_executable(strict-routing-driver EXCLUDE_FROM_ALL
    ${MATES_CALC_SRCS} test/strict_routing_driver.cpp)
  target_link_libraries(strict-routing-driver ${LIBMATES} m)
  UseModules_target_link_libraries_for_matesutil(strict-routing-driver)
  UseModules_target_link_libraries_for_xsadd(strict-routing-driver)
  UseModules_target_link_libraries_for_zlib(strict-routing-driver)

  if(BUILD_TESTING)
    find_package(PythonInterp 3.7 REQUIRED)
    add_executable(od-weight-test test/od_weight.cpp)
    add_test(NAME od-weight COMMAND od-weight-test)
    set_tests_properties(od-weight PROPERTIES LABELS "short" TIMEOUT 30)

    function(add_road_test name)
      string(REPLACE "-" "_" source "${name}")
      add_executable(${name}-test test/${source}.cpp)
      target_link_libraries(${name}-test ${LIBMATES})
      UseModules_target_link_libraries_for_matesutil(${name}-test)
      UseModules_target_link_libraries_for_xsadd(${name}-test)
      UseModules_target_link_libraries_for_zlib(${name}-test)
      add_test(NAME ${name} COMMAND ${name}-test)
      set_tests_properties(${name} PROPERTIES LABELS "short;network" TIMEOUT 30)
    endfunction()
    add_road_test(intersection-lifetime)
    add_road_test(build-director)
    add_road_test(network-lookup)
    add_road_test(section-branches)
    add_test(NAME network-references
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/network_references.py"
              $<TARGET_FILE:advmates-calc> -v)
    set_tests_properties(network-references PROPERTIES LABELS "short;network" TIMEOUT 90)

    add_executable(counter-step-driver ${MATES_CALC_SRCS} test/counter_step_driver.cpp)
    target_link_libraries(counter-step-driver ${LIBMATES} m)
    UseModules_target_link_libraries_for_matesutil(counter-step-driver)
    UseModules_target_link_libraries_for_xsadd(counter-step-driver)
    UseModules_target_link_libraries_for_zlib(counter-step-driver)
    add_test(NAME counter-boundary COMMAND counter-step-driver --check-stops)
    add_test(NAME counter-multiple-crossings COMMAND counter-step-driver --check-crossings)
    set_tests_properties(counter-boundary counter-multiple-crossings PROPERTIES LABELS "short" TIMEOUT 30)
    add_test(NAME batch-status
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/batch_status.py"
              $<TARGET_FILE:advmates-calc> $<TARGET_FILE:strict-routing-driver> BatchStatus)
    set_tests_properties(batch-status PROPERTIES LABELS "short" TIMEOUT 90)
    add_test(NAME run-info
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/run_info.py"
              $<TARGET_FILE:advmates-calc> $<TARGET_FILE:strict-routing-driver>)
    set_tests_properties(run-info PROPERTIES LABELS "short" TIMEOUT 120)
    add_test(NAME section-geometry
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/section_geometry.py"
              $<TARGET_FILE:advmates-calc> -v)
    set_tests_properties(section-geometry PROPERTIES LABELS "short;network" TIMEOUT 90)
    foreach(scenario IN ITEMS traffic_counter input_validation signal_input isolated_station monitor_duplicates od_selection)
      string(REPLACE "_" "-" test_name "${scenario}")
      set(extra_driver)
      if(scenario STREQUAL "traffic_counter")
        set(extra_driver $<TARGET_FILE:counter-step-driver>)
      endif()
      add_test(NAME ${test_name}
        COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/${scenario}.py"
                $<TARGET_FILE:advmates-calc> ${extra_driver} -v)
      set_tests_properties(${test_name} PROPERTIES LABELS "short" TIMEOUT 180)
    endforeach()
    set_tests_properties(isolated-station PROPERTIES TIMEOUT 240)
    add_test(NAME thread-settings
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/thread_settings.py"
              $<TARGET_FILE:advmates-calc> $<BOOL:${OPENMP_FOUND}>)
    set_tests_properties(thread-settings PROPERTIES LABELS "short" TIMEOUT 90)
    add_test(NAME manual-samples
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/manual_samples.py"
              $<TARGET_FILE:advmates-calc> "${INCLUDE_TRAMS}" "${INCLUDE_PEDESTRIANS}")
    set_tests_properties(manual-samples PROPERTIES LABELS "manual;examples" TIMEOUT 300)
    add_test(NAME manual-ev
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/manual_ev.py"
              $<TARGET_FILE:advmates-calc>)
    set_tests_properties(manual-ev PROPERTIES LABELS "manual;examples;charging" TIMEOUT 120)
    foreach(reference IN ITEMS inputs settings cli links outputs)
      add_test(NAME manual-${reference}
        COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/manual_${reference}.py")
      set_tests_properties(manual-${reference} PROPERTIES LABELS "manual" TIMEOUT 30)
    endforeach()
    add_executable(signal-aspect-test test/signal_aspect.cpp SignalAspect.cpp)
    UseModules_target_link_libraries_for_matesutil(signal-aspect-test)
    add_test(NAME signal-aspect COMMAND signal-aspect-test)
    add_test(NAME signal-aspect-negative COMMAND signal-aspect-test -1)
    add_test(NAME signal-aspect-upper COMMAND signal-aspect-test 3)
    set_tests_properties(signal-aspect-negative signal-aspect-upper PROPERTIES WILL_FAIL TRUE)
    set_tests_properties(signal-aspect signal-aspect-negative signal-aspect-upper
      PROPERTIES LABELS "short;signal" TIMEOUT 30)

    add_executable(print-streams-test test/print_streams.cpp)
    target_link_libraries(print-streams-test ${LIBMATES})
    UseModules_target_link_libraries_for_matesutil(print-streams-test)
    UseModules_target_link_libraries_for_xsadd(print-streams-test)
    UseModules_target_link_libraries_for_zlib(print-streams-test)
    add_test(NAME routing-link-output COMMAND print-streams-test)
    add_test(NAME routing-link-diagnostic
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/routing_link_error.py"
              $<TARGET_FILE:print-streams-test>)
    add_test(NAME settings-signal-output COMMAND print-streams-test settings-signal)
    set_tests_properties(routing-link-output routing-link-diagnostic settings-signal-output
      PROPERTIES LABELS "short;output" TIMEOUT 30)

    add_executable(ev-energy-test test/ev_energy.cpp)
    target_link_libraries(ev-energy-test ${LIBMATES})
    UseModules_target_link_libraries_for_matesutil(ev-energy-test)
    UseModules_target_link_libraries_for_xsadd(ev-energy-test)
    UseModules_target_link_libraries_for_zlib(ev-energy-test)
    add_test(NAME ev-energy COMMAND ev-energy-test)
    set_tests_properties(ev-energy PROPERTIES LABELS "short;charging;energy" TIMEOUT 30)

    add_test(NAME generation-schedule
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/generation_schedule.py"
              $<TARGET_FILE:advmates-calc>)
    set_tests_properties(generation-schedule PROPERTIES LABELS "short;generation" TIMEOUT 240)

    add_test(NAME intersection-files
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/intersection_files.py"
              $<TARGET_FILE:advmates-calc> -v)
    set_tests_properties(intersection-files PROPERTIES LABELS "short;network" TIMEOUT 60)

    add_executable(generation-statistics-test test/generation_statistics.cpp)
    target_link_libraries(generation-statistics-test ${LIBMATES})
    UseModules_target_link_libraries_for_matesutil(generation-statistics-test)
    UseModules_target_link_libraries_for_xsadd(generation-statistics-test)
    UseModules_target_link_libraries_for_zlib(generation-statistics-test)
    add_test(NAME generation-statistics COMMAND generation-statistics-test)
    set_tests_properties(generation-statistics PROPERTIES LABELS "statistics;generation" TIMEOUT 60)

    add_executable(lane-interruptions-test test/lane_interruptions.cpp)
    target_link_libraries(lane-interruptions-test ${LIBMATES})
    UseModules_target_link_libraries_for_matesutil(lane-interruptions-test)
    UseModules_target_link_libraries_for_xsadd(lane-interruptions-test)
    UseModules_target_link_libraries_for_zlib(lane-interruptions-test)
    add_test(NAME lane-interruptions COMMAND lane-interruptions-test)
    set_tests_properties(lane-interruptions PROPERTIES LABELS "short;routing" TIMEOUT 30)

    add_executable(lane-preference-test test/lane_preference.cpp)
    target_link_libraries(lane-preference-test ${LIBMATES})
    UseModules_target_link_libraries_for_matesutil(lane-preference-test)
    UseModules_target_link_libraries_for_xsadd(lane-preference-test)
    UseModules_target_link_libraries_for_zlib(lane-preference-test)
    add_test(NAME lane-preference COMMAND lane-preference-test)
    set_tests_properties(lane-preference PROPERTIES LABELS "short;routing" TIMEOUT 30)

    add_executable(lane-vehicles-test test/lane_vehicles.cpp)
    target_link_libraries(lane-vehicles-test ${LIBMATES})
    UseModules_target_link_libraries_for_matesutil(lane-vehicles-test)
    UseModules_target_link_libraries_for_xsadd(lane-vehicles-test)
    UseModules_target_link_libraries_for_zlib(lane-vehicles-test)
    add_test(NAME lane-vehicles COMMAND lane-vehicles-test)
    set_tests_properties(lane-vehicles PROPERTIES LABELS "short;routing" TIMEOUT 30)

    add_executable(side-intervals-test test/side_intervals.cpp)
    target_link_libraries(side-intervals-test ${LIBMATES})
    UseModules_target_link_libraries_for_matesutil(side-intervals-test)
    UseModules_target_link_libraries_for_xsadd(side-intervals-test)
    UseModules_target_link_libraries_for_zlib(side-intervals-test)
    add_test(NAME side-intervals COMMAND side-intervals-test)
    set_tests_properties(side-intervals PROPERTIES LABELS "short;routing" TIMEOUT 30)

    add_test(NAME lane-lookahead
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/lane_preparation.py"
              $<TARGET_FILE:advmates-calc> --case lookahead)
    set_tests_properties(lane-lookahead PROPERTIES LABELS "short;routing" TIMEOUT 120)

    function(add_solver_scenario name)
      string(REPLACE "-" "_" script "${name}")
      add_executable(${name}-driver ${MATES_CALC_SRCS} test/${script}_driver.cpp)
      target_link_libraries(${name}-driver ${LIBMATES} m)
      UseModules_target_link_libraries_for_matesutil(${name}-driver)
      UseModules_target_link_libraries_for_xsadd(${name}-driver)
      UseModules_target_link_libraries_for_zlib(${name}-driver)
      add_test(NAME ${name}
        COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/${script}.py"
                $<TARGET_FILE:${name}-driver>)
    endfunction()
    add_solver_scenario(auto-sidewalk)
    set_tests_properties(auto-sidewalk PROPERTIES LABELS "short;network" TIMEOUT 90)
    add_solver_scenario(speed-limits)
    add_solver_scenario(origin-exclusion)
    set_tests_properties(origin-exclusion PROPERTIES LABELS "short;generation" TIMEOUT 90)
    add_solver_scenario(lane-traversals)
    set_tests_properties(lane-traversals PROPERTIES LABELS "short;traffic;routing" TIMEOUT 120)
    add_solver_scenario(astar-reset)
    set_tests_properties(astar-reset PROPERTIES LABELS "short;routing" TIMEOUT 90)
    set_tests_properties(speed-limits PROPERTIES LABELS "short;routing" TIMEOUT 240)
    add_solver_scenario(unintended-terminal)
    add_solver_scenario(local-rerouting)
    set_tests_properties(local-rerouting PROPERTIES LABELS "short;routing" TIMEOUT 120)
    add_test(NAME route-deviation
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/unintended_terminal.py"
              $<TARGET_FILE:unintended-terminal-driver> DeviationTest)
    add_test(NAME terminal-branch
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/unintended_terminal.py"
              $<TARGET_FILE:advmates-calc> NaturalBranch)
    set_tests_properties(unintended-terminal terminal-branch route-deviation
      PROPERTIES LABELS "short;routing" TIMEOUT 240)
    add_solver_scenario(lane-boundary)
    set_tests_properties(lane-boundary PROPERTIES LABELS "short;routing" TIMEOUT 240)
    add_solver_scenario(traffic-integrity)
    set_tests_properties(traffic-integrity PROPERTIES LABELS "short;traffic" TIMEOUT 120)
    add_test(NAME junction-entry
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/junction_entry.py"
              $<TARGET_FILE:traffic-integrity-driver>)
    set_tests_properties(junction-entry PROPERTIES LABELS "short;traffic" TIMEOUT 180)
    add_test(NAME driver-headway
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/headway_variation.py"
              $<TARGET_FILE:traffic-integrity-driver>)
    set_tests_properties(driver-headway PROPERTIES LABELS "short;traffic" TIMEOUT 180)
    add_test(NAME turn-discharge
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/turn_discharge.py"
              $<TARGET_FILE:traffic-integrity-driver>)
    set_tests_properties(turn-discharge PROPERTIES LABELS "short;traffic" TIMEOUT 180)
    # 交通特性は実測値を保存し、計測の整合性だけを検査する。
    # Record traffic measurements. Only structural invariants gate these tests.
    function(add_traffic_benchmark name target)
      string(REPLACE "-" "_" script "${name}")
      add_test(NAME ${name}-benchmark
        COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/${script}_benchmark.py"
                $<TARGET_FILE:${target}> --output "${CMAKE_CURRENT_BINARY_DIR}/${name}-benchmark.json")
      set_tests_properties(${name}-benchmark PROPERTIES LABELS "traffic;measurement" TIMEOUT 300)
    endfunction()
    add_traffic_benchmark(lane-turn advmates-calc)
    set_property(TEST lane-turn-benchmark APPEND PROPERTY LABELS short routing)
    add_traffic_benchmark(lmrs advmates-calc)
    set_tests_properties(lmrs-benchmark PROPERTIES LABELS "manual;traffic;measurement")
    add_traffic_benchmark(flow traffic-integrity-driver)
    add_traffic_benchmark(network advmates-calc)
    add_traffic_benchmark(right-turn advmates-calc)
    add_traffic_benchmark(interaction traffic-integrity-driver)
    add_traffic_benchmark(merge traffic-integrity-driver)
    # 斜め合流の回帰条件はPRでも検査する。
    # The oblique merge also checks a regression on pull requests.
    set_property(TEST merge-benchmark APPEND PROPERTY LABELS short)
    add_traffic_benchmark(yellow traffic-integrity-driver)

    add_test(NAME lane-horizon
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/lane_horizon.py"
              $<TARGET_FILE:advmates-calc>)
    set_tests_properties(lane-horizon PROPERTIES LABELS "short;routing" TIMEOUT 180)
    add_solver_scenario(station-flow)
    add_solver_scenario(charging-routes)
    add_solver_scenario(charging-schedule)
    set_tests_properties(charging-schedule PROPERTIES LABELS "short;charging" TIMEOUT 120)
    add_test(NAME proactive-charging
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/proactive_charging.py"
              $<TARGET_FILE:advmates-calc>)
    set_tests_properties(proactive-charging PROPERTIES LABELS "short;charging" TIMEOUT 120)
    # Only the benchmark recompiles the three measured files with counters.
    # ベンチマークだけカウンタ付きの探索処理を使う。
    add_solver_scenario(cs-benchmark)
    target_sources(cs-benchmark-driver PRIVATE VehicleEV.cpp RouterBase.cpp RouterAStar.cpp)
    target_compile_definitions(cs-benchmark-driver PRIVATE EMATES_CS_BENCHMARK)
    set_tests_properties(cs-benchmark PROPERTIES LABELS "short;charging;performance" TIMEOUT 240)
    add_solver_scenario(ev-wltc)
    set_tests_properties(ev-wltc PROPERTIES LABELS "short;charging;energy" TIMEOUT 60)
    add_test(NAME ev-downhill
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/ev_downhill.py"
              $<TARGET_FILE:advmates-calc>)
    set_tests_properties(ev-downhill PROPERTIES LABELS "short;energy" TIMEOUT 120)
    add_test(NAME charging-feasibility
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/charging_feasibility.py"
              $<TARGET_FILE:advmates-calc> ChargingFeasibilityTest)
    add_test(NAME charging-feasibility-alternatives
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/charging_feasibility.py"
              $<TARGET_FILE:advmates-calc> ChargingAlternativesTest)
    add_test(NAME charging-failure-isolation
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/charging_feasibility.py"
              $<TARGET_FILE:advmates-calc> ChargingFailureIsolationTest)
    set_tests_properties(charging-feasibility charging-feasibility-alternatives charging-failure-isolation
      PROPERTIES LABELS "short;charging;energy" TIMEOUT 240)
    add_solver_scenario(routing-ranks)
    add_test(NAME station-access
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/station_access.py"
              $<TARGET_FILE:advmates-calc> StationAccessTest)
    add_test(NAME station-policy
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/station_access.py"
              $<TARGET_FILE:advmates-calc> StationPolicyTest)
    add_test(NAME station-boundaries
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/station_boundaries.py"
              $<TARGET_FILE:station-flow-driver>)
    add_test(NAME terminal-section
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/terminal_section.py"
              $<TARGET_FILE:advmates-calc>)
    add_test(NAME station-detour
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/station_detour.py"
              $<TARGET_FILE:station-flow-driver>)
    add_test(NAME station-passage
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/station_passage.py"
              $<TARGET_FILE:advmates-calc>)
    add_solver_scenario(charging-timeline)

    set_target_properties(charging-test strict-routing-driver PROPERTIES EXCLUDE_FROM_ALL FALSE)
    add_test(NAME charging-estimates COMMAND charging-test)
    add_executable(charging-logit-test test/charging_logit.cpp)
    add_test(NAME charging-logit COMMAND charging-logit-test)
    add_test(NAME charging-choice
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/charging_choice.py"
        $<TARGET_FILE:${MATES_CALC}>)
    set_tests_properties(charging-logit charging-choice PROPERTIES LABELS "short;charging" TIMEOUT 180)
    add_test(NAME ev-charging-actions
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/ev_charging_actions.py"
        $<TARGET_FILE:${MATES_CALC}>)
    set_tests_properties(ev-charging-actions PROPERTIES LABELS "short;charging" TIMEOUT 180)
    add_test(NAME charging-visits
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/charging_visits.py"
        $<TARGET_FILE:${MATES_CALC}>)
    set_tests_properties(charging-visits PROPERTIES LABELS "short;charging" TIMEOUT 300)
    foreach(kind normal fast)
      add_test(NAME ${kind}-charging
        COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/${kind}_charging.py"
                $<TARGET_FILE:advmates-calc>)
      set_tests_properties(${kind}-charging PROPERTIES LABELS "short;charging;energy" TIMEOUT 240)
    endforeach()
    add_test(NAME charging-costs
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/strict_routing.py"
              $<TARGET_FILE:advmates-calc>
              StrictRoutingTest.test_published_station_wait
              StrictRoutingTest.test_station_time_weights
              StrictRoutingTest.test_legacy_and_explicit_wait_weights)
    set_tests_properties(station-flow station-passage station-detour charging-routes
      charging-timeline charging-estimates charging-costs terminal-section station-boundaries
      station-access station-policy routing-ranks
      PROPERTIES LABELS "short;charging" TIMEOUT 240)

    add_executable(charging-concurrency-test test/charging_concurrency.cpp)
    target_link_libraries(charging-concurrency-test ${LIBMATES} Threads::Threads)
    UseModules_target_link_libraries_for_matesutil(charging-concurrency-test)
    UseModules_target_link_libraries_for_xsadd(charging-concurrency-test)
    UseModules_target_link_libraries_for_zlib(charging-concurrency-test)
    add_test(NAME charging-concurrency COMMAND charging-concurrency-test)
    set_tests_properties(charging-concurrency PROPERTIES LABELS "short;charging" TIMEOUT 60)

    add_executable(site-power-test test/site_power.cpp)
    target_link_libraries(site-power-test ${LIBMATES} Threads::Threads)
    UseModules_target_link_libraries_for_matesutil(site-power-test)
    UseModules_target_link_libraries_for_xsadd(site-power-test)
    UseModules_target_link_libraries_for_zlib(site-power-test)
    add_test(NAME site-power COMMAND site-power-test)
    set_tests_properties(site-power PROPERTIES LABELS "short;charging" TIMEOUT 60)

    add_executable(astar-queue-test test/astar_queue.cpp)
    target_link_libraries(astar-queue-test ${LIBMATES})
    UseModules_target_link_libraries_for_matesutil(astar-queue-test)
    UseModules_target_link_libraries_for_xsadd(astar-queue-test)
    UseModules_target_link_libraries_for_zlib(astar-queue-test)
    add_test(NAME astar-queue COMMAND astar-queue-test)
    add_executable(dijkstra-queue-test test/dijkstra_queue.cpp)
    target_link_libraries(dijkstra-queue-test ${LIBMATES})
    UseModules_target_link_libraries_for_matesutil(dijkstra-queue-test)
    UseModules_target_link_libraries_for_xsadd(dijkstra-queue-test)
    UseModules_target_link_libraries_for_zlib(dijkstra-queue-test)
    add_test(NAME dijkstra-queue COMMAND dijkstra-queue-test)
    foreach(unit IN ITEMS horizontal-expansion routing-probability vehicle-restriction cache-approach)
      set_target_properties(${unit}-test PROPERTIES EXCLUDE_FROM_ALL FALSE)
      add_test(NAME ${unit} COMMAND ${unit}-test)
      set_tests_properties(${unit} PROPERTIES LABELS "short;routing" TIMEOUT 60)
    endforeach()
    foreach(scenario IN ITEMS routing_probability vehicle_restriction route_observation
                              base_rank goal_approach cache_approach)
      string(REPLACE "_" "-" test_name "${scenario}")
      add_test(NAME ${test_name}-scenario
        COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/${scenario}.py"
                $<TARGET_FILE:advmates-calc> -v)
      set_tests_properties(${test_name}-scenario PROPERTIES LABELS "short;routing" TIMEOUT 240)
    endforeach()
    add_test(NAME strict-routing
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/strict_routing.py"
              $<TARGET_FILE:advmates-calc> -v
              StrictRoutingTest.test_both_branches_blocked
              StrictRoutingTest.test_initial_section_waypoint_and_destination
              StrictRoutingTest.test_legal_paths
              StrictRoutingTest.test_cache_restrictions_and_preservation
              StrictRoutingTest.test_two_vehicles_at_time_limit
              StrictRoutingTest.test_batch_without_observation_or_trips
              StrictRoutingTest.test_local_candidates
              StrictRoutingTest.test_charging_station_exit
              StrictRoutingTest.test_moving_vehicle)
    set_tests_properties(strict-routing PROPERTIES LABELS "short;routing" TIMEOUT 240)
    if(NOT CMAKE_VERSION VERSION_LESS 3.14)
      add_test(NAME routing-inventory
        COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/check_routing_suite.py"
                "${CMAKE_CTEST_COMMAND}" "$<CONFIG>")
      set_tests_properties(routing-inventory PROPERTIES LABELS "short;routing" TIMEOUT 30)
    endif()
    add_test(NAME preferred-rank
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/strict_routing.py"
              $<TARGET_FILE:advmates-calc> StrictRoutingTest.test_preferred_network_rank)
    add_test(NAME cache-network
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/cache_network.py"
              $<TARGET_FILE:advmates-calc>)
    set_tests_properties(cache-network PROPERTIES LABELS "short;routing" TIMEOUT 240)
    set_tests_properties(astar-queue dijkstra-queue preferred-rank
      PROPERTIES LABELS "short;routing" TIMEOUT 60)

    add_executable(link-flow-test test/link_flow.cpp)
    target_link_libraries(link-flow-test ${LIBMATES})
    UseModules_target_link_libraries_for_matesutil(link-flow-test)
    UseModules_target_link_libraries_for_xsadd(link-flow-test)
    UseModules_target_link_libraries_for_zlib(link-flow-test)
    add_test(NAME link-flow COMMAND link-flow-test)
    set_tests_properties(link-flow PROPERTIES LABELS "short;routing" TIMEOUT 60)

    add_test(NAME lane-passages
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/lane_passages.py"
              $<TARGET_FILE:advmates-calc>)
    set_tests_properties(lane-passages PROPERTIES LABELS "short;manual;traffic;measurement" TIMEOUT 60)

    add_executable(lane-queue-test test/lane_queue.cpp)
    target_link_libraries(lane-queue-test ${LIBMATES})
    UseModules_target_link_libraries_for_matesutil(lane-queue-test)
    UseModules_target_link_libraries_for_xsadd(lane-queue-test)
    UseModules_target_link_libraries_for_zlib(lane-queue-test)
    add_test(NAME lane-queue COMMAND lane-queue-test)
    set_tests_properties(lane-queue PROPERTIES LABELS "short;traffic;measurement" TIMEOUT 60)
  endif()
endif()

#######################################################################
# build advmates-sim
#######################################################################
set(MATES_SIM "advmates-sim")
set(MATES_SIM_MAIN_SRC  mainSim.cpp)
if(BUILD_MATES_SIM)
  add_executable(${MATES_SIM}
    ${MATES_SIM_MAIN_SRC}
  )
  target_link_libraries(
    ${MATES_SIM}
    ${LIBMATES}
    ${LIBMATESGL}
    m
  )
  UseModules_target_link_libraries_for_matesutil(${MATES_SIM})
  UseModules_target_link_libraries_for_xsadd(${MATES_SIM})
  UseModules_target_link_libraries_for_autogl(${MATES_SIM})
  UseModules_target_link_libraries_for_zlib(${MATES_SIM})
  UseModules_target_link_libraries_for_opencv(${MATES_SIM})
  install(TARGETS ${MATES_SIM} DESTINATION bin)
  if(BUILD_TESTING AND BUILD_MATES_CALC AND "${PLATFORM}" STREQUAL "software")
    add_executable(lane-inspection-driver test/lane_inspection.cpp)
    target_link_libraries(lane-inspection-driver ${LIBMATES} ${LIBMATESGL} m)
    UseModules_target_link_libraries_for_matesutil(lane-inspection-driver)
    UseModules_target_link_libraries_for_xsadd(lane-inspection-driver)
    UseModules_target_link_libraries_for_autogl(lane-inspection-driver)
    UseModules_target_link_libraries_for_zlib(lane-inspection-driver)
    UseModules_target_link_libraries_for_opencv(lane-inspection-driver)
    add_test(NAME lane-inspection
      COMMAND "${PYTHON_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/batch_status.py"
              $<TARGET_FILE:lane-inspection-driver> LaneInspection)
    set_tests_properties(lane-inspection PROPERTIES LABELS "short;gui" TIMEOUT 30)
  endif()
endif()

#----------------------------------------------------------------------
# phony targets
#----------------------------------------------------------------------
ProcessCMake_set_clean_target()
ProcessCMake_set_check_syntax_target()
ProcessCMake_set_cppcheck_target()

#----------------------------------------------------------------------
# for doxygen
#----------------------------------------------------------------------
set(MATES_DOXYGEN_DIR  "${CMAKE_CURRENT_SOURCE_DIR}/../doc/doxygen")

UseModules_find_packages_for_doxygen()
if(DOXYGEN_FOUND)
  message(${DOXYGEN_EXECUTABLE})
  if(DOXYGEN_DOT_FOUND)
    set(MATES_DOXYGEN_CONF_FULL_JA
      "${MATES_DOXYGEN_DIR}/config/advmates-dox-full-ja"
      )
    set(MATES_DOXYGEN_CONF_FULL_EN
      "${MATES_DOXYGEN_DIR}/config/advmates-dox-full-en"
      )
  else()
    set(MATES_DOXYGEN_CONF_FULL_JA
      "${MATES_DOXYGEN_DIR}/config/advmates-dox-min-ja"
      )
    set(MATES_DOXYGEN_CONF_FULL_EN
      "${MATES_DOXYGEN_DIR}/config/advmates-dox-min-en"
      )
  endif()
  set(MATES_DOXYGEN_CONF_JA
    "${MATES_DOXYGEN_DIR}/config/advmates-dox-min-ja"
    )
  set(MATES_DOXYGEN_CONF_EN
    "${MATES_DOXYGEN_DIR}/config/advmates-dox-min-en"
    )
  add_custom_target(dox-full-ja
    COMMAND ${DOXYGEN_EXECUTABLE} ${MATES_DOXYGEN_CONF_FULL_JA}
    WORKING_DIRECTORY ${MATES_DOXYGEN_DIR}
    )
  add_custom_target(dox-full-en
    COMMAND ${DOXYGEN_EXECUTABLE} ${MATES_DOXYGEN_CONF_FULL_EN}
    WORKING_DIRECTORY ${MATES_DOXYGEN_DIR}
    )
  add_custom_target(dox-ja
    COMMAND ${DOXYGEN_EXECUTABLE} ${MATES_DOXYGEN_CONF_JA}
    WORKING_DIRECTORY ${MATES_DOXYGEN_DIR}
    )
  add_custom_target(dox-en
    COMMAND ${DOXYGEN_EXECUTABLE} ${MATES_DOXYGEN_CONF_EN}
    WORKING_DIRECTORY ${MATES_DOXYGEN_DIR}
    )
endif()

#----------------------------------------------------------------------
# print status
#----------------------------------------------------------------------
message("cmake status ...")
message("USE_OPENMP                     : ${USE_OPENMP}")
message("USE_OPENCV                     : ${USE_OPENCV}")
message("BIDIRECTIONAL_TRAFFIC_RULE     : ${BIDIRECTIONAL_TRAFFIC_RULE}")
message("INCLUDE_VEHICLES               : ${INCLUDE_VEHICLES}")
message("INCLUDE_TRAMS                  : ${INCLUDE_TRAMS}")
message("INCLUDE_PEDESTRIANS            : ${INCLUDE_PEDESTRIANS}")
message("GENERATE_VEHICLE_VELOCITY_ZERO : ${GENERATE_VEHICLE_VELOCITY_ZERO}")
message("UNIQUE_NETWORK                 : ${UNIQUE_NETWORK}")
message("POLYLINE_BRANCH_LANE           : ${POLYLINE_BRANCH_LANE}")
message("MEASURE_TIME                   : ${MEASURE_TIME}")
message("ENABLE_LOGGER                  : ${ENABLE_LOGGER}")
message("FM_FLAGS    : ${FM_FLAGS}")
message("FM_INCLUDES : ${FM_INCLUDES}")

#----------------------------------------------------------------------
# end cmake
#----------------------------------------------------------------------
ProcessCMake_end_cmake()
