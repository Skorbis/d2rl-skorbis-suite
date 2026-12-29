# Offline tests of the vault's own file (../src/vault_in.*): no game, no SDK. cmake -S suite/safeguards-bundle/plugin/tests -B build-local/vault-tests -A x64
cmake_minimum_required(VERSION 3.29)
project(VaultInTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_executable(vault_in_tests vault_in_tests.cpp ../src/vault_in.cpp ../src/vault_disk.cpp)
if(MSVC)
	target_compile_options(vault_in_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
enable_testing()
add_test(NAME vault_in COMMAND vault_in_tests)

# The needs of an item in its kept tooltip
add_executable(vault_tip_tests vault_tip_tests.cpp)
if(MSVC)
	target_compile_options(vault_tip_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME vault_tip COMMAND vault_tip_tests)

# "Take all out": the order and the text at the end
add_executable(vault_all_tests vault_all_tests.cpp)
if(MSVC)
	target_compile_options(vault_all_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME vault_all COMMAND vault_all_tests)

# Items on a plugin's page: the bytes that say whose page it is
add_executable(vault_owner_tests vault_owner_tests.cpp ../src/sk_item_bytes.cpp)
target_include_directories(vault_owner_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/PluginSDK/include")
if(MSVC)
	target_compile_options(vault_owner_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
endif()
add_test(NAME vault_owner COMMAND vault_owner_tests)
