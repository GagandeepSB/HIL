cmake_minimum_required(VERSION 3.16)
project(professional_hil_simulator VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(hil_core
    cpp/src/domains.cpp
    cpp/src/network.cpp
    cpp/src/report.cpp
    cpp/src/runtime.cpp
    cpp/src/soc_domain.cpp
    cpp/src/telemetry.cpp
    cpp/src/workload.cpp
)

target_include_directories(hil_core PUBLIC cpp/include)

if(MSVC)
    target_compile_options(hil_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(hil_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(hil-sim cpp/src/main.cpp)
target_link_libraries(hil-sim PRIVATE hil_core)

add_executable(hil-smoke-tests cpp/tests/smoke.cpp)
target_link_libraries(hil-smoke-tests PRIVATE hil_core)

enable_testing()
add_test(NAME hil-smoke-tests COMMAND hil-smoke-tests)
