cmake_minimum_required(VERSION 3.16)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(nuvus_coside_testbench LANGUAGES CXX)
  find_package(nuvus_aou CONFIG REQUIRED)
  set(CMAKE_CXX_STANDARD ${nuvus_aou_CXX_STANDARD})
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  enable_testing()
endif()

add_executable(nuvus_coside_testbench adapter_testbench.cpp)
target_include_directories(nuvus_coside_testbench PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../examples")
target_link_libraries(nuvus_coside_testbench PRIVATE nuvus_aou::bridge)

# One fresh kernel per case. Resolve the YAML paths independently of the working directory.
add_test(NAME coside_adapter_transport COMMAND nuvus_coside_testbench transport)
add_test(NAME coside_adapter_watchdog COMMAND nuvus_coside_testbench watchdog)
add_test(NAME coside_adapter_faults COMMAND nuvus_coside_testbench faults
  "${CMAKE_CURRENT_SOURCE_DIR}/../configuration/bridge_model_overlay.yaml"
  "${CMAKE_CURRENT_SOURCE_DIR}/../configuration/fault_scenario_link_error.yaml")
add_test(NAME coside_adapter_invalid COMMAND nuvus_coside_testbench invalid)
