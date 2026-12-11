cmake_minimum_required(VERSION 3.21)

project(Inkling VERSION 1.3.0 DESCRIPTION "Fast, tabbed notepad" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(INKLING_SPELLCHECK "Enable Hunspell spell checking" ON)
option(INKLING_TESTS "Build the test suite" OFF)
option(INKLING_LTO "Link-time optimization for release builds" ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network PrintSupport)
if(UNIX AND NOT APPLE)
    # recently-used.xbel
    find_package(Qt6 REQUIRED COMPONENTS Xml)
endif()

# --- Hunspell (optional) ------------------------------------------------------
set(INKLING_HAVE_HUNSPELL OFF)
if(INKLING_SPELLCHECK)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(HUNSPELL QUIET IMPORTED_TARGET hunspell)
    endif()
    if(HUNSPELL_FOUND)
        set(INKLING_HAVE_HUNSPELL ON)
        set(HUNSPELL_TARGET PkgConfig::HUNSPELL)
    else()
        find_path(HUNSPELL_INCLUDE_DIR hunspell/hunspell.hxx)
        find_library(HUNSPELL_LIBRARY NAMES hunspell hunspell-1.7 libhunspell)
        if(HUNSPELL_INCLUDE_DIR AND HUNSPELL_LIBRARY)
            add_library(hunspell_ext UNKNOWN IMPORTED)
            set_target_properties(hunspell_ext PROPERTIES
                IMPORTED_LOCATION "${HUNSPELL_LIBRARY}"
                INTERFACE_INCLUDE_DIRECTORIES "${HUNSPELL_INCLUDE_DIR}")
            set(INKLING_HAVE_HUNSPELL ON)
            set(HUNSPELL_TARGET hunspell_ext)
        endif()
    endif()
    if(NOT INKLING_HAVE_HUNSPELL)
        message(STATUS "Hunspell not found: spell checking disabled")
    endif()
endif()

# --- Core library (editor engine, shared with the tests) ---------------------
add_library(inkling_core STATIC
    src/mdcodec.h src/mdcodec.cpp
    src/textops.h src/textops.cpp
    src/editor.h src/editor.cpp
    src/spell.h src/spell.cpp
    src/syntax.h src/syntax.cpp
    src/images.h src/images.cpp
)
target_include_directories(inkling_core PUBLIC src)
target_link_libraries(inkling_core PUBLIC Qt6::Widgets Qt6::Network)
if(INKLING_HAVE_HUNSPELL)
    target_compile_definitions(inkling_core PUBLIC INKLING_HAVE_HUNSPELL)
    target_link_libraries(inkling_core PUBLIC ${HUNSPELL_TARGET})
endif()

# --- Application ---------------------------------------------------------------
add_library(inkling_app STATIC
    src/app.h src/app.cpp
    src/settings.h src/settings.cpp
    src/theme.h src/theme.cpp
    src/i18n.h src/i18n.cpp
    src/icons.h src/icons.cpp
    src/document.h src/document.cpp
    src/session.h src/session.cpp
    src/actions.h src/actions.cpp
    src/tabbar.h src/tabbar.cpp
    src/header.h src/header.cpp
    src/mainwindow.h src/mainwindow.cpp
    src/docpage.h src/docpage.cpp
    src/findbar.h src/findbar.cpp
    src/statusbar.h src/statusbar.cpp
    src/formatbar.h src/formatbar.cpp
    src/outline.h src/outline.cpp
    src/commandpalette.h src/commandpalette.cpp
    src/preferences.h src/preferences.cpp
    src/historydialog.h src/historydialog.cpp
    src/dialogs.h src/dialogs.cpp
    src/framedialog.h src/framedialog.cpp
    src/winframe.h src/winframe.cpp
    src/updates.h src/updates.cpp
    src/platform.h src/platform.cpp
)
target_link_libraries(inkling_app PUBLIC inkling_core Qt6::Widgets Qt6::Network Qt6::PrintSupport)
target_compile_definitions(inkling_app PUBLIC INKLING_VERSION="${PROJECT_VERSION}")
if(WIN32)
    target_link_libraries(inkling_app PUBLIC dwmapi user32 shell32 ole32 uuid propsys shlwapi)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(inkling_app PUBLIC Qt6::Xml)
endif()

set(APP_SOURCES src/main.cpp resources/inkling.qrc)
if(WIN32)
    list(APPEND APP_SOURCES packaging/windows/inkling.rc)
endif()
qt_add_executable(inkling WIN32 ${APP_SOURCES})
target_link_libraries(inkling PRIVATE inkling_app)

foreach(t inkling inkling_core inkling_app)
    target_compile_definitions(${t} PRIVATE QT_NO_KEYWORDS QT_USE_QSTRINGBUILDER)
    if(MSVC)
        target_compile_options(${t} PRIVATE /W4 /utf-8 /permissive-)
    else()
        target_compile_options(${t} PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
    endif()
endforeach()

if(INKLING_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release")
    include(CheckIPOSupported)
    check_ipo_supported(RESULT ipo_ok OUTPUT ipo_msg)
    if(ipo_ok)
        set_property(TARGET inkling inkling_core inkling_app PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    endif()
endif()

# --- Install (Linux desktop integration) ----------------------------------
if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    install(TARGETS inkling RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES packaging/linux/inkling.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES packaging/linux/inkling.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
    install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/inkling)
    foreach(size 16 32 48 64 128 256 512)
        install(FILES resources/icons/inkling-${size}.png
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
                RENAME inkling.png)
    endforeach()
elseif(WIN32)
    install(TARGETS inkling RUNTIME DESTINATION .)
endif()

# --- Linux packages: cpack -G DEB / cpack -G RPM -------------------------------
# Build on the distribution the package is for (dependencies come from it).
if(UNIX AND NOT APPLE)
    set(CPACK_PACKAGE_NAME inkling)
    set(CPACK_PACKAGE_VENDOR Inkling)
    set(CPACK_PACKAGE_CONTACT "Inkling <https://github.com/Amariless/Inkling-releases/issues>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Fast, tabbed notepad that never loses what you write")
    set(CPACK_PACKAGE_DESCRIPTION "A tabbed notepad for plain text and Markdown that keeps every note,\nsaved or not, across restarts.")
    set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/Amariless/Inkling-releases")
    set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
    set(CPACK_STRIP_FILES ON)
    # Debian / Ubuntu
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_DEBIAN_PACKAGE_SECTION editors)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "qt6-wayland | libqt6waylandclient6")
    set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "hunspell-en-us | hunspell-dictionary, qt6-image-formats-plugins, qt6-svg-plugins, qt6-translations-l10n")
    # Fedora / openSUSE
    set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
    set(CPACK_RPM_PACKAGE_LICENSE MIT)
    set(CPACK_RPM_PACKAGE_GROUP Applications/Editors)
    set(CPACK_RPM_PACKAGE_URL "${CPACK_PACKAGE_HOMEPAGE_URL}")
    set(CPACK_RPM_PACKAGE_AUTOREQ ON)
    set(CPACK_RPM_PACKAGE_SUGGESTS "hunspell-en-US, qt6-qtimageformats, qt6-qtsvg")
    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
        /usr/share/applications /usr/share/metainfo /usr/share/icons /usr/share/icons/hicolor)
    include(CPack)
endif()

# --- Tests --------------------------------------------------------------------
if(INKLING_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(test_inkling tests/test_inkling.cpp)
    target_link_libraries(test_inkling PRIVATE inkling_core Qt6::Test)
    add_test(NAME test_inkling COMMAND test_inkling)
    qt_add_executable(test_app tests/test_app.cpp resources/inkling.qrc)
    target_link_libraries(test_app PRIVATE inkling_app Qt6::Test)
    add_test(NAME test_app COMMAND test_app)
    set_tests_properties(test_inkling test_app PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
