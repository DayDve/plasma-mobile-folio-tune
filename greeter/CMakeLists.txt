# SPDX-FileCopyrightText: 2026 DayDve <daydve@smbit.pro>
# SPDX-License-Identifier: GPL-2.0-or-later

# Login screen for greetd made of the lock screen's own PIN pad.
cmake_minimum_required(VERSION 3.24)
project(plasma-mobile-greeter LANGUAGES CXX)

set(QT_MAJOR_VERSION 6)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(ECM REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick)
find_package(KF6 REQUIRED COMPONENTS Config I18n)

add_executable(plasma-mobile-greeter main.cpp greetdclient.cpp)
qt_add_resources(plasma-mobile-greeter qml PREFIX "/" FILES Greeter.qml)
target_link_libraries(plasma-mobile-greeter PRIVATE
    Qt::Core Qt::Gui Qt::Network Qt::Qml Qt::Quick KF6::ConfigCore KF6::I18n KF6::I18nQml)
install(TARGETS plasma-mobile-greeter DESTINATION ${KDE_INSTALL_FULL_LIBEXECDIR})

set(GREETER ${KDE_INSTALL_FULL_LIBEXECDIR}/plasma-mobile-greeter)
configure_file(plasma-mobile-greeter-session.in plasma-mobile-greeter-session @ONLY)
configure_file(plasma-mobile-greeter.conf.in plasma-mobile-greeter.conf @ONLY)
configure_file(greetd.toml.in plasma-mobile-greeter.toml @ONLY)
configure_file(plasma-mobile-login-splash.in plasma-mobile-login-splash @ONLY)
configure_file(plasma-mobile-login-splash.service.in plasma-mobile-login-splash.service @ONLY)
configure_file(plasma-mobile-login-splash-kwin.conf.in plasma-mobile-login-splash.conf @ONLY)
install(PROGRAMS plasma-mobile-greeter-settings ${CMAKE_CURRENT_BINARY_DIR}/plasma-mobile-greeter-session ${CMAKE_CURRENT_BINARY_DIR}/plasma-mobile-login-splash DESTINATION ${KDE_INSTALL_FULL_LIBEXECDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/plasma-mobile-greeter.toml DESTINATION /etc/greetd)
install(FILES kwinrc DESTINATION ${KDE_INSTALL_FULL_DATADIR}/plasma-mobile-greeter/xdg)
install(FILES plasma-mobile-greeter.pam DESTINATION /etc/pam.d RENAME plasma-mobile-greeter)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/plasma-mobile-greeter.conf DESTINATION /usr/lib/systemd/system/greetd.service.d)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/plasma-mobile-login-splash.service DESTINATION /usr/lib/systemd/system)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/plasma-mobile-login-splash.conf DESTINATION /usr/lib/systemd/user/plasma-kwin_wayland.service.d)
install(FILES plymouth-quit-greeter.conf DESTINATION /usr/lib/systemd/system/plymouth-quit.service.d RENAME plasma-mobile-greeter.conf)
install(FILES plymouth-quit-greeter.conf DESTINATION /usr/lib/systemd/system/plymouth-quit-wait.service.d RENAME plasma-mobile-greeter.conf)
