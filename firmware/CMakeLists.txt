# HiveSense – ESP-IDF project
cmake_minimum_required(VERSION 3.16)

# Firmware version (logged at boot and in status emails; CI checks it against
# the release tag vX.Y.Z)
set(PROJECT_VER "3.1.0")

# Local, git-ignored credentials are layered on top of the committed defaults.
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/secrets.defaults")
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;secrets.defaults")
else()
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(hivesense)
