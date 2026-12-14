import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Layouts
import Msa.Ui.Common 1.0

Item {
    id: root
    required property var calendar
    required property var client
    required property var editor
    signal detailsRequested(var entry)
    signal createRequested(string date, string time)
    readonly property real dayWidth: (width - Theme.calendarTimeGutter) / (calendar.mode === 0 ? 1 : Theme.calendarColumns)
    readonly property int allDayRows: {
        let maximum = 0;
        for (const day of calendar.days)
            maximum = Math.max(maximum, day.untimed.length);
        return Math.min(Theme.calendarMaximumHeaderRows, maximum);
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.calendarAllDayOffset + root.allDayRows * (Theme.controlHeight + Theme.spaceTiny) + Theme.spaceTiny
            Repeater {
                model: root.calendar.mode < 2 ? root.calendar.days : []
                Item {
                    id: headerDay
                    required property var modelData
                    required property int index
                    x: Theme.calendarTimeGutter + index * root.dayWidth
                    width: root.dayWidth
                    height: parent.height
                    Rectangle {
                        anchors.fill: parent
                        color: headerDay.modelData.today ? Theme.calendarTodaySurface : Theme.surface
                        border.color: Theme.surfaceBorder
                    }
                    Text {
                        y: Theme.spaceSmall
                        width: parent.width
                        text: headerDay.modelData.weekday + "  " + headerDay.modelData.label
                        horizontalAlignment: Text.AlignHCenter
                        color: headerDay.modelData.today ? Theme.accent : Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        font.weight: Theme.fontWeightStrong
                    }
                    MouseArea {
                        width: parent.width
                        height: Theme.calendarAllDayOffset
                        onClicked: root.createRequested(headerDay.modelData.date, "")
                    }
                    Controls.ScrollView {
                        id: allDayScroll
                        x: Theme.spaceTiny
                        y: Theme.calendarAllDayOffset
                        width: parent.width - Theme.spaceSmall
                        height: parent.height - y - Theme.spaceTiny
                        visible: root.allDayRows > 0
                        contentWidth: availableWidth
                        clip: true
                        Column {
                            width: allDayScroll.availableWidth
                            spacing: Theme.spaceTiny
                            Repeater {
                                model: headerDay.modelData.untimed
                                CalendarEntry {
                                    required property var modelData
                                    width: parent.width
                                    dense: true
                                    entry: modelData
                                    onClicked: root.detailsRequested(entry)
                                }
                            }
                        }
                    }
                }
            }
        }
        Controls.ScrollView {
            id: timelineScroll
            objectName: "calendarTimeline"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            function positionTime() {
                if (!root.visible || !contentItem)
                    return;
                const minute = Math.max(0, root.calendar.currentMinute - Theme.calendarVisibleLeadMinutes);
                contentItem.contentY = Math.min(minute / Theme.calendarDayMinutes * timeline.height,
                    Math.max(0, timeline.height - availableHeight));
            }
            onVisibleChanged: Qt.callLater(positionTime)
            onHeightChanged: Qt.callLater(positionTime)
            Component.onCompleted: Qt.callLater(positionTime)
            Connections {
                target: root
                function onVisibleChanged() { Qt.callLater(timelineScroll.positionTime); }
            }
            Item {
                id: timeline
                width: timelineScroll.availableWidth
                height: Theme.calendarHourHeight * Theme.calendarHours
                Repeater {
                    model: root.calendar.mode < 2 ? root.calendar.days : []
                    Item {
                        id: dayColumn
                        required property var modelData
                        required property int index
                        x: Theme.calendarTimeGutter + index * root.dayWidth
                        width: root.dayWidth
                        height: timeline.height
                        Rectangle {
                            anchors.fill: parent
                            color: dayColumn.modelData.today ? Theme.calendarTodaySurface : Theme.background
                            border.width: Theme.borderWidth
                            border.color: Theme.surfaceBorder
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: root.client.serverActionsEnabled
                            onClicked: function(mouse) {
                                root.createRequested(dayColumn.modelData.date, root.calendar.slotTime(mouse.y / height));
                            }
                        }
                        Rectangle {
                            visible: dayColumn.modelData.today
                            y: root.calendar.currentMinute / Theme.calendarDayMinutes * timeline.height
                            width: parent.width
                            height: Theme.focusWidth
                            color: Theme.danger
                            z: 2
                        }
                    }
                }
                Repeater {
                    model: Theme.calendarHours
                    Item {
                        required property int index
                        y: index * Theme.calendarHourHeight
                        width: timeline.width
                        height: Theme.borderWidth
                        Rectangle {
                            x: Theme.calendarTimeGutter
                            width: parent.width - x
                            height: parent.height
                            color: Theme.surfaceBorder
                        }
                        Text {
                            width: Theme.calendarTimeGutter - Theme.spaceSmall
                            text: (index < 10 ? "0" : "") + index + ":00"
                            color: Theme.secondaryText
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                            horizontalAlignment: Text.AlignRight
                        }
                    }
                }
                Repeater {
                    model: root.calendar.mode < 2 ? root.calendar.blocks : []
                    CalendarEntry {
                        required property var modelData
                        x: Theme.calendarTimeGutter + (modelData.dayIndex + modelData.lane / modelData.lanes) * root.dayWidth + Theme.spaceTiny
                        y: modelData.minute / Theme.calendarDayMinutes * timeline.height
                        width: root.dayWidth / modelData.lanes - Theme.spaceSmall
                        height: Math.max(Theme.calendarMinimumBlockHeight, modelData.minutes / Theme.calendarDayMinutes * timeline.height - Theme.spaceTiny)
                        dense: true
                        entry: modelData
                        onClicked: root.detailsRequested(entry)
                    }
                }
            }
        }
    }
}
