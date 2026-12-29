cmake_minimum_required(VERSION 3.29)
project(SkorbisSafeguardsBundle VERSION 0.4.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The D2RLoader Plugin SDK (submodule third_party/PluginSDK, shared with the other Skorbis plugins); skip its examples and tests.
set(D2RL_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../third_party/PluginSDK" CACHE PATH "D2RLoader PluginSDK folder")
set(D2RLPLUGIN_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory("${D2RL_SDK_DIR}" "${CMAKE_BINARY_DIR}/PluginSDK")

# Plugin Settings Guard - puts the plugin configs back after a D2RMM Install; "aaa-" so it loads first (A-Z).
# File name and plugin id must never change: players' config copies and the load order depend on them.
add_library(SkorbisConfigs SHARED src/configs_plugin.cpp src/skorbis_configs.rc)   # .rc = the ABI manifest the loader requires
target_link_libraries(SkorbisConfigs PRIVATE D2RLPlugin::D2RLPlugin)
set_target_properties(SkorbisConfigs PROPERTIES
	OUTPUT_NAME "aaa-plugin-settings-guard"
	# Static C++ runtime: the DLL needs no extra Visual C++ runtime files.
	MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
if(MSVC)
	target_compile_options(SkorbisConfigs PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()

# Options > Extensions - the settings of every plugin in the game's Options window (needs D2RLoader 1.4.2+).
# sk_*.cpp, settings_model.h, settings_palette.inc, statbook_fontw.inc, extensions_api.h,
# merc_list_api.h, inventory_slots_api.h, item_art.inc = copies of shared/plugin (tools/sync_shared.py).
add_library(SkorbisSafeguards SHARED
	src/main.cpp
	src/ext_link.cpp
	src/options_tab.cpp
	src/other_plugins.cpp
	src/shared_pages.cpp
	src/sk_input.cpp
	src/sk_toml.cpp
	src/sk_item_bytes.cpp
	src/vault.cpp
	src/vault_in.cpp
	src/vault_disk.cpp
	src/vault_armory.cpp
	src/vault_button.cpp
	src/vault_row.cpp
	src/vault_rescue.cpp
	src/vault_window.cpp
	src/skorbis_safeguards.rc
)
# Test builds only: -DSKORBIS_TEST_SOURCE=<file> adds a console command for tests that is not in this repo (TestInit).
set(SKORBIS_TEST_SOURCE "" CACHE FILEPATH "extra test source, empty = none")
if(SKORBIS_TEST_SOURCE)
	target_sources(SkorbisSafeguards PRIVATE "${SKORBIS_TEST_SOURCE}")
	target_include_directories(SkorbisSafeguards PRIVATE src)
	target_compile_definitions(SkorbisSafeguards PRIVATE SKORBIS_TEST)
endif()
target_link_libraries(SkorbisSafeguards PRIVATE D2RLPlugin::D2RLPlugin)
set_target_properties(SkorbisSafeguards PROPERTIES
	OUTPUT_NAME "d2rl-skorbis-safeguards-bundle"
	MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
if(MSVC)
	target_compile_options(SkorbisSafeguards PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
