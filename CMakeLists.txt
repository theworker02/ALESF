cmake_minimum_required(VERSION 3.20)
project(CivicSentinel VERSION 1.0.0 LANGUAGES CXX)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
add_library(civic_sentinel
  src/core/simulation.cpp
  src/core/response.cpp
  src/core/coordination.cpp
  src/core/patrol.cpp
  src/core/scene.cpp
  src/core/pedestrian_contact.cpp
  src/core/roadside.cpp
  src/core/road_scene.cpp
  src/core/community.cpp
  src/core/scene_work.cpp
  src/core/case_follow_up.cpp
  src/core/continuity.cpp
  src/core/public_service.cpp
  src/core/proceedings.cpp
  src/core/custody_procedure.cpp
  src/core/exhibits.cpp
  src/core/officer_safety.cpp
  src/core/conduct.cpp
  src/core/panic.cpp
  src/core/personnel.cpp
  src/core/internal_affairs.cpp
  src/core/discipline.cpp
  src/core/complaints.cpp
  src/core/footage.cpp
  src/core/camera_audits.cpp
  src/core/stop_review.cpp
  src/core/stop_history.cpp
  src/core/traffic_remedies.cpp
  src/core/traffic_court.cpp
  src/core/civilian_relief.cpp
  src/core/city_cameras.cpp
  src/core/stolen_vehicles.cpp
  src/core/vehicle_follow.cpp
  src/core/foot_pursuit.cpp
  src/core/witness_visits.cpp
  src/core/officer_shift.cpp
  src/runtime/stop_director.cpp
  src/runtime/routine_stop.cpp
  src/runtime/pedestrian_stop.cpp
  src/runtime/arm_pose.cpp
  src/runtime/action_runtime.cpp
  src/assets/asset_registry.cpp
  src/audio/voice_synthesis.cpp
  src/integration/project_integration.cpp
  src/composition/profiles.cpp
  src/composition/scenarios.cpp
  src/policy/encounter_governance.cpp)
add_library(CivicSentinel::civic_sentinel ALIAS civic_sentinel)
option(ALESF_WITH_OZZ "Embed ozz-animation runtime" ON)
if(ALESF_WITH_OZZ)
  file(GLOB_RECURSE ozz_sources CONFIGURE_DEPENDS third_party/ozz/src/*.cc)
  add_library(alesf_ozz OBJECT ${ozz_sources})
  set_target_properties(alesf_ozz PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_compile_features(alesf_ozz PRIVATE cxx_std_17)
  target_include_directories(alesf_ozz PRIVATE third_party/ozz/include third_party/ozz/src)
  target_include_directories(civic_sentinel SYSTEM PRIVATE third_party/ozz/include)
  target_sources(civic_sentinel PRIVATE $<TARGET_OBJECTS:alesf_ozz> src/runtime/officer_sim.cpp)
  target_compile_definitions(civic_sentinel PUBLIC ALESF_WITH_OZZ=1)
  install(FILES third_party/ozz/LICENSE.md DESTINATION share/licenses/ozz)
  install(DIRECTORY assets/field_motion DESTINATION share/alesf)
endif()
target_compile_features(civic_sentinel PUBLIC cxx_std_20)
target_include_directories(civic_sentinel PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_options(civic_sentinel PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive-> $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>)

install(TARGETS civic_sentinel EXPORT CivicSentinelTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT CivicSentinelTargets NAMESPACE CivicSentinel:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CivicSentinel)
configure_package_config_file(cmake/CivicSentinelConfig.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/CivicSentinelConfig.cmake INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CivicSentinel)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/CivicSentinelConfigVersion.cmake VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/CivicSentinelConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/CivicSentinelConfigVersion.cmake DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CivicSentinel)
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  include(CTest)
endif()
if(BUILD_TESTING AND CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  # Test executables use assert for checks and setup, including Release builds.
  if(MSVC)
    add_compile_options("/FI${CMAKE_CURRENT_SOURCE_DIR}/tests/assertions.hpp")
  else()
    add_compile_options(-UNDEBUG)
  endif()
  add_executable(civic_sentinel_tests tests/core/simulation_tests.cpp)
  target_link_libraries(civic_sentinel_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_tests COMMAND civic_sentinel_tests)
  add_executable(civic_sentinel_response_tests tests/core/response_tests.cpp)
  target_link_libraries(civic_sentinel_response_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_response_tests COMMAND civic_sentinel_response_tests)
  add_executable(civic_sentinel_continuity_tests tests/core/continuity_tests.cpp)
  target_link_libraries(civic_sentinel_continuity_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_continuity_tests COMMAND civic_sentinel_continuity_tests)
  add_executable(civic_sentinel_patrol_tests tests/core/patrol_tests.cpp)
  target_link_libraries(civic_sentinel_patrol_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_patrol_tests COMMAND civic_sentinel_patrol_tests)
  add_executable(civic_sentinel_road_tests tests/core/road_tests.cpp)
  target_link_libraries(civic_sentinel_road_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_road_tests COMMAND civic_sentinel_road_tests)
  add_executable(civic_sentinel_community_tests tests/core/community_tests.cpp)
  target_link_libraries(civic_sentinel_community_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_community_tests COMMAND civic_sentinel_community_tests)
  add_executable(civic_sentinel_scene_work_tests tests/core/scene_work_tests.cpp)
  target_link_libraries(civic_sentinel_scene_work_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_scene_work_tests COMMAND civic_sentinel_scene_work_tests)
  add_executable(civic_sentinel_follow_up_tests tests/core/follow_up_tests.cpp)
  target_link_libraries(civic_sentinel_follow_up_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_follow_up_tests COMMAND civic_sentinel_follow_up_tests)
  add_executable(civic_sentinel_custody_tests tests/core/custody_tests.cpp)
  target_link_libraries(civic_sentinel_custody_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_custody_tests COMMAND civic_sentinel_custody_tests)
  add_executable(civic_sentinel_recovery_tests tests/core/recovery_tests.cpp)
  target_link_libraries(civic_sentinel_recovery_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_recovery_tests COMMAND civic_sentinel_recovery_tests)
  add_executable(civic_sentinel_service_tests tests/core/service_tests.cpp)
  target_link_libraries(civic_sentinel_service_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_service_tests COMMAND civic_sentinel_service_tests)
  add_executable(civic_sentinel_proceedings_tests tests/core/proceedings_tests.cpp)
  target_link_libraries(civic_sentinel_proceedings_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_proceedings_tests COMMAND civic_sentinel_proceedings_tests)
  add_executable(civic_sentinel_safety_tests tests/core/officer_safety_tests.cpp)
  target_link_libraries(civic_sentinel_safety_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_safety_tests COMMAND civic_sentinel_safety_tests)
  add_executable(civic_sentinel_emergency_tests tests/core/emergency_tests.cpp)
  target_link_libraries(civic_sentinel_emergency_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_emergency_tests COMMAND civic_sentinel_emergency_tests)
  add_executable(civic_sentinel_panic_tests tests/core/panic_tests.cpp)
  target_link_libraries(civic_sentinel_panic_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_panic_tests COMMAND civic_sentinel_panic_tests)
  add_executable(civic_sentinel_ia_tests tests/core/internal_affairs_tests.cpp)
  target_link_libraries(civic_sentinel_ia_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_ia_tests COMMAND civic_sentinel_ia_tests)
  add_executable(civic_sentinel_discipline_tests tests/core/discipline_tests.cpp)
  target_link_libraries(civic_sentinel_discipline_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_discipline_tests COMMAND civic_sentinel_discipline_tests)
  add_executable(civic_sentinel_inquiry_tests tests/core/inquiry_tests.cpp)
  target_link_libraries(civic_sentinel_inquiry_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_inquiry_tests COMMAND civic_sentinel_inquiry_tests)
  add_executable(civic_sentinel_camera_tests tests/core/camera_tests.cpp)
  target_link_libraries(civic_sentinel_camera_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_camera_tests COMMAND civic_sentinel_camera_tests)
  add_executable(civic_sentinel_stop_review_tests tests/core/stop_review_tests.cpp)
  target_link_libraries(civic_sentinel_stop_review_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_stop_review_tests COMMAND civic_sentinel_stop_review_tests)
  add_executable(civic_sentinel_city_camera_tests tests/core/city_camera_tests.cpp)
  target_link_libraries(civic_sentinel_city_camera_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_city_camera_tests COMMAND civic_sentinel_city_camera_tests)
  add_executable(civic_sentinel_visit_tests tests/core/witness_visit_tests.cpp)
  target_link_libraries(civic_sentinel_visit_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_visit_tests COMMAND civic_sentinel_visit_tests)
  add_executable(civic_sentinel_duty_tests tests/core/duty_tests.cpp)
  target_link_libraries(civic_sentinel_duty_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_duty_tests COMMAND civic_sentinel_duty_tests)
  add_executable(civic_sentinel_pedestrian_tests tests/core/pedestrian_tests.cpp)
  target_link_libraries(civic_sentinel_pedestrian_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_pedestrian_tests COMMAND civic_sentinel_pedestrian_tests)
  add_executable(civic_sentinel_court_tests tests/core/court_tests.cpp)
  target_link_libraries(civic_sentinel_court_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_court_tests COMMAND civic_sentinel_court_tests)
  add_executable(civic_sentinel_playable_tests tests/playable_tests.cpp)
  target_link_libraries(civic_sentinel_playable_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_playable_tests COMMAND civic_sentinel_playable_tests)
  add_executable(civic_sentinel_runtime_tests tests/runtime/action_runtime_tests.cpp)
  target_link_libraries(civic_sentinel_runtime_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_runtime_tests COMMAND civic_sentinel_runtime_tests)
  add_executable(civic_sentinel_assets_tests tests/assets/asset_registry_tests.cpp)
  target_link_libraries(civic_sentinel_assets_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_assets_tests COMMAND civic_sentinel_assets_tests)
  add_executable(civic_sentinel_voice_tests tests/audio/voice_synthesis_tests.cpp)
  target_link_libraries(civic_sentinel_voice_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_voice_tests COMMAND civic_sentinel_voice_tests)
  add_executable(civic_sentinel_integration_tests tests/integration/project_integration_tests.cpp)
  target_link_libraries(civic_sentinel_integration_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_integration_tests COMMAND civic_sentinel_integration_tests)
  add_executable(civic_sentinel_composition_tests tests/composition/composition_tests.cpp)
  target_link_libraries(civic_sentinel_composition_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_composition_tests COMMAND civic_sentinel_composition_tests)
  add_executable(civic_sentinel_policy_tests tests/policy/encounter_governance_tests.cpp)
  target_link_libraries(civic_sentinel_policy_tests PRIVATE civic_sentinel)
  add_test(NAME civic_sentinel_policy_tests COMMAND civic_sentinel_policy_tests)
endif()

option(CIVIC_SENTINEL_BUILD_EXAMPLES "Build CivicSentinel examples" OFF)
if(CIVIC_SENTINEL_BUILD_EXAMPLES)
  add_executable(civic_sentinel_scenario_runner examples/scenario_runner.cpp)
  target_link_libraries(civic_sentinel_scenario_runner PRIVATE civic_sentinel)
endif()

if(NOT CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  return()
endif()
set(CPACK_PACKAGE_NAME "CivicSentinel")
set(CPACK_PACKAGE_VENDOR "Magnexis")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_GENERATOR "ZIP")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
include(CPack)
