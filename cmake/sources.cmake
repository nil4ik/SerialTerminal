set(ST_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)

set(ST_UI_SOURCES
    ${ST_ROOT}/src/ui/mainwindow.h
    ${ST_ROOT}/src/ui/mainwindow.cpp
    ${ST_ROOT}/src/ui/mainwindow.ui
    ${ST_ROOT}/src/ui/settingsdialog.h
    ${ST_ROOT}/src/ui/settingsdialog.cpp
    ${ST_ROOT}/src/ui/settingsdialog.ui
    ${ST_ROOT}/src/ui/graphdialog.h
    ${ST_ROOT}/src/ui/graphdialog.cpp
    ${ST_ROOT}/src/ui/graphdialog.ui
)

set(ST_CORE_SOURCES
    ${ST_ROOT}/src/core/appsettings.h
    ${ST_ROOT}/src/core/terminalbuffer.h
    ${ST_ROOT}/src/core/terminalbuffer.cpp
    ${ST_ROOT}/src/core/fieldprocessor.h
    ${ST_ROOT}/src/core/fieldprocessor.cpp
    ${ST_ROOT}/src/core/datastore.h
    ${ST_ROOT}/src/core/datastore.cpp
)

set(ST_IO_SOURCES
    ${ST_ROOT}/src/io/serialconnection.h
    ${ST_ROOT}/src/io/datarecorder.h
    ${ST_ROOT}/src/io/datarecorder.cpp
    ${ST_ROOT}/src/io/exporter.h
    ${ST_ROOT}/src/io/exporter.cpp
    ${ST_ROOT}/src/io/profilemanager.h
    ${ST_ROOT}/src/io/profilemanager.cpp
)

file(GLOB ST_QXLSX_SOURCES ${ST_ROOT}/third_party/QXlsx/source/*.cpp)
file(GLOB ST_QXLSX_HEADERS ${ST_ROOT}/third_party/QXlsx/header/*.h)

set(ST_INCLUDE_DIRS
    ${ST_ROOT}/src/ui
    ${ST_ROOT}/src/core
    ${ST_ROOT}/src/io
    ${ST_ROOT}/third_party/QXlsx/header
)

set(ST_QT_LIBRARIES
    Qt6::Widgets
    Qt6::SerialPort
    Qt6::Charts
    Qt6::PrintSupport
    Qt6::CorePrivate
)
