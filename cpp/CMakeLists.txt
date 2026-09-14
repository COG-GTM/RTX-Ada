cmake_minimum_required(VERSION 3.16)
project(ado_cpp VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ADO_BUILD_TESTS "Build the ADO C++ regression tests" ON)

add_library(ado
    src/ado.cpp
    src/log.cpp
    src/utils.cpp
    src/dialects.cpp
    src/parameters.cpp
    src/sql.cpp
)
target_include_directories(ado PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(ado PRIVATE -Wall -Wextra -Wpedantic -Werror)

if(ADO_BUILD_TESTS)
    enable_testing()
    foreach(t parameters sql)
        add_executable(test_${t} tests/test_${t}.cpp)
        target_link_libraries(test_${t} PRIVATE ado)
        target_compile_options(test_${t} PRIVATE -Wall -Wextra -Wpedantic -Werror)
        target_compile_definitions(test_${t} PRIVATE
            ADO_REGTESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../regtests")
        add_test(NAME ado.${t} COMMAND test_${t})
    endforeach()
endif()
