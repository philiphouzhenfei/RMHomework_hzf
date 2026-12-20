cmake_minimum_required(VERSION 3.10)
project(armor_detector LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(OpenCV REQUIRED)

# 动态库：无 main、无画图、无打印
add_library(armor_detector_impl SHARED
    src/armor_detector_impl.cpp
)
target_link_libraries(armor_detector_impl PUBLIC ${OpenCV_LIBS})

# 可执行程序：带 main 与绘图
add_executable(armor_detector
    src/armor_detector.cpp
)
target_link_libraries(armor_detector PRIVATE armor_detector_impl ${OpenCV_LIBS})