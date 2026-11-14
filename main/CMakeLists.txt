# the touch panel of the 10.1-inch board keeps no firmware of its own: the vendor's array
# has no licence to give away, so the one who builds makes main/jc8012p4a1c_touch.fw from
# the board's package (DGX-DI tools/gsl_firmware.py --range 1664x896), and only then the
# GSL3680 of that board can be started; a build without the file still builds and runs,
# with the touch of that board off (CLOCK_TOUCH_FW below tells touch.c which way it is)
set(TOUCH_FW)
if(CONFIG_BOARD_JC8012P4A1C)
    if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/jc8012p4a1c_touch.fw")
        set(TOUCH_FW "jc8012p4a1c_touch.fw")
    else()
        message(STATUS "No jc8012p4a1c_touch.fw: the touch of the 10.1-inch board is off, see the README")
    endif()
endif()

idf_component_register(SRCS "main.c" "display.c" "clock_face.c" "city_face.c" "net.c" "settings.c" "tzones.c"
                         "weather.c" "weather_face.c" "status_face.c"
                         "http_get.c" "location.c" "setup_screen.c" "webserver.c" "touch.c" "cp_ota.c"
                         EMBED_FILES ${TOUCH_FW}
                    INCLUDE_DIRS ".")

# touch.c takes the touch of the 10.1-inch board when its firmware is embedded above
if(TOUCH_FW)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC CLOCK_TOUCH_FW=1)
endif()

# the weather icons are made by dgx at build time from the Weather Icons font, 24 pixels high,
# with the symbols of the table of weather.c and no others
file(READ weather.c WEATHER_SOURCE)
string(REGEX MATCHALL "0xf[0-9a-f][0-9a-f][0-9a-f]" WEATHER_SYMBOLS "${WEATHER_SOURCE}")
list(REMOVE_DUPLICATES WEATHER_SYMBOLS)
set(WEATHER_FONT "-n weather_icons ${CMAKE_CURRENT_LIST_DIR}/../misc/weathericons-regular-webfont.ttf 24")
foreach(symbol ${WEATHER_SYMBOLS})
    string(APPEND WEATHER_FONT " ${symbol} ${symbol}")
endforeach()
set(WEATHER_FONT_LIST ${CMAKE_CURRENT_BINARY_DIR}/weather-icons.list)
file(CONFIGURE OUTPUT ${WEATHER_FONT_LIST} CONTENT "${WEATHER_FONT}\n" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS weather.c)
dgx_font_list(${WEATHER_FONT_LIST})
# the time behind the symbol while the forecast is leafed through: the dots of a font of dgx as they are
if(CONFIG_CLOCK_FORECAST)
    dgx_font_need(forecast_time DGX CasusDotView LETTERS "0123456789:")
endif()

# the table of time zones is made from the tz database of the machine that builds,
# the page of settings is cut into pieces at its %FIELDS%
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(WEB_TEMPLATE_HTML ${CMAKE_CURRENT_LIST_DIR}/../misc/index.html)
    set(WEB_TEMPLATE_SCRIPT ${CMAKE_CURRENT_LIST_DIR}/../misc/split_to_template.py)
    set(WEB_TEMPLATE_HEADER ${CMAKE_CURRENT_BINARY_DIR}/webserver_template.h)
    set(TZONES_SCRIPT ${CMAKE_CURRENT_LIST_DIR}/../misc/generate_tzones.py)
    set(TZONES_INCLUDE ${CMAKE_CURRENT_BINARY_DIR}/tzones_data.inc)

    if(DEFINED PYTHON AND NOT "${PYTHON}" STREQUAL "")
        set(BUILD_PYTHON ${PYTHON})
    else()
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        set(BUILD_PYTHON ${Python3_EXECUTABLE})
    endif()

    add_custom_command(
        OUTPUT ${TZONES_INCLUDE}
        COMMAND ${BUILD_PYTHON} ${TZONES_SCRIPT} build ${TZONES_INCLUDE}
        DEPENDS ${TZONES_SCRIPT}
        VERBATIM
    )
    add_custom_command(
        OUTPUT ${WEB_TEMPLATE_HEADER}
        COMMAND ${BUILD_PYTHON} ${WEB_TEMPLATE_SCRIPT} ${WEB_TEMPLATE_HTML} ${WEB_TEMPLATE_HEADER}
        DEPENDS ${WEB_TEMPLATE_HTML} ${WEB_TEMPLATE_SCRIPT}
        VERBATIM
    )
    add_custom_target(tzones_include DEPENDS ${TZONES_INCLUDE})
    add_custom_target(webserver_template DEPENDS ${WEB_TEMPLATE_HEADER})
    add_dependencies(${COMPONENT_LIB} tzones_include webserver_template)
    set_source_files_properties(tzones.c PROPERTIES OBJECT_DEPENDS ${TZONES_INCLUDE})
    set_source_files_properties(webserver.c PROPERTIES OBJECT_DEPENDS ${WEB_TEMPLATE_HEADER})
    target_include_directories(${COMPONENT_LIB} PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
endif()
