cmake_minimum_required(VERSION 4.3)
project(VM4)

if(MSVC) # I will add other compilers later, now only MSVC is supported
    add_compile_options(/W4)
endif()

set(CMAKE_CXX_STANDARD 26)
include(CTest)

add_library(vm4_cpu STATIC src/CPU.cpp src/CPU.hpp)
target_include_directories(vm4_cpu PUBLIC src)
target_compile_definitions(vm4_cpu PUBLIC $<$<CONFIG:Debug>:DEBUG>)

add_library(vm4_compiler STATIC src/compiler/Compiler.cpp src/compiler/Compiler.hpp)
target_link_libraries(vm4_compiler PUBLIC vm4_cpu)
target_include_directories(vm4_compiler PUBLIC src)

add_library(vm4_loader STATIC src/Loader.cpp src/Loader.hpp src/Memory.cpp src/Memory.hpp)
target_link_libraries(vm4_loader PUBLIC vm4_cpu)
target_include_directories(vm4_loader PUBLIC src)

add_library(vm4_interpreter STATIC src/interpreter/Interpreter.cpp src/interpreter/Interpreter.hpp
        src/AddressSpace.cpp src/AddressSpace.hpp)
target_link_libraries(vm4_interpreter PUBLIC vm4_loader)

add_executable(VM4 main.cpp)
target_link_libraries(VM4 PRIVATE vm4_compiler vm4_interpreter)

add_executable(hostVariablesExample examples/hostVariables.cpp)
target_link_libraries(hostVariablesExample PRIVATE vm4_compiler vm4_interpreter)

if(BUILD_TESTING)
    add_executable(cpuTest tests/cpu.cpp)
    target_link_libraries(cpuTest PRIVATE vm4_cpu)
    add_test(NAME CPU.State COMMAND cpuTest)

    add_executable(howManyBytesTest tests/howManyBytes.cpp)
    target_link_libraries(howManyBytesTest PRIVATE vm4_loader)
    add_test(NAME Loader.ProgramImage COMMAND howManyBytesTest)

    add_executable(compilerTest tests/compiler.cpp)
    target_link_libraries(compilerTest PRIVATE vm4_compiler vm4_loader)
    add_test(NAME Compiler.Instructions COMMAND compilerTest)

    add_executable(interpreterTest tests/interpreter.cpp)
    target_link_libraries(interpreterTest PRIVATE vm4_interpreter vm4_compiler)
    add_test(NAME Interpreter.Instructions COMMAND interpreterTest)

    add_executable(interpreterSourcesTest tests/interpreterSources.cpp)
    target_link_libraries(interpreterSourcesTest PRIVATE vm4_interpreter vm4_compiler)
    add_test(NAME Interpreter.Sources COMMAND interpreterSourcesTest)

    add_executable(addressSpaceTest tests/addressSpace.cpp)
    target_link_libraries(addressSpaceTest PRIVATE vm4_interpreter)
    add_test(NAME Memory.AddressSpace COMMAND addressSpaceTest)

    add_executable(compilerMemoryTest tests/compilerMemory.cpp)
    target_link_libraries(compilerMemoryTest PRIVATE vm4_compiler)
    add_test(NAME Compiler.MemoryOperands COMMAND compilerMemoryTest)

    add_executable(interpreterMemoryTest tests/interpreterMemory.cpp)
    target_link_libraries(interpreterMemoryTest PRIVATE vm4_interpreter vm4_compiler)
    add_test(NAME Interpreter.HostMemory COMMAND interpreterMemoryTest)
    add_test(NAME Example.HostVariables COMMAND hostVariablesExample)
endif()
