#include "msa/infra/detail/WindowsReminderScheduler.h"

#include "msa/infra/PlatformReminderScheduler.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QXmlStreamWriter>
#include <QTimeZone>
#include <windows.h>
#include <roapi.h>
#include <comdef.h>
#include <QTimeZone>
#include <taskschd.h>
#include <shobjidl.h>
#include <propkey.h>
#include <propvarutil.h>
#include <winrt/base.h>
#include <winrt/Windows.UI.Notifications.h>

#include <algorithm>
#include <set>

namespace msa::infra
{
namespace
{
constexpr wchar_t kApplicationId[] = L"MySuperAssistant.Planner";
constexpr wchar_t kFolder[] = L"\\MySuperAssistant";
QString taskXml(const std::string& path, const core::ScheduledReminder& reminder)
{
    QString result;
    QXmlStreamWriter xml{&result};
    xml.writeStartDocument();
    xml.writeStartElement("Task");
    xml.writeAttribute("version", "1.2");
    xml.writeDefaultNamespace("http://schemas.microsoft.com/windows/2004/02/mit/task");
    xml.writeStartElement("Triggers");
    xml.writeStartElement("TimeTrigger");
    xml.writeTextElement("StartBoundary", std::max(QDateTime::currentDateTimeUtc().addSecs(1), QDateTime::fromSecsSinceEpoch(reminder.dueAt.time_since_epoch().count(), QTimeZone::UTC)).toString(Qt::ISODate));
    xml.writeTextElement("Enabled", "true");
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeStartElement("Settings");
    xml.writeTextElement("MultipleInstancesPolicy", "IgnoreNew");
    xml.writeTextElement("DisallowStartIfOnBatteries", "false");
    xml.writeTextElement("StopIfGoingOnBatteries", "false");
    xml.writeTextElement("StartWhenAvailable", "false");
    xml.writeTextElement("WakeToRun", "true");
    xml.writeTextElement("ExecutionTimeLimit", "PT2M");
    xml.writeEndElement();
    xml.writeStartElement("Actions");
    xml.writeStartElement("Exec");
    xml.writeTextElement("Command", QDir::toNativeSeparators(QCoreApplication::applicationFilePath()));
    xml.writeTextElement("Arguments", "--planner-worker \"" + QDir::toNativeSeparators(QString::fromStdString(path)) + "\"");
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndDocument();

    return result;
}
void registerShortcut()
{
    winrt::check_hresult(SetCurrentProcessExplicitAppUserModelID(kApplicationId));
    winrt::com_ptr<IShellLinkW> shortcut;
    winrt::check_hresult(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(shortcut.put())));
    winrt::check_hresult(shortcut->SetPath(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString().c_str()));
    const auto properties = shortcut.as<IPropertyStore>();
    PROPVARIANT value{};
    winrt::check_hresult(InitPropVariantFromString(kApplicationId, &value));
    const auto stored = properties->SetValue(PKEY_AppUserModel_ID, value);
    PropVariantClear(&value);
    winrt::check_hresult(stored);
    winrt::check_hresult(properties->Commit());
    const auto path = QDir{QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation)}.filePath("MySuperAssistant.lnk");
    winrt::check_hresult(shortcut.as<IPersistFile>()->Save(path.toStdWString().c_str(), TRUE));
}
}
std::string WindowsReminderScheduler::replace(const std::string& databasePath, [[maybe_unused]] const std::string& timeZone,
    const std::vector<core::ScheduledReminder>& reminders)
{
    const auto initialized = RoInitialize(RO_INIT_SINGLETHREADED);
    std::string result;
    try
    {
        winrt::com_ptr<ITaskService> service;
        winrt::check_hresult(CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(service.put())));
        VARIANT empty{};
        winrt::check_hresult(service->Connect(empty, empty, empty, empty));
        winrt::com_ptr<ITaskFolder> folder;
        auto found = service->GetFolder(_bstr_t{kFolder}, folder.put());
        if (FAILED(found) && !reminders.empty())
        {
            winrt::com_ptr<ITaskFolder> root;
            winrt::check_hresult(service->GetFolder(_bstr_t{L"\\"}, root.put()));
            winrt::check_hresult(root->CreateFolder(_bstr_t{L"MySuperAssistant"}, empty, folder.put()));
        }
        if (folder)
        {
            if (!reminders.empty())
            {
                registerShortcut();
                const auto notifier = winrt::Windows::UI::Notifications::ToastNotificationManager::CreateToastNotifier(kApplicationId);
                if (notifier.Setting() != winrt::Windows::UI::Notifications::NotificationSetting::Enabled)
                { winrt::throw_hresult(E_ACCESSDENIED); }
            }
            const auto prefix = QString{"Planner-%1-"}.arg(QString::fromLatin1(QCryptographicHash::hash(
                QFileInfo{QString::fromStdString(databasePath)}.absoluteFilePath().toUtf8(), QCryptographicHash::Sha256).toHex().first(16)));
            std::set<QString> desired;
            for (const auto& reminder : reminders)
            {
                const auto name = prefix + QString::fromStdString(reminder.uuid);
                desired.insert(name);
                const auto definition = taskXml(databasePath, reminder).toStdWString();
                winrt::com_ptr<IRegisteredTask> task;
                winrt::check_hresult(folder->RegisterTask(_bstr_t{name.toStdWString().c_str()},
                    _bstr_t{definition.c_str()}, TASK_CREATE_OR_UPDATE, empty, empty,
                    TASK_LOGON_INTERACTIVE_TOKEN, empty, task.put()));
            }
            winrt::com_ptr<IRegisteredTaskCollection> tasks;
            winrt::check_hresult(folder->GetTasks(TASK_ENUM_HIDDEN, tasks.put()));
            LONG count{};
            winrt::check_hresult(tasks->get_Count(&count));
            for (LONG index = count; index >= 1; --index)
            {
                VARIANT item{};
                item.vt = VT_I4;
                item.lVal = index;
                winrt::com_ptr<IRegisteredTask> task;
                winrt::check_hresult(tasks->get_Item(item, task.put()));
                BSTR raw{};
                winrt::check_hresult(task->get_Name(&raw));
                const auto name = QString::fromWCharArray(raw);
                SysFreeString(raw);
                if (name.startsWith(prefix) && !desired.contains(name))
                { winrt::check_hresult(folder->DeleteTask(_bstr_t{name.toStdWString().c_str()}, 0)); }
            }
        }
    }
    catch (...) { result = "Windows не разрешила постановку напоминаний. Проверьте Планировщик заданий и разрешения уведомлений."; }
    if (SUCCEEDED(initialized)) { RoUninitialize(); }

    return result;
}
std::unique_ptr<core::ReminderScheduler> makePlatformReminderScheduler()
{
    return std::make_unique<WindowsReminderScheduler>();
}
}
