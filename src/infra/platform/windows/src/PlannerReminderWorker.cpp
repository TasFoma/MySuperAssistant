#include "msa/infra/PlatformReminderScheduler.h"

#include "msa/infra/PlannerClock.h"
#include "msa/infra/SqlitePlannerReplica.h"
#include "msa/infra/detail/PlannerReplicaSql.h"

#include <QCryptographicHash>
#include <QLockFile>
#include <QXmlStreamWriter>
#include <windows.h>
#include <shobjidl.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.UI.Notifications.h>

namespace msa::infra
{
namespace
{
constexpr int kDeliveryWindowSeconds{300};
QString toastXml(const QString& title)
{
    QString result;
    QXmlStreamWriter xml{&result};
    xml.writeStartElement("toast");
    xml.writeAttribute("scenario", "reminder");
    xml.writeStartElement("visual");
    xml.writeStartElement("binding");
    xml.writeAttribute("template", "ToastGeneric");
    xml.writeTextElement("text", "MySuperAssistant");
    xml.writeTextElement("text", title);
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndElement();

    return result;
}
}
int runPlannerReminderWorker(const std::string& databasePath)
{
    QLockFile lock{QString::fromStdString(databasePath) + ".delivery.lock"};
    if (!lock.tryLock()) { return 0; }
    try
    {
        SqliteDatabase database{QString::fromStdString(databasePath), localPlannerMigrations()};
        PlannerClock clock;
        auto zone = detail::plannerQuery(database, "SELECT time_zone FROM replica_state WHERE singleton = 1");
        if (!detail::plannerNext(zone)) { return 1; }
        clock.setZone(zone.value(0).toString());
        SqlitePlannerReplica replica{database, clock, false, clock.zone().toStdString()};
        static_cast<void>(detail::plannerQuery(database, "UPDATE reminders SET status = 2 WHERE kind = 'Timed' AND status = 0 AND due_at < ? AND identifier IN (SELECT record.local_id FROM replica_records record JOIN replica_notification notification ON notification.uuid = record.uuid WHERE record.kind = 'reminder' AND notification.enabled = 1)",
            {QVariant::fromValue<qlonglong>(clock.now().time_since_epoch().count() - kDeliveryWindowSeconds)}));
        replica.capture();
        static_cast<void>(replica.checkDue());
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        winrt::check_hresult(SetCurrentProcessExplicitAppUserModelID(L"MySuperAssistant.Planner"));
        const auto notifier = winrt::Windows::UI::Notifications::ToastNotificationManager::CreateToastNotifier(L"MySuperAssistant.Planner");
        auto pending = detail::plannerQuery(database, "SELECT delivery.uuid, delivery.due, delivery.title FROM replica_delivery delivery JOIN replica_notification notification ON notification.uuid = delivery.uuid JOIN replica_records record ON record.uuid = delivery.uuid JOIN reminders reminder ON record.kind = 'reminder' AND record.local_id = reminder.identifier WHERE delivery.shown = 0 AND notification.enabled = 1");
        while (detail::plannerNext(pending))
        {
            winrt::Windows::Data::Xml::Dom::XmlDocument document;
            document.LoadXml(toastXml(pending.value(2).toString()).toStdWString());
            winrt::Windows::UI::Notifications::ToastNotification toast{document};
            // Повтор после сбоя заменяет то же уведомление, а не создаёт ещё одну карточку.
            toast.Tag(QString::fromLatin1(QCryptographicHash::hash((QString::fromStdString(databasePath) + pending.value(0).toString() + ":" + pending.value(1).toString()).toUtf8(), QCryptographicHash::Sha256).toHex().first(16)).toStdWString());
            try
            {
                if (notifier.Setting() != winrt::Windows::UI::Notifications::NotificationSetting::Enabled) { continue; }
                notifier.Show(toast);
                static_cast<void>(detail::plannerQuery(database, "UPDATE replica_delivery SET shown = 1 WHERE uuid = ? AND due = ?", {pending.value(0), pending.value(1)}));
            }
            catch (...) { /* Постоянная квитанция остаётся для повторной доставки. */ }
        }
        const auto scheduler = makePlatformReminderScheduler();
        const auto error = scheduler->replace(databasePath, clock.zone().toStdString(), replica.scheduled(clock.zone().toStdString()));

        return error.empty() ? 0 : 1;
    }
    catch (...) { return 1; }
}
}
