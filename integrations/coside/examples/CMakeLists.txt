# COSIDE integration examples. Built in-tree (NUVUS_AOU_BUILD_EXAMPLES) or as a
# separate project against an installed package:
#   cmake -S integrations/coside/examples -B build-examples -DCMAKE_PREFIX_PATH=<install prefix>
cmake_minimum_required(VERSION 3.16)
if(NOT TARGET nuvus_aou::bridge)
  project(nuvus_aou_coside_examples LANGUAGES CXX)
  find_package(nuvus_aou REQUIRED)
  set(CMAKE_CXX_STANDARD ${nuvus_aou_CXX_STANDARD})
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  enable_testing()
endif()

foreach(example minimal_bridge fault_injection)
  add_executable(nuvus_aou_${example} ${example}.cpp)
  target_include_directories(nuvus_aou_${example} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(nuvus_aou_${example} PRIVATE nuvus_aou::bridge)
endforeach()

if(NUVUS_AOU_BUILD_TESTS OR NOT DEFINED NUVUS_AOU_BUILD_TESTS)
  add_test(NAME coside_example_minimal COMMAND nuvus_aou_minimal_bridge)
  add_test(NAME coside_example_fault_injection COMMAND nuvus_aou_fault_injection
    ${CMAKE_CURRENT_SOURCE_DIR}/../configuration/fault_scenario_link_error.yaml)
  set_tests_properties(coside_example_fault_injection PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()
