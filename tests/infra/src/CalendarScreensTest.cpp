#include "msa/ui/DesktopState.h"
#include "msa/ui/MobileState.h"

#include <gtest/gtest.h>

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickView>
#include <QThread>

#include <functional>

namespace {
using namespace std::chrono;
constexpr auto kTuesday = year{2030}/1/29;
constexpr auto kThursday = year{2030}/1/31;
constexpr int kSettleMs{240};

void settle()
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < kSettleMs) { QGuiApplication::processEvents(); QThread::msleep(1); }
}
QQuickItem* findItem(QQuickItem* root, const QString& name)
{
    if (root->objectName() == name) { return root; }
    for (auto* child : root->childItems()) {
        if (auto* found = findItem(child, name)) { return found; }
    }

    return nullptr;
}

class CalendarScreensTest : public ::testing::Test {
protected:
    void prepare(bool mobile)
    {
        models.setConnectionState(msa::core::ClientConnectionState::Ready);
        ASSERT_TRUE(models.applyResult(msa::core::ClientSnapshot{.serverTime = local_days{kThursday} + hours{11},
            .timeZone = "Etc/UTC", .mainChatIdentifier = 1,
            .tasks = {{.identifier = 20, .title = "Подготовить материалы", .dueDate = kThursday},
                {.identifier = 21, .title = "Завершённая задача", .dueDate = kThursday, .done = true}}},
            models.sessionRevision(), models.viewRevision()));
        QObject::connect(&models, &msa::ui::ClientModels::readRequested, &models,
            [this](const msa::core::ClientReadRequest& request, quint64 session, quint64 revision) {
                if (request.kind != msa::core::ClientReadKind::CalendarRange) { return; }
                msa::core::Event series{.identifier = 1, .title = "Дейлик команды", .date = kTuesday, .time = hours{10},
                    .repeat = msa::core::EventRepeat::Weekly, .timing = {.duration = minutes{30}, .timeZone = "Etc/UTC",
                        .category = 1, .weekdays = (1U << 1) | (1U << 3)}};
                auto sprint = series;
                sprint.title = "Спринт: планирование";
                sprint.description = "Синтетический пример замены одного дейлика. Исходная встреча в этот четверг отменена.";
                sprint.date = kThursday;
                sprint.time = hours{11};
                sprint.timing.duration = minutes{90};
                sprint.timing.category = 0;
                series.exceptions.push_back({kThursday, false, msa::core::eventSchedule(sprint)});
                msa::core::Event personal{.identifier = 2, .title = "Время для себя", .date = kThursday, .time = hours{14},
                    .timing = {.duration = hours{1}, .timeZone = "Etc/UTC", .category = 2}};
                msa::core::Event overlap{.identifier = 3, .title = "Уточнить вопросы", .date = kThursday, .time = hours{11} + minutes{30},
                    .timing = {.duration = minutes{30}, .timeZone = "Etc/UTC", .category = 3}};
                const auto range = msa::core::ClientCalendarRange{request.date, request.endDate, {series, personal, overlap},
                    {{series, kTuesday, local_days{kTuesday} + hours{10}, local_days{kTuesday} + hours{10} + minutes{30}, false},
                        {sprint, kThursday, local_days{kThursday} + hours{11}, local_days{kThursday} + hours{12} + minutes{30}, true},
                        {personal, kThursday, local_days{kThursday} + hours{14}, local_days{kThursday} + hours{15}, false},
                        {overlap, kThursday, local_days{kThursday} + hours{11} + minutes{30}, local_days{kThursday} + hours{12}, false}}};
                static_cast<void>(models.applyResult(range, session, revision));
            });
        QObject::connect(view.engine(), &QQmlEngine::warnings, &view, [this](const QList<QQmlError>& errors) {
            for (const auto& error : errors) { warnings.append(error.toString()); }
        });
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        if (mobile) {
            phone.navigate(msa::ui::MobileState::Page::Plans);
            phone.selectPlanSection(msa::ui::MobileState::PlanSection::Calendar);
            view.setInitialProperties({{"client", QVariant::fromValue(&models)}, {"mobile", QVariant::fromValue(&phone)}});
            view.setSource(QUrl{"qrc:/qt/qml/Msa/Ui/Mobile/MobileShell.qml"});
        } else {
            desktop.navigate(msa::ui::DesktopState::Page::Plans);
            desktop.selectPlanSection(msa::ui::DesktopState::PlanSection::Calendar);
            view.setInitialProperties({{"client", QVariant::fromValue(&models)}, {"desktop", QVariant::fromValue(&desktop)}});
            view.setSource(QUrl{"qrc:/qt/qml/Msa/Ui/Desktop/DesktopShell.qml"});
        }
        ASSERT_EQ(view.status(), QQuickView::Ready) << view.errors().value(0).toString().toStdString();
        view.resize(mobile ? 390 : 1280, mobile ? 844 : 900);
        view.show();
        settle();
        models.calendar()->activate();
        settle();
        ASSERT_TRUE(models.calendar()->loaded());
    }
    void capture(const QString& filename)
    {
        settle();
        const auto result = view.contentItem()->grabToImage();
        ASSERT_TRUE(result);
        bool ready{false};
        QObject::connect(result.get(), &QQuickItemGrabResult::ready, &view, [&ready]() { ready = true; });
        QElapsedTimer timer;
        timer.start();
        while (!ready && timer.elapsed() < 3000) { QGuiApplication::processEvents(); QThread::msleep(1); }
        ASSERT_TRUE(ready);
        ASSERT_TRUE(result->saveToFile(filename));
    }
    void TearDown() override { EXPECT_TRUE(warnings.isEmpty()) << warnings.join('\n').toStdString(); }
    msa::ui::ClientModels models{};
    msa::ui::DesktopState desktop{models};
    msa::ui::MobileState phone{models};
    QQuickView view{};
    QStringList warnings{};
};

TEST_F(CalendarScreensTest, DesktopFourModesAndOccurrenceEditorRenderAtSupportedWidths)
{
    prepare(false);
    ASSERT_TRUE(models.calendar()->selectDate("2030-01-31"));
    for (const auto width : {1000, 1280, 1600}) {
        view.resize(width, 900);
        for (const auto mode : {1, 0, 2, 3}) {
            models.calendar()->setMode(mode);
            capture(QString{"calendar-desktop-%1-mode-%2.png"}.arg(width).arg(mode));
            if (mode == 1) {
                auto* timeline = findItem(view.contentItem(), "calendarTimeline");
                ASSERT_NE(timeline, nullptr);
                auto* sprint = findItem(timeline, "calendarEntry_1_2030-01-31");
                ASSERT_NE(sprint, nullptr);
                const auto position = sprint->mapToItem(timeline, QPointF{});
                EXPECT_GE(position.y(), 0);
                EXPECT_LT(position.y() + sprint->height(), timeline->height());
            }
            if (mode == 2) {
                EXPECT_FALSE(models.calendar()->title().contains("LLLL"));
                auto* month = findItem(view.contentItem(), "calendarMonth");
                ASSERT_NE(month, nullptr);
                auto* selected = findItem(month, "calendarCell_2030-01-31");
                ASSERT_NE(selected, nullptr);
                EXPECT_LE(selected->mapToItem(month, QPointF{}).y() + selected->height(), month->height());
            }
        }
    }
    desktop.planner()->editOccurrence("1", "2030-01-31");
    EXPECT_TRUE(desktop.planner()->active());
    capture("calendar-desktop-editor.png");
    desktop.planner()->cancel();
    models.calendar()->setFilter(2);
    const auto days = models.calendar()->days();
    bool foundTask{false};
    for (const auto& day : days) {
        for (const auto& item : day.toMap()["entries"].toList()) {
            EXPECT_EQ(item.toMap()["kind"], "task");
            foundTask = true;
        }
    }
    EXPECT_TRUE(foundTask);
}

TEST_F(CalendarScreensTest, MobileModesNarrowWidthDetailsAndKeyboardSizedEditor)
{
    prepare(true);
    for (const auto width : {320, 360, 412}) {
        view.resize(width, 844);
        for (const auto mode : {0, 1, 2, 3}) {
            models.calendar()->setMode(mode);
            capture(QString{"calendar-mobile-%1-mode-%2.png"}.arg(width).arg(mode));
            auto* add = findItem(view.contentItem(), "mobileNewEvent");
            ASSERT_NE(add, nullptr);
            const auto position = add->mapToScene(QPointF{});
            EXPECT_GE(position.x(), 0);
            EXPECT_LE(position.x() + add->width(), view.width());
        }
    }
    models.calendar()->setMode(0);
    auto* panel = findItem(view.contentItem(), "mobilePlan_calendar");
    ASSERT_NE(panel, nullptr);
    QVariant selected;
    for (const auto& day : models.calendar()->days()) {
        for (const auto& item : day.toMap()["entries"].toList()) {
            if (item.toMap()["identifier"] == "1") { selected = item; }
        }
    }
    ASSERT_TRUE(selected.isValid());
    ASSERT_TRUE(QMetaObject::invokeMethod(panel, "showDetails", Q_ARG(QVariant, selected)));
    capture("calendar-mobile-details.png");
    ASSERT_TRUE(view.rootObject()->setProperty("safeTop", 32));
    ASSERT_TRUE(view.rootObject()->setProperty("safeBottom", 24));
    ASSERT_TRUE(view.rootObject()->setProperty("safeLeft", 12));
    ASSERT_TRUE(view.rootObject()->setProperty("safeRight", 12));
    auto longEntry = selected.toMap();
    longEntry["description"] = QString(4000, 'x');
    ASSERT_TRUE(QMetaObject::invokeMethod(panel, "showDetails", Q_ARG(QVariant, QVariant{longEntry})));
    capture("calendar-mobile-details-insets.png");
    auto* popup = panel->findChild<QObject*>("calendarDetails");
    ASSERT_NE(popup, nullptr);
    EXPECT_GE(popup->property("x").toReal(), 12);
    EXPECT_GE(popup->property("y").toReal(), 32);
    EXPECT_LE(popup->property("x").toReal() + popup->property("width").toReal(), view.width() - 12);
    EXPECT_LE(popup->property("y").toReal() + popup->property("height").toReal(), view.height() - 24);
    QKeyEvent backPress{QEvent::KeyPress, Qt::Key_Back, Qt::NoModifier};
    QKeyEvent back{QEvent::KeyRelease, Qt::Key_Back, Qt::NoModifier};
    QGuiApplication::sendEvent(&view, &backPress);
    QGuiApplication::sendEvent(&view, &back);
    settle();
    ASSERT_FALSE(popup->property("visible").toBool());
    EXPECT_EQ(phone.page(), msa::ui::MobileState::Page::Plans);
    view.rootObject()->setProperty("safeTop", 0);
    view.rootObject()->setProperty("safeBottom", 0);
    view.rootObject()->setProperty("safeLeft", 0);
    view.rootObject()->setProperty("safeRight", 0);
    phone.planner()->editOccurrence("1", "2030-01-31");
    ASSERT_TRUE(phone.planner()->active());
    capture("calendar-mobile-editor.png");
    view.resize(320, 440);
    capture("calendar-mobile-editor-keyboard.png");
    auto* form = findItem(view.contentItem(), "plannerFormScroll");
    ASSERT_NE(form, nullptr);
    auto* viewport = form->property("contentItem").value<QObject*>();
    ASSERT_NE(viewport, nullptr);
    ASSERT_TRUE(viewport->setProperty("contentY", viewport->property("contentHeight").toReal() - viewport->property("height").toReal()));
    capture("calendar-mobile-editor-bottom.png");
    auto* submit = findItem(view.contentItem(), "plannerSubmitButton");
    ASSERT_NE(submit, nullptr);
    const auto position = submit->mapToScene(QPointF{});
    EXPECT_GE(position.y(), 0);
    EXPECT_LE(position.y() + submit->height(), view.height());
    phone.planner()->cancel();
}
TEST_F(CalendarScreensTest, PhoneDatePickerCreationChoicesValidationAndCategoryMenuActuallyWork)
{
    prepare(true);
    auto* panel = findItem(view.contentItem(), "mobilePlan_calendar");
    ASSERT_NE(panel, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(panel, "openCreate", Q_ARG(QVariant, QVariant{"2030-02-01"}), Q_ARG(QVariant, QVariant{""})));
    settle();
    auto* task = findItem(view.contentItem(), "calendarCreateTask");
    ASSERT_NE(task, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(task, "clicked"));
    ASSERT_TRUE(phone.planner()->active());
    capture("planner-ux-create-task.png");
    EXPECT_FALSE(phone.planner()->submit());
    auto* title = findItem(view.contentItem(), "plannerField_title");
    ASSERT_NE(title, nullptr);
    EXPECT_TRUE(title->property("hasError").toBool());
    capture("planner-ux-field-error.png");
    phone.planner()->openDatePicker("dueDate");
    ASSERT_TRUE(phone.planner()->datePicker()->active());
    capture("planner-ux-date-picker.png");
    phone.planner()->datePicker()->choose("2030-02-02");
    phone.planner()->cancel();
    phone.planner()->newCalendarEvent("2030-02-02");
    auto* category = findItem(view.contentItem(), "plannerChoice_category");
    ASSERT_NE(category, nullptr);
    auto* menu = category->property("popup").value<QObject*>();
    ASSERT_NE(menu, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(menu, "open"));
    capture("planner-ux-category-options.png");
    EXPECT_TRUE(menu->property("visible").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(menu, "close"));
    category->forceActiveFocus();
    QKeyEvent down{QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier};
    QKeyEvent release{QEvent::KeyRelease, Qt::Key_Down, Qt::NoModifier};
    QGuiApplication::sendEvent(&view, &down);
    QGuiApplication::sendEvent(&view, &release);
    EXPECT_EQ(category->property("currentIndex").toInt(), 1);
    phone.planner()->cancel();
}

}
