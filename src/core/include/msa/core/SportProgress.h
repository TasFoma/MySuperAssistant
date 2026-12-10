#pragma once

#include "msa/core/SportWorkout.h"

#include <compare>
#include <span>

namespace msa::core
{
struct SportProgressKey
{
    std::string exerciseIdentifier{};
    SportSide side{SportSide::Both};
    int loadKind{0};
    int dumbbellQuantity{0};
    int bodyweightMode{0};
    SportExecutionConditions conditions{};
    std::string unknownContext{};
    auto operator<=>(const SportProgressKey&) const = default;
};
struct SportExerciseResult
{
    std::string workoutIdentifier{};
    std::string revisionIdentifier{};
    std::chrono::year_month_day date{};
    SportActualSet actual{};
    SportInstant started{};
};
struct SportProgressSeries
{
    SportProgressKey key{};
    std::vector<SportExerciseResult> results{};
};
/// @brief Проецирует текущие сохранённые редакции; конфликтующие входы отклоняются.
[[nodiscard]] SportResult<std::vector<SportProgressSeries>>
buildSportProgress(std::span<const SportWorkoutRecord> records);
/// @brief Возвращает подходы последнего сопоставимого занятия до даты текущего; сам результат исключается.
/// @param series Проекция только текущих сохранённых редакций из buildSportProgress.
/// @param workout Текущее занятие с датой и устойчивой идентичностью.
/// @param item Упражнение с текущими условиями выполнения.
/// @param actual Сторона и режим нагрузки текущего подхода; повторения не используются.
/// @return Подходы одного прошлого занятия или пустой список при неизвестных/несопоставимых условиях.
[[nodiscard]] std::vector<SportExerciseResult> previousSportResults(std::span<const SportProgressSeries> series,
                                                                    const SportWorkoutDraft& workout,
                                                                    const SportWorkoutItem& item,
                                                                    const SportActualSet& actual);
} // namespace msa::core
