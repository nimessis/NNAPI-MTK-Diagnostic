cmake_minimum_required(VERSION 3.22.1)
project(nnapi_probe)

add_library(nnapi_probe SHARED
    nnapi_probe.cpp
    benchmark/nnapi_benchmark.cpp
)

find_library(log-lib log)
find_library(nnapi-lib neuralnetworks)
find_library(vulkan-lib vulkan)
target_link_libraries(nnapi_probe ${nnapi-lib} ${vulkan-lib} ${log-lib})
