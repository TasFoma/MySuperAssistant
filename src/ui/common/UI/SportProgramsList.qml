import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Layouts

Controls.ScrollView {
    id: root
    objectName: "sportProgramsList"
    required property var sport
    property string savedIdentifier: ""
    property bool revealPending: false
    readonly property int revealSettleMilliseconds: 500
    function revealSaved() {
        if (!visible || !revealPending || !savedIdentifier) return;
        function find(item) {
            if (item.objectName === "sportProgram_" + root.savedIdentifier) return item;
            for (var index = 0; index < item.children.length; ++index) {
                var result = find(item.children[index]);
                if (result) return result;
            }
            return null;
        }
        var card = find(root.contentItem);
        if (card) root.contentItem.contentY = Math.max(0, card.mapToItem(root.contentItem.contentItem, 0, 0).y);
    }
    function scheduleReveal() {
        if (!revealPending) return;
        Qt.callLater(revealSaved);
        revealTimer.restart();
    }
    onVisibleChanged: scheduleReveal()
    onAvailableHeightChanged: scheduleReveal()
    Timer {
        id: revealTimer
        interval: root.revealSettleMilliseconds
        onTriggered: { root.revealSaved(); root.revealPending = false; }
    }
    Connections {
        target: root.sport.journal
        function onProgramSaved(identifier) {
            root.savedIdentifier = identifier;
            root.revealPending = true;
            root.scheduleReveal();
        }
    }
    contentWidth: availableWidth
    clip: true
    ColumnLayout {
        onHeightChanged: root.scheduleReveal()
        width: root.availableWidth
        spacing: Theme.spaceMedium
        SectionHeader { Layout.fillWidth: true; title: "Мои программы"; description: root.sport.journal.errorText }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.spaceSmall
            AppButton { text: "Создать программу"; tone: "primary"; enabled: root.sport.storageReady; objectName: "sportCreateProgram"; onClicked: root.sport.journal.createProgram() }
            AppButton { text: "Упражнения"; tone: "secondary"; onClicked: root.sport.openExercises() }
        }
        Repeater {
            model: root.sport.journal.drafts
            AppButton {
                required property var modelData
                Layout.fillWidth: true
                text: "Продолжить черновик: " + modelData.title
                onClicked: root.sport.journal.resumeProgram(modelData.identifier)
            }
        }
        Repeater {
            model: root.sport.journal.programs
            SurfaceCard {
                id: programCard
                required property var modelData
                objectName: "sportProgram_" + modelData.identifier
                property bool expanded: false
                Layout.fillWidth: true
                ColumnLayout {
                    anchors.fill: parent
                    spacing: Theme.spaceMedium
                    SectionHeader { Layout.fillWidth: true; title: programCard.modelData.title; description: (root.savedIdentifier === programCard.modelData.identifier ? "Сохранено · " : "") + "Своя программа · выберите занятие для старта" }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.spaceSmall
                        AppButton { text: programCard.expanded ? "Скрыть состав" : "Состав занятий"; tone: "secondary"; onClicked: programCard.expanded = !programCard.expanded }
                        AppButton { text: "Изменить"; onClicked: root.sport.journal.editProgram(programCard.modelData.identifier) }
                        AppButton { text: "Создать копию"; onClicked: root.sport.journal.copyProgram(programCard.modelData.identifier) }
                    }
                    Repeater {
                        model: programCard.modelData.sessions
                        ColumnLayout {
                            id: sessionBlock
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Theme.spaceSmall
                            SectionHeader {
                                Layout.fillWidth: true
                                visible: programCard.expanded
                                title: sessionBlock.modelData.title + " · упражнений: " + sessionBlock.modelData.count
                                description: sessionBlock.modelData.items.join(" · ")
                            }
                            AppButton {
                                Layout.fillWidth: true
                                text: "Начать «" + sessionBlock.modelData.title + "»"
                                onClicked: root.sport.journal.startWorkout(programCard.modelData.identifier, sessionBlock.modelData.index)
                            }
                        }
                    }
                }
            }
        }
        SectionHeader { Layout.fillWidth: true; title: "Составы для своей программы"; description: "P1 / P3: сравните условия и настройте свою копию. Подходы, повторения и вес заполняете вы." }
        SportBlueprints { Layout.fillWidth: true; sport: root.sport }
    }
}
