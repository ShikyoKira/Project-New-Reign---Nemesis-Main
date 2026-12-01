################################################################################
# Variables
################################################################################

set(Python_VERSION 3.12.11)
set(Python_LIB_VERSION 312)

option(NEMESIS_BUILD_PYTHON_FROM_SOURCE "Force building CPython from source on Windows" OFF)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(_py_arch_dir "amd64")
    set(_py_build_plat "x64")
    set(_py_nuget_pkg "python")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(_py_arch_dir "win32")
    set(_py_build_plat "Win32")
    set(_py_nuget_pkg "pythonx86")
else()
    message(FATAL_ERROR "Unsupported pointer size for Python: ${CMAKE_SIZEOF_VOID_P}")
endif()

if(CMAKE_BUILD_TYPE MATCHES Debug)
    set(_py_is_debug TRUE)
    set(_py_build_cfg "Debug")
    set(Python_LIB_NAME "python${Python_LIB_VERSION}_d.lib")
    set(Python_DLL_NAME "python${Python_LIB_VERSION}_d.dll")
else()
    set(_py_is_debug FALSE)
    set(_py_build_cfg "Release")
    set(Python_LIB_NAME "python${Python_LIB_VERSION}.lib")
    set(Python_DLL_NAME "python${Python_LIB_VERSION}.dll")
endif()

set(_py_resolved FALSE)

################################################################################
# 1. Reuse already-built CPython in _deps if present (avoids any re-download)
################################################################################

set(_existing_cpython_src "${CMAKE_BINARY_DIR}/_deps/cpython-src")
set(_existing_cpython_lib "${_existing_cpython_src}/PCBuild/${_py_arch_dir}/${Python_LIB_NAME}")
set(_existing_cpython_dll "${_existing_cpython_src}/PCBuild/${_py_arch_dir}/${Python_DLL_NAME}")

if(EXISTS "${_existing_cpython_lib}" AND EXISTS "${_existing_cpython_dll}")
    message(STATUS "Reusing existing CPython build: ${_existing_cpython_lib}")
    set(Python_INCLUDE_DIRS "${_existing_cpython_src}/PC" "${_existing_cpython_src}/Include")
    set(Python_LIBRARIES "${_existing_cpython_lib}")
    set(Python_DLL_PATH "${_existing_cpython_dll}")
    set(_py_resolved TRUE)
endif()

################################################################################
# 2. Try installed system Python 3.12 (zero download / zero build)
################################################################################

if(NOT _py_resolved AND NOT NEMESIS_BUILD_PYTHON_FROM_SOURCE)
    find_package(Python 3.12 COMPONENTS Development.Embed QUIET)

    if(Python_Development.Embed_FOUND)
        find_file(_sys_python_dll
            NAMES "${Python_DLL_NAME}" "Python${Python_LIB_VERSION}.dll"
            PATHS
                ${Python_RUNTIME_LIBRARY_DIRS}
                ${Python_LIBRARY_DIRS}
                "${Python_INCLUDE_DIRS}/.."
            NO_DEFAULT_PATH
        )

        if(_sys_python_dll)
            message(STATUS "Using system Python ${Python_VERSION}: ${Python_LIBRARIES}")
            add_library(Nemesis::Python ALIAS Python::Python)
            set(Python_DLL_PATH "${_sys_python_dll}")
            set(_py_resolved TRUE)
        endif()
    endif()
endif()

################################################################################
# 3. For Release builds, download prebuilt official NuGet package (~10 MB, no build)
################################################################################

if(NOT _py_resolved AND NOT _py_is_debug AND NOT NEMESIS_BUILD_PYTHON_FROM_SOURCE)
    include(FetchContent)

    # 3.12.10 is the last Python 3.12 release with official Windows NuGet binaries (3.12.11+ is source-only)
    set(Python_NUGET_VERSION 3.12.10)
    set(_nuget_url "https://www.nuget.org/api/v2/package/${_py_nuget_pkg}/${Python_NUGET_VERSION}")
    set(FETCHCONTENT_UPDATES_DISCONNECTED_PYTHON_PREBUILT ON)

    FetchContent_Declare(
        Python_Prebuilt
        URL "${_nuget_url}"
        DOWNLOAD_NAME "${_py_nuget_pkg}.${Python_NUGET_VERSION}.zip"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(Python_Prebuilt)

    set(_nuget_root "${python_prebuilt_SOURCE_DIR}/tools")
    set(_nuget_lib "${_nuget_root}/libs/${Python_LIB_NAME}")
    set(_nuget_dll "${_nuget_root}/${Python_DLL_NAME}")

    if(EXISTS "${_nuget_lib}" AND EXISTS "${_nuget_dll}")
        message(STATUS "Using prebuilt Python ${Python_VERSION}: ${_nuget_lib}")
        set(Python_INCLUDE_DIRS "${_nuget_root}/include")
        set(Python_LIBRARIES "${_nuget_lib}")
        set(Python_DLL_PATH "${_nuget_dll}")
        set(_py_resolved TRUE)
    else()
        message(WARNING "Prebuilt Python package missing expected files; falling back to CPython source build.")
    endif()
endif()

################################################################################
# 4. Fallback: FetchContent CPython (shallow clone + cached, build only once)
################################################################################

if(NOT _py_resolved)
    include(FetchContent)

    if(EXISTS "${_existing_cpython_src}")
        set(FETCHCONTENT_UPDATES_DISCONNECTED_CPYTHON ON CACHE BOOL "" FORCE)
    endif()

    FetchContent_Declare(
        CPython
        GIT_REPOSITORY https://github.com/python/cpython.git
        GIT_TAG v${Python_VERSION}
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE
    )
    FetchContent_MakeAvailable(CPython)

    set(PYTHON_ROOT ${cpython_SOURCE_DIR} CACHE PATH "Python local path" FORCE)
    set(Python_INCLUDE_DIRS "${PYTHON_ROOT}/PC" "${PYTHON_ROOT}/Include")
    set(Python_BUILD_DIR "${PYTHON_ROOT}/PCBuild/${_py_arch_dir}")
    set(Python_BUILD_FILE "${PYTHON_ROOT}/PCBuild/build.bat")
    set(Python_LIBRARIES "${Python_BUILD_DIR}/${Python_LIB_NAME}")
    set(Python_DLL_PATH "${Python_BUILD_DIR}/${Python_DLL_NAME}")

    if(NOT EXISTS "${Python_LIBRARIES}" OR NOT EXISTS "${Python_DLL_PATH}")
        set(Python_Args "-p" "${_py_build_plat}" "-c" "${_py_build_cfg}")
        message(STATUS "Building CPython: ${Python_BUILD_FILE} ${Python_Args}")
        execute_process(
            COMMAND "${Python_BUILD_FILE}" ${Python_Args}
            RESULT_VARIABLE _py_build_result
        )
        if(NOT _py_build_result EQUAL 0)
            message(FATAL_ERROR "Failed to build CPython (exit code: ${_py_build_result})")
        endif()
    else()
        message(STATUS "Using cached CPython build: ${Python_LIBRARIES}")
    endif()
endif()

################################################################################
# Add target (if not already aliased to Python::Python)
################################################################################

if(NOT TARGET Nemesis::Python)
    add_library(PythonLib INTERFACE)
    target_include_directories(PythonLib INTERFACE "${Python_INCLUDE_DIRS}")
    target_link_libraries(PythonLib INTERFACE "${Python_LIBRARIES}")
    add_library(Nemesis::Python ALIAS PythonLib)
endif()
