# SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0
cmake_minimum_required(VERSION 3.16)
project(nexora-predict VERSION 0.1.0 LANGUAGES C)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(NEXORA_BUILD_TESTS "Build selected deterministic regression tests" OFF)
option(NEXORA_BUILD_EXAMPLES "Build the examples" OFF)
option(NEXORA_BUILD_BENCHMARKS "Build benchmarks (not run by default)" OFF)
option(NEXORA_BUILD_RESEARCH "Build historical experimental components and campaigns" OFF)

add_library(nexora_predict
  src/predictive_engine.c
)
add_library(nexora::predict ALIAS nexora_predict)
add_library(predictive_engine ALIAS nexora_predict)
set_target_properties(nexora_predict PROPERTIES EXPORT_NAME predict INTERFACE_NEXORA_LICENSE "LicenseRef-NEXORA-Evaluation-1.0")
target_include_directories(nexora_predict
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_compile_features(nexora_predict PUBLIC c_std_11)
if(MSVC)
  target_compile_options(nexora_predict PRIVATE /W4 /WX)
else()
  target_compile_options(nexora_predict PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(NEXORA_BUILD_TESTS)
  include(CTest)
  if(BUILD_TESTING)
    add_executable(nexora_predict_test_test_predictive_engine tests/test_predictive_engine.c)
    target_link_libraries(nexora_predict_test_test_predictive_engine PRIVATE nexora_predict)
    if(MSVC)
      target_compile_options(nexora_predict_test_test_predictive_engine PRIVATE /UNDEBUG /W4 /WX)
    else()
      target_compile_options(nexora_predict_test_test_predictive_engine PRIVATE -UNDEBUG -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME nexora_predict_test_predictive_engine COMMAND nexora_predict_test_test_predictive_engine)
  endif()
endif()

if(NEXORA_BUILD_EXAMPLES)
  foreach(example minimal application_fixed_memory)
    add_executable(nexora_predict_example_${example} examples/${example}.c)
    target_link_libraries(nexora_predict_example_${example} PRIVATE nexora_predict)
  endforeach()
  if(NEXORA_BUILD_TESTS AND BUILD_TESTING)
    add_test(NAME nexora_predict_example_minimal COMMAND nexora_predict_example_minimal)
    add_test(NAME nexora_predict_example_application COMMAND nexora_predict_example_application_fixed_memory)
  endif()
endif()

if(NEXORA_BUILD_BENCHMARKS)
  add_executable(nexora_predict_benchmark bench/bench_predictive_engine.c)
  target_link_libraries(nexora_predict_benchmark PRIVATE nexora_predict)
endif()

if(NEXORA_BUILD_RESEARCH)
  add_library(nexora_predict_temporal_learners experiments/temporal_learners.c)
  target_include_directories(nexora_predict_temporal_learners PUBLIC experiments)
  add_executable(nexora_predict_temporal_tests tests/test_temporal_learners.c)
  target_link_libraries(nexora_predict_temporal_tests PRIVATE nexora_predict_temporal_learners)
  add_executable(nexora_predict_temporal_campaign tests/temporal_campaign.c)
  target_link_libraries(nexora_predict_temporal_campaign PRIVATE nexora_predict nexora_predict_temporal_learners)
  add_executable(nexora_predict_random_campaign tests/random_campaign.c tests/reference_filter.c)
  target_link_libraries(nexora_predict_random_campaign PRIVATE nexora_predict)
endif()

install(TARGETS nexora_predict
  EXPORT NEXORApredictTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT NEXORApredictTargets
  FILE nexora-predictTargets.cmake
  NAMESPACE nexora::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/nexora-predict
)
configure_package_config_file(
  cmake/nexora-predictConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/nexora-predictConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/nexora-predict
)
write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/nexora-predictConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion
)
install(FILES
  LICENSE
  NOTICE
  DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/${PROJECT_NAME}
)

install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/nexora-predictConfig.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/nexora-predictConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/nexora-predict
)
