#include "msa/desktop/DesktopRuntime.h"
#include "msa/mobile/MobileRuntime.h"

#include <gtest/gtest.h>

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QThread>
#include <type_traits>

namespace
{
constexpr int kSettleMs{200};
void settle()
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < kSettleMs) { QGuiApplication::processEvents(); QThread::msleep(1); }
}
QQuickItem* findItem(QQuickItem* root, const QString& name)
{
    if (root->objectName() == name) { return root; }
    for (auto* child : root->childItems())
    {
        if (auto* found = findItem(child, name)) { return found; }
    }

    return nullptr;
}
template <typename RuntimeType>
void verifyOfflineWindow(RuntimeType& runtime, bool mobile)
{
    QStringList warnings;
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlEngine::warnings, &engine, [&warnings](const QList<QQmlError>& errors)
    {
        for (const auto& error : errors) { warnings.append(error.toString()); }
    });
    engine.setInitialProperties({{"client", QVariant::fromValue(runtime.models())},
        {mobile ? "mobile" : "desktop", QVariant::fromValue(runtime.state())}});
    engine.loadFromModule(mobile ? "Msa.Ui.Mobile" : "Msa.Ui.Desktop", mobile ? "MobileWindow" : "DesktopWindow");
    ASSERT_EQ(engine.rootObjects().size(), 1);
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().front());
    ASSERT_NE(window, nullptr);
    if (mobile) { window->resize(360, 800); }
    runtime.start();
    using StateType = std::remove_pointer_t<decltype(runtime.state())>;
    runtime.state()->navigate(StateType::Page::Plans);
    auto* planner = runtime.state()->planner();
    planner->newTask();
    planner->setField("title", "Добавлено без сервера");
    ASSERT_TRUE(planner->canSubmit());
    ASSERT_TRUE(planner->submit());
    EXPECT_FALSE(planner->active());
    EXPECT_FALSE(runtime.models()->online());
    ASSERT_EQ(runtime.models()->tasks()->count(), 1);
    ASSERT_TRUE(runtime.models()->setTaskDone("1", true));
    EXPECT_TRUE(runtime.models()->tasks()->rowByIdentifier("1")["done"].toBool());
    ASSERT_EQ(runtime.models()->pendingPlannerEntries().size(), 1);
    EXPECT_EQ(runtime.models()->pendingPlannerEntries().front().toMap()["title"].toString(), "Добавлено без сервера");
    settle();
    auto* panel = findItem(window->contentItem(), "plannerQueuePanel");
    ASSERT_NE(panel, nullptr);
    EXPECT_TRUE(panel->isVisible());
    EXPECT_GT(panel->height(), 0);
    EXPECT_LT(panel->height(), window->height());
    const auto screenshot = mobile ? "planner-offline-mobile.png" : "planner-offline-desktop.png";
    EXPECT_TRUE(window->grabWindow().save(screenshot));
    EXPECT_TRUE(warnings.empty()) << warnings.join('\n').toStdString();
    runtime.stop();
    window->close();
}
TEST(OfflinePlannerUiTest, DesktopCreatesOfflineAndRestoresAfterRestart)
{
    QTemporaryDir directory;
    msa::desktop::DesktopRuntimeOptions options;
    options.clientSettingsPath = directory.filePath("client.json");
    options.musicSettingsPath = directory.filePath("music.json");
    options.sportDatabasePath = directory.filePath("sport.sqlite");
    {
        msa::desktop::DesktopRuntime runtime{options};
        verifyOfflineWindow(runtime, false);
    }
    msa::desktop::DesktopRuntime restored{options};
    restored.start();
    EXPECT_FALSE(restored.models()->online());
    EXPECT_EQ(restored.models()->pendingPlannerEntries().size(), 1);
    EXPECT_TRUE(restored.models()->tasks()->rowByIdentifier("1")["done"].toBool());
    restored.stop();
}
TEST(OfflinePlannerUiTest, MobileCreatesOfflineAndRestoresAfterRestart)
{
    QTemporaryDir directory;
    msa::mobile::MobileRuntimeOptions options;
    options.clientSettingsPath = directory.filePath("client.json");
    options.sportDatabasePath = directory.filePath("sport.sqlite");
    {
        msa::mobile::MobileRuntime runtime{options};
        verifyOfflineWindow(runtime, true);
    }
    msa::mobile::MobileRuntime restored{options};
    restored.start();
    EXPECT_FALSE(restored.models()->online());
    EXPECT_EQ(restored.models()->pendingPlannerEntries().size(), 1);
    EXPECT_TRUE(restored.models()->tasks()->rowByIdentifier("1")["done"].toBool());
    restored.stop();
}
}
