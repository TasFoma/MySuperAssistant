# Исправления форм планировщика на Android

Дата: 2026-11-24. Основание: снимки A55 и решение 77.

- Видимые даты задач и событий ДД.ММ.ГГГГ, календарь выбора, ввод цифрами без обязательных точек/дефисов.
  Поддержаны ДДММГГГГ, ДДММ и ДД; пропущенные месяц/год берутся из серверной даты.
  Старый ISO остаётся совместимым вводом и форматом сети.
- Выбор даты начала календарём переносит окончание на ту же разницу дней.
- Из дня месяца/недели, заголовка дня и слота можно открыть выбор «Задачу / Событие».
  Срок задачи подставляется, время слота используется только для события.
- AppComboBox явно задаёт delegate/popup: текст каждого пункта читаем независимо
  от системной Android-палитры. Категория остаётся доступной у неотправленного черновика.
- fieldErrors выделяет конкретные поля и прокручивает к первому. Ошибка пустого
  названия, неверной даты/времени/зоны/количества показывается рядом с полем.
- Неотправленная форма сохраняется в памяти после разрыва и переподключения к тому
  же процессу сервера. Смена endpoint/учётных данных/процесса защищает старые ID.
  Unknown отправленной записи блокирует повтор: автоматической отправки нет.
- Пользователь подтвердил: сервер остался прежним. Поэтому calendar.range/save
  отклоняются с unknown_method. Теперь сообщение объясняет необходимость обновить
  msa_server, а не только «запрос отклонён». Реальная БД не открывалась/не мигрировалась.

## Проверки

Сборки Windows Debug и Android Debug завершились успешно. Новые проверки:
PlannerUsabilityTest и интерактивный CalendarScreensTest. Повторный полный CTest:
**649/649, ошибок нет, 384,00 с**.

Из-за работающего личного msa_server Windows-бинарники проверялись в
`out/build/windows-debug-local/calendar-check/Debug/`. Обычный `Debug/` не заменялся.
После проверок конфигурация возвращена к обычному выходному каталогу, локальный
`CMakeUserPresets.json` восстановлен побайтно. Личный сервер не останавливался.

Рендеры мобильного QML на Windows offscreen (не снимки физического A55):
[календарь выбора](../../out/build/windows-debug-local/planner-ux-date-picker.png),
[ошибка поля](../../out/build/windows-debug-local/planner-ux-field-error.png),
[открытые категории](../../out/build/windows-debug-local/planner-ux-category-options.png).

APK: [android-build-debug.apk](../../out/build/android-debug-local/src/apps/mobile/android-build/build/outputs/apk/debug/android-build-debug.apk).
Размер: 73 878 666 байт. SHA-256:
`E67CD72820A907D8B923F9D4F0DDBB3D56BF79EDA70FD8F781D96C89A4C9CDB0`.
Подпись проверена, сертификат прежний; APK можно установить обновлением поверх
существующего приложения без удаления.

## Ограничения и ручная проверка

После нового APK проверить на A55 выбор даты, ввод без разделителей, категорию,
пункты повторения, фон/возврат во время неотправленной формы и ошибки полей.
Проверка системного завершения процесса не заменяется фоновым переподключением:
постоянное хранение черновиков пока не добавлено. Старый сервер требует отдельного
обновления и согласия на миграцию существующей БД; это не выполнено автоматически.

Документы: README, architecture, protocol, decisions, lessons, PlannerEditor,
CalendarModel, ClientModels и этот отчёт. Протокол/схема данных не менялись в данном
исправлении.

## Git — выполняет пользователь

Список включает предыдущий календарный шаг, если он ещё не был зафиксирован;
повторное указание уже зафиксированных файлов без новых правок безопасно.

```powershell
git add README.md docs/architecture.md docs/decisions.md `
  docs/lessons.md docs/protocol.md docs/modules/CalendarService.md `
  docs/modules/CalendarModel.md docs/modules/CalendarCodec.md docs/modules/EventService.md `
  docs/modules/SqliteEventRepository.md docs/modules/SqliteDatabase.md docs/modules/PlannerEditor.md `
  docs/modules/ClientModels.md docs/modules/DesktopScreens.md docs/modules/MobileScreens.md `
  docs/modules/ServerRuntime.md docs/new_tz/calendar-mvp.md src/core/CMakeLists.txt `
  src/core/include/msa/core/Event.h src/core/include/msa/core/CalendarService.h src/core/include/msa/core/EventService.h `
  src/core/include/msa/core/ClientData.h src/core/include/msa/core/ClientPlannerAction.h src/core/src/Event.cpp `
  src/core/src/CalendarService.cpp src/core/src/EventService.cpp src/infra/CMakeLists.txt `
  src/infra/include/msa/infra/CalendarCodec.h src/infra/include/msa/infra/SqliteDatabase.h src/infra/src/CalendarCodec.cpp `
  src/infra/src/SqliteDatabase.cpp src/infra/src/SqliteSchema.cpp src/infra/src/SqliteEventRepository.cpp `
  src/infra/src/ClientProtocol.cpp src/infra/src/ClientPlannerProtocol.cpp src/infra/src/ProtocolCodec.cpp `
  src/infra/src/TcpClient.cpp src/ui/common/CMakeLists.txt src/ui/common/Model/include/msa/ui/CalendarModel.h `
  src/ui/common/Model/include/msa/ui/ClientModels.h src/ui/common/Model/include/msa/ui/PlannerEditor.h src/ui/common/Model/src/CalendarModel.cpp `
  src/ui/common/Model/src/ClientModels.cpp src/ui/common/Model/src/PlannerEditor.cpp src/ui/common/UI/CalendarPanel.qml `
  src/ui/common/UI/CalendarTimeline.qml src/ui/common/UI/CalendarEntry.qml src/ui/common/UI/PlannerFormDialog.qml `
  src/ui/common/UI/Theme.qml src/ui/desktop/UI/PlansScreen.qml src/ui/mobile/UI/MobilePlansScreen.qml `
  src/ui/mobile/UI/MobileShell.qml src/apps/server/include/msa/server/ServerSettings.h src/apps/server/src/ServerRuntime.cpp `
  src/apps/server/src/main.cpp tests/core/CMakeLists.txt tests/core/src/RecurringCalendarTest.cpp `
  tests/infra/CMakeLists.txt tests/infra/src/CalendarPersistenceTest.cpp tests/infra/src/CalendarScreensTest.cpp `
  tests/infra/src/ServerRuntimeTest.cpp tests/infra/src/SqliteNavigationRepositoryTest.cpp tests/infra/src/SqliteReminderRepositoryTest.cpp `
  tests/infra/src/TcpClientTest.cpp src/ui/common/Model/include/msa/ui/PlannerDate.h src/ui/common/Model/src/PlannerDate.cpp `
  src/ui/common/Model/include/msa/ui/DatePickerModel.h src/ui/common/Model/src/DatePickerModel.cpp src/ui/common/UI/AppComboBox.qml `
  src/ui/common/UI/DatePickerPopup.qml tests/infra/src/PlannerUsabilityTest.cpp src/apps/common/src/ClientController.cpp `
  docs/new_tz/planner-ux-fixes.md src/ui/common/Model/src/ClientListModel.cpp
git commit -m "fix: improve planner forms and date entry"
git push
```
