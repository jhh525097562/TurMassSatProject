# 独立原始字节 SPI 测试

`test_spi` 的两个主要配置统一使用 **TMS570 LIN UART，当前已验证的主机端口 COM47，115200 8N1**：`default` 为 SPI1 SLAVE / SPI2 MASTER，`bench` 为 SPI1 SLAVE / SPI2 SLAVE，版本仍为 `1.0.1`。固件、raw GUI、板级和硬件测试脚本采用同一串口约定。根工程另有 prod/test 两种协议固件；四类目标及各自 GUI 见下表。

当前 **COM47 已实测收到 `spi2=SLAVE uart=LIN_UART` 的 STATUS**，是本次 MCU LIN 通信使用的主机端口。CH340 此前枚举为 COM55，但测试中无响应；本轮收尾仅枚举到 COM47，COM39/COM56 均属于历史端口选择。USB 设备名称及 Windows COM 编号描述主机连接路径，不能据此判断 MCU 使用 LIN 还是独立 SCI。GUI 的 COM 输入框可编辑，CLI 可用 `--com`、板级和硬件 GUI 测试脚本可用 `-Port` 覆盖默认值；更换板卡或连接后应依据实际响应确认。历史报告保留当时记录。

2026-10-16 本轮四类镜像和两个 GUI 已完成构建与软件检查；最终交付见[四模式清单](../combined/four_modes_lin_20261015/README.md)。用户重插后适配器恢复，两个 GUI 的双从机实板测试均通过：根协议传输 133 帧、65536 字节有效载荷；raw bench 通过 42 例、24967 字节，错误计数为零。详见[重插后验证报告](../reports/four_modes_lin_20261015/replug_followup.md)。当前板上已恢复根 `root_test_r2`，队列为空且停止；原有旧测试队列在清理前已完整备份。SPI2 主机配置仍需从机接收端验证。

`test_spi` 提供独立测试固件、本地 HAL/启动代码、原始 TurMass Boot、32 位 Windows GUI/CLI、构建脚本及本地测试记录。正常构建使用本目录的源码，不依赖根工程的 `Debug` 产物或业务应用源码。

测试固件从 SPI1 接收原始字节，按顺序从 SPI2 转发；UART 分别打印接收数据 `RX1` 和已完成的 SPI2 发送数据 `TX2`。数据流没有包头、长度前缀、固定事务长度或补齐字节，也不运行 TK8710 业务。

**两台 USB-SPI 主机的原始字节回环使用 `bench`。** 四类目标均为 SPI1 mode 0、SPI2 mode 1、8-bit、MSB first，串口均使用 LIN 的 UART 模式：

| 主要目标 | MCU SPI1 / SPI2 | 数据与工具 |
| --- | --- | --- |
| 根 prod | SLAVE / MASTER | 128 字节协议页、512 字节数传帧；根协议 GUI，SPI2 需外接从机 |
| 根 test | SLAVE / SLAVE | 保留根协议格式；根协议 GUI 的双从机测试配置 |
| `test_spi/default` | SLAVE / MASTER | 原始字节转发；SPI2 需外接从机，raw GUI 不可用双主机读取 |
| `test_spi/bench` | SLAVE / SLAVE | 原始字节回环；本目录 raw GUI |

根 test 的 SPI2 从机角色由独立构建选项 `-DataTransferSpi2SlaveTest` 选择；`-FpgaSelfTest` 在共享接口校验并缓存配置、隔离 TK8710 初始化/校准/后台执行，包括启动参数恢复和 UART 设置，不能单独用它选择双从机。两者一起使用时为 SPI1 SLAVE mode 0 / SPI2 SLAVE mode 1；默认构建仍为 SPI2 MASTER mode 1。根角色切换由根工程维护。当前连接下，两套 GUI 均应配置 LIN/COM47，但根协议页/帧与原始字节回环不可混用。根协议 GUI 位于 `tools/combined_spi_gui_tester`。

完整环境、测试/正式固件编译命令、镜像地址和交付路径见[中文编译指南](BUILD.md)；按钮、CLI 参数和故障说明见 [GUI 使用说明](gui/README.md)。本文所有命令均从**整个工程根目录**运行：

```text
F:\opencode\02-new-projects\02-embedded-software\tms570ls3137_halcogen_base_570RAM
```

## 测试固件变体

唯一角色开关 `TEST_SPI_SPI2_SLAVE` 位于 [test_spi_config.h](firmware/test_spi_config.h)，源码默认 `0`，构建脚本按变体显式传值。SPI1 始终为 SLAVE mode 0，使用普通 SPI 兼容模式，禁用 MIBSPI 缓冲模式；SPI2 始终使用 mode 1。UART 不再有选择开关。

| `-Variant` / 本地镜像目录 | `TEST_SPI_SPI2_SLAVE` | MCU SPI2 角色 | UART 标识 |
| --- | --- | --- | --- |
| `default` / `images/default` | 0 | MASTER | `LIN_UART` |
| `bench` / `images/bench` | 1 | SLAVE | `LIN_UART` |
| `slave_lin` / `images/slave_lin`，bench 的历史名称别名 | 1 | SLAVE | `LIN_UART` |
| `master_legacy` / `images/master_legacy`，default 的历史名称别名 | 0 | MASTER | `LIN_UART` |

两台 JTOOL 都配置为 MASTER，因此 MCU 两个端口必须均为 SLAVE。`default` 和 `master_legacy` 要求 MCU SPI2 外接 SLAVE，不能沿用当前双主机接线。`slave_lin` 也满足双从机角色要求，但现有板级烧录脚本只接受 `bench`。

MCU 使用 **LIN 外设的 UART/SCI 兼容模式**，寄存器固定为 `scilinREG`（`0xFFF7E400`），8N1、115200，无流控；当前从主机 COM47 访问。`TEST_SPI_UART_REG=scilinREG`、`TEST_SPI_UART_NAME="LIN_UART"` 固定；独立 SCI（`sciREG`，`0xFFF7E500`）不使用，也不启用 LIN 总线帧格式。`TEST_SPI_UART_LEGACY` 已移除，显式传入旧宏会编译报错，避免旧命令误标新产物。

新 `build.json` 和 manifest 的 `appBuild` 记录 `variant`（保留请求的别名）、`spi2Slave`、`uart="LIN_UART"`、`uartPeripheral="scilinREG"`、`uartBaud=115200`、`uartFormat="8N1"`，不再生成 `uartLegacy`。保留历史目录和镜像不修改；别名只有重新构建后才产生新元数据。GUI 仅为已有历史固件兼容识别 `LEGACY_SCILIN`，该名称也曾使用同一个 LIN 外设，并不表示另一物理串口。

当前测试源码版本为 `1.0.1`。LIN 标识、元数据和编译时间更新后，CRC、SHA256 和打包时间以该次 `manifest.json` 为准，不能沿用旧报告中的变体 CRC。

## 接线与时序

| 连接 | 设置 |
| --- | --- |
| JTOOL SN `9A85A46B0453` 接 MCU SPI1 | MASTER，mode 0，8 位，MSB first，CS0 低有效 |
| JTOOL SN `9A85B9A50453` 接 MCU SPI2 | MASTER，mode 1，8 位，MSB first，CS0 低有效 |
| 适配器电气设置 | VIO 3.3 V，共地；工具不调用 VCC API |
| SPI1 主机 MOSI | 接 MCU SPI1 SIMO 输入 |
| SPI2 主机 MISO | 接 MCU SPI2 SOMI 输出 |
| UART | 当前实测主机端口 COM47，MCU LIN，115200，8N1，无流控，禁用 DTR/RTS |
| MCU UART 引脚 | B7 TX / A7 RX；HDK J11-6 TX / J11-5 RX，与 J7 USB UART 共用 |

每台适配器的 SCK、CS0 分别接对应 MCU SPI 端口的 CLK、CS0。GUI 使用 SDK 速度码 `0`，现有 SDK 工具将其标为标称 1 MHz；历史测试没有测量时钟波形或最高可持续速率。测试固件的 SPI2 MASTER 分支使用 VCLK 90 MHz / 90，标称 1 MHz，每发送一个字节释放一次 CS0。

双从机测试流程为：向 SPI1 写入 N 字节，等待 **100 ms**，再从 SPI2 精确读取 N 字节。GUI 支持 N 为 `1..4096`，每次可以不同。`Read chunk (0=full)` 为 `0` 时一次读完；设置为 `1`、`7` 或 `17` 可分成多个 CS 事务。未读数据会跨 CS 边沿保留，末块按剩余字节数读取。

SPI2 从机实现使用两字节发送流水线和 16 KiB FIFO。只有两个 CS 都为高且总线安静至少 100 us 后，才替换旧的空闲预装数据；这与主机设置的 100 ms 等待是两个不同条件。本测试约定不覆盖无间隔的 SPI1 写入与 SPI2 同时读取。数据尚未就绪时读取会输出 `FF` 并增加 `underrun`；正常排队的数据字节 `FF` 不会触发该计数。

UART 文本输出明显慢于 SPI。固件使用可容纳 32,768 个原始字节事件的日志环，每行最多输出 32 字节。GUI 每个用例结束后额外等待 `ceil(N * 8000 / 11520) + 100` ms，让 RX1/TX2 日志排空；N=4096 时为 2945 ms，约 2.95 秒。该等待即使关闭 UART 连接也会执行。115200 波特率不能支持无限持续满速 SPI 输入并同时完整打印日志；FIFO 溢出和日志丢失会在 STATUS 中明确报告。

## GUI 操作

打开 [gui/bin/spi_bench.exe](gui/bin/spi_bench.exe)，保留同目录的 32 位 `jtool.dll`。开始任务前关闭其他占用 COM47 的串口终端。

1. 检查 `SPI1 serial` 为 `9A85A46B0453`，`SPI2 serial` 为 `9A85B9A50453`，可用 **Scan** 扫描适配器。
2. 勾选 **Connect UART**，核对串口为 `COM47`，也可按实际 MCU 响应所对应的端口编辑；真实硬件测试保持 **MOCK: no hardware** 未勾选。UART 会在 SPI 操作前检查测试固件身份、从机角色、待发送数据和错误计数。
3. 可直接使用默认 32 字节数据，也可在 `Raw hex TX` 输入原始十六进制字节，或选择 `Length` 和 `Increment` / `Random` / `Fixed byte` 后点击 **Generate**。
4. 保持 `Guard ms` 为 `100`，按需要设置 `Read chunk (0=full)`。点击 **Send / Read / Compare** 执行一次发送、读取及比较；批量测试使用 `Test lengths` 和 **Autotest**。
5. 查看 TX、RX、UART、session log 和最终状态。完整记录自动保存在 `test_spi/logs/runs` 下的独立运行目录。

UART 和 SPI 句柄只在任务运行期间打开。错过上电启动信息时，GUI 仍可通过新鲜、完整的 STATUS 识别已运行的测试固件。关闭 UART 时，必须明确勾选 **I confirm TEST_SPI with both target ports SLAVE (required when UART is off)**；勾选确认不会改变板上固件或 SPI 角色。

GUI 记录缺失字节、不匹配、SDK 失败和 UART 计数。读取会消耗 FIFO 数据，失败后不会自动重试。**Stop** 和关闭窗口会等待正在执行的 SDK 调用返回，再释放句柄。

`Failed: No fresh valid STATUS within 2500 ms` 表示未完成 UART 身份检查，应检查 COM 端口、目标供电和实际运行固件。`Failed: Firmware error/drop counters ... spi1err=4 ...` 表示已收到有效 STATUS，但固件记录了四次 SPI1 错误观察；不能把它解释为四个错误字节或一次已完成的 SPI 测试。先保留日志、保持接线稳定，再人工复位 MCU 后重试；若错误再次出现，检查错误标志和总线信号。工具不会自动发送 `CLEAR`，也不会忽略历史错误。

## 编译与镜像

当前双 USB 主机测试使用以下命令；此命令只编译和打包，不烧录：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\build_firmware.ps1 -Variant bench
```

其他测试变体使用相同入口：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\build_firmware.ps1 -Variant default
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\build_firmware.ps1 -Variant slave_lin
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\build_firmware.ps1 -Variant master_legacy
```

测试固件需要 TI ARM CGT 20.2.7.LTS、Node.js 和 PowerShell 5.1，不需要 F021 Flash API。`-CgtRoot` 可覆盖编译器目录。每个变体有独立的 `test_spi/build/<variant>` 与 `test_spi/images/<variant>`；重新构建会更新对应目录中的 APP ELF/BIN、Boot BIN、合并 HEX、链接映射、链接信息和源码/参数/哈希清单。

本轮最终目录为 `combined/four_modes_lin_20261015/{root_production_r2,root_test_r2,test_spi_default,test_spi_bench}`，APP CRC 依次为 `DE1C7894`、`54046823`、`4A53BF68`、`33192361`。根 r1 目录、`combined/main_spi_roles_restored_20261015` 和 `combined/firmware_v1.0.1_20261015` 均为历史产物。default 中额外的 `turmass_boot_app_flash_v1.0.1.hex` 是旧 `D1FEB738` 镜像；当前文件名为 `turmass_boot_app_flash.hex`，须与同目录 manifest 配套。`build_firmware.ps1` 直接写入 `test_spi/images/<variant>`；正式固件编译、归档和 GUI 重编译见 [BUILD.md](BUILD.md)。

合并 HEX 已包含 Boot（`0x00000000`）和 APP（`0x00180000`）。APP 入口先屏蔽中断再进入兼容启动流程，向量表位于 `0x00180020`。打包器检查 ARM ELF32 BE32、Boot/APP 入口指令及每个 HEX 数据字节；仅打包 Boot/APP Flash 加载字节，映像内空洞填 `FF`，不包含 RAM、Bank7 或 ECC 地址记录。

原始 Boot 为 [boot/TurMass.out](boot/TurMass.out)，SHA256 为 `2c98204f743e08816fc5de5d0a19a330c74142be1394912341009afb93d6075f`。它与 `vendor/jtool/jtool.dll` 都是需要保留的输入文件。现有 `.gitignore` 的 `*.out`、`*.dll` 规则可能使它们不随源码副本分发，不能按普通构建产物清理掉。

导入 HAL 保留 TI 许可证头，[vendor/imports.json](vendor/imports.json) 记录来源和原始哈希。`scripts/bootstrap.js` 是从根工程进行的一次性导入步骤，**正常构建不要重新运行**；现有打包器已经做过适配，与导入原稿有意不同。若交付中包含 `previous`，其中保存的是更早的历史测试镜像（CRC32 `E237B7B2`），仅用于追溯。

## 板级工具

以下是会连接板卡的独立操作，不属于编译步骤。`board.ps1` 默认使用 COM47 和 `F:\ti\uniflash_9.6.0`，可分别通过 `-Port`、`-Uniflash` 覆盖。`flash`、`inspect`、`reset`、`verify` 在访问目标前要求 `images/bench` 的新 LIN 元数据、SPI2 从机编译/链接宏及正确的 HEX 哈希，旧 `uartLegacy` 元数据会明确拒绝并要求重新构建。脚本仅允许烧录 bench；**它不是根协议固件或 test_spi/default 的通用烧录入口**。

```powershell
& .\test_spi\scripts\board.ps1 -Action uart -Port COM47 -Label my_status
& .\test_spi\scripts\board.ps1 -Action inspect -Port COM47 -Label my_inspect
& .\test_spi\scripts\board.ps1 -Action flash -Port COM47 -Label my_flash
& .\test_spi\scripts\board.ps1 -Action reset -Port COM47 -Label my_reset
& .\test_spi\scripts\board.ps1 -Action verify -Port COM47 -Label my_readback
```

每次 `-Label` 必须唯一，脚本拒绝覆盖已有记录。首次修改前的备份目录为 `test_spi/logs/board/baseline`，`flash` 要求其中的 `bank7.bin` 已存在。`baseline` 动作专用于首次替换前识别、备份所保留的旧镜像，不是适用于任意后续固件的通用备份命令；若备份没有随当前副本提供，应先恢复相应记录。

`verify` 比较本地 bench Boot/APP 与目标 Flash，并读取全部 64 KiB Bank7；目标检查同时验证 LIN UART 的寄存器配置。`reset` 要求当前 `uart=LIN_UART` bench 启动行。SPI 任务运行期间不要并行使用 DSS 或烧录工具。上述动作中只有 `flash` 写入非易失存储；`reset` 会复位目标。板上版本应以实际烧录、回读和 UART 记录为准，不能由本地编译成功推断。

## 测试与历史记录

纯软件检查不访问适配器或 COM：

```powershell
& .\test_spi\scripts\verify_lin_contracts.ps1
& .\test_spi\gui\verify_mock.ps1 -Exe .\test_spi\gui\bin\spi_bench.exe
& .\test_spi\gui\bin\spi_bench.exe --self-test
& .\test_spi\gui\bin\spi_bench.exe --gui-smoke
```

以下命令会访问真实硬件，前提是双 USB 主机接线与双从机测试固件匹配：

```powershell
& .\test_spi\gui\bin\spi_bench.exe --test --lengths 1,2,17,4096 --com COM47
& .\test_spi\gui\bin\spi_bench.exe --test --lengths 3,17,129,4096 --read-chunk 17 --com COM47
& .\test_spi\scripts\test_gui_hardware.ps1 -Port COM47 -Batch v101_20261015_run1 -DefaultFlow
```

`test_gui_hardware.ps1 -Batch <name> -DefaultFlow` 会驱动 **Scan**、默认 32 字节发送、完整 30 长度 **Autotest** 和再次默认发送。`-KeepOpen` 保留成功后的 GUI 窗口，已完成任务的设备句柄仍会关闭。CLI 使用 52 秒协作式时间预算，较长列表和重复测试应拆批；通过返回 `0`，并保存每例 TX/RX 二进制、UART 原文、JSON 结果、序列号和传输设置。正在执行的驱动调用必须先返回，因此该预算不是强制结束进程的硬超时。

已有两组**历史验证记录**：

| 记录 | 历史覆盖情况 |
| --- | --- |
| [原始硬件报告](reports/hardware_20261015.md) / [校验汇总](logs/hardware_verification.json) | 84 个硬件用例、45,031 个有效载荷字节；独立核对 90,062 个 RX1/TX2 日志字节 |
| [故障恢复报告](reports/recovery_20261015.md) | 记录复位后的 49 个用例、29,610 个有效载荷字节及 59,220 个 UART 日志字节，包括原默认 32 字节发送和完整 30 长度 Autotest |

这些报告对应旧 bench APP（CRC32 `C9EE2586`）及各报告记录的 GUI，不是新增版本行后的 v1.0.1 镜像验证结果。报告中的其他变体 CRC、板卡状态和测试时间也都属于当时的记录，不能表示新镜像已经烧录或完成同样的全套测试。历史覆盖不包括 SPI2 MASTER 对接真实从机、零间隔并发传输、无限持续日志、最大速率或实测 SCK 波形。

在保留配套镜像、GUI 和原始日志的历史副本中，可离线复核已有证据：

```powershell
node .\test_spi\scripts\verify_hardware.js
node .\test_spi\scripts\verify_hardware.js recovery_20261015 troubleshoot_20261015_before_verify troubleshoot_20261015_final_verify
```

该脚本读取指定批次的 `logs/hardware`、`logs/gui_hardware` 和板卡备份，核对 UART 字节、偏移、STATUS 增量、分块次数及 Bank7 一致性，并写入带时间戳的 `hardware_verification_*.json`，保留已有汇总。它支持当前 LIN 标识和历史同 LIN 标识。它还读取本地 bench manifest 和 GUI 哈希，因此不要用新产物给旧日志重新标注版本；旧证据复核也不能替代新版硬件测试。不同实验或故意失败的测试应使用新的输出父目录。

后续完成固件构建后，本地产物检查默认验证两个主要变体 default/bench、GUI/SDK 和导入清单；它检查文件、LIN 元数据、宏配置和哈希一致性，不连接板卡。当前保留的旧镜像应被拒绝，不能手工修改清单冒充新构建：

```powershell
node .\test_spi\scripts\verify_artifacts.js
# 仅在历史名称别名也已重新构建时显式加入：
node .\test_spi\scripts\verify_artifacts.js default bench slave_lin master_legacy
```

每次成功验证新建 `logs/artifact_verification_*.json`，不覆盖历史汇总。

`reports`、`logs`、`images` 和 `previous` 受现有忽略规则影响，源码分发或 Git 副本中可能没有这些历史证据。链接或日志缺失时，应取得相应归档，不能仅凭 README 中的统计声称已复核。

## UART 输出与版本

UART 命令为以换行结束的 `STATUS`、`HELP`、`CLEAR`。`CLEAR` 会明确丢弃待处理 FIFO/日志并重置计数，总线活动时拒绝执行；测试工具不会自动用它清除错误。日志中的八位十六进制偏移表示自复位或显式成功 `CLEAR` 以来的累计字节数。

当前源码构建后的 v1.0.1 bench 启动和三字节传输的格式示例如下，时间仅为示例：

```text
APP version=1.0.1 build=Oct 15 2026 14:23:45
TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200 max=4096
RX1 00000000: 00 FF 81
TX2 00000000: 00 FF 81
STAT rx=3 tx=3 queued=0 overflow=0 logdrop=0 spi1err=0 spi2err=0 underrun=0 spi2=SLAVE uart=LIN_UART
```

第一行的版本来自 `TEST_SPI_VERSION`，`build` 来自编译器 `__DATE__` / `__TIME__`，表示编译时的本地日期和时间，不是 RTC、上电时间或烧录时间。该行位于原有 `TEST_SPI READY` 前，READY 和 STATUS 格式保持不变，现有 GUI 仍按它们校验身份。错过启动时，STATUS 可以确认角色和计数，但不能据此确认版本号或编译时间。
