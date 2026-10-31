add_executable(window_contract contract/window_contract.cpp)
target_link_libraries(window_contract PRIVATE loom::loom)
add_test(NAME window_contract COMMAND window_contract)
# Requires a windowing session; skip with `ctest -LE requires_display`.
set_tests_properties(window_contract PROPERTIES LABELS "requires_display")
