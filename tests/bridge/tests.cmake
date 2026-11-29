# Integration tests of the embeddable AxiOverUcieBridge (see docs/integration/).
add_executable(nuvus_aou_mapping_tests tests/bridge/test_axi_mapping.cpp)
target_include_directories(nuvus_aou_mapping_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(nuvus_aou_mapping_tests PRIVATE nuvus_aou_bridge ucie_system)
add_test(NAME bridge_axi_mapping COMMAND nuvus_aou_mapping_tests)

add_executable(nuvus_aou_bridge_tests tests/bridge/test_bridge.cpp)
target_include_directories(nuvus_aou_bridge_tests PRIVATE
  ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/integrations/coside/examples)
target_link_libraries(nuvus_aou_bridge_tests PRIVATE nuvus_aou_bridge ucie_system)
target_compile_definitions(nuvus_aou_bridge_tests PRIVATE
  NUVUS_AOU_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
# Each case runs in its own process: one SystemC simulation per process.
foreach(case
    read_write burst_and_strobes unsupported_attributes outstanding_and_ordering
    nb_transport exclusive_and_target_errors replay link_error_discard link_error_local_slverr
    transaction_timeout duplicate_write_prevention multiple_instances external_kernel_control
    fault_scenario_file seeded_random_faults config_validation)
  add_test(NAME bridge_${case} COMMAND nuvus_aou_bridge_tests ${case})
endforeach()

if(NUVUS_AOU_BUILD_STANDALONE)
  # Same scenarios through ChipletSystem (standalone path) and through the
  # bridge, in one simulation, compared transaction by transaction.
  add_executable(nuvus_aou_equivalence_tests tests/bridge/test_equivalence.cpp)
  target_include_directories(nuvus_aou_equivalence_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/integrations/coside/examples)
  target_link_libraries(nuvus_aou_equivalence_tests PRIVATE nuvus_aou_bridge ucie_experiments ucie_system)
  target_compile_definitions(nuvus_aou_equivalence_tests PRIVATE
    NUVUS_AOU_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  add_test(NAME bridge_standalone_equivalence COMMAND nuvus_aou_equivalence_tests)
endif()
