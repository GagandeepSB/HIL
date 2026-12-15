cmake_minimum_required(VERSION 3.16)
project(professional_hil_simulator VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(hil_core
    cpp/src/cpu.cpp
    cpp/src/rv32.cpp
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

add_executable(hil-cpu cpp/src/cpu_main.cpp)
target_link_libraries(hil-cpu PRIVATE hil_core)

add_executable(hil-sim cpp/src/main.cpp)
target_link_libraries(hil-sim PRIVATE hil_core)

add_executable(hil-smoke-tests cpp/tests/smoke.cpp)
target_link_libraries(hil-smoke-tests PRIVATE hil_core)

enable_testing()
add_executable(hil-cpu-matrix cpp/tests/cpu_matrix.cpp)
target_link_libraries(hil-cpu-matrix PRIVATE hil_core)
add_test(NAME hil-cpu-matrix COMMAND hil-cpu-matrix)
add_test(NAME hil-smoke-tests COMMAND hil-smoke-tests)

set_tests_properties(hil-cpu-matrix PROPERTIES LABELS "unit;cpu")
set_tests_properties(hil-smoke-tests PROPERTIES LABELS "domain;regression")

option(HIL_REQUIRE_REPLAY_TESTS "Require Python for CLI integration tests" OFF)
find_package(Python3 3.9 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME hil-cpu-isa
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cpp/tests/isa.py $<TARGET_FILE:hil-cpu>)
    add_test(NAME hil-replay-tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cpp/tests/replay.py $<TARGET_FILE:hil-sim>)
    add_test(NAME hil-system
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cpp/tests/system.py
                $<TARGET_FILE:hil-sim> $<TARGET_FILE:hil-cpu>)
    set_tests_properties(hil-cpu-isa PROPERTIES LABELS "cpu;regression")
    set_tests_properties(hil-replay-tests PROPERTIES LABELS "e2e;regression")
    set_tests_properties(hil-system PROPERTIES LABELS "system;e2e")
elseif(HIL_REQUIRE_REPLAY_TESTS)
    message(FATAL_ERROR "Replay tests require Python 3.9 or newer")
endif()

function(soc_test name)
    add_executable(soc-${name} cpp/tests/soc/${name}.cpp)
    target_link_libraries(soc-${name} PRIVATE hil_core)
    add_test(NAME soc-${name} COMMAND soc-${name})
    set_tests_properties(soc-${name} PROPERTIES LABELS "soc;regression")
endfunction()
soc_test(events)
soc_test(fabric)
soc_test(memory)

add_executable(hil-soc cpp/src/soc_main.cpp)
target_link_libraries(hil-soc PRIVATE hil_core)
soc_test(system)
if(Python3_Interpreter_FOUND)
    add_test(NAME soc-cli COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cpp/tests/soc/cli.py $<TARGET_FILE:hil-soc>)
    set_tests_properties(soc-cli PROPERTIES LABELS "soc;e2e")
endif()
soc_test(coherence)
soc_test(mesh)
soc_test(watchdog)
soc_test(power)
soc_test(ras)
soc_test(deadlines)
soc_test(network_period)
