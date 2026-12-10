#include "SportTestData.h"
#include "msa/core/SportProgress.h"

#include <gtest/gtest.h>

using namespace msa::core;
TEST(SportProgressTest, UsesCurrentCorrectionAndRejectsDuplicateWorkout)
{
    const auto current = msa::test::sportResult();
    auto edited = current.workout;
    edited.items.front().actual.front().repetitions = 12;
    const auto next =
        std::get<SportWorkoutRevision>(SportWorkoutService{}.correct(current, "revision", edited, "next"));
    const std::vector<SportWorkoutRecord> records{{next}};
    const auto series = std::get<std::vector<SportProgressSeries>>(buildSportProgress(records));
    ASSERT_EQ(series.size(), 1U);
    EXPECT_EQ(series.front().results.front().actual.repetitions, 12);
    const std::vector<SportWorkoutRecord> duplicate{{current}, {next}};
    EXPECT_TRUE(std::holds_alternative<SportRejection>(buildSportProgress(duplicate)));
}
TEST(SportProgressTest, SeparatesConditionsAndSides)
{
    const auto first = msa::test::sportResult();
    auto second = first;
    second.workout.identifier = "second";
    second.workout.items.front().plan.conditions.supportHeightMillimeters = 500;
    const std::vector<SportWorkoutRecord> records{{first}, {second}};
    EXPECT_EQ(std::get<std::vector<SportProgressSeries>>(buildSportProgress(records)).size(), 2U);
}
TEST(SportProgressTest, SameDayProgressUsesStartTimeAndKeepsApproachOrderWithinWorkout)
{
    auto earlier = msa::test::sportResult();
    earlier.workout.items.front().plan.conditions.amplitude = "Полная";
    auto later = earlier;
    later.identifier = "later-revision";
    later.workout.identifier = "later-workout";
    later.workout.timer.begin += std::chrono::hours{1};
    auto additional = later.workout.items.front().actual.front();
    additional.identifier = "additional-set";
    later.workout.items.front().actual.push_back(additional);
    const std::vector<SportWorkoutRecord> records{{later}, {earlier}};
    const auto series = std::get<std::vector<SportProgressSeries>>(buildSportProgress(records));
    ASSERT_EQ(series.size(), 1U);
    const auto& points = series.front().results;
    ASSERT_EQ(points.size(), 3U);
    EXPECT_EQ(points.front().workoutIdentifier, earlier.workout.identifier);
    EXPECT_EQ(points.at(1).actual.identifier, later.workout.items.front().actual.front().identifier);
    EXPECT_EQ(points.back().actual.identifier, "additional-set");
}
TEST(SportProgressTest, EntirelySkippedAndMissingDataNeverCreateZeroResults)
{
    auto result = msa::test::sportResult();
    result.entirelySkipped = true;
    const std::vector<SportWorkoutRecord> records{{result}};
    EXPECT_TRUE(std::get<std::vector<SportProgressSeries>>(buildSportProgress(records)).empty());
    EXPECT_TRUE(std::get<std::vector<SportProgressSeries>>(buildSportProgress({})).empty());
}
TEST(SportProgressTest, PreviousResultsUseLatestComparableWorkoutAndCurrentHead)
{
    auto first = msa::test::sportResult();
    first.workout.items.front().plan.conditions.amplitude = "Полная";
    auto latest = first;
    latest.identifier = "corrected";
    latest.workout.identifier = "latest";
    latest.workout.date = std::chrono::year{2026} / 11 / 25;
    latest.workout.items.front().actual.front().repetitions = 12;
    auto otherSet = latest.workout.items.front().actual.front();
    otherSet.identifier = "second-set";
    otherSet.repetitions = 10;
    latest.workout.items.front().actual.push_back(otherSet);
    const std::vector<SportWorkoutRecord> records{{latest}, {first}};
    const auto series = std::get<std::vector<SportProgressSeries>>(buildSportProgress(records));
    auto current = msa::test::sportDraft();
    current.identifier = "current";
    current.date = std::chrono::year{2026} / 11 / 26;
    current.items.front().plan.conditions = first.workout.items.front().plan.conditions;
    const auto values =
        previousSportResults(series, current, current.items.front(), current.items.front().actual.front());
    ASSERT_EQ(values.size(), 2U);
    EXPECT_EQ(values.front().workoutIdentifier, "latest");
    EXPECT_EQ(values.front().revisionIdentifier, "corrected");
    EXPECT_EQ(values.front().actual.repetitions, 12);
    EXPECT_EQ(values.back().actual.repetitions, 10);
    current.identifier = "latest";
    const auto earlier =
        previousSportResults(series, current, current.items.front(), current.items.front().actual.front());
    ASSERT_EQ(earlier.size(), 1U);
    EXPECT_EQ(earlier.front().workoutIdentifier, first.workout.identifier);
}
TEST(SportProgressTest, PreviousResultsSeparateSidesConditionsLoadModesAndUnknownContext)
{
    auto previous = msa::test::sportResult();
    previous.workout.items.front().plan.conditions.amplitude = "Полная";
    previous.workout.items.front().plan.conditions.supportHeightMillimeters = 400;
    previous.workout.items.front().actual.front().side = SportSide::Left;
    previous.workout.items.front().actual.front().load = DumbbellLoad{200, 2};
    const std::vector<SportWorkoutRecord> records{{previous}};
    const auto series = std::get<std::vector<SportProgressSeries>>(buildSportProgress(records));
    auto current = previous.workout;
    current.identifier = "current";
    const auto hasPrevious = [&series, &current]()
    {
        return !previousSportResults(series, current, current.items.front(), current.items.front().actual.front())
                    .empty();
    };
    EXPECT_TRUE(hasPrevious());
    current.items.front().actual.front().side = SportSide::Right;
    EXPECT_FALSE(hasPrevious());
    current.items.front().actual.front().side = SportSide::Left;
    current.items.front().actual.front().load = DumbbellLoad{200, 1};
    EXPECT_FALSE(hasPrevious());
    current.items.front().actual.front().load = DumbbellLoad{200, 2};
    current.items.front().plan.conditions.supportHeightMillimeters = 500;
    EXPECT_FALSE(hasPrevious());
    current.items.front().plan.conditions.supportHeightMillimeters = 400;
    current.items.front().plan.conditions.comparable = false;
    EXPECT_FALSE(hasPrevious());
}
TEST(SportProgressTest, PreviousResultsKeepBodyweightExtraAndAssistanceSeparate)
{
    const auto previous = msa::test::sportResult();
    const std::vector<SportWorkoutRecord> records{{previous}};
    const auto series = std::get<std::vector<SportProgressSeries>>(buildSportProgress(records));
    auto current = previous.workout;
    current.identifier = "current";
    current.items.front().actual.front().load = BodyweightLoad{200, std::nullopt};
    EXPECT_TRUE(
        previousSportResults(series, current, current.items.front(), current.items.front().actual.front()).empty());
    current.items.front().actual.front().load = BodyweightLoad{std::nullopt, 200};
    EXPECT_TRUE(
        previousSportResults(series, current, current.items.front(), current.items.front().actual.front()).empty());
    current.items.front().actual.front().load = BodyweightLoad{};
    EXPECT_FALSE(
        previousSportResults(series, current, current.items.front(), current.items.front().actual.front()).empty());
}
TEST(SportProgressTest, PreviousResultsExcludeFutureAndUseStartTimeOnSameDate)
{
    auto first = msa::test::sportResult();
    auto latest = first;
    latest.workout.identifier = "latest";
    latest.workout.timer.begin += std::chrono::hours{1};
    auto future = first;
    future.workout.identifier = "future";
    future.workout.timer.begin += std::chrono::hours{3};
    const std::vector<SportWorkoutRecord> records{{future}, {first}, {latest}};
    const auto series = std::get<std::vector<SportProgressSeries>>(buildSportProgress(records));
    auto current = first.workout;
    current.identifier = "current";
    current.timer.begin += std::chrono::hours{2};
    const auto values =
        previousSportResults(series, current, current.items.front(), current.items.front().actual.front());
    ASSERT_EQ(values.size(), 1U);
    EXPECT_EQ(values.front().workoutIdentifier, "latest");
}
