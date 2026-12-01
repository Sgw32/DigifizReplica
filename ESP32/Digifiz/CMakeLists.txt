# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.16)

# Hardcoded firmware layout selector. Change only this value to build the
# expanded firmware; it also becomes a preprocessor definition for the code.
set(DIGIFIZ_PARTITION_LAYOUT_MB 4)

if(DIGIFIZ_PARTITION_LAYOUT_MB EQUAL 4)
    set(SDKCONFIG "${CMAKE_CURRENT_LIST_DIR}/sdkconfig_4mb")
    set(DIGIFIZ_PARTITION_LAYOUT_DEFINE DIGIFIZ_PARTITION_LAYOUT_4MB=1)
elseif(DIGIFIZ_PARTITION_LAYOUT_MB EQUAL 8)
    set(SDKCONFIG "${CMAKE_CURRENT_LIST_DIR}/sdkconfig_8mb")
    set(DIGIFIZ_PARTITION_LAYOUT_DEFINE DIGIFIZ_PARTITION_LAYOUT_8MB=1)
else()
    message(FATAL_ERROR "DIGIFIZ_PARTITION_LAYOUT_MB must be either 4 or 8")
endif()

list(APPEND EXTRA_COMPONENT_DIRS ../components/nvs_wifi_connect/)
list(APPEND EXTRA_COMPONENT_DIRS components/xparam/)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(Digifiz)

idf_build_set_property(COMPILE_DEFINITIONS
    "DIGIFIZ_PARTITION_LAYOUT_MB=${DIGIFIZ_PARTITION_LAYOUT_MB};${DIGIFIZ_PARTITION_LAYOUT_DEFINE}"
    APPEND)
