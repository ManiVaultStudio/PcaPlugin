cmake_minimum_required(VERSION 3.22)

option(MV_PCA_USE_OPENMP "Use OpenMP - by default ON" ON)
option(MV_PCA_USE_AVX "Use AVX if available - by default ON" OFF)
option(MV_PCA_UNIT_TESTS "Create unit tests - by default OFF" OFF)
option(MV_UNITY_BUILD "Combine target source files into batches for faster compilation" OFF)

# Set DOWNLOAD_EXTRACT_TIMESTAMP option to the time of the extraction, added in 3.24
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

# -----------------------------------------------------------------------------
# Project: PCA plugin
# -----------------------------------------------------------------------------
set(PCA_PLUGIN "PcaPlugin")

PROJECT(${PCA_PLUGIN} C CXX)
message(STATUS "PcaPlugin: Start")
# -----------------------------------------------------------------------------
# Set cmake flags
# -----------------------------------------------------------------------------
set(CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
set(CMAKE_AUTOMOC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /DWIN32 /EHsc /MP /permissive- /Zc:__cplusplus")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /MDd")
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} /MD")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /MD")
endif()

# wrapper for cmake fetch utils
include(CMakeFetchUtils)

# -----------------------------------------------------------------------------
# Dependencies
# -----------------------------------------------------------------------------

find_package(Qt6 COMPONENTS Widgets WebEngineWidgets REQUIRED)
find_package(ManiVault COMPONENTS Core PointData CONFIG QUIET)

find_package(OpenMP)

if(OpenMP_CXX_FOUND)
    message(STATUS "PcaPlugin: Found OpenMP")
endif()

find_package(Eigen3 CONFIG)

if(NOT TARGET Eigen3::Eigen)
    set(BUILD_TESTING OFF CACHE BOOL "Enable testing for Eigen" FORCE)
    set(EIGEN_BUILD_TESTING  OFF CACHE BOOL "Enable creation of Eigen tests." FORCE)
    set(EIGEN_BUILD_DOC OFF CACHE BOOL "Enable creation of Eigen documentation" FORCE)
    set(EIGEN_BUILD_DEMOS OFF CACHE BOOL "Toggles the building of the Eigen demos" FORCE)
    fetch_content_url(eigen "https://gitlab.com/libeigen/eigen/-/archive/5.0.1.tar.gz")
else()
    message(STATUS "PcaPlugin: Using external Eigen")
endif()

# -----------------------------------------------------------------------------
# Source files
# -----------------------------------------------------------------------------

set(PLUGIN_SOURCES
    src/PcaPlugin.h
    src/PcaPlugin.cpp
    src/SettingsAction.h
    src/SettingsAction.cpp
    src/DimensionSelectionAction.h
    src/DimensionSelectionAction.cpp
)

set(PCA_HEADERS
    src/PCA.h
)

set(AUX
    PluginInfo.json
)

source_group(Plugin FILES ${PLUGIN_SOURCES})
source_group(PCA FILES ${PCA_HEADERS})
source_group(Aux FILES ${AUX})

# -----------------------------------------------------------------------------
# CMake Target
# -----------------------------------------------------------------------------
add_library(${PCA_PLUGIN} SHARED ${PLUGIN_SOURCES} ${PCA_HEADERS} ${AUX})

# -----------------------------------------------------------------------------
# Target include directories
# -----------------------------------------------------------------------------
target_include_directories(${PCA_PLUGIN} PRIVATE "${ManiVault_INCLUDE_DIR}")

# -----------------------------------------------------------------------------
# Target library linking
# -----------------------------------------------------------------------------
# link Qt
target_link_libraries(${PCA_PLUGIN} PRIVATE Qt6::Widgets)
target_link_libraries(${PCA_PLUGIN} PRIVATE Qt6::WebEngineWidgets)

target_link_libraries(${PCA_PLUGIN} PRIVATE ManiVault::Core)
target_link_libraries(${PCA_PLUGIN} PRIVATE ManiVault::PointData)
target_link_libraries(${PCA_PLUGIN} PRIVATE Eigen3::Eigen)

if(${MV_PCA_USE_OPENMP} AND OpenMP_CXX_FOUND)
	message(STATUS "Link ${PCA_PLUGIN} to OpenMP")
	target_link_libraries(${PCA_PLUGIN} PRIVATE OpenMP::OpenMP_CXX)
endif()

# -----------------------------------------------------------------------------
# Target properties
# -----------------------------------------------------------------------------

# Request C++20
target_compile_features(${PCA_PLUGIN} PRIVATE cxx_std_20)
target_compile_features(${PCA_PLUGIN} PRIVATE c_std_17)

if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(${PCA_PLUGIN} PRIVATE /bigobj)	# for Eigen
endif()

# Instruction sets
mv_check_and_set_AVX(${PCA_PLUGIN} ${MV_PCA_USE_AVX})

# Warning levels
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
  target_compile_options(${PCA_PLUGIN} PRIVATE /W3)
else()
  target_compile_options(${PCA_PLUGIN} PRIVATE -Wall)
endif()

# unity/jumbo build
if(MV_UNITY_BUILD)
    set_target_properties(${PCA_PLUGIN} PROPERTIES UNITY_BUILD ON)
endif()

# -----------------------------------------------------------------------------
# Target installation
# -----------------------------------------------------------------------------
install(TARGETS ${PCA_PLUGIN}
    RUNTIME DESTINATION Plugins COMPONENT PLUGIN # Windows .dll
    LIBRARY DESTINATION Plugins COMPONENT PLUGIN # Linux/Mac .so
)

add_custom_command(TARGET ${PCA_PLUGIN} POST_BUILD
	COMMAND "${CMAKE_COMMAND}"
	--install ${CMAKE_CURRENT_BINARY_DIR}
	--config $<CONFIGURATION>
	--component PLUGIN
	--prefix ${ManiVault_INSTALL_DIR}/$<CONFIGURATION>
)

mv_handle_plugin_config(${PCA_PLUGIN})

# -----------------------------------------------------------------------------
# Miscellaneous
# -----------------------------------------------------------------------------
# Automatically set the debug environment (command + working directory) for MSVC 
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    set_property(TARGET ${PCA_PLUGIN} PROPERTY VS_DEBUGGER_WORKING_DIRECTORY $<IF:$<CONFIG:DEBUG>,${ManiVault_INSTALL_DIR}/Debug,$<IF:$<CONFIG:RELWITHDEBINFO>,${ManiVault_INSTALL_DIR}/RelWithDebInfo,${ManiVault_INSTALL_DIR}/Release>>)
    set_property(TARGET ${PCA_PLUGIN} PROPERTY VS_DEBUGGER_COMMAND $<IF:$<CONFIG:DEBUG>,"${ManiVault_INSTALL_DIR}/Debug/ManiVault Studio.exe",$<IF:$<CONFIG:RELWITHDEBINFO>,"${ManiVault_INSTALL_DIR}/RelWithDebInfo/ManiVault Studio.exe","${ManiVault_INSTALL_DIR}/Release/ManiVault Studio.exe">>)
endif()

# -----------------------------------------------------------------------------
# Unit testing
# -----------------------------------------------------------------------------
if(${MV_PCA_UNIT_TESTS})
	MESSAGE( STATUS "Activate unit tests")
	add_subdirectory("test")
endif()

# Shared generic utilities for ManiVault PointData streaming.
if(NOT TARGET ManiVaultStudio::StreamedPointData)
    include(FetchContent)
    FetchContent_Declare(ManiVaultStudioStreamedPointData
        GIT_REPOSITORY https://github.com/sbvis/manivault-studio-streamed-point-data.git
        GIT_TAG 36ef1261dbc72d85d1f4525026c23f5a49ef0bbe
    )
    FetchContent_MakeAvailable(ManiVaultStudioStreamedPointData)
endif()
manivault_studio_enable_streamed_point_data_pca()
target_link_libraries(${PROJECT_NAME} PRIVATE ManiVaultStudio::StreamedPointData)
target_link_libraries(${PROJECT_NAME} PRIVATE ManiVaultStudio::StreamedPointDataPCA)
