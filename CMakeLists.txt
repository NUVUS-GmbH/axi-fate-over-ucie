cmake_minimum_required(VERSION 3.16)
project(ucie_timed_sim VERSION 0.1.0 LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
# C++ standard: must match the standard the SystemC library was built with
# (SystemC 3.x requires C++17 or later).
set(NUVUS_AOU_CXX_STANDARD 17 CACHE STRING "C++ standard (must match the SystemC build)")
option(NUVUS_AOU_BUILD_STANDALONE "Build the standalone simulator, experiments and studies" ON)
option(NUVUS_AOU_BUILD_TESTS "Build and register the regression and integration tests" ON)
option(NUVUS_AOU_BUILD_EXAMPLES "Build the COSIDE integration examples" ON)
option(NUVUS_AOU_SHARED "Build the bridge library as a shared library" OFF)
set(NUVUS_AOU_TLM_BUSWIDTH 32 CACHE STRING "BUSWIDTH template argument of the bridge's TLM sockets")

if(NOT DEFINED CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD ${NUVUS_AOU_CXX_STANDARD})
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)
include(${PROJECT_SOURCE_DIR}/cmake/NuvusSystemC.cmake)

# Internal libraries are static and position independent so that a shared
# bridge library can contain them.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------
# Model libraries (no sc_main, no sc_start/sc_stop)
# ---------------------------------------------------------------------------
add_library(ucie_core STATIC
  src/common/classify.cpp
  src/aou08/protocol.cpp
  src/common/config.cpp
  src/common/arbitration.cpp
  src/axi/target_model.cpp
  src/ucie/flit_format.cpp
  src/ucie/bridge_encoding.cpp
  src/axi_bridge/record_codec.cpp
  src/axi_bridge/completion.cpp
  src/axi_bridge/manager_policy.cpp
  src/axi_bridge/port.cpp
  src/ucie/retry_buffer.cpp
  src/ucie/credit_manager.cpp
)
target_include_directories(ucie_core PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>)
# The AoU wire codec and model headers use SystemC/TLM-free code only, but the
# simulator library below needs SystemC.

# Compile once. Keep the existing standalone archive self-contained for
# manual COSIDE links and also ship the processes without the simulator.
add_library(ucie_processes OBJECT
  src/virtualization/hypervisor.cpp
  src/axi/axi_master.cpp
  src/axi/axi_interconnect.cpp
  src/axi/axi_target.cpp
  src/axi/txn_watchdog.cpp
  src/aou/aou_endpoint.cpp
  src/ucie/ucie_adapter.cpp
  src/ucie/ucie_link.cpp
  src/ucie/link_state_machine.cpp
  src/ucie/sideband.cpp
  src/sim/wait_probe.cpp
)
target_link_libraries(ucie_processes PRIVATE ucie_core nuvus_aou_systemc)

add_library(ucie_components STATIC $<TARGET_OBJECTS:ucie_processes>)
add_library(nuvus_aou::components ALIAS ucie_components)
set_target_properties(ucie_components PROPERTIES EXPORT_NAME components)
target_compile_features(ucie_components PUBLIC cxx_std_17)
target_link_libraries(ucie_components PUBLIC ucie_core nuvus_aou_systemc)
target_include_directories(ucie_components PUBLIC
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/nuvus/aou/components>)

add_library(ucie_system STATIC
  src/sim/world.cpp
  src/sim/aou_runtime.cpp
  src/sim/system.cpp
  src/sim/bridge_runtime.cpp
  $<TARGET_OBJECTS:ucie_processes>
)
target_include_directories(ucie_system PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>)
target_link_libraries(ucie_system PUBLIC ucie_core nuvus_aou_systemc)

# Reusable SystemC/TLM-2.0 bridge: AxiOverUcieBridge (include/nuvus/aou/).
if(NUVUS_AOU_SHARED)
  set(_nuvus_bridge_kind SHARED)
else()
  set(_nuvus_bridge_kind STATIC)
endif()
add_library(nuvus_aou_bridge ${_nuvus_bridge_kind}
  src/bridge/bridge.cpp
  src/bridge/coside_adapter.cpp
  src/bridge/axi_mapping.cpp
  src/bridge/config.cpp
  src/bridge/types.cpp
)
add_library(nuvus_aou::bridge ALIAS nuvus_aou_bridge)
target_include_directories(nuvus_aou_bridge
  PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(nuvus_aou_bridge PUBLIC NUVUS_AOU_TLM_BUSWIDTH=${NUVUS_AOU_TLM_BUSWIDTH})
target_compile_features(nuvus_aou_bridge PUBLIC cxx_std_17)
target_link_libraries(nuvus_aou_bridge PUBLIC nuvus_aou_systemc PRIVATE ucie_system)
set_target_properties(nuvus_aou_bridge PROPERTIES OUTPUT_NAME nuvus_aou_bridge EXPORT_NAME bridge VERSION ${PROJECT_VERSION})

# ---------------------------------------------------------------------------
# Standalone simulator, experiments and studies (own sc_main)
# ---------------------------------------------------------------------------
if(NUVUS_AOU_BUILD_STANDALONE)
# Experiment definitions and their evaluators. Depends on the protocol and
# simulator code; nothing in ucie_core or the simulator depends on it.
add_library(ucie_experiments
  src/experiments/aou08.cpp
  src/experiments/registry.cpp
  src/experiments/scenarios.cpp
  src/experiments/support.cpp
  src/experiments/fate_recovery.cpp
  src/experiments/cross_guest.cpp
  src/experiments/reference.cpp
  src/experiments/fault_handling.cpp
  src/experiments/axis.cpp
  src/experiments/axi5_mm.cpp
  src/experiments/format_study.cpp
  src/experiments/axis5.cpp
  src/experiments/axi_bridge.cpp
)
target_link_libraries(ucie_experiments PUBLIC ucie_core)

add_executable(ucie_core_tests tests/test_core.cpp)
target_link_libraries(ucie_core_tests PRIVATE ucie_core)

# Studies of the discrete AXI bridge component models. Each checks itself (ctest runs
# them) and, with --out, writes the summary the V0.5 campaigns collect.
add_executable(ucie_axi_bridge_transport_study src/experiments/axi_bridge_discrete/transport_study.cpp)
target_link_libraries(ucie_axi_bridge_transport_study PRIVATE ucie_core)

add_executable(ucie_axi_bridge_record_codec_study src/experiments/axi_bridge_discrete/record_codec_study.cpp)
target_link_libraries(ucie_axi_bridge_record_codec_study PRIVATE ucie_core)

add_executable(ucie_axi_bridge_completion_study src/experiments/axi_bridge_discrete/completion_study.cpp)
target_link_libraries(ucie_axi_bridge_completion_study PRIVATE ucie_core)

add_executable(ucie_axi_bridge_manager_policy_study src/experiments/axi_bridge_discrete/manager_policy_study.cpp)
target_link_libraries(ucie_axi_bridge_manager_policy_study PRIVATE ucie_core)

add_executable(ucie_axi_bridge_review_study src/experiments/axi_bridge_discrete/review_study.cpp)
target_link_libraries(ucie_axi_bridge_review_study PRIVATE ucie_core)

add_executable(ucie_axi_bridge_port_tests tests/test_axi_bridge_port.cpp)
target_link_libraries(ucie_axi_bridge_port_tests PRIVATE ucie_core)

add_executable(ucie_sim src/main.cpp)
target_link_libraries(ucie_sim PRIVATE ucie_experiments ucie_system)
add_executable(aou08_binding_api_tests tests/test_aou08_binding_api.cpp)
target_link_libraries(aou08_binding_api_tests PRIVATE ucie_system)

add_executable(aou08_protocol_tests tests/test_aou08.cpp)
target_link_libraries(aou08_protocol_tests PRIVATE ucie_core)

# Isolated OCA component profile: intentionally separate from legacy/V0.5 paths.
add_executable(oca_profile_sim src/oca/main.cpp src/oca/reference_profile.cpp)
target_include_directories(oca_profile_sim PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(oca_profile_sim PRIVATE nuvus_aou_systemc)
add_executable(aou08_rtl_capture_check tests/aou08_rtl_capture.cpp)
target_link_libraries(aou08_rtl_capture_check PRIVATE ucie_core)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(NUVUS_AOU_BUILD_TESTS)
enable_testing()
add_executable(ucie_component_tests tests/test_components.cpp)
target_link_libraries(ucie_component_tests PRIVATE nuvus_aou::components)
add_test(NAME independent_components COMMAND ucie_component_tests)
if(NUVUS_AOU_BUILD_STANDALONE)
add_test(NAME aou08_protocol COMMAND aou08_protocol_tests)
add_test(NAME aou08_binding_api COMMAND aou08_binding_api_tests)
# Only src/experiments and src/main.cpp may include experiment headers.
get_target_property(_process_sources ucie_processes SOURCES)
add_test(NAME layering COMMAND ${CMAKE_COMMAND} -DSRC=${PROJECT_SOURCE_DIR}/src
  "-DPROCESSES=${_process_sources}"
  -P ${PROJECT_SOURCE_DIR}/cmake/check_layering.cmake)
add_test(NAME core COMMAND ucie_core_tests)
add_test(NAME axi_bridge_transport_study COMMAND ucie_axi_bridge_transport_study)
add_test(NAME axi_bridge_record_codec_study COMMAND ucie_axi_bridge_record_codec_study)
add_test(NAME axi_bridge_completion_study COMMAND ucie_axi_bridge_completion_study)
add_test(NAME axi_bridge_manager_policy_study COMMAND ucie_axi_bridge_manager_policy_study)
add_test(NAME axi_bridge_review_study COMMAND ucie_axi_bridge_review_study)
add_test(NAME axi_bridge_port COMMAND ucie_axi_bridge_port_tests)

set(SIM_CFG ${PROJECT_SOURCE_DIR}/configs/automotive.yaml)
function(add_sim_test name experiment)
  add_test(
    NAME ${name}
    COMMAND ucie_sim --experiment ${experiment} --config ${SIM_CFG} --output ${PROJECT_BINARY_DIR}/results/${experiment}
  )
endfunction()

add_sim_test(baseline_unknown baseline_unknown)
add_sim_test(precommit precommit)
add_sim_test(blind_retry blind_retry)
add_sim_test(fate_label_collision fate_label_collision)
add_sim_test(multi_guest multi_guest)
add_sim_test(retry_storm retry_storm)
add_sim_test(guest_a_storm guest_a_storm)
add_sim_test(shared_quiet shared_quiet)
add_sim_test(guest_b_isolated guest_b_isolated)
add_sim_test(guest_b_storm guest_b_storm)
add_sim_test(mit_safety_priority mit_safety_priority)
add_sim_test(mit_per_guest_slots mit_per_guest_slots)
add_sim_test(mit_replay_budget mit_replay_budget)
add_sim_test(mit_reserved_bw mit_reserved_bw)
add_sim_test(mit_virtual_channels mit_virtual_channels)
add_sim_test(priority_sideband priority_sideband)
add_sim_test(fast_throttle fast_throttle)
add_sim_test(emergency_shutdown emergency_shutdown)
add_sim_test(degraded_link degraded_link)
add_sim_test(random_campaign random_campaign)
add_sim_test(fh_commit_then_local_slverr fh_commit_then_local_slverr)
add_sim_test(fh_watchdog_then_late_okay fh_watchdog_then_late_okay)
add_sim_test(fh_timeout_then_remote_commit fh_timeout_then_remote_commit)
add_sim_test(fh_blind_retry_after_slverr fh_blind_retry_after_slverr)
add_sim_test(fh_read_burst_error_completion fh_read_burst_error_completion)
add_sim_test(fh_classifier_diag_compare fh_classifier_diag_compare)
add_sim_test(fh_diag_ack_loss_after_delivery fh_diag_ack_loss_after_delivery)
add_sim_test(fh_observer_history_compare fh_observer_history_compare)
add_sim_test(fh_safe_retry_cancel_remote fh_safe_retry_cancel_remote)
add_sim_test(fh_cancel_latency_race fh_cancel_latency_race)
add_sim_test(ax_clean_packet_imm ax_clean_packet_imm)
add_sim_test(ax_clean_packet_pkt ax_clean_packet_pkt)
add_sim_test(ax_loss_mid_packet_imm ax_loss_mid_packet_imm)
add_sim_test(ax_loss_mid_packet_pkt ax_loss_mid_packet_pkt)
add_sim_test(ax_loss_before_first_imm ax_loss_before_first_imm)
add_sim_test(ax_backpressure_tready ax_backpressure_tready)
add_sim_test(ax_continuous_tid_stable ax_continuous_tid_stable)
add_sim_test(ax_ack_loss_after_delivery ax_ack_loss_after_delivery)
add_sim_test(ax_safe_retry_cancel0 ax_safe_retry_cancel0)
add_sim_test(fh_race_resp_after_timeout fh_race_resp_after_timeout)
add_sim_test(a5_atomic_store_add_ok a5_atomic_store_add_ok)
add_sim_test(a5_atomic_blind_retry a5_atomic_blind_retry)
add_sim_test(a5_poison_reject_no_commit a5_poison_reject_no_commit)
add_sim_test(a5_trace_not_in_classifier a5_trace_not_in_classifier)
add_sim_test(a5_safe_retry_cancel0 a5_safe_retry_cancel0)
add_sim_test(fmt_study fmt_study)
add_sim_test(ax5_wakeup_ok ax5_wakeup_ok)
add_sim_test(ax5_wakeup_blocked ax5_wakeup_blocked)
add_sim_test(ax5_parity_reject ax5_parity_reject)
add_sim_test(ax5_parity_propagate ax5_parity_propagate)
add_sim_test(ax5_backpressure ax5_backpressure)
add_sim_test(ax5_reset_partial ax5_reset_partial)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME oca_profile_contracts COMMAND ${Python3_EXECUTABLE}
  ${PROJECT_SOURCE_DIR}/simulation/experiments/oca_rtl_probe/test_model.py
  $<TARGET_FILE:oca_profile_sim>)

foreach(case clean credits replay duplicate ack_loss wrap recovery retrain extended narrow exclusive shutdown fragmented strobes same_ids address64 auto_ids)
  add_sim_test(aou08_${case} aou08_${case})
endforeach()

add_test(NAME aou08_binding_guards COMMAND ${Python3_EXECUTABLE}
  ${PROJECT_SOURCE_DIR}/tests/test_aou08_binding.py $<TARGET_FILE:ucie_sim>)

add_test(NAME aou08_rtl_rejection_fixture COMMAND ${Python3_EXECUTABLE}
  ${PROJECT_SOURCE_DIR}/tests/test_aou08_rtl_fixture.py $<TARGET_FILE:aou08_rtl_capture_check>)
endif()  # NUVUS_AOU_BUILD_STANDALONE

include(${PROJECT_SOURCE_DIR}/tests/bridge/tests.cmake)
add_subdirectory(integrations/coside/testbench)
endif()  # NUVUS_AOU_BUILD_TESTS

# ---------------------------------------------------------------------------
# COSIDE integration examples
# ---------------------------------------------------------------------------
if(NUVUS_AOU_BUILD_EXAMPLES)
  add_subdirectory(integrations/coside/examples)
endif()

# The verification catalog (docs/verification/tests.json) lists the tests of
# the full configuration; check it only when every test is registered.
if(NUVUS_AOU_BUILD_STANDALONE AND NUVUS_AOU_BUILD_TESTS AND NUVUS_AOU_BUILD_EXAMPLES)
  add_test(NAME test_catalog COMMAND ${Python3_EXECUTABLE}
    ${PROJECT_SOURCE_DIR}/scripts/check_test_catalog.py ${PROJECT_BINARY_DIR})
endif()

# ---------------------------------------------------------------------------
# Install: public headers, libraries, CMake package
# ---------------------------------------------------------------------------
include(CMakePackageConfigHelpers)
install(DIRECTORY include/nuvus DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
set(_component_headers ${CMAKE_INSTALL_INCLUDEDIR}/nuvus/aou/components)
install(DIRECTORY src/axi src/aou08 src/common src/faults src/ucie
  DESTINATION ${_component_headers} FILES_MATCHING PATTERN "*.hpp")
install(FILES src/sim/components.hpp src/sim/interfaces.hpp src/sim/run_spec.hpp src/sim/wait_probe.hpp
  DESTINATION ${_component_headers}/sim)
install(TARGETS nuvus_aou_bridge ucie_system ucie_core ucie_components
  EXPORT nuvus_aouTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(EXPORT nuvus_aouTargets NAMESPACE nuvus_aou:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/nuvus_aou)
configure_package_config_file(cmake/nuvus_aouConfig.cmake.in
  ${PROJECT_BINARY_DIR}/nuvus_aouConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/nuvus_aou)
write_basic_package_version_file(${PROJECT_BINARY_DIR}/nuvus_aouConfigVersion.cmake
  VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)
install(FILES ${PROJECT_BINARY_DIR}/nuvus_aouConfig.cmake ${PROJECT_BINARY_DIR}/nuvus_aouConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/nuvus_aou)
install(FILES LICENSE README.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
install(DIRECTORY docs/integration DESTINATION ${CMAKE_INSTALL_DOCDIR})
install(DIRECTORY integrations/coside DESTINATION ${CMAKE_INSTALL_DATADIR}/nuvus_aou)
