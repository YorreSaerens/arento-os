cmake_minimum_required(VERSION 3.16)
project(ArentoOS LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus)
find_package(Qt6 QUIET COMPONENTS LinguistTools)
find_package(X11 REQUIRED)

add_library(arento_core STATIC
    src/desktop.cpp
    src/desktop.h
    src/taskbar.cpp
    src/taskbar.h
    src/startmenu.cpp
    src/startmenu.h
    src/explorer.cpp
    src/explorer.h
    src/winwindow.cpp
    src/winwindow.h
    src/settings.cpp
    src/settings.h
    src/icons.cpp
    src/icons.h
    src/popups.cpp
    src/popups.h
    src/x11tracker.cpp
    src/x11tracker.h
    src/taskmanager.cpp
    src/taskmanager.h
    src/apps.cpp
    src/apps.h
    src/store.cpp
    src/store.h
    src/acrylic.cpp
    src/acrylic.h
    src/snapoverlays.cpp
    src/snapoverlays.h
    src/fileops.cpp
    src/fileops.h
    src/dbusnotify.cpp
    src/dbusnotify.h
    src/winapps.cpp
    src/winapps.h
    src/gaming.cpp
    src/gaming.h
    src/hardware.cpp
    src/hardware.h
    src/security.cpp
    src/security.h
    src/recovery.cpp
    src/recovery.h
    src/network.cpp
    src/network.h
    src/accessibility.cpp
    src/accessibility.h
    src/powertoys.cpp
    src/powertoys.h
    src/asyncproc.h
    src/globalhotkeys.cpp
    src/globalhotkeys.h
    src/snihost.cpp
    src/snihost.h
    src/settingsdaemon.cpp
    src/settingsdaemon.h
    src/appindex.cpp
    src/appindex.h
    src/sysapps.cpp
    src/sysapps.h
    src/aiassistant.cpp
    src/aiassistant.h
    src/builtinapps.cpp
    src/builtinapps.h
    src/sysbackends.cpp
    src/sysbackends.h
    src/displaybackend.cpp
    src/displaybackend.h
    src/soundeffects.cpp
    src/soundeffects.h
    src/proapps.cpp
    src/proapps.h
    src/theme.h
    src/pluginapi.h
)
target_include_directories(arento_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(arento_core PUBLIC Qt6::Widgets Qt6::DBus X11::X11)
target_compile_options(arento_core PRIVATE -Wall -Wextra)

add_executable(arento src/main.cpp)
target_link_libraries(arento PRIVATE arento_core)
target_compile_options(arento PRIVATE -Wall -Wextra)

enable_testing()
add_executable(test_arento tests/test_arento.cpp)
target_link_libraries(test_arento PRIVATE arento_core)
target_compile_options(test_arento PRIVATE -Wall -Wextra)
add_test(NAME arento_ui_and_core_tests COMMAND test_arento)

if(Qt6LinguistTools_FOUND)
    qt6_add_lrelease(arento
        TS_FILES translations/arento_en.ts translations/arento_nl.ts
        QM_FILES_OUTPUT_VARIABLE ARENTO_QM_FILES
    )
endif()
