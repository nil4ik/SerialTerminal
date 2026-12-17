find_package(Qt6 REQUIRED COMPONENTS Test)

add_library(serialterminal_testlib STATIC
    ${ST_CORE_SOURCES}
    ${ST_IO_SOURCES}
    ${ST_ROOT}/src/io/serialconnection.cpp
    ${ST_ROOT}/src/ui/settingsdialog.h
    ${ST_ROOT}/src/ui/settingsdialog.cpp
    ${ST_ROOT}/src/ui/settingsdialog.ui
    ${ST_QXLSX_SOURCES}
    ${ST_QXLSX_HEADERS}
)

target_include_directories(serialterminal_testlib PUBLIC ${ST_INCLUDE_DIRS})
target_link_libraries(serialterminal_testlib PUBLIC ${ST_QT_LIBRARIES})

function(st_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE serialterminal_testlib Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endfunction()

st_add_test(tst_terminalbuffer)
st_add_test(tst_fieldprocessor)
st_add_test(tst_datastore)
st_add_test(tst_profilemanager)
st_add_test(tst_exporter)
st_add_test(tst_performance)
