cmake_minimum_required(VERSION 3.16)

project(AsyncTalkEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(async-talk
    src/Main.cpp
    src/Network/Server.cpp
    src/Network/Client.cpp
    src/Network/Message.cpp
)

add_executable(Message_test
    tests/Message_test.cpp
    src/Network/Message.cpp
)

add_executable(Registry_test
    tests/Registry_test.cpp
    src/Network/Message.cpp
)

target_include_directories(async-talk
    PRIVATE
    ${PROJECT_SOURCE_DIR}/include
)

target_include_directories(Message_test
    PRIVATE
    ${PROJECT_SOURCE_DIR}/include
)

target_include_directories(Registry_test
    PRIVATE
    ${PROJECT_SOURCE_DIR}/include
)