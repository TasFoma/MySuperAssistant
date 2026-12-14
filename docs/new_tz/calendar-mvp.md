# Календарь и расписание — результат шага

Дата: 2026-11-24. Основание: решение 76 и приложенное задание пользователя.

## Короткий аудит

До изменения Event имел только начало, описание и None/Daily/Weekly/Monthly.
CalendarService вычислял один день/отметки месяца; редактор менял всю серию.
Задачи имели необязательную дату, без времени. Привычки и напоминания имели
свои сервисы/таблицы. SQLite сервера — схема 13, строгий TCP/JSON v1.

Расширен этот путь: одна серия Event с дополнительными правилами, исключениями
и участками; одна дополнительная колонка events.calendar_json. Новых слоёв,
дублирующего планировщика и зависимостей нет. Старые методы v1 сохранены,
новый UI использует calendar.range/calendar.save.

## Реализовано

- День, неделя, месяц, список; переходы по периодам, «Сегодня», текущий день/время.
- Desktop: недельная сетка с дорожками пересечений, закреплёнными заголовками и
  созданием из слота. Mobile: дневной список, компактная неделя, общий редактор.
- Название, начало/окончание, весь день, описание, цветовая категория, IANA-зона;
  проверка интервалов, полуночи и DST; неблокирующее предупреждение пересечений.
- Повторы ежедневно/по выбранным дням недели, интервал, конечная дата; прежний
  ежемесячный повтор сохранён. One/Following/All для изменения и отмены.
- Задачи со сроком показаны из исходной модели без создания событий; фильтры,
  переход к форме и установка/снятие завершённости. Привычки/напоминания сохранены.

### Дейлик → спринт

Пользователь задаёт дату, часы и дни недели самостоятельно. В выбранный четверг
открывает встречу, оставляет «Только это вхождение» и меняет название/часы.
Исключение связано с ID серии и исходной датой. Обычный дейлик на эту дату
подавляется, спринт отображается один раз, остальные даты остаются дейликами.
Повторное сохранение заменяет исключение, перезапуск его не теряет.
Following сохраняет прошлые правила и индивидуальные исключения; All явно
меняет правила всей серии, включая прошлые, сохраняя индивидуальные исключения.

## Проверки

- Windows: конфигурация и сборка windows-debug-local успешны; проверенные EXE
  находятся в `out/build/windows-debug-local/calendar-check/Debug/`.
- CTest: **644/644**, 0 ошибок, полный прогон 407,28 с. В том числе новый календарь,
  прежние формы/привычки/напоминания, спорт, чат, сеть и запуск настоящих приложений.
- Android: android-debug-local собран до Debug APK; AAPT2 подтвердил API 28+,
  target 36, только arm64-v8a, INTERNET, QtActivity и adjustResize (0x10).
  Размер 73,556,114 байт. SHA-256:
  `57EE40A8369A0C37690F9503D067B337251F6031F57270F08C672788C393CD9B`.
- Визуально просмотрены настоящие QML-оболочки: день/неделя/месяц/список, детали,
  форма, прокрутка до сохранения, системные отступы и уменьшенная высота. UI-тесты
  завершаются без QML warnings; Назад закрывает детали и оставляет календарь.

Команды: `cmake --preset windows-debug-local`, `cmake --build --preset windows-debug-local`,
`ctest --test-dir out/build/windows-debug-local -C Debug --output-on-failure`;
`cmake --preset android-debug-local`, `cmake --build --preset android-debug-local`.
Windows проверялся с временным отдельным выходом EXE из-за занятого личным сервером
стандартного файла; опции компиляции и исходники не менялись ради этой изоляции.

Тестовые даты/названия синтетические. Миграция 13→14, запрет без согласия,
откат, перезапуск, вт/чт, спринт, отмены, области изменения, полночь, короткие
месяцы, UTC+7, весенний/осенний DST проверяются на временных базах и локальном TCP.

Рендеры лежат в out/build/windows-debug-local: calendar-desktop-*-mode-*.png,
calendar-mobile-*-mode-*.png, calendar-*-editor.png, calendar-mobile-details.png,
calendar-mobile-editor-keyboard.png и calendar-mobile-editor-bottom.png.
Размеры Desktop 1000/1280/1600×900; Mobile 320/360/412×844 и редактор 320×440.

- [Desktop — неделя](../../out/build/windows-debug-local/calendar-desktop-1000-mode-1.png)
- [Desktop — месяц](../../out/build/windows-debug-local/calendar-desktop-1000-mode-2.png)
- [Mobile — день](../../out/build/windows-debug-local/calendar-mobile-360-mode-0.png)
- [Mobile — детали](../../out/build/windows-debug-local/calendar-mobile-details.png)
- [Mobile — форма и сохранение](../../out/build/windows-debug-local/calendar-mobile-editor-bottom.png)
- [Android Debug APK](../../out/build/android-debug-local/src/apps/mobile/android-build/build/outputs/apk/debug/android-build-debug.apk)


Mobile PNG — настоящая Mobile QML-оболочка под Windows offscreen, не снимок A55.

## Границы и ручная проверка

- Drag-and-drop нет; перенос выполняется обычной формой. У задач пока только дата,
  без назначенного времени. Запись требует соединения с новым сервером.
- Зона просмотра — серверная. Осенний повтор выбирает ранний момент; отдельного
  выбора второго момента нет. Будущий весенний пропуск сдвигается вперёд,
  явно введённый пропущенный момент отклоняется. UTC-границы различают повтор часа.
- Предупреждение пересечений относится к загруженному диапазону. Большие ответы
  ограничены прежним размером кадра; пагинации календаря и контроля версий правок нет.
- Отменённые вхождения скрыты; отдельного журнала отмен и восстановления через UI пока нет.
- Прежний однодневный формат/сводка показывает максимум одно вхождение серии за
  день; новые четыре представления показывают все составные ключи без потери данных.
- Нужна ручная проверка нового APK на A55: IME, Назад в форме/деталях, жесты,
  длинная форма/кнопки после прокрутки, фон, восстановление сети и тот же сценарий
  замены на отдельном тестовом сервере. Доставка напоминаний на Android не расширялась.

У расширенной серии старый event.update отклоняет изменение даты/типа повтора
с инструкцией открыть календарь и выбрать область. Это защищает исходную серию
от полей разрешённой индивидуальной замены в прежней однодневной сводке.
Обычные события без исключений/участков сохраняют прежний контракт полностью.

Реальная пользовательская база не открывалась и не мигрировалась. Работающий
личный сервер из стандартного build-каталога оставлен без остановки; проверочные
бинарники собраны в отдельный calendar-check/Debug через временную локальную
настройку вывода. Локальный пресет восстановлен побайтно; CMake снова настроен
на стандартный Debug. Проверенные бинарники сохранены в calendar-check/Debug;
обычный Debug до остановки занятого сервера и следующей сборки не заменён
проверенной поставкой. Переход личной базы на схему 14 требует отдельного согласия,
копии остановленной БД и явного --upgrade-database. Обычный запуск старую схему
отклонит до её изменения.

## Документация

README, decisions, lessons, architecture, protocol; модули CalendarService,
CalendarModel, CalendarCodec, EventService, SqliteEventRepository, SqliteDatabase,
PlannerEditor, ClientModels, DesktopScreens, MobileScreens, ServerRuntime.
Спортивные документы и перенос старого проекта не изменялись.

## Git — выполняет пользователь

Команды перечисляют только файлы календарного шага. Локальный пресет, out,
пользовательские настройки и базы в список не входят.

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
  tests/infra/src/TcpClientTest.cpp
git commit -m "feat: add recurring calendar and planner views"
git push
```
