#include "msa/ui/PlannerDate.h"
#include "msa/ui/PlannerEditor.h"

#include <gtest/gtest.h>

namespace {
using namespace std::chrono;
constexpr auto kDate = year{2026}/11/24;
void ready(msa::ui::ClientModels& models)
{
    models.setConnectionState(msa::core::ClientConnectionState::Ready);
    ASSERT_TRUE(models.applyResult(msa::core::ClientSnapshot{.serverTime = local_days{kDate}, .timeZone = "Asia/Novosibirsk",
        .mainChatIdentifier = 1}, models.sessionRevision(), models.viewRevision()));
}
QVariantMap field(const msa::ui::PlannerEditor& editor, const QString& key)
{
    for (const auto& item : editor.fields()) { if (item.toMap()["key"] == key) { return item.toMap(); } }
    return {};
}
TEST(PlannerUsabilityTest, RussianDatesAllowDigitsAndDefaultMonthYearWithoutChangingWireDates)
{
    const QDate reference{2026, 11, 24};
    for (const auto& text : {"25.11.2026", "25112026", "25.11", "2511", "25", "2026-11-25", "20261125"}) {
        EXPECT_EQ(msa::ui::parsePlannerDate(text, reference), QDate(2026, 11, 25));
    }
    EXPECT_FALSE(msa::ui::parsePlannerDate("31112026", reference).isValid());
    EXPECT_EQ(msa::ui::plannerDateDisplay("2026-11-25", reference), "25.11.2026");
    msa::ui::ClientModels models;
    ready(models);
    msa::ui::PlannerEditor editor{models};
    std::optional<msa::core::ClientSaveTask> saved;
    QObject::connect(&models, &msa::ui::ClientModels::actionRequested, &models, [&saved](const msa::core::ClientAction& action) {
        saved = std::get<msa::core::ClientSaveTask>(std::get<msa::core::ClientPlannerAction>(action));
    });
    editor.newTaskForDate("2026-11-25");
    EXPECT_EQ(field(editor, "dueDate")["displayValue"], "25.11.2026");
    editor.setField("title", "Моя задача");
    editor.setField("dueDate", "25112026");
    ASSERT_TRUE(editor.submit());
    ASSERT_TRUE(saved);
    EXPECT_EQ(saved->dueDate, year{2026}/11/25);
}
TEST(PlannerUsabilityTest, DatePickerPreservesDurationAndOtherFieldsAcrossMonthBoundary)
{
    msa::ui::ClientModels models;
    ready(models);
    msa::ui::PlannerEditor editor{models};
    editor.newCalendarEvent("2026-11-24");
    editor.setField("title", "Моя встреча");
    editor.openDatePicker("date");
    ASSERT_TRUE(editor.datePicker()->active());
    EXPECT_EQ(editor.datePicker()->cells().size(), 42);
    editor.datePicker()->shiftMonth(1);
    editor.datePicker()->choose("2026-12-01");
    EXPECT_FALSE(editor.datePicker()->active());
    EXPECT_EQ(field(editor, "date")["displayValue"], "01.12.2026");
    EXPECT_EQ(field(editor, "title")["value"], "Моя встреча");
    EXPECT_EQ(field(editor, "endDate")["value"], "2026-12-01");
}
TEST(PlannerUsabilityTest, AllMissingRequiredFieldsAreIdentifiedWithoutSending)
{
    msa::ui::ClientModels models;
    ready(models);
    msa::ui::PlannerEditor editor{models};
    int writes{0};
    QObject::connect(&models, &msa::ui::ClientModels::actionRequested, &models, [&writes](const auto&) { ++writes; });
    editor.newCalendarEvent("2026-11-24", "09:00");
    editor.setField("endDate", "");
    editor.setField("timeZone", "");
    EXPECT_FALSE(editor.submit());
    for (const auto& key : {"title", "endDate", "endTime", "timeZone"}) { EXPECT_TRUE(editor.fieldErrors().contains(key)) << key; }
    EXPECT_EQ(writes, 0);
    editor.setField("title", "Название");
    EXPECT_FALSE(editor.fieldErrors().contains("title"));
}
TEST(PlannerUsabilityTest, UnsentDraftSurvivesReconnectButCannotMoveToAnotherServer)
{
    msa::ui::ClientModels models;
    ready(models);
    msa::ui::PlannerEditor editor{models};
    editor.newCalendarEvent("2026-11-24");
    editor.setField("title", "Не терять черновик");
    models.invalidateSession();
    models.setConnectionState(msa::core::ClientConnectionState::Disconnected);
    EXPECT_TRUE(editor.editable());
    EXPECT_FALSE(editor.canSubmit());
    ready(models);
    EXPECT_TRUE(editor.canSubmit());
    EXPECT_EQ(field(editor, "title")["value"], "Не терять черновик");
    models.resetServerData();
    ready(models);
    EXPECT_FALSE(editor.canSubmit());
    EXPECT_EQ(field(editor, "title")["value"], "Не терять черновик");
}
} // namespace
