cmake_minimum_required(VERSION 3.16) 

project(test_project) 

set(CMAKE_CXX_STANDARD 17) 
set(CMAKE_CXX_STANDARD_REQUIRED ON)
#set(CMAKE_BUILD_TYPE Debug)

find_package(Threads REQUIRED)

add_compile_options(-mavx2)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 ")

add_executable(test test.cpp ) 

target_link_libraries(test PRIVATE Threads::Threads)