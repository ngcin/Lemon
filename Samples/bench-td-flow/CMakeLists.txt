# bench-td-flow — M9 批⑤ 流场验收官（1000 followers @64×64，nav ≤2ms 门禁）
add_executable(lemon-bench-td-flow main.cpp)
target_link_libraries(lemon-bench-td-flow PRIVATE lemon-engine)
