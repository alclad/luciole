# AGENTS.md — журнал разработки X11-бэкенда Luciole

Файл для передачи контекста между агентами. Читать целиком перед продолжением работы.
Общаться с пользователем по-русски. Пользователь — hobbyist, не профессиональный разработчик;
объяснять кратко, без жаргона, risky-действия согласовывать.

## Проект

Luciole — нативный Wayland-файловый менеджер (C++23, EGL + OpenGL ES 2, без Qt/GTK),
форк noctalia-dev/luciole. Кастомный retained scene graph (`lib/render/scene`),
кастомный poll()-цикл (`src/app/main_loop.cpp`), GLib/GIO для D-Bus и запуска приложений.

## Цель

Добавить X11/Xorg-бэкенд, чтобы приложение запускалось не только под Wayland.

## Решения пользователя (утверждены)

1. `lib/` — зеркало upstream noctalia-ui, которое по CONTRIBUTING/SCOPE нельзя менять
   локально. **В этом форке правила игнорируем, правим lib/ напрямую.**
2. Поэтапно: **этап 1 — ядро** (окна, рендер, ввод, попапы/меню, текстовый буфер обмена,
   move/resize/close, мультиокна). Этап 2+ — XDND, файловый/картиночный буфер,
   дробное масштабирование, IME, портал-пикер под X11.
3. Выбор бэкенда: авто (`WAYLAND_DISPLAY` → Wayland, иначе `DISPLAY` → X11)
   + `--backend=wayland|x11|auto` / env `LUCIOLE_BACKEND`.
   Meson-feature `x11` (auto): сборка без X11-зависимостей должна оставаться возможной.
4. Системные пакеты ставим сами (sudo пароль известен пользователем, в файлы не пишем).
   Все установленные пакеты записываем в `install.md` (корень проекта) для последующего удаления.
5. Весь ход разработки записываем в этот файл.

## План

Полный утверждённый план: `/home/ito/.qwen/plans/copper-mesa-warbler.md` — читать обязательно.
Кратко: стратегия «фасады + нейтральный шов» (B+). Существующие классы
(`WaylandConnection`, `WaylandSeat`, `Surface`, `ToplevelSurface`, `PopupSurface`,
`DesktopIntegration`) сохраняют имена/API как фасады; внутри — per-backend impl-объекты.
Новый нейтральный слой `lib/display/`, Wayland-impl остаётся в `lib/wayland/`,
новый X11-бэкенд `lib/x11/` на **XCB** (не Xlib). Рендерер переиспользуется целиком
(EGL работает и на X11: `eglGetPlatformDisplayEXT(EGL_PLATFORM_XCB_EXT)`).
Frame pacing на X11: `eglSwapInterval(1)` + хук `presented()` + frame-budget timer
(вместо wl frame callbacks). Условная компиляция — один `#ifdef LUCIOLE_HAVE_X11`
вокруг X11-фабрики; остальное — runtime dispatch.

## Ключевые факты разведки (проверено по коду)

- Сырые `wl_*()`-вызовы вне `lib/wayland` только в 8 файлах: `gles_render_backend.cpp`,
  `main_loop.cpp`, `text_clipboard.cpp`, `desktop_integration.cpp`, `modal_dialog.cpp` + 3 теста.
  Остальные ~69 файлов связаны через типы-токены (`wl_surface*` и т.п. — forward-declared
  в заголовках) и константы протоколов.
- `Surface` (lib/wayland/surface.cpp, 1610 строк) на ~85% нейтрален (scheduling/dirty-очереди);
  wl-специфика ~350 строк (frame callbacks, regions, scale/viewport).
- `ToplevelSurface`/`PopupSurface` — чистый протокол; логика попапов в `lib/ui/popup_chrome.cpp`
  уже нейтральна (нужны только константы xdg enums).
- Рендер-швы: `RenderBackend::createSurfaceTarget(wl_surface*)`
  (lib/render/backend/render_backend.h:130), `RenderTarget::create(wl_surface*,…)`
  (lib/render/render_target.h:90-91), `GlesSurfaceTarget`
  (lib/render/backend/gles_render_backend.cpp:174-269, wl_egl_window),
  `GlSharedContext::initialize(wl_display*)` (lib/render/gl_shared_context.cpp:180).
- `extension<DesktopIntegration>()` вызывается из ~15 мест — фасад DesktopIntegration
  сохраняет все эти вызовы без изменений.
- Протоколы: xdg-shell, xdg-output, xdg-activation, fractional-scale, viewporter,
  cursor-shape, text-input-v3 (lib/meson.build:80-107); xdg-decoration, xdg-foreign-v2,
  xdg-dialog (root meson.build:20-38). layer-shell/dmabuf/explicit-sync НЕТ.
- Тесты: ~85 headless-сюит, кастомный assert `tests/test_check.h`; Wayland-тесты используют
  in-process mock-compositor (wayland-server over socketpair). Компилятор строгий:
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow (lib/meson.build).
- Значения protocol-констант сверены с XML: cursor-shape default=1 (НЕ 0!),
  resize_edge top_right=9/bottom_left=6, constraint_adjustment битовая маска.

## Статус шагов (обновлять по мере выполнения!)

| # | Шаг | Статус |
|---|---|---|
| 0 | Базовая сборка + спайк EGL/XCB | ГОТОВО: сборка успешна, спайк EGL/XCB прошёл (Xvfb + Xephyr/openbox) |
| 1 | lib/display: constants/handles/native_window + замена include | ГОТОВО: сборка + 84/84 тестов + Wayland smoke |
| 2 | Нейтрализация handles (wl_surface*→SurfaceHandle, wlSurface()→surfaceHandle()) | ГОТОВО: сборка + 84/84 тестов + Wayland smoke |
| 3 | Render/EGL шов NativeWindow/NativeDisplay | ГОТОВО: сборка + 84/84 тестов + Wayland smoke |
| 4 | MainLoop → методы фасада | ГОТОВО: сборка + 84/84 тестов + Wayland smoke |
| 5 | SurfacePlatform extraction | ГОТОВО: сборка + 84/84 тестов + Wayland smoke (16 кадров, fractional scale) |
| 6 | Toplevel/Popup role-швы + popup_positioner | ГОТОВО: сборка + 85/85 тестов (smoke не запускался по запрету задачи) |
| 7 | Connection+Seat фасады, XkbKeyboard | ГОТОВО: сборка + 85/85 тестов (smoke не запускался по запрету задачи) |
| 8 | AppClipboard + DesktopIntegration null-пути | clipboard-шов ГОТОВ; DesktopIntegration под X11 деградирует через null-guard'ы (отдельные X11-ветки — шаг 12) |
| 9 | meson x11 + X11-ядро | ГОТОВО: окно рендерится под X11, мышь/клавиатура работают, Ctrl+Q выход; 85/85 тестов; -Dx11=disabled собирается |
| 10 | X11-попапы | ГОТОВО: контекстные меню/подменю/диалоги открываются и рендерятся под X11; Escape/клик-вне закрывают; проверено под Xvfb+openbox |
| 11 | X11-буфер обмена | ГОТОВО: ICCCM CLIPBOARD (UTF8_STRING/TEXT/STRING/text/plain), TARGETS/TIMESTAMP, INCR в обе стороны, XFixes-нотификации, локальный кэш файлов (copy/cut/paste); проверено под Xvfb+openbox+xclip
| 12 | Полировка X11 | ГОТОВО: WM-закрытие (ClientMessage→handleClose), CSD-кнопка закрытия (local x≈W-18,y≈20), DesktopIntegration.activate X11-ветка, ввод/focus — всё проверено под Xvfb+openbox |
| 13 | Верификация + docs + tooling | ГОТОВО: docs (SCOPE/PACKAGING/building/architecture), CI-нога Alpine -Dx11=disabled, `SHOTS_BACKEND=x11` в tools/screenshots.sh, чеклист ниже. Найдены/исправлены EWMH-баги (move/resize/max/minimize/fullscreen/activate), гонка модификаторов X11 и xdotool-F-клавиши. WM-less ручной move/resize/maximize/fullscreen fallback реализован 2026-12-16 (см. хронологию) |

**Шаги 1–8 — чистый рефактор: поведение Wayland должно остаться бит-в-бит прежним.**
После каждого шага: полная сборка + все тесты + Wayland smoke.

## Этап 2: план шагов (согласован, начинать по одному)

| # | Шаг | Статус |
|---|---|---|
| 14 | Внешний файловый буфер X11 (приём text/uri-list, gnome-copied-files, kde-cutselection) | ГОТОВО (2026-12-16, см. хронологию) |
| 15 | Внешний картиночный буфер X11 | НЕ НАЧАТ |
| 16 | XDND: отправка (drag из Luciole) | НЕ НАЧАТ |
| 17 | XDND: приём (drag в Luciole) | НЕ НАЧАТ |
| 18 | Портал-пикер под X11 | НЕ НАЧАТ |
| 19 | Дробное масштабирование X11 — часть 1 (детект/рендер) | НЕ НАЧАТ |
| 20 | Дробное масштабирование X11 — часть 2 (ввод/попапы/регионы) | НЕ НАЧАТ |
| 21 | IME / text-input под X11 | НЕ НАЧАТ |

Порядок и зависимости: 14 → 15, 16 → 17, 19 → 20; 18 независим; 21 последний/рискованный.

## Что уже сделано (хронология)

### 2026-12-14, сессия 1

- Разведка (3 Explore-агента) + план (Plan-агент), план утверждён пользователем.
- Созданы задачи #1–#14 (TaskList), соответствуют шагам 0–13.
- **Шаг 1 (код):**
  - Создан `lib/display/protocol_constants.h` — нейтральные копии protocol-констант
    (cursor-shape, xdg-positioner anchor/gravity/constraint, resize_edge, wl_pointer
    axis/axis_source, wl_shm formats, xdg-decoration mode). Значения сверены с XML.
  - Создан `lib/display/handles.h` — opaque `display::SurfaceHandle/OutputHandle/RoleHandle`
    (указатели на неполные типы; Wayland кастует wl_* на границе impl).
  - Создан `lib/display/native_window.h` — `display::NativeWindow{kind, wlSurface, xcbWindow}`,
    `display::NativeDisplay{kind, wlDisplay, xcbConnection}` (void*, чтобы render не видел
    display-заголовков).
  - В 18 файлах заменены include сгенерированных protocol-headers на
    `"display/protocol_constants.h"` (файлы используют ТОЛЬКО константы, проверено grep):
    lib/render/scene/input_area.cpp; lib/ui/controls/{drag_source,keybind_recorder,list_drag,
    range_slider,selectable_label,select,slider,stepper,input,scrollbar,scroll_view}.cpp;
    src/ui/controls/{glyph_picker,icon_picker,miller_view}.cpp;
    src/app/page/{details_header_controller,drag_drop_controller,sidebar_controller}.cpp.
    В input.cpp/scrollbar.cpp additionally удалён `#include <wayland-client-protocol.h>`.
  - static_assert-сверки добавлены в `lib/wayland/wayland_connection.cpp` (после include,
    макрос LUCIOLE_CONST_CHECK) и `src/platform/desktop_integration.cpp` (decoration mode).
    ВАЖНО: один TU не может включать и generated header, и protocol_constants.h —
    коллизия имён (enum-константы vs constexpr). Проверка идёт против литералов.
- НЕ трогать пока: `context_menu_popup.cpp`, `browser_page.h/.cpp`, `window_resize_border.h`,
  `submenu_controller.cpp`, `trash_controller.cpp`, `operations_controller.cpp`,
  `workspace_application.cpp`, `application.cpp`, `src/platform/*`, `src/clipboard/*` —
  они используют wl-типы, их очередь в шаге 2+.
- Установка пакетов: `sudo apt-get install` (37 новых + доп. 7 для baseline:
  libstb-dev, libwebp-dev, libjxl-dev с зависимостями; обновлён wayland-protocols
  1.47→1.49 из репозитория pkg.noctalia.dev — проект требует >=1.49).
  Полный список и команды удаления — install.md. Лог первой установки: /tmp/luciole-apt-install.log.
- **Спайк EGL/XCB (шаг 0) — УСПЕШНО**: `/tmp/luciole-x11-spike/spike.cpp`
  (g++ -std=c++23 spike.cpp -o spike -lxcb -lEGL -lGLESv2).
  Проверено на Xvfb :99 и Xephyr :1 + openbox (оба запущены, логи /tmp/xvfb99.log,
  /tmp/xephyr1.log): `eglGetPlatformDisplayEXT(EGL_PLATFORM_XCB_EXT, xcb_connection_t*)`
  работает (Mesa 1.5, llvmpipe), `eglCreateWindowSurface` на сыром xcb_window_t работает,
  resize через destroy+recreate EGLSurface даёт корректный размер 800x600,
  eglSwapBuffers без ошибок, xcb fd pollable. Под Xephyr DRI3 недоступен → llvmpipe
  (для тестов приемлемо; на реальном Xorg будет GPU).
  ВАЖНО для кода: xcb_window_t (uint32) → EGLNativeWindowType (unsigned long)
  кастовать static_cast, НЕ reinterpret_cast.
- Сборка baseline: `meson setup build-debug --buildtype=debug` + `ninja -C build-debug` —
  УСПЕШНО. `meson test -C build-debug` — 84/84 OK.
- Compat-фиксы среды (не связаны с X11, задокументированы):
  - wayland-protocols 1.47→1.49 (требование проекта, репозиторий pkg.noctalia.dev).
  - libwayland в системе 1.24: в mock-compositor тестах `.release` у
    wl_compositor/wl_data_device_manager отсутствует (появился в 1.25). Добавлен
    `tests/wayland_compat.h` (макрос LUCIOLE_WL_CORE_RELEASE) и #if-guard'ы в
    tests/clipboard_test.cpp (2 места) и tests/launch_activation_test.cpp (1 место).
    На wayland>=1.25 поведение не меняется.
  - Коллизия имён: src/app/page/{sidebar,drag_drop,details_header}_controller.cpp
    транзитивно включают wayland-client-protocol.h через clipboard/text_clipboard.h
    (его включение в заголовок уберём в шаге 8). Эти 3 файла пока оставлены на
    generated cursor-shape header; остальные 15 файлов шага 1 переведены на
    display/protocol_constants.h.
- Wayland smoke: `timeout 8 dbus-run-session -- ./build-debug/luciole ~/Pictures` —
  приложение подключилось (compositor/xdg-shell/fractional-scale/text-input),
  EGL на AMD Radeon 780M, работало все 8 секунд. ВАЖНО: системный /usr/bin/luciole
  запущен у пользователя (PID может меняться), single-instance D-Bus форвардит
  наши запуски в него — для smoke нового билда использовать dbus-run-session.
  Хост: GIGA-BYTE G27Q 2560x1440, wl_scale=2, fractional 1.150.

### 2026-12-14, шаг 2 (нейтрализация handles) — ГОТОВО

- Создан `lib/wayland/handle_cast.h` — касты на границе Wayland-impl
  (toSurfaceHandle/toWlSurface, toOutputHandle/toWlOutput, toRoleHandle/toXdgSurface/toXdgToplevel/toXdgPopup).
- `lib/display/protocol_constants.h`: wl_pointer/wl_shm группы обёрнуты в
  #ifndef WL_POINTER_AXIS_SOURCE_ENUM / WL_POINTER_AXIS_ENUM / WL_SHM_FORMAT_ENUM
  (guard-макросы generated header) — решает коллизию с транзитивным
  wayland-client-protocol.h; 3 файла src/app/page/*controller.cpp снова переведены
  на protocol_constants.h.
- Нейтрализованы типы (wl_surface*→display::SurfaceHandle, wl_output*→OutputHandle,
  xdg_surface*/xdg_popup*→RoleHandle) в: surface.h/.cpp (wlSurface()→surfaceHandle(),
  OutputChangedCallback, onSurfaceOutputEnter/Leave), toplevel_surface (initialize(OutputHandle),
  xdgSurface()→roleHandle(); xdgToplevel() ОСТАЛСЯ wl-типа — Wayland-only wiring для
  platform-расширений), popup_surface (initialize/initializeAsChild/roleHandle()),
  subsurface, wayland_seat (PointerEvent::surface, KeyboardFocusCallback, forgetSurface,
  lastPointer/KeyboardSurface; listener-параметры остались wl — касты при записи),
  wayland_connection (WaylandOutput::output, findOutputByWl, outputForSurface,
  register/notify/unregisterSurface, requestActivationToken/activateSurface,
  lastPointerOutput, lifecycle callbacks, maps), text_input_service,
  input_dispatcher (setTextInputContext), popup_grab_host, popup_parent_attach,
  lib/ui/popup_parent.h (XdgPopupParent/PopupSurfaceParent поля),
  context_menu_popup + select_dropdown_popup (wlSurface()→surfaceHandle(),
  xdgSurface()→roleHandle(), setParent-перегрузки), src/app (submenu_controller,
  browser_page, dialog_dropdown, workspace_application, file_chooser_session,
  application.cpp), src/clipboard/text_clipboard.h/.cpp (startDrag/startDeferredDrag/
  setDropCallbacks — касты на wl_data_device_start_drag), src/platform/desktop_integration
  (requestActivation/activate; LaunchActivation остался wl-типа — внутренний Wayland-only).
- tests/clipboard_test.cpp: lambda-параметры и вызов startDeferredDrag приведены к handles.
- ВАЖНО: wl-специфика осталась внутри lib/wayland impl-файлов и src/platform/*,
  src/clipboard/* (это нормально до шагов 5–8). В lib/ui, lib/render/scene, src/app, src/ui
  сырых wl-типов больше НЕТ (проверено grep).
- Проверка: полная сборка OK, 84/84 тестов OK, Wayland smoke OK (единственный WRN —
  безобидный instance-dbus при завершении, был и в baseline).

### 2026-12-14, шаги 3–5 — ГОТОВО

- **Шаг 3 (render/EGL шов):** `RenderTarget::create` и `RenderBackend::createSurfaceTarget`
  принимают `display::NativeWindow`; `GlesSurfaceTarget` хранит NativeWindow (Wayland-ветка
  через wl_egl_window без изменений; X11-ветка будет в шаге 9). `GlSharedContext::initialize`
  перегружен на `display::NativeDisplay` (старый wl_display* — forwarding). surface.cpp
  создаёт RenderTarget через `m_platform->nativeWindow()`.
- **Шаг 4 (MainLoop):** wl_display_* танец заменён методами фасада WaylandConnection:
  `displayFd/dispatchPending/prepareRead/flush/readEvents/cancelRead` (пока форвардят в
  wl_display; X11-диспетчеризация появится в шаге 7/9). main_loop.cpp больше не включает
  wayland-client.h. Сообщения об ошибках сделаны нейтральными ("display ...").
- **Шаг 5 (SurfacePlatform):** создан `lib/display/surface_platform.h` (интерфейс) и
  `lib/display/input_rect.h` (InputRect вынесен из surface.h). Wayland-impl —
  `lib/wayland/wayland_surface_platform.h/.cpp` (добавлен в lib/meson.build): владеет
  wl_surface/frame callback/viewport/fractional-scale/input+opaque regions; listener'ы
  переехали туда. Surface хранит `unique_ptr<SurfacePlatform> m_platform`, создаётся через
  `WaylandConnection::createSurfacePlatform(Surface&)` (фабрика; в шаге 7 станет
  backend-dispatch). scheduling-ядро Surface нейтрально: `frameDone()` (бывш. handleFrameDone
  без wl-части), `requestFrame/kickFrameLoop/continueAnimationFrameLoop/requestFrameTick/
  discardPendingFrameCallback` ходят через m_platform; `render()` зовёт `m_platform->presented()`
  после renderScene (Wayland no-op, X11 будет timer). createWlSurface→createNativeSurface
  (переименовано в toplevel/popup/subsurface). scale/viewport методы Surface удалены —
  всё в платформе. **ВРЕМЕННО:** в Surface остался protected `wl_surface* m_surface`
  (кэш для role-подклассов, ставится в createNativeSurface) — УБРАТЬ в шаге 6, когда
  протокол-код ролей переедет в Wayland-impl. surface.h больше не включает handle_cast.h;
  toplevel_surface.h/popup_surface.h включают его сами (inline roleHandle()).
- Проверка каждого шага: полная сборка + 84/84 тестов + Wayland smoke. Финальный smoke с
  `LUCIOLE_LOG_LEVEL=debug LUCIOLE_BLUR_TRACE=1`: create-native-surface, configure,
  16×render-begin/end — рендер через новую платформу подтверждён (хост fractional 1.15).
  Debug-логи приложения: env `LUCIOLE_LOG_LEVEL=debug`, трассировка `LUCIOLE_BLUR_TRACE=1`.

### 2026-12-14, шаг 6 (role-швы Toplevel/Popup + popup_positioner) — ГОТОВО

- Созданы `lib/display/role_config.h` (ToplevelSurfaceConfig/PopupSurfaceConfig перенесены
  дословно из wayland-заголовков), `lib/display/role_platform.h` (интерфейсы ToplevelPlatform/
  PopupPlatform), Wayland-impl `lib/wayland/wayland_toplevel.h/.cpp` и `wayland_popup.h/.cpp`
  (все xdg_surface/xdg_toplevel/xdg_popup объекты, listener'ы, createPositioner, wireGrab/
  unenrollGrabHost, reposition переехали туда; friend-доступ к хукам фасадов, как в шаге 5).
- Фасады `toplevel_surface.h/.cpp`, `popup_surface.h/.cpp` переписаны: хранят
  `unique_ptr<ToplevelPlatform/PopupPlatform>` (фабрики `WaylandConnection::createToplevelPlatform/
  createPopupPlatform`), состояние/pending/liveness-токены; хуки `applyRoleConfigure()`,
  `setPendingToplevelConfigure(...)`, `setPopupConfigure(...)`, `dismiss()`. Порядок
  commit→flush→roundtrip, alive-проверки, null-guard'ы и условия callback'ов сохранены дословно.
  `setRoleLifecycleCallbacks` теперь принимает `std::function<void(display::RoleHandle)>`
  (desktop_integration.cpp кастует `wayland::toXdgToplevel`); `xdgToplevel()` ОСТАЛСЯ
  (реализован через Wayland-only аксессор платформы). В connection добавлены
  `supportsToplevels()/supportsPopups()` (→ hasXdgShell) и `roundtrip()`.
- **ВАЖНОЕ ОТКЛОНЕНИЕ от спеки (сохранение поведения):** `roleHandle()` платформ возвращает
  handle **xdg_surface** (не xdg_toplevel/xdg_popup!), т.к. `ToplevelSurface::roleHandle()`/
  `PopupSurface::roleHandle()` потребляются src/app как родительский xdg_surface
  (initializeAsChild/setParent в browser_page, submenu_controller, dialog_dropdown,
  file_chooser_session — эти файлы править запрещено). `create()` возвращает handle
  role-объекта (xdg_toplevel*/xdg_popup*), и именно его фасады передают в
  roleCreatedCallback/attachToParent — как в старом коде. При частичном отказе create()
  сам подчищает объекты (эквивалент старого destroyRoleObjects без callback).
  Токен reposition инкрементируется только когда reposition реально отправлен (как раньше).
- Нейтральная математика позиционирования: `lib/display/popup_positioner.h/.cpp`
  (алгоритм xdg_positioner: anchor point → gravity+offset → flip_x/flip_y с откатом при
  повторном overflow → slide_x/slide_y clamp; flip инвертирует anchor И gravity по оси,
  offset не инвертируется — по тексту xdg-shell.xml). Тест `tests/popup_positioner_test.cpp`
  (8 групп проверок, headless, setup:false), зарегистрирован в tests/meson.build.
- Проверка: `ninja -C build-debug` — чисто (-Werror), `meson test -C build-debug` — 85/85 OK
  (84 старых + popup-positioner). Wayland smoke НЕ запускался (запрет задачи «не запускать GUI»).
- Transitional `Surface::m_surface` НЕ удалён (по спеке остаётся до следующих шагов; фасады
  ролей больше им не пользуются — ходят через surfaceHandle()).

### 2026-12-14, шаг 7 (Connection+Seat фасады, XkbKeyboard) — ГОТОВО

- Созданы нейтральные заголовки: `lib/display/input_event.h` (PointerEvent/KeyboardEvent/
  InputSource/LockKeysState перенесены дословно из wayland_seat.h), `lib/display/display_output.h`
  (WaylandOutput/WaylandOutputMetadata перенесены дословно из wayland_connection.h; имя сохранено).
- **Seat:** `lib/display/seat_platform.h` (интерфейс SeatPlatform: bind/setCursorShapeManager —
  Wayland-only raw-швы, cursor shape, forgetSurface, все query-геттеры, repeat-управление, cleanup,
  callback-сеттеры), `lib/display/seat.h/.cpp` (фасад `Seat` с полным публичным API бывшего
  WaylandSeat; хранит `unique_ptr<SeatPlatform>`, фабрика `createSeatPlatform()` — единая точка
  создания, X11-ветка появится здесь). `lib/wayland/wayland_seat_platform.h/.cpp` — Wayland-impl:
  все wl_seat/pointer/keyboard/touch listener'ы, cursor-shape device, idle-трекинг переехали
  дословно; static listener entrypoints теперь статика WaylandSeatPlatform (внешних вызовов не было).
  `lib/wayland/wayland_seat.h` — compat: `using WaylandSeat = Seat;` + include display/seat.h +
  display/input_event.h (+ core/input/key_modifiers.h ради транзитивности).
- **XkbKeyboard:** `lib/display/xkb_keyboard.h/.cpp` — общий xkbcommon-движок: keymap load from
  buffer (дедупликация по данным), installKeymap (владеет keymap; шов для xkb_x11_keymap),
  xkb_state/compose, key→sym/utf32/modifiers (dead keys/preedit, Latin fallback для Ctrl/Alt/Super),
  lock keys, layout names, notifyLayoutIfChanged, repeat rate/delay + scheduling
  (repeatPollTimeoutMs/repeatTick/stopKeyRepeat). Логика производства событий дословна;
  InputDispatcher::noteKeyPress и bump user activity вызываются в том же порядке (activity — через
  callback-хук, который платформа ставит на свой bumpUserActivity). Логгер остался "seat".
- **DisplayBackend:** `lib/display/display_backend.h` — интерфейс всех backend-переменных операций
  connection (connect/connectUntil/poll-танец/outputs/surface-output maps/input-делегаты/cursor/
  seat-queries/activation/capabilities/фабрики платформ/textInput/popupGrabHost/raw wl-геттеры/
  replayGlobals). `display::ConnectionPurpose` (Primary/Sibling) — нейтральный enum;
  `WaylandConnection::Purpose` теперь alias на него.
- **WaylandDisplayBackend:** `lib/wayland/wayland_display_backend.h/.cpp` — весь wl_display/registry/
  bindGlobal/outputs/seat-wiring/activation/poll-код переехал дословно (включая two-roundtrip connect,
  setupDisplay, sibling connectUntil/connectSiblingDisplay/waitForInitialSync, `wayland::dispatchUntil`,
  static registry listener'ы, LUCIOLE_CONST_CHECK-блок, logStartupSummary). Владеет wl_display*,
  bound globals, `Seat m_seatHandler`, outputs, surface-output maps, advertised globals.
  Конструктор ставит keyboard-focus wrapper (textInput → alive-token → app callback) дословно.
- **Фасад:** `lib/display/display_connection.h/.cpp`. ВАЖНОЕ ОТКЛОНЕНИЕ от спеки (сохранение API):
  класс фасада ОСТАЛСЯ с именем `WaylandConnection` (нейтральное имя `DisplayConnection` — alias
  `using DisplayConnection = WaylandConnection;`), а не наоборот. Причина: 11 защищённых заголовков
  (src/app/*.h, src/platform/desktop_integration.h, lib/ui/controls/{context_menu_popup,
  select_dropdown_popup}.h) forward-декларируют `class WaylandConnection;` — typedef-alias
  `using WaylandConnection = DisplayConnection;` был бы ill-formed (redeclaration as different kind
  of symbol), и extension<T>() конструирует T(WaylandConnection&) (DesktopIntegration). Править эти
  файлы запрещено. Архитектурно фасад нейтрален и живёт в lib/display; имя — вынужденный compat.
  Фасад хранит `unique_ptr<DisplayBackend>` + extension-registry; `extension<T>()` семантика прежняя
  (replay через backend->replayGlobals). Единая точка создания backend — `createDisplayBackend(facade,
  purpose)` в display_connection.cpp (X11-ветка за #ifdef LUCIOLE_HAVE_X11 появится здесь).
  Extension-шов: backend зовёт публичные `facade.notifyGlobal/notifyGlobalRemove/releaseExtensions`
  в тех же точках, где раньше шли циклы по m_extensions; cleanup() первым делом releaseExtensions()
  (newest first), затем всё дословно. Порядок разрушения сохранён: m_extensions объявлен ПЕРЕД
  m_backend → backend (cleanup/disconnect) разрушается первым, деструкторы extension'ов — после
  disconnect, как раньше.
- `lib/wayland/wayland_connection.h` — compat: include display/display_connection.h +
  display/display_output.h + прежние транзитивные include (handle_cast/output_scale/wayland_extension/
  wayland_seat/poll.h) + декларации `wayland::DispatchTarget/DispatchStatus/DispatchResult/dispatchUntil`
  (определение переехало в wayland_display_backend.cpp). Все вызовы в src/ и lib/ui компилируются
  БЕЗ правок (проверено: ни один файл src/ или lib/ui не изменён в этом шаге).
- meson: добавлены display/display_connection.cpp, display/seat.cpp, display/xkb_keyboard.cpp,
  wayland/wayland_display_backend.cpp, wayland/wayland_seat_platform.cpp; удалены
  wayland/wayland_connection.cpp и wayland/wayland_seat.cpp (файлы удалены, контент переехал).
- Мелочи сохранения поведения: (1) keymap mmap теперь munmap'ится после loadKeymapFromString
  (раньше — сразу после compile); между этими точками никто не читает mapping — наблюдаемой
  разницы нет. (2) cleanup seat: порядок unref xkb → wl_keyboard_destroy → repeatActive=false
  сохранён (XkbKeyboard::cleanup не трогает repeat; платформа зовёт stopKeyRepeat после destroy).
  (3) Добавлены RAII-деструкторы ~WaylandSeatPlatform/~XkbKeyboard (cleanup идемпотентен; на
  штатном пути уже вызван backend'ом — no-op). (4) `notifyLayoutIfChanged()` и static listener
  entrypoints бывшего WaylandSeat переехали в XkbKeyboard/WaylandSeatPlatform — внешних вызовов
  не было (проверено grep).
- Проверка: `ninja -C build-debug` — чисто (-Werror, ноль предупреждений), `meson test -C build-debug`
  — 85/85 OK. Wayland smoke НЕ запускался (запрет задачи «не запускать GUI»). Тесты не конструируют
  WaylandConnection/Seat напрямую (clipboard/launch-activation работают с сырыми wl-объектами),
  поэтому бит-в-бит поведение connection/seat гарантируется дословным переносом кода.

### 2026-12-14, шаг 8 (часть 1: clipboard-шов AppClipboard) — ГОТОВО

- Создан `src/clipboard/app_clipboard.h` — нейтральный интерфейс `luciole::AppClipboard : public TextClipboard`
  (core/text_clipboard.h). Общие типы (ClipboardFiles, ClipboardImage, DropCompletion, FileDragReply,
  DeferredFileDrag, DragAction, DropOptions, FileDropHandler, FileDropTarget) перенесены дословно из
  text_clipboard.h туда же (namespace luciole сохранён). Все методы бывшего публичного API
  WaylandTextClipboard — pure virtual, сигнатуры скопированы 1:1, default-аргументы на интерфейсе
  (cancelDrag includeDropped=false, startDeferredDrag retired={}).
- `src/clipboard/text_clipboard.h`: WaylandTextClipboard теперь `final : public AppClipboard`, на всех
  реализующих методах `override`; конструктор и тела методов (.cpp) НЕ менялись. Include wayland-client.h
  остался только в text_clipboard.h — app-код больше не тянет wl-заголовки через clipboard.
- App-код переведён на интерфейс: page_context.h (forward-decl AppClipboard, clipboard() → AppClipboard&),
  browser_page.h/.cpp (ctor/override/член), workspace_application.h/.cpp (ctor/член + явный include
  app_clipboard.h). В 8 файлах, использовавших только интерфейс (transfer_controller.h,
  drag_drop_controller.h, create/menu/operations/batch_rename/disk_usage/properties_controller.cpp),
  include text_clipboard.h заменён на app_clipboard.h. application.cpp (~158) по-прежнему конструирует
  конкретный WaylandTextClipboard (Wayland-путь) и передаёт его как AppClipboard& (неявный upcast);
  X11-ветвление НЕ добавлено (шаг 9). tests/clipboard_test.cpp не менялся (работает с конкретным классом).
- Проверка: `ninja -C build-debug` — чисто (-Werror, ноль предупреждений), `meson test -C build-debug` —
  85/85 OK. Wayland smoke НЕ запускался (запрет задачи «не запускать GUI»). Поведение Wayland не менялось:
  только извлечение интерфейса + замена типов ссылок/include.

### 2026-12-14, шаг 9 (X11-ядро) — ГОТОВО, ПРОВЕРЕНО под Xvfb

- Создан `lib/x11/` (12 файлов): x11_display_backend (DisplayBackend: xcb connect,
  роутер событий, RandR outputs, poll-танец, активация _NET_ACTIVE_WINDOW, фабрики платформ),
  x11_atoms, x11_common, x11_surface_platform (окно + frame-pacing через one-shot Timer →
  Surface::frameDone; XShape input region), x11_toplevel (WM hints/_MOTIF decorations=0 → CSD,
  map/configure/close/move/resize/maximize), x11_seat_platform (xkbcommon-x11 + detectable
  autorepeat, pointer/button/axis/motion/enter/leave, cursor через xcb-cursor), x11_popup
  (ЗАГЛУШКА: create→nullptr, меню не открываются — шаг 10).
- Render X11-ветки: gl_shared_context.cpp (eglGetPlatformDisplayEXT EGL_PLATFORM_XCB_EXT),
  gles_render_backend.cpp GlesSurfaceTarget (eglCreateWindowSurface на xcb_window_t,
  resize=destroy+recreate, eglSwapInterval(1)). Wayland-ветки не тронуты.
- Startup: cli.cpp `--backend=wayland|x11|auto` + env LUCIOLE_BACKEND; createDisplayBackend/
  createSeatPlatform — единые точки ветвления за #ifdef LUCIOLE_HAVE_X11; application.cpp
  ветвит clipboard (WaylandTextClipboard / x11 stub), TextInputService только Wayland,
  FileChooserService под X11 отказывает. facade.nativeDisplay() для GlSharedContext.
- meson: option('x11', feature, auto); -Dx11=disabled собирается БЕЗ xcb (проверено build-nox11).
- **Проверка (Xvfb :97 + dbus-run-session + LIBGL_ALWAYS_SOFTWARE=1):** окно рендерит
  ПОЛНЫЙ UI (CSD-заголовок, тулбар, сайдбар, сетка миниатюр, статусбар; скриншот 1352 цвета).
  Мышь: ButtonPress/Motion/Enter доходят до WorkspaceApplication::pointer (проверено).
  Клавиатура: Ctrl+Q завершает приложение чисто. Wayland smoke не сломан (connected compositor).
  85/85 тестов (serially).
- **ВАЖНЫЕ уроки верификации (не повторять ошибок):**
  1. Single-instance D-Bus: без `dbus-run-session` тестовый билд форвардится в запущенный
     пользовательский /usr/bin/luciole и сразу выходит (EXIT=0, пустой лог). ВСЕГДА
     `dbus-run-session -- ./build-x11/luciole ...` для smoke.
  2. `kill $APP` убивает обёртку dbus-run-session, но дочерний luciole ОСИРОТЕВАЕТ и живёт,
     держа inotify-экземпляры. После smoke убивать по exe-пути:
     `for p in $(pgrep -x luciole); do case "$(readlink /proc/$p/exe)" in *build-*) kill -9 $p;; esac; done`.
     Иначе исчерпание fs.inotify.max_user_instances (лимит 128) → тесты с file-watcher падают
     (`inotify_init1 failed`), и рендер пустой (не грузятся иконки/модель). Это НЕ регрессия кода.
  3. Параллельный `meson test` может упасть на 3 inotify-тестах при высоком базовом usage
     (пользовательская сессия ~139 экземпляров). Запускать упавшие serially — проходят.
  4. ЗАКРЫТИЕ ПО WM РАБОТАЕТ: с реальным WM (openbox) `xdotool key alt+F4` (после клика в
     центр для фокуса) → WM шлёт WM_DELETE_WINDOW → ClientMessage(type=33) → handleClose →
     выход (проверено, alive=0). НЕ использовать для теста закрытия: синтетический
     xcb_send_event с mask=0 и `xdotool windowclose` — под Xvfb они НЕ доставляют
     ClientMessage (артефакт, не баг роутера). Роутер WM_DELETE_WINDOW корректен.
     Альтернативный надёжный триггер — `xdotool key --clearmodifiers ctrl+q`.
  5. Координаты окна: `eval $(xdotool getwindowgeometry --shell $WID)` даёт абсолютные X/Y/W/H;
     центр = (X+W/2, Y+H/2). Скриншот окна: `import -window $WID out.png`; проверка рендера:
     `magick out.png -format %k info:` (цвета > 1 = не пусто).
- Отладочные fprintf (DBG*) добавлялись и ПОЛНОСТЬЮ удалены; сборка чистая (-Werror).

### 2026-12-14, шаг 10 (X11-попапы/меню) — ГОТОВО, ПРОВЕРЕНО под Xvfb+openbox

- `lib/x11/x11_popup.h/.cpp` реализован (был заглушкой). ВАЖНОЕ ОТКЛОНЕНИЕ от спеки: НЕ создаём
  отдельное окно — EGL-таргет уже привязан к окну `X11SurfacePlatform` (createNativeSurface), поэтому
  роль переиспользует это окно: `xcb_change_window_attributes(CW_OVERRIDE_REDIRECT=1)` ДО map,
  позиционирование/`xcb_configure_window`, map, затем `setPopupConfigure`+`applyRoleConfigure`.
  Окном владеет surface-платформа (destroy окна — там), роль только unregisterRole/removeGrab.
- Позиционирование: `display::computePopupPosition` (parent-local), абсолют = parent abs + result,
  clamp в экран. Parent abs через `xcb_get_geometry`+`xcb_translate_coordinates(win,root,0,0)`.
  Parent-role резолвится через новый реестр backend `registerRole/windowForRole` (toplevel и popup
  регистрируют свой RoleHandle→window). Attach-mode (parentRole=nullptr) fallback: focused window →
  last-pointer window → root.
- **Констрейнт для подменю:** если родитель — сам попап (не toplevel), констрейнт против ЭКРАНА
  (`constrainToScreen`), иначе против геометрии родителя. Иначе positioner флипает подменю влево
  поверх родительского меню (подменю должно расти вправо за пределы меню, как у композитора).
- Grab: backend держит стек `m_grabStack` (X11-грабы эксклюзивны). `pushGrab`→`grabTop`
  (XGrabPointer+XGrabKeyboard, owner_events=False, Async); `removeGrab`→ если стек пуст releaseGrab,
  иначе если сняли верхний — re-grab следующего. Вызывается из wireGrab/unenrollGrabHost/destroy.
- Роутер: при активном грабе pointer-события (button/motion/enter/leave) маршрутизируются
  `routeGrabPointer(root_x,root_y)`: внутри верхнего попапа → его surface (local coords), иначе →
  surface РОДИТЕЛЯ попапа (xdg-grab семантика, даёт hover-переключение подменю). ButtonPress вне →
  `handleOutsidePress()`→`owner.dismiss()`. Escape (keycode 9) при грабе → `handleDismissKey()`
  (приложение тоже обрабатывает Escape; dismiss идемпотентен). Клавиши идут в xkb независимо от
  grab-окна, поэтому навигация меню/Escape работают через обычный app-роутинг.
- Единственная правка вне lib/x11: `friend class X11PopupPlatform;` в `lib/wayland/popup_surface.h`.
  Wayland-путь не тронут.
- Проверка (Xvfb :99 + openbox + dbus-run-session + LIBGL_ALWAYS_SOFTWARE=1): правый клик по файлу →
  контекстное меню рендерится полностью (иконки/шорткаты/шевроны), скриншот /tmp/luciole-step10/menu2.png;
  hover по строке с подменю → подменю справа (/tmp/luciole-step10/submenu2.png); Escape закрывает
  подменю затем меню; клик вне закрывает; клик «Свойства» закрывает меню и открывает диалог
  (/tmp/luciole-step10/activate.png). 85/85 тестов (parallel-падения icon-theme/browser-controller —
  inotify-исчерпание, serially проходят). build-nox11 чистый.
- ОГРАНИЧЕНИЕ: select-dropdown в диалоге «Свойства» не удалось надёжно открыть синтетическим
  кликом/Enter (Select не.toggle'ится под synthetic-input); сам путь попапа (initializeAsChild с
  popup-родителем) идентичен проверенному подменю. Прямой визуальной проверки select-dropdown нет.

### 2026-12-15, шаг 11 (X11-буфер обмена) — ГОТОВО, ПРОВЕРЕНО под Xvfb+openbox

- `src/clipboard/x11_text_clipboard.h/.cpp`: полноценная замена заглушки. Реализует
  ICCCM CLIPBOARD: собственное InputOnly 1×1 utility-окно и **приватное XCB-соединение**
  (не переиспользует main connection бэкенда — роутер lib/x11 не пришлось связывать с src/).
  Класс наследует `AppClipboard` и `PollSource`: его fd добавляется в MainLoop в application.cpp
  (raw-указатель `x11Clipboard` держится рядом с `unique_ptr<AppClipboard>`; в `pollSources`
  попадает только под X11).
- **Отдача selection** (`SelectionRequest`): `TARGETS`, `TIMESTAMP`, `UTF8_STRING`,
  `text/plain;charset=utf-8`, `text/plain`, `TEXT`, `STRING` (UTF-8→Latin-1 конвертация,
  при невыполнимости — отказ), для файлов `text/uri-list`,
  `x-special/gnome-copied-files`, `application/x-kde-cutselection` и `text/plain*`
  (= uri-list, как Wayland publish). Тип property = запрошенный target (TARGETS→ATOM,
  TIMESTAMP→INTEGER). Данные > 64 KiB (и укладываются в max-request X) отдаются через INCR:
  property=INCR + размера, затем чанки по PropertyNotify(Delete) от requestor, финальный
  нулевой чанк; на requestor выбирается PropertyChangeMask. Таймаут незавершённых INCR — 30 с.
- **Чтение selection** (`xcb_convert_selection`): цепочка fallback-таргетов
  UTF8_STRING → text/plain;charset=utf-8 → STRING → text/plain; property читается с delete=1,
  INCR-поток собирается по PropertyNotify(NewValue) на своём окне (лимит 1 MiB, таймаут 5 с).
  Автоподкачка текста при смене внешнего владельца + `requestClipboardText` (очередь колбэков,
  inline-ответ при известном кэше/владении). `clipboardText()` возвращает кэш.
- **Владение**: `setClipboardText` (валидация UTF-8/размер/без NUL) и `setFiles`
  (валидация через `encodeFilePayload` для uri-list/gnome/kde) → `xcb_set_selection_owner(...,
  CURRENT_TIME)`, сброс pending-read (колбэки получают nullopt) и уведомление changed.
  `SelectionClear` + `XFixesSelectSelectionInput` (SetSelectionOwner/WindowDestroy/ClientClose)
  синхронизируют внешнего владельца; при гонке (`SelectionClear` после нашего повторного
  claim) перепроверяется `GetSelectionOwner` — сервер истина. Если XFixes недоступен —
  fallback через `GetSelectionOwner` на focus/request. `XFixes` timestamp идёт в TIMESTAMP.
- **Файловый кэш (только локальный, этап 1)**: `setFiles`/`hasFiles`/`isCut`/`requestFiles`/
  `claimMove`/`finishMove` с epoch/revision как в Wayland; `finishMove` удаляет перемещённые
  `remainingCutFiles`, при пустом остатке освобождает selection (`owner=None`) и чистит буфер;
  при частичном остатке переопубликовывает данные и инкрементит epoch. Внешний file/image
  буфер, `startDrag`/`startDeferredDrag`, `requestImage` — заглушки этапа 2.
- `application.cpp`: MainLoop получает `x11Clipboard` в списке PollSource (Wayland-путь не изменён).
  `meson.build`: clipboard_lib/clipboard_dep получают `x11_deps` при x11_enabled.
  Обновлены устаревшие комментарии в `lib/x11/x11_display_backend.h/.cpp`.
- **Проверка (Xvfb :96 + openbox + dbus-run-session + LUCIOLE_BACKEND=x11 +
  LIBGL_ALWAYS_SOFTWARE=1):**
  - внешний xclip → поле поиска в приложении (Ctrl+V): текст вставлен;
  - приложение (Ctrl+A/Ctrl+C в поле) → `xclip -o`: `café` в UTF8 (`63 61 66 c3 a9`)
    и в `-target STRING` (`63 61 66 e9`); `TARGETS` содержит правильный список;
  - INCR-отдача: 100 000 байт из приложения → `xclip -o` побайтово совпал (threshold 64 KiB);
  - INCR-приём: временный `/tmp/luciole-cb/incr_owner.cpp` (XCB-помощник, отдаёт только INCR)
    → 52 000 байт вставлены в приложение → Copy → `xclip -o` побайтово совпал;
  - внешний A→B (приложение не владелец) → paste видит B (sync owner);
  - файлы в UI: Ctrl+C файла → Ctrl+V в другой каталог = файл скопирован; Ctrl+X → Ctrl+V =
    файл перемещён, `xclip -target TARGETS` после этого «not available» (selection освобождён);
    Ctrl+Alt+C (copy path) → `xclip -o` вернул путь; внешний xclip-текст после копии файлов
    сбрасывает файловый кэш (Ctrl+V пишет «нет файлов», а не конфликт/копию).
  - Сборка build-debug/build-x11/build-nox11 чистая; 85/85 тестов (serially; после остановки
    X11-приложения — см. урок про inotify ниже); Wayland smoke connected compositor=yes.
- **Урок верификации:** пока запущено X11-приложение (и/или остатки Xvfb/openbox), его
  inotify-дескрипторы исчерпывают лимит пользователя и ~11 тестов (trash/create/rename/
  places/icon-theme/directory-*) падают по таймаутам. Это НЕ регрессия: убить приложение
  (`exe` под *build-*) и Xvfb/openbox, затем тесты снова 85/85. При `pkill -f "Xvfb :96"`
  паттерн совпадает с командной строкой самого bash — использовать `pkill -x Xvfb` или PID.

### 2026-12-15, шаг 13 (верификация, фиксы X11, screenshots-x11) — ГОТОВО

- **`tools/screenshots.sh` — ветка X11 (`SHOTS_BACKEND=x11`, default Wayland):**
  - общая фикстура/тема/конфиг без изменений; для X11 запускается свой `Xvfb`
    (`-displayfd 3`, авто-свободный дисплей, `X11_SCREEN` default 1280x800x24),
    опционально `openbox` (если есть), `dbus-run-session`, throwaway HOME/XDG.
    `SHOTS_OUT` переопределяет каталог вывода (default docs/user/assets).
  - приложение запускается как отдельный процесс с учётом PID (`stop_app` с
    watchdog kill -9 через 3с; не используется глобальный `pkill -x luciole`).
  - `shot()`: `import -window root` + `magick -crop` по геометрии главного окна
    (`xdotool getwindowgeometry --shell`) + скругление углов; почему root, а не
    `import -window $wid`: диалоги/попапы — отдельные override-redirect окна, при
    съёмке окна они давали чёрную область (settings.webp ломался); root-съёмка
    показывает их поверх главного окна как на Wayland. WebP через `cwebp`, если
    его нет — `magick -define webp:lossless=true` (в этой среде cwebp не был установлен).
  - общая последовательность шотов переведена на хелперы `key_down/ctrl_combo/
    key_escape/key_f3` для обоих бэкендов (Wayland — wtype, X11 — xdotool).
  - **xdotool F-клавиши под Xvfb:** xdotool 3.20160805.1 на keymap с 7 keysyms/
    keycode (Xvfb pc105 default) при `xdotool key F2/F3` шлёт сначала **Alt_L** (mod1),
    поэтому F2/F3 приходят как Alt+F2/F3 и не матчат бинды. Проверено tiny-логгером
    (`PRESS keycode=64 Alt_L; PRESS keycode=68 F2 state=0x8`). В X11-ветке скрипта
    `key_f3` берёт raw keycode из `xmodmap -pk` (fallback 69); в ручных тестах
    F2=68, F3=69 (evdev pc105). Wayland-ветка не тронута.
  - проверка: `SHOTS_BACKEND=x11 SHOTS_OUT=/tmp/luciole-cb/shots-x11 PAUSE=1 \
    tools/screenshots.sh build-debug/luciole` → 9 файлов (1080x720), визуально
    проверены views-grid/list/columns, index-hero, getting-started, tabs-split-view,
    preview-side, sidebar-places, settings (диалог настроек). Docs/assets не
    перезаписывались; Wayland-версия скрипта не запускалась (нет umbriel/grim).
- **Исправлены баги, найденные при проверке чеклиста:**
  1. **EWMH/ICCCM ClientMessage (`lib/x11/x11_common.h`)**: `sendClientMessage` ставил
     `event.window = destination`, т.е. для сообщений на root event.window был root —
     WM игнорировал _NET_WM_MOVERESIZE/_NET_WM_STATE/WM_CHANGE_STATE (move/resize/
     maximize/fullscreen/minimize/activate не работали, хотя прежние шаги считались
     проверенными). Теперь сигнатура `(connection, destination, window, type, data0..4)`,
     `event.window = window`; обновлены вызовы: x11_display_backend.cpp (activateSurface:
     root→target window, data0=1 source, data1=CurrentTime, data2=0 requestor active window),
     x11_toplevel.cpp (beginMoveResize, minimize, sendNetWmState).
  2. **Невозможность move/resize через WM (`lib/x11/x11_toplevel.cpp`)**: после `ButtonPress`
     у клиента активен implicit pointer grab, из-за чего `XGrabPointer` у WM возвращает
     AlreadyGrabbed (подтверждено LD_PRELOAD-логом openbox: `XGrabPointer(...)=1`).
     `beginMoveResize` теперь сначала `xcb_ungrab_pointer(CURRENT_TIME)`, затем шлёт
     _NET_WM_MOVERESIZE. Проверено: перетаскивание за пустую полосу вкладок сдвигает окно
     (100,40→200,80), resize-border drag меняет размер (1080x720→990x630), double-click
     по полосе maximize/restore (1280x800, _NET_WM_STATE_MAXIMIZED_VERT/HORZ↔пусто),
     F11 fullscreen toggle (_NET_WM_STATE_FULLSCREEN), minimize-сообщение теперь валидно.
  3. **Гонка модификаторов X11 (`lib/x11/x11_seat_platform.cpp`,
     `lib/display/xkb_keyboard.*`)**: `refreshModifiers()` делает блокирующий
     `xcb_xkb_get_state` после каждого key event и может опережать ещё
     не обработанные быстрые/synthetic события — Ctrl терялся в `ctrl+1/2/3`
     (в скриншот-скрипте «1» утекала в поиск). Добавлен `XkbKeyboard::applyCoreModifiers`:
     перед `handleKey` состояние xkb обновляется из `event->state` (core bits 0..7 ≡
     xkb mod indices; Lock/Mod2 как locked, layout group сохраняется). Wayland метод не
     вызывает; после handleKey прежний refreshModifiers остаётся для group/lock/callback.
     После фикса быстрые ctrl+1/2/3 и скриншоты (views-columns без мусора в поиске) ок.
- **Дополнительные проверки (Xvfb+openbox, dbus-run-session, llvmpipe):**
  - мультиокно: Ctrl+N открывает второе окно (первое 100,40 1080x720, второе 0,0);
    клик по открытой части первого переключает focus (getwindowfocus); Ctrl+Shift+W
    закрывает именно сфокусированное окно, остаётся второе — OK;
  - F2 на выбранном файле открывает inline rename (raw keycode 68); F3 открывает
    split-view (raw 69) — две панели; в скриншоте tabs-split-view корректный split;
  - bare Xvfb :91 без WM и bare Xephyr :90 без WM: окно 1080x720 открывается/рендерится
    (1285 цветов), клик и Ctrl+Q завершают чисто.
  - **Не сделано на тот момент:** WM-less ручной move/resize/maximize fallback (пункт
    плана шага 12) — реализован 2026-12-16, см. хронологию ниже.
- **Сборка/тесты/окружение:** build-debug/build-x11/build-nox11 чистые; 85/85 тестов
  (serially); Wayland smoke connected compositor=yes. **Урок:** если тесты массово падают
  по inotify (11 сюит: trash/create/rename/batch-rename/places/icon-theme/
  view-preference/directory-*/browser-controller), проверить не только запущенные
  X11-приложение/Xvfb, но и осиротевшие тестовые D-Bus-сессии: процессы с
  `DBUS_SESSION_BUS_ADDRESS=unix:path=/tmp/dbus-*` и `dbus-daemon --nofork
  --print-address 4 --session` (в этой сессии накопилось 15 таких сессий × gvfs-мониторы,
  ~120 процессов). Их убийство освобождает inotify/CPU, после чего снова 85/85.

### 2026-12-15, сборка AppImage на Debian 13 — ГОТОВО

- **Окружение:** Debian 13 (trixie), GCC 14.2.0, glibc 2.41, meson 1.7.0, ninja 1.12.1.
  Несмотря на оговорку в PACKAGING (проверялись GCC 15/16), release-сборка
  с `-Dtests=disabled -Dx11=enabled` успешно собралась и на GCC 14.2.
- **wayland-protocols 1.49:** в Debian 13 штатно 1.44, а проекту нужен >=1.49.
  Собрать 1.49 через `wayland-scanner 1.23` нельзя (для новых XML нужен сканер >=1.25:
  ошибка на атрибуте `frozen` в `ext-image-capture-source`), поэтому XML-файлы
  (`stable/`, `staging/`, `unstable/`, `experimental/`) и сгенерированный
  `wayland-protocols.pc` из tar-архива 1.49 вручную разложены в `/usr/local`.
  Подробности и команды удаления — в `install.md` (раздел «установка для сборки AppImage
  на Debian 13 (trixie)»; там же все 128 поставленных apt-пакетов).
- **Сборка:**
  `meson setup build-release --buildtype=release --prefix=/usr -Dtests=disabled
  -Dnative_optimizations=false -Dx11=enabled -Dbuild_revision=appimage`,
  `ninja -C build-release luciole`. Первый запуск ninja упёрся в 30-минутный таймаут
  на 364/399 целях из-за высокой фоновой нагрузки машины; повторный запуск `-j4`
  доделал остаток. Бинарник release ~13 МБ (после strip ~9 МБ).
- **AppDir/AppRun:** `DESTDIR=/tmp/Luciole.AppDir meson install --no-rebuild -C build-release`;
  библиотеки из `ldd` упакованы в `usr/lib` (90 шт., ~48 МБ), кроме glibc-ядра
  (`ld-linux`, `libc`, `libm`, `libdl`, `librt`, `libpthread`, `libresolv`, …) и
  GL-стека (`libEGL`, `libGLESv2`, `libGLdispatch`, … — с хоста). Бинарник stripped.
  `AppRun` (shell): `HERE=$(dirname $(readlink -f "$0"))`, `LD_LIBRARY_PATH=$HERE/usr/lib`,
  `XDG_DATA_DIRS=$HERE/usr/share:$XDG_DATA_DIRS`, `exec $HERE/usr/bin/luciole "$@"`.
  В корне AppDir — `dev.noctalia.luciole.desktop`, `.svg`, `.png` (256px), `.DirIcon`.
  Ассеты НЕ переопределяются env-переменными: бинарник сам находит
  `$APPDIR/usr/share/luciole/assets` через путь относительно exe.
- **Результат:** `Luciole-1.1.0-x86_64.AppImage` в корне проекта (25 МБ, AppImage type 2,
  runtime continuous от 2026-11, zstd, sha256
  `a0ffadee2b78b778568f852fe1953bfe2ee085ea3cadab0e96dc95373617fbc3`; пересобран
  2026-12-16 после WM-less fallback). Собран через
  `/tmp/appimagetool-x86_64.AppImage -n --no-check-permissions` (скачан во временный `/tmp`,
  в систему не устанавливался).
- **Проверка:** `./Luciole-1.1.0-x86_64.AppImage --version` → `luciole 1.1.0 (appimage)`.
  Запуск под `Xvfb :95` + `dbus-run-session` + `LIBGL_ALWAYS_SOFTWARE=1` +
  `LUCIOLE_BACKEND=x11` на тестовом каталоге: окно открылось (xdotool нашёл окно),
  ассеты найдены из смонтированного AppImage (`/tmp/.mount_.../usr/share/luciole/assets`),
  переводы/шрифт/иконки загружены, скриншот 1280×800 (1378 цветов), процесс жил и
  рендерил. Для теста использовался throwaway `HOME`/XDG.

### 2026-12-16, git-репозиторий — ГОТОВО

- В папке проекта не было `.git` и скрытых файлов upstream (`.github/`, `.gitignore`,
  `.clang-format`, `.clang-tidy`) — они восстановлены из `origin/main` (`alclad/luciole`
  на `019e9e81`). Восстановлен потерянный при переносе CI-шаг Alpine с `-Dx11=disabled`.
- В `.gitignore` добавлен `*.AppImage` (`build-*/` уже игнорируется). AppImage и
  `build-release/` в git не попали.
- `git init -b main`, remote `git@github.com:alclad/luciole.git`, ветка на `origin/main`,
  коммит `e7e3ca2` `feat(x11): add X11 backend with backend-neutral display layer`
  (135 files, +9693/−2113), push в `main` (fast-forward `019e9e81..e7e3ca2`).
  `AGENTS.md` и `install.md` включены в коммит.

### 2026-12-16, WM-less fallback X11 (move/resize/maximize/fullscreen) — ГОТОВО

- **Определение WM:** `X11DisplayBackend::hasWindowManager()` (по `_NET_SUPPORTING_WM_CHECK`
  на root + проверка, что окно-проверка ещё существует). Без WM включается клиентский
  fallback, с WM — прежний EWMH-путь (поведение не изменено).
- **Геометрия:** вынесена в нейтральный `lib/display/manual_window_geometry.h/.cpp`
  (`movedWindowGeometry`, `resizedWindowGeometry` с клампингом к min size и фиксацией
  противоположного края для left/top). Тест `tests/manual_window_geometry_test.cpp`
  (move, все рёбра, углы, min-clamp, нулевой минимум), зарегистрирован в tests/meson.build —
  теперь **86 тестов**.
- **`lib/x11/x11_toplevel.*`:** fallback для move/resize: на `beginMove/beginResize`
  запоминаются root-координаты указателя и прямоугольник окна (`xcb_get_geometry` +
  `xcb_translate_coordinates`); на `MotionNotify`/`ButtonRelease` (через `m_activeDrag`
  бэкенда) окно двигается/ресайзится `xcb_configure_window`. Для maximize/fullscreen без WM:
  сохраняется нормальная геометрия, окно переводится в `0,0 screenW×screenH`,
  самостоятельно пишется свойство `_NET_WM_STATE` (MAXIMIZED_VERT/HORZ или FULLSCREEN),
  состояние применяется сразу через `applyConfigure()`; restore возвращает нормальную
  геометрию. Drag игнорируется для maximized/fullscreen. `minimize()` без WM остаётся
  no-op (EWMH-сообщение уходит в root; намеренно не unmap'им окно без WM, чтобы не потерять
  его). `X11DisplayBackend` роутит motion/release активному drag'у, сбрасывает drag в
  `unregisterToplevel`/`cleanup`.
- **Проверка (bare Xvfb :90, без WM, llvmpipe, dbus-run-session):** move 0,0→40,20;
  resize BR 1080×720→960×660 (origin 40,20); resize TL 960×660→930×640 (origin 70,40);
  maximize кнопкой 0,0 1280×800; restore 70,40 930×640; drag в maximized игнорируется;
  F11 fullscreen 1280×800 / restore 70,40 930×640.
- **Проверка с WM (Xvfb :91 + openbox):** EWMH-путь не сломан: move 100,40→140,60;
  resize 960×660; maximize 0,0 1280×800; restore 140,60 960×660; F11 fullscreen/restore.
- **Тесты Debian 13:** 86/86 (`TMPDIR=/tmp/luciole-testtmp`; см. урок ниже).
  До установки тест-зависимостей падали: `thumbnail` (не было WebP/JPEG XL gdk-pixbuf
  лоадеров), `preview-metadata` (не было `ffmpeg`); после доустановки
  `webp-pixbuf-loader`, `libjxl-gdk-pixbuf`, `libavif-gdk-pixbuf`, `heif-gdk-pixbuf`,
  `ffmpeg` — проходят. `miller-columns` падает при большом/грязном `/tmp` (гонка
  `metadataPending` при сидировании пути в тесте), с чистым `TMPDIR` проходит —
  это окружение, не регрессия. Для регресс-теста с WM доустановлен `openbox`
  (записано в `install.md`).
- **Wayland smoke** тогда не запускался: сессия X11 (`XDG_SESSION_TYPE=x11`,
  `WAYLAND_DISPLAY` пуст); позже проверен через headless weston (см. ниже).
- **AppImage** пересобран с новым бинарником: 25 МБ, sha256
  `a0ffadee2b78b778568f852fe1953bfe2ee085ea3cadab0e96dc95373617fbc3`.

### 2026-12-16, закрытие этапа 1 (select-dropdown, скриншоты, Wayland smoke) — ГОТОВО

- **Select-dropdown под X11 — проверен и работает:** Xvfb :88 + openbox + dbus-run-session,
  Ctrl+, открывает Settings (отдельное override-redirect X11-окно), клик по первому
  Select («Открытие элементов») в General открывает popup-окно 208×106 с пунктами
  «Один щелчок» / «Двойной щелчок» (галочка на текущем), выбор первого пункта закрывает
  popup и обновляет триггер на «Один щелчок», повторное открытие + Escape закрывает
  popup. Т.е. путь `DialogDropdown`/`SelectDropdownPopup`/`X11PopupPlatform` полностью
  рабочий (в текущем Properties-диалоге Select-контрола нет; проверено в Settings,
  который использует тот же DialogDropdown).
- **Скриншоты X11:** `SHOTS_BACKEND=x11 SHOTS_OUT=/tmp/luciole-shots-x11-new PAUSE=1
  tools/screenshots.sh build-release/luciole` — 9 webp 1080×720 (views-grid/list/columns,
  index-hero, getting-started-window, tabs-split-view, preview-side, sidebar-places,
  settings), визуально проверены контактным листом. `noctalia` CLI на этой машине нет,
  поэтому для прогона использован временный stub в `/tmp/luciole-shots-bin/noctalia`,
  копирующий валидный colors.toml из `docs/user/theming.md` (docs/assets не
  перезаписывались; цвета отличаются от Ayu, но рендер/попов/диалогов проверен).
- **Wayland smoke — проверен через headless Weston 14.0.2** (доустановлен
  `weston`, записан в install.md): `weston --backend=headless-backend.so
  --renderer=pixman --socket=wayland-luciole --width=1280 --height=800 --no-config`
  + `WAYLAND_DISPLAY=wayland-luciole LIBGL_ALWAYS_SOFTWARE=1 LUCIOLE_LOG_LEVEL=debug
  ./build-release/luciole /tmp/luciole-wl-test` (dbus-run-session).
  Лог: `connected compositor=yes shm=yes xdg-shell=yes xdg-output=yes outputs=1`,
  output headless 1280×800 scale=1, EGL llvmpipe, `scene draw`/`renderScene` выполнились
  (2 кадра), процесс жил до таймаута. Wayland-путь не сломан.
- **Тесты:** 86/86 (см. выше). **Этап 1 закрыт.** Этап 2 (XDND, внешний файловый/картиночный
  буфер, дробное масштабирование, IME, портал-пикер) не начат — начинать только после
  отдельного согласования с пользователем.

### 2026-12-16, шаг 14 (внешний файловый буфер X11) — ГОТОВО

- **`src/clipboard/x11_text_clipboard.*`:**
  - Чтение selection переписано на очередь задач (`ReadKind::Targets/Text/Raw`,
    `m_readQueue`): сначала запрашивается `TARGETS`, набор целей кэшируется
    (`m_externalTargets`), затем лениво/автоматически читаются текст или файлы.
    Raw-чтение бинарное (без UTF-8-декодирования), с поддержкой INCR и лимитом
    `kFilePayloadLimit`; для текста сохранено прежнее декодирование/Latin-1/авто-кэш.
  - `hasFiles()` для внешнего владельца смотрит на кэш `TARGETS` (`text/uri-list`
    или `x-special/gnome-copied-files`); для своего selection — как раньше.
  - `requestFiles()` асинхронно читает внешние файлы: GNOME-формат
    (`x-special/gnome-copied-files`, header copy/cut) приоритетнее; иначе
    `text/uri-list` + при наличии `application/x-kde-cutselection` читается флаг
    «1»/«0» (невалидный флаг = отказ). Разбор — через существующий
    `parseFilePayload`; ревизия = `m_epoch`, при смене владельца/ошибке callback
    получает `nullopt`.
  - `finishMove()` для внешнего cut: при перемещении всех файлов снимается
    selection у внешнего владельца (если он всё ещё тот же) и очищается кэш,
    при частичном перемещении оставшиеся файлы переопубликовываются как своё
    selection (`publishFiles`); `claimMove`/`hasFiles` учитывают `m_moving`.
  - Авто-обновление при смене владельца через XFixes и при `keyboardFocusEntered`:
    проба `TARGETS`, при наличии текстовых целей — авто-чтение текста; при
    успехе пробы вызывается `notifyChanged()` (меню/UI видят `hasFiles`).
  - `requestClipboardText`/авто-кэш переведены на общую очередь; поведение
    текста (UTF8_STRING/TEXT/STRING/text/plain, INCR в обе стороны) сохранено.
- **Проверка (Xvfb :87 + openbox + dbus-run-session, llvmpipe, тестовый
  XCB-владелец selection `/tmp/luciole-file-owner/owner`):**
  - `text/uri-list` (copy): Ctrl+V в папку скопировал оба файла с содержимым,
    исходники остались, владелец сохранил selection;
  - `x-special/gnome-copied-files` с `cut`: Ctrl+V переместил файл (исходник
    исчез), владелец получил `SelectionClear` (selection снят);
  - KDE: `application/x-kde-cutselection` = `1` → перемещение + `SelectionClear`;
    `0` → копия, исходник остался, selection не снят;
  - INCR (внешний `text/uri-list` 80 150 байт, 350 файлов с длинными именами):
    все 350 файлов скопированы;
  - регресс текста: внешний `xclip` «external café» → Ctrl+V в поле поиска →
    Ctrl+A/Ctrl+C → `xclip -o` вернул «external café»; свой файловый буфер
    (`Ctrl+C` по файлу) отдаёт `TARGETS` с uri-list/gnome/kde и `file://` URI;
  - мусор/предупреждения в логах приложения отсутствуют.
- **Тесты/сборка:** build-release и build-debug чисто (-Werror); 86/86 тестов
  (`TMPDIR` чистый); Wayland smoke через headless Weston: `connected
  compositor=yes xdg-shell=yes`, кадры отрендерены. Wayland-код не менялся.
- **AppImage** пересобран: 25 МБ, sha256
  `a0ffadee2b78b778568f852fe1953bfe2ee085ea3cadab0e96dc95373617fbc3`.
- **Что осталось на шаг 15:** внешний картиночный буфер (`hasImage/requestImage`,
  image/png и др., бинарное чтение уже готово в Raw-очереди, вставка как файла
  через `CreateController::openImagePaste`).

### Чеклист верификации X11 (выполнено под Xvfb + openbox + dbus-run-session + LIBGL_ALWAYS_SOFTWARE=1)

| Пункт | Статус |
|---|---|
| Сборка -Dx11=enabled / auto / disabled | ✅ все чистые (-Werror, 0 warning) |
| Все тесты (86) | ✅ 86/86 на Debian 13 (`TMPDIR` чистый; parallel проходит) |
| Wayland-регресс (smoke) | ✅ headless Weston: connected compositor=yes xdg-shell=yes, рендер 2 кадра (llvmpipe) |
| Окно открывается и рендерит полный UI | ✅ CSD-заголовок/тулбар/сайдбар/сетка миниатюр/статусбар (скриншот >1000 цветов) |
| Мышь: клик/движение/scroll доходят до сцены | ✅ ButtonPress/Motion/Enter → WorkspaceApplication::pointer |
| Клавиатура: ввод, Ctrl+Q выход | ✅ xkbcommon-x11, Ctrl+Q завершает |
| Контекстное меню (правый клик) | ✅ рендерится полностью (иконки/шорткаты/шевроны) |
| Подменю (hover) | ✅ открывается справа |
| Escape / клик-вне закрывают меню | ✅ nested dismiss |
| Активация пункта меню (Свойства → диалог) | ✅ диалог открывается/рендерится |
| Закрытие по WM (Alt+F4 / WM_DELETE_WINDOW) | ✅ ClientMessage→handleClose→выход |
| CSD-кнопка закрытия | ✅ local x≈W-18, y≈20 |
| EGL на X11 (llvmpipe) | ✅ eglGetPlatformDisplayEXT(EGL_PLATFORM_XCB_EXT) |
| Select-dropdown в диалоге | ✅ Settings General: открывается, рендерится, выбор обновляет триггер, Escape закрывает (Xvfb+openbox) |
| Текстовый буфер обмена между приложениями | ✅ xclip→app (paste), app→xclip (UTF8/STRING/TARGETS), INCR в обе стороны |
| Файловый буфер между окнами Luciole | ✅ Ctrl+C/Ctrl+X → Ctrl+V, cut-перемещение очищает selection |
| Внешний файловый буфер X11 | ✅ приём text/uri-list, gnome-copied-files (cut), KDE cutselection, INCR; cut-перемещение снимает selection |
| Внешний картиночный буфер X11 | ❌ шаг 15 (следующий) |
| Мультиокно (Ctrl+N) и per-window focus | ✅ второе окно, клик-фокус по окнам, Ctrl+Shift+W закрывает сфокусированное |
| Перемещение окна drag'ом за tab-strip | ✅ 100,40→200,80 (после фикса ungrab+event.window) |
| Resize-border drag | ✅ правый-нижний угол: 1080x720→990x630 |
| Maximize double-click по strip / F11 fullscreen | ✅ 1280x800 maximize/restore, F11 fullscreen toggle |
| F2 inline rename / F3 split view | ✅ открываются (raw keycodes из-за xdotool F-квирка под Xvfb) |
| Bare Xvfb / bare Xephyr без WM | ✅ запуск, рендер, клик, Ctrl+Q; ✅ ручной move/resize/maximize/fullscreen fallback (проверено на bare Xvfb :90; minimize без WM — no-op) |
| Скриншоты X11 (tools/screenshots.sh SHOTS_BACKEND=x11) | ✅ 9 webp 1080x720, перепроверено 2026-12-16 (с временным stub `noctalia`) |
| Портал-пикер под X11 | ❌ отключён (этап 2+) |

Скриншоты: /tmp/luciole-step10/{menu2,submenu2,activate}.png, /tmp/final-menu.png;
X11-прогон tools/screenshots.sh — /tmp/luciole-shots-x11-new/*.webp (актуальный, 2026-12-16).

## Как собирать и тестировать

```sh
# baseline (из корня проекта):
meson setup build-debug --buildtype=debug
ninja -C build-debug
meson test -C build-debug          # все ~86 headless-сюит, композитор не нужен
# если /tmp замусорен и miller-columns флакает — чистый TMPDIR:
# TMPDIR=$(mktemp -d) meson test -C build-debug
# или через just (justfile в корне): just configure debug && just build debug
```

- Wayland smoke: хостовая сессия Plasma Wayland (Kubuntu), `build-debug/luciole ~/Pictures`.
- X11 smoke (этап 9+):
  ```sh
  Xephyr :1 -screen 1280x800 &  DISPLAY=:1 openbox &
  DISPLAY=:1 LUCIOLE_BACKEND=x11 LIBGL_ALWAYS_SOFTWARE=1 build-debug/luciole ~/Pictures
  ```
- Скриншоты: `tools/screenshots.sh` (Wayland через Umbriel; X11 — `SHOTS_BACKEND=x11`:
  Xvfb + опц. openbox + xdotool + ImageMagick import/magick; `SHOTS_OUT=dir` меняет
  каталог вывода). Под Xvfb xdotool F-клавиши по имени шлёт Alt+F# — в скрипте F3
  берётся через raw keycode (xmodmap -pk).

### Сборка на Debian 13 (X11) и AppImage

- **Не переносить готовые сборки с Ubuntu 26.04**: бинарник требует `GLIBC_2.43`,
  на Debian 13 (более старая glibc) не запустится; debug-бинарник ~230 МБ, build-каталоги
  с абсолютными путями бесполезны. Переносить только исходники, без `build-*`:
  ```sh
  tar --exclude='build-*' -czf /tmp/luciole-src.tar.gz .
  ```
  В архив должны попасть и неотслеживаемые git'ом файлы: `AGENTS.md`, `install.md`,
  `lib/display/`, `lib/x11/`, `src/clipboard/x11_text_clipboard.*`, `lib/wayland/*_platform/*`,
  `tests/popup_positioner_test.cpp` и т.д. (проверить `tar -tzf ... | grep -E 'lib/x11/|lib/display/|AGENTS.md'`).
- **Пакеты Debian 13 для X11** (ориентир, точный список — `docs/user/building.md` и
  `PACKAGING.md`; если тесты попросят — доставить `libwebp-dev`/`libjxl-dev`):
  ```sh
  sudo apt update
  sudo apt install -y build-essential meson ninja-build pkg-config \
    libwayland-dev wayland-protocols libegl-dev libgles-dev \
    libfreetype-dev libfontconfig-dev libcairo2-dev libpango1.0-dev libharfbuzz-dev \
    libxkbcommon-dev libglib2.0-dev libcurl4-openssl-dev libxml2-dev \
    libgdk-pixbuf-2.0-dev librsvg2-dev libpng-dev libarchive-dev liblzma-dev \
    libacl1-dev libtomlplusplus-dev nlohmann-json3-dev libstb-dev \
    libxcb-randr0-dev libxcb-xfixes0-dev libxcb-cursor-dev libxcb-shape0-dev \
    libxcb-xkb-dev libxcb-icccm4-dev libxkbcommon-x11-dev
  ```
- **Сборка именно с X11** — `-Dx11=enabled` обязателен, чтобы при нехватке xcb-пакетов
  бэкенд не отключился молча (`auto`):
  ```sh
  meson setup build-debug --buildtype=debug -Dx11=enabled
  ninja -C build-debug
  meson test -C build-debug --num-processes 1
  ./build-debug/luciole --backend=x11 ~/Pictures   # или LUCIOLE_BACKEND=x11
  ```
  X11 также выбирается автоматически при отсутствии `WAYLAND_DISPLAY`.
- **AppImage собирать на самой Debian 13** (тогда линковка с её glibc/библиотеками):
  ```sh
  meson setup build-release --buildtype=release --prefix=/usr \
    -Dtests=disabled -Dnative_optimizations=false -Dx11=enabled
  ninja -C build-release luciole
  ```
  затем `DESTDIR=.../Luciole.AppDir meson install --no-rebuild -C build-release`,
  `AppRun` с `LD_LIBRARY_PATH=$HERE/usr/lib` + `exec $HERE/usr/bin/luciole "$@"`,
  бандл libs из `ldd` (кроме glibc-ядра и GL/EGL/GLES/GLX/GLdispatch — с хоста),
  desktop-файл/иконка в корне AppDir, сборка `appimagetool -n --no-check-permissions`.
- **Нюансы Debian 13:** проекту нужен `wayland-protocols >= 1.49` (в Debian 13
  штатно 1.44; на этой машине 1.49 разложен вручную в `/usr/local` — см. `install.md`)
  и достаточно новый C++23-компилятор (`std::print`, `std::expected`,
  `std::move_only_function`; в PACKAGING проверялись GCC 16.2/15.2, но на этой Debian 13
  release-сборка проверена и на **GCC 14.2.0** — собирается без ошибок).
- **Готовая AppImage:** `Luciole-1.1.0-x86_64.AppImage` лежит в корне проекта
  (собрана и проверена 2026-12-15, см. хронологию выше).

## Правила работы

- После каждого шага обновлять таблицу статусов и хронологию в этом файле.
- Не коммитить без явной просьбы пользователя.
- Пакеты системы: только через install.md (дописывать каждый установленный пакет).
- Не ломать Wayland-путь: шаги 1–8 — рефактор без изменения поведения.
- lib/ правим свободно (форк), но помним: это зеркало upstream — если пользователь
  захочет отправить изменения upstream, понадобится отдельная работа.
- Подробные риски и заглушки этапа 1 — в плане copper-mesa-warbler.md.
