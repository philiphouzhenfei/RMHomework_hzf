#声明最低 CMake 版本为你当前的 CMake 版本
cmake_minimum_required(VERSION 3.28)
#声明项目名称为 point_stats，语言为 CXX；
project(point_stats LANGUAGES CXX)
#开启编译命令导出
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(analyzer
    apps/analyzer/main.cpp
    modules/core/src/point.cpp
    modules/core/src/vec_math.cpp
    modules/stats/src/summary.cpp
    modules/stats/src/bounding_box.cpp
    modules/io/src/loader.cpp
    modules/io/src/printer.cpp
)

target_include_directories(analyzer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/core/include
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/stats/include
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/io/include
) 