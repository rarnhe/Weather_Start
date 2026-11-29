cmake_minimum_required(VERSION 3.21)
project(Weather_Start LANGUAGES CXX)
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Windows MSVC x64 required")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(CTest)
add_executable(Weather_Start main.cpp main.h)
target_compile_definitions(Weather_Start PRIVATE WEATHER_BUILD_LAUNCHER)
add_library(WeatherXaml SHARED main.cpp main.h)
target_compile_definitions(WeatherXaml PRIVATE WEATHER_BUILD_DLL)
add_executable(WeatherXamlUnload tools/unload_xaml.cpp)
foreach(target Weather_Start WeatherXaml WeatherXamlUnload)
  target_compile_options(${target} PRIVATE /utf-8 /EHsc /bigobj)
  set_target_properties(${target} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
  )
endforeach()
target_link_libraries(Weather_Start PRIVATE runtimeobject ole32 windowsapp user32)
target_link_libraries(WeatherXaml PRIVATE runtimeobject ole32 windowsapp user32)
target_link_libraries(WeatherXamlUnload PRIVATE Rstrtmgr runtimeobject ole32 windowsapp user32)
if(BUILD_TESTING)
  add_executable(test_weather tests/test_weather.cpp)
  target_compile_options(test_weather PRIVATE /utf-8 /EHsc /bigobj)
  target_link_libraries(test_weather PRIVATE runtimeobject ole32 windowsapp user32)
  add_test(NAME weather_stability COMMAND test_weather)
  add_test(NAME weather_peer_placement COMMAND test_weather placement)
  add_executable(test_weather_peer tests/test_weather_peer.cpp tests/xaml_host.manifest)
  target_compile_options(test_weather_peer PRIVATE /utf-8 /EHsc /bigobj)
  target_link_libraries(test_weather_peer PRIVATE runtimeobject ole32 windowsapp user32)
  add_test(NAME weather_peer_collection COMMAND test_weather_peer)
  add_test(NAME weather_template_rebuild COMMAND test_weather_peer rebuild)
  add_test(NAME weather_owned_removal COMMAND test_weather_peer remove)
  add_test(NAME weather_layout_restored COMMAND test_weather_peer window)
  add_executable(test_cleanup tests/test_cleanup.cpp)
  target_compile_options(test_cleanup PRIVATE /utf-8 /EHsc /bigobj)
  target_link_libraries(test_cleanup PRIVATE runtimeobject ole32 windowsapp user32)
  add_test(NAME weather_cleanup_protocol COMMAND test_cleanup)
  set_tests_properties(weather_cleanup_protocol PROPERTIES TIMEOUT 35)
  add_executable(test_xaml tests/test_xaml.cpp)
  target_compile_options(test_xaml PRIVATE /utf-8 /EHsc)
  target_link_libraries(test_xaml PRIVATE runtimeobject ole32 windowsapp user32)
  add_test(NAME com_factory COMMAND test_xaml $<TARGET_FILE:WeatherXaml>)
  add_test(NAME bounded_log_queue COMMAND test_xaml --log-queue)
  add_test(NAME sdk_export COMMAND Weather_Start --self-test)
  add_test(NAME unload_self_test COMMAND WeatherXamlUnload --self-test)
  add_test(NAME cli_rejects_removed_arguments
    COMMAND "${CMAKE_COMMAND}" "-DLAUNCHER=$<TARGET_FILE:Weather_Start>" "-DUNLOADER=$<TARGET_FILE:WeatherXamlUnload>" -P "${CMAKE_SOURCE_DIR}/tests/test_cli.cmake")
  set_tests_properties(cli_rejects_removed_arguments PROPERTIES TIMEOUT 30)
endif()
if(BUILD_TESTING)
  find_program(WEATHER_POWERSHELL NAMES pwsh powershell REQUIRED)
  add_test(NAME security_report_self_test COMMAND "${WEATHER_POWERSHELL}" -NoProfile -File "${CMAKE_SOURCE_DIR}/tools/WeatherSecurityReport.ps1" -SelfTest)
endif()

# Always synchronize the visual-test delivery directory after a successful build.
set(WEATHER_DELIVERY_DIR "${CMAKE_SOURCE_DIR}/delivery")
add_custom_target(weather_delivery ALL
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${WEATHER_DELIVERY_DIR}"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:Weather_Start>" "${WEATHER_DELIVERY_DIR}/Weather_Start.exe"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:WeatherXaml>" "${WEATHER_DELIVERY_DIR}/WeatherXaml.dll"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:WeatherXamlUnload>" "${WEATHER_DELIVERY_DIR}/WeatherXamlUnload.exe"
  COMMAND "${CMAKE_COMMAND}" "-DDELIVERY_DIR=${WEATHER_DELIVERY_DIR}" -P "${CMAKE_SOURCE_DIR}/tests/hash_delivery.cmake"
  DEPENDS Weather_Start WeatherXaml WeatherXamlUnload
  VERBATIM
)
