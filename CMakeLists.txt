cmake_minimum_required(VERSION 3.22)

# codecraft_config 默认从工程目录的上两级找 target.json，本仓工程就在根目录，所以显式指定。
set(CODECRAFT_CONFIG_TARGET_FILE "${CMAKE_CURRENT_LIST_DIR}/target.json")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(XIAO-Shell-Sense)
