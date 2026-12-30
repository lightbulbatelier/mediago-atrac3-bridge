cmake_minimum_required(VERSION 3.16)
project(MediaGoAA3Native LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(aa3_psp_plug SHARED
    aa3_psp_plug.cpp
    aa3_psp_plug.def
)

add_executable(aa3_mux_psp aa3_mux_psp.cpp)
target_link_libraries(aa3_mux_psp PRIVATE aa3_psp_plug)
