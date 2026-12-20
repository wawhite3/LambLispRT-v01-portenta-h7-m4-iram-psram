# Copyright 2026 by Frobenius Norm LLC 2026-12-15
# The Zephyr application: this package's src/, linked against the prebuilt liblamblisp.a.  The
# filesystem's files travel in m7_companion/ or file_writer/, not in this image.
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(lamblisp)
file(GLOB LL_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../src/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../src/*.c)
target_sources(app PRIVATE ${LL_SRC})
target_link_libraries(app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../liblamblisp.a)
