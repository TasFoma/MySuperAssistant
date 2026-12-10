#include "msa/client/SportController.h"
#include "msa/infra/SportCatalog.h"
#include "msa/ui/ClientModels.h"
#include "msa/ui/DesktopState.h"
#include "msa/ui/MobileState.h"

#include <gtest/gtest.h>

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickView>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QThread>
#include <QUuid>
#include <algorithm>
#include <functional>

namespace
{
constexpr int kWaitMilliseconds = 3000;
void settle()
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 250)
    {
        QGuiApplication::processEvents();
        QThread::msleep(1);
    }
}
QQuickItem* findItem(QQuickItem* root, const QString& name)
{
    if (root->objectName() == name && root->isVisible())
    {
        return root;
    }
    for (auto* child : root->childItems())
    {
        if (auto* found = findItem(child, name))
        {
            return found;
        }
    }

    return nullptr;
}
bool saveFrame(QQuickView& view, const QString& path)
{
    const auto capture = view.contentItem()->grabToImage();
    if (!capture)
    {
        return false;
    }
    bool ready{};
    QObject::connect(capture.data(), &QQuickItemGrabResult::ready, &view, [&ready] { ready = true; });
    QElapsedTimer timer;
    timer.start();
    while (!ready && timer.elapsed() < kWaitMilliseconds)
    {
        QGuiApplication::processEvents();
        QThread::msleep(1);
    }

    return ready && capture->image().save(path);
}
void rejectPreferenceWrites(const QString& path)
{
    const auto name = QUuid::createUuid().toString();
    {
        auto database = QSqlDatabase::addDatabase("QSQLITE", name);
        database.setDatabaseName(path);
        ASSERT_TRUE(database.open());
        {
            QSqlQuery query{database};
            ASSERT_TRUE(query.exec(
                "CREATE TRIGGER reject_mark BEFORE INSERT ON preferences BEGIN SELECT RAISE(ABORT,'test'); END"));
        }
        database.close();
    }
    QSqlDatabase::removeDatabase(name);
}
} // namespace
TEST(SportLibraryTest, PublishesOnlyCompleteSourceCheckedCards)
{
    const auto catalog = msa::infra::loadBundledSportCatalog();
    ASSERT_EQ(catalog.size(), 22U);
    int prepared{};
    for (const auto& exercise : catalog)
    {
        EXPECT_FALSE(msa::core::validateSportExercise(exercise));
        if (exercise.published)
        {
            ++prepared;
            EXPECT_FALSE(exercise.technique.steps.empty());
            EXPECT_FALSE(exercise.sources.empty());
            EXPECT_FALSE(exercise.technique.brief.empty());
        }
    }
    EXPECT_EQ(prepared, 22);
}
TEST(SportLibraryTest, SearchFiltersAndIndependentMarksSurviveReopen)
{
    QTemporaryDir directory;
    const auto path = directory.filePath("sport.sqlite");
    {
        msa::ui::SportLibraryModel model;
        msa::client::SportController controller{model, path};
        controller.start();
        ASSERT_TRUE(model.storageReady()) << model.errorText().toStdString();
        EXPECT_EQ(model.exercises().size(), 22);
        model.setQuery("РУМЫНСКАЯ ГАНТЕЛ");
        ASSERT_EQ(model.exercises().size(), 1);
        EXPECT_EQ(model.exercises().front().toMap().value("identifier").toString(), "sport-07");
        model.resetFilters();
        model.setNoFloor(true);
        EXPECT_EQ(model.exercises().size(), 17);
        model.resetFilters();
        model.setEquipmentFilter("Без инвентаря");
        EXPECT_EQ(model.exercises().size(), 6);
        model.resetFilters();
        model.selectExercise("sport-05");
        model.requestFavorite();
        EXPECT_TRUE(model.selected().value("favorite").toBool());
        EXPECT_FALSE(model.selected().value("progression").toBool());
        model.requestProgression();
        EXPECT_TRUE(model.selected().value("favorite").toBool());
        EXPECT_TRUE(model.selected().value("progression").toBool());
        model.setFavoritesOnly(true);
        EXPECT_EQ(model.exercises().size(), 1);
        model.setQuery("нет такого упражнения");
        EXPECT_TRUE(model.exercises().empty());
        model.resetFilters();
        EXPECT_EQ(model.equipmentIndex(), 0);
    }
    msa::ui::SportLibraryModel restored;
    msa::client::SportController controller{restored, path};
    controller.start();
    restored.selectExercise("sport-05");
    EXPECT_TRUE(restored.selected().value("favorite").toBool());
    EXPECT_TRUE(restored.selected().value("progression").toBool());
}
TEST(SportLibraryTest, FailedWriteNeverChangesDisplayedMark)
{
    QTemporaryDir directory;
    const auto path = directory.filePath("sport.sqlite");
    msa::ui::SportLibraryModel model;
    msa::client::SportController controller{model, path};
    controller.start();
    model.selectExercise("sport-03");
    rejectPreferenceWrites(path);
    model.requestFavorite();
    EXPECT_FALSE(model.selected().value("favorite").toBool());
    EXPECT_FALSE(model.errorText().isEmpty());
    EXPECT_EQ(model.exercises().size(), 22);
}
TEST(SportLibraryTest, BrokenDatabaseKeepsCatalogReadableAndReportsLocalFailure)
{
    QTemporaryDir directory;
    const auto path = directory.filePath("sport.sqlite");
    QFile file{path};
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("not sqlite");
    file.close();
    msa::ui::SportLibraryModel model;
    msa::client::SportController controller{model, path};
    controller.start();
    EXPECT_FALSE(model.storageReady());
    EXPECT_FALSE(model.errorText().isEmpty());
    EXPECT_EQ(model.exercises().size(), 22);
}
TEST(SportLibraryTest, DesktopLibraryAndDetailsRenderWithActualBundledContent)
{
    QTemporaryDir directory;
    msa::ui::ClientModels client;
    msa::ui::DesktopState desktop{client};
    msa::client::SportController controller{*desktop.sport(), directory.filePath("sport.sqlite")};
    controller.start();
    desktop.sport()->openExercises();
    desktop.navigate(msa::ui::DesktopState::Page::Workouts);
    QQuickView view;
    QStringList warnings;
    QObject::connect(view.engine(), &QQmlEngine::warnings, &view,
                     [&warnings](const QList<QQmlError>& errors)
                     {
                         for (const auto& error : errors)
                         {
                             warnings.append(error.toString());
                         }
                     });
    view.setInitialProperties({{"client", QVariant::fromValue(&client)}, {"desktop", QVariant::fromValue(&desktop)}});
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setSource(QUrl{"qrc:/qt/qml/Msa/Ui/Desktop/DesktopShell.qml"});
    ASSERT_EQ(view.status(), QQuickView::Ready) << view.errors().value(0).toString().toStdString();
    view.resize(1280, 800);
    view.show();
    settle();
    ASSERT_NE(findItem(view.contentItem(), "sportExercise_sport-05"), nullptr);
    ASSERT_TRUE(saveFrame(view, "sport-desktop-library-1280x800.png"));
    desktop.sport()->selectExercise("sport-05");
    settle();
    auto* favorite = findItem(view.contentItem(), "sportFavorite");
    ASSERT_NE(favorite, nullptr);
    EXPECT_TRUE(QMetaObject::invokeMethod(favorite, "clicked"));
    EXPECT_TRUE(desktop.sport()->selected().value("favorite").toBool());
    ASSERT_TRUE(saveFrame(view, "sport-desktop-card-1280x800.png"));
    for (const auto width : {1000, 1600})
    {
        view.resize(width, width == 1000 ? 720 : 900);
        settle();
        EXPECT_TRUE(saveFrame(view, QString{"sport-desktop-card-%1.png"}.arg(width)));
    }
    EXPECT_TRUE(warnings.empty()) << warnings.join('\n').toStdString();
}
TEST(SportLibraryTest, MobileLibraryRendersAndBackKeepsFiltersAndMarks)
{
    QTemporaryDir directory;
    msa::ui::ClientModels client;
    msa::ui::MobileState mobile{client};
    msa::client::SportController controller{*mobile.sport(), directory.filePath("sport.sqlite")};
    controller.start();
    mobile.navigate(msa::ui::MobileState::Page::Sport);
    mobile.sport()->openExercises();
    QQuickView view;
    QStringList warnings;
    QObject::connect(view.engine(), &QQmlEngine::warnings, &view,
                     [&warnings](const QList<QQmlError>& errors)
                     {
                         for (const auto& error : errors)
                         {
                             warnings.append(error.toString());
                         }
                     });
    view.setInitialProperties({{"client", QVariant::fromValue(&client)}, {"mobile", QVariant::fromValue(&mobile)}});
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setSource(QUrl{"qrc:/qt/qml/Msa/Ui/Mobile/MobileShell.qml"});
    ASSERT_EQ(view.status(), QQuickView::Ready) << view.errors().value(0).toString().toStdString();
    view.show();
    for (const auto width : {320, 360, 412})
    {
        view.resize(width, 844);
        settle();
        mobile.sport()->clearSelection();
        settle();
        ASSERT_NE(findItem(view.contentItem(), "sportSearch"), nullptr);
        ASSERT_TRUE(saveFrame(view, QString{"sport-mobile-library-%1.png"}.arg(width)));
        mobile.sport()->selectExercise("sport-07");
        settle();
        ASSERT_NE(findItem(view.contentItem(), "sportBackToList"), nullptr);
        ASSERT_TRUE(saveFrame(view, QString{"sport-mobile-card-%1.png"}.arg(width)));
        EXPECT_TRUE(mobile.goBack());
        EXPECT_FALSE(mobile.sport()->hasSelection());
        EXPECT_EQ(mobile.sport()->section(), "programs");
        if (width == 360)
        {
            constexpr int kKeyboardViewportHeight = 520;
            view.resize(width, kKeyboardViewportHeight);
            settle();
            auto* search = findItem(view.contentItem(), "sportSearch");
            ASSERT_NE(search, nullptr);
            const auto position = search->mapToItem(view.contentItem(), QPointF{});
            EXPECT_LE(position.y() + search->height(), kKeyboardViewportHeight);
            EXPECT_TRUE(saveFrame(view, "sport-mobile-keyboard-360.png"));
        }
    }
    EXPECT_TRUE(mobile.goBack());
    EXPECT_EQ(mobile.sport()->section(), "overview");
    EXPECT_EQ(mobile.page(), msa::ui::MobileState::Page::Sport);
    EXPECT_TRUE(warnings.empty()) << warnings.join('\n').toStdString();
}

TEST(SportLibraryTest, OwnProgramRestoresIncompleteInputAndPublishesIndependentCopy)
{
    QTemporaryDir directory;
    const auto path = directory.filePath("sport.sqlite");
    QString programIdentifier;
    {
        msa::ui::SportLibraryModel library;
        msa::client::SportController controller{library, path};
        controller.start();
        auto* journal = library.journal();
        journal->createProgram();
        auto* editor = journal->programEditor();
        ASSERT_TRUE(editor->active());
        const auto& program = editor->checkpoint().program;
        programIdentifier = QString::fromStdString(program.identifier);
        editor->setField("title", "Домашняя программа");
        editor->setField(QString::fromStdString(program.sessions.front().identifier + "/title"), "Моё занятие");
        editor->requestExercise("sport-03");
        const auto setIdentifier = editor->checkpoint().program.sessions.front().items.front().sets.front().identifier;
        editor->setField(QString::fromStdString(setIdentifier + "/reps"), "1,");
        EXPECT_TRUE(editor->saved());
        EXPECT_TRUE(std::holds_alternative<msa::core::SportRejection>(editor->candidate()));
    }
    msa::ui::SportLibraryModel library;
    msa::client::SportController controller{library, path};
    controller.start();
    auto* journal = library.journal();
    ASSERT_EQ(journal->drafts().size(), 1);
    journal->resumeProgram(programIdentifier);
    auto* editor = journal->programEditor();
    const auto program = editor->checkpoint().program;
    const auto setIdentifier = program.sessions.front().items.front().sets.front().identifier;
    EXPECT_EQ(msa::ui::sportForm::text(editor->checkpoint().editorText, setIdentifier + "/reps"), "1,");
    editor->setField(QString::fromStdString(setIdentifier + "/reps"), "8");
    editor->save();
    EXPECT_FALSE(editor->active());
    ASSERT_EQ(journal->programs().size(), 1);
    EXPECT_TRUE(journal->drafts().empty());
    const auto original = journal->savedPrograms().front();
    journal->copyProgram(programIdentifier);
    ASSERT_TRUE(editor->active());
    const auto copy = std::get<msa::core::SportProgramRevision>(editor->candidate());
    EXPECT_NE(copy.identifier, original.identifier);
    EXPECT_EQ(copy.sourceRevision, original.revision);
    EXPECT_NE(copy.sessions.front().items.front().sets.front().identifier, setIdentifier);
    editor->setField("title", "Отдельная копия");
    editor->save();
    ASSERT_EQ(journal->savedPrograms().size(), 2);
    const auto stored =
        std::ranges::find(journal->savedPrograms(), original.identifier, &msa::core::SportProgramRevision::identifier);
    ASSERT_NE(stored, journal->savedPrograms().end());
    EXPECT_EQ(stored->title, "Домашняя программа");
}
TEST(SportLibraryTest, ProgramWriteFailureRetainsRawInputAndPreventsLeavingUnsavedEditor)
{
    QTemporaryDir directory;
    const auto path = directory.filePath("sport.sqlite");
    msa::ui::SportLibraryModel library;
    msa::client::SportController controller{library, path};
    controller.start();
    library.journal()->createProgram();
    const auto name = QString{"sport_failure_"} + QUuid::createUuid().toString(QUuid::WithoutBraces);
    {
        auto database = QSqlDatabase::addDatabase("QSQLITE", name);
        database.setDatabaseName(path);
        ASSERT_TRUE(database.open());
        QSqlQuery query{database};
        ASSERT_TRUE(query.exec(
            "CREATE TRIGGER fail_program BEFORE UPDATE ON program_drafts BEGIN SELECT RAISE(ABORT,'test'); END"));
        auto* editor = library.journal()->programEditor();
        editor->setField("title", "Не потерять");
        EXPECT_FALSE(editor->saved());
        EXPECT_TRUE(editor->status().contains("не сохранён"));
        editor->close();
        EXPECT_TRUE(editor->active());
        EXPECT_EQ(editor->checkpoint().editorText.at("title"), "Не потерять");
        ASSERT_TRUE(query.exec("DROP TRIGGER fail_program"));
        editor->retry();
        EXPECT_TRUE(editor->saved());
        editor->close();
        EXPECT_FALSE(editor->active());
        database.close();
    }
    QSqlDatabase::removeDatabase(name);
}
TEST(SportLibraryTest, BlueprintPreparationPointsToFirstMissingSetAndRawRepetitionsWithoutAssigningDosage)
{
    QTemporaryDir directory;
    msa::ui::SportLibraryModel library;
    msa::client::SportController controller{library, directory.filePath("sport.sqlite")};
    controller.start();
    library.journal()->copyBlueprint("sport-p3");
    auto* editor = library.journal()->programEditor();
    const auto item = editor->checkpoint().program.sessions.front().items.front();
    ASSERT_TRUE(item.sets.empty());
    EXPECT_FALSE(editor->ready());
    EXPECT_TRUE(editor->preparation().contains(QString::fromStdString(item.exercise.title)));
    QString focusTarget;
    QObject::connect(editor, &msa::ui::SportProgramEditor::focusRequested, editor,
                     [&focusTarget](const QString& target) { focusTarget = target; });
    editor->selectSession(1);
    editor->focusFirstIssue();
    EXPECT_EQ(editor->sessionIndex(), 0);
    EXPECT_EQ(focusTarget, "sportProgramAddSet_" + QString::fromStdString(item.identifier));
    editor->requestSet(QString::fromStdString(item.identifier));
    const auto planned = editor->checkpoint().program.sessions.front().items.front().sets.front();
    EXPECT_EQ(std::get<msa::core::DumbbellLoad>(planned.load).mass, std::nullopt);
    editor->save();
    EXPECT_TRUE(editor->active());
    EXPECT_EQ(focusTarget, "sportField_" + QString::fromStdString(planned.identifier) + "/reps");
    EXPECT_TRUE(library.journal()->savedPrograms().empty());
    editor->setField(QString::fromStdString(planned.identifier + "/reps"), "1,");
    editor->focusFirstIssue();
    EXPECT_EQ(editor->checkpoint().editorText.at(planned.identifier + "/reps"), "1,");
    EXPECT_TRUE(editor->preparation().contains("Повторения"));
    editor->setField(QString::fromStdString(planned.identifier + "/reps"), "8");
    editor->focusFirstIssue();
    const auto nextItem = editor->checkpoint().program.sessions.front().items.at(1);
    EXPECT_EQ(focusTarget, "sportProgramAddSet_" + QString::fromStdString(nextItem.identifier));
}
TEST(SportLibraryTest, ProgramPreparationBecomesReadyOnlyAfterExplicitValidInput)
{
    QTemporaryDir directory;
    msa::ui::SportLibraryModel library;
    msa::client::SportController controller{library, directory.filePath("sport.sqlite")};
    controller.start();
    library.journal()->createProgram();
    auto* editor = library.journal()->programEditor();
    editor->setField("title", "Моя программа");
    const auto sessionIdentifier = editor->checkpoint().program.sessions.front().identifier;
    editor->setField(QString::fromStdString(sessionIdentifier + "/title"), "Занятие A");
    EXPECT_FALSE(editor->ready());
    EXPECT_TRUE(editor->preparation().contains("добавьте упражнение"));
    editor->requestExercise("sport-03");
    EXPECT_FALSE(editor->ready());
    const auto planned = editor->checkpoint().program.sessions.front().items.front().sets.front();
    editor->setField(QString::fromStdString(planned.identifier + "/reps"), "6");
    EXPECT_TRUE(editor->ready());
    EXPECT_TRUE(editor->preparation().contains("Готова"));
    editor->save();
    EXPECT_FALSE(editor->active());
    ASSERT_EQ(library.journal()->savedPrograms().size(), 1);
    EXPECT_EQ(library.journal()->savedPrograms().front().sessions.front().items.front().sets.front().repetitions, 6);
}
TEST(SportLibraryTest, ProgramEditorRendersInMobileShellAndKeepsFocusWhileSaving)
{
    QTemporaryDir directory;
    msa::ui::ClientModels client;
    msa::ui::MobileState mobile{client};
    msa::client::SportController controller{*mobile.sport(), directory.filePath("sport.sqlite")};
    controller.start();
    mobile.navigate(msa::ui::MobileState::Page::Sport);
    mobile.sport()->journal()->createProgram();
    auto* editor = mobile.sport()->journal()->programEditor();
    editor->requestExercise("sport-03");
    QQuickView view;
    QStringList warnings;
    QObject::connect(view.engine(), &QQmlEngine::warnings, &view,
                     [&warnings](const QList<QQmlError>& errors)
                     {
                         for (const auto& error : errors)
                         {
                             warnings.append(error.toString());
                         }
                     });
    view.setInitialProperties({{"client", QVariant::fromValue(&client)}, {"mobile", QVariant::fromValue(&mobile)}});
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setSource(QUrl{"qrc:/qt/qml/Msa/Ui/Mobile/MobileShell.qml"});
    ASSERT_EQ(view.status(), QQuickView::Ready);
    view.show();
    for (const auto width : {320, 360, 412})
    {
        view.resize(width, 844);
        settle();
        auto* title = findItem(view.contentItem(), "sportField_title");
        ASSERT_NE(title, nullptr);
        title->forceActiveFocus();
        ASSERT_TRUE(title->setProperty("text", "Черновик"));
        ASSERT_TRUE(QMetaObject::invokeMethod(title, "textEdited"));
        EXPECT_EQ(editor->checkpoint().editorText.at("title"), "Черновик");
        settle();
        EXPECT_EQ(findItem(view.contentItem(), "sportField_title"), title);
        EXPECT_TRUE(title->hasActiveFocus());
        EXPECT_TRUE(saveFrame(view, QString{"sport-mobile-program-%1.png"}.arg(width)));
    }
    EXPECT_TRUE(mobile.goBack());
    EXPECT_FALSE(editor->active());
    EXPECT_TRUE(warnings.empty()) << warnings.join('\n').toStdString();
}
TEST(SportLibraryTest, BlueprintPreparationRevealsMissingInputInMobileShell)
{
    QTemporaryDir directory;
    msa::ui::ClientModels client;
    msa::ui::MobileState mobile{client};
    msa::client::SportController controller{*mobile.sport(), directory.filePath("sport.sqlite")};
    controller.start();
    mobile.navigate(msa::ui::MobileState::Page::Sport);
    mobile.sport()->journal()->copyBlueprint("sport-p3");
    auto* editor = mobile.sport()->journal()->programEditor();
    editor->selectSession(1);
    QQuickView view;
    view.setInitialProperties({{"client", QVariant::fromValue(&client)}, {"mobile", QVariant::fromValue(&mobile)}});
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setSource(QUrl{"qrc:/qt/qml/Msa/Ui/Mobile/MobileShell.qml"});
    ASSERT_EQ(view.status(), QQuickView::Ready);
    view.resize(360, 844);
    view.show();
    settle();
    editor->save();
    settle();
    ASSERT_EQ(editor->sessionIndex(), 0);
    const auto identifier = QString::fromStdString(editor->checkpoint().program.sessions.front().items.front().identifier);
    auto* addSet = findItem(view.contentItem(), "sportProgramAddSet_" + identifier);
    ASSERT_NE(addSet, nullptr);
    EXPECT_TRUE(addSet->hasActiveFocus());
    auto* programItem = findItem(view.contentItem(), "sportProgramItem_" + identifier);
    ASSERT_NE(programItem, nullptr);
    EXPECT_GE(programItem->mapToItem(view.contentItem(), QPointF{}).y(), 0);

    editor->requestSet(identifier);
    editor->save();
    settle();
    const auto planned = editor->checkpoint().program.sessions.front().items.front().sets.front();
    auto* repetitions = findItem(view.contentItem(), "sportField_" + QString::fromStdString(planned.identifier) + "/reps");
    ASSERT_NE(repetitions, nullptr);
    EXPECT_TRUE(repetitions->hasActiveFocus());
    const auto position = repetitions->mapToItem(view.contentItem(), QPointF{});
    EXPECT_GE(position.y(), 0);
    EXPECT_LE(position.y() + repetitions->height(), view.height());
    EXPECT_TRUE(saveFrame(view, "sport-ux-mobile-blueprint-prepare.png"));
}
TEST(SportLibraryTest, ProgramPreparationExpandsConditionsAndFocusesInvalidHeight)
{
    QTemporaryDir directory;
    msa::ui::ClientModels client;
    msa::ui::MobileState mobile{client};
    msa::client::SportController controller{*mobile.sport(), directory.filePath("sport.sqlite")};
    controller.start();
    mobile.navigate(msa::ui::MobileState::Page::Sport);
    mobile.sport()->journal()->createProgram();
    auto* editor = mobile.sport()->journal()->programEditor();
    editor->setField("title", "Программа с опорой");
    const auto sessionIdentifier = editor->checkpoint().program.sessions.front().identifier;
    editor->setField(QString::fromStdString(sessionIdentifier + "/title"), "Занятие");
    editor->requestExercise("sport-01");
    const auto item = editor->checkpoint().program.sessions.front().items.front();
    editor->setField(QString::fromStdString(item.sets.front().identifier + "/reps"), "8");
    const auto heightKey = QString::fromStdString(item.identifier + "/height");
    editor->setField(heightKey, "0");
    QQuickView view;
    view.setInitialProperties({{"client", QVariant::fromValue(&client)}, {"mobile", QVariant::fromValue(&mobile)}});
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setSource(QUrl{"qrc:/qt/qml/Msa/Ui/Mobile/MobileShell.qml"});
    ASSERT_EQ(view.status(), QQuickView::Ready);
    view.resize(360, 844);
    view.show();
    settle();
    auto* card = findItem(view.contentItem(), "sportProgramItem_" + QString::fromStdString(item.identifier));
    ASSERT_NE(card, nullptr);
    EXPECT_FALSE(card->property("detailsExpanded").toBool());
    EXPECT_EQ(findItem(view.contentItem(), "sportField_" + heightKey), nullptr);
    editor->save();
    settle();
    EXPECT_TRUE(card->property("detailsExpanded").toBool());
    auto* height = findItem(view.contentItem(), "sportField_" + heightKey);
    ASSERT_NE(height, nullptr);
    EXPECT_TRUE(height->hasActiveFocus());
    const auto position = height->mapToItem(view.contentItem(), QPointF{});
    EXPECT_GE(position.y(), 0);
    EXPECT_LE(position.y() + height->height(), view.height());
    EXPECT_EQ(msa::ui::sportForm::text(editor->checkpoint().editorText, heightKey.toStdString()), "0");
}

TEST(SportLibraryTest, SavedProgramTitleRemainsVisibleAfterListAndViewportResize)
{
    QTemporaryDir directory;
    msa::ui::ClientModels client;
    msa::ui::MobileState mobile{client};
    msa::client::SportController controller{*mobile.sport(), directory.filePath("sport.sqlite")};
    controller.start();
    mobile.navigate(msa::ui::MobileState::Page::Sport);
    auto* journal = mobile.sport()->journal();
    for (const auto* blueprint : {"sport-p1", "sport-p3"})
    {
        journal->copyBlueprint(blueprint);
        journal->programEditor()->close();
    }
    journal->createProgram();
    auto* editor = journal->programEditor();
    editor->setField("title", "Новая программа");
    const auto session = editor->checkpoint().program.sessions.front().identifier;
    editor->setField(QString::fromStdString(session + "/title"), "Занятие");
    editor->requestExercise("sport-03");
    const auto planned = editor->checkpoint().program.sessions.front().items.front().sets.front().identifier;
    editor->setField(QString::fromStdString(planned + "/reps"), "8");
    const auto identifier = QString::fromStdString(editor->checkpoint().program.identifier);
    QQuickView view;
    view.setInitialProperties({{"client", QVariant::fromValue(&client)}, {"mobile", QVariant::fromValue(&mobile)}});
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setSource(QUrl{"qrc:/qt/qml/Msa/Ui/Mobile/MobileShell.qml"});
    ASSERT_EQ(view.status(), QQuickView::Ready);
    view.resize(360, 550);
    view.show();
    settle();
    editor->save();
    settle();
    ASSERT_FALSE(editor->active());
    for (const auto height : {550, 844, 600, 844})
    {
        view.resize(360, height);
        settle();
        auto* list = findItem(view.contentItem(), "sportProgramsList");
        auto* card = findItem(view.contentItem(), "sportProgram_" + identifier);
        ASSERT_NE(list, nullptr);
        ASSERT_NE(card, nullptr);
        const auto position = card->mapToItem(list, QPointF{});
        EXPECT_GE(position.y(), -1);
        EXPECT_LT(position.y() + 40, list->height());
    }
    settle();
    settle();
    settle();
    auto* list = findItem(view.contentItem(), "sportProgramsList");
    auto* flick = list->property("contentItem").value<QQuickItem*>();
    ASSERT_NE(flick, nullptr);
    ASSERT_TRUE(flick->setProperty("contentY", 0));
    view.resize(360, 800);
    settle();
    EXPECT_EQ(flick->property("contentY").toReal(), 0);
}

TEST(SportLibraryTest, RemovingFilledSessionRequiresConfirmationAndCanBeCancelled)
{
    QTemporaryDir directory;
    msa::ui::ClientModels client;
    msa::ui::MobileState mobile{client};
    msa::client::SportController controller{*mobile.sport(), directory.filePath("sport.sqlite")};
    controller.start();
    mobile.navigate(msa::ui::MobileState::Page::Sport);
    auto* journal = mobile.sport()->journal();
    journal->copyBlueprint("sport-p3");
    auto* editor = journal->programEditor();
    const auto item = QString::fromStdString(editor->checkpoint().program.sessions.front().items.front().identifier);
    editor->requestSet(item);
    const auto planned = editor->checkpoint().program.sessions.front().items.front().sets.front().identifier;
    editor->setField(QString::fromStdString(planned + "/reps"), "8");
    editor->setField(QString::fromStdString(planned + "/mass"), "4,5");
    QQuickView view;
    view.setInitialProperties({{"client", QVariant::fromValue(&client)}, {"mobile", QVariant::fromValue(&mobile)}});
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setSource(QUrl{"qrc:/qt/qml/Msa/Ui/Mobile/MobileShell.qml"});
    ASSERT_EQ(view.status(), QQuickView::Ready);
    view.resize(360, 844);
    view.show();
    settle();
    // Проверяем скрытое раскрытие управления без удаления пользовательских данных.
    auto* request = view.rootObject()->findChild<QObject*>("sportRequestRemoveSession");
    ASSERT_NE(request, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(request, "clicked"));
    settle();
    EXPECT_EQ(editor->checkpoint().program.sessions.size(), 2);
    auto* cancel = findItem(view.contentItem(), "sportCancelRemoveSession");
    ASSERT_NE(cancel, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(cancel, "clicked"));
    settle();
    EXPECT_EQ(editor->checkpoint().editorText.at(planned + "/mass"), "4,5");
    EXPECT_EQ(editor->checkpoint().program.sessions.size(), 2);
    ASSERT_TRUE(QMetaObject::invokeMethod(request, "clicked"));
    settle();
    auto* confirm = findItem(view.contentItem(), "sportConfirmRemoveSession");
    ASSERT_NE(confirm, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(confirm, "clicked"));
    EXPECT_EQ(editor->checkpoint().program.sessions.size(), 1);
}
