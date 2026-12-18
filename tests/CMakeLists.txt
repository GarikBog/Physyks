add_game_executable(split_demo GeometryDemo.cpp)
add_game_executable(geometry_tests GeometryTests.cpp)
add_game_executable(tick_tests TickTests.cpp)
set_target_properties(split_demo geometry_tests tick_tests PROPERTIES FOLDER "Tests")
add_test(NAME geometry COMMAND geometry_tests WORKING_DIRECTORY "${PROJECT_BINARY_DIR}")
add_test(NAME tick COMMAND tick_tests)

add_game_executable(physics_tests PhysicsTests.cpp)
add_test(NAME physics COMMAND physics_tests)

add_game_executable(integration_tests IntegrationTests.cpp)
add_test(NAME integration COMMAND integration_tests)
set_tests_properties(integration PROPERTIES TIMEOUT 20)
