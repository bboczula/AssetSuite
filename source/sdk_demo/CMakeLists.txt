# Builds the demo against the binary SDK it ships in:
#
#   cmake -S examples/sdk_demo -B build-demo
#   cmake --build build-demo --config Release
#   build-demo\Release\DemoApplication.exe
#
# To build it against an SDK somewhere else, pass -DCMAKE_PREFIX_PATH=<sdk root>.

cmake_minimum_required(VERSION 3.20)
project(AssetSuiteDemo LANGUAGES CXX)

# The SDK root is two folders up when this file is inside the SDK package.
list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../..")
find_package(AssetSuite 2.0 REQUIRED CONFIG)

add_executable(DemoApplication main.cpp)
target_compile_features(DemoApplication PRIVATE cxx_std_17)
target_link_libraries(DemoApplication PRIVATE AssetSuite::AssetSuite)

# Put the DLL and the sample assets next to the executable.
add_custom_command(TARGET DemoApplication POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		$<TARGET_FILE:AssetSuite::AssetSuite>
		"${CMAKE_CURRENT_SOURCE_DIR}/girl_with_pearl_earring.bmp"
		"${CMAKE_CURRENT_SOURCE_DIR}/test_mesh.obj"
		$<TARGET_FILE_DIR:DemoApplication>)
