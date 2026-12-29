cmake_minimum_required(VERSION 3.29)
project(SkorbisQolBundle VERSION 0.12.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The D2RLoader Plugin SDK (submodule third_party/PluginSDK, shared with the other Skorbis plugins); skip its examples and tests.
set(D2RL_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../third_party/PluginSDK" CACHE PATH "D2RLoader PluginSDK folder")
set(D2RLPLUGIN_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory("${D2RL_SDK_DIR}" "${CMAKE_BINARY_DIR}/PluginSDK")

add_library(SkorbisQolBundle SHARED
	src/main.cpp
	src/config.cpp
	src/settings_takeover.cpp
	src/charm_inventory.cpp
	src/charm_button.cpp
	src/deposit.cpp
	src/button.cpp
	src/auto_deposit.cpp
	src/extensions_service.cpp
	src/game_state.cpp
	src/ground_native.cpp
	src/tip_box.cpp
	src/map_look.cpp
	src/map_signs.cpp
	src/label_signs.cpp
	src/label_borders.cpp
	src/sign_full.cpp
	src/ground_fx.cpp
	src/waypoint_compass.cpp
	src/map_reveal.cpp
	src/map_tips.cpp
	src/iron_golem.cpp
	src/enchant_all.cpp
	src/left_button.cpp
	src/timed_states.cpp
	src/shrines.cpp
	src/several_curses.cpp
	src/safe_loading.cpp
	src/player_input.cpp
	src/mass_identify.cpp
	src/identify_button.cpp
	src/identify_game.cpp
	src/identify_notice.cpp
	src/belt_refill.cpp
	src/stash_anywhere.cpp
	src/stash_button.cpp
	src/unpersonalize.cpp
	src/unpersonalize_item.cpp
	src/skill_points.cpp
	src/town_skills.cpp
	src/buff_refresh.cpp
	src/waypoint_wheel.cpp
	src/loot_marks.cpp
	src/potion_pickup.cpp
	src/quick_npc.cpp
	src/stash_upgrade.cpp
	src/cube_tools.cpp
	src/click_lines.cpp
	src/first_clicks.cpp
	src/cube_pickup.cpp
	src/cube_only_one.cpp
	src/summons_stay.cpp
	src/cow_waypoint.cpp
	src/uber_portals.cpp
	src/town_auras.cpp
	src/open_chests.cpp
	src/start_difficulty.cpp
	src/item_lock.cpp
	src/town_places.cpp
	src/act4_pillars.cpp
	src/item_lock_button.cpp
	src/rune_fx.cpp
	src/perfect.cpp
	src/perfect_fx.cpp
	src/sk_toml.cpp
	src/sk_item_bytes.cpp
	src/armory.cpp
	src/armory_keys.cpp
	src/armory_plan.cpp
	src/armory_skill_levels.cpp
	src/armory_charms.cpp
	src/armory_page.cpp
	src/armory_vault.cpp
	src/armory_row.cpp
	src/armory_view.cpp
	src/armory_look.cpp
	src/armory_charm_look.cpp
	src/armory_mercs.cpp
	src/armory_sockets.cpp
	src/armory_mercs_game.cpp
	src/armory_tips.cpp
	src/sk_input.cpp
	src/armory_window.cpp
	src/armory_button.cpp
	src/skorbis_qol_bundle.rc
)
target_link_libraries(SkorbisQolBundle PRIVATE D2RLPlugin::D2RLPlugin)
set_target_properties(SkorbisQolBundle PROPERTIES
	OUTPUT_NAME "d2rl-skorbis-qol-bundle"
	# Static C++ runtime: the DLL needs no extra Visual C++ runtime files.
	MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
if(MSVC)
	target_compile_options(SkorbisQolBundle PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
