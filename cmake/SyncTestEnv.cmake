# Cross-platform script to sync freshly built Nemesis binaries, Qt runtime files,
# and canonical runtime assets into a local test environment directory.
#
# Expected -D variables:
#   NEMESIS_TEST_ENV_DIR   - Root of the test environment (contains data/nemesis_engine)
#   NEMESIS_ASSETS_DIR     - Canonical assets/nemesis_engine directory in the repo
#   NEMESIS_DEPLOY_DIR     - Build Deploy/ directory (used on Windows for windeployqt6 output)
#   NEMESIS_APP_BIN        - Path to built Nemesis(.exe)
#   NEMESIS_EXTRACTOR_BIN  - Path to built NemesisX(.exe)
#   NEMESIS_ENGINE_BIN     - Path to built Nemesis_Engine(.exe)
#   NEMESIS_HAVOK_BIN      - Path to built Nemesis_Havok(.exe)
#   NEMESIS_ENGINE_DIR     - Directory containing Nemesis_Engine and any runtime libs (e.g. python312.dll)
# Optional:
#   CLEAN_CACHE            - Set ON to also remove nemesis.cache and log.txt

if(NOT DEFINED NEMESIS_TEST_ENV_DIR OR "${NEMESIS_TEST_ENV_DIR}" STREQUAL "")
    message(FATAL_ERROR "NEMESIS_TEST_ENV_DIR is not set.")
endif()

set(TARGET_ENGINE_DIR "${NEMESIS_TEST_ENV_DIR}/data/nemesis_engine")
file(MAKE_DIRECTORY "${TARGET_ENGINE_DIR}")

message(STATUS "Syncing Nemesis test environment: ${TARGET_ENGINE_DIR}")

# 1. Remove stale artifacts that can shadow embedded QML or confuse launches
set(STALE_DIRS
    "${TARGET_ENGINE_DIR}/Nemesis_App"
    "${TARGET_ENGINE_DIR}/Nemesis_PatchExtractor"
)
foreach(stale_dir IN LISTS STALE_DIRS)
    if(EXISTS "${stale_dir}")
        message(STATUS "Removing stale directory: ${stale_dir}")
        file(REMOVE_RECURSE "${stale_dir}")
    endif()
endforeach()

set(STALE_FILES
    "${TARGET_ENGINE_DIR}/Nemesis_App.exe"
    "${TARGET_ENGINE_DIR}/Nemesis_App.exe.bak"
    "${TARGET_ENGINE_DIR}/Nemesis_PatchExtractor.exe"
    "${TARGET_ENGINE_DIR}/Nemesis_Engine.exe.bak"
    "${TARGET_ENGINE_DIR}/Nemesis_Core_Engine.lnk"
    "${TARGET_ENGINE_DIR}/vc_redist.x64.exe"
)
foreach(stale_file IN LISTS STALE_FILES)
    if(EXISTS "${stale_file}")
        message(STATUS "Removing stale file: ${stale_file}")
        file(REMOVE "${stale_file}")
    endif()
endforeach()

if(CLEAN_CACHE)
    foreach(cache_file IN ITEMS "${TARGET_ENGINE_DIR}/nemesis.cache" "${TARGET_ENGINE_DIR}/log.txt")
        if(EXISTS "${cache_file}")
            file(REMOVE "${cache_file}")
        endif()
    endforeach()
endif()

# 2. Copy freshly built executables
foreach(bin_path IN ITEMS
    "${NEMESIS_APP_BIN}"
    "${NEMESIS_EXTRACTOR_BIN}"
    "${NEMESIS_ENGINE_BIN}"
    "${NEMESIS_HAVOK_BIN}"
)
    if(EXISTS "${bin_path}")
        file(COPY "${bin_path}" DESTINATION "${TARGET_ENGINE_DIR}")
    else()
        message(WARNING "Built binary not found: ${bin_path}")
    endif()
endforeach()

# 3. Copy Python runtime shared library if present next to Nemesis_Engine
if(DEFINED NEMESIS_ENGINE_DIR AND EXISTS "${NEMESIS_ENGINE_DIR}")
    file(GLOB PY_RUNTIME_LIBS
        "${NEMESIS_ENGINE_DIR}/python3*.dll"
        "${NEMESIS_ENGINE_DIR}/Python3*.dll"
        "${NEMESIS_ENGINE_DIR}/libpython3*.so*"
        "${NEMESIS_ENGINE_DIR}/libpython3*.dylib"
    )
    foreach(py_lib IN LISTS PY_RUNTIME_LIBS)
        file(COPY "${py_lib}" DESTINATION "${TARGET_ENGINE_DIR}")
    endforeach()
endif()

# 4. Sync Qt runtime deployment files (Windows windeployqt6 output; skip any .exe files)
if(DEFINED NEMESIS_DEPLOY_DIR AND EXISTS "${NEMESIS_DEPLOY_DIR}")
    foreach(app_deploy IN ITEMS "Nemesis_App" "Nemesis_PatchExtractor")
        set(DEPLOY_SRC "${NEMESIS_DEPLOY_DIR}/${app_deploy}")
        if(EXISTS "${DEPLOY_SRC}")
            file(COPY "${DEPLOY_SRC}/"
                DESTINATION "${TARGET_ENGINE_DIR}"
                PATTERN "*.exe" EXCLUDE
            )
        endif()
    endforeach()
endif()

# 5. Sync canonical static runtime assets (preserves mods/, nemesis.ini, scripts/, etc.)
if(DEFINED NEMESIS_ASSETS_DIR AND EXISTS "${NEMESIS_ASSETS_DIR}")
    foreach(asset_dir IN ITEMS "alternate_animations" "behavior_templates" "languages")
        set(ASSET_SRC "${NEMESIS_ASSETS_DIR}/${asset_dir}")
        if(EXISTS "${ASSET_SRC}")
            file(COPY "${ASSET_SRC}" DESTINATION "${TARGET_ENGINE_DIR}")
        endif()
    endforeach()
endif()

message(STATUS "Sync complete: ${TARGET_ENGINE_DIR}")
