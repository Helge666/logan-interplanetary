add_executable(logan_tests test_engine.cpp)
target_link_libraries(logan_tests PRIVATE logan_dsp Catch2::Catch2WithMain)

include(${catch2_SOURCE_DIR}/extras/Catch.cmake)
catch_discover_tests(logan_tests)
