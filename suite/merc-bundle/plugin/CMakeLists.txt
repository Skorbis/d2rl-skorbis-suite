cmake_minimum_required(VERSION 3.29)
project(SkorbisMercBundle VERSION 0.5.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The D2RLoader Plugin SDK (submodule third_party/PluginSDK, shared with the other Skorbis plugins); skip its examples and tests.
set(D2RL_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../third_party/PluginSDK" CACHE PATH "D2RLoader PluginSDK folder")
set(D2RLPLUGIN_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory("${D2RL_SDK_DIR}" "${CMAKE_BINARY_DIR}/PluginSDK")

add_library(SkorbisMercBundle SHARED
	src/main.cpp
	src/mercs.cpp
	src/gear_slots.cpp
	src/gear_keeper.cpp
	src/act4_merc.cpp
	src/class_items.cpp
	src/merc_skills.cpp
	src/merc_auras.cpp
	src/merc_distance.cpp
	src/merc_town.cpp
	src/merc_warcries.cpp
	src/merc_weapons.cpp
	src/merc_window.cpp
	src/several_mercs.cpp
	src/several_ui.cpp
	src/several_menu.cpp
	src/several_pad.cpp
	src/merc_store.cpp
	src/sk_item_bytes.cpp
	src/skill_icons.cpp
	src/config.cpp
	src/skorbis_merc_bundle.rc
)
target_link_libraries(SkorbisMercBundle PRIVATE D2RLPlugin::D2RLPlugin)
set_target_properties(SkorbisMercBundle PROPERTIES
	OUTPUT_NAME "d2rl-skorbis-merc-bundle"
	# Static C++ runtime: the DLL needs no extra Visual C++ runtime files.
	MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
# Test builds only: -DSKORBIS_TEST_SOURCE=<file> adds a console command for tests that is not in this repo (TestInit).
set(SKORBIS_TEST_SOURCE "" CACHE FILEPATH "extra test source, empty = none")
if(SKORBIS_TEST_SOURCE)
	target_sources(SkorbisMercBundle PRIVATE "${SKORBIS_TEST_SOURCE}")
	target_include_directories(SkorbisMercBundle PRIVATE src)
	target_compile_definitions(SkorbisMercBundle PRIVATE SKORBIS_TEST)
endif()
if(MSVC)
	target_compile_options(SkorbisMercBundle PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
