cmake_minimum_required(VERSION 3.22)

# The board is named once, by a preset of CMakePresets.json or by -D BOARD=<board>: its settings,
# sdkconfig.defaults.<board>, which tools/board_select.py of jef-sure/boards writes here, are read
# before the clock's own, and its sdkconfig is sdkconfig.<board> beside them. A -D SDKCONFIG_DEFAULTS=...
# on the command line wins.
set(BOARD "" CACHE STRING "a board of the clock: its file sdkconfig.defaults.<board>")
if(NOT SDKCONFIG_DEFAULTS)
    if(NOT BOARD)
        # cmake with no preset, as the build of the ESP-IDF extension with no project configuration chosen, builds none of the boards
        message(FATAL_ERROR "no board chosen: this configuration has no BOARD. In VS Code choose one: ESP-IDF: Select Project "
                            "Configuration, or CMake: Select Configure Preset. On ESP-IDF 6 idf.py build builds the current board "
                            "and idf.py --preset <board> build another; on ESP-IDF 5 idf.py -B build/<board> "
                            "-D SDKCONFIG=sdkconfig.<board> -D BOARD=<board> build.")
    endif()
    if(NOT EXISTS ${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults.${BOARD})
        message(FATAL_ERROR "no sdkconfig.defaults.${BOARD} here: run board_select.py ${BOARD} . of jef-sure/boards")
    endif()
    # the file of the board names its target; set-target asks another into the build directory of this board
    file(STRINGS ${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults.${BOARD} BOARD_TARGET REGEX "^CONFIG_IDF_TARGET=")
    string(REGEX REPLACE "^CONFIG_IDF_TARGET=\"(.*)\"$" "\\1" BOARD_TARGET "${BOARD_TARGET}")
    if(IDF_TARGET AND BOARD_TARGET AND NOT IDF_TARGET STREQUAL BOARD_TARGET)
        message(FATAL_ERROR "${BOARD} is built for ${BOARD_TARGET}, and this configuration is for ${IDF_TARGET}: a board builds by "
                            "its own preset, idf.py --preset <board> build, or in VS Code ESP-IDF: Select Project Configuration. "
                            "set-target, or -D BOARD with the preset of another board, chooses no board.")
    endif()
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults.${BOARD}" "sdkconfig.defaults")
endif()

# ESP-IDF 5 needs settings of its own beside the common ones
include($ENV{IDF_PATH}/tools/cmake/version.cmake)
if(IDF_VERSION_MAJOR LESS 6)
    list(APPEND SDKCONFIG_DEFAULTS "sdkconfig.defaults.idf5")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# each board its own versions of the components, not tracked as dependencies.lock is not
if(BOARD)
    idf_build_set_property(DEPENDENCIES_LOCK ${CMAKE_CURRENT_LIST_DIR}/dependencies.lock.${BOARD})
endif()
project(handwritten-clock)
