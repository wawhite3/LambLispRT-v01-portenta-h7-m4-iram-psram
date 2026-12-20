# Copyright 2026 by Frobenius Norm LLC 2026-12-15
# data/ is packed into this program on every configure, so an edit to data/ reaches the board with the
# next build and flash.
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(lamblisp_m7_companion)
set(LL_PKG ${CMAKE_CURRENT_SOURCE_DIR}/../..)
file(MAKE_DIRECTORY ${LL_PKG}/zephyr/generated)
execute_process(COMMAND ${PYTHON_EXECUTABLE} ${LL_PKG}/tools/fs_seed_pack.py ${LL_PKG}/data ${LL_PKG}/zephyr/generated/ll_fs_seed.inc
                RESULT_VARIABLE LL_SEED_RC)
if(NOT LL_SEED_RC EQUAL 0)
  message(FATAL_ERROR "could not pack data/ into the M7 companion")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${LL_PKG}/data)
target_sources(app PRIVATE ../src/main.cpp ../src/fs_seed.cpp)
