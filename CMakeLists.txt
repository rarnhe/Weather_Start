cmake_minimum_required(VERSION 3.21)
project(Weather_Start LANGUAGES CXX)
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Windows MSVC x64 required")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(CTest)
add_subdirectory(xaml_experiment)
if(BUILD_TESTING)
  find_program(WEATHER_POWERSHELL NAMES pwsh powershell REQUIRED)
  add_test(NAME security_report_self_test COMMAND "${WEATHER_POWERSHELL}" -NoProfile -File "${CMAKE_SOURCE_DIR}/tests/WeatherSecurityReport.ps1" -SelfTest)
endif()

# Always synchronize the visual-test delivery directory after a successful build.
set(WEATHER_DELIVERY_DIR "${CMAKE_SOURCE_DIR}/tests")
add_custom_target(weather_delivery ALL
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${WEATHER_DELIVERY_DIR}"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:Weather_Start>" "${WEATHER_DELIVERY_DIR}/Weather_Start.exe"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:WeatherXaml>" "${WEATHER_DELIVERY_DIR}/WeatherXaml.dll"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:WeatherXamlUnload>" "${WEATHER_DELIVERY_DIR}/WeatherXamlUnload.exe"
  COMMAND "${CMAKE_COMMAND}" "-DDELIVERY_DIR=${WEATHER_DELIVERY_DIR}" -P "${CMAKE_SOURCE_DIR}/tests/hash_delivery.cmake"
  DEPENDS Weather_Start WeatherXaml WeatherXamlUnload
  VERBATIM
)
