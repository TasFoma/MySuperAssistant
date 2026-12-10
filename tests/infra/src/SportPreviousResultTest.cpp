#include "msa/core/SportWorkoutService.h"
#include "msa/infra/SportCatalog.h"
#include "msa/ui/SportJournalModel.h"
#include "msa/ui/SportWorkoutEditor.h"

#include <gtest/gtest.h>

#include <algorithm>

namespace
{
[[nodiscard]] msa::core::SportWorkoutDraft draft()
{
    const auto catalog = msa::infra::loadBundledSportCatalog();
    const auto exercise = std::ranges::find(catalog, "sport-04", &msa::core::SportExerciseRevision::identifier);
    msa::core::SportProgramItem item;
    item.identifier = "item";
    item.exercise = *exercise;
    item.conditions.amplitude = "Одинаковый ориентир";
    item.conditions.comparable = true;
    item.sets = {{"planned", 8, msa::core::DumbbellLoad{125, 1}, msa::core::SportSide::Both}};
    const msa::core::SportSessionTemplate session{"session", "Тестовое занятие", {item}};

    return std::get<msa::core::SportWorkoutDraft>(msa::core::SportWorkoutService{}.start(
        std::nullopt, session, "current", std::chrono::year{2026} / 11 / 25, msa::core::SportInstant{}));
}
} // namespace
TEST(SportPreviousResultTest, ExplicitPlanCopyDoesNotPerformAndResetPreservesRawInput)
{
    msa::ui::SportWorkoutEditor editor;
    editor.openDraft({draft(), {}, 1});
    const auto identifier = QString::fromStdString(editor.checkpoint().draft.items.front().actual.front().identifier);
    EXPECT_TRUE(editor.items()
                    .front()
                    .toMap()
                    .value("sets")
                    .toList()
                    .front()
                    .toMap()
                    .value("fields")
                    .toList()
                    .front()
                    .toMap()
                    .value("value")
                    .toString()
                    .isEmpty());
    editor.usePlan("item", identifier);
    EXPECT_EQ(editor.checkpoint().editorText.at(identifier.toStdString() + "/reps"), "8");
    EXPECT_EQ(editor.checkpoint().editorText.at(identifier.toStdString() + "/mass"), "1.25");
    EXPECT_EQ(editor.checkpoint().draft.items.front().actual.front().state, msa::core::SportSetState::Pending);
    editor.recordSet("item", identifier);
    EXPECT_EQ(editor.checkpoint().draft.items.front().actual.front().state, msa::core::SportSetState::Performed);
    editor.resetSet("item", identifier);
    EXPECT_EQ(editor.checkpoint().draft.items.front().actual.front().state, msa::core::SportSetState::Pending);
    editor.setField(identifier + "/mass", "1,");
    const auto checkpoint = editor.checkpoint();
    msa::ui::SportWorkoutEditor restored;
    restored.openDraft(checkpoint);
    EXPECT_EQ(restored.checkpoint().editorText.at(identifier.toStdString() + "/mass"), "1,");
    EXPECT_EQ(restored.checkpoint().editorText.at(identifier.toStdString() + "/reps"), "8");
    EXPECT_EQ(restored.checkpoint().draft.items.front().actual.front().state, msa::core::SportSetState::Pending);
}
TEST(SportPreviousResultTest, PreviousHintTracksCurrentHeadAndRawContextWithoutCopyingValues)
{
    auto previous = draft();
    previous.identifier = "previous";
    previous.date = std::chrono::year{2026} / 11 / 24;
    auto& actual = previous.items.front().actual.front();
    actual.state = msa::core::SportSetState::Performed;
    actual.repetitions = 7;
    actual.load = msa::core::DumbbellLoad{100, 1};
    msa::core::SportWorkoutRevision head{"revision", {}, previous, false};
    msa::ui::SportWorkoutEditor editor;
    editor.openDraft({draft(), {}, 1});
    const auto identifier = QString::fromStdString(editor.checkpoint().draft.items.front().actual.front().identifier);
    editor.setPreviousResults({{head}});
    auto hint = editor.previousResults().value(identifier).toMap();
    EXPECT_EQ(hint.value("workoutId").toString(), "previous");
    EXPECT_TRUE(hint.value("text").toString().contains("7 повт."));
    EXPECT_TRUE(editor.checkpoint().editorText.empty());
    editor.setField("item/amplitude", "Другой ориентир");
    EXPECT_TRUE(editor.previousResults().value(identifier).toMap().value("workoutId").toString().isEmpty());
    editor.setField("item/amplitude", "Одинаковый ориентир");
    head.identifier = "corrected";
    head.workout.items.front().actual.front().repetitions = 9;
    editor.setPreviousResults({{head}});
    hint = editor.previousResults().value(identifier).toMap();
    EXPECT_TRUE(hint.value("text").toString().contains("9 повт."));
    EXPECT_FALSE(editor.checkpoint().draft.items.front().actual.front().repetitions.has_value());
}
TEST(SportPreviousResultTest, PendingLoadRequiresEntryOrExplicitPlanCopy)
{
    msa::ui::SportWorkoutEditor editor;
    editor.openDraft({draft(), {}, 1});
    const auto identifier = QString::fromStdString(editor.checkpoint().draft.items.front().actual.front().identifier);
    const auto fields = editor.items().front().toMap().value("sets").toList().front().toMap().value("fields").toList();
    EXPECT_TRUE(fields.at(1).toMap().value("value").toString().isEmpty());
    editor.setField(identifier + "/reps", "8");
    editor.recordSet("item", identifier);
    EXPECT_EQ(editor.checkpoint().draft.items.front().actual.front().state, msa::core::SportSetState::Pending);
    editor.usePlan("item", identifier);
    editor.recordSet("item", identifier);
    EXPECT_EQ(editor.checkpoint().draft.items.front().actual.front().state, msa::core::SportSetState::Performed);
}

TEST(SportPreviousResultTest, ResetPendingOrSkippedSetDoesNotAdoptPlanMass)
{
    msa::ui::SportWorkoutEditor editor;
    editor.openDraft({draft(), {}, 1});
    const auto identifier = QString::fromStdString(editor.checkpoint().draft.items.front().actual.front().identifier);
    editor.resetSet("item", identifier);
    EXPECT_TRUE(editor.checkpoint().editorText.at(identifier.toStdString() + "/mass").empty());
    editor.setField(identifier + "/reps", "8");
    editor.recordSet("item", identifier);
    EXPECT_EQ(editor.checkpoint().draft.items.front().actual.front().state, msa::core::SportSetState::Pending);
    editor.skipSet("item", identifier);
    editor.resetSet("item", identifier);
    editor.recordSet("item", identifier);
    EXPECT_EQ(editor.checkpoint().draft.items.front().actual.front().state, msa::core::SportSetState::Pending);
}
TEST(SportPreviousResultTest, StorageRetryStateClearsOnlyOnAcknowledgementAndDatesAcceptBothFormats)
{
    msa::ui::SportWorkoutEditor editor;
    editor.openDraft({draft(), {}, 1});
    EXPECT_EQ(editor.workoutIdentifier(), "current");
    EXPECT_EQ(editor.fields().front().toMap().value("value").toString(), "25.11.2026");
    editor.reportStorageError("Не удалось записать");
    EXPECT_TRUE(editor.hasStorageError());
    editor.setField("date", "24.11.2026");
    EXPECT_TRUE(editor.hasStorageError());
    EXPECT_EQ(std::get<msa::core::SportWorkoutDraft>(editor.candidate()).date, std::chrono::year{2026} / 11 / 24);
    editor.setField("date", "2026-11-23");
    EXPECT_EQ(std::get<msa::core::SportWorkoutDraft>(editor.candidate()).date, std::chrono::year{2026} / 11 / 23);
    editor.acknowledge(2);
    EXPECT_TRUE(editor.saved());
    EXPECT_FALSE(editor.hasStorageError());
}

TEST(SportPreviousResultTest, ChangedPerformedInputBlocksPreviewAndSaveUntilExplicitApplication)
{
    msa::ui::SportWorkoutEditor editor;
    editor.openDraft({draft(), {}, 1});
    const auto identifier = QString::fromStdString(editor.checkpoint().draft.items.front().actual.front().identifier);
    editor.usePlan("item", identifier);
    editor.recordSet("item", identifier);
    editor.setField(identifier + "/reps", "9");
    EXPECT_TRUE(editor.setFeedback().value(identifier).toMap().value("modified").toBool());
    EXPECT_FALSE(editor.preparePreview());
    EXPECT_TRUE(std::holds_alternative<msa::core::SportRejection>(editor.candidate()));
    EXPECT_EQ(editor.checkpoint().draft.items.front().actual.front().repetitions, 8);
    const auto checkpoint = editor.checkpoint();
    msa::ui::SportWorkoutEditor restored;
    restored.openDraft(checkpoint);
    EXPECT_FALSE(restored.preparePreview());
    EXPECT_EQ(restored.checkpoint().editorText.at(identifier.toStdString() + "/reps"), "9");
    restored.recordSet("item", identifier);
    EXPECT_TRUE(restored.preparePreview());
    EXPECT_EQ(std::get<msa::core::SportWorkoutDraft>(restored.candidate()).items.front().actual.front().repetitions, 9);
    restored.setField(identifier + "/mass", "1,");
    EXPECT_FALSE(restored.preparePreview());
    EXPECT_EQ(restored.checkpoint().editorText.at(identifier.toStdString() + "/mass"), "1,");
}
TEST(SportPreviousResultTest, InvalidSetReportsLocalFeedbackAndPendingSetCannotPreview)
{
    msa::ui::SportWorkoutEditor editor;
    editor.openDraft({draft(), {}, 1});
    const auto identifier = QString::fromStdString(editor.checkpoint().draft.items.front().actual.front().identifier);
    editor.recordSet("item", identifier);
    EXPECT_FALSE(editor.setFeedback().value(identifier).toMap().value("error").toString().isEmpty());
    EXPECT_FALSE(editor.preparePreview());
    editor.skipSet("item", identifier);
    EXPECT_TRUE(editor.preparePreview());
}

TEST(SportPreviousResultTest, ProgramRepeatCopiesOnlyExplicitDoseAndCanChooseOtherSide)
{
    auto workout = draft();
    msa::core::SportProgramCheckpoint checkpoint;
    checkpoint.program.identifier = "program";
    checkpoint.program.revision = "revision";
    checkpoint.program.title = "Программа";
    checkpoint.program.sessions = {workout.originalPlan};
    msa::ui::SportProgramEditor editor;
    editor.open(checkpoint, std::nullopt);
    editor.setField("planned/reps", "12");
    editor.setField("planned/mass", "2,50");
    editor.repeatSet("item", "planned", "repeated", false);
    EXPECT_EQ(editor.checkpoint().program.sessions.front().items.front().sets.size(), 2);
    EXPECT_EQ(editor.checkpoint().editorText.at("repeated/reps"), "12");
    EXPECT_EQ(editor.checkpoint().editorText.at("repeated/mass"), "2,50");
    EXPECT_EQ(editor.checkpoint().program.sessions.front().items.front().sets.back().identifier, "repeated");
    editor.addSet("item", "empty");
    EXPECT_TRUE(editor.checkpoint().editorText.at("empty/reps").empty());
    const auto catalog = msa::infra::loadBundledSportCatalog();
    const auto exercise = std::ranges::find(catalog, "sport-19", &msa::core::SportExerciseRevision::identifier);
    auto& item = checkpoint.program.sessions.front().items.front();
    item.exercise = *exercise;
    item.sets.front().load = msa::core::BodyweightLoad{};
    item.sets.front().side = exercise->sides.front();
    editor.open(checkpoint, std::nullopt);
    editor.repeatSet("item", "planned", "opposite", true);
    EXPECT_EQ(editor.checkpoint().program.sessions.front().items.front().sets.size(), 2);
    EXPECT_EQ(editor.checkpoint().program.sessions.front().items.front().sets.back().side, exercise->sides.back());
    EXPECT_EQ(editor.checkpoint().program.sessions.front().items.front().sets.front().side, exercise->sides.front());
}
TEST(SportPreviousResultTest, PreviewBackReturnsToFieldsAndPreviousResultBackResumesSameWorkout)
{
    msa::ui::SportJournalModel journal;
    auto* active = journal.workoutEditor();
    active->openDraft({draft(), {}, 1});
    const auto identifier = QString::fromStdString(active->checkpoint().draft.items.front().actual.front().identifier);
    active->usePlan("item", identifier);
    active->recordSet("item", identifier);
    active->reportError("Прежний отказ перехода к итогам");
    EXPECT_TRUE(active->preparePreview());
    EXPECT_FALSE(active->status().contains("Прежний отказ"));
    active->goBack();
    EXPECT_TRUE(active->visible());
    EXPECT_FALSE(active->preview());
    active->acknowledge(2);
    journal.openPreviousWorkout("previous");
    active->close();
    EXPECT_FALSE(active->visible());
    auto previous = draft();
    previous.identifier = "previous";
    journal.resultEditor()->openResult({"revision", {}, previous, false});
    journal.resultEditor()->close();
    EXPECT_TRUE(active->visible());
    EXPECT_EQ(active->workoutIdentifier(), "current");
    EXPECT_EQ(active->checkpoint().draft.items.front().actual.front().repetitions, 8);
}

TEST(SportPreviousResultTest, HistoryOrdersSameDaySessionsByStartAndLabelsLocalTime)
{
    msa::ui::SportJournalModel journal;
    std::vector<msa::core::SportWorkoutRecord> records;
    for (int index = 0; index < 40; ++index)
    {
        auto workout = draft();
        workout.identifier = "history-" + std::to_string(index);
        workout.timer.begin = msa::core::SportInstant{std::chrono::hours{index}};
        workout.utcOffsetMinutes = 180;
        records.push_back({{"revision-" + std::to_string(index), {}, workout, false}});
    }
    journal.applyHistory(records);
    const auto history = journal.history();
    ASSERT_EQ(history.size(), 40);
    EXPECT_EQ(history.front().toMap().value("identifier").toString(), "history-39");
    EXPECT_TRUE(history.front().toMap().value("status").toString().contains("Начало 18:00:00"));
    EXPECT_EQ(history.back().toMap().value("identifier").toString(), "history-0");
}
