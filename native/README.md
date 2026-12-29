# Industrial Device Monitoring & Test Automation Suite

Production-style, **native Windows desktop application** written in **strict C++11, MFC Feature Pack, Win32 API, STL, SQLite (WAL), CMake, and Google Test**.

> **Status**: All 9 incremental phases (**Phases 0–8**) complete — Windows-only native solution with zero web wrappers or mocked MFC classes.

---

## Architecture Overview (4-Layer Clean Architecture)

```text
+-------------------------------------------------------------------+
|  Presentation Layer (native/src/ui — MFC Feature Pack / GDI+)     |
|  CIdmsApp · CMainFrame · CLoginDlg · CDeviceExplorerPane          |
|  CAlarmStripPane · CLiveChartCtrl · Dashboard · Devices · Monitor |
|  Alarms · TestRunner · Logs · Reports · ConfigAndAdmin            |
+---------------------------------+---------------------------------+
                                  |  UiPostMessageBridge (PostMessageW)
                                  v
+-------------------------------------------------------------------+
|  Application Layer (native/src/application — idms_app)            |
|  AuthService · ConfigurationService · AuditTrailService           |
|  DeviceManagementService · AlarmEvaluationService                 |
|  MonitoringOrchestrator · TestExecutionEngine · ReportingService  |
+---------------------------------+---------------------------------+
                                  |  Ports / Interfaces (DIP)
                                  v
+-------------------------------------------------------------------+
|  Domain Layer (native/src/domain — idms_domain, pure C++11)       |
|  Entities · DeviceStateMachine · TestRunStateMachine · EventBus   |
|  IAlarmRuleStrategy · IPollingStrategy · ITestStepCommand         |
|  IDeviceProtocol / IDeviceStackFactory · IRepositories            |
+---------------------------------+---------------------------------+
                                  ^  Implements ports
                                  |
+-------------------------------------------------------------------+
|  Infrastructure Layer (native/src/infrastructure — idms_infra)    |
|  SqliteDatabase · SchemaMigrator (13 tables, WAL, FK=ON)          |
|  8 SqliteRepositories · TelemetryBatchWriter                      |
|  Modbus/SCPI/AnalogPlc Stacks · BasePhysicsSimulator (6 faults)   |
|  WinsockTcpClient (ws2_32) · WindowsPasswordHasher (CNG PBKDF2)   |
+-------------------------------------------------------------------+
|  Core Utilities (native/src/core — idms_core)                     |
|  Compat · Result<T> · Win32 RAII Handles · AsyncLogger (Singleton)|
|  BoundedBlockingQueue · ThreadPool · TimeUtils                    |
+-------------------------------------------------------------------+
```

---

## Design Patterns Applied

| Pattern | Concrete Implementation | Purpose |
|---|---|---|
| **Singleton** | `AsyncLogger::Instance()` (Meyers' Singleton) | Thread-safe rotating structured log sink & UI ring buffer |
| **Factory** | `AlarmRuleStrategyFactory`, `TestStepFactory`, `ReportExporterFactory`, `DeviceFactory` | Runtime instantiation of rules, test commands, exporters, and device stacks |
| **Abstract Factory** | `IDeviceStackFactory` (`ModbusTcp`, `ScpiTcp`, `AnalogPlc`) | Guarantees cohesive protocol + parser + simulator families |
| **Observer** | `EventBus` + `IEventObserver` + `UiPostMessageBridge` | Decoupled cross-thread domain event broadcast to MFC UI |
| **Strategy** | `IAlarmRuleStrategy`, `IPollingStrategy`, `IReportExportStrategy` | Swappable alarm rules, polling backoff, and CSV/HTML/JSON export |
| **Command** | `ITestStepCommand` (`SET_SETPOINT`, `WAIT_DELAY`, `READ_ASSERT`, `RAMP_SWEEP`, `POWER_CYCLE`) | Executable/rollbackable automated test steps (LIFO rollback on failure/abort) |
| **State** | `DeviceStateMachine` (7 states), `TestRunStateMachine` (8 states) | Enforces valid lifecycle transitions and guards |
| **Repository** | 8 `I*Repository` interfaces + `Sqlite*Repository` impls | Isolates SQLite persistence behind testable domain contracts |

---

## Project Structure

```text
native/
├── CMakeLists.txt                   (Windows-only, strict C++11, Google Test v1.12.1)
├── cmake/CompilerSettings.cmake     (MSVC /W4 /permissive- /utf-8 /EHsc /MP)
├── src/
│   ├── core/                        (idms_core: RAII, Result<T>, AsyncLogger, ThreadPool, Queue)
│   ├── domain/                      (idms_domain: entities, state machines, strategies, EventBus, ports)
│   ├── infrastructure/              (idms_infra: SQLite WAL + 13-table DDL, Winsock2, CNG PBKDF2, Simulator)
│   ├── application/                 (idms_app: services, orchestrator, test engine, exporters)
│   └── ui/                          (IDMS_Desktop: native MFC Feature Pack + GDI+ LiveChartCtrl)
└── tests/
    └── unit/{core,domain,infra,app}/ (Google Test suite)
```

---

## Windows Build, Test & Run Instructions

### Prerequisites
- Windows 10/11 (x64)
- Visual Studio 2019 or 2022 with:
  - *Desktop development with C++*
  - *C++ MFC for latest v142/v143 build tools (x86 & x64)*
- CMake 3.20+
- Optional offline SQLite3 amalgamation placed at `native/third_party/sqlite3/` (`sqlite3.c`, `sqlite3.h`). Otherwise CMake resolves via `find_package(SQLite3)` or downloads SQLite 3.45.3 automatically via `FetchContent`.
- Internet access on first configure for Google Test v1.12.1 (last release officially supporting C++11), or pass `-DIDMS_BUILD_TESTS=OFF`.

### Build & Execute (Visual Studio Developer Command Prompt)
```bat
cmake -S native -B build -G "Visual Studio 17 2022" -A x64 -DIDMS_BUILD_UI=ON -DIDMS_BUILD_TESTS=ON
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
build\src\ui\Debug\IndustrialDeviceMonitor.exe
```

Data and rotating logs are stored under `%LOCALAPPDATA%\IDMS\` (`idms.db` in WAL mode + `idms.log`).

---

## Default Demo Accounts (Seeded on First Launch)

| Username | Password | Role | Key Permissions |
|---|---|---|---|
| `admin` | `Admin@123` | Administrator | Full access including `CONFIG_WRITE` and `USER_ADMIN` |
| `engineer` | `Eng@123` | Engineer | Device CRUD/control, `FAULT_INJECT`, test run/edit, alarm ack/config, export |
| `operator` | `Op@123` | Operator | Monitoring, `ALARM_ACK`, `TEST_RUN`, `REPORT_EXPORT` |
| `viewer` | `View@123` | Viewer | Read-only monitoring & dashboards |

Seeded simulated devices: `DEV-CNC-001` (Modbus TCP), `DEV-PSU-001` (SCPI TCP), `DEV-PLC-001` (Analog PLC), `DEV-VIB-001` (Modbus TCP).
Seeded test sequences: `SEQ-THERMAL-01`, `SEQ-CNC-01`, `SEQ-PSU-01`.

---

## Security & Concurrency Highlights
- **Password Storage**: Windows CNG (`bcrypt.lib`) PBKDF2-SHA256 with random salt, constant-time comparison, `SecureZeroMemory`, and brute-force account lockout.
- **SQL Injection Prevention**: 100% parameterized `sqlite3_bind_*` queries; foreign keys enabled; WAL mode for concurrent reads/writes.
- **HTML XSS Safety**: Report HTML exporter escapes `<`, `>`, `&`, `"`, and `'`.
- **Thread Safety & Shutdown Order**: Deterministic reverse-order teardown in `AppBootstrap::Shutdown()` stops `MonitoringOrchestrator` before `ThreadPool::Shutdown()`, flushes `TelemetryBatchWriter`, detaches observers, disconnects devices, closes SQLite, and flushes/stops `AsyncLogger`.
- **Cross-Thread UI**: `UiPostMessageBridge` delivers heap-allocated `DomainEvent` copies via `::PostMessageW`; `CMainFrame::OnDomainEvent` immediately takes ownership with `std::unique_ptr`.

---

## Manual Verification & Memory Leak Checklist (Windows Debug Build)
1. **Authentication & RBAC**: Login as `viewer` (verify mutating buttons disabled), switch to `operator` (verify Ack/Run Test enabled, Fault Inject/Config/User Admin disabled), switch to `admin` (all enabled).
2. **Real-Time Charting**: Open *Real-Time Monitor*, confirm smooth 5 Hz curve updates, test mouse-wheel zoom, drag pan, double-click reset, crosshair tooltip, and *Freeze*.
3. **Fault Injection & Alarms**: In *Devices*, inject `SPIKE` (+35.0, 8 polls) on `DEV-CNC-001`; verify alarm appears in bottom strip and *Alarms* tab, acknowledge with note, confirm cleared after fault expires.
4. **Test Execution & Rollback**: In *Test Runner*, execute `SEQ-THERMAL-01`, test *Pause* / *Resume* and *Abort*, inspect step matrix and correlation-ID console logs.
5. **Reports Export**: In *Reports*, preview *Alarm Summary*, *Telemetry History*, and *Test Execution Runs*; export CSV, HTML, and JSON files and open HTML in a browser.
6. **Config & User Admin**: In *Config & Admin*, edit a setting, create a user, disable/re-enable, verify audit entries and persistence across app restart.
7. **Leak Check / Stress**: Build Debug with MSVC CRT heap diagnostics (`_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF)`) or run Visual Studio Diagnostic Tools during a 5-minute polling + test run + exit cycle to confirm clean shutdown with zero leaked handles/threads.
