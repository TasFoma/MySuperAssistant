add_library(msa_ui_common STATIC
    Model/include/msa/ui/PlannerDate.h
    Model/src/PlannerDate.cpp
    Model/include/msa/ui/DatePickerModel.h
    Model/src/DatePickerModel.cpp
    Model/include/msa/ui/CalendarModel.h
    Model/src/CalendarModel.cpp
    Model/include/msa/ui/SportWorkoutEditor.h
    Model/src/SportWorkoutEditor.cpp
    Model/include/msa/ui/SportFormData.h
    Model/src/SportFormData.cpp
    Model/include/msa/ui/SportProgramEditor.h
    Model/src/SportProgramEditor.cpp
    Model/include/msa/ui/SportJournalModel.h
    Model/src/SportJournalModel.cpp
    Model/include/msa/ui/SportLibraryModel.h
    Model/src/SportLibraryModel.cpp
    Model/include/msa/ui/PlannerEditor.h
    Model/src/PlannerEditor.cpp
    Model/include/msa/ui/ClientSettingsModel.h
    Model/src/ClientSettingsModel.cpp
    Model/include/msa/ui/AudioDevicesModel.h
    Model/src/AudioDevicesModel.cpp
    Model/include/msa/ui/VoiceModel.h
    Model/src/VoiceModel.cpp
    Model/include/msa/ui/MusicModel.h
    Model/src/MusicModel.cpp
    Model/include/msa/ui/ClientListModel.h
    Model/include/msa/ui/ClientModels.h
    Model/src/ClientListModel.cpp
    Model/src/ClientModels.cpp
)

target_compile_features(msa_ui_common PUBLIC cxx_std_20)
target_include_directories(msa_ui_common PUBLIC Model/include)
target_link_libraries(msa_ui_common PUBLIC msa_core Qt6::Quick)
msa_apply_warnings(msa_ui_common)

set(msaCommonQmlFiles
    UI/AppComboBox.qml
    UI/DatePickerPopup.qml
    UI/CalendarTimeline.qml
    UI/CalendarPanel.qml
    UI/CalendarEntry.qml
    UI/SportWorkoutPanel.qml
    UI/SportResultsPanel.qml
    UI/SportSeriesChart.qml
    UI/SportFormField.qml
    UI/SportProgramPanel.qml
    UI/SportProgramsList.qml
    UI/SportBlueprints.qml
    UI/SportFilterBox.qml
    UI/SportLibraryPanel.qml
    UI/PlannerFormDialog.qml
    UI/PlannerQueuePanel.qml
    UI/MusicPanel.qml
    UI/Theme.qml
    UI/DetailsCard.qml
    UI/RecordActions.qml
    UI/AppBottomNavigation.qml
    UI/AppIcon.qml
    UI/AppButton.qml
    UI/AppTextField.qml
    UI/AppTextArea.qml
    UI/Utils/SurfaceCard.qml
    UI/Utils/SectionHeader.qml
    UI/TaskRow.qml
    UI/MessageBubble.qml
    UI/HabitProgress.qml
    UI/ConnectionBanner.qml
    UI/EmptyState.qml
    UI/ErrorBanner.qml
)
foreach(qmlFile IN LISTS msaCommonQmlFiles)
    get_filename_component(qmlName "${qmlFile}" NAME)
    set_source_files_properties("${qmlFile}" PROPERTIES QT_RESOURCE_ALIAS "${qmlName}")
endforeach()
set_source_files_properties(UI/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(msa_ui_common
    URI Msa.Ui.Common
    VERSION 1.0
    CLASS_NAME MsaUiCommonPlugin
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Msa/Ui/Common"
    QML_FILES ${msaCommonQmlFiles}
)
