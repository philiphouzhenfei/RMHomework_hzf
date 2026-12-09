cmake_minimum_required(VERSION 3.10)
project(RMHomework_Task2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(OpenCV REQUIRED)
message(STATUS "OpenCV version: ${OpenCV_VERSION}")

# 任务根目录：程序通过 TASK_DIR 宏定位 images/、blue/、green/、output/
set(TASK_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(part1_sign_detection src/part1_sign_detection.cpp)
target_include_directories(part1_sign_detection PRIVATE include)
target_compile_definitions(part1_sign_detection PRIVATE TASK_DIR="${TASK_DIR}")
target_compile_options(part1_sign_detection PRIVATE -Wall -Wextra)
target_link_libraries(part1_sign_detection PRIVATE ${OpenCV_LIBS})