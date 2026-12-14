pragma Singleton
import QtQuick

QtObject {
    readonly property color background: "#14141c"
    readonly property color surface: "#20202c"
    readonly property color raised: "#2a2a38"
    readonly property color hover: "#323243"
    readonly property color pressed: "#3b3b50"
    readonly property color border: "#555369"
    readonly property color surfaceBorder: "#30303f"
    readonly property color focusBorder: "#edebf4"
    readonly property color text: "#edebf4"
    readonly property color secondaryText: "#a5a2b3"
    readonly property color disabledText: "#9d9aab"
    readonly property color disabledSurface: "#242431"
    readonly property color accent: "#b39bff"
    readonly property color accentHover: "#c8b8ff"
    readonly property color accentPressed: "#a28be9"
    readonly property color accentText: "#20172f"
    readonly property color progressAccent: "#35c9e8"
    readonly property color userBubble: "#302a43"
    readonly property color danger: "#f2a6b0"
    readonly property color dangerSurface: "#382a34"
    readonly property color success: "#56bda2"
    readonly property color warning: "#ead09b"
    readonly property string fontFamily: Qt.application.font.family
    property real textScale: 1.0
    readonly property int fontSmall: Math.round(12 * textScale)
    readonly property int fontBody: Math.round(15 * textScale)
    readonly property int fontTitle: Math.round(20 * textScale)
    readonly property int fontHeading: Math.round(26 * textScale)
    readonly property int fontWeightStrong: Font.DemiBold
    readonly property int spaceTiny: 4
    readonly property int spaceSmall: 8
    readonly property int spaceMedium: 12
    readonly property int spaceLarge: 16
    readonly property int spaceSection: 24
    readonly property int spacePage: 32
    readonly property int radiusControl: 12
    readonly property int radiusCard: 16
    readonly property int borderWidth: 1
    readonly property int focusWidth: 2
    readonly property int dropdownMaximumHeight: 320
    readonly property int controlHeight: 48
    readonly property int multilineHeight: 112
    readonly property int indicatorSize: 22
    readonly property int statusDotSize: 8
    readonly property int progressHeight: 6
    readonly property int shortMotion: 140
    readonly property int inputWidth: 260
    readonly property int cardWidth: 380
    readonly property int desktopWidth: 1200
    readonly property int formWidth: 600
    readonly property int desktopHeight: 800
    readonly property int desktopMinimumWidth: 1000
    readonly property int desktopMinimumHeight: 720
    readonly property int navigationWidth: 220
    readonly property int iconSize: 20
    readonly property int miniPlayerHeight: 72
    readonly property int miniVolumeWidth: 100
    readonly property int musicVolumeWidth: 160
    readonly property int chatMinimumHeight: 480
    readonly property int conversationWidth: 228
    readonly property int bottomNavigationHeight: 64
    readonly property int mobileChatMinimumHeight: 352
    readonly property int mobileWidth: 390
    readonly property int mobileHeight: 844
    readonly property int mobileMinimumWidth: 320
    readonly property int sportChartHeight: 200
    readonly property int sportChartPointSize: 12
    readonly property int sportChartAxisWidth: 48
    readonly property var calendarCategoryColors: [accent, progressAccent, success, warning]
    readonly property var calendarCategorySurfaces: ["#302a43", "#20333c", "#233832", "#383328"]
    readonly property color calendarTodaySurface: "#1d1b29"
    readonly property real calendarOtherMonthOpacity: 0.55
    readonly property int calendarEntryHeight: 76
    readonly property int calendarTimeGutter: 56
    readonly property int calendarHourHeight: 48
    readonly property int calendarMaximumHeaderRows: 2
    readonly property int calendarMonthRows: 6
    readonly property int calendarWeekLabelHeight: 20
    readonly property int calendarMonthMinimumCellHeight: 48
    readonly property int calendarMonthRichCellHeight: 86
    readonly property int calendarVisibleLeadMinutes: 120
    readonly property int calendarAllDayOffset: 38
    readonly property int calendarMinimumBlockHeight: 30
    readonly property int calendarDetailsWidth: 480
    readonly property int calendarCompactFilterWidth: 148
    readonly property int calendarFilterWidth: 190
    readonly property int calendarFilterHeight: 40
    readonly property int calendarHours: 24
    readonly property int calendarDayMinutes: 1440
    readonly property int calendarColumns: 7
}

