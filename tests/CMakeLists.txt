# hikview_test(<name> LIBS <libraries> [SPLIT <test functions>])
# SPLIT registers slow, independent test functions one by one, so that they run in parallel.
function(hikview_test name)
    cmake_parse_arguments(arg "" "" "LIBS;SPLIT" ${ARGN})
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE Qt6::Test ${arg_LIBS})
    add_dependencies(${name} libvlc_runtime translations)
    if(arg_SPLIT)
        foreach(function IN LISTS arg_SPLIT)
            add_test(NAME ${name}.${function} COMMAND ${name} ${function})
            list(APPEND tests ${name}.${function})
        endforeach()
    else()
        add_test(NAME ${name} COMMAND ${name})
        set(tests ${name})
    endif()
    set_tests_properties(${tests} PROPERTIES
        TIMEOUT 60
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${qt_bin_dir}"
    )
endfunction()

hikview_test(tst_streamsource LIBS hikview_core)
hikview_test(tst_vlcplugins LIBS Qt6::Core)
hikview_test(tst_discovery LIBS hikview_discovery)
hikview_test(tst_mainwindow LIBS hikview_ui Qt6::Network)
hikview_test(tst_vlcplayer LIBS hikview_player Qt6::Network SPLIT
    retryDelayGrowsUpToTheLimit
    wrongPasswordIsNotRetried
    missingStreamIsReportedAndRetried
    closedPortIsReported
    silentDeviceTimesOut
    closeStopsRetrying
)
hikview_test(tst_isapi LIBS hikview_isapi)
hikview_test(tst_storage LIBS hikview_storage)
hikview_test(tst_system LIBS hikview_system)
hikview_test(tst_devicepanel LIBS hikview_ui)
hikview_test(tst_gridview LIBS hikview_ui)
hikview_test(tst_playback LIBS hikview_ui Qt6::Network)
hikview_test(tst_ptz LIBS hikview_ui Qt6::Network)
set_tests_properties(tst_mainwindow tst_devicepanel tst_gridview tst_playback tst_ptz PROPERTIES RESOURCE_LOCK window_focus)
set_tests_properties(tst_mainwindow tst_playback PROPERTIES TIMEOUT 120) # waits and plays in real time
