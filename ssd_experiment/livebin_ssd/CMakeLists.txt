cmake_minimum_required(VERSION 3.12)
project(BufferPoolManagerDemo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

#set(CMAKE_BUILD_TYPE Debug)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -march=native -DNDEBUG -Wall -Wextra -Werror")
#set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -march=native -Wall -Wextra -Werror")

include_directories(${PROJECT_SOURCE_DIR})

set(SOURCES
    test.cpp
    BufferPoolManager.cpp
)

add_executable(test ${SOURCES})

target_link_libraries(test PRIVATE pthread)