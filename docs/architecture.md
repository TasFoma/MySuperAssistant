# Архитектура

## Текущее состояние

Слои core/infra/ui собраны отдельными статическими библиотеками. Сервер работает
без окна через QCoreApplication; desktop открывает DesktopWindow через
QQmlApplicationEngine; mobile открывает MobileWindow с MobileRuntime.
Правила сборки сервера — решение 49, ручного применения параметров клиента — 56.
Библиотека [мобильных экранов](modules/MobileScreens.md) подключена через
[MobileRuntime](modules/MobileRuntime.md) в apps/mobile: MobileState и Msa.Ui.Mobile
зависят от ui/common и core.
PlannerEditor/PlannerFormDialog и ClientSettingsModel общие для обоих клиентов;
DesktopState сохраняет прежний контракт через композицию.

Размещение для личного использования согласовано решением 62: msa_server,
SQLite и llama-server работают на рабочем ноутбуке. Домашний ноутбук и телефон
подключаются к msa_server через Tailscale; сервер обращается к Ламе локально.
Рабочий ноутбук должен быть включён. Начальные личные параметры подготовлены
для первого запуска. Согласованы начальные лимиты 12000 символов
и 1024 токена ответа после проверки /props; реальная нагрузка не измерялась.
Режим services: null отключает внешние сервисы, сохраняя чат и планировщик
(решение 63). При объекте services прежние адреса и проверки обязательны.
Для рабочего ноутбука без репозитория подготовлен личный Debug ZIP через
PrepareServerPackage.ps1; запуск на целевой машине ещё не подтверждён.

Для mobile согласованы Android 9+ (API 28), arm64-v8a и отсутствие эмулятора
(решение 59). Общие Android-пресеты используют Ninja, личные пресеты указывают
toolchain Qt 6.10.3 Android и пути SDK/NDK/JDK. SDK 36 и NDK 27.2.12479018
установлены; подключение Samsung A55 через ADB подтверждено. Android Debug
собран до APK; AAPT2 подтвердил минимум API 28 и единственный ABI arm64-v8a.
Release-сборка пока не проверена. Запуск и навигация проверены на A55.
Добавленные окно и MobileRuntime проверены на Windows и включены в Android Debug
APK, пересобранный 2026-11-22 с оболочкой 1C. AAPT2 подтвердил minSdkVersion=28,
targetSdkVersion=36, arm64-v8a и разрешение INTERNET. Пользователь подтвердил
установку APK на A55 (ADB Success); 2026-11-22 через ADB также проверены запуск,
клавиатура, навигация и Назад. Подключение A55 к временному серверу проверено
через USB reverse: четыре формы сохраняют записи, ошибка модели не дублирует
сообщение при явном повторе, обрыв сохраняет последние данные.
Это не проверка личного сервера, Tailscale или качества настоящей Ламы.
Отдельно подтверждено подключение обычного профиля A55 к личному msa_server
через Tailscale и сохранение сообщения. Для ответа чата нужен также llama-server;
на момент проверки он не был запущен на настроенном 127.0.0.1:8080.
Android-шаблон apps/mobile задаёт adjustResize для IME, не меняя слои приложения.

core содержит типы и сервисы планировщика, чата, ментора, памяти, дневника,
контекста LLM и навигации. Он не использует Qt, файлы или сеть; исключение из
stdlib — приватная вычислительная зависимость PCRE2 (решение 11).
infra реализует SQLite-репозитории, HTTP-адаптеры, JSON-кодек и TCP-транспорт.
В режиме services: null связка apps/server создаёт только HTTP-адаптер Ламы;
геокодер, маршруты, погода и поиск отвечают отказом без сетевых обращений.
Для отключённого геокодера применяется отдельный ключ кэша: ранее сохранённые
ответы включённого поставщика не используются вместо отказа.
TcpClient предоставляет асинхронные клиентские сессии, начальную загрузку и
ограниченный цикл восстановления (решение 50). ClientProtocol в infra разбирает
вложенные результаты в ClientData из core; ClientModels/ClientListModel в ui/common
показывают эти типы через Qt-свойства и роли. ClientController в apps/common
соединяет модели с транспортом обоих клиентов (решения 51, 61), цель msa_client_support.
Проверяемая цель msa_desktop_support
принадлежит приложению. DesktopRuntime владеет моделями, постоянными настройками,
локальным плеером и заменяемой сетевой сессией; main передаёт модели QML-окну.
apps/server связывает их в ServerRuntime; msa_server_support — проверяемая
библиотека той же связки приложения, не новый архитектурный слой.

Локальная музыка отделена от сетевой сессии (решение 55). MusicPlaylist в core
управляет перемешанной очередью и пределом ошибок. msa_infra_audio содержит
Qt Multimedia, фоновый сканер и отдельный JSON параметров; сервер эту библиотеку
не линкует. MusicModel/MusicPanel в ui/common получают снимки core; MusicController
в apps/desktop соединяет модель и LocalMusicPlayer. DesktopState владеет моделью,
DesktopShell показывает компактный MusicPanel снизу во всех шести разделах.
Полный режим той же панели находится на MusicScreen; обе панели используют одну
MusicModel. AudioOutputSelector переиспользуется в музыке и настройках. При запуске восстанавливается
папка без воспроизведения, auto_connect управляет только сетью.

Голосовой ввод ПК отделён от сети по решению 57. SpeechRecognizer в core объявляет
асинхронные действия/события. ProcessSpeechRecognizer из msa_infra_voice управляет
служебным C++-процессом через QLocalSocket; msa_voice_worker захватывает PCM и
использует Vosk 0.3.45 через msa_infra_vosk. DLL линкует только worker. VoiceModel
в ui/common хранит состояние и черновик, VoiceController в apps связывает объекты
и отдельный JSON папки модели. Первый запуск распознавателя — по кнопке; текст
добавляется в черновик и отправляется отдельно. SpeechSynthesizer в core и
QtSpeechSynthesizer в infra обеспечивают локальную озвучку по кнопке сообщения;
SpeechController соединяет их с VoiceModel и исключает одновременную диктовку.
Движок Qt TextToSpeech создаётся при первой озвучке, автоматического чтения нет.

AudioDevices из msa_infra_audio перечисляет входы/выходы и атомарно сохраняет
выбор в audio.settings.json. AudioDevicesModel в ui/common показывает каталог;
AudioDevicesController в apps применяет его к микрофону Vosk, музыке и озвучке.
Системный вариант следует устройству по умолчанию, явный ID не заменяется молча
при исчезновении. Платформенная фабрика движка озвучки Windows находится в
infra/platform/windows. SpeechRecognizer передаёт пиковый уровень PCM, а пустой
результат сопровождается диагностикой. UI по-прежнему не зависит от infra.

«Сохранить» записывает настройки, «Подключиться» и ConnectionBanner запускают
цикл с последним сохранённым endpoint. Runtime завершает старые запросы до
уничтожения контроллера; ожидавшая запись получает unknown и не повторяется.
Смена host/port/token очищает ID, списки и кэш прежнего сервера; обычное
переподключение сохраняет последние данные. Закрытие последнего окна завершает
цикл Qt, сеть и аудио; режима трея нет. Подробности — [DesktopRuntime](modules/DesktopRuntime.md).

Схема SQLite версии 13: чаты/сообщения, профиль с источниками/версиями/тегами,
задачи, серии событий, напоминания, привычки и журнал, дневник, даты приветствия
и опроса, ожидание ответа, отметки предупреждений, история маршрутов и кэш мест.
server_state хранит постоянный ID основного чата. Начинаем с пустой базы без
импорта. Все репозитории используют одно соединение в потоке владельца.

Каждый адресованный запрос создаёт ChatService с явным chat_id, не изменяя
старую chat_selection. User сохраняется перед LLM; профиль, дневник, Assistant
и закрытие ожидания — одной транзакцией после ответа. Успешная текстовая команда
сохраняет изменения, User и подтверждение одной транзакцией. Сеть выполняется
до неё; PreparedRoute отделяет расчёт от записи истории команды.

NetworkServices владеет постоянным рабочим потоком и HTTP-адаптерами. Во время
ожидания результата локальный цикл событий владельца допускает чтение и таймер
сроков; повторные изменяющие/сетевые операции получают busy. SQLite никогда не
передаётся рабочему потоку. Приветствие/опрос откладываются до окончания операции,
напоминания/предупреждения продолжают проверяться. События публикуются после commit.
Приветствие и опрос адресованы основному чату, экран клиента не переключается.

Настройки — строгий JSON через --config, относительный путь БД — от файла
настроек. Личные значения отсутствуют в коде. Реальные модели/сервисы и качество
ментора/памяти ещё предстоит проверить. Сетевые тесты используют локальный HTTP
и TCP, файловые тесты — временные базы. Подробности — [ServerRuntime](modules/ServerRuntime.md).

На Windows цель msa_desktop после сборки запускает windeployqt из выбранного
Qt-кита. В каталог EXE копируются библиотеки Qt, платформенные и прочие плагины,
импорты QML и Qt-зависимости msa_voice_worker; явно включён драйвер SQLite для
общего каталога с сервером и тестами. Клиент запускается без Qt в PATH;
runtime компилятора не упаковывается, Debug предназначен для среды разработки.

Навигация Desktop задана именованными Page в DesktopState: Сегодня, Планы,
Тренировки, Музыка, Ассистент, Настройки (решение 65). Внутри планов независимый
PlanSection: задачи, календарь, привычки, напоминания. Новых слоёв/маршрутизатора
нет; экраны остаются созданными при переключении. TodayScreen показывает местную
дату и переход к планам, WorkoutsScreen — офлайн-библиотеку спорта через
общую модель и SportController. Предметные правила остаются в core. MobileState использует Page «Сегодня / Планы /
Спорт / Ещё», вложенные MoreSection «Меню / Ассистент / Настройки» и PlanSection
для четырёх разделов планов (решение 66). Общий AppBottomNavigation отображает
описания разделов, не хранит маршруты. Черновик остаётся в MobileState,
подтверждение его потери в форме — в общем PlannerEditor.

## Организация исходников

По решению 54 заголовки и реализации разделены во всём собственном C++-коде:
include содержит `.h`, соседний src — `.cpp`. В приложениях заголовки доступны
через `include/msa/desktop/`, `include/msa/mobile/`, `include/msa/client/` или
`include/msa/server/`, но не через каталог src.
Внутренние заголовки core находятся в `include/msa/core/detail/` и не являются
публичным контрактом. Тестовые помощники имеют свои include и src внутри набора.

В ui/common, ui/desktop и ui/mobile C++-модели находятся в `Model/include/msa/ui/` и
`Model/src/`, QML — в `UI/`. SurfaceCard и SectionHeader находятся в
`ui/common/UI/Utils/` как общие элементы вёрстки. UI/Model — организационное
разделение внутри существующих CMake-целей; новый слой или зависимость не добавлены.
Логические QML URI, имена типов и пути ресурсов сохранены через QT_RESOURCE_ALIAS.
Полные правила группировки и стиля — в [AGENTS.md](../AGENTS.md).

## Слои и зависимости

```mermaid
flowchart TD
    server[msa_server] --> support[msa_server_support: связка apps/server]
    support --> infra[msa_infra: SQLite, HTTP, TCP]
    support --> core[msa_core]
    desktop[msa_desktop] --> desktopUI[msa_ui_desktop: экраны и DesktopState]
    desktop --> desktopSupport[msa_desktop_support: связка клиента]
    desktop --> desktopPlugin[msa_ui_desktopplugin: Msa.Ui.Desktop]
    desktopSupport --> common[msa_ui_common: C++ модели и QML]
    desktop --> plugin[msa_ui_commonplugin: Msa.Ui.Common]
    mobile --> plugin
    plugin --> common
    desktopSupport --> infra
    desktopSupport --> clientSupport[msa_client_support: ClientController и SportController в apps/common]
    clientSupport --> common
    clientSupport --> infra
    clientSupport --> core
    desktopSupport --> audio[msa_infra_audio: локальная музыка]
    desktopSupport --> voice[msa_infra_voice: процессы, речь и настройки]
    voice --> core
    voice --> network
    voice --> speech[Qt6::TextToSpeech]
    voice --> multimedia
    voice -. QLocalSocket .-> voiceWorker[msa_voice_worker]
    voiceWorker --> voice
    voiceWorker --> voskAdapter[msa_infra_vosk]
    voskAdapter --> multimedia
    voskAdapter --> vosk[Vosk 0.3.45 C API]
    audio --> core
    audio --> multimedia[Qt6::Multimedia]
    desktopSupport --> core
    desktopSupport --> desktopUI
    desktop --> gui[Qt6::Gui]
    mobile[msa_mobile] --> mobileUI[msa_ui_mobile: экраны и MobileState]
    mobile --> mobileSupport[msa_mobile_support: MobileRuntime]
    mobileSupport --> mobileUI
    mobileSupport --> clientSupport
    mobile --> mobilePlugin[msa_ui_mobileplugin: Msa.Ui.Mobile]
    mobilePlugin --> mobileUI
    mobile --> common
    mobile --> infra
    mobile --> core
    mobile --> gui
    desktopUI --> common
    desktopUI --> quick[Qt6::Quick]
    mobileUI --> common
    mobileUI --> quick
    common --> core
    common --> quick
    infra --> core
    infra --> sql[Qt6::Sql]
    infra --> network[Qt6::Network]
    core --> pcre[PCRE2]
    coreTests[msa_core_tests] --> core
    infraTests[msa_infra_tests] --> support
    infraTests --> infra
    infraTests --> desktopSupport
    uiTests[msa_ui_tests: offscreen] --> plugin
    uiTests --> desktopPlugin
    uiTests --> mobilePlugin
    uiTests --> desktopSupport
    desktopPlugin --> desktopUI
    infraTests -. QProcess .-> server
    uiTests -. QProcess .-> server
    uiTests -. QProcess offscreen .-> desktop
```

UI зависит только от core и Qt Quick; прямой связи с infra нет. Qt ищется один
раз в корневом CMake и нужен для конфигурации всего проекта. Сервер получает
Qt Core/Sql/Network транзитивно через infra. Библиотеки общего и мобильного UI
собираются на обеих платформах; при ANDROID подключается приложение mobile,
иначе — сервер, desktop и тесты, включая мобильные экраны. Все цели требуют C++20.
Общий модуль Msa.Ui.Common создаётся через qt_add_qml_module; статический плагин
линкуется и импортируется в desktop/mobile. Theme.qml хранит визуальные токены,
компоненты отображают свойства и испускают пользовательские действия.
Тестовая галерея отделена от [экранов ПК](modules/DesktopScreens.md):
общая библиотека описана в [CommonQml](modules/CommonQml.md).

## Поток данных сервера

```mermaid
sequenceDiagram
    participant Client as TCP-клиент
    participant Transport as infra::TcpServer
    participant Runtime as apps/server, владелец SQLite
    participant Worker as HTTP-поток
    participant DB as SQLite
    Client->>Transport: auth, затем chat.send с chat_id
    Transport->>Runtime: requestReceived, отложенное выполнение
    Runtime->>DB: сохранить User
    Runtime->>Worker: копия готового запроса LLM
    Note over Runtime,Worker: чтение и проверки сроков продолжаются
    Worker-->>Runtime: полный ответ либо ошибка
    Runtime->>DB: транзакция ответа, профиля, дневника и ожидания
    Runtime->>Transport: sendResponse и события после commit
    Transport-->>Client: результат исходной сессии
```

## Модули

Заготовки P1/P3 без назначенной дозировки: составы, ссылки и независимые неполные копии —
`src/core/include/msa/core/SportProgramBlueprint.h`,
[описание](modules/SportPrograms.md).

Локальный сценарий спорта: формы программ/занятий и представление истории/динамики —
`src/ui/common/Model/include/msa/ui/SportJournalModel.h`,
[описание](modules/SportJournal.md).

Офлайн-библиотека спорта: общий браузер/карточки, модель и локальная связка —
`src/ui/common/Model/include/msa/ui/SportLibraryModel.h`,
[описание](modules/SportLibrary.md).

Локальное хранилище спорта: отдельная клиентская SQLite, редакции, checkpoint
и предпочтения — `src/infra/include/msa/infra/SqliteSportStore.h`,
[описание](modules/SportStorage.md).

Спортивная модель core: нагрузка, условия, план/факт, таймер, редакции и проекция
прогресса — `src/core/include/msa/core/Sport*.h`, [описание](modules/SportCore.md).

| Модуль | Что есть сейчас | Путь |
| --- | --- | --- |
| ClientData | Структуры снимка, коллекций, страниц, чтений и действий без Qt | `src/core/include/msa/core/ClientData.h` |
| ClientProtocol | Строгий JSON-разбор вложенных результатов чтения и кодирование типизированных действий | `src/infra/include/msa/infra/ClientProtocol.h`, `src/infra/src/ClientProtocol.cpp` |
| ClientListModel и ClientModels | Общие QML-модели, локальный выбор, страницы и последние данные без связи | `src/ui/common/Model/include/msa/ui/ClientListModel.h`, `ClientModels.h`, `src/ui/common/Model/src/` |
| ClientController | Общая связка транспорта и моделей, обновление данных без повторов записи | `src/apps/common/include/msa/client/ClientController.h`, `src/apps/common/src/ClientController.cpp` |
| TcpClient | Асинхронные auth/get_all, ответы/события и максимум пять попыток восстановления | `src/infra/include/msa/infra/TcpClient.h`, `src/infra/src/TcpClient.cpp` |
| ProtocolTestClient и ServerProcessTest | Независимый TCP/JSON-клиент, запуск настоящего сервера и восстановление после обрывов | `tests/infra/include/ProtocolTestClient.h`, `tests/infra/src/` |
| ServerRuntime | Обработчики протокола, репозитории, транзакции команд и проверки сроков | `src/apps/server/include/msa/server/ServerRuntime.h`, `src/apps/server/src/ServerRuntime.cpp` |
| NetworkServices | Постоянный HTTP-поток без SQLite и защищённое ожидание результата | `src/apps/server/include/msa/server/NetworkServices.h`, `src/apps/server/src/NetworkServices.cpp` |
| ServerSettings | Строгий JSON и относительный путь БД от настроек | `src/apps/server/include/msa/server/ServerSettings.h`, `src/apps/server/src/ServerSettings.cpp` |
| WebSearchProvider | Явная фраза и до трёх типизированных материалов, без доступа к памяти чата | `src/core/include/msa/core/WebSearchProvider.h`, `src/core/src/WebSearchProvider.cpp` |
| SearxngSearchProvider | Один GET SearXNG, разбор JSON и ошибки без скрытого ответа LLM | `src/infra/include/msa/infra/SearxngSearchProvider.h`, `src/infra/src/SearxngSearchProvider.cpp` |
| FakeWebSearchProvider | Заданная выдача и снимки только поисковых фраз без сети | `tests/core/include/FakeWebSearchProvider.h`, `tests/core/src/FakeWebSearchProvider.cpp` |
| RouteHistoryRepository | Полные расчёты маршрутов с прогнозами и признаком приблизительной оценки | `src/core/include/msa/core/RouteHistoryRepository.h` |
| RouteHistoryService | Запись, последние пять и отдельная статистика расчётов | `src/core/include/msa/core/RouteHistoryService.h`, `src/core/src/RouteHistoryService.cpp` |
| GeocodingCacheRepository | Упорядоченные снимки кандидатов по поставщику и запросу | `src/core/include/msa/core/GeocodingCacheRepository.h` |
| CachedGeocoder | Кэш кандидатов с TTL семь дней / час и явными часами | `src/core/include/msa/core/CachedGeocoder.h`, `src/core/src/CachedGeocoder.cpp` |
| PlaceReminderLocationService | Предложение адресов и подтверждение фиксированной точки | `src/core/include/msa/core/PlaceReminderLocationService.h`, `src/core/src/PlaceReminderLocationService.cpp` |
| SqliteRouteHistoryRepository | Постоянная история расчётов, миграция 12 | `src/infra/include/msa/infra/SqliteRouteHistoryRepository.h`, `src/infra/src/SqliteRouteHistoryRepository.cpp` |
| SqliteGeocodingCacheRepository | Атомарные постоянные снимки кандидатов, миграция 12 | `src/infra/include/msa/infra/SqliteGeocodingCacheRepository.h`, `src/infra/src/SqliteGeocodingCacheRepository.cpp` |
| ExternalServiceResult | Типизированные результаты внешних сервисов и понятные ошибки | `src/core/include/msa/core/ExternalServiceResult.h` |
| Geocoder | Проверка названия и кандидатов места | `src/core/include/msa/core/Geocoder.h`, `src/core/src/Geocoder.cpp` |
| RoutePlanner | Маршрут по координатам и режиму, проверки результата | `src/core/include/msa/core/RoutePlanner.h`, `src/core/src/RoutePlanner.cpp` |
| WeatherProvider | Текущая погода и необязательные дневные показатели | `src/core/include/msa/core/WeatherProvider.h`, `src/core/src/WeatherProvider.cpp` |
| NavigationService | Ближайшее место, маршрут, приблизительная оценка и русский текст | `src/core/include/msa/core/NavigationService.h`, `src/core/src/NavigationService.cpp` |
| HttpGetClient | Общий GET с тайм-аутом, ограничением частоты и ошибками без секретов | `src/infra/include/msa/infra/HttpGetClient.h`, `src/infra/src/HttpGetClient.cpp` |
| NominatimGeocoder | Поиск мест и общий интервал не меньше секунды, источник для CachedGeocoder | `src/infra/include/msa/infra/NominatimGeocoder.h`, `src/infra/src/NominatimGeocoder.cpp` |
| OsrmRoutePlanner | Три профиля OSRM и разбор всех манёвров первого маршрута | `src/infra/include/msa/infra/OsrmRoutePlanner.h`, `src/infra/src/OsrmRoutePlanner.cpp` |
| OpenMeteoWeatherProvider | Запрос погоды и проверка текущих/дневных данных | `src/infra/include/msa/infra/OpenMeteoWeatherProvider.h`, `src/infra/src/OpenMeteoWeatherProvider.cpp` |
| CommandParser | Разбор UTF-8 текста в `Command`, без выполнения действий | `src/core/include/msa/core/CommandParser.h`, `src/core/src/CommandParser.cpp` |
| LlmContextBuilder | Сборка готовых данных в запрос по общему бюджету текста без изменения источников | `src/core/include/msa/core/LlmContextBuilder.h`, `src/core/src/LlmContextBuilder.cpp` |
| LlmMessage | Сообщение запроса с ролью System/User/Assistant без HTTP или JSON | `src/core/include/msa/core/LlmMessage.h` |
| LlmClient | Контракт полного ответа, общие проверки, тон и предложение записи с исходной заметкой | `src/core/include/msa/core/LlmClient.h`, `src/core/src/LlmClient.cpp` |
| LlamaClient | HTTP llama-server, полный JSON, общий тайм-аут и ошибки без повторов | `src/infra/include/msa/infra/LlamaClient.h`, `src/infra/src/LlamaClient.cpp` |
| ProtocolCodec и ProtocolPayload | Конверты версии 1, схемы параметров, ограниченный накопитель кадров и JSON предметных объектов | `src/infra/include/msa/infra/ProtocolMessage.h`, `ProtocolCodec.h`, `ProtocolPayload.h`, `src/infra/src/ProtocolCodec.cpp`, `ProtocolPayload.cpp` |
| TcpServer | TCP-сессии, auth, учёт ID, сигнал запроса, ответы и события | `src/infra/include/msa/infra/TcpServer.h`, `src/infra/src/TcpServer.cpp` |
| ConversationService | Связка чата, контекста, LLM, явного дневника и ожидания опроса | `src/core/include/msa/core/ConversationService.h`, `src/core/src/ConversationService.cpp` |
| TransactionRunner | Интерфейс атомарной операции, обязательная зависимость ConversationService; реализован SqliteDatabase и тестовым исполнителем | `src/core/include/msa/core/TransactionRunner.h`, `src/core/src/TransactionRunner.cpp` |
| MentorPrompt | Согласованные инструкции ментора, JSON и состояние ожидания | `src/core/include/msa/core/MentorPrompt.h`, `src/core/src/MentorPrompt.cpp` |
| ChatService | Создание и выбор чатов, полная история и отбор последних сообщений по бюджету текста | `src/core/include/msa/core/ChatService.h`, `src/core/src/ChatService.cpp` |
| ChatRepository | Интерфейс хранения чатов, сообщений и выбранного ID | `src/core/include/msa/core/ChatRepository.h`, `src/core/src/ChatRepository.cpp` |
| Chat и ChatMessage | Чат с названием и временем; сообщение с ролью, полным текстом и временем | `src/core/include/msa/core/Chat.h`, `src/core/include/msa/core/ChatMessage.h` |
| DailyContextService | Текст сводки: дата/время, события, пять открытых задач, прогресс привычек | `src/core/include/msa/core/DailyContextService.h`, `src/core/src/DailyContextService.cpp` |
| MoodService | Явная запись настроения с полным текстом и история по календарным дням | `src/core/include/msa/core/MoodService.h`, `src/core/src/MoodService.cpp` |
| MoodRepository | Интерфейс добавления и чтения дневника без очистки по возрасту | `src/core/include/msa/core/MoodRepository.h`, `src/core/src/MoodRepository.cpp` |
| MoodEntry | Запись настроения: ID, время, MoodScore и полный текст | `src/core/include/msa/core/MoodEntry.h` |
| EveningCheckInService | Подготовка вечернего опроса раз за день с 20:00 | `src/core/include/msa/core/EveningCheckInService.h`, `src/core/src/EveningCheckInService.cpp` |
| EveningCheckInRepository | Интерфейс хранения даты последнего подготовленного опроса | `src/core/include/msa/core/EveningCheckInRepository.h`, `src/core/src/EveningCheckInRepository.cpp` |
| EventWarningService | Предупреждения за час, накануне и в день события с отметками выдачи | `src/core/include/msa/core/EventWarningService.h`, `src/core/src/EventWarningService.cpp` |
| EventWarningRepository | Интерфейс отметок ID + дата вхождения + вид предупреждения | `src/core/include/msa/core/EventWarningRepository.h`, `src/core/src/EventWarningRepository.cpp` |
| EventService | Создание и изменение всей серии событий с проверкой ввода | `src/core/include/msa/core/EventService.h`, `src/core/src/EventService.cpp` |
| TaskService | Создание, изменение, завершение и сортировка задач | `src/core/include/msa/core/TaskService.h`, `src/core/src/TaskService.cpp` |
| UserProfileService | Добавление фактов профиля без автоматического удаления старых | `src/core/include/msa/core/UserProfileService.h`, `src/core/src/UserProfileService.cpp` |
| ProfileFactProposal | Предложение нового факта или исправления по ID из контекста | `src/core/include/msa/core/ProfileFactProposal.h` |
| UserProfileFact и ProfileFactSource | Текст, ID, теги, приоритет, ссылки версий и исходного сообщения/дневника | `src/core/include/msa/core/UserProfile.h` |
| UserProfileFactSelector | Локальный поиск по словам и ручным тегам, приоритет alwaysInclude перед тематическими фактами | `src/core/include/msa/core/UserProfileFactSelector.h`, `src/core/src/UserProfileFactSelector.cpp` |
| GreetingService | Приветствие с датой, событиями и пятью задачами | `src/core/include/msa/core/GreetingService.h`, `src/core/src/GreetingService.cpp` |
| GreetingRepository | Интерфейс хранения даты последнего приветствия | `src/core/include/msa/core/GreetingRepository.h`, `src/core/src/GreetingRepository.cpp` |
| HabitService | Создание привычек, отметки и текущий прогресс через Clock и HabitRepository | `src/core/include/msa/core/HabitService.h`, `src/core/src/HabitService.cpp` |
| CalendarService | События дня и дни месяца с учётом повторений | `src/core/include/msa/core/CalendarService.h`, `src/core/src/CalendarService.cpp` |
| ReminderService | Создание, обработка и отсортированный список активных напоминаний по времени и месту | `src/core/include/msa/core/ReminderService.h`, `src/core/src/ReminderService.cpp` |
| Command | Вариант типов результатов разбора, включая `NoCommand` | `src/core/include/msa/core/Command.h` |
| Планировщик: данные | Задача, событие, три вида напоминаний, координаты, привычка, запись прогресса, профиль; без предметной валидации и расчётов | `src/core/include/msa/core/{Task,Event,Reminder,GeoCoordinates,Habit,HabitLogEntry,UserProfile}.h` |
| Репозитории | Абстрактные интерфейсы задач, событий, напоминаний, привычек с журналом и профиля | `src/core/include/msa/core/*Repository.h`, деструкторы в `src/core/src/*Repository.cpp` |
| Clock | Абстрактный источник местного времени с точностью до секунд | `src/core/include/msa/core/Clock.h`, `src/core/src/Clock.cpp` |
| Pcre2Regex | Внутренняя обёртка поиска совпадений PCRE2 с UTF, Unicode-свойствами и без учёта регистра | `src/core/include/msa/core/detail/Pcre2Regex.h`, `src/core/src/Pcre2Regex.cpp` |
| Utf8Text | Внутренние операции длины, обрезки пробелов Unicode и регистра латиницы/кириллицы | `src/core/include/msa/core/detail/Utf8Text.h`, `src/core/src/Utf8Text.cpp` |
| PlannerText | Общий для приветствия и сводки формат русской даты и времени HH:MM | `src/core/include/msa/core/detail/PlannerText.h`, `src/core/src/PlannerText.cpp` |
| Тестовая инфраструктура | `FakeClock`, десять `InMemory*Repository`, общий `InMemoryStore` | `tests/core/` |
| FakeLlmClient | Заданный результат и снимки запросов без сети | `tests/core/include/FakeLlmClient.h`, `tests/core/src/FakeLlmClient.cpp` |
| SqliteDatabase и SqliteMigration | Именованное соединение Qt Sql, принадлежность, версия, миграции и вложенные транзакции | `src/infra/include/msa/infra/SqliteDatabase.h`, `SqliteMigration.h`, `src/infra/src/SqliteDatabase.cpp` |
| SqliteSchema | Общий список миграций: 2 — чаты, 3 — профиль, 4 — приветствие, 5 — опрос, 6 — предупреждения, 7 — дневник, 8 — задачи, 9 — события, 10 — напоминания, 11 — привычки и журнал | `src/infra/include/msa/infra/SqliteSchema.h`, `src/infra/src/SqliteSchema.cpp` |
| SqliteChatRepository | SQLite-реализация ChatRepository с полным текстом и восстановлением выбора | `src/infra/include/msa/infra/SqliteChatRepository.h`, `src/infra/src/SqliteChatRepository.cpp` |
| SqliteUserProfileRepository | SQLite-реализация UserProfileRepository с атомарным снимком, источниками и версиями | `src/infra/include/msa/infra/SqliteUserProfileRepository.h`, `src/infra/src/SqliteUserProfileRepository.cpp` |
| SqliteGreetingRepository | Календарная дата последнего приветствия в SQLite | `src/infra/include/msa/infra/SqliteGreetingRepository.h`, `src/infra/src/SqliteGreetingRepository.cpp` |
| SqliteEveningCheckInRepository | Независимые дата вечернего опроса и ожидание с привязкой к сообщению/чату в SQLite | `src/infra/include/msa/infra/SqliteEveningCheckInRepository.h`, `src/infra/src/SqliteEveningCheckInRepository.cpp` |
| SqliteEventWarningRepository | Уникальные отметки ID события + дата вхождения + вид в SQLite | `src/infra/include/msa/infra/SqliteEventWarningRepository.h`, `src/infra/src/SqliteEventWarningRepository.cpp` |
| SqliteMoodRepository | Полные записи настроения с постоянными ID в SQLite, источник фактов профиля | `src/infra/include/msa/infra/SqliteMoodRepository.h`, `src/infra/src/SqliteMoodRepository.cpp` |
| SqliteTaskRepository | SQLite-операции создания, чтения, замены и удаления задач со всеми полями | `src/infra/include/msa/infra/SqliteTaskRepository.h`, `src/infra/src/SqliteTaskRepository.cpp` |
| SqliteEventRepository | SQLite-хранилище исходных серий событий со всеми полями | `src/infra/include/msa/infra/SqliteEventRepository.h`, `src/infra/src/SqliteEventRepository.cpp` |
| SqliteReminderRepository | SQLite-хранилище временных, повторяющихся и геонапоминаний с общими ID | `src/infra/include/msa/infra/SqliteReminderRepository.h`, `src/infra/src/SqliteReminderRepository.cpp` |
| SqliteHabitRepository | SQLite-хранилище привычек и журнала с каскадным удалением | `src/infra/include/msa/infra/SqliteHabitRepository.h`, `src/infra/src/SqliteHabitRepository.cpp` |
| Тесты инфраструктуры | QCoreApplication и временные файловые базы, откат схемы и операций | `tests/infra/` |
| Общие QML-компоненты | Тёмная тема, иконки Canvas, Controls, карточки и состояния | `src/ui/common/UI/` |
| Экраны ПК и настройки | Шесть разделов, четыре вкладки планов, мини-плеер и форма JSON-параметров | `src/ui/desktop/`, `src/apps/desktop/include/msa/desktop/DesktopPreferencesController.h` |
| DesktopRuntime / DesktopWindow | Запуск окна, загрузка настроек, владение музыкой и смена сетевой сессии | `src/apps/desktop/include/msa/desktop/DesktopRuntime.h`, `src/ui/desktop/UI/DesktopWindow.qml` |
| PlannerEditor | Общие формы, типизированные действия, подтверждение и черновик при отказе | `src/ui/common/Model/include/msa/ui/PlannerEditor.h`, `src/ui/common/UI/PlannerFormDialog.qml` |
| ClientSettingsModel | Общая проверка параметров подключения и запросы к связке приложения | `src/ui/common/Model/include/msa/ui/ClientSettingsModel.h` |
| ClientPlannerAction и ClientPlannerProtocol | Типы core и преобразование действий форм в существующие методы JSON | `src/core/include/msa/core/ClientPlannerAction.h`, `src/infra/src/ClientPlannerProtocol.cpp` |
| JsonClientPreferences | Строгий локальный JSON клиента, атомарное сохранение | `src/infra/include/msa/infra/JsonClientPreferences.h` |
| MusicPlaylist / MusicData | Очередь, ограничение ошибок, снимки и команды без Qt | `src/core/include/msa/core/MusicPlaylist.h`, `src/core/include/msa/core/MusicData.h` |
| Локальное аудио | Qt Multimedia, отменяемое сканирование и JSON параметров | `src/infra/audio/` |
| AudioDeviceData / AudioDevices / AudioDevicesModel | Типы, каталог и сохранение устройств, модель выбора | `src/core/include/msa/core/AudioDeviceData.h`, `src/infra/audio/`, `src/ui/common/Model/include/msa/ui/AudioDevicesModel.h` |
| AudioDevicesController | Применение ввода/вывода к трём локальным backend | `src/apps/desktop/include/msa/desktop/AudioDevicesController.h` |
| WindowsSpeechEngine | Фабрика Qt WinRT для явного вывода озвучки | `src/infra/platform/windows/src/WindowsSpeechEngine.cpp` |
| MusicModel / MusicPanel | Общая панель и локальные действия без проверки TCP-сессии | `src/ui/common/Model/include/msa/ui/MusicModel.h`, `src/ui/common/UI/MusicPanel.qml` |
| MusicController | Соединение аудио и UI, путь к отдельным настройкам | `src/apps/desktop/include/msa/desktop/MusicController.h` |
| SpeechRecognizer | Контракт локального распознавания и события без Qt | `src/core/include/msa/core/SpeechRecognizer.h` |
| SpeechSynthesizer / QtSpeechSynthesizer | Контракт озвучки и ленивый адаптер системного голоса | `src/core/include/msa/core/SpeechSynthesizer.h`, `src/infra/voice/include/msa/infra/QtSpeechSynthesizer.h` |
| SpeechController | Озвучка сообщений и взаимное исключение речи/диктовки | `src/apps/desktop/include/msa/desktop/SpeechController.h` |
| ProcessSpeechRecognizer / VoskDecoder / VoskAudioSession | Управление процессом, внутренний IPC, захват и нативное декодирование | `src/infra/voice/` |
| VoiceWorker | Служебный C++-процесс, захват микрофона и модель Vosk | `src/apps/desktop/VoiceWorker/` |
| VoiceModel / VoiceController | Черновик/действия UI, соединение backend и отдельного файла | `src/ui/common/Model/include/msa/ui/VoiceModel.h`, `src/apps/desktop/include/msa/desktop/VoiceController.h` |
| ClientPreferences | Параметры подключения и проверка заполненного набора без Qt | `src/core/include/msa/core/ClientPreferences.h` |
| Mobile UI | Сегодня/Планы/Спорт/Ещё, вложенные чат/настройки, четыре раздела планов и формы | `src/ui/mobile/`, [описание](modules/MobileScreens.md) |
| MobileRuntime | Окно, постоянные параметры и заменяемая TCP-сессия мобильного клиента | `src/apps/mobile/`, [описание](modules/MobileRuntime.md) |
| Приложения | Точки входа сервера и клиентов | `src/apps/server/`, `src/apps/desktop/`, `src/apps/mobile/` |

Контракты репозиториев: поиск возвращает `optional`, списки — независимые копии без
гарантии порядка; обновление и удаление отсутствующей записи возвращают `false`.
Новая запись имеет нулевой ID, `add` возвращает положительный ID.
Удаление привычки удаляет её журнал. Профиль загружается и заменяется целиком.
Технические ошибки по контракту передаются исключениями без Qt-типов.
Тестовые реализации хранят данные только в памяти и не вычисляют предметные правила.

Время core представлено `std::chrono` в местной шкале сервера; ServerClock переводит системный момент по настроенной IANA-зоне.
Необязательные даты, время и координаты выражены через `optional`.
Напоминания объединены в `std::variant`. Однократные имеют статус `Pending/Fired/Missed`.
`ReminderService` обновляет репозиторий и возвращает сработавшие записи; при запуске
отдельный вызов пропускает просроченные однократные напоминания. Таймер сервера и события
уведомлений подключены в ServerRuntime. Геонапоминания с координатами срабатывают однократно при расстоянии строго меньше 200 м;
текущую позицию передаёт вызывающая сторона, получения геолокации пока нет. Прогресс привычек вычисляет `HabitService`: за сегодня
либо с понедельника по сегодня, без ограничения целью. Подробнее —
[HabitService](modules/HabitService.md).
Подробности — в [ReminderService](modules/ReminderService.md).

## Границы реализации

Реализована связка сервера с протоколом версии 1, SQLite и внешними адаптерами.
Интеграционные тесты проверяют реальные локальные TCP/HTTP-сокеты и файловые базы.
ServerProcessTest дополнительно запускает собранный msa_server отдельным процессом
и обращается к нему через независимый ProtocolTestClient без серверного кодека.
Управляемый локальный HTTP-ответ проверяет завершение после обрыва; временные
настройки и база изолируют эти проверки от личного сервера.
Тесты внешних данных также используют подменённый QNetworkAccessManager.
Сведения о конкретных правилах и точках входа находятся в docs/modules;
протокол описан в docs/protocol.md, запуск — в README.md.

Модели ui/common не зависят от infra; запросы/действия передаются типами core.
При обрыве остаются последние данные в памяти с stale=true, серверные действия
отключены. Новая сессия/выбор и порядковый номер чтения защищают от поздних ответов.
Декодер сначала строит весь результат и не допускает частичной замены списков.
Подробнее — [клиентские модели](modules/ClientModels.md).

Экраны ПК, формы планировщика, музыка и JSON-настройки подключены в main desktop.
Окно и работа с настоящим локальным сервером проверяются offscreen. Пока отсутствуют
выбор точки в UI геонапоминаний,
геолокация устройства, озвучка и Android-уведомления. Голосовой ввод ПК подключён,
проверен без микрофона; личная модель и качество речи требуют ручной проверки. Прямые координаты
передаются явными параметрами запросов, выбранная точка геонапоминания закрепляется
только подтверждением. UI атрибуции публичных сервисов ещё предстоит подключить.

Настоящие модели и публичные сервисы в связке сервера не проверены. JSON-режим
не гарантирует качество распознавания фактов/настроения или выполнение инструкций.
Отбор памяти пока буквальный, по словам и ручным тегам, без морфологии и синонимов.
Общий бюджет Unicode-текста не заменяет точный бюджет токенов модели.

Приложение обрабатывает одну изменяющую/сетевую операцию за раз; чтение и сроки
не ждут LLM. Транзакции не охватывают HTTP. События не имеют постоянной очереди
доставки, журнал идемпотентности после переподключения отсутствует. Полные снимки
и большие отдельные сообщения ограничены пределом кадра; сообщения не обрезаются.

Спорт работает локально независимо от серверной сессии: SportController связывает
SportLibraryModel/SportJournalModel и SqliteSportStore. База клиента имеет собственные
идентичность, схему 5 и AppLocalDataLocation. Старая база сначала проверяется READONLY;
без согласия SportMigrationRequired останавливает открытие до записи. Явная кнопка
«Обновить с копией» разрешает проверяемый backup и транзакционный переход.
Серверные схемы и контракты не менялись. Подробности —
[SportCore](modules/SportCore.md), [SportStorage](modules/SportStorage.md),
[SportLibrary](modules/SportLibrary.md), [SportPrograms](modules/SportPrograms.md).

SportJournalModel разделяет programEditor, активный workoutEditor и независимый
resultEditor. Во время занятия можно открыть историю и исправлять другой результат;
активный таймер/checkpoint продолжают жить отдельно. Исправления сохраняются в
correction_drafts с исходной редакцией, editing UUID, номером и сырым вводом.
Пустая промежуточная форма восстанавливается, но не становится новым результатом.
Публикация проверяет голову/принадлежность/номер и атомарно снимает только свой
черновик; явная отмена открывает актуальный результат. Подробнее —
[локальный сценарий](modules/SportJournal.md).


Локальный путь спорта не проходит через TCP:

```mermaid
flowchart LR
    QML[Общие спортивные формы] --> Editors[SportJournalModel: programEditor, workoutEditor, resultEditor]
    Resources[Карточки и P1/P3 в ресурсах infra] --> Controller
    Editors -- команды --> Controller[SportController в apps/common]
    Controller --> Rules[Чистые правила core]
    Controller -- транзакции --> Store[SqliteSportStore в infra]
    Store --> LocalDB[(Схема 5: active, correction_drafts, результаты)]
    Controller -- подтверждение commit --> Editors
```

## Календарь с исключениями — 2026-11-24

Расширен существующий путь планировщика, новые слои и зависимости не добавлены.

```mermaid
flowchart LR
    UI[CalendarPanel: Desktop и Mobile] --> Model[CalendarModel и PlannerEditor в ui/common]
    Model --> Client[ClientModels → ClientController]
    Client --> TCP[calendar.range / calendar.save: протокол v1]
    TCP --> Server[ServerRuntime]
    Server --> Rules[EventService / CalendarService: core]
    Rules --> Repo[EventRepository]
    Repo --> SQL[SqliteEventRepository: events + calendar_json, схема 14]
    Server --> Zone[CalendarCodec: Qt IANA / UTC-проекция]
    Tasks[Существующие Task] --> Model
```

- `EventTiming/EventException/EventSegment` — правила и исключения в существующем `src/core/include/msa/core/Event.h`.
- `CalendarService` — расширение вхождений и сохранение прежних чтений, `src/core/src/CalendarService.cpp`.
- `CalendarCodec` — строгие данные/зоны в `src/infra/src/CalendarCodec.cpp`.
- `CalendarModel` — навигация, фильтры и геометрия, `src/ui/common/Model/src/CalendarModel.cpp`.
- `CalendarPanel/CalendarEntry` — общие представления, `src/ui/common/UI/`.

Свои задачи не превращаются в события. Привычки и напоминания сохраняют прежние
контракты. Миграция 14 добавляет одну колонку, не материализует повторения;
существующий серверный файл требует явного разрешения CLI на обновление.
Подробности: [правила](modules/CalendarService.md), [представление](modules/CalendarModel.md),
[сериализация](modules/CalendarCodec.md).

### Формы планировщика: русская дата и сохранение ввода

- `DatePickerModel` — локальная сетка выбора даты, `src/ui/common/Model/src/DatePickerModel.cpp`.
- `PlannerDate` — русский/цифровой ввод дат без изменений типов core, `src/ui/common/Model/src/PlannerDate.cpp`.
- `DatePickerPopup/AppComboBox` — общий календарь выбора и явно оформленные списки, `src/ui/common/UI/`.

Новых слоёв/зависимостей и миграций нет. ClientModels различает обычную ревизию
подключения и смену адреса/учётных данных/процесса сервера; PlannerEditor сохраняет
неотправленную форму при обычном переподключении. Неизвестный результат отправки
по-прежнему не повторяется. ISO остаётся форматом протокола, не требованием к клавиатуре.

## Полноценный локальный планировщик

Решение 83: местная SQLite — источник представления, а TCP доставляет изменения.
OfflinePlanner в apps/common живёт дольше сетевой сессии, использует существующие
TaskService/EventService/CalendarService/HabitService/ReminderService из core.
ServerRuntime использует тот же SqlitePlannerReplica поверх серверных репозиториев.
UI и core по-прежнему не зависят от infra или друг от друга через транспорт.

```mermaid
flowchart LR
    Form[Общие формы и действия ПК / Android] --> LocalApp[apps/common OfflinePlanner]
    LocalApp --> Rules[Сервисы core]
    Rules --> SQL[(Местные предметные таблицы)]
    SQL --> Models[ClientModels / CalendarModel]
    LocalApp --> Replica[infra SqlitePlannerReplica: UUID, версии, конфликты]
    Replica --> Transfer[(Неизменяемые отправки и курсор)]
    Controller[apps/common ClientController] <--> Replica
    Controller <--> TCP[infra TcpClient]
    TCP <--> Server[ServerRuntime: push/pull и прежние команды]
    Server --> Shared[infra SqlitePlannerReplica / SqliteOperationLedger]
    Shared --> ServerDB[(Серверная SQLite, схема 16)]
    LocalApp --> Schedule[core ReminderScheduler]
    Schedule --> Platform[infra/platform: Windows task/toast, Android alarm/receiver]
```

- [OfflinePlanner](modules/OfflinePlanner.md) — жизненный цикл местного планировщика,
  переход прежней очереди, обычные списки, постановки и обмен; `src/apps/common/`.
- SqlitePlannerReplica — предметная копия и версии; `src/infra/include/msa/infra/SqlitePlannerReplica.h`,
  `src/infra/src/PlannerReplica*.cpp`, `src/infra/src/SqlitePlannerReplica.cpp`.
- PlannerClock — местное время выбранной зоны; `src/infra/include/msa/infra/PlannerClock.h`.
- ReminderScheduler — контракт системных постановок; `src/core/include/msa/core/ReminderScheduler.h`.
- Windows/Android адаптеры — SDK-код только в `src/infra/platform/windows/` и
  `src/infra/platform/android/`; их исходники/библиотеки выбирает CMake.

Локальная рабочая область содержит только планировщик и метаданные обмена.
Локальные ID не заменяются серверными. Синхронизация переносит выполненные задачи,
исходные даты отметок, исключения календаря, удаления и состояния напоминаний.
Противоречащие версии сохраняются до явного выбора пользователя. Системные часы
не разрешают конфликты. Сетевой обмен идёт при подключённом приложении; системная
доставка напоминания может выполняться без процесса UI и без сервера.
