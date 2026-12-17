cmake_minimum_required(VERSION 3.16)

project(SerialTerminalSim VERSION 0.1 LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets SerialPort Charts PrintSupport CorePrivate)

include(../../cmake/sources.cmake)

qt_add_executable(SerialTerminalSim
    ${ST_ROOT}/src/main.cpp
    fakeserialconnection.cpp
    ${ST_UI_SOURCES}
    ${ST_CORE_SOURCES}
    ${ST_IO_SOURCES}
    ${ST_QXLSX_SOURCES}
    ${ST_QXLSX_HEADERS}
)

target_include_directories(SerialTerminalSim PRIVATE ${ST_INCLUDE_DIRS})
target_link_libraries(SerialTerminalSim PRIVATE ${ST_QT_LIBRARIES})

set_target_properties(SerialTerminalSim PROPERTIES WIN32_EXECUTABLE TRUE)
