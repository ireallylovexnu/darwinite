cmake_minimum_required(VERSION 3.16)
project(dpac LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(ZSTD REQUIRED libzstd)

add_executable(dpac src/main.cpp)
target_include_directories(dpac PRIVATE ${ZSTD_INCLUDE_DIRS})
target_link_directories(dpac PRIVATE ${ZSTD_LIBRARY_DIRS})
target_link_libraries(dpac PRIVATE ${ZSTD_LIBRARIES})

install(TARGETS dpac RUNTIME DESTINATION bin)
