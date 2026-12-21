add_executable(DailyPlanTest
  DailyPlanTest.cpp
  ${REPO_ROOT}/src/study/DailyPlanCore.cpp
  ${REPO_ROOT}/src/study/SrsScheduler.cpp
)

target_include_directories(DailyPlanTest PRIVATE ../../src)

target_link_libraries(DailyPlanTest PRIVATE GTest::gtest_main)

gtest_discover_tests(DailyPlanTest)
