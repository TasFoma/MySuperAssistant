#include "msa/infra/PlatformReminderScheduler.h"

#include <QCoreApplication>
#include <QJniObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace msa::infra
{
namespace
{
class AndroidReminderScheduler final : public core::ReminderScheduler
{
public:
    [[nodiscard]] std::string replace(const std::string& databasePath, const std::string& timeZone,
        const std::vector<core::ScheduledReminder>& reminders) override;
};
std::string AndroidReminderScheduler::replace(const std::string& databasePath, const std::string& timeZone,
    const std::vector<core::ScheduledReminder>& reminders)
{
    QJsonArray entries;
    for (const auto& reminder : reminders)
    {
        entries.append(QJsonObject{{"uuid", QString::fromStdString(reminder.uuid)},
            {"title", QString::fromStdString(reminder.title)}, {"due", static_cast<qint64>(reminder.dueAt.time_since_epoch().count())}});
    }
    const auto context = QNativeInterface::QAndroidApplication::context();
    const auto path = QJniObject::fromString(QString::fromStdString(databasePath));
    const auto zone = QJniObject::fromString(QString::fromStdString(timeZone));
    const auto encoded = QJniObject::fromString(QString::fromUtf8(QJsonDocument{entries}.toJson(QJsonDocument::Compact)));
    const auto result = QJniObject::callStaticObjectMethod("org/mysuperassistant/PlannerAlarmReceiver", "replace",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
        context.object(), path.object(), zone.object(), encoded.object());

    return result.isValid() ? result.toString().toStdString() : "Не удалось подключить системные напоминания Android.";
}
}
std::unique_ptr<core::ReminderScheduler> makePlatformReminderScheduler()
{
    return std::make_unique<AndroidReminderScheduler>();
}
int runPlannerReminderWorker([[maybe_unused]] const std::string& databasePath) { return 1; }
}
