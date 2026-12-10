#include "msa/core/SportProgress.h"

#include <algorithm>
#include <map>
#include <set>

namespace msa::core
{
namespace
{
[[nodiscard]] SportProgressKey progressKey(const SportWorkoutDraft& workout, const SportWorkoutItem& item,
                                           const SportActualSet& actual)
{
    SportProgressKey key;
    key.exerciseIdentifier = item.plan.exercise.identifier;
    key.side = actual.side;
    key.loadKind = static_cast<int>(actual.load.index());
    key.conditions = item.plan.conditions;
    if (!key.conditions.comparable)
    {
        key.unknownContext =
            std::to_string(workout.identifier.size()) + ":" + workout.identifier + item.plan.identifier;
    }
    if (const auto* load = std::get_if<DumbbellLoad>(&actual.load))
    {
        key.dumbbellQuantity = load->quantity;
    }
    if (const auto* load = std::get_if<BodyweightLoad>(&actual.load))
    {
        key.bodyweightMode = load->extra ? 1 : (load->assistance ? 2 : 0);
    }

    return key;
}
} // namespace
SportResult<std::vector<SportProgressSeries>> buildSportProgress(std::span<const SportWorkoutRecord> records)
{
    std::map<SportProgressKey, std::vector<SportExerciseResult>> grouped;
    std::set<std::string> identifiers;
    for (const auto& record : records)
    {
        const auto& revision = record.current;
        const auto& workout = revision.workout;
        if (revision.identifier.empty() || workout.identifier.empty() || !identifiers.insert(workout.identifier).second)
        {
            return SportRejection{"duplicate", "Передайте одну текущую редакцию каждой тренировки."};
        }
        if (revision.entirelySkipped)
        {
            continue;
        }
        for (const auto& item : workout.items)
        {
            for (const auto& actual : item.actual)
            {
                if (actual.state != SportSetState::Performed)
                {
                    continue;
                }
                if (!actual.repetitions || *actual.repetitions < 1 || *actual.repetitions > 1000)
                {
                    return SportRejection{"set", "Некорректный выполненный подход."};
                }
                if (const auto error = validateSportLoad(actual.load, true))
                {
                    return *error;
                }
                const auto key = progressKey(workout, item, actual);
                grouped[key].push_back(
                    {workout.identifier, revision.identifier, workout.date, actual, workout.timer.begin});
            }
        }
    }
    std::vector<SportProgressSeries> result;
    for (auto& [key, values] : grouped)
    {
        std::ranges::stable_sort(values, [](const auto& first, const auto& second)
        {
            if (first.date != second.date) return first.date < second.date;
            if (first.started != second.started) return first.started < second.started;

            return first.workoutIdentifier < second.workoutIdentifier;
        });
        result.push_back({key, std::move(values)});
    }

    return result;
}
std::vector<SportExerciseResult> previousSportResults(std::span<const SportProgressSeries> series,
                                                      const SportWorkoutDraft& workout, const SportWorkoutItem& item,
                                                      const SportActualSet& actual)
{
    const auto key = progressKey(workout, item, actual);
    if (!key.unknownContext.empty())
    {
        return {};
    }
    const auto found = std::ranges::find(series, key, &SportProgressSeries::key);
    if (found == series.end())
    {
        return {};
    }
    const SportExerciseResult* latest{};
    for (const auto& value : found->results)
    {
        if (value.workoutIdentifier == workout.identifier || value.date > workout.date ||
            (value.date == workout.date && value.started > workout.timer.begin))
        {
            continue;
        }
        if (!latest || value.date > latest->date || (value.date == latest->date && value.started > latest->started) ||
            (value.date == latest->date && value.started == latest->started &&
             value.workoutIdentifier > latest->workoutIdentifier))
        {
            latest = &value;
        }
    }
    if (!latest)
    {
        return {};
    }
    std::vector<SportExerciseResult> result;
    for (const auto& value : found->results)
    {
        if (value.workoutIdentifier == latest->workoutIdentifier)
        {
            result.push_back(value);
        }
    }

    return result;
}
} // namespace msa::core
