# Offline tests of the Armory's plan: no game, no call of the SDK. cmake -S suite/qol-bundle/plugin/tests -B build-local/armory-tests -A x64
cmake_minimum_required(VERSION 3.29)
project(ArmoryTests LANGUAGES CXX RC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_executable(armory_tests armory_tests.cpp armory_charm_tests.cpp ../src/armory_plan.cpp ../src/armory_skill_levels.cpp ../src/armory_charms.cpp ../src/armory_view.cpp ../src/armory_charm_look.cpp)
target_include_directories(armory_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")   # only the types of the items: armory_loader.h
if(MSVC)
	target_compile_options(armory_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
enable_testing()
add_test(NAME armory COMMAND armory_tests)

# The window with a controller: buttons, ways, the line at the bottom
add_executable(armory_pad_tests armory_pad_tests.cpp ../src/armory_plan.cpp ../src/armory_skill_levels.cpp ../src/armory_charms.cpp ../src/armory_view.cpp ../src/armory_charm_look.cpp ../src/armory_look.cpp ../src/armory_mercs.cpp ../src/armory_sockets.cpp)
target_include_directories(armory_pad_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")   # only the types of the colour window
if(MSVC)
	target_compile_options(armory_pad_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME armory_pad COMMAND armory_pad_tests)

# The mercenaries of a build: written, read back, damaged, and the same plan with and without them.
add_executable(armory_mercs_tests armory_mercs_tests.cpp ../src/armory_plan.cpp ../src/armory_skill_levels.cpp ../src/armory_charms.cpp ../src/armory_view.cpp ../src/armory_charm_look.cpp ../src/armory_look.cpp ../src/armory_mercs.cpp ../src/armory_sockets.cpp)
if(MSVC)
	target_compile_options(armory_mercs_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME armory_mercs COMMAND armory_mercs_tests)

# Texts and effects of the items in the window (armory_tips.cpp), with a pretend game behind it.
add_executable(armory_tips_tests armory_tips_tests.cpp ../src/armory_plan.cpp ../src/armory_skill_levels.cpp ../src/armory_charms.cpp ../src/armory_view.cpp ../src/armory_charm_look.cpp ../src/armory_look.cpp ../src/armory_mercs.cpp ../src/armory_sockets.cpp ../src/armory_tips.cpp)
target_include_directories(armory_tips_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")
if(MSVC)
	target_compile_options(armory_tips_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME armory_tips COMMAND armory_tips_tests)

# Colours and sockets of the pictures of worn gear (armory_sockets.cpp)
add_executable(armory_look_tests armory_look_tests.cpp ../src/armory_plan.cpp ../src/armory_skill_levels.cpp ../src/armory_charms.cpp ../src/armory_view.cpp ../src/armory_charm_look.cpp ../src/armory_look.cpp ../src/armory_mercs.cpp ../src/armory_sockets.cpp)
if(MSVC)
	target_compile_options(armory_look_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME armory_look COMMAND armory_look_tests)

# The look of the window without the game: tools/draw_armory.py makes pictures of what this writes.
add_executable(armory_draw armory_draw.cpp ../src/armory_plan.cpp ../src/armory_skill_levels.cpp ../src/armory_charms.cpp ../src/armory_view.cpp ../src/armory_charm_look.cpp ../src/armory_look.cpp ../src/armory_mercs.cpp ../src/armory_sockets.cpp)
target_include_directories(armory_draw PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")   # only the types of the colour window
if(MSVC)
	target_compile_options(armory_draw PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()

# The stacks of the Socketables / Materials tabs (Deposit, tokens), with a pretend loader behind it.
add_executable(stash_stack_tests stash_stack_tests.cpp)
target_include_directories(stash_stack_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")
if(MSVC)
	target_compile_options(stash_stack_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME stash_stack COMMAND stash_stack_tests)

# Who holds the charm page of the save, with a pretend loader behind it. "charm_page_tests simple" shows what the simple way would cost.
add_executable(charm_page_tests charm_page_tests.cpp)
target_include_directories(charm_page_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")
if(MSVC)
	target_compile_options(charm_page_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME charm_page COMMAND charm_page_tests)

# The same in the built DLL of the UI Bundle, in a pretend loader. By hand: charm_page_dll_tests <d2rl-skorbis-ui-bundle.dll>
add_executable(charm_page_dll_tests charm_page_dll_tests.cpp)
add_library(charm_page_fake_qol SHARED charm_page_fake_qol.cpp)
add_library(charm_page_fake_old_qol SHARED charm_page_fake_qol.cpp)
target_compile_definitions(charm_page_fake_old_qol PRIVATE FAKE_OLD)
add_dependencies(charm_page_dll_tests charm_page_fake_qol charm_page_fake_old_qol)
foreach(one charm_page_dll_tests charm_page_fake_qol charm_page_fake_old_qol)
	target_include_directories(${one} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")
	if(MSVC)
		target_compile_options(${one} PRIVATE /W4 /permissive- /EHsc /utf-8)
	endif()
endforeach()

# The built DLLs of both bundles together in one pretend loader. By hand: charm_page_both_tests <ui dll> <qol dll> [<ui dll of Skorbis Suite 0.1.0>]
add_executable(charm_page_both_tests charm_page_both_tests.cpp)
target_include_directories(charm_page_both_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")
if(MSVC)
	target_compile_options(charm_page_both_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()

# Settings that come over from the UI Bundle, with real files. By hand: takeover_tests <a skorbis-ui-bundle.toml of 0.1.0>
add_executable(takeover_tests takeover_tests.cpp ../src/settings_takeover.cpp ../src/sk_toml.cpp)
target_include_directories(takeover_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")
if(MSVC)
	target_compile_options(takeover_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME takeover COMMAND takeover_tests)

# Perfect Items: only the item's own rolls count, with a pretend loader. "perfect_tests old" judges by the tooltip alone.
add_executable(perfect_tests perfect_tests.cpp)
target_include_directories(perfect_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")
if(MSVC)
	target_compile_options(perfect_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME perfect COMMAND perfect_tests)

# Two DLLs for a test in the game, never shipped: a QoL Bundle whose load fails (fail_plugin.cpp). The .rc = the plugin manifest: without it D2RLoader does not load a DLL. By name only:
#   cmake --build build-local/armory-tests --config Release --target fail_at_once fail_after_page   -> build-local/charm-fail/<at-once | after-page>/
foreach(one at_once after_page)
	string(REPLACE "_" "-" folder ${one})
	add_library(fail_${one} SHARED EXCLUDE_FROM_ALL fail_plugin.cpp ../src/skorbis_qol_bundle.rc)
	target_include_directories(fail_${one} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")
	set_target_properties(fail_${one} PROPERTIES OUTPUT_NAME d2rl-skorbis-qol-bundle RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/../charm-fail/${folder}>"
		ARCHIVE_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/fail_${one}.lib>" PDB_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/fail_${one}.lib>" MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
	if(MSVC)
		target_compile_options(fail_${one} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /EHsc /utf-8>)
	endif()
endforeach()
target_compile_definitions(fail_after_page PRIVATE FAIL_AFTER_PAGE)
