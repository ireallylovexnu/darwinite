cmake_minimum_required(VERSION 3.16)
project(darwinite-installer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(darwinite-installer
    src/main.cpp
    src/wizard.cpp
    src/wizard.hpp
    backend/backend.cpp
    backend/backend.hpp
)
target_include_directories(darwinite-installer PRIVATE src backend ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(darwinite-installer PRIVATE Qt6::Widgets)

install(TARGETS darwinite-installer RUNTIME DESTINATION bin)
