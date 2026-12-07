cmake_minimum_required(VERSION 3.20)
project(KODEX LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(kodexc src/kodexc.cpp)
target_include_directories(kodexc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
if(MSVC)
    target_compile_options(kodexc PRIVATE /O2 /W3)
else()
    target_compile_options(kodexc PRIVATE -O3 -Wall -Wextra)
endif()

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated_codec.hpp
    COMMAND kodexc ${CMAKE_CURRENT_SOURCE_DIR}/examples/secure_vault.kdx ${CMAKE_CURRENT_BINARY_DIR}/generated_codec.hpp
    DEPENDS kodexc ${CMAKE_CURRENT_SOURCE_DIR}/examples/secure_vault.kdx
)

add_executable(kodex_tests tests/test_kodex.cpp ${CMAKE_CURRENT_BINARY_DIR}/generated_codec.hpp)
target_include_directories(kodex_tests PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
if(MSVC)
    target_compile_options(kodex_tests PRIVATE /O2 /W3 /arch:AVX2)
else()
    target_compile_options(kodex_tests PRIVATE -O3 -Wall -Wextra)
endif()

enable_testing()
add_test(NAME KodexTests COMMAND kodex_tests)
