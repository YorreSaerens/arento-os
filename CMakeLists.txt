cmake_minimum_required(VERSION 3.16)
project(ArentoOS VERSION 0.21.0 LANGUAGES CXX)

# Single source of truth for the Arento OS version (Settings, `arento version`, D-Bus notifications)
add_compile_definitions(ARENTO_VERSION="${PROJECT_VERSION}")
# Extra translation lookup location for builds configured with a custom prefix
add_compile_definitions(ARENTO_INSTALL_PREFIX="${CMAKE_INSTALL_PREFIX}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus OpenGL PrintSupport Network)
find_package(Qt6 QUIET COMPONENTS LinguistTools GuiPrivate)
find_package(X11 REQUIRED)
find_package(LayerShellQt 6 QUIET)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(WAYLAND_CLIENT QUIET wayland-client)
endif()

add_library(arento_core STATIC
    src/desktop.cpp
    src/desktop.h
    src/taskbar.cpp
    src/taskbar.h
    src/startmenu.cpp
    src/startmenu.h
    src/explorer.cpp
    src/explorer.h
    src/explorerextras.cpp
    src/explorerextras.h
    src/winwindow.cpp
    src/winwindow.h
    src/settings.cpp
    src/settingsextra.cpp
    src/appextras.cpp
    src/paintcanvas.cpp
    src/apptools.cpp
    src/systemtools.cpp
    src/assist.cpp
    src/shellextras.cpp
    src/devicesettings.cpp
    src/accesssettings.cpp
    src/appconnect.cpp
    src/settings.h
    src/systemdepth.cpp
    src/systemdepth.h
    src/settingspro.cpp
    src/settingspro.h
    src/proapps2.cpp
    src/proapps2.h
    src/proapps3.cpp
    src/proapps3.h
    src/storepro.cpp
    src/storepro.h
    src/gamingpro.cpp
    src/gamingpro.h
    src/hardwarepro.cpp
    src/hardwarepro.h
    src/powersecurity.cpp
    src/powersecurity.h
    src/recoverynetwork.cpp
    src/recoverynetwork.h
    src/a11yi18n.cpp
    src/a11yi18n.h
    src/aienterprise.cpp
    src/aienterprise.h
    src/uxoobe.cpp
    src/uxoobe.h
    src/qualityguard.cpp
    src/qualityguard.h
    src/icons.cpp
    src/icons.h
    src/fluentfont.cpp
    src/taskview.cpp
    src/powermenus.cpp
    src/powermenus.h
    src/useraccount.cpp
    src/useraccount.h
    src/contextmenu.cpp
    src/contextmenu.h
    src/fluentfont.h
    src/taskview.h
    src/fluentcalendar.cpp
    src/fluentcalendar.h
    src/popups.cpp
    src/popups.h
    src/x11tracker.cpp
    src/x11tracker.h
    src/taskmanager.cpp
    src/taskmanager.h
    src/appusage.cpp
    src/appusage.h
    src/maintenance.cpp
    src/maintenance.h
    src/autostart.cpp
    src/autostart.h
    src/windowsnap.cpp
    src/windowsnap.h
    src/toaststack.cpp
    src/toaststack.h
    src/uitranslate.cpp
    src/uitranslate.h
    src/mailbox.cpp
    src/mailbox.h
    src/photogallery.cpp
    src/photogallery.h
    src/newfile.cpp
    src/folderlook.cpp
    src/folderlook.h
    src/winparity.cpp
    src/winparity.h
    src/newfile.h
    src/apps.cpp
    src/apps.h
    src/store.cpp
    src/store.h
    src/acrylic.cpp
    src/acrylic.h
    src/fluentchrome.cpp
    src/fluentchrome.h
    src/snapoverlays.cpp
    src/snapoverlays.h
    src/gestures.cpp
    src/gestures.h
    src/screencast.cpp
    src/screencast.h
    src/fileops.cpp
    src/fileops.h
    src/dbusnotify.cpp
    src/dbusnotify.h
    src/winapps.cpp
    src/winapps.h
    src/vtscreen.cpp
    src/vtscreen.h
    src/terminalview.cpp
    src/terminalview.h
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
    src/asynctask.h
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
    src/idlelock.cpp
    src/idlelock.h
    src/waylandidle.cpp
    src/waylandidle.h
    src/waylandtoplevels.cpp
    src/waylandtoplevels.h
    src/proapps.cpp
    src/proapps.h
    src/theme.h
    src/pluginapi.h
    src/printhelper.cpp
    src/printhelper.h
    src/shellipc.cpp
    src/appprocess.cpp
    src/appprocess.h
    src/shellipc.h
)
target_include_directories(arento_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
# Windows 11 typography: Selawik (OFL) + Fluent UI System Icons (MIT), embedded
qt_add_resources(arento_core "arento_fonts"
    PREFIX "/fonts"
    BASE "assets/fonts"
    FILES
        assets/fonts/selawk.ttf
        assets/fonts/selawksl.ttf
        assets/fonts/selawkl.ttf
        assets/fonts/selawksb.ttf
        assets/fonts/selawkb.ttf
        assets/fonts/FluentSystemIcons-Regular.ttf
)
target_link_libraries(arento_core PUBLIC Qt6::Widgets Qt6::DBus Qt6::OpenGL Qt6::PrintSupport Qt6::Network X11::X11 util)
if(WAYLAND_CLIENT_FOUND AND TARGET Qt6::GuiPrivate)
    # ext-idle-notify-v1 (idle lock), and layer shell when LayerShellQt is absent
    target_include_directories(arento_core PUBLIC ${WAYLAND_CLIENT_INCLUDE_DIRS})
    target_link_libraries(arento_core PUBLIC ${WAYLAND_CLIENT_LIBRARIES} Qt6::GuiPrivate)
    target_compile_definitions(arento_core PUBLIC ARENTO_HAS_WAYLAND_CLIENT=1)
endif()
if(LayerShellQt_FOUND)
    target_link_libraries(arento_core PUBLIC LayerShellQt::Interface)
    target_compile_definitions(arento_core PUBLIC ARENTO_HAS_LAYERSHELLQT=1)
    message(STATUS "Arento OS: Wayland LayerShellQt6 enabled")
elseif(WAYLAND_CLIENT_FOUND AND TARGET Qt6::GuiPrivate)
    target_compile_definitions(arento_core PUBLIC ARENTO_HAS_WLR_LAYER_SHELL=1)
    message(STATUS "Arento OS: Native zwlr_layer_shell_v1 (wayland-client) enabled")
else()
    message(STATUS "Arento OS: Building without Wayland layer-shell dev headers (X11 EWMH struts active)")
endif()
target_compile_options(arento_core PRIVATE -Wall -Wextra)

add_executable(arento src/main.cpp)
target_link_libraries(arento PRIVATE arento_core)
target_compile_options(arento PRIVATE -Wall -Wextra)

enable_testing()
add_executable(test_arento tests/test_arento.cpp)
target_link_libraries(test_arento PRIVATE arento_core)
target_compile_options(test_arento PRIVATE -Wall -Wextra)
add_test(NAME arento_ui_and_core_tests COMMAND test_arento)
# Theme/packaging file check for the external-apps theme (needs only a POSIX sh)
find_program(ARENTO_SH sh)
if(ARENTO_SH)
    add_test(NAME arento_theme_files
             COMMAND ${ARENTO_SH} ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_theme_files.sh ${CMAKE_CURRENT_SOURCE_DIR})
endif()

if(Qt6LinguistTools_FOUND)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/translations")
    set_source_files_properties(
        translations/arento_en.ts translations/arento_nl.ts translations/arento_fr.ts translations/arento_de.ts
        PROPERTIES OUTPUT_LOCATION "${CMAKE_CURRENT_BINARY_DIR}/translations"
    )
    qt6_add_lrelease(arento
        TS_FILES translations/arento_en.ts translations/arento_nl.ts translations/arento_fr.ts translations/arento_de.ts
        QM_FILES_OUTPUT_VARIABLE ARENTO_QM_FILES
    )
    add_custom_target(arento_translations ALL DEPENDS ${ARENTO_QM_FILES})
    add_dependencies(arento arento_translations)
    add_dependencies(test_arento arento_translations) # one test reads them
    install(FILES ${ARENTO_QM_FILES} DESTINATION share/arento/translations)
endif()
