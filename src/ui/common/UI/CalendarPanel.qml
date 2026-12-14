import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Layouts
import Msa.Ui.Common 1.0

Item {
    id: root
    required property var client
    required property var editor
    property bool compact: false
    property real safeTop: 0
    property real safeBottom: 0
    property real safeLeft: 0
    property real safeRight: 0
    property string newButtonName: "newEventButton"
    readonly property var calendar: client.calendar
    property var selectedEntry: null
    property string creationDate: ""
    property string creationTime: ""
    function openCreate(date, time) {
        creationDate = date;
        creationTime = time || "";
        if (client.plannerCreationEnabled) creationMenu.open();
    }
    objectName: "calendarPanel"
    onVisibleChanged: { if (visible) calendar.activate(); }
    Component.onCompleted: {
        if (compact)
            calendar.setMode(0);
        if (visible)
            calendar.activate();
    }
    function showDetails(entry) {
        selectedEntry = entry;
        details.open();
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spaceSmall
        RowLayout {
            Layout.fillWidth: true
            AppButton {
                text: "Сегодня"
                tone: "secondary"
                onClicked: root.calendar.today()
            }
            AppButton {
                objectName: "calendarPrevious"
                text: "‹"
                Accessible.name: "Предыдущий период"
                tone: "secondary"
                onClicked: root.calendar.shift(-1)
            }
            AppButton {
                objectName: "calendarNext"
                text: "›"
                Accessible.name: "Следующий период"
                tone: "secondary"
                onClicked: root.calendar.shift(1)
            }
            Item { Layout.fillWidth: true }
            AppButton {
                objectName: root.newButtonName
                text: root.compact ? "+" : "+ Встреча"
                Accessible.name: "Добавить встречу"
                enabled: root.client.plannerCreationEnabled
                onClicked: root.openCreate(root.calendar.selectedDate, "")
            }
        }
        Text {
            Layout.fillWidth: true
            text: root.calendar.title
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: root.compact ? Theme.fontTitle : Theme.fontHeading
            font.weight: Theme.fontWeightStrong
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceTiny
            Repeater {
                model: ["День", "Неделя", "Месяц", "Список"]
                AppButton {
                    required property string modelData
                    required property int index
                    objectName: "calendarMode_" + index
                    Layout.fillWidth: root.compact
                    Layout.preferredWidth: root.compact ? 0 : implicitWidth
                    Layout.minimumWidth: 0
                    padding: Theme.spaceSmall
                    text: modelData
                    tone: root.calendar.mode === index ? "primary" : "secondary"
                    onClicked: root.calendar.setMode(index)
                }
            }
            Item { visible: !root.compact; Layout.fillWidth: true }
        }
        RowLayout {
            Layout.fillWidth: true
            AppComboBox {
                id: filterChoice
                objectName: "calendarFilter"
                Layout.preferredWidth: root.compact ? Theme.calendarCompactFilterWidth : Theme.calendarFilterWidth
                implicitHeight: Theme.calendarFilterHeight
                model: ["Всё", "Встречи", "Задачи", "Невыполненные"]
                currentIndex: root.calendar.filter
                Accessible.name: "Фильтр календаря"
                palette.button: Theme.raised
                palette.buttonText: Theme.text
                palette.base: Theme.surface
                palette.text: Theme.text
                palette.highlight: Theme.accent
                palette.highlightedText: Theme.accentText
                palette.mid: Theme.secondaryText
                palette.dark: Theme.secondaryText
                palette.light: Theme.focusBorder
                background: Rectangle {
                    color: Theme.raised
                    radius: Theme.radiusControl
                    border.color: filterChoice.activeFocus ? Theme.focusBorder : Theme.border
                    border.width: Theme.borderWidth
                }
                onActivated: function(index) { root.calendar.setFilter(index); }
            }
            Text {
                Layout.fillWidth: true
                text: (root.calendar.timeZone || "Зона сервера") + (root.calendar.stale ? " · последние данные" : "")
                color: Theme.secondaryText
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
                wrapMode: Text.Wrap
            }
        }
        Text {
            Layout.fillWidth: true
            visible: !root.compact && root.calendar.mode < 2 && root.calendar.empty
            text: root.calendar.loaded ? "Свободное расписание. Нажмите на время или добавьте встречу кнопкой +." : "Подключитесь к серверу, чтобы загрузить календарь."
            color: Theme.secondaryText
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
        }
        // Мобильная неделя — семь доступных одной рукой дат и список выбранного дня.
        RowLayout {
            Layout.fillWidth: true
            visible: root.compact && root.calendar.mode === 1
            spacing: Theme.spaceTiny
            Repeater {
                model: root.compact && root.calendar.mode === 1 ? root.calendar.days : []
                AppButton {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                    Layout.minimumWidth: 0
                    padding: Theme.spaceTiny
                    text: modelData.weekday + "\n" + modelData.label
                    tone: modelData.selected ? "primary" : "secondary"
                    Accessible.name: modelData.date + ", записей: " + modelData.count
                    onClicked: { root.calendar.selectDate(modelData.date); root.openCreate(modelData.date, ""); }
                }
            }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            Controls.ScrollView {
                id: monthScroll
                objectName: "calendarMonth"
                anchors.fill: parent
                visible: root.calendar.mode === 2
                contentWidth: availableWidth
                clip: true
                GridLayout {
                    width: monthScroll.availableWidth
                    columns: Theme.calendarColumns
                    columnSpacing: Theme.spaceTiny
                    rowSpacing: Theme.spaceTiny
                    Repeater {
                        model: ["Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс"]
                        Text {
                            required property string modelData
                            Layout.fillWidth: true
                            text: modelData
                            horizontalAlignment: Text.AlignHCenter
                            color: Theme.secondaryText
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                        }
                    }
                    Repeater {
                        model: root.calendar.days
                        Controls.AbstractButton {
                            id: cell
                            objectName: "calendarCell_" + modelData.date
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 0
                            Layout.minimumWidth: 0
                            readonly property int entryLines: root.compact ? 0 : height < Theme.calendarMonthRichCellHeight ? 1 : 2
                            Layout.preferredHeight: Math.max(Theme.calendarMonthMinimumCellHeight,
                                (monthScroll.availableHeight - Theme.calendarWeekLabelHeight - Theme.spaceTiny * Theme.calendarMonthRows) / Theme.calendarMonthRows)
                            clip: true
                            padding: Theme.spaceTiny
                            opacity: modelData.inMonth ? 1 : Theme.calendarOtherMonthOpacity
                            Accessible.name: modelData.date + ", записей: " + modelData.count + (modelData.today ? ", сегодня" : "")
                            background: Rectangle {
                                color: cell.hovered ? Theme.hover : cell.modelData.selected ? Theme.userBubble : Theme.surface
                                radius: Theme.radiusControl
                                border.color: cell.modelData.today ? Theme.accent : Theme.surfaceBorder
                                border.width: cell.visualFocus || cell.modelData.today ? Theme.focusWidth : Theme.borderWidth
                            }
                            contentItem: Column {
                                spacing: Theme.spaceTiny
                                Text {
                                    text: cell.modelData.label + (!root.compact && cell.modelData.count > cell.entryLines ? " · " + cell.modelData.count : "")
                                    color: cell.modelData.today ? Theme.accent : Theme.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontBody
                                    font.weight: Theme.fontWeightStrong
                                }
                                Repeater {
                                    model: root.compact ? [] : cell.modelData.entries.slice(0, cell.entryLines)
                                    Text {
                                        required property var modelData
                                        width: parent.width
                                        text: (modelData.kind === "task" ? "□ " : "● ") + modelData.title
                                        color: Theme.calendarCategoryColors[modelData.category]
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSmall
                                        elide: Text.ElideRight
                                    }
                                }
                                Text {
                                    visible: root.compact && cell.modelData.count > 0
                                    text: root.compact ? "● " + cell.modelData.count : cell.modelData.count > cell.entryLines ? "+ ещё " + (cell.modelData.count - cell.entryLines) : ""
                                    color: Theme.accent
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSmall
                                }
                            }
                            onClicked: {
                                root.calendar.selectDate(modelData.date);
                                root.calendar.setMode(0);
                                root.openCreate(modelData.date, "");
                            }
                        }
                    }
                }
            }
            Controls.ScrollView {
                id: agenda
                objectName: "calendarAgenda"
                anchors.fill: parent
                visible: root.calendar.mode === 3 || (root.compact && root.calendar.mode !== 2)
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: agenda.availableWidth
                    spacing: Theme.spaceSmall
                    Repeater {
                        model: root.calendar.days
                        ColumnLayout {
                            id: group
                            required property var modelData
                            Layout.fillWidth: true
                            visible: root.calendar.mode === 3 ? modelData.count > 0 : modelData.selected
                            SectionHeader {
                                Layout.fillWidth: true
                                title: group.modelData.heading
                                description: group.modelData.today ? "Сегодня" : ""
                            }
                            Repeater {
                                model: group.modelData.entries
                                CalendarEntry {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    entry: modelData
                                    onClicked: root.showDetails(entry)
                                }
                            }
                            EmptyState {
                                Layout.fillWidth: true
                                visible: group.modelData.count === 0
                                title: root.calendar.loaded ? "Свободный день" : "Календарь ещё не загружен"
                                description: "Добавьте встречу кнопкой +. Задачи со сроком также появятся здесь."
                            }
                        }
                    }
                    EmptyState {
                        Layout.fillWidth: true
                        visible: root.calendar.mode === 3 && root.calendar.empty
                        title: root.calendar.loaded ? "В этом периоде нет записей" : "Календарь ещё не загружен"
                    }
                }
            }
            CalendarTimeline {
                anchors.fill: parent
                visible: !root.compact && root.calendar.mode < 2
                calendar: root.calendar
                client: root.client
                editor: root.editor
                onDetailsRequested: function(entry) { root.showDetails(entry); }
                onCreateRequested: function(date, time) { root.openCreate(date, time); }
            }
        }
    }
    Controls.Popup {
        id: creationMenu
        objectName: "calendarCreateMenu"
        parent: Controls.Overlay.overlay
        modal: true
        focus: true
        padding: Theme.spaceLarge
        width: Math.min(Theme.calendarDetailsWidth, parent ? parent.width - Theme.spacePage - root.safeLeft - root.safeRight : Theme.calendarDetailsWidth)
        height: creationContent.implicitHeight + padding * 2
        x: parent ? (parent.width - width + root.safeLeft - root.safeRight) / 2 : 0
        y: parent ? (parent.height - height + root.safeTop - root.safeBottom) / 2 : 0
        background: Rectangle { color: Theme.surface; border.color: Theme.border; radius: Theme.radiusCard }
        onOpened: creationContent.forceActiveFocus()
        contentItem: ColumnLayout {
            id: creationContent
            focus: true
            spacing: Theme.spaceSmall
            Keys.onReleased: function(event) {
                if (event.key === Qt.Key_Back || event.key === Qt.Key_Escape) { creationMenu.close(); event.accepted = true; }
            }
            SectionHeader { title: "Добавить в выбранный день"; Layout.fillWidth: true }
            AppButton {
                Layout.fillWidth: true
                objectName: "calendarCreateTask"
                text: "Задачу"
                onClicked: { creationMenu.close(); root.editor.newTaskForDate(root.creationDate); }
            }
            AppButton {
                Layout.fillWidth: true
                objectName: "calendarCreateEvent"
                text: "Событие"
                onClicked: { creationMenu.close(); root.editor.newCalendarEvent(root.creationDate, root.creationTime); }
            }
            AppButton { Layout.fillWidth: true; text: "Отмена"; tone: "secondary"; onClicked: creationMenu.close() }
        }
    }
    Controls.Popup {
        id: details
        objectName: "calendarDetails"
        parent: Controls.Overlay.overlay
        modal: true
        focus: true
        width: Math.min(Theme.calendarDetailsWidth, parent ? parent.width - Theme.spacePage - root.safeLeft - root.safeRight : Theme.calendarDetailsWidth)
        height: Math.min(detailsContent.implicitHeight + Theme.spacePage, parent ? parent.height - Theme.spacePage - root.safeTop - root.safeBottom : Theme.desktopHeight)
        x: parent ? (parent.width - width + root.safeLeft - root.safeRight) / 2 : 0
        y: parent ? (parent.height - height + root.safeTop - root.safeBottom) / 2 : 0
        padding: Theme.spaceLarge
        closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside
        onOpened: detailsScroll.forceActiveFocus()
        background: Rectangle { color: Theme.surface; radius: Theme.radiusCard; border.color: Theme.border }
        contentItem: Controls.ScrollView {
            id: detailsScroll
            focus: true
            Keys.onReleased: function(event) {
                if (event.key === Qt.Key_Back || event.key === Qt.Key_Escape) {
                    details.close();
                    event.accepted = true;
                }
            }
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                id: detailsContent
                width: detailsScroll.availableWidth
                spacing: Theme.spaceMedium
                SectionHeader {
                    Layout.fillWidth: true
                    title: root.selectedEntry ? root.selectedEntry.title : ""
                    description: root.selectedEntry ? (root.selectedEntry.dateText || root.selectedEntry.date) + " · " + root.selectedEntry.timeLabel : ""
                }
                Text {
                    Layout.fillWidth: true
                    text: root.selectedEntry ? root.selectedEntry.description : ""
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    visible: root.selectedEntry && root.selectedEntry.kind === "event"
                    text: root.selectedEntry ? "Показано в " + root.calendar.timeZone + (root.selectedEntry.zone ? " · зона встречи " + root.selectedEntry.zone : "")
                        + (root.selectedEntry.exception ? "\nЗаменяет исходную встречу за " + root.selectedEntry.originalDateText : "") : ""
                    color: Theme.secondaryText
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                    wrapMode: Text.Wrap
                }
                AppButton {
                    Layout.fillWidth: true
                    text: "Изменить / перенести"
                    enabled: root.client.plannerActionsEnabled
                    onClicked: {
                        details.close();
                        if (root.selectedEntry.kind === "task")
                            root.editor.editTask(root.selectedEntry.identifier);
                        else
                            root.editor.editOccurrence(root.selectedEntry.identifier, root.selectedEntry.originalDate);
                    }
                }
                AppButton {
                    Layout.fillWidth: true
                    visible: root.selectedEntry && root.selectedEntry.kind === "task"
                    text: root.selectedEntry && root.selectedEntry.done ? "Вернуть в работу" : "Выполнить задачу"
                    enabled: root.client.plannerActionsEnabled
                    onClicked: {
                        root.client.setTaskDone(root.selectedEntry.identifier, !root.selectedEntry.done);
                        details.close();
                    }
                }
                AppButton {
                    Layout.fillWidth: true
                    visible: root.selectedEntry && root.selectedEntry.kind === "event"
                    text: "Отменить…"
                    tone: "danger"
                    enabled: root.client.plannerActionsEnabled
                    onClicked: {
                        details.close();
                        root.editor.editOccurrence(root.selectedEntry.identifier, root.selectedEntry.originalDate, true);
                    }
                }
                AppButton { Layout.fillWidth: true; text: "Закрыть"; tone: "secondary"; onClicked: details.close() }
            }
        }
    }
}
