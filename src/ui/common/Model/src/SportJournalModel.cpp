#include "msa/ui/SportJournalModel.h"

#include "msa/core/SportProgress.h"

#include <QDate>
#include <QDateTime>
#include <QJsonDocument>
#include <QLocale>
#include <QTimeZone>
#include <algorithm>
#include <limits>

namespace msa::ui
{
namespace
{
[[nodiscard]] QDate localDate(std::chrono::year_month_day value)
{
    return {static_cast<int>(value.year()), static_cast<int>(static_cast<unsigned>(value.month())),
            static_cast<int>(static_cast<unsigned>(value.day()))};
}
[[nodiscard]] QVariantMap historyRow(const core::SportWorkoutRecord& record)
{
    const auto& workout = record.current.workout;
    const auto date = localDate(workout.date);
    const auto start = QDateTime::fromMSecsSinceEpoch(workout.timer.begin.time_since_epoch().count(), QTimeZone::UTC)
                           .addSecs(workout.utcOffsetMinutes * 60).toString("HH:mm:ss");
    int performed{}, skipped{};
    for (const auto& item : workout.items)
    {
        for (const auto& actual : item.actual)
        {
            performed += actual.state == core::SportSetState::Performed ? 1 : 0;
            skipped += actual.state == core::SportSetState::Skipped ? 1 : 0;
        }
    }
    const auto summary = core::summarizeSportDuration(workout.timer);
    const auto duration = summary.corrected.value_or(summary.active);
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(duration).count();
    const auto durationText = QString{"%1:%2"}.arg(seconds / 60).arg(seconds % 60, 2, 10, QChar{'0'});
    const auto status = record.current.entirelySkipped ? QString{"Полностью пропущено"}
                                                     : QString{"Выполнено подходов: %1"}.arg(performed);

    return {{"identifier", QString::fromStdString(workout.identifier)},
            {"title", date.toString("dd.MM.yyyy") + " · " + QString::fromStdString(workout.originalPlan.title)},
            {"month", QString{"%1 %2"}.arg(QLocale{QLocale::Russian}.standaloneMonthName(date.month(), QLocale::LongFormat), QString::number(date.year()))},
            {"monthKey", date.toString("yyyy-MM")},
            {"duration", durationText},
            {"performed", performed},
            {"skipped", skipped},
            {"status", "Начало " + start + " · " + status + " · " + durationText + " · сохранено на устройстве"}};
}
[[nodiscard]] QString loadDescription(const core::SportProgressKey& key)
{
    if (key.loadKind == 1)
    {
        return QString{"Кг одной гантели × %1"}.arg(key.dumbbellQuantity);
    }
    if (key.loadKind == 2)
    {
        return "Штанга, кг с грифом";
    }
    if (key.bodyweightMode == 1)
    {
        return "Дополнительный вес, кг";
    }
    if (key.bodyweightMode == 2)
    {
        return "Противовес, кг";
    }

    return "Собственный вес";
}
[[nodiscard]] std::optional<double> loadValue(const core::SportLoad& load)
{
    constexpr double kHundredthsPerKilogram{100.0};
    std::optional<std::int32_t> mass;
    if (const auto* dumbbells = std::get_if<core::DumbbellLoad>(&load))
    {
        mass = dumbbells->mass;
    }
    else if (const auto* barbell = std::get_if<core::BarbellLoad>(&load))
    {
        mass = barbell->mass;
    }
    else
    {
        const auto& body = std::get<core::BodyweightLoad>(load);
        mass = body.extra ? body.extra : body.assistance;
    }
    if (!mass)
    {
        return std::nullopt;
    }

    return *mass / kHundredthsPerKilogram;
}
} // namespace
SportJournalModel::SportJournalModel(QObject* parent) : QObject{parent}
{
    connect(&m_resultEditor, &SportWorkoutEditor::changed, this,
            [this]
            {
                if (m_returnToWorkout && !m_resultEditor.visible())
                {
                    m_returnToWorkout = false;
                    m_workoutEditor.resume();
                }
            });
}
SportProgramEditor* SportJournalModel::programEditor()
{
    return &m_programEditor;
}
const std::vector<core::SportProgramRevision>& SportJournalModel::savedPrograms() const
{
    return m_programs;
}
const std::vector<core::SportProgramCheckpoint>& SportJournalModel::savedDrafts() const
{
    return m_drafts;
}
QString SportJournalModel::errorText() const
{
    return m_error;
}
void SportJournalModel::reportError(const QString& text)
{
    m_error = text;
    emit changed();
}
void SportJournalModel::applyPrograms(std::vector<core::SportProgramRevision> programs,
                                      std::vector<core::SportProgramCheckpoint> drafts)
{
    m_programs = std::move(programs);
    m_drafts = std::move(drafts);
    m_error.clear();
    emit changed();
}
QVariantList SportJournalModel::programs() const
{
    QVariantList result;
    for (const auto& program : m_programs)
    {
        QVariantList sessions;
        int index{};
        for (const auto& session : program.sessions)
        {
            QStringList items;
            for (const auto& item : session.items)
            {
                items.append(QString::fromStdString(item.exercise.title));
            }
            sessions.append(QVariantMap{{"index", index++},
                                        {"title", QString::fromStdString(session.title)},
                                        {"items", items},
                                        {"count", static_cast<int>(session.items.size())}});
        }
        result.append(QVariantMap{{"identifier", QString::fromStdString(program.identifier)},
                                  {"title", QString::fromStdString(program.title)},
                                  {"sessions", sessions}});
    }
    return result;
}
QVariantList SportJournalModel::drafts() const
{
    QVariantList result;
    for (const auto& draft : m_drafts)
    {
        const auto published = std::ranges::any_of(
            m_programs, [draft](const auto& program)
            { return program.identifier == draft.program.identifier && program.revision == draft.program.revision; });
        if (published)
        {
            continue;
        }
        const auto title = sportForm::text(draft.editorText, "title", QString::fromStdString(draft.program.title));
        result.append(QVariantMap{{"identifier", QString::fromStdString(draft.program.identifier)},
                                  {"title", title.isEmpty() ? "Без названия" : title}});
    }
    return result;
}
void SportJournalModel::createProgram()
{
    emit createProgramRequested();
}
void SportJournalModel::editProgram(const QString& identifier)
{
    emit editProgramRequested(identifier);
}
void SportJournalModel::copyProgram(const QString& identifier)
{
    emit copyProgramRequested(identifier);
}
void SportJournalModel::resumeProgram(const QString& identifier)
{
    emit resumeProgramRequested(identifier);
}
void SportJournalModel::startWorkout(const QString& identifier, int index)
{
    emit startWorkoutRequested(identifier, index);
}

SportWorkoutEditor* SportJournalModel::workoutEditor()
{
    return &m_workoutEditor;
}
const std::vector<core::SportWorkoutRecord>& SportJournalModel::savedHistory() const
{
    return m_history;
}
void SportJournalModel::applyHistory(std::vector<core::SportWorkoutRecord> values)
{
    m_error.clear();
    m_history = std::move(values);
    const auto available = progress();
    const auto selected =
        std::ranges::any_of(available, [this](const auto& entry)
                            { return entry.toMap().value("identifier").toString() == m_selectedProgressSeries; });
    if (!selected)
    {
        m_selectedProgressSeries =
            available.isEmpty() ? QString{} : available.front().toMap().value("identifier").toString();
    }
    m_workoutEditor.setPreviousResults(m_history);
    m_resultEditor.setPreviousResults(m_history);
    emit changed();
}
QString SportJournalModel::restrictions() const
{
    return m_restrictions;
}
void SportJournalModel::setRestrictions(const QString& text)
{
    m_restrictions = text;
}
void SportJournalModel::applyRestrictions(const QString& text)
{
    m_restrictions = text;
    emit restrictionsChanged();
}
void SportJournalModel::saveRestrictions()
{
    emit restrictionsRequested();
}
void SportJournalModel::openPreviousWorkout(const QString& identifier)
{
    m_returnToWorkout = m_workoutEditor.visible();
    emit openWorkoutRequested(identifier);
}
void SportJournalModel::openWorkout(const QString& identifier)
{
    m_returnToWorkout = false;
    emit openWorkoutRequested(identifier);
}
QVariantList SportJournalModel::history() const
{
    std::vector<const core::SportWorkoutRecord*> ordered;
    for (const auto& record : m_history)
    {
        const auto& workout = record.current.workout;
        if (!m_historyProgram.isEmpty() && workout.programIdentifier != m_historyProgram.toStdString())
        {
            continue;
        }
        if (!m_historyExercise.isEmpty() && !std::ranges::any_of(workout.items, [this](const auto& item)
            { return item.plan.exercise.identifier == m_historyExercise.toStdString(); }))
        {
            continue;
        }
        ordered.push_back(&record);
    }
    std::ranges::stable_sort(ordered, [](const auto* first, const auto* second)
        {
            if (first->current.workout.date != second->current.workout.date)
            {
                return first->current.workout.date > second->current.workout.date;
            }
            return first->current.workout.timer.begin > second->current.workout.timer.begin;
        });
    QVariantList result;
    QString previousMonth;
    for (const auto* record : ordered)
    {
        auto row = historyRow(*record);
        const auto month = row.value("monthKey").toString();
        row.insert("monthStart", previousMonth != month);
        previousMonth = month;
        result.append(row);
    }

    return result;
}
QVariantMap SportJournalModel::overview() const
{
    QVariantMap result{{"completedCount", 0}, {"periodLabel", "за последние 30 дней"},
                       {"latestProgram", QVariantMap{}}, {"latestWorkout", QVariantMap{}}};
    const core::SportWorkoutRecord* latest{};
    int completed{};
    const auto today = QDate::currentDate();
    for (const auto& record : m_history)
    {
        const auto date = localDate(record.current.workout.date);
        if (!record.current.entirelySkipped && date >= today.addDays(-29) && date <= today)
        {
            ++completed;
        }
        if (!latest || record.current.workout.timer.begin > latest->current.workout.timer.begin)
        {
            latest = &record;
        }
    }
    result.insert("completedCount", completed);
    if (latest)
    {
        result.insert("latestWorkout", historyRow(*latest));
    }
    const auto available = programs();
    if (!available.empty())
    {
        auto selected = available.front();
        if (latest)
        {
            const auto identifier = QString::fromStdString(latest->current.workout.programIdentifier);
            for (const auto& program : available)
            {
                if (program.toMap().value("identifier").toString() == identifier)
                {
                    selected = program;
                    break;
                }
            }
        }
        result.insert("latestProgram", selected);
    }

    return result;
}
QString SportJournalModel::historyExercise() const
{
    return m_historyExercise;
}
void SportJournalModel::setHistoryExercise(const QString& identifier)
{
    m_historyExercise = identifier;
    emit changed();
}
QString SportJournalModel::historyProgram() const
{
    return m_historyProgram;
}
void SportJournalModel::setHistoryProgram(const QString& identifier)
{
    m_historyProgram = identifier;
    emit changed();
}
QVariantList SportJournalModel::historyPrograms() const
{
    QVariantList result{QVariantMap{{"value", ""}, {"label", "Все программы"}}};
    std::map<std::string, QString> titles;
    for (const auto& record : m_history)
    {
        const auto& workout = record.current.workout;
        titles[workout.programIdentifier] = QString::fromStdString(workout.originalPlan.title);
    }
    for (const auto& program : m_programs)
    {
        if (titles.contains(program.identifier))
        {
            titles[program.identifier] = QString::fromStdString(program.title);
        }
    }
    for (const auto& [identifier, title] : titles)
    {
        result.append(QVariantMap{{"value", QString::fromStdString(identifier)}, {"label", title}});
    }

    return result;
}
void SportJournalModel::showExerciseResults(const QString& identifier)
{
    m_historyExercise = identifier;
    m_progressExercise = identifier;
    m_historyProgram.clear();
    emit changed();
}
void SportJournalModel::resetHistoryFilters()
{
    m_historyExercise.clear();
    m_historyProgram.clear();
    emit changed();
}
QVariantList SportJournalModel::progress() const
{
    QVariantList result;
    const auto projected = core::buildSportProgress(m_history);
    if (!std::holds_alternative<std::vector<core::SportProgressSeries>>(projected))
    {
        return result;
    }
    for (const auto& series : std::get<std::vector<core::SportProgressSeries>>(projected))
    {
        if (!m_progressExercise.isEmpty() && series.key.exerciseIdentifier != m_progressExercise.toStdString())
        {
            continue;
        }
        QString title = QString::fromStdString(series.key.exerciseIdentifier);
        for (const auto& record : m_history)
        {
            for (const auto& item : record.current.workout.items)
            {
                if (item.plan.exercise.identifier == series.key.exerciseIdentifier)
                {
                    title = QString::fromStdString(item.plan.exercise.title);
                }
            }
        }
        QString conditions = sportForm::side(series.key.side) + " · " + loadDescription(series.key) + " · " +
                             QString::fromStdString(series.key.conditions.amplitude);
        if (series.key.conditions.supportHeightMillimeters)
        {
            conditions += QString{" · опора %1 мм"}.arg(*series.key.conditions.supportHeightMillimeters);
        }
        if (series.key.conditions.wallDistanceMillimeters)
        {
            conditions += QString{" · расстояние %1 мм"}.arg(*series.key.conditions.wallDistanceMillimeters);
        }
        if (!series.key.conditions.note.empty())
        {
            conditions += " · " + QString::fromStdString(series.key.conditions.note);
        }
        if (!series.key.unknownContext.empty())
        {
            conditions += " · условия не подтверждены, отдельная серия";
        }
        const QVariantMap identity{{"exercise", QString::fromStdString(series.key.exerciseIdentifier)},
                                   {"side", static_cast<int>(series.key.side)},
                                   {"loadKind", series.key.loadKind},
                                   {"quantity", series.key.dumbbellQuantity},
                                   {"mode", series.key.bodyweightMode},
                                   {"amplitude", QString::fromStdString(series.key.conditions.amplitude)},
                                   {"note", QString::fromStdString(series.key.conditions.note)},
                                   {"comparable", series.key.conditions.comparable},
                                   {"height", series.key.conditions.supportHeightMillimeters ?
                                       QVariant{*series.key.conditions.supportHeightMillimeters} : QVariant{}},
                                   {"distance", series.key.conditions.wallDistanceMillimeters ?
                                       QVariant{*series.key.conditions.wallDistanceMillimeters} : QVariant{}},
                                   {"unknown", QString::fromStdString(series.key.unknownContext)}};
        const auto identifier = QString::fromUtf8(QJsonDocument::fromVariant(identity).toJson(QJsonDocument::Compact));
        int minimumRepetitions{std::numeric_limits<int>::max()}, maximumRepetitions{};
        double minimumLoad{std::numeric_limits<double>::max()}, maximumLoad{};
        bool hasLoad{};
        for (const auto& point : series.results)
        {
            minimumRepetitions = std::min(minimumRepetitions, *point.actual.repetitions);
            maximumRepetitions = std::max(maximumRepetitions, *point.actual.repetitions);
            if (const auto mass = loadValue(point.actual.load))
            {
                minimumLoad = std::min(minimumLoad, *mass);
                maximumLoad = std::max(maximumLoad, *mass);
                hasLoad = true;
            }
        }
        QVariantList points;
        int ordinal{};
        std::string previousWorkout;
        for (const auto& point : series.results)
        {
            const auto date = localDate(point.date).toString("dd.MM.yyyy");
            const auto mass = loadValue(point.actual.load);
            const auto repetitionPosition = maximumRepetitions == minimumRepetitions ? 0.5 :
                static_cast<double>(*point.actual.repetitions - minimumRepetitions) /
                    (maximumRepetitions - minimumRepetitions);
            const auto loadPosition = !mass || maximumLoad == minimumLoad ? 0.5 :
                (*mass - minimumLoad) / (maximumLoad - minimumLoad);
            int setNumber{};
            QString started;
            for (const auto& record : m_history)
            {
                if (record.current.workout.identifier != point.workoutIdentifier)
                {
                    continue;
                }
                const auto& workout = record.current.workout;
                const auto start =
                    QDateTime::fromMSecsSinceEpoch(workout.timer.begin.time_since_epoch().count(), QTimeZone::UTC)
                        .addSecs(workout.utcOffsetMinutes * 60);
                started = start.toString("HH:mm:ss");
                for (const auto& item : workout.items)
                {
                    const auto actual =
                        std::ranges::find(item.actual, point.actual.identifier, &core::SportActualSet::identifier);
                    if (actual != item.actual.end())
                    {
                        setNumber = static_cast<int>(std::distance(item.actual.begin(), actual)) + 1;
                    }
                }
            }
            points.append(QVariantMap{
                {"workoutId", QString::fromStdString(point.workoutIdentifier)},
                {"ordinal", ++ordinal},
                {"date", date},
                {"repetitions", *point.actual.repetitions},
                {"repetitionPosition", repetitionPosition},
                {"loadPosition", loadPosition},
                {"hasLoad", mass.has_value()},
                {"session", date + " · начало " + started},
                {"sessionStart", previousWorkout != point.workoutIdentifier},
                {"setNumber", setNumber},
                {"pair",
                 QString{"%1 повт. · %2"}.arg(*point.actual.repetitions).arg(sportForm::load(point.actual.load))},
                {"text", QString{"%1 · начало %2 · подход %3 · %4 повт. · %5"}
                             .arg(date, started)
                             .arg(setNumber)
                             .arg(*point.actual.repetitions)
                             .arg(sportForm::load(point.actual.load))}});
            previousWorkout = point.workoutIdentifier;
        }
        result.append(QVariantMap{{"identifier", identifier}, {"title", title}, {"conditions", conditions},
                                  {"label", title + " · " + conditions},
                                  {"points", points}, {"hasLoad", hasLoad},
                                  {"loadLabel", loadDescription(series.key)},
                                  {"minimumRepetitions", minimumRepetitions},
                                  {"maximumRepetitions", maximumRepetitions},
                                  {"minimumLoad", hasLoad ? minimumLoad : 0.0},
                                  {"maximumLoad", maximumLoad}});
    }
    return result;
}

QString SportJournalModel::selectedProgressSeries() const
{
    return m_selectedProgressSeries;
}
void SportJournalModel::setSelectedProgressSeries(const QString& identifier)
{
    if (m_selectedProgressSeries == identifier)
    {
        return;
    }
    m_selectedProgressSeries = identifier;
    emit changed();
}
QString SportJournalModel::progressExercise() const
{
    return m_progressExercise;
}
void SportJournalModel::setProgressExercise(const QString& identifier)
{
    m_progressExercise = identifier;
    emit changed();
}
QVariantList SportJournalModel::progressExercises() const
{
    QVariantList result{QVariantMap{{"value", ""}, {"label", "Все упражнения"}}};
    std::map<std::string, std::string> exercises;
    for (const auto& record : m_history)
    {
        for (const auto& item : record.current.workout.items)
        {
            exercises[item.plan.exercise.identifier] = item.plan.exercise.title;
        }
    }
    for (const auto& [identifier, title] : exercises)
    {
        result.append(
            QVariantMap{{"value", QString::fromStdString(identifier)}, {"label", QString::fromStdString(title)}});
    }
    return result;
}
SportWorkoutEditor* SportJournalModel::resultEditor()
{
    return &m_resultEditor;
}
void SportJournalModel::applyCorrections(std::vector<core::SportCorrectionCheckpoint> values)
{
    m_corrections = std::move(values);
    emit changed();
}
const std::vector<core::SportCorrectionCheckpoint>& SportJournalModel::savedCorrections() const
{
    return m_corrections;
}
QVariantList SportJournalModel::corrections() const
{
    QVariantList result;
    for (const auto& value : m_corrections)
    {
        result.append(QVariantMap{{"identifier", QString::fromStdString(value.original.workout.identifier)},
                                  {"title", QString::fromStdString(value.original.workout.originalPlan.title)}});
    }
    return result;
}
void SportJournalModel::applyBlueprints(std::vector<core::SportProgramBlueprint> values,
                                        std::vector<core::SportExerciseRevision> catalog)
{
    m_blueprints = std::move(values);
    m_catalog = std::move(catalog);
    emit changed();
}
const std::vector<core::SportProgramBlueprint>& SportJournalModel::savedBlueprints() const
{
    return m_blueprints;
}
void SportJournalModel::copyBlueprint(const QString& identifier)
{
    emit copyBlueprintRequested(identifier);
}
QVariantList SportJournalModel::blueprints() const
{
    const auto title = [this](const std::string& identifier)
    {
        const auto found = std::ranges::find(m_catalog, identifier, &core::SportExerciseRevision::identifier);
        return found == m_catalog.end() ? QString::fromStdString(identifier) : QString::fromStdString(found->title);
    };
    QVariantList result;
    for (const auto& blueprint : m_blueprints)
    {
        QVariantList sessions;
        for (const auto& session : blueprint.sessions)
        {
            QVariantList items;
            for (const auto& item : session.items)
            {
                QVariantList alternatives;
                for (const auto& alternative : item.alternatives)
                {
                    alternatives.append(
                        QVariantMap{{"identifier", QString::fromStdString(alternative.exerciseIdentifier)},
                                    {"title", title(alternative.exerciseIdentifier)},
                                    {"description", QString::fromStdString(alternative.description)}});
                }
                items.append(QVariantMap{{"identifier", QString::fromStdString(item.exerciseIdentifier)},
                                         {"title", title(item.exerciseIdentifier)},
                                         {"instructions", QString::fromStdString(item.instructions)},
                                         {"alternatives", alternatives}});
            }
            sessions.append(QVariantMap{{"title", QString::fromStdString(session.title)},
                                        {"description", QString::fromStdString(session.description)},
                                        {"items", items}});
        }
        QStringList equipment, conditions;
        for (const auto& value : blueprint.equipment)
        {
            equipment.append(QString::fromStdString(value));
        }
        for (const auto& value : blueprint.conditions)
        {
            conditions.append(QString::fromStdString(value));
        }
        result.append(QVariantMap{{"identifier", QString::fromStdString(blueprint.identifier)},
                                  {"title", QString::fromStdString(blueprint.title)},
                                  {"description", QString::fromStdString(blueprint.description)},
                                  {"authorship", QString::fromStdString(blueprint.authorship)},
                                  {"equipment", equipment.join(", ")},
                                  {"summary", blueprint.identifier == "sport-p1"
                                                  ? "Без выхода на пол. Стул, стена и устойчивая опора; нет тяги для "
                                                    "верха спины. Не является допуском при боли."
                                                  : "Гантели, наклоны и работа на полу; опора на кисти и колени. Нужна "
                                                    "возможность лечь и встать. Основной состав без скамьи."},
                                  {"conditions", conditions.join("\n")},
                                  {"sessions", sessions}});
    }
    return result;
}
} // namespace msa::ui
