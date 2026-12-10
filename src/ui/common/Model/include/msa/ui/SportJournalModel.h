#pragma once

#include "msa/core/SportProgramBlueprint.h"
#include "msa/ui/SportProgramEditor.h"
#include "msa/ui/SportWorkoutEditor.h"

#include <QObject>

namespace msa::ui
{
/// @brief Локальные списки программ/черновиков; команды связывает apps.
class SportJournalModel final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList blueprints READ blueprints NOTIFY changed)
    Q_PROPERTY(msa::ui::SportWorkoutEditor* resultEditor READ resultEditor CONSTANT)
    Q_PROPERTY(QVariantList corrections READ corrections NOTIFY changed)
    Q_PROPERTY(msa::ui::SportWorkoutEditor* workoutEditor READ workoutEditor CONSTANT)
    Q_PROPERTY(QVariantList history READ history NOTIFY changed)
    Q_PROPERTY(QVariantMap overview READ overview NOTIFY changed)
    Q_PROPERTY(QString historyExercise READ historyExercise WRITE setHistoryExercise NOTIFY changed)
    Q_PROPERTY(QString historyProgram READ historyProgram WRITE setHistoryProgram NOTIFY changed)
    Q_PROPERTY(QVariantList historyPrograms READ historyPrograms NOTIFY changed)
    Q_PROPERTY(QVariantList progress READ progress NOTIFY changed)
    Q_PROPERTY(
        QString selectedProgressSeries READ selectedProgressSeries WRITE setSelectedProgressSeries NOTIFY changed)
    Q_PROPERTY(QVariantList progressExercises READ progressExercises NOTIFY changed)
    Q_PROPERTY(QString progressExercise READ progressExercise WRITE setProgressExercise NOTIFY changed)
    Q_PROPERTY(QString restrictions READ restrictions WRITE setRestrictions NOTIFY restrictionsChanged)
    Q_PROPERTY(msa::ui::SportProgramEditor* programEditor READ programEditor CONSTANT)
    Q_PROPERTY(QVariantList programs READ programs NOTIFY changed)
    Q_PROPERTY(QVariantList drafts READ drafts NOTIFY changed)
    Q_PROPERTY(QString errorText READ errorText NOTIFY changed)
public:
    explicit SportJournalModel(QObject* parent = nullptr);
    void applyBlueprints(std::vector<core::SportProgramBlueprint> values,
                         std::vector<core::SportExerciseRevision> catalog);
    [[nodiscard]] QVariantList blueprints() const;
    [[nodiscard]] const std::vector<core::SportProgramBlueprint>& savedBlueprints() const;
    Q_INVOKABLE void copyBlueprint(const QString& identifier);
    [[nodiscard]] SportProgramEditor* programEditor();
    [[nodiscard]] SportWorkoutEditor* workoutEditor();
    [[nodiscard]] SportWorkoutEditor* resultEditor();
    [[nodiscard]] QVariantList corrections() const;
    void applyCorrections(std::vector<core::SportCorrectionCheckpoint> values);
    [[nodiscard]] const std::vector<core::SportCorrectionCheckpoint>& savedCorrections() const;
    [[nodiscard]] QVariantList history() const;
    /// @brief Сводка по текущим сохранённым результатам независимо от фильтров истории.
    [[nodiscard]] QVariantMap overview() const;
    [[nodiscard]] QString historyExercise() const;
    void setHistoryExercise(const QString& identifier);
    [[nodiscard]] QString historyProgram() const;
    void setHistoryProgram(const QString& identifier);
    [[nodiscard]] QVariantList historyPrograms() const;
    /// @brief Выбирает упражнение для истории и прогресса без изменения занятия.
    Q_INVOKABLE void showExerciseResults(const QString& identifier);
    Q_INVOKABLE void resetHistoryFilters();
    [[nodiscard]] QVariantList progress() const;
    /// @brief Сохраняет выбор сопоставимой серии при обновлении истории и возврате из источника.
    [[nodiscard]] QString selectedProgressSeries() const;
    void setSelectedProgressSeries(const QString& identifier);
    [[nodiscard]] QVariantList progressExercises() const;
    [[nodiscard]] QString progressExercise() const;
    void setProgressExercise(const QString& identifier);
    [[nodiscard]] const std::vector<core::SportWorkoutRecord>& savedHistory() const;
    void applyHistory(std::vector<core::SportWorkoutRecord> history);
    [[nodiscard]] QString restrictions() const;
    void applyRestrictions(const QString& text);
    void setRestrictions(const QString& text);
    Q_INVOKABLE void saveRestrictions();
    Q_INVOKABLE void openWorkout(const QString& identifier);
    /// @brief Открывает прошлое из рабочего подхода с непосредственным возвратом к нему.
    Q_INVOKABLE void openPreviousWorkout(const QString& identifier);
    [[nodiscard]] QVariantList programs() const;
    [[nodiscard]] QVariantList drafts() const;
    [[nodiscard]] QString errorText() const;
    /// @brief Применяет только успешно прочитанные текущие программы и черновики.
    void applyPrograms(std::vector<core::SportProgramRevision> programs,
                       std::vector<core::SportProgramCheckpoint> drafts);
    [[nodiscard]] const std::vector<core::SportProgramRevision>& savedPrograms() const;
    [[nodiscard]] const std::vector<core::SportProgramCheckpoint>& savedDrafts() const;
    void reportError(const QString& message);
    Q_INVOKABLE void createProgram();
    Q_INVOKABLE void editProgram(const QString& identifier);
    Q_INVOKABLE void copyProgram(const QString& identifier);
    Q_INVOKABLE void resumeProgram(const QString& identifier);
    Q_INVOKABLE void startWorkout(const QString& identifier, int sessionIndex);
signals:
    void changed();
    void programSaved(QString identifier);
    void restrictionsChanged();
    void restrictionsRequested();
    void openWorkoutRequested(QString identifier);
    void createProgramRequested();
    void copyBlueprintRequested(QString identifier);
    void editProgramRequested(QString identifier);
    void copyProgramRequested(QString identifier);
    void resumeProgramRequested(QString identifier);
    void startWorkoutRequested(QString identifier, int sessionIndex);

private:
    std::vector<core::SportProgramBlueprint> m_blueprints{};
    std::vector<core::SportExerciseRevision> m_catalog{};
    SportProgramEditor m_programEditor{};
    SportWorkoutEditor m_workoutEditor{};
    SportWorkoutEditor m_resultEditor{};
    std::vector<core::SportCorrectionCheckpoint> m_corrections{};
    std::vector<core::SportWorkoutRecord> m_history{};
    QString m_restrictions{};
    std::vector<core::SportProgramRevision> m_programs{};
    std::vector<core::SportProgramCheckpoint> m_drafts{};
    QString m_error{};
    QString m_progressExercise{};
    QString m_historyExercise{};
    QString m_historyProgram{};
    QString m_selectedProgressSeries{};
    bool m_returnToWorkout{false};
};
} // namespace msa::ui
