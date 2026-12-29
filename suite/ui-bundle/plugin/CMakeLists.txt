cmake_minimum_required(VERSION 3.29)
project(SkorbisUIBundle VERSION 0.10.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The D2RLoader Plugin SDK (submodule third_party/PluginSDK, shared with the other Skorbis plugins); skip its examples and tests.
set(D2RL_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../third_party/PluginSDK" CACHE PATH "D2RLoader PluginSDK folder")
set(D2RLPLUGIN_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory("${D2RL_SDK_DIR}" "${CMAKE_BINARY_DIR}/PluginSDK")

add_library(SkorbisUIBundle SHARED
	src/main.cpp
	src/config.cpp
	src/mod_files.cpp
	src/extensions_service.cpp
	src/sk_toml.cpp
	src/advanced_stats.cpp
	src/stash_search.cpp
	src/chronicle_tab.cpp
	src/wiki_pad.cpp
	src/belt_notches.cpp
	src/orb_values.cpp
	src/item_quantity.cpp
	src/always_sockets.cpp
	src/rune_upgrades.cpp
	src/area_level.cpp
	src/game_timer.cpp
	src/small_map.cpp
	src/xp_bar.cpp
	src/large_strip.cpp
	src/mini_views.cpp
	src/inventory_slots.cpp
	src/charm_page.cpp
	src/native_stats.cpp
	src/stat_tooltips.cpp
	src/merc_tips.cpp
	src/plus_tips.cpp
	src/sk_input.cpp
	src/selection_fx.cpp
	src/monster_display.cpp
	src/floating_numbers.cpp
	src/float_native.cpp
	src/statushud/status_hud.cpp
	src/statushud/tracker.cpp
	src/statushud/renderer.cpp
	src/statushud/skill_icons.cpp
	src/statushud/display_bus.cpp
	src/statushud/services.cpp
	src/statushud/tooltips.cpp
	src/skorbis_ui_bundle.rc
)
target_link_libraries(SkorbisUIBundle PRIVATE D2RLPlugin::D2RLPlugin)
set_target_properties(SkorbisUIBundle PROPERTIES
	OUTPUT_NAME "d2rl-skorbis-ui-bundle"
	# Static C++ runtime: the DLL needs no extra Visual C++ runtime files.
	MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
# Status HUD (Buff HUD 1.1.0 port) uses std::min / std::max next to <Windows.h>
set_source_files_properties(src/statushud/tracker.cpp src/statushud/renderer.cpp src/statushud/skill_icons.cpp src/statushud/tooltips.cpp PROPERTIES COMPILE_DEFINITIONS NOMINMAX)
if(MSVC)
	target_compile_options(SkorbisUIBundle PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()

# Offline tests (no game needed): cmake ... -DSKORBIS_TESTS=ON, then run each of them
option(SKORBIS_TESTS "Build the offline tests" OFF)
if(SKORBIS_TESTS)
	foreach(name chronicle_test places_test float_clip_test config_test character_pad_test character_tab_test)
		add_executable(${name} tests/${name}.cpp)
		if(MSVC)
			target_compile_options(${name} PRIVATE /W4 /permissive- /EHsc /utf-8)
		endif()
	endforeach()
	target_link_libraries(config_test PRIVATE D2RLPlugin::D2RLPlugin)
	target_link_libraries(character_tab_test PRIVATE D2RLPlugin::D2RLPlugin)
endif()
