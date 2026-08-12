cmake_minimum_required(VERSION 3.16)

project(AsyncTalkEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(async-talk
    src/Main.cpp
    src/Network/Server.cpp
    src/Network/Client.cpp
    src/Network/tpool.cpp
)

target_include_directories(async-talk
    PRIVATE
        ${PROJECT_SOURCE_DIR}/include
)

target_link_libraries(async-talk
    PRIVATE
        pthread
)