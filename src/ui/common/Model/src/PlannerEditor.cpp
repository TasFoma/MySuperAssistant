#include "msa/ui/PlannerEditor.h"

#include "msa/ui/PlannerDate.h"

#include <QDate>
#include <QTime>
#include <QTimeZone>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace msa::ui
{
namespace
{
constexpr int kMinutesPerHour = 60;
constexpr int kLocalMomentLength = 19;
constexpr int kDateLength = 10;
constexpr int kMinutesPerDay = 24 * kMinutesPerHour;

std::int64_t identifier(const QString& text)
{
    bool valid{false};
    const auto number = text.toLongLong(&valid);
    if (!valid || number <= 0 || QString::number(number) != text)
    {
        throw std::invalid_argument{"Неверный ID записи."};
    }
    return number;
}
std::chrono::year_month_day date(const QString& text)
{
    const auto parsed = QDate::fromString(text, Qt::ISODate);
    if (!parsed.isValid() || parsed.year() < 1 || parsed.year() > 9999 || parsed.toString(Qt::ISODate) != text)
    {
        throw std::invalid_argument{"Введите дату в формате ГГГГ-ММ-ДД."};
    }
    return std::chrono::year{parsed.year()} / static_cast<unsigned>(parsed.month()) /
           static_cast<unsigned>(parsed.day());
}
std::chrono::minutes time(const QString& text)
{
    const auto parsed = QTime::fromString(text, "HH:mm");
    if (!parsed.isValid() || parsed.toString("HH:mm") != text)
    {
        throw std::invalid_argument{"Введите время в формате ЧЧ:ММ."};
    }
    return std::chrono::minutes{parsed.hour() * kMinutesPerHour + parsed.minute()};
}
std::chrono::local_seconds moment(const QString& text)
{
    if (text.size() != kLocalMomentLength || text.at(kDateLength) != 'T')
    {
        throw std::invalid_argument{"Введите местный момент в формате ГГГГ-ММ-ДДTЧЧ:ММ:СС."};
    }
    const auto day = date(text.first(kDateLength));
    const auto parsed = QTime::fromString(text.sliced(kDateLength + 1), "HH:mm:ss");
    if (!parsed.isValid() || parsed.toString("HH:mm:ss") != text.sliced(kDateLength + 1))
    {
        throw std::invalid_argument{"Укажите корректное время напоминания."};
    }
    return std::chrono::local_days{std::chrono::sys_days{day}.time_since_epoch()} + std::chrono::hours{parsed.hour()} +
           std::chrono::minutes{parsed.minute()} + std::chrono::seconds{parsed.second()};
}
std::string requiredText(const QString& text)
{
    if (text.trimmed().isEmpty())
    {
        throw std::invalid_argument{"Заполните обязательные текстовые поля."};
    }
    return text.toStdString();
}
double positiveNumber(QString text)
{
    text.replace(',', '.');
    bool valid{false};
    const auto number = text.toDouble(&valid);
    if (!valid || !std::isfinite(number) || number <= 0)
    {
        throw std::invalid_argument{"Количество должно быть положительным конечным числом."};
    }
    return number;
}
int choice(const QString& text, const QStringList& values)
{
    const auto index = values.indexOf(text);
    if (index < 0)
    {
        throw std::invalid_argument{"Выберите допустимый вариант."};
    }
    return static_cast<int>(index);
}
} // namespace

PlannerEditor::PlannerEditor(ClientModels& models, QObject* parent) : QObject{parent}, m_models{models}
{
    connect(&models, &ClientModels::connectionChanged, this,
            [this]()
            {
                if (m_active && !m_requiresReopen &&
                    (m_serverRevision != m_models.serverDataRevision() || (m_pending && !m_models.online())))
                {
                    m_requiresReopen = true;
                    m_error = m_pending
                                  ? "Связь прервалась. Итог записи неизвестен. Обновите данные и откройте форму заново."
                                  : "Сессия изменилась. После обновления данных откройте форму заново.";
                    m_pending.reset();
                }
                if (m_active && !m_requiresReopen && !m_pending) { m_session = m_models.sessionRevision(); }
                emit statusChanged();
            });
    connect(&m_datePicker, &DatePickerModel::chosen, this, [this](const QString& isoDate) {
        if (!editable()) { return; }
        if (m_calendarForm && m_dateKey == "date") {
            const auto previous = parsePlannerDate(value("date"), referenceDate());
            const auto end = parsePlannerDate(value("endDate"), referenceDate());
            const auto next = QDate::fromString(isoDate, Qt::ISODate);
            if (previous.isValid() && end.isValid()) { setField("endDate", end.addDays(previous.daysTo(next)).toString(Qt::ISODate)); }
        }
        setField(m_dateKey, isoDate);
        emit formChanged();
    });
    connect(&models, &ClientModels::plannerActionFinished, this,
            [this](const core::ClientPlannerAction& action, bool success, const QString& message, const QString& effect)
            {
                if (!m_pending || *m_pending != action)
                {
                    return;
                }
                m_pending.reset();
                if (success)
                {
                    m_active = false;
                    emit formChanged();
                }
                else
                {
                    m_requiresReopen = effect == "unknown";
                    m_error =
                        m_requiresReopen ? "Итог записи неизвестен. Обновите данные и откройте форму заново." : message;
                }
                emit statusChanged();
            });
}
bool PlannerEditor::dirty() const
{
    return m_active && m_values != m_initialValues;
}
bool PlannerEditor::discardRequested() const
{
    return m_active && m_discardRequested;
}
void PlannerEditor::requestCancel(bool confirmChanges)
{
    if (!m_active || pending())
    {
        return;
    }
    if (confirmChanges && dirty())
    {
        m_discardRequested = true;
        emit statusChanged();
        return;
    }
    cancel();
}
void PlannerEditor::keepEditing()
{
    m_discardRequested = false;
    emit statusChanged();
}
void PlannerEditor::discardChanges()
{
    if (!discardRequested() || pending())
    {
        return;
    }
    cancel();
}
bool PlannerEditor::active() const
{
    return m_active;
}
QString PlannerEditor::heading() const
{
    return m_heading;
}
QString PlannerEditor::explanation() const
{
    return m_explanation;
}
bool PlannerEditor::pending() const
{
    return m_pending.has_value();
}
bool PlannerEditor::editable() const
{
    return !pending() && !m_requiresReopen && !m_discardRequested;
}
bool PlannerEditor::canSubmit() const
{
    return m_active && editable() && m_models.plannerCreationEnabled();
}
QString PlannerEditor::errorText() const
{
    return m_error;
}
QString PlannerEditor::value(const QString& key) const
{
    const auto found = m_values.find(key);
    return found == m_values.end() ? QString{} : found->second;
}
bool PlannerEditor::destructive() const
{
    return m_kind == FormKind::DeleteTask || m_kind == FormKind::DeleteEvent || m_kind == FormKind::DeleteHabit ||
           m_kind == FormKind::DeleteReminder;
}
QVariantList PlannerEditor::fields() const
{
    QVariantList result;
    for (const auto& field : m_fields)
    {
        result.push_back(QVariantMap{{"key", field.key},
                                     {"label", field.label},
                                     {"value", value(field.key)},
                                     {"dateField", field.key == "date" || field.key == "endDate" || field.key == "dueDate" || field.key == "until"},
                                     {"displayValue", (field.key == "date" || field.key == "endDate" || field.key == "dueDate" || field.key == "until")
                                         ? plannerDateDisplay(value(field.key), referenceDate()) : value(field.key)},
                                     {"options", field.labels},
                                     {"optionIndex", field.values.indexOf(value(field.key))},
                                     {"multiline", field.multiline}});
    }
    return result;
}
QVariantMap PlannerEditor::fieldVisibility() const
{
    QVariantMap result;
    for (const auto& field : m_fields)
    {
        const auto hidden =
            m_kind == FormKind::NewReminder && ((field.key == "dueAt" && value("kind") != "Timed") ||
                                                (field.key == "interval" && value("kind") != "Recurring") ||
                                                (field.key == "place" && value("kind") != "Place"));
        const auto calendarHidden = m_calendarForm && ((value("allDay") == "yes" && (field.key == "time" || field.key == "endTime"))
            || (value("repeat") == "None" && (field.key == "interval" || field.key == "until" || field.key == "weekdays"))
            || (field.key == "weekdays" && value("repeat") != "Weekly")
            || (value("scope") == "One" && (field.key == "repeat" || field.key == "interval" || field.key == "until" || field.key == "weekdays")));
        result.insert(field.key, !hidden && !calendarHidden);
    }
    return result;
}
void PlannerEditor::setError(const QString& message)
{
    m_error = message;
    emit statusChanged();
}
void PlannerEditor::addField(const QString& key, const QString& label, const QString& initial,
                             const QStringList& values, const QStringList& labels, bool multiline)
{
    m_fields.push_back({key, label, values, labels, multiline});
    m_values[key] = initial;
}
QVariantMap PlannerEditor::source(FormKind kind, const QString& identifier) const
{
    switch (kind)
    {
    case FormKind::EditTask:
    case FormKind::DeleteTask:
        return m_models.tasks()->rowByIdentifier(identifier);
    case FormKind::EditEvent:
    case FormKind::DeleteEvent:
    {
        const auto today = m_models.eventsToday()->rowByIdentifier(identifier);
        return today.isEmpty() ? m_models.calendarEvents()->rowByIdentifier(identifier) : today;
    }
    case FormKind::LogHabit:
    case FormKind::DeleteHabit:
        return m_models.habits()->rowByIdentifier(identifier);
    case FormKind::DeleteReminder:
        return m_models.reminders()->rowByIdentifier(identifier);
    default:
        return {};
    }
}
void PlannerEditor::open(FormKind kind, const QString& identifier)
{
    if (pending())
    {
        return;
    }
    const auto row = source(kind, identifier);
    if (!identifier.isEmpty() && row.isEmpty())
    {
        m_models.setError("Запись не найдена. Обновите данные.");
        return;
    }
    m_calendarForm = false;
    m_originalDate.clear();
    m_calendarSeries.reset();
    m_kind = kind;
    m_identifier = identifier;
    m_session = m_models.sessionRevision();
    m_serverRevision = m_models.serverDataRevision();
    m_fieldErrors.clear();
    m_datePicker.cancel();
    m_fields.clear();
    m_values.clear();
    m_error.clear();
    m_explanation.clear();
    m_requiresReopen = false;
    m_discardRequested = false;
    m_active = true;
    if (kind == FormKind::NewTask || kind == FormKind::EditTask)
    {
        m_heading = identifier.isEmpty() ? "Новая задача" : "Изменить задачу";
        addField("title", "Название", row.value("title").toString());
        addField("dueDate", "Срок (ДД.ММ.ГГГГ, необязательно)", row.value("dueDate").toString());
        addField("priority", "Приоритет", row.value("priority", "Normal").toString(), {"Low", "Normal", "High"},
                 {"Низкий", "Обычный", "Высокий"});
    }
    else if (kind == FormKind::NewEvent || kind == FormKind::EditEvent)
    {
        m_heading = identifier.isEmpty() ? "Новое событие" : "Изменить событие";
        m_explanation = "Дата и время относятся к зоне сервера: " + m_models.timeZone() +
                        ". Изменение относится ко всей исходной серии.";
        addField("title", "Название", row.value("title").toString());
        addField("date", "Дата (ДД.ММ.ГГГГ)", row.value("date").toString());
        addField("time", "Время (ЧЧ:ММ, можно оставить пустым)", row.value("time").toString());
        addField("description", "Описание", row.value("description").toString(), {}, {}, true);
        addField("repeat", "Повтор", row.value("repeat", "None").toString(), {"None", "Daily", "Weekly", "Monthly"},
                 {"Не повторять", "Ежедневно", "Еженедельно", "Ежемесячно"});
    }
    else if (kind == FormKind::NewHabit)
    {
        m_heading = "Новая привычка";
        addField("name", "Название");
        addField("target", "Цель", "1");
        addField("unit", "Единица измерения (необязательно)");
        addField("period", "Период", "Day", {"Day", "Week"}, {"День", "Неделя"});
    }
    else if (kind == FormKind::LogHabit)
    {
        m_heading = "Отметить привычку";
        m_explanation = row.value("name").toString() + ". Отметка сохраняется за сегодняшний день сервера.";
        addField("value", "Добавить (" + row.value("unit").toString() + ")", "1");
    }
    else if (kind == FormKind::NewReminder)
    {
        m_heading = "Новое напоминание";
        m_explanation = "Время — в зоне сервера: " + m_models.timeZone() +
                        ". Для повтора первый срок определит сервер. Место сохраняется без координат.";
        addField("title", "Текст");
        addField("kind", "Вид", "Timed", {"Timed", "Recurring", "Place"}, {"По времени", "Повторяющееся", "По месту"});
        addField("dueAt", "Местный момент (ГГГГ-ММ-ДДTЧЧ:ММ:СС)");
        addField("interval", "Интервал в минутах", "60");
        addField("place", "Место или адрес");
    }
    else
    {
        m_heading = "Подтвердите удаление";
        m_explanation = "Удалить «" + row.value("title", row.value("name")).toString() + "»?";
        if (kind == FormKind::DeleteEvent)
        {
            m_explanation += " Будет удалена вся серия событий.";
        }
        if (kind == FormKind::DeleteHabit)
        {
            m_explanation += " Будет удалён и журнал привычки.";
        }
    }
    m_initialValues = m_values;
    emit formChanged();
    emit statusChanged();
}
void PlannerEditor::newTask()
{
    open(FormKind::NewTask);
}
void PlannerEditor::editTask(const QString& identifier)
{
    open(FormKind::EditTask, identifier);
}
void PlannerEditor::deleteTask(const QString& identifier)
{
    open(FormKind::DeleteTask, identifier);
}
void PlannerEditor::newEvent()
{
    open(FormKind::NewEvent);
}
void PlannerEditor::editEvent(const QString& identifier)
{
    open(FormKind::EditEvent, identifier);
}
void PlannerEditor::deleteEvent(const QString& identifier)
{
    open(FormKind::DeleteEvent, identifier);
}
void PlannerEditor::newHabit()
{
    open(FormKind::NewHabit);
}
void PlannerEditor::recordHabit(const QString& identifier)
{
    open(FormKind::LogHabit, identifier);
}
void PlannerEditor::deleteHabit(const QString& identifier)
{
    open(FormKind::DeleteHabit, identifier);
}
void PlannerEditor::newReminder()
{
    open(FormKind::NewReminder);
}
void PlannerEditor::deleteReminder(const QString& identifier)
{
    open(FormKind::DeleteReminder, identifier);
}
void PlannerEditor::setField(const QString& key, const QString& text)
{
    if (!editable() || !m_values.contains(key))
    {
        return;
    }
    const auto field = std::ranges::find_if(m_fields, [&key](const Field& field) { return field.key == key; });
    if (field == m_fields.end() || !field->values.isEmpty())
    {
        return;
    }
    m_values[key] = text;
    m_fieldErrors.remove(key);
    setError({});
}
void PlannerEditor::setChoice(const QString& key, int index)
{
    if (!editable())
    {
        return;
    }
    const auto field = std::ranges::find_if(m_fields, [&key](const Field& field) { return field.key == key; });
    if (field == m_fields.end() || index < 0 || index >= field->values.size())
    {
        return;
    }
    if (m_calendarForm && key == "scope" && m_calendarSeries && !destructive()) {
        const auto selectedScope = field->values.at(index);
        auto schedule = core::eventSchedule(*m_calendarSeries);
        if (selectedScope == "One") {
            const auto occurrence = m_models.calendar()->occurrence(m_identifier, m_originalDate);
            if (occurrence) {
                schedule = core::eventSchedule(occurrence->event);
                if (!occurrence->exception) { schedule.date = date(m_originalDate); }
            }
        } else if (selectedScope == "Following") {
            for (const auto& segment : m_calendarSeries->segments) {
                if (segment.from > date(m_originalDate)) { break; }
                schedule = segment.schedule;
            }
            schedule.date = date(m_originalDate);
        }
        const auto previous = m_values;
        const auto initial = m_initialValues;
        calendarFields(schedule, false);
        for (const auto& [name, text] : previous) {
            if (name != "scope" && initial.contains(name) && text != initial.at(name)) { m_values[name] = text; }
        }
        m_values["scope"] = selectedScope;
        emit formChanged();
        setError({});
        return;
    }
    m_values[key] = field->values.at(index);
    m_fieldErrors.remove(key);
    setError({});
}
QDate PlannerEditor::referenceDate() const
{
    if (!m_models.online() && !m_models.plannerCreationEnabled()) { return QDate::currentDate(); }
    const auto server = QDate::fromString(m_models.serverTime().left(kDateLength), Qt::ISODate);

    return server.isValid() ? server : QDate::currentDate();
}
std::chrono::year_month_day PlannerEditor::formDate(const QString& text) const
{
    const auto parsed = parsePlannerDate(text, referenceDate());
    if (!parsed.isValid() || parsed.year() < 1 || parsed.year() > 9999) {
        throw std::invalid_argument{"Выберите дату календарём или введите ДД.ММ.ГГГГ (можно только цифры)."};
    }

    return std::chrono::year{parsed.year()} / static_cast<unsigned>(parsed.month()) / static_cast<unsigned>(parsed.day());
}
QVariantMap PlannerEditor::fieldErrors() const { return m_fieldErrors; }
DatePickerModel* PlannerEditor::datePicker() { return &m_datePicker; }
void PlannerEditor::openDatePicker(const QString& key)
{
    if (!editable() || !m_values.contains(key)) { return; }
    m_dateKey = key;
    m_datePicker.open(parsePlannerDate(value(key), referenceDate()), referenceDate());
}
void PlannerEditor::newTaskForDate(const QString& selectedDate)
{
    if (pending()) { return; }
    open(FormKind::NewTask);
    m_values["dueDate"] = selectedDate;
    m_initialValues = m_values;
    emit formChanged();
}
bool PlannerEditor::validateFields()
{
    m_fieldErrors.clear();
    if (destructive()) { return true; }
    const auto visibility = fieldVisibility();
    for (const auto& field : m_fields) {
        if (!visibility.value(field.key).toBool()) { continue; }
        const auto text = value(field.key).trimmed();
        if ((field.key == "title" || field.key == "name" || field.key == "timeZone" || field.key == "place") && text.isEmpty()) {
            m_fieldErrors[field.key] = "Заполните поле «" + field.label + "».";
        }
        if (field.key == "date" || field.key == "endDate" || field.key == "dueDate" || field.key == "until") {
            if (text.isEmpty() && (field.key == "dueDate" || field.key == "until")) { continue; }
            try { static_cast<void>(formDate(text)); }
            catch (...) { m_fieldErrors[field.key] = "Выберите дату или введите ДД.ММ.ГГГГ, например 25112026."; }
        }
        if (field.key == "time" || field.key == "endTime") {
            if (text.isEmpty() && !m_calendarForm) { continue; }
            try { static_cast<void>(time(text)); }
            catch (...) { m_fieldErrors[field.key] = "Введите часы и минуты, например 09:30."; }
        }
        if (field.key == "timeZone" && !text.isEmpty() && !QTimeZone{text.toUtf8()}.isValid()) {
            m_fieldErrors[field.key] = "Неизвестная зона. Например Asia/Novosibirsk.";
        }
        if (field.key == "dueAt") {
            try { static_cast<void>(moment(text)); }
            catch (...) { m_fieldErrors[field.key] = "Укажите дату и время напоминания в формате поля."; }
        }
        if (field.key == "target" || field.key == "value") {
            try { static_cast<void>(positiveNumber(text)); }
            catch (...) { m_fieldErrors[field.key] = "Введите положительное число."; }
        }
        if (field.key == "weekdays" && text.toUInt() == 0) { m_fieldErrors[field.key] = "Выберите хотя бы один день недели."; }
        if (field.key == "interval") {
            bool valid{false};
            const auto number = text.toInt(&valid);
            if (!valid || number < 1 || (m_calendarForm && number > 366)) { m_fieldErrors[field.key] = "Введите положительное целое число"; }
        }
    }
    if (m_calendarForm && !m_fieldErrors.contains("date") && !m_fieldErrors.contains("endDate")
        && !m_fieldErrors.contains("time") && !m_fieldErrors.contains("endTime")) {
        const auto begin = std::chrono::sys_days{formDate(value("date"))};
        const auto end = std::chrono::sys_days{formDate(value("endDate"))};
        if (end - begin > std::chrono::days{7}) { m_fieldErrors["endDate"] = "Встреча может длиться не больше семи дней."; }
        if (fieldVisibility().value("until").toBool() && !value("until").isEmpty() && !m_fieldErrors.contains("until") && formDate(value("until")) < formDate(value("date"))) {
            m_fieldErrors["until"] = "Окончание повторов должно быть не раньше начала.";
        }
        if (end < begin || (end == begin && value("allDay") != "yes" && time(value("endTime")) <= time(value("time")))) {
            m_fieldErrors["endDate"] = "Окончание должно быть позже начала; для ночного события выберите следующий день.";
        }
    }
    if (m_fieldErrors.isEmpty()) { return true; }
    setError("Проверьте выделенные поля.");
    for (const auto& field : m_fields) {
        if (m_fieldErrors.contains(field.key)) { emit validationFailed(field.key); break; }
    }

    return false;
}

core::ClientPlannerAction PlannerEditor::taskAction() const
{
    return core::ClientSaveTask{m_identifier.isEmpty() ? std::nullopt : std::optional{identifier(m_identifier)},
                                requiredText(value("title")),
                                value("dueDate").isEmpty() ? std::nullopt : std::optional{formDate(value("dueDate"))},
                                static_cast<core::TaskPriority>(choice(value("priority"), {"Low", "Normal", "High"}))};
}
QString PlannerEditor::warningText() const
{
    if (!m_calendarForm || destructive()) { return {}; }
    try {
        const auto action = calendarAction();
        if (m_models.calendar()->overlaps(action.schedule, m_identifier,
            action.scope == core::EventEditScope::One ? m_originalDate : QString{})) {
            return "Есть пересечение с другой встречей в загруженном диапазоне. Сохранение разрешено.";
        }
    } catch (...) { }

    return {};
}

void PlannerEditor::calendarFields(const core::EventSchedule& schedule, bool cancel)
{
    m_fields.clear();
    m_values.clear();
    m_fieldErrors.clear();
    m_calendarForm = true;
    m_heading = cancel ? "Отменить встречу" : m_identifier.isEmpty() ? "Новая встреча" : "Изменить встречу";
    m_explanation = "Дата и часы — в зоне встречи. Перенос одного вхождения сохраняет связь с серией. "
        "При выборе всей серии изменятся и прошлые даты; исключения сохранятся.";
    if (!m_identifier.isEmpty()) {
        addField("scope", "Область действия · исходное вхождение " + plannerDateDisplay(m_originalDate, referenceDate()), "One",
            {"One", "Following", "All"}, {"Только это вхождение", "Это и последующие", "Вся серия (включая прошлые даты)"});
    }
    if (!cancel) {
        addField("title", "Название", QString::fromStdString(schedule.title));
        const auto startDate = QDate{static_cast<int>(schedule.date.year()), static_cast<int>(static_cast<unsigned>(schedule.date.month())),
            static_cast<int>(static_cast<unsigned>(schedule.date.day()))};
        const auto startMinutes = schedule.time.value_or(std::chrono::minutes{}).count();
        const auto duration = schedule.timing.duration.count();
        const auto endMinutes = startMinutes + duration;
        addField("date", "Начало · дата", startDate.toString(Qt::ISODate));
        addField("allDay", "Весь день", schedule.time ? "no" : "yes", {"no", "yes"}, {"Нет, по времени", "Да"});
        addField("time", "Начало · ЧЧ:ММ", schedule.time ? QTime{static_cast<int>(startMinutes / kMinutesPerHour), static_cast<int>(startMinutes % kMinutesPerHour)}.toString("HH:mm") : QString{});
        addField("endDate", "Окончание · дата (включительно для «Весь день»)",
            startDate.addDays(!schedule.time && duration > 0 ? (duration - 1) / kMinutesPerDay : endMinutes / kMinutesPerDay).toString(Qt::ISODate));
        addField("endTime", "Окончание · ЧЧ:ММ", duration > 0 && schedule.time
            ? QTime{static_cast<int>(endMinutes % kMinutesPerDay / kMinutesPerHour), static_cast<int>(endMinutes % kMinutesPerHour)}.toString("HH:mm") : QString{});
        const auto defaultZone = m_models.timeZone().isEmpty()
            ? QString::fromUtf8(QTimeZone::systemTimeZoneId()) : m_models.timeZone();
        addField("timeZone", "Часовой пояс", schedule.timing.timeZone.empty() ? defaultZone : QString::fromStdString(schedule.timing.timeZone));
        addField("category", "Категория / цвет", QString::number(schedule.timing.category), {"0", "1", "2", "3"}, {"Личное · лаванда", "Работа · голубой", "Здоровье · зелёный", "Другое · песочный"});
        addField("description", "Описание", QString::fromStdString(schedule.description), {}, {}, true);
        const QStringList repeats{"None", "Daily", "Weekly", "Monthly"};
        addField("repeat", "Повторение", repeats.at(static_cast<int>(schedule.repeat)), repeats,
            {"Не повторять", "Ежедневно", "Еженедельно / выбранные дни", "Ежемесячно"});
        addField("interval", "Каждые N дней / недель / месяцев", QString::number(schedule.timing.interval));
        auto mask = schedule.timing.weekdays;
        if (mask == 0) { mask = 1U << (startDate.dayOfWeek() - 1); }
        addField("weekdays", "Дни недели", QString::number(mask));
        addField("until", "Повторять по дату включительно · пусто — без конца", schedule.timing.until
            ? QString::fromStdString(std::format("{:%F}", *schedule.timing.until)) : QString{});
    }
    m_initialValues = m_values;
    emit formChanged();
    emit statusChanged();
}

void PlannerEditor::newCalendarEvent(const QString& selectedDate, const QString& selectedTime)
{
    if (pending()) { return; }
    open(FormKind::NewEvent);
    core::EventSchedule schedule;
    try { schedule.date = date(selectedDate); } catch (...) { return; }
    if (!selectedTime.isEmpty()) {
        try { schedule.time = time(selectedTime); } catch (...) { return; }
    }
    calendarFields(schedule, false);
}

void PlannerEditor::editOccurrence(const QString& eventIdentifier, const QString& originalDate, bool cancel)
{
    if (pending()) { return; }
    const auto series = m_models.calendar()->series(eventIdentifier);
    const auto occurrence = m_models.calendar()->occurrence(eventIdentifier, originalDate);
    if (!series || !occurrence) { m_models.setError("Обновите календарь и откройте встречу заново."); return; }
    open(FormKind::NewEvent);
    m_kind = cancel ? FormKind::DeleteEvent : FormKind::EditEvent;
    m_identifier = eventIdentifier;
    m_originalDate = originalDate;
    m_calendarSeries = series;
    auto schedule = core::eventSchedule(occurrence->event);
    // В обычном повторе дата относится к выбранному вхождению, в исключении — к переносу.
    if (!occurrence->exception) { schedule.date = date(originalDate); }
    calendarFields(schedule, cancel);
}

void PlannerEditor::toggleWeekday(int weekday)
{
    if (!m_calendarForm || !editable() || weekday < 0 || weekday > 6) { return; }
    const auto mask = value("weekdays").toUInt() ^ (1U << weekday);
    m_values["weekdays"] = QString::number(mask);
    emit formChanged();
    emit statusChanged();
}

core::ClientCalendarEdit PlannerEditor::calendarAction() const
{
    core::ClientCalendarEdit result;
    if (!m_identifier.isEmpty()) { result.identifier = identifier(m_identifier); }
    result.cancel = destructive();
    result.scope = m_identifier.isEmpty() ? core::EventEditScope::All
        : static_cast<core::EventEditScope>(choice(value("scope"), {"One", "Following", "All"}));
    if (!m_originalDate.isEmpty()) { result.originalDate = date(m_originalDate); }
    if (result.cancel) { return result; }
    auto& schedule = result.schedule;
    schedule.title = requiredText(value("title"));
    schedule.date = formDate(value("date"));
    if (value("allDay") != "yes") { schedule.time = time(value("time")); }
    schedule.description = value("description").toStdString();
    schedule.repeat = static_cast<core::EventRepeat>(choice(value("repeat"), {"None", "Daily", "Weekly", "Monthly"}));
    auto& timing = schedule.timing;
    timing.timeZone = requiredText(value("timeZone"));
    if (!QTimeZone{QByteArray::fromStdString(timing.timeZone)}.isValid()) { throw std::invalid_argument{"Укажите существующую IANA-зону."}; }
    timing.category = choice(value("category"), {"0", "1", "2", "3"});
    const auto endDate = formDate(value("endDate"));
    const auto endTime = schedule.time ? time(value("endTime")) : std::chrono::minutes{std::chrono::hours{24}};
    timing.duration = std::chrono::duration_cast<std::chrono::minutes>(std::chrono::sys_days{endDate} - std::chrono::sys_days{schedule.date})
        + endTime - schedule.time.value_or(std::chrono::minutes{});
    if (timing.duration <= std::chrono::minutes{}) { throw std::invalid_argument{"Окончание должно быть позже начала. При переходе через полночь измените дату окончания."}; }
    bool valid{true};
    const auto recurring = schedule.repeat != core::EventRepeat::None && result.scope != core::EventEditScope::One;
    timing.interval = recurring ? value("interval").toInt(&valid) : 1;
    if (!valid) { throw std::invalid_argument{"Интервал повторения — целое число от 1 до 366."}; }
    timing.weekdays = value("weekdays").toUInt();
    if (schedule.repeat == core::EventRepeat::Weekly && timing.weekdays == 0) { throw std::invalid_argument{"Выберите хотя бы один день недели."}; }
    if (recurring && !value("until").isEmpty()) { timing.until = formDate(value("until")); }
    if (result.scope == core::EventEditScope::One) { schedule.repeat = core::EventRepeat::None; timing.until.reset(); }
    if (const auto error = core::validateEventSchedule(schedule)) { throw std::invalid_argument{*error}; }

    return result;
}

core::ClientPlannerAction PlannerEditor::eventAction() const
{
    return core::ClientSaveEvent{
        m_identifier.isEmpty() ? std::nullopt : std::optional{identifier(m_identifier)},
        requiredText(value("title")),
        formDate(value("date")),
        value("time").isEmpty() ? std::nullopt : std::optional{time(value("time"))},
        value("description").toStdString(),
        static_cast<core::EventRepeat>(choice(value("repeat"), {"None", "Daily", "Weekly", "Monthly"}))};
}
core::ClientPlannerAction PlannerEditor::reminderAction() const
{
    const auto title = requiredText(value("title"));
    if (value("kind") == "Timed")
    {
        return core::ClientCreateTimedReminder{title, moment(value("dueAt"))};
    }
    if (value("kind") == "Place")
    {
        return core::ClientCreatePlaceReminder{title, requiredText(value("place"))};
    }
    bool valid{false};
    const auto interval = value("interval").toLongLong(&valid);
    if (!valid || interval <= 0)
    {
        throw std::invalid_argument{"Интервал должен быть положительным целым числом минут."};
    }
    return core::ClientCreateRecurringReminder{title, std::chrono::minutes{interval}};
}
core::ClientPlannerAction PlannerEditor::buildAction() const
{
    if (m_calendarForm) { return calendarAction(); }
    if (m_kind == FormKind::NewTask || m_kind == FormKind::EditTask)
    {
        return taskAction();
    }
    if (m_kind == FormKind::NewEvent || m_kind == FormKind::EditEvent)
    {
        return eventAction();
    }
    if (m_kind == FormKind::NewReminder)
    {
        return reminderAction();
    }
    if (m_kind == FormKind::NewHabit)
    {
        return core::ClientCreateHabit{requiredText(value("name")), positiveNumber(value("target")),
                                       value("unit").toStdString(),
                                       static_cast<core::HabitPeriod>(choice(value("period"), {"Day", "Week"}))};
    }
    if (m_kind == FormKind::LogHabit)
    {
        return core::ClientLogHabit{identifier(m_identifier), positiveNumber(value("value"))};
    }
    const auto kind = m_kind == FormKind::DeleteTask    ? core::ClientItemKind::Task
                      : m_kind == FormKind::DeleteEvent ? core::ClientItemKind::Event
                      : m_kind == FormKind::DeleteHabit ? core::ClientItemKind::Habit
                                                        : core::ClientItemKind::Reminder;
    return core::ClientDeleteItem{kind, identifier(m_identifier)};
}
bool PlannerEditor::submit()
{
    if (!canSubmit())
    {
        return false;
    }
    if (!m_calendarForm && !m_identifier.isEmpty() && source(m_kind, m_identifier).isEmpty())
    {
        setError("Запись больше недоступна. Обновите данные и откройте форму заново.");
        return false;
    }
    try
    {
        if (!validateFields()) { return false; }
        m_pending = buildAction();
        emit statusChanged();
        const auto action = *m_pending;
        if (!m_models.submitPlannerAction(action))
        {
            m_pending.reset();
            emit statusChanged();
            return false;
        }
        return true;
    }
    catch (const std::exception& error)
    {
        setError(QString::fromUtf8(error.what()));
        return false;
    }
}
void PlannerEditor::cancel()
{
    if (pending())
    {
        return;
    }
    m_active = false;
    m_datePicker.cancel();
    m_discardRequested = false;
    emit formChanged();
    emit statusChanged();
}
} // namespace msa::ui
