cmake_minimum_required(VERSION 3.25)

project(libsvflow VERSION 1.0.0 DESCRIPTION "Library for optical flow files" LANGUAGES CXX)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)
endif()

add_library(sVflow STATIC
  src/flowRW_sV.cpp
  src/flowField_sV.cpp
  include/flowRW_sV.h
  include/flowField_sV.h
)
set_target_properties(sVflow PROPERTIES VERSION ${PROJECT_VERSION})
target_include_directories(sVflow PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
