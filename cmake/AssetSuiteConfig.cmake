# CMake package config for the AssetSuite binary SDK.
#
#   find_package(AssetSuite 2.0 REQUIRED CONFIG)
#   target_link_libraries(MyApp PRIVATE AssetSuite::AssetSuite)
#
# Point CMake at the SDK with -DCMAKE_PREFIX_PATH=<sdk root> or
# -DAssetSuite_DIR=<sdk root>/lib/cmake/AssetSuite. Debug builds link
# assetsuite_d, every other configuration links assetsuite_r. Copy
# $<TARGET_FILE:AssetSuite::AssetSuite> next to your executable, or put the
# SDK's bin folder on PATH, so Windows finds the DLL at run time.

get_filename_component(_ASSETSUITE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

if(NOT TARGET AssetSuite::AssetSuite)
	add_library(AssetSuite::AssetSuite SHARED IMPORTED)
	set_target_properties(AssetSuite::AssetSuite PROPERTIES
		INTERFACE_INCLUDE_DIRECTORIES "${_ASSETSUITE_ROOT}/include"
		INTERFACE_COMPILE_FEATURES "cxx_std_17"
		IMPORTED_CONFIGURATIONS "RELEASE;DEBUG"
		IMPORTED_LOCATION "${_ASSETSUITE_ROOT}/bin/assetsuite_r.dll"
		IMPORTED_IMPLIB "${_ASSETSUITE_ROOT}/lib/assetsuite_r.lib"
		IMPORTED_LOCATION_RELEASE "${_ASSETSUITE_ROOT}/bin/assetsuite_r.dll"
		IMPORTED_IMPLIB_RELEASE "${_ASSETSUITE_ROOT}/lib/assetsuite_r.lib"
		IMPORTED_LOCATION_DEBUG "${_ASSETSUITE_ROOT}/bin/assetsuite_d.dll"
		IMPORTED_IMPLIB_DEBUG "${_ASSETSUITE_ROOT}/lib/assetsuite_d.lib"
		MAP_IMPORTED_CONFIG_RELWITHDEBINFO "RELEASE"
		MAP_IMPORTED_CONFIG_MINSIZEREL "RELEASE")
endif()

set(AssetSuite_INCLUDE_DIRS "${_ASSETSUITE_ROOT}/include")
set(AssetSuite_LIBRARIES AssetSuite::AssetSuite)
unset(_ASSETSUITE_ROOT)
