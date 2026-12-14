#include "InMemoryEventRepository.h"

#include "msa/core/CalendarService.h"
#include "msa/core/EventService.h"

#include <gtest/gtest.h>

#include <algorithm>

namespace msa::core {
namespace {
using namespace std::chrono;
constexpr auto kTuesday = year{2030}/1/29;
constexpr auto kThursday = year{2030}/1/31;
constexpr auto kNextThursday = year{2030}/2/7;
constexpr unsigned kTuesdayThursday{(1U << 1) | (1U << 3)};

EventSchedule dailyMeeting()
{
    return {.title = "Тестовый дейлик", .date = kTuesday, .time = hours{10},
        .repeat = EventRepeat::Weekly,
        .timing = {.duration = minutes{30}, .timeZone = "Etc/UTC", .weekdays = kTuesdayThursday}};
}
class RecurringCalendarTest : public ::testing::Test {
protected:
    InMemoryEventRepository repository{};
    EventService service{repository};
    CalendarService calendar{repository};
};

TEST_F(RecurringCalendarTest, SelectedWeekdaysRespectStartIntervalAndInclusiveEndAcrossMonth)
{
    auto schedule = dailyMeeting();
    schedule.timing.interval = 2;
    schedule.timing.until = year{2030}/2/14;
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent({}, schedule)));
    const auto entries = calendar.occurrences(year{2030}/1/1, year{2030}/3/1);
    ASSERT_EQ(entries.size(), 4U);
    EXPECT_EQ(entries[0].originalDate, kTuesday);
    EXPECT_EQ(entries[1].originalDate, kThursday);
    EXPECT_EQ(entries[2].originalDate, year{2030}/2/12);
    EXPECT_EQ(entries[3].originalDate, year{2030}/2/14);
}

TEST_F(RecurringCalendarTest, SprintReplacesOneThursdayWithoutOriginalOrDuplicateAfterResave)
{
    const auto identifier = std::get<std::int64_t>(service.saveEvent({}, dailyMeeting()));
    auto sprint = dailyMeeting();
    sprint.title = "Тестовый спринт";
    sprint.date = kThursday;
    sprint.time = hours{14};
    sprint.timing.duration = hours{1};
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, sprint, EventEditScope::One, kThursday)));
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, sprint, EventEditScope::One, kThursday)));
    const auto entries = calendar.occurrences(kTuesday, year{2030}/2/9);
    ASSERT_EQ(entries.size(), 4U);
    EXPECT_EQ(entries[1].event.title, "Тестовый спринт");
    EXPECT_TRUE(entries[1].exception);
    EXPECT_EQ(entries[1].originalDate, kThursday);
    EXPECT_EQ(entries[1].start, local_days{kThursday} + hours{14});
    EXPECT_EQ(entries[3].event.title, "Тестовый дейлик");
    EXPECT_EQ(repository.all().size(), 1U);
    EXPECT_EQ(repository.find(identifier)->exceptions.size(), 1U);
}

TEST_F(RecurringCalendarTest, MovedOccurrenceAppearsOnlyAtDestinationEvenOutsideOriginalRange)
{
    const auto identifier = std::get<std::int64_t>(service.saveEvent({}, dailyMeeting()));
    auto moved = dailyMeeting();
    moved.date = year{2030}/4/1;
    moved.time = hours{23} + minutes{30};
    moved.timing.duration = hours{2};
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, moved, EventEditScope::One, kThursday)));
    EXPECT_TRUE(calendar.eventsForDate(kThursday).empty());
    const auto destination = calendar.occurrences(year{2030}/4/2, year{2030}/4/3);
    ASSERT_EQ(destination.size(), 2U);
    EXPECT_TRUE(destination.front().exception);
    EXPECT_EQ(destination.front().originalDate, kThursday);
    EXPECT_EQ(destination.front().end, local_days{year{2030}/4/2} + hours{1} + minutes{30});
}

TEST_F(RecurringCalendarTest, FollowingChangeKeepsPastAndExceptionsAndHasStableSingleSeries)
{
    const auto identifier = std::get<std::int64_t>(service.saveEvent({}, dailyMeeting()));
    auto special = dailyMeeting();
    special.date = kNextThursday;
    special.title = "Особый спринт";
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, special, EventEditScope::One, kNextThursday)));
    auto following = dailyMeeting();
    following.date = year{2030}/2/5;
    following.time = hours{11};
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, following, EventEditScope::Following, following.date)));
    EXPECT_EQ(calendar.eventsForDate(kTuesday).front().time, hours{10});
    EXPECT_EQ(calendar.eventsForDate(year{2030}/2/5).front().time, hours{11});
    EXPECT_EQ(calendar.eventsForDate(kNextThursday).front().title, "Особый спринт");
    EXPECT_EQ(repository.find(identifier)->exceptions.size(), 1U);
    EXPECT_EQ(repository.all().size(), 1U);
}

TEST_F(RecurringCalendarTest, WholeSeriesChangePreservesReplacementAndCancellation)
{
    const auto identifier = std::get<std::int64_t>(service.saveEvent({}, dailyMeeting()));
    auto special = dailyMeeting();
    special.date = kThursday;
    special.title = "Замена";
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, special, EventEditScope::One, kThursday)));
    ASSERT_TRUE(std::holds_alternative<std::monostate>(service.cancelEvent(identifier, EventEditScope::One, kNextThursday)));
    auto changed = dailyMeeting();
    changed.title = "Новое название серии";
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, changed)));
    EXPECT_EQ(calendar.eventsForDate(kThursday).front().title, "Замена");
    EXPECT_TRUE(calendar.eventsForDate(kNextThursday).empty());
    EXPECT_EQ(calendar.eventsForDate(year{2030}/2/5).front().title, changed.title);
}

TEST_F(RecurringCalendarTest, CancellationScopesDoNotDeletePastOrOtherSeries)
{
    const auto identifier = std::get<std::int64_t>(service.saveEvent({}, dailyMeeting()));
    const auto other = std::get<std::int64_t>(service.saveEvent({}, dailyMeeting()));
    ASSERT_TRUE(std::holds_alternative<std::monostate>(service.cancelEvent(identifier, EventEditScope::Following, kThursday)));
    EXPECT_EQ(calendar.eventsForDate(kTuesday).size(), 2U);
    EXPECT_EQ(calendar.eventsForDate(kThursday).size(), 1U);
    ASSERT_TRUE(std::holds_alternative<std::monostate>(service.cancelEvent(other, EventEditScope::All, kTuesday)));
    EXPECT_EQ(calendar.eventsForDate(kTuesday).size(), 1U);
    EXPECT_TRUE(calendar.eventsForDate(kThursday).empty());
}

TEST_F(RecurringCalendarTest, DailyIntervalAndMonthlyClampKeepOriginalAnchor)
{
    auto schedule = dailyMeeting();
    schedule.repeat = EventRepeat::Daily;
    schedule.timing.interval = 3;
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent({}, schedule)));
    EXPECT_FALSE(calendar.eventsForDate(year{2030}/2/1).empty());
    EXPECT_TRUE(calendar.eventsForDate(year{2030}/2/2).empty());
    schedule.date = kThursday;
    schedule.repeat = EventRepeat::Monthly;
    schedule.timing.interval = 1;
    const auto identifier = std::get<std::int64_t>(service.saveEvent({}, schedule));
    const auto february = calendar.eventsForDate(year{2030}/2/28);
    EXPECT_TRUE(std::ranges::any_of(february, [identifier](const Event& item) { return item.identifier == identifier; }));
    const auto march = calendar.eventsForDate(year{2030}/3/31);
    EXPECT_TRUE(std::ranges::any_of(march, [identifier](const Event& item) { return item.identifier == identifier; }));
    EXPECT_EQ(repository.find(identifier)->date, kThursday);
}

TEST_F(RecurringCalendarTest, FollowingSupersedesLaterSegmentsButKeepsTheirIndividualExceptions)
{
    const auto identifier = std::get<std::int64_t>(service.saveEvent({}, dailyMeeting()));
    auto later = dailyMeeting();
    later.date = year{2030}/2/12;
    later.time = hours{12};
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, later, EventEditScope::Following, later.date)));
    auto changed = dailyMeeting();
    changed.date = year{2030}/2/5;
    changed.time = hours{11};
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, changed, EventEditScope::Following, changed.date)));
    EXPECT_EQ(calendar.eventsForDate(year{2030}/2/12).front().time, hours{11});
    EXPECT_EQ(calendar.eventsForDate(kTuesday).front().time, hours{10});
    EXPECT_EQ(repository.find(identifier)->segments.size(), 1U);
}

TEST_F(RecurringCalendarTest, LegacyUpdateChangesBasicFieldsInEverySegmentWithoutLosingExceptions)
{
    const auto identifier = std::get<std::int64_t>(service.saveEvent({}, dailyMeeting()));
    auto following = dailyMeeting();
    following.date = year{2030}/2/5;
    following.time = hours{11};
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, following, EventEditScope::Following, following.date)));
    auto sprint = dailyMeeting();
    sprint.date = kNextThursday;
    sprint.title = "Спринт";
    sprint.time = hours{14};
    ASSERT_TRUE(std::holds_alternative<std::int64_t>(service.saveEvent(identifier, sprint, EventEditScope::One, kNextThursday)));
    ASSERT_TRUE(std::holds_alternative<std::monostate>(service.updateEvent(identifier, "Новое название", kTuesday,
        hours{9}, "Описание", EventRepeat::Weekly)));
    EXPECT_EQ(calendar.eventsForDate(kTuesday).front().time, hours{9});
    EXPECT_EQ(calendar.eventsForDate(year{2030}/2/5).front().time, hours{9});
    EXPECT_EQ(calendar.eventsForDate(year{2030}/2/5).front().title, "Новое название");
    EXPECT_EQ(calendar.eventsForDate(kNextThursday).front().title, "Спринт");
    EXPECT_EQ(calendar.eventsForDate(kNextThursday).front().time, hours{14});
    EXPECT_EQ(repository.find(identifier)->segments.size(), 1U);
    EXPECT_EQ(repository.find(identifier)->exceptions.size(), 1U);
    EXPECT_TRUE(std::holds_alternative<EventRejection>(service.updateEvent(identifier, "Спринт", kNextThursday,
        hours{14}, "", EventRepeat::None)));
    EXPECT_EQ(repository.find(identifier)->date, kTuesday);
    EXPECT_EQ(repository.find(identifier)->repeat, EventRepeat::Weekly);
}

TEST_F(RecurringCalendarTest, InvalidRulesLeaveRepositoryUntouched)
{
    for (const auto interval : {0, -1, 367}) {
        auto schedule = dailyMeeting();
        schedule.timing.interval = interval;
        EXPECT_TRUE(std::holds_alternative<EventRejection>(service.saveEvent({}, schedule)));
    }
    auto schedule = dailyMeeting();
    schedule.timing.until = year{2030}/1/1;
    EXPECT_TRUE(std::holds_alternative<EventRejection>(service.saveEvent({}, schedule)));
    schedule.timing.until.reset();
    schedule.timing.duration = hours{169};
    EXPECT_TRUE(std::holds_alternative<EventRejection>(service.saveEvent({}, schedule)));
    EXPECT_TRUE(repository.all().empty());
    EXPECT_TRUE(calendar.occurrences(year{2030}/1/1, year{2030}/4/1).empty());
}
}
} // namespace msa::core
