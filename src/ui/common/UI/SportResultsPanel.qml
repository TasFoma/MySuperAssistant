import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Layouts

Controls.ScrollView {
    id: root
    required property var sport
    property bool progress: false
    readonly property string seriesIdentifier: sport.journal.selectedProgressSeries
    readonly property var series: {
        const options = sport.journal.progress;
        for (let index = 0; index < options.length; ++index) {
            if (options[index].identifier === seriesIdentifier) return options[index];
        }
        return options.length ? options[0] : null;
    }
    contentWidth: availableWidth
    clip: true
    objectName: "sportResultsScroll"
    ColumnLayout {
        width: root.availableWidth
        spacing: Theme.spaceMedium
        SectionHeader {
            Layout.fillWidth: true
            title: root.progress ? "Мой прогресс" : "История занятий"
            description: root.sport.journal.errorText
        }
        SportFilterBox {
            Layout.fillWidth: true
            model: root.sport.journal.progressExercises
            textRole: "label"
            valueRole: "value"
            currentIndex: {
                const selected = root.progress ? root.sport.journal.progressExercise : root.sport.journal.historyExercise;
                for (let index = 0; index < model.length; ++index) {
                    if (model[index].value === selected) return index;
                }
                return -1;
            }
            objectName: "sportResultsExerciseFilter"
            Accessible.name: "Упражнение для просмотра результатов"
            onActivated: {
                if (root.progress) root.sport.journal.progressExercise = currentValue;
                else root.sport.journal.historyExercise = currentValue;
            }
        }
        SportFilterBox {
            visible: !root.progress
            Layout.fillWidth: true
            model: root.sport.journal.historyPrograms
            textRole: "label"
            valueRole: "value"
            currentIndex: {
                for (let index = 0; index < model.length; ++index) {
                    if (model[index].value === root.sport.journal.historyProgram) return index;
                }
                return -1;
            }
            Accessible.name: "Программа для просмотра истории"
            onActivated: root.sport.journal.historyProgram = currentValue
        }
        AppButton {
            visible: !root.progress && (root.sport.journal.historyExercise.length > 0 || root.sport.journal.historyProgram.length > 0)
            text: "Сбросить фильтры"
            tone: "secondary"
            onClicked: root.sport.journal.resetHistoryFilters()
        }
        Repeater {
            model: root.progress ? [] : root.sport.journal.corrections
            AppButton {
                required property var modelData
                Layout.fillWidth: true
                text: "Черновик исправления: " + modelData.title
                tone: "secondary"
                onClicked: root.sport.journal.openWorkout(modelData.identifier)
            }
        }
        EmptyState {
            Layout.fillWidth: true
            visible: root.progress ? root.sport.journal.progress.length === 0 : root.sport.journal.history.length === 0
            title: root.progress ? "Пока нет выполненных подходов" : "Нет занятий по выбранным условиям"
            description: root.progress ? "Пропуски не становятся нулём. Разные стороны, варианты и условия образуют отдельные серии." : "Сбросьте фильтры или сохраните первое занятие. История доступна без сервера."
        }
        Repeater {
            model: root.progress ? [] : root.sport.journal.history
            ColumnLayout {
                id: workoutRow
                required property var modelData
                Layout.fillWidth: true
                spacing: Theme.spaceSmall
                SectionHeader {
                    visible: workoutRow.modelData.monthStart
                    Layout.fillWidth: true
                    title: workoutRow.modelData.month
                }
                SurfaceCard {
                    Layout.fillWidth: true
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: Theme.spaceSmall
                        SectionHeader { Layout.fillWidth: true; title: workoutRow.modelData.title; description: workoutRow.modelData.status }
                        AppButton { text: "Открыть результат"; tone: "secondary"; onClicked: root.sport.journal.openWorkout(workoutRow.modelData.identifier) }
                    }
                }
            }
        }
        SportFilterBox {
            visible: root.progress && root.sport.journal.progress.length > 0
            Layout.fillWidth: true
            model: root.sport.journal.progress
            textRole: "label"
            valueRole: "identifier"
            currentIndex: {
                for (let index = 0; index < model.length; ++index) {
                    if (root.series && model[index].identifier === root.series.identifier) return index;
                }
                return -1;
            }
            objectName: "sportProgressSeriesFilter"
            Accessible.name: "Сопоставимая серия: сторона и условия"
            onActivated: root.sport.journal.selectedProgressSeries = currentValue
        }
        SectionHeader {
            visible: root.progress && root.series !== null
            Layout.fillWidth: true
            title: root.series ? root.series.title : ""
            description: root.series ? root.series.conditions : ""
        }
        SportSeriesChart {
            visible: root.progress && root.series !== null
            Layout.fillWidth: true
            series: root.series
            journal: root.sport.journal
        }
        SportSeriesChart {
            visible: root.progress && root.series !== null && root.series.hasLoad
            Layout.fillWidth: true
            series: root.series
            journal: root.sport.journal
            loadMetric: true
        }
        SectionHeader {
            visible: root.progress && root.series !== null
            Layout.fillWidth: true
            title: "Все исходные подходы"
            description: "Точки идут по порядку дат, без выбора лучшего результата. Откройте подход, чтобы посмотреть исходное занятие."
        }
        Repeater {
            model: root.progress && root.series ? root.series.points : []
            ColumnLayout {
                id: resultPoint
                required property var modelData
                Layout.fillWidth: true
                SectionHeader { Layout.fillWidth: true; visible: resultPoint.modelData.sessionStart; title: resultPoint.modelData.session }
                Text {
                    Layout.fillWidth: true
                    text: resultPoint.modelData.text
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                }
                AppButton {
                    text: "Открыть занятие"
                    tone: "secondary"
                    onClicked: root.sport.journal.openWorkout(resultPoint.modelData.workoutId)
                }
            }
        }
    }
}
