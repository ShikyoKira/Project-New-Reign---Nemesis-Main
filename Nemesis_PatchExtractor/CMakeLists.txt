cmake_minimum_required(VERSION 3.20)

project(Nemesis_PatchExtractor VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS_RELEASE "-O3")

find_package(Qt6 6.9 REQUIRED COMPONENTS Quick ShaderTools Multimedia Widgets)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(NEMESIS_APP_DIR "${CMAKE_SOURCE_DIR}/Nemesis_App")

set(HeaderFiles
    "include/PatchExtractorController.h"
    "include/PatchExtractorModel.h"
    "${NEMESIS_APP_DIR}/include/Translator.h"
    "${NEMESIS_APP_DIR}/include/WindowBlurHelper.h"
)
source_group("Header Files" FILES ${HeaderFiles})

set(SourceFiles
    "src/PatchExtractorController.cpp"
    "src/PatchExtractorModel.cpp"
    "${NEMESIS_APP_DIR}/src/Translator.cpp"
    "${NEMESIS_APP_DIR}/src/WindowBlurHelper.cpp"
)
source_group("Source Files" FILES ${SourceFiles})

set_source_files_properties(
    "${NEMESIS_APP_DIR}/resources/exit-button.png"
    PROPERTIES QT_RESOURCE_ALIAS "resources/exit-button.png"
)
set_source_files_properties(
    "${NEMESIS_APP_DIR}/resources/logo-x-text.png"
    PROPERTIES QT_RESOURCE_ALIAS "resources/logo-x-text.png"
)
set_source_files_properties(
    "${NEMESIS_APP_DIR}/resources/logo.png"
    PROPERTIES QT_RESOURCE_ALIAS "resources/logo.png"
)
set_source_files_properties(
    "${NEMESIS_APP_DIR}/resources/icon-x.png"
    PROPERTIES QT_RESOURCE_ALIAS "resources/icon-x.png"
)

qt_standard_project_setup()
qt_policy(SET QTP0001 NEW)

qt_add_executable(${PROJECT_NAME}
    "src/main.cpp"
)

qt_add_shaders(${PROJECT_NAME} "PatchExtractorShaders"
    PREFIX "/"
    BASE "${NEMESIS_APP_DIR}"
    FILES
        "${NEMESIS_APP_DIR}/shaders/ProgressBarCorners.frag"
        "${NEMESIS_APP_DIR}/shaders/ProgressBarCorners.vert"
        "${NEMESIS_APP_DIR}/shaders/ProgressBarFill.frag"
        "${NEMESIS_APP_DIR}/shaders/ProgressBarFill.vert"
)

qt_add_resources(${PROJECT_NAME} "PatchExtractorResources"
    PREFIX "/"
    FILES
        "${NEMESIS_APP_DIR}/resources/exit-button.png"
        "${NEMESIS_APP_DIR}/resources/logo-x-text.png"
        "${NEMESIS_APP_DIR}/resources/logo.png"
        "${NEMESIS_APP_DIR}/resources/icon-x.png"
)

qt_add_qml_module(${PROJECT_NAME}
    URI ${PROJECT_NAME}
    VERSION 1.0
    QML_FILES
        "qml/Main.qml"
        "qml/NemesisButton.qml"
        "qml/NemesisCheckBox.qml"
        "qml/NemesisScrollBar.qml"
    SOURCES
        ${HeaderFiles}
        ${SourceFiles}
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    OUTPUT_NAME "NemesisX"
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE_ICON "${NEMESIS_APP_DIR}/resources/icon.icns"
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

target_include_directories(${PROJECT_NAME}
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${NEMESIS_APP_DIR}/include>
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        Qt6::Quick
        Qt6::Widgets
        Nemesis::Havok
)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE "/bigobj")
    target_link_options(${PROJECT_NAME} PRIVATE "/WHOLEARCHIVE:$<TARGET_FILE:Nemesis::Havok>")
elseif(AppleClang)
    target_link_options(${PROJECT_NAME} PRIVATE "-Wl,-force_load,$<TARGET_FILE:Nemesis::Havok>")
else()
    target_link_options(${PROJECT_NAME} PRIVATE "-Wl,--whole-archive,$<TARGET_FILE:Nemesis::Havok>,--no-whole-archive")
endif()

include(GNUInstallDirs)
install(TARGETS ${PROJECT_NAME}
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(WIN32)
    target_sources(${PROJECT_NAME} PRIVATE "${NEMESIS_APP_DIR}/resources/app-x.rc")
    target_link_libraries(${PROJECT_NAME} PRIVATE dwmapi runtimeobject ole32 dxguid)

    if(MSVC)
        target_compile_options(${PROJECT_NAME} PRIVATE $<$<NOT:$<CONFIG:Debug>>:/Gy>)
        target_link_options(${PROJECT_NAME} PRIVATE $<$<NOT:$<CONFIG:Debug>>:/OPT:REF /OPT:ICF>)
    endif()

    find_program(WINDEPLOYQT_EXE windeployqt6
        PATHS "$ENV{QtPath}/bin" "$ENV{QT6_INSTALL_DIR}/bin"
        NO_DEFAULT_PATH
        DOC "Path to windeployqt6.exe"
    )

    if(WINDEPLOYQT_EXE)
        set(APP_EXE_PATH "$<TARGET_FILE:${PROJECT_NAME}>")
        set(DEPLOY_ROOT "${CMAKE_BINARY_DIR}/Deploy")
        set(DEPLOY_DIR "${DEPLOY_ROOT}/${PROJECT_NAME}")
        file(MAKE_DIRECTORY "${DEPLOY_DIR}")

        add_custom_command(
            TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${WINDEPLOYQT_EXE} --dir "${DEPLOY_DIR}" --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/qml" ${APP_EXE_PATH}
            COMMENT "Running windeployqt6 to prepare deployment files for ${PROJECT_NAME}"
        )
    endif()
elseif(UNIX AND NOT APPLE)
    target_link_libraries(${PROJECT_NAME} PRIVATE ${CMAKE_DL_LIBS})

    install(FILES "${NEMESIS_APP_DIR}/resources/icon-x.png"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/resources/"
        RENAME "icon.png"
    )

    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/resources/app.desktop.in" "${CMAKE_CURRENT_BINARY_DIR}/resources/app.desktop" @ONLY)

    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/resources/app.desktop"
        DESTINATION "${CMAKE_INSTALL_DATADIR}"
    )
endif()
