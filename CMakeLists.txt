cmake_minimum_required(VERSION 3.19)
project(pseudocod-editor VERSION 0.1.0 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets)

qt_standard_project_setup()

qt_add_executable(notepad1
    WIN32 MACOSX_BUNDLE
    main.cpp
    notepad.cpp
    notepad.h
    notepad.ui
)

add_executable(pseudocode_interpreter
    pseudocode_interpreter.cpp
)

set_target_properties(notepad1 PROPERTIES OUTPUT_NAME pseudocod-editor)
add_dependencies(notepad1 pseudocode_interpreter)

target_link_libraries(notepad1
    PRIVATE
        Qt::Core
        Qt::Widgets
)

target_include_directories(notepad1 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

install(TARGETS notepad1
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

install(TARGETS pseudocode_interpreter
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)


if(MINGW)
    get_filename_component(MINGW_RUNTIME_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
    install(FILES
        "${MINGW_RUNTIME_DIR}/libgcc_s_seh-1.dll"
        "${MINGW_RUNTIME_DIR}/libstdc++-6.dll"
        "${MINGW_RUNTIME_DIR}/libwinpthread-1.dll"
        DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()


if(WIN32)
    install(FILES packaging/README-windows.md DESTINATION .)
else()
    install(PROGRAMS packaging/install.sh DESTINATION .)
    install(FILES packaging/README.md DESTINATION .)
endif()

if(APPLE OR WIN32)
    qt_generate_deploy_app_script(
        TARGET notepad1
        OUTPUT_SCRIPT deploy_script
        NO_UNSUPPORTED_PLATFORM_ERROR
    )
    install(SCRIPT ${deploy_script})
endif()

set(CPACK_PACKAGE_NAME "pseudocod-editor")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
if(WIN32)
    set(CPACK_PACKAGE_FILE_NAME
        "${CPACK_PACKAGE_NAME}-${PROJECT_VERSION}-windows-x86_64")
    set(CPACK_GENERATOR "ZIP")
else()
    set(CPACK_PACKAGE_FILE_NAME
        "${CPACK_PACKAGE_NAME}-${PROJECT_VERSION}-fedora-${CMAKE_SYSTEM_PROCESSOR}")
    set(CPACK_GENERATOR "TGZ")
endif()
include(CPack)
