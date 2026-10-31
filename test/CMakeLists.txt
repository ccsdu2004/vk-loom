add_executable(window_contract contract/WindowContract.cpp)
target_link_libraries(window_contract PRIVATE loom::loom)
add_test(NAME window_contract COMMAND window_contract)
# Requires a windowing session; skip with `ctest -LE requires_display`.
set_tests_properties(window_contract PROPERTIES LABELS "requires_display")

add_executable(data_contract contract/DataContract.cpp)
target_link_libraries(data_contract PRIVATE loom::loom)
add_test(NAME data_contract COMMAND data_contract)

add_executable(resource_contract contract/ResourceContract.cpp)
target_link_libraries(resource_contract PRIVATE loom::loom)
add_test(NAME resource_contract COMMAND resource_contract)

add_executable(sync_policy_contract contract/SyncPolicyContract.cpp)
target_link_libraries(sync_policy_contract PRIVATE loom::loom)
add_test(NAME sync_policy_contract COMMAND sync_policy_contract)

add_executable(lifetime_policy_contract contract/LifetimePolicyContract.cpp)
target_link_libraries(lifetime_policy_contract PRIVATE loom::loom)
add_test(NAME lifetime_policy_contract COMMAND lifetime_policy_contract)
