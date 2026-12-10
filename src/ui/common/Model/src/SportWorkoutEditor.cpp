#include "msa/ui/SportWorkoutEditor.h"

#include <QDate>
#include <QStringList>
#include <algorithm>
#include <stdexcept>

namespace msa::ui
{
namespace
{
[[nodiscard]] QString dateText(std::chrono::year_month_day value)
{
    return QDate{static_cast<int>(value.year()), static_cast<int>(static_cast<unsigned>(value.month())),
                 static_cast<int>(static_cast<unsigned>(value.day()))}
        .toString("dd.MM.yyyy");
}
[[nodiscard]] QDate parseDate(const QString& value)
{
    const auto local = QDate::fromString(value, "dd.MM.yyyy");

    return local.isValid() ? local : QDate::fromString(value, Qt::ISODate);
}
[[nodiscard]] QString duration(core::SportDuration value)
{
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(value).count();
    return QString{"%1:%2:%3"}
        .arg(seconds / 3600)
        .arg((seconds / 60) % 60, 2, 10, QChar{'0'})
        .arg(seconds % 60, 2, 10, QChar{'0'});
}
[[nodiscard]] QString number(std::optional<int> value)
{
    return value ? QString::number(*value) : QString{};
}
[[nodiscard]] QStringList areas(const sportForm::Text& text, const std::string& prefix,
                                const core::SportWellbeing& fallback)
{
    QStringList result;
    for (const auto& area : fallback.areas)
    {
        result.append(QString::fromStdString(area));
    }
    return sportForm::text(text, prefix + "/areas", result.join(';')).split(';', Qt::SkipEmptyParts);
}
[[nodiscard]] core::SportWellbeing readWellbeing(const core::SportWellbeing& fallback, const sportForm::Text& text,
                                                 const std::string& prefix)
{
    auto result = fallback;
    const auto rating = [&text, prefix](const std::string& key, std::optional<int> previous, int minimum,
                                        int maximum) -> std::optional<int>
    {
        const auto value = sportForm::text(text, prefix + "/" + key, number(previous));
        return value.isEmpty() ? std::nullopt
                               : std::optional{sportForm::integer(value, minimum, maximum, "Оценка состояния")};
    };
    result.wellbeing = rating("wellbeing", result.wellbeing, 1, 5);
    result.fatigue = rating("fatigue", result.fatigue, 1, 5);
    result.pain = rating("pain", result.pain, 0, 10);
    result.areas.clear();
    for (const auto& area : areas(text, prefix, fallback))
    {
        result.areas.push_back(area.toStdString());
    }
    result.otherArea =
        sportForm::text(text, prefix + "/other", QString::fromStdString(fallback.otherArea)).toStdString();
    result.comment = sportForm::text(text, prefix + "/comment", QString::fromStdString(fallback.comment)).toStdString();
    const auto newPain =
        sportForm::text(text, prefix + "/newPain", fallback.newPain ? (*fallback.newPain ? "yes" : "no") : "");
    if (newPain != "yes" && newPain != "no" && !newPain.isEmpty())
    {
        throw std::runtime_error{"Выберите отметку новой боли."};
    }
    result.newPain = newPain.isEmpty() ? std::nullopt : std::optional{newPain == "yes"};
    if (const auto error = core::validateSportWellbeing(result))
    {
        throw std::runtime_error{error->reason};
    }
    return result;
}
[[nodiscard]] core::SportLoad enteredLoad(const core::SportActualSet& actual)
{
    auto result = actual.load;
    if (actual.state == core::SportSetState::Performed)
    {
        return result;
    }
    // В исходном снимке нагрузка плана нужна для режима/инвентаря, но не считается введённым фактом.
    if (auto* dumbbells = std::get_if<core::DumbbellLoad>(&result))
    {
        dumbbells->mass.reset();
    }
    else if (auto* barbell = std::get_if<core::BarbellLoad>(&result))
    {
        barbell->mass.reset();
    }
    else
    {
        result = core::BodyweightLoad{};
    }

    return result;
}
[[nodiscard]] core::SportActualSet readActual(const core::SportActualSet& actual, const sportForm::Text& text)
{
    core::SportPlannedSet base{actual.identifier, actual.repetitions.value_or(0), enteredLoad(actual), actual.side};
    const auto parsed = sportForm::readSet(base, text);
    auto result = actual;
    result.repetitions = parsed.repetitions;
    result.load = parsed.load;
    result.side = parsed.side;
    result.state = core::SportSetState::Performed;
    result.skipReason.clear();
    return result;
}
[[nodiscard]] QString state(core::SportSetState value)
{
    switch (value)
    {
    case core::SportSetState::Pending:
        return "Не отмечен";
    case core::SportSetState::Performed:
        return "Выполнен";
    case core::SportSetState::Skipped:
        return "Пропущен";
    }
    return {};
}
} // namespace
SportWorkoutEditor::SportWorkoutEditor(QObject* parent) : QObject{parent} {}
void SportWorkoutEditor::openDraft(core::SportCheckpoint checkpoint)
{
    returnToSets();
    m_error.clear();
    m_storageError = false;
    m_liveElapsed = {};
    m_checkpoint = std::move(checkpoint);
    m_original.reset();
    m_correctionIdentifier.clear();
    m_correcting = false;
    m_visible = true;
    m_saved = m_checkpoint.sequence > 0;
    m_discardRequested = false;
    m_status = m_saved ? "Черновик сохранён на устройстве" : "Черновик ещё не сохранён";
    emit changed();
    emit previousChanged();
    emit timeChanged();
    emit statusChanged();
}
void SportWorkoutEditor::openResult(core::SportWorkoutRevision revision)
{
    returnToSets();
    m_error.clear();
    m_storageError = false;
    m_liveElapsed = {};
    m_checkpoint = {revision.workout, {}, 0};
    m_original = std::move(revision);
    m_correctionIdentifier.clear();
    m_checkpoint.sequence = 0;
    m_correcting = false;
    m_visible = true;
    m_saved = true;
    m_discardRequested = false;
    m_status = "Сохранено на устройстве · синхронизация ещё не подключена";
    emit changed();
    emit previousChanged();
    emit timeChanged();
    emit statusChanged();
}
bool SportWorkoutEditor::visible() const
{
    return m_visible;
}
bool SportWorkoutEditor::active() const
{
    return !m_checkpoint.draft.identifier.empty() && !m_original;
}
bool SportWorkoutEditor::editing() const
{
    return active() || m_correcting;
}
bool SportWorkoutEditor::correcting() const
{
    return m_correcting;
}
bool SportWorkoutEditor::discardRequested() const
{
    return m_discardRequested;
}
bool SportWorkoutEditor::saved() const
{
    return m_saved;
}
bool SportWorkoutEditor::hasStorageError() const
{
    return m_storageError;
}
void SportWorkoutEditor::setPreviousResults(std::vector<core::SportWorkoutRecord> values)
{
    const auto projected = core::buildSportProgress(values);
    const auto* series = std::get_if<std::vector<core::SportProgressSeries>>(&projected);
    m_previousSeries = series ? *series : std::vector<core::SportProgressSeries>{};
    emit previousChanged();
}
QVariantMap SportWorkoutEditor::previousResults() const
{
    QVariantMap result;
    for (const auto& item : m_checkpoint.draft.items)
    {
        for (const auto& actual : item.actual)
        {
            QVariantMap description{{"text", "Нет прошлого выполнения с такими стороной, нагрузкой и условиями. "
                                             "Проверьте условия здесь и в прошлом занятии."},
                                    {"workoutId", ""}};
            try
            {
                auto context = item;
                context.plan.conditions = sportForm::readConditions(item.plan, m_checkpoint.editorText);
                if (context.plan.conditions.amplitude.empty())
                {
                    description["text"] = "Нет сравнения: укажите ориентир амплитуды здесь и в прошлом занятии.";
                }
                else if (!context.plan.conditions.comparable)
                {
                    description["text"] =
                        "Нет сравнения: укажите высоту опоры или расстояние до стены здесь и в прошлом занятии.";
                }
                auto input = m_checkpoint.editorText;
                // Повторения не определяют сопоставимость; незаполненный факт остаётся пустым в форме.
                input[actual.identifier + "/reps"] = "1";
                const core::SportPlannedSet base{actual.identifier, 1, enteredLoad(actual), actual.side};
                const auto parsed = sportForm::readSet(base, input);
                auto selected = actual;
                selected.side = parsed.side;
                selected.load = parsed.load;
                auto workout = m_checkpoint.draft;
                const auto dateInput =
                    parseDate(sportForm::text(m_checkpoint.editorText, "date", dateText(workout.date)));
                if (!dateInput.isValid())
                {
                    throw std::runtime_error{"Неполная дата"};
                }
                workout.date = std::chrono::year{dateInput.year()} / dateInput.month() / dateInput.day();
                const auto previous = core::previousSportResults(m_previousSeries, workout, context, selected);
                if (!previous.empty())
                {
                    QStringList values;
                    for (const auto& value : previous)
                    {
                        values.append(QString{"%1 повт. · %2"}
                                          .arg(*value.actual.repetitions)
                                          .arg(sportForm::load(value.actual.load)));
                    }
                    const auto date = previous.front().date;
                    const auto displayDate =
                        QDate{static_cast<int>(date.year()), static_cast<int>(static_cast<unsigned>(date.month())),
                              static_cast<int>(static_cast<unsigned>(date.day()))}
                            .toString("dd.MM.yyyy");
                    QStringList conditions{QString::fromStdString(context.plan.conditions.amplitude)};
                    if (context.plan.conditions.supportHeightMillimeters)
                    {
                        conditions.append(
                            QString{"Опора %1 мм"}.arg(*context.plan.conditions.supportHeightMillimeters));
                    }
                    if (context.plan.conditions.wallDistanceMillimeters)
                    {
                        conditions.append(
                            QString{"До стены %1 мм"}.arg(*context.plan.conditions.wallDistanceMillimeters));
                    }
                    if (!context.plan.conditions.note.empty())
                    {
                        conditions.append(QString::fromStdString(context.plan.conditions.note));
                    }
                    description["text"] = QString{"В прошлый раз · %1 · %2\n%3\n%4"}.arg(
                        displayDate, sportForm::side(selected.side), conditions.join(" · "), values.join("; "));
                    description["workoutId"] = QString::fromStdString(previous.front().workoutIdentifier);
                }
            }
            catch (const std::exception&)
            {
                // Промежуточная строка условий/нагрузки не подтверждает сопоставимость.
            }
            result.insert(QString::fromStdString(actual.identifier), description);
        }
    }

    return result;
}
QVariantMap SportWorkoutEditor::setFeedback() const
{
    QVariantMap result;
    for (const auto& item : m_checkpoint.draft.items)
    {
        for (const auto& actual : item.actual)
        {
            bool modified{};
            if (actual.state == core::SportSetState::Performed)
            {
                try
                {
                    const auto parsed = readActual(actual, m_checkpoint.editorText);
                    modified = parsed.repetitions != actual.repetitions || parsed.load != actual.load ||
                               parsed.side != actual.side;
                }
                catch (const std::exception&)
                {
                    modified = true;
                }
            }
            const auto identifier = QString::fromStdString(actual.identifier);
            result.insert(identifier, QVariantMap{{"modified", modified},
                                                  {"error", identifier == m_errorSet ? m_error : QString{}}});
        }
    }

    return result;
}
bool SportWorkoutEditor::preview() const
{
    return m_preview;
}
void SportWorkoutEditor::returnToSets()
{
    m_preview = false;
    emit previewChanged();
}
bool SportWorkoutEditor::preparePreview()
{
    const auto feedback = setFeedback();
    for (const auto& item : m_checkpoint.draft.items)
    {
        for (const auto& actual : item.actual)
        {
            const auto identifier = QString::fromStdString(actual.identifier);
            if (feedback.value(identifier).toMap().value("modified").toBool() ||
                actual.state == core::SportSetState::Pending)
            {
                m_errorSet = identifier;
                reportError(actual.state == core::SportSetState::Pending
                                ? "Запишите выполнение или явно пропустите этот подход."
                                : "Числа изменены. Нажмите «Применить изменения» у этого подхода.");
                emit feedbackChanged();
                emit focusRequested(QString::fromStdString(item.plan.identifier), identifier);
                return false;
            }
        }
    }
    if (core::summarizeSportDuration(m_checkpoint.draft.timer).unresolved)
    {
        reportError("Выберите способ учёта отсутствия перед итогами.");
        return false;
    }
    const auto parsed = candidate();
    if (const auto* error = std::get_if<core::SportRejection>(&parsed))
    {
        reportError(QString::fromStdString(error->reason));
        return false;
    }
    // В итогах показываем те же разобранные условия, дату и заметки, что пойдут на запись.
    m_checkpoint.draft = std::get<core::SportWorkoutDraft>(parsed);
    m_error.clear();
    m_errorSet.clear();
    emit statusChanged();
    emit feedbackChanged();
    emit changed();
    m_preview = true;
    emit previewChanged();
    return true;
}
QString SportWorkoutEditor::restrictionsSnapshot() const
{
    return QString::fromStdString(m_checkpoint.draft.restrictionsSnapshot);
}
QString SportWorkoutEditor::title() const
{
    return QString::fromStdString(m_checkpoint.draft.originalPlan.title);
}
QString SportWorkoutEditor::workoutIdentifier() const
{
    return QString::fromStdString(m_checkpoint.draft.identifier);
}
QString SportWorkoutEditor::status() const
{
    return m_error.isEmpty() ? m_status : m_error + " · " + m_status;
}
const core::SportCheckpoint& SportWorkoutEditor::checkpoint() const
{
    return m_checkpoint;
}
const std::optional<core::SportWorkoutRevision>& SportWorkoutEditor::original() const
{
    return m_original;
}
QVariantList SportWorkoutEditor::fields() const
{
    const auto& draft = m_checkpoint.draft;
    const auto rawDate = sportForm::text(m_checkpoint.editorText, "date", dateText(draft.date));
    const auto parsedDate = parseDate(rawDate);

    return {sportForm::field("date", "Дата занятия (ДД.ММ.ГГГГ)",
                             parsedDate.isValid() ? parsedDate.toString("dd.MM.yyyy") : rawDate),
            sportForm::field(
                "duration", "Итоговая длительность, с (необязательно, 1–604800)",
                sportForm::text(
                    m_checkpoint.editorText, "duration",
                    draft.timer.manualDuration
                        ? QString::number(
                              std::chrono::duration_cast<std::chrono::seconds>(*draft.timer.manualDuration).count())
                        : QString{})),
            sportForm::field("notes", "Заметки о занятии",
                             sportForm::text(m_checkpoint.editorText, "notes", QString::fromStdString(draft.notes)))};
}
QVariantList SportWorkoutEditor::items() const
{
    QVariantList result;
    for (const auto& item : m_checkpoint.draft.items)
    {
        QVariantList sets;
        for (const auto& actual : item.actual)
        {
            const auto plan =
                std::ranges::find(item.plan.sets, actual.plannedIdentifier, &core::SportPlannedSet::identifier);
            const auto planned = plan == item.plan.sets.end()
                                     ? QString{"Вне плана"}
                                     : QString{"План: %1 повт. · %2"}
                                           .arg(plan->repetitions)
                                           .arg(sportForm::load(plan->load));
            const auto fact = actual.state == core::SportSetState::Performed
                                  ? QString{"%1 повт. · %2"}
                                        .arg(*actual.repetitions)
                                        .arg(sportForm::load(actual.load))
                                  : state(actual.state);
            auto fields = sportForm::setFields(actual.identifier, enteredLoad(actual), m_checkpoint.editorText,
                                               number(actual.repetitions));
            if (item.plan.exercise.requirements.dumbbellQuantity)
            {
                const auto required = *item.plan.exercise.requirements.dumbbellQuantity;
                for (auto& entry : fields)
                {
                    auto descriptor = entry.toMap();
                    if (!descriptor.value("key").toString().endsWith("/quantity"))
                    {
                        continue;
                    }
                    descriptor["label"] = QString{"Количество гантелей по карточке: %1"}.arg(required);
                    descriptor["readOnly"] = descriptor.value("value").toString() == QString::number(required);
                    entry = descriptor;
                }
            }
            if (item.plan.exercise.sides.size() > 1)
            {
                fields.append(sportForm::sideField(actual.identifier, actual.side, item.plan.exercise.sides,
                                                   m_checkpoint.editorText));
            }
            bool extraLoadPresent{};
            for (const auto& value : fields)
            {
                const auto field = value.toMap();
                if (field.value("optionalLoad").toBool() && !field.value("value").toString().isEmpty())
                {
                    extraLoadPresent = true;
                }
            }
            auto selectedSide = actual.side;
            const auto rawSide = sportForm::text(m_checkpoint.editorText, actual.identifier + "/side");
            bool sideValid{};
            const auto sideValue = rawSide.toInt(&sideValid);
            if (sideValid && sideValue >= 0 && sideValue <= 4)
            {
                selectedSide = static_cast<core::SportSide>(sideValue);
            }
            sets.append(QVariantMap{
                {"identifier", QString::fromStdString(actual.identifier)},
                {"index", static_cast<int>(sets.size()) + 1},
                {"side", sportForm::side(selectedSide)},
                {"state", state(actual.state)},
                {"bodyweight", actual.load.index() == 0},
                {"extraLoadPresent", extraLoadPresent},
                {"plan", planned + (plan != item.plan.sets.end() && plan->side != selectedSide
                                        ? " · " + sportForm::side(plan->side)
                                        : QString{})},
                {"fact", fact + (actual.state == core::SportSetState::Performed && actual.side != selectedSide
                                     ? " · " + sportForm::side(actual.side)
                                     : QString{})},
                {"fields", fields}});
        }
        result.append(QVariantMap{
            {"identifier", QString::fromStdString(item.plan.identifier)},
            {"exerciseId", QString::fromStdString(item.plan.exercise.identifier)},
            {"title", QString::fromStdString(item.plan.exercise.title)},
            {"brief", QString::fromStdString(item.plan.exercise.technique.brief)},
            {"replacement", !item.replacesItem.empty()},
            {"replacementFields",
             QVariantList{
                 sportForm::field(item.plan.identifier + "/replacementSets", "План замены: количество подходов (1–100)",
                                  sportForm::text(m_checkpoint.editorText, item.plan.identifier + "/replacementSets")),
                 sportForm::field(
                     item.plan.identifier + "/replacementReps", "План замены: повторения (1–1000)",
                     sportForm::text(m_checkpoint.editorText, item.plan.identifier + "/replacementReps"))}},
            {"conditions", sportForm::conditionFields(item.plan, m_checkpoint.editorText)},
            {"sets", sets}});
    }
    return result;
}
QVariantList SportWorkoutEditor::wellbeing() const
{
    QVariantList result;
    for (const auto& prefix : {std::string{"before"}, std::string{"after"}})
    {
        const auto& value = prefix == "before" ? m_checkpoint.draft.before : m_checkpoint.draft.after;
        QVariantList fields{
            sportForm::field(prefix + "/wellbeing", "Самочувствие, 1–5 (необязательно)",
                             sportForm::text(m_checkpoint.editorText, prefix + "/wellbeing", number(value.wellbeing))),
            sportForm::field(prefix + "/fatigue", "Усталость, 1–5 (необязательно)",
                             sportForm::text(m_checkpoint.editorText, prefix + "/fatigue", number(value.fatigue))),
            sportForm::field(prefix + "/pain", "Боль, 0–10 (необязательно)",
                             sportForm::text(m_checkpoint.editorText, prefix + "/pain", number(value.pain))),
            sportForm::field(
                prefix + "/other", "Другая область: уточнение",
                sportForm::text(m_checkpoint.editorText, prefix + "/other", QString::fromStdString(value.otherArea))),
            sportForm::field(
                prefix + "/comment", "Комментарий о состоянии",
                sportForm::text(m_checkpoint.editorText, prefix + "/comment", QString::fromStdString(value.comment)))};
        const auto selected = areas(m_checkpoint.editorText, prefix, value);
        QVariantList choices;
        QStringList selectedLabels;
        const std::vector<std::pair<QString, QString>> bodyAreas{{"neck", "Шея"},
                                                                 {"shoulder", "Плечо"},
                                                                 {"back", "Спина"},
                                                                 {"elbow", "Локоть"},
                                                                 {"wrist", "Кисть"},
                                                                 {"hip", "Таз / бедро"},
                                                                 {"knee", "Колено"},
                                                                 {"ankle", "Голеностоп / стопа"},
                                                                 {"other", "Другая область"}};
        for (const auto& [key, label] : bodyAreas)
        {
            choices.append(QVariantMap{{"key", key}, {"title", label}, {"selected", selected.contains(key)}});
            if (selected.contains(key))
            {
                selectedLabels.append(label);
            }
        }
        const auto newPain = sportForm::text(m_checkpoint.editorText, prefix + "/newPain",
                                             value.newPain ? (*value.newPain ? "yes" : "no") : "");
        result.append(
            QVariantMap{{"prefix", QString::fromStdString(prefix)},
                        {"title", prefix == "before" ? "До занятия" : "После занятия"},
                        {"fields", fields},
                        {"areas", choices},
                        {"newPain", newPain},
                        {"areaSummary", selectedLabels.isEmpty() ? QString{"Не указаны"} : selectedLabels.join(", ")},
                        {"newPainSummary", newPain.isEmpty() ? "Не указано" : (newPain == "yes" ? "Да" : "Нет")}});
    }
    return result;
}
QVariantList SportWorkoutEditor::absences() const
{
    QVariantList result;
    for (const auto& interval : m_checkpoint.draft.timer.absences)
    {
        const auto key = interval.identifier + "/activeSeconds";
        const auto active =
            interval.active
                ? QString::number(std::chrono::duration_cast<std::chrono::seconds>(*interval.active).count())
                : QString{};
        result.append(QVariantMap{{"identifier", QString::fromStdString(interval.identifier)},
                                  {"resolved", interval.decision.has_value()},
                                  {"title", interval.duration ? "Время отсутствия: " + duration(*interval.duration)
                                                              : "Длительность отсутствия недостоверна: проверьте часы"},
                                  {"summary", interval.active ? "Учтено активностью: " + duration(*interval.active)
                                                              : "Выберите, как учесть интервал"},
                                  {"field", sportForm::field(key, "Активная часть этого интервала, с (можно 0)",
                                                             sportForm::text(m_checkpoint.editorText, key, active))}});
    }
    return result;
}
QVariantMap SportWorkoutEditor::timeSummary() const
{
    auto summary = core::summarizeSportDuration(m_checkpoint.draft.timer);
    if (summary.total)
    {
        *summary.total += m_liveElapsed;
    }
    if (!m_checkpoint.draft.timer.paused)
    {
        summary.active += m_liveElapsed;
    }
    return {
        {"total", summary.total ? duration(*summary.total) : "Не определено"},
        {"active", duration(summary.active)},
        {"corrected", summary.corrected ? duration(*summary.corrected) : "Не задана"},
        {"paused", m_checkpoint.draft.timer.paused},
        {"unresolved", static_cast<int>(std::ranges::count_if(m_checkpoint.draft.timer.absences, [](const auto& absence)
                                                              { return !absence.decision.has_value(); }))},
        {"warning", summary.warning}};
}
core::SportResult<core::SportWorkoutDraft> SportWorkoutEditor::candidate() const
{
    try
    {
        auto draft = m_checkpoint.draft;
        const auto date = parseDate(sportForm::text(m_checkpoint.editorText, "date", dateText(draft.date)));
        if (!date.isValid() || date.year() < 1 || date.year() > 9999)
        {
            throw std::runtime_error{"Проверьте дату: ДД.ММ.ГГГГ."};
        }
        draft.date = std::chrono::year{date.year()} / date.month() / date.day();
        draft.notes =
            sportForm::text(m_checkpoint.editorText, "notes", QString::fromStdString(draft.notes)).toStdString();
        const auto manual = sportForm::text(
            m_checkpoint.editorText, "duration",
            draft.timer.manualDuration
                ? QString::number(std::chrono::duration_cast<std::chrono::seconds>(*draft.timer.manualDuration).count())
                : QString{});
        draft.timer.manualDuration =
            manual.isEmpty() ? std::nullopt
                             : std::optional{std::chrono::duration_cast<core::SportDuration>(std::chrono::seconds{
                                   sportForm::integer(manual, 1, 604800, "Итоговая длительность")})};
        draft.before = readWellbeing(draft.before, m_checkpoint.editorText, "before");
        draft.after = readWellbeing(draft.after, m_checkpoint.editorText, "after");
        for (auto& item : draft.items)
        {
            item.plan.conditions = sportForm::readConditions(item.plan, m_checkpoint.editorText);
            for (auto& actual : item.actual)
            {
                if (actual.state == core::SportSetState::Performed)
                {
                    const auto parsed = readActual(actual, m_checkpoint.editorText);
                    if (parsed.repetitions != actual.repetitions || parsed.load != actual.load ||
                        parsed.side != actual.side)
                    {
                        return core::SportRejection{"input", "Примените изменённый подход перед сохранением."};
                    }
                }
            }
        }
        return draft;
    }
    catch (const std::exception& error)
    {
        return core::SportRejection{"input", error.what()};
    }
}
void SportWorkoutEditor::acknowledge(std::uint64_t sequence)
{
    m_checkpoint.sequence = sequence;
    m_saved = true;
    m_storageError = false;
    m_status = correcting() ? "Черновик исправления сохранён на устройстве. Результат ещё не изменён."
                            : "Черновик сохранён на устройстве";
    emit statusChanged();
}
void SportWorkoutEditor::reportError(const QString& message)
{
    m_error = message;
    emit statusChanged();
    emit feedbackChanged();
}
void SportWorkoutEditor::reportStorageError(const QString& message)
{
    m_status = message;
    m_storageError = true;
    emit statusChanged();
}
void SportWorkoutEditor::applyTimer(core::SportTimerState timer)
{
    const auto sameAbsences =
        std::ranges::equal(m_checkpoint.draft.timer.absences, timer.absences,
                           [](const auto& previous, const auto& current)
                           {
                               return previous.identifier == current.identifier && previous.begin == current.begin &&
                                      previous.end == current.end && previous.duration == current.duration &&
                                      previous.active == current.active && previous.decision == current.decision;
                           });
    m_liveElapsed = {};
    m_checkpoint.draft.timer = std::move(timer);
    m_saved = false;
    // Тик часов не пересоздаёт поля ввода ручного интервала и не отнимает фокус.
    if (!sameAbsences)
    {
        emit changed();
    }
    emit timeChanged();
}
void SportWorkoutEditor::showElapsed(core::SportDuration elapsed)
{
    m_liveElapsed = elapsed;
    emit timeChanged();
}
void SportWorkoutEditor::applyPrepared(core::SportWorkoutDraft draft)
{
    m_checkpoint.draft = std::move(draft);
    m_saved = false;
}
void SportWorkoutEditor::edited(bool structural)
{
    m_error.clear();
    m_errorSet.clear();
    emit feedbackChanged();
    m_saved = false;
    m_status = correcting() ? "Черновик исправления ещё не сохранён." : "Изменения ещё не сохранены";
    if (structural)
    {
        emit changed();
    }
    emit previousChanged();
    emit statusChanged();
    if (active())
    {
        emit checkpointRequested();
    }
    else if (correcting())
    {
        emit correctionCheckpointRequested();
    }
}
void SportWorkoutEditor::setField(const QString& key, const QString& value)
{
    if (!editing())
    {
        return;
    }
    m_checkpoint.editorText[key.toStdString()] = value.toStdString();
    edited(key.endsWith("/newPain") || key.endsWith("/side"));
}
bool SportWorkoutEditor::apply(core::SportResult<core::SportWorkoutDraft> result)
{
    if (const auto* error = std::get_if<core::SportRejection>(&result))
    {
        reportError(QString::fromStdString(error->reason));
        return false;
    }
    m_checkpoint.draft = std::get<core::SportWorkoutDraft>(std::move(result));
    edited(true);
    return true;
}
void SportWorkoutEditor::recordSet(const QString& identifier, const QString& setIdentifier)
{
    if (!editing())
    {
        return;
    }
    try
    {
        for (const auto& item : m_checkpoint.draft.items)
        {
            if (item.plan.identifier != identifier.toStdString())
            {
                continue;
            }
            const auto actual =
                std::ranges::find(item.actual, setIdentifier.toStdString(), &core::SportActualSet::identifier);
            if (actual == item.actual.end())
            {
                return;
            }
            m_errorSet = setIdentifier;
            if (!apply(core::SportWorkoutService{}.recordSet(m_checkpoint.draft, item.plan.identifier,
                                                             readActual(*actual, m_checkpoint.editorText))))
            {
                emit focusRequested(identifier, setIdentifier);
            }
            return;
        }
    }
    catch (const std::exception& error)
    {
        m_errorSet = setIdentifier;
        reportError(QString::fromUtf8(error.what()));
        emit focusRequested(identifier, setIdentifier);
    }
}
void SportWorkoutEditor::usePlan(const QString& identifier, const QString& setIdentifier)
{
    if (!editing())
    {
        return;
    }
    for (const auto& item : m_checkpoint.draft.items)
    {
        if (item.plan.identifier != identifier.toStdString())
        {
            continue;
        }
        const auto actual =
            std::ranges::find(item.actual, setIdentifier.toStdString(), &core::SportActualSet::identifier);
        if (actual == item.actual.end())
        {
            return;
        }
        const auto plan =
            std::ranges::find(item.plan.sets, actual->plannedIdentifier, &core::SportPlannedSet::identifier);
        if (plan == item.plan.sets.end())
        {
            return;
        }
        const auto fields =
            sportForm::setFields(actual->identifier, plan->load, {}, QString::number(plan->repetitions));
        for (const auto& value : fields)
        {
            const auto field = value.toMap();
            m_checkpoint.editorText[field.value("key").toString().toStdString()] =
                field.value("value").toString().toStdString();
        }
        m_checkpoint.editorText[actual->identifier + "/side"] = std::to_string(static_cast<int>(plan->side));
        edited(true);

        return;
    }
}
void SportWorkoutEditor::resetSet(const QString& identifier, const QString& setIdentifier)
{
    if (!editing())
    {
        return;
    }
    for (auto& item : m_checkpoint.draft.items)
    {
        if (item.plan.identifier != identifier.toStdString())
        {
            continue;
        }
        const auto actual =
            std::ranges::find(item.actual, setIdentifier.toStdString(), &core::SportActualSet::identifier);
        if (actual == item.actual.end())
        {
            return;
        }
        const auto fields = sportForm::setFields(actual->identifier, enteredLoad(*actual), m_checkpoint.editorText,
                                                 number(actual->repetitions));
        for (const auto& value : fields)
        {
            const auto field = value.toMap();
            m_checkpoint.editorText[field.value("key").toString().toStdString()] =
                field.value("value").toString().toStdString();
        }
        actual->state = core::SportSetState::Pending;
        actual->repetitions.reset();
        actual->skipReason.clear();
        edited(true);

        return;
    }
}
void SportWorkoutEditor::skipSet(const QString& identifier, const QString& setIdentifier)
{
    if (editing())
    {
        for (const auto& item : m_checkpoint.draft.items)
        {
            if (item.plan.identifier != identifier.toStdString()) continue;
            const auto actual = std::ranges::find(item.actual, setIdentifier.toStdString(), &core::SportActualSet::identifier);
            if (actual == item.actual.end() || actual->state != core::SportSetState::Performed) break;
            // Пропуск старого результата не должен уничтожать прежний факт в черновике правки.
            const auto fields = sportForm::setFields(actual->identifier, actual->load, m_checkpoint.editorText,
                                                     number(actual->repetitions));
            for (const auto& entry : fields)
            {
                const auto descriptor = entry.toMap();
                m_checkpoint.editorText[descriptor.value("key").toString().toStdString()] =
                    descriptor.value("value").toString().toStdString();
            }
            break;
        }
        apply(core::SportWorkoutService{}.skipSet(m_checkpoint.draft, identifier.toStdString(),
                                                  setIdentifier.toStdString()));
    }
}
void SportWorkoutEditor::skipExercise(const QString& identifier)
{
    if (editing())
    {
        apply(core::SportWorkoutService{}.skipExercise(m_checkpoint.draft, identifier.toStdString()));
    }
}
void SportWorkoutEditor::addSet(const QString& identifier, const std::string& setIdentifier)
{
    if (!editing())
    {
        return;
    }
    for (const auto& item : m_checkpoint.draft.items)
    {
        if (item.plan.identifier != identifier.toStdString())
        {
            continue;
        }
        core::SportActualSet actual;
        actual.identifier = setIdentifier;
        actual.load = item.plan.sets.front().load;
        actual.side = item.plan.exercise.sides.front();
        apply(core::SportWorkoutService{}.addSet(m_checkpoint.draft, item.plan.identifier, actual));
        return;
    }
}
void SportWorkoutEditor::replaceExercise(const QString& identifier, const core::SportProgramItem& replacement)
{
    if (editing())
    {
        if (apply(
                core::SportWorkoutService{}.replaceExercise(m_checkpoint.draft, identifier.toStdString(), replacement)))
        {
            emit itemSelected(QString::fromStdString(replacement.identifier));
        }
    }
}
void SportWorkoutEditor::removeItem(const QString& identifier)
{
    if (!correcting())
    {
        return;
    }
    std::erase_if(m_checkpoint.draft.items,
                  [identifier](const auto& item) { return item.plan.identifier == identifier.toStdString(); });
    edited(true);
}
void SportWorkoutEditor::removeSet(const QString& identifier, const QString& setIdentifier)
{
    if (!correcting())
    {
        return;
    }
    for (auto& item : m_checkpoint.draft.items)
    {
        if (item.plan.identifier == identifier.toStdString())
        {
            std::erase_if(item.actual, [setIdentifier](const auto& actual)
                          { return actual.identifier == setIdentifier.toStdString(); });
        }
    }
    edited(true);
}
void SportWorkoutEditor::toggleArea(const QString& prefix, const QString& area)
{
    if (!editing() || (prefix != "before" && prefix != "after"))
    {
        return;
    }
    const auto& fallback = prefix == "before" ? m_checkpoint.draft.before : m_checkpoint.draft.after;
    auto values = areas(m_checkpoint.editorText, prefix.toStdString(), fallback);
    if (values.contains(area))
    {
        values.removeAll(area);
    }
    else
    {
        values.append(area);
    }
    m_checkpoint.editorText[prefix.toStdString() + "/areas"] = values.join(';').toStdString();
    edited(true);
}
void SportWorkoutEditor::pauseOrResume()
{
    if (active())
    {
        emit pauseRequested();
    }
}
void SportWorkoutEditor::resolveAbsence(const QString& identifier, const QString& decision)
{
    if (active())
    {
        emit absenceRequested(identifier, decision);
    }
}
void SportWorkoutEditor::requestSet(const QString& identifier)
{
    if (editing())
    {
        emit setRequested(identifier);
    }
}
void SportWorkoutEditor::requestReplacement(const QString& identifier, const QString& exercise)
{
    if (editing())
    {
        emit replacementRequested(identifier, exercise);
    }
}
void SportWorkoutEditor::showTechnique(const QString& identifier)
{
    emit techniqueRequested(identifier);
}
void SportWorkoutEditor::retry()
{
    m_error.clear();
    if (active())
    {
        emit checkpointRequested();
    }
    else if (correcting())
    {
        emit correctionCheckpointRequested();
    }
}
void SportWorkoutEditor::finish()
{
    if (editing() && preparePreview())
    {
        emit finishRequested();
    }
}
void SportWorkoutEditor::resume()
{
    if (active())
    {
        m_visible = true;
        emit changed();
    }
}
void SportWorkoutEditor::goBack()
{
    if (m_preview && editing())
    {
        returnToSets();
        return;
    }
    close();
}
void SportWorkoutEditor::close()
{
    if (editing() && !m_saved)
    {
        reportError("Изменения не сохранены. Повторите локальное сохранение перед выходом.");
        return;
    }
    m_visible = false;
    emit changed();
}
void SportWorkoutEditor::beginCorrection()
{
    if (!m_original || m_correcting)
    {
        return;
    }
    m_correcting = true;
    m_checkpoint.sequence = 0;
    m_correctionIdentifier.clear();
    m_saved = false;
    m_discardRequested = false;
    m_status = "Исправление результата. Исходные временные отметки сохраняются.";
    emit changed();
    emit statusChanged();
    emit correctionStarted();
}
void SportWorkoutEditor::requestDiscard()
{
    if (!correcting())
    {
        return;
    }
    m_discardRequested = true;
    emit changed();
}
void SportWorkoutEditor::openCorrection(core::SportCorrectionCheckpoint value)
{
    openResult(value.original);
    m_checkpoint = std::move(value.edited);
    m_correctionIdentifier = std::move(value.identifier);
    m_correcting = true;
    m_saved = true;
    m_status = "Восстановлен черновик исправления. Сохранённый результат ещё не изменён.";
    emit changed();
    emit previousChanged();
    emit timeChanged();
    emit statusChanged();
}
core::SportCorrectionCheckpoint SportWorkoutEditor::correctionCheckpoint() const
{
    return {m_correctionIdentifier, m_original.value(), m_checkpoint};
}
void SportWorkoutEditor::identifyCorrection(std::string identifier)
{
    m_correctionIdentifier = std::move(identifier);
}
void SportWorkoutEditor::keepEditing()
{
    m_discardRequested = false;
    emit changed();
}
void SportWorkoutEditor::discardCorrection()
{
    if (m_original && correcting() && m_discardRequested)
    {
        emit correctionDiscardRequested();
    }
}
QVariantList SportWorkoutEditor::additionFields() const
{
    return {sportForm::field("_addition/replacementSets", "Количество подходов (1–100)",
                             sportForm::text(m_checkpoint.editorText, "_addition/replacementSets")),
            sportForm::field("_addition/replacementReps", "Плановые повторения (1–1000)",
                             sportForm::text(m_checkpoint.editorText, "_addition/replacementReps"))};
}
void SportWorkoutEditor::appendExercise(const core::SportProgramItem& item)
{
    if (editing())
    {
        if (apply(core::SportWorkoutService{}.addExercise(m_checkpoint.draft, item)))
        {
            emit itemSelected(QString::fromStdString(item.identifier));
        }
    }
}
void SportWorkoutEditor::requestAdditionalExercise(const QString& identifier)
{
    if (editing())
    {
        emit replacementRequested("", identifier);
    }
}
} // namespace msa::ui
