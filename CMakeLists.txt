cmake_minimum_required (VERSION 3.20)

project("Project_New_Reign_Nemesis" LANGUAGES CXX)

include(CTest)

add_subdirectory("Nemesis_App")
add_subdirectory("Nemesis_Core_Engine")
add_subdirectory("Nemesis_Havok")
add_subdirectory("Nemesis_PatchExtractor")

set(NEMESIS_TEST_ENV_DIR
    "${CMAKE_SOURCE_DIR}/test environment テースト"
    CACHE PATH "Path to local Nemesis test environment root"
)

add_custom_target(sync_test_env
    COMMAND "${CMAKE_COMMAND}"
        "-DNEMESIS_TEST_ENV_DIR=${NEMESIS_TEST_ENV_DIR}"
        "-DNEMESIS_ASSETS_DIR=${CMAKE_SOURCE_DIR}/assets/nemesis_engine"
        "-DNEMESIS_DEPLOY_DIR=${CMAKE_BINARY_DIR}/Deploy"
        "-DNEMESIS_APP_BIN=$<TARGET_FILE:Nemesis_App>"
        "-DNEMESIS_EXTRACTOR_BIN=$<TARGET_FILE:Nemesis_PatchExtractor>"
        "-DNEMESIS_ENGINE_BIN=$<TARGET_FILE:Nemesis_Engine>"
        "-DNEMESIS_HAVOK_BIN=$<TARGET_FILE:Nemesis_Havok>"
        "-DNEMESIS_ENGINE_DIR=$<TARGET_FILE_DIR:Nemesis_Engine>"
        -P "${CMAKE_SOURCE_DIR}/cmake/SyncTestEnv.cmake"
    DEPENDS
        Nemesis_App
        Nemesis_PatchExtractor
        Nemesis_Engine
        Nemesis_Havok
    COMMENT "Syncing built binaries, Qt runtime, and assets to ${NEMESIS_TEST_ENV_DIR}"
    VERBATIM
)
