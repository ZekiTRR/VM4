cmake_minimum_required(VERSION 4.4)
project(VM4)

set(CMAKE_CXX_STANDARD 26)
include(CTest)

add_library(vm4_compiler STATIC src/compiler/Compiler.cpp src/compiler/Compiler.h)
target_include_directories(vm4_compiler PUBLIC src)
target_compile_definitions(vm4_compiler PUBLIC $<$<CONFIG:Debug>:DEBUG>)

add_executable(VM4
        main.cpp
        src/interpreter/Interpreter.cpp
        src/interpreter/Interpreter.h
)
target_link_libraries(VM4 PRIVATE vm4_compiler)

if(BUILD_TESTING)
    add_executable(howManyBytesTest tests/howManyBytes.cpp)
    target_link_libraries(howManyBytesTest PRIVATE vm4_compiler)
    add_test(NAME Compiler.howManyBytesCostData COMMAND howManyBytesTest)
endif()
