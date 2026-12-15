# Cross-platform 1-command release packager for Project New Reign - Nemesis.
# Stages built executables, Qt 6 runtime, Python/vcpkg runtime libs, canonical
# runtime assets, and base .nemx meshes into a clean MO2/Vortex-ready layout
# and packs them into a zip archive.
#
# Expected -D variables:
#   NEMESIS_RELEASE_DIR     - Output directory for the release zip (and stage/)
#   NEMESIS_RELEASE_VERSION - Version tag for archive filename (default: dev)
#   NEMESIS_ASSETS_DIR      - Canonical assets/nemesis_engine directory in repo
#   NEMESIS_BASE_MESHES_DIR - Optional directory containing base *.nemx and nemesis_animation*.txt
#   NEMESIS_DEPLOY_DIR      - Build Deploy/ directory (Windows windeployqt6 output)
#   NEMESIS_APP_BIN         - Path to built Nemesis(.exe)
#   NEMESIS_EXTRACTOR_BIN   - Path to built NemesisX(.exe)
#   NEMESIS_ENGINE_BIN      - Path to built Nemesis_Engine(.exe)
#   NEMESIS_HAVOK_BIN       - Path to built Nemesis_Havok(.exe)
#   NEMESIS_ENGINE_DIR      - Directory containing Nemesis_Engine and runtime libs
#   NEMESIS_SOURCE_DIR      - Repository root (for LICENSE / README.md)

if(NOT DEFINED NEMESIS_RELEASE_DIR OR "${NEMESIS_RELEASE_DIR}" STREQUAL "")
    message(FATAL_ERROR "NEMESIS_RELEASE_DIR is not set.")
endif()

if(NOT DEFINED NEMESIS_RELEASE_VERSION OR "${NEMESIS_RELEASE_VERSION}" STREQUAL "")
    set(NEMESIS_RELEASE_VERSION "dev")
endif()

set(STAGE_DIR "${NEMESIS_RELEASE_DIR}/stage")
set(STAGE_ENGINE_DIR "${STAGE_DIR}/nemesis_engine")
set(STAGE_MESHES_DIR "${STAGE_DIR}/meshes")

if(EXISTS "${STAGE_DIR}")
    file(REMOVE_RECURSE "${STAGE_DIR}")
endif()

file(MAKE_DIRECTORY "${STAGE_ENGINE_DIR}")
file(MAKE_DIRECTORY "${STAGE_ENGINE_DIR}/mods")

message(STATUS "Staging Nemesis release (${NEMESIS_RELEASE_VERSION}) in: ${STAGE_DIR}")

# 1. Copy freshly built executables
foreach(bin_path IN ITEMS
    "${NEMESIS_APP_BIN}"
    "${NEMESIS_EXTRACTOR_BIN}"
    "${NEMESIS_ENGINE_BIN}"
    "${NEMESIS_HAVOK_BIN}"
)
    if(EXISTS "${bin_path}")
        file(COPY "${bin_path}" DESTINATION "${STAGE_ENGINE_DIR}")
    else()
        message(FATAL_ERROR "Required release binary not found: ${bin_path}")
    endif()
endforeach()

# 2. Copy Python & shared runtime libraries next to Nemesis_Engine (if present)
if(DEFINED NEMESIS_ENGINE_DIR AND EXISTS "${NEMESIS_ENGINE_DIR}")
    file(GLOB RUNTIME_LIBS
        "${NEMESIS_ENGINE_DIR}/python3*.dll"
        "${NEMESIS_ENGINE_DIR}/Python3*.dll"
        "${NEMESIS_ENGINE_DIR}/libpython3*.so*"
        "${NEMESIS_ENGINE_DIR}/libpython3*.dylib"
        "${NEMESIS_ENGINE_DIR}/libcrypto*.dll"
        "${NEMESIS_ENGINE_DIR}/libssl*.dll"
    )
    foreach(rt_lib IN LISTS RUNTIME_LIBS)
        file(COPY "${rt_lib}" DESTINATION "${STAGE_ENGINE_DIR}")
    endforeach()
endif()

# 3. Copy Qt runtime deployment files (Windows windeployqt6 output; skip .exe/.pdb/.lib)
if(DEFINED NEMESIS_DEPLOY_DIR AND EXISTS "${NEMESIS_DEPLOY_DIR}")
    foreach(app_deploy IN ITEMS "Nemesis_App" "Nemesis_PatchExtractor")
        set(DEPLOY_SRC "${NEMESIS_DEPLOY_DIR}/${app_deploy}")
        if(EXISTS "${DEPLOY_SRC}")
            file(COPY "${DEPLOY_SRC}/"
                DESTINATION "${STAGE_ENGINE_DIR}"
                PATTERN "*.exe" EXCLUDE
                PATTERN "*.pdb" EXCLUDE
                PATTERN "*.lib" EXCLUDE
            )
        endif()
    endforeach()
endif()

# 4. Copy canonical static runtime assets (alternate_animations, behavior_templates, languages)
if(DEFINED NEMESIS_ASSETS_DIR AND EXISTS "${NEMESIS_ASSETS_DIR}")
    foreach(asset_dir IN ITEMS "alternate_animations" "behavior_templates" "languages")
        set(ASSET_SRC "${NEMESIS_ASSETS_DIR}/${asset_dir}")
        if(EXISTS "${ASSET_SRC}")
            file(COPY "${ASSET_SRC}" DESTINATION "${STAGE_ENGINE_DIR}")
        endif()
    endforeach()
else()
    message(FATAL_ERROR "NEMESIS_ASSETS_DIR not found: ${NEMESIS_ASSETS_DIR}")
endif()

# 5. Copy base vanilla .nemx and animationdata/animationsetdata registration files (no .hkx/.cache/.debug.xml)
if(DEFINED NEMESIS_BASE_MESHES_DIR AND EXISTS "${NEMESIS_BASE_MESHES_DIR}")
    file(GLOB_RECURSE BASE_NEMX_FILES
        RELATIVE "${NEMESIS_BASE_MESHES_DIR}"
        "${NEMESIS_BASE_MESHES_DIR}/*.nemx"
    )
    list(LENGTH BASE_NEMX_FILES BASE_NEMX_COUNT)

    foreach(rel_file IN LISTS BASE_NEMX_FILES)
        get_filename_component(rel_dir "${rel_file}" DIRECTORY)
        file(MAKE_DIRECTORY "${STAGE_MESHES_DIR}/${rel_dir}")
        file(COPY "${NEMESIS_BASE_MESHES_DIR}/${rel_file}"
            DESTINATION "${STAGE_MESHES_DIR}/${rel_dir}"
        )
    endforeach()

    foreach(anim_file IN ITEMS
        "nemesis_animationdatasinglefile.txt"
        "nemesis_animationsetdatasinglefile.txt"
    )
        if(EXISTS "${NEMESIS_BASE_MESHES_DIR}/${anim_file}")
            file(MAKE_DIRECTORY "${STAGE_MESHES_DIR}")
            file(COPY "${NEMESIS_BASE_MESHES_DIR}/${anim_file}"
                DESTINATION "${STAGE_MESHES_DIR}"
            )
        endif()
    endforeach()

    message(STATUS "Packaged ${BASE_NEMX_COUNT} base .nemx files from ${NEMESIS_BASE_MESHES_DIR}")
else()
    message(WARNING "NEMESIS_BASE_MESHES_DIR not found (${NEMESIS_BASE_MESHES_DIR}); archive will omit base meshes/")
endif()

# 6. Copy LICENSE and README into nemesis_engine/
if(DEFINED NEMESIS_SOURCE_DIR AND EXISTS "${NEMESIS_SOURCE_DIR}")
    foreach(doc_file IN ITEMS "LICENSE" "README.md")
        if(EXISTS "${NEMESIS_SOURCE_DIR}/${doc_file}")
            file(COPY "${NEMESIS_SOURCE_DIR}/${doc_file}" DESTINATION "${STAGE_ENGINE_DIR}")
        endif()
    endforeach()
endif()

# 7. Create separate MO2/Vortex-ready zip archives for Skyrim LE (win32) and Skyrim SE/AE (amd64)
set(RELEASE_EDITIONS "LE:win32" "SE:amd64")

foreach(edition_spec IN LISTS RELEASE_EDITIONS)
    string(REPLACE ":" ";" edition_parts "${edition_spec}")
    list(GET edition_parts 0 EDITION_TAG)
    list(GET edition_parts 1 EDITION_PLATFORM)

    file(WRITE "${STAGE_ENGINE_DIR}/nemesis.ini"
        "[General]\n"
        "DataDirectory=\n"
        "StageDirectory=\n"
        "Platform=${EDITION_PLATFORM}\n"
        "Width=900\n"
        "Height=750\n"
        "ModNameWidth=550\n"
        "AuthorWidth=150\n"
        "PriorityWidth=50\n"
        "FontSize=14\n"
        "DevMode=false\n"
        "Language=English\n"
        "ListData=\n"
    )

    set(ARCHIVE_NAME "Nemesis_Unlimited_Behavior_Engine_${NEMESIS_RELEASE_VERSION}_${EDITION_TAG}.zip")
    set(ARCHIVE_PATH "${NEMESIS_RELEASE_DIR}/${ARCHIVE_NAME}")

    if(EXISTS "${ARCHIVE_PATH}")
        file(REMOVE "${ARCHIVE_PATH}")
    endif()

    file(GLOB STAGE_TOP_NAMES RELATIVE "${STAGE_DIR}" "${STAGE_DIR}/*")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E tar cf "${ARCHIVE_PATH}" --format=zip -- ${STAGE_TOP_NAMES}
        WORKING_DIRECTORY "${STAGE_DIR}"
        RESULT_VARIABLE TAR_RESULT
    )

    if(NOT TAR_RESULT EQUAL 0)
        message(FATAL_ERROR "Failed to create release archive: ${ARCHIVE_PATH} (exit ${TAR_RESULT})")
    endif()

    file(SIZE "${ARCHIVE_PATH}" ARCHIVE_BYTES)
    math(EXPR ARCHIVE_MB "${ARCHIVE_BYTES} / 1048576")
    message(STATUS "Release archive created [${EDITION_TAG} / ${EDITION_PLATFORM}]: ${ARCHIVE_PATH} (${ARCHIVE_MB} MB)")
endforeach()
