add_game_executable(split_demo SplitDemo.cpp)
add_game_executable(geometry_tests GeometryTests.cpp)
set_target_properties(split_demo geometry_tests PROPERTIES FOLDER "Tests")
add_test(NAME geometry COMMAND geometry_tests)
