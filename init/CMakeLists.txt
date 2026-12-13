cmake_minimum_required(VERSION 3.16)
project(darwinite-init LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(darwinite-init
    src/main.cpp
    src/config.cpp
    src/manager.cpp
)
target_include_directories(darwinite-init PRIVATE src)

install(TARGETS darwinite-init RUNTIME DESTINATION sbin)
