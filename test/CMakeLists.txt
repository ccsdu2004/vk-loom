include(GoogleTest)

add_executable(window_contract contract/WindowContract.cpp)
target_link_libraries(window_contract PRIVATE loom::loom loom::gtest)
# Requires a windowing session; skip with `ctest -LE requires_display`.
gtest_discover_tests(window_contract PROPERTIES LABELS "requires_display")

add_executable(data_contract contract/DataContract.cpp)
target_link_libraries(data_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(data_contract)

add_executable(resource_contract contract/ResourceContract.cpp)
target_link_libraries(resource_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(resource_contract)

add_executable(sync_policy_contract contract/SyncPolicyContract.cpp)
target_link_libraries(sync_policy_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(sync_policy_contract)

add_executable(lifetime_policy_contract contract/LifetimePolicyContract.cpp)
target_link_libraries(lifetime_policy_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(lifetime_policy_contract)

add_executable(render_contract contract/RenderContract.cpp)
target_link_libraries(render_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(render_contract)

add_executable(cull_policy_contract contract/CullPolicyContract.cpp)
target_link_libraries(cull_policy_contract PRIVATE loom::loom loom::gtest)
gtest_discover_tests(cull_policy_contract)
