cmake_minimum_required(VERSION 3.10)
project(RMHomework_Task1 LANGUAGES CXX)

# ---- C++17：std::filesystem 需要 ----
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 没指定构建类型时默认 Release（Debug 下图像处理会慢很多）
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(OpenCV REQUIRED)
message(STATUS "OpenCV version: ${OpenCV_VERSION}")

# 任务根目录：程序通过 TASK_DIR 宏定位 input/ 和 output/
set(TASK_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# ---- 可执行文件 1: Part 1 硬币提取 ----
add_executable(part1_coin_extraction src/part1.cpp)
target_include_directories(part1_coin_extraction PRIVATE include)
target_compile_definitions(part1_coin_extraction PRIVATE TASK_DIR="${TASK_DIR}")
target_compile_options(part1_coin_extraction PRIVATE -Wall -Wextra)
target_link_libraries(part1_coin_extraction PRIVATE ${OpenCV_LIBS})

# ---- 可执行文件 2: Part 2 轮廓面积 ----
add_executable(part2_contour_area src/part2.cpp)
target_include_directories(part2_contour_area PRIVATE include)
target_compile_definitions(part2_contour_area PRIVATE TASK_DIR="${TASK_DIR}")
target_compile_options(part2_contour_area PRIVATE -Wall -Wextra)
target_link_libraries(part2_contour_area PRIVATE ${OpenCV_LIBS})