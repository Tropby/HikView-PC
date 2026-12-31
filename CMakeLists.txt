cmake_minimum_required(VERSION 3.25)
project(HikViewPC VERSION 0.14.0 LANGUAGES CXX RC)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "HikView-PC unterstützt nur Windows x64.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
# App, tests and libVLC share one directory, so everything starts without PATH tricks.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network Test LinguistTools)
include(cmake/LibVLC.cmake)

add_library(hikview_core STATIC
    src/core/Camera.h
    src/core/Device.cpp
    src/core/Device.h
    src/core/GridLayout.cpp
    src/core/GridLayout.h
    src/core/Recording.cpp
    src/core/Recording.h
    src/core/Scene.cpp
    src/core/Scene.h
    src/core/StreamSource.cpp
    src/core/StreamSource.h
)
target_include_directories(hikview_core PUBLIC src)
target_link_libraries(hikview_core PUBLIC Qt6::Core)

add_library(hikview_discovery STATIC
    src/discovery/DiscoveredDevice.cpp
    src/discovery/DiscoveredDevice.h
    src/discovery/DiscoveryMessages.cpp
    src/discovery/DiscoveryMessages.h
    src/discovery/DiscoveryService.cpp
    src/discovery/DiscoveryService.h
)
target_include_directories(hikview_discovery PUBLIC src)
target_link_libraries(hikview_discovery PUBLIC Qt6::Core Qt6::Network)

add_library(hikview_isapi STATIC
    src/isapi/DeviceLogin.cpp
    src/isapi/DeviceLogin.h
    src/isapi/IsapiMessages.cpp
    src/isapi/IsapiMessages.h
    src/isapi/IsapiRequest.cpp
    src/isapi/IsapiRequest.h
    src/isapi/MotionWatch.cpp
    src/isapi/MotionWatch.h
    src/isapi/ProgramStreamFilter.cpp
    src/isapi/ProgramStreamFilter.h
    src/isapi/PtzControl.cpp
    src/isapi/PtzControl.h
    src/isapi/RecordingDownload.cpp
    src/isapi/RecordingDownload.h
    src/isapi/RecordingSearch.cpp
    src/isapi/RecordingSearch.h
)
target_link_libraries(hikview_isapi PUBLIC hikview_core Qt6::Network)

add_library(hikview_storage STATIC
    src/storage/Backup.cpp
    src/storage/Backup.h
    src/storage/DeviceStore.cpp
    src/storage/DeviceStore.h
    src/storage/Json.cpp
    src/storage/Json.h
    src/storage/SceneStore.cpp
    src/storage/SceneStore.h
    src/storage/Secret.cpp
    src/storage/Secret.h
    src/storage/Settings.cpp
    src/storage/Settings.h
)
target_link_libraries(hikview_storage PUBLIC hikview_core PRIVATE bcrypt crypt32)

add_library(hikview_player STATIC
    src/player/FrameReader.cpp
    src/player/FrameReader.h
    src/player/SpeedRelay.cpp
    src/player/SpeedRelay.h
    src/player/VlcMedia.cpp
    src/player/VlcMedia.h
    src/player/VlcPlayer.cpp
    src/player/VlcPlayer.h
    src/player/VlcRecorder.cpp
    src/player/VlcRecorder.h
    src/player/VlcSession.cpp
    src/player/VlcSession.h
)
target_link_libraries(hikview_player
    PUBLIC hikview_core Qt6::Widgets
    PRIVATE Qt6::Network LibVLC::LibVLC
)

add_library(hikview_system STATIC
    src/system/KeepAwake.cpp
    src/system/KeepAwake.h
    src/system/LoadMonitor.cpp
    src/system/LoadMonitor.h
    src/system/SingleInstance.cpp
    src/system/SingleInstance.h
    src/system/TaskbarPreview.cpp
    src/system/TaskbarPreview.h
)
target_include_directories(hikview_system PUBLIC src)
target_link_libraries(hikview_system PUBLIC Qt6::Core PRIVATE pdh psapi ole32 uuid)

add_library(hikview_ui STATIC
    src/ui/BackupDialog.cpp
    src/ui/BackupDialog.h
    src/ui/CursorHider.cpp
    src/ui/CursorHider.h
    src/ui/DeviceDialog.cpp
    src/ui/DeviceDialog.h
    src/ui/DevicePanel.cpp
    src/ui/DevicePanel.h
    src/ui/Exporter.cpp
    src/ui/Exporter.h
    src/ui/ExportList.cpp
    src/ui/ExportList.h
    src/ui/GridView.cpp
    src/ui/GridView.h
    src/ui/Language.cpp
    src/ui/Language.h
    src/ui/LiveView.cpp
    src/ui/LiveView.h
    src/ui/LoadPanel.cpp
    src/ui/LoadPanel.h
    src/ui/LockDialog.cpp
    src/ui/LockDialog.h
    src/ui/LoginDialog.cpp
    src/ui/LoginDialog.h
    src/ui/MainWindow.cpp
    src/ui/MainWindow.h
    src/ui/PlaybackGrid.cpp
    src/ui/PlaybackGrid.h
    src/ui/PlaybackGroup.cpp
    src/ui/PlaybackGroup.h
    src/ui/PlaybackView.cpp
    src/ui/PlaybackView.h
    src/ui/PtzPanel.cpp
    src/ui/PtzPanel.h
    src/ui/RecordingTrack.cpp
    src/ui/RecordingTrack.h
    src/ui/SceneBar.cpp
    src/ui/SceneBar.h
    src/ui/Screenshot.cpp
    src/ui/Screenshot.h
    src/ui/SettingsDialog.cpp
    src/ui/SettingsDialog.h
    src/ui/Theme.cpp
    src/ui/Theme.h
    src/ui/TileFrame.cpp
    src/ui/TileFrame.h
    src/ui/TimeField.cpp
    src/ui/TimeField.h
    src/ui/Timeline.cpp
    src/ui/Timeline.h
    src/ui/UpdateCheck.cpp
    src/ui/UpdateCheck.h
)
target_link_libraries(hikview_ui PUBLIC
    hikview_player hikview_discovery hikview_isapi hikview_storage hikview_system
    PRIVATE dwmapi)

# Qt also uses the icon named IDI_ICON1 for the windows. The .ico is made from the .svg.
configure_file(resources/app.rc.in app.rc @ONLY)
add_executable(HikViewPC WIN32 src/main.cpp "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
target_link_libraries(HikViewPC PRIVATE hikview_ui)

foreach(target hikview_core hikview_discovery hikview_isapi hikview_player hikview_storage
        hikview_system hikview_ui HikViewPC)
    target_compile_options(${target} PRIVATE
        $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-Wall>
        $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-Wextra>)
endforeach()
target_compile_definitions(HikViewPC PRIVATE APP_VERSION="${PROJECT_VERSION}")
add_dependencies(HikViewPC libvlc_runtime translations)

# Copies the Qt DLLs next to the program so it can be started from Explorer.
get_target_property(qmake_path Qt6::qmake IMPORTED_LOCATION)
cmake_path(GET qmake_path PARENT_PATH qt_bin_dir)
add_custom_command(TARGET HikViewPC POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E env --modify "PATH=path_list_prepend:${qt_bin_dir}"
            "${qt_bin_dir}/windeployqt.exe" --verbose 0 --translations de
            --no-opengl-sw --no-system-d3d-compiler --compiler-runtime
            "$<TARGET_FILE:HikViewPC>"
    VERBATIM
)

# The languages besides German. "cmake --build --preset debug --target update_translations" brings
# the file up to date with the source code; Qt Linguist edits it.
set(translation "${CMAKE_SOURCE_DIR}/translations/hikview_en.ts")
set(translated "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/translations/hikview_en.qm")
add_custom_command(OUTPUT "${translated}"
    COMMAND Qt6::lrelease -silent "${translation}" -qm "${translated}"
    DEPENDS "${translation}"
    VERBATIM
)
add_custom_target(translations ALL DEPENDS "${translated}")
add_custom_target(update_translations
    COMMAND Qt6::lupdate "${CMAKE_SOURCE_DIR}/src" -no-obsolete -locations none
            -source-language de -target-language en -ts "${translation}"
    VERBATIM
)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
