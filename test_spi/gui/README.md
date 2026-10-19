# 原始字节 SPI 测试工具

当前 **COM47 已实测收到 MCU LIN 的 `spi2=SLAVE uart=LIN_UART` STATUS**，GUI 默认 **COM47，115200 8N1**，DTR/RTS 与流控关闭。CH340 此前枚举为 COM55，但测试中无响应；本轮收尾仅枚举到 COM47，COM39/COM56 是历史端口选择。MCU 的 LIN 外设与主机 USB 芯片名称、COM 编号应分别识别，不能依据 CH340/XDS100 名称推断连接是否有效。历史报告和日志保留原记录。GUI 的 COM 输入框仍可编辑，CLI 可通过 `--com` 指定实际有 MCU 响应的端口。

`test_spi/default` 和 `bench` 的新源码均输出 `LIN_UART`；default 为 SPI1 SLAVE / SPI2 MASTER，不适用本 GUI 的双 USB 主机回环，bench 为双 SLAVE。

这是独立的 32 位 Win32 GUI 和 CLI。源码、模拟测试脚本与可执行文件位于 `test_spi/gui`，构建入口为 `test_spi/scripts/build_gui.ps1`，不包含或链接旧业务应用代码。测试固件与正式业务固件的编译方法见[中文编译指南](../BUILD.md)，接线见[测试工程说明](../README.md)。

工具把两台 JTOOL 都设为 MASTER，要求目标运行 **TEST_SPI 双 SLAVE 固件**，当前双 USB 主机接线使用 `bench`（`slave_lin` 为历史名称别名）。`test_spi/default` 的 SPI2 为 MASTER，GUI 在 SPI 操作前拒绝它。根 prod 为 SPI1 SLAVE / SPI2 MASTER，根 test 为双 SLAVE，但都使用 128 字节协议页和 512 字节数传帧，应使用 `tools/combined_spi_gui_tester`。四类目标均为 SPI1 mode 0 / SPI2 mode 1、8-bit、MSB first、LIN UART；两套 GUI 的串口设置一致，协议仍各自独立。

根 test 用独立的 `-DataTransferSpi2SlaveTest` 选择 SPI2 从机；无 TK8710 时另加 `-FpgaSelfTest`，两者一起使用时为双从机 mode 0 / mode 1，默认构建仍为 SPI2 主机。构建矩阵见 [BUILD.md](../BUILD.md)。本轮 raw GUI 的 258 项 mock 检查通过；用户重插适配器后，实板默认流程与分块读取共 42 例、24967 字节全部通过，49934 个 UART RX1/TX2 字节也独立核对一致。当前板上已恢复根 `root_test_r2`，应使用根协议 GUI。完整证据见[重插后报告](../../reports/four_modes_lin_20261015/replug_followup.md)。

本地 SDK 为 `test_spi/vendor/jtool/jtool.dll` 和 `jtool.h`。GUI 构建脚本使用 `C:\MinGW\bin\gcc.exe` 生成 32 位程序，并把本地 DLL 复制到 `gui/bin`，不会加载 DLL；源 DLL 缺失时构建失败。C 源码本地声明动态解析的 ABI，编译时无需额外包含厂商 SDK 头文件。GUI 重编译不需要根工程构建工具、TI 编译器或 F021 库；运行真实硬件任务时，可执行文件旁必须保留 32 位 `jtool.dll`。

本文命令均从整个工程根目录 `F:\opencode\02-new-projects\02-embedded-software\tms570ls3137_halcogen_base_570RAM` 执行。

## 窗口操作

1. 打开 [bin/spi_bench.exe](bin/spi_bench.exe)。检查 `SPI1 serial` 为 `9A85A46B0453`，`SPI2 serial` 为 `9A85B9A50453`，点击 **Scan** 可扫描设备。
2. 真实测试时保持 **MOCK: no hardware** 未勾选。勾选 **Connect UART** 并核对串口为 `COM47`，可按实际 MCU 响应所对应的端口编辑；该选项默认未开启，启用后仅在下次任务期间连接串口。开始任务前关闭其他占用 COM47 的程序。
3. 若不用 UART，必须勾选 **I confirm TEST_SPI with both target ports SLAVE (required when UART is off)**。这表示操作者已确认板上固件角色，不会替换固件或绕过已开启 UART 的错误检查。
4. 可直接发送默认 32 字节数据。需要新数据时设置 `Length`，选择 `Increment`、`Random` 或 `Fixed byte`，填写 `Seed` 或固定字节后点击 **Generate**；也可直接编辑 `Raw hex TX`。
5. 当前双从机流程保持 `Guard ms=100`。`Read chunk (0=full)=0` 表示一次读完，`1`、`7`、`17` 可用于跨 CS 分块测试。点击 **Send / Read / Compare** 执行单次比较；设置 `Test lengths`、`Repeat`、`Seed` 后点击 **Autotest** 执行批量测试。
6. 查看 TX、RX、UART、session log、进度和最终状态。**Save Log** 导出当前可见会话日志；完整原始记录会自动保存。**Stop** 或关闭窗口请求协作式停止，设备调用返回后才释放句柄。

`Raw hex TX` 只接受完整的十六进制字节对，字节对间可有空白，例如 `00 FF 81`。`0x` 前缀、逗号、奇数个半字节、空数据和超过 4096 字节均被拒绝。

## 软件构建与验证

以下命令只构建 GUI 或使用模拟传输，不访问硬件：

```powershell
& .\test_spi\scripts\build_gui.ps1 -Test
& .\test_spi\gui\bin\spi_bench.exe --self-test
& .\test_spi\gui\bin\spi_bench.exe --gui-smoke
& .\test_spi\gui\bin\spi_bench.exe --mock
```

只做固件身份/UART 诊断回归和 GUI 冒烟检查时：

```powershell
& .\test_spi\scripts\build_gui.ps1
& .\test_spi\gui\verify_mock.ps1 -Exe .\test_spi\gui\bin\spi_bench.exe -BannerOnly
```

`--self-test-banner` 仅执行内存中的启动信息解析和默认输出目录检查。`--self-test` 在加载硬件 DLL 和创建 GUI 前执行纯内存测试；`--gui-smoke` 操作真实 Win32 控件，但全程使用模拟传输；`--mock` 将本进程 GUI 锁定为模拟模式，复选框显示 **MOCK (locked this session)**。这些模式均不加载 JTOOL、不扫描或打开真实适配器，也不打开 COM。当前 mock 的 READY/STATUS 均为 `LIN_UART`，模拟端口为 COM47，MASTER 故障使用 default 的当前 LIN 启动格式；历史 `LEGACY_SCILIN` 兼容只在专门的内存回归中覆盖。验证脚本会采样进程模块、检查重定向标准输出并校验保存的文件。

## CLI 参数

```text
spi_bench.exe --test [--mock]
  [--spi1 9A85A46B0453] [--spi2 9A85B9A50453]
  [--lengths 1,2,3,...] [--repeat N] [--seed N]
  [--delay-ms 100] [--read-chunk 0]
  [--com COM47] [--slave-confirmed] [--out-dir PATH]
  [--mock-fault mismatch|write|read|mutate|master|status|stale|read-late|no-banner|foreign|banner-master]
```

带值参数必须使用独立的下一个参数传值。两个序列号必须不同，各为恰好 12 位十六进制字符。`--lengths` 是逗号分隔的 `1..4096` 整数；`--repeat` 为 `1..1000000`，表示重复整个列表；`--seed` 为 32 位无符号整数。`--delay-ms` 接受 `0..5000` ms，默认 `100`；允许输入 `0` 不代表当前硬件约定支持零间隔收发。`--read-chunk` 默认为 `0`，表示一次完整读取；`1..4096` 表示分成独立 CS 事务。repeat 和 seed 默认均为 `1`。

默认 `Test lengths` / CLI 长度列表共 30 项：

```text
1,2,3,7,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,511,512,513,1023,1024,1025,2047,2048,2049,4095,4096
```

以下 CLI 示例包含模拟 UART，指定的 COM47 不会真正打开：

```powershell
& .\test_spi\gui\bin\spi_bench.exe --test --mock --spi1 9A85A46B0453 --spi2 9A85B9A50453 --lengths 1,17,4096 --repeat 1 --seed 123 --delay-ms 100 --read-chunk 17 --com COM47 --out-dir .\test_spi\logs\gui_selftest
```

真实硬件测试去掉 `--mock`。未提供 `--com` 时必须提供 `--slave-confirmed`，模拟 CLI 也遵守这一要求；GUI 对应双 SLAVE 明确确认复选框。`--help` 输出用法。故障注入只允许与 `--test --mock` 一起使用。

| 退出码 | 含义 |
| --- | --- |
| `0` | 完成并通过 |
| `1` | 失败或检查拒绝 |
| `2` | 已取消 |
| `3` | CLI 时间预算不足或已到达 |
| `64` | 参数无效 |

CLI 在启动每个用例前预留执行时间，并在 52 秒请求协作式取消。长列表和多轮重复应分批执行；正在执行的厂商 DLL 或 Windows 驱动调用必须返回后才能清理，程序不会通过强杀线程或进程实现绝对时间上限。GUI 任务没有整体时间限制。

## 传输规则

两台 JTOOL 都使用 MASTER、VIO=33（3.3 V）、速度码 `0`（SDK 标称 1 MHz）、MSB=0（MSB first）；SPI1 为 mode 0，SPI2 为 mode 1。工具不解析或调用 VCC API。DLL 从可执行文件目录加载，与当前工作目录无关。全部 SDK 调用，包括 Scan/Open/Close，均由 SPI 工作线程执行；UART 由独立线程读取。

每个用例向 SPI1 写入恰好 N 个有效载荷字节，保留不可变的原始数据用于比较；等待 Guard 后，在 SPI2 发出恰好 N 个占位 `00` 字节来提供时钟，逐字节比较接收数据。分块只改变 CS 边界，不添加包头、长度前缀或填充，不自动清 FIFO，也不重试会消耗数据的读取。

Autotest 按 seed 为每个用例生成可复现的数据，相邻用例的首字节会变化，即使长度为 1 也如此。**Generate** 支持递增、带 seed 的随机和固定字节三种模式。

每个用例结束后，无论 Guard 大小或是否连接 UART，工作线程额外等待 `ceil(N * 8000 / 11520) + 100` ms，让固件排空日志；N=4096 时为 2945 ms。**Stop** 和关闭窗口可协作式中断这些等待。固件的 16 KiB FIFO 和 32,768 事件日志环不能消除 115200 波特率文本输出的带宽限制，不能据此持续满速灌入无限数据。

## UART 身份检查

UART 使用 `\\.\COMn`、115200 8N1，禁用 DTR/RTS 和所有流控。**Connect UART** 仅为下次任务开启连接，任务结束后关闭。当前固件统一输出 `LIN_UART`，固定使用 `scilinREG`（`0xFFF7E400`）的 LIN UART 模式；当前可用主机端口为 COM47，USB 枚举变化不会改变 MCU 片内外设。独立 SCI 不使用。

预检只发送 `STATUS\n`，要求收到新鲜、完整的 TEST_SPI 状态行。当前 bench 格式为：

```text
STAT rx=... tx=... queued=... overflow=... logdrop=... spi1err=... spi2err=... underrun=... spi2=SLAVE uart=LIN_UART
```

`queued` 和五个错误/丢失计数 `overflow`、`logdrop`、`spi1err`、`spi2err`、`underrun` 必须全部为零；累计 `rx`、`tx` 不要求归零。GUI 还兼容已有历史固件的 `LEGACY_SCILIN` 名称，该名称历史上也指同一个 LIN 外设及引脚，不是另一物理串口或可选旧 UART。日志保留实际收到的标识；未知名称仍被拒绝。新的固件构建和 mock 均不生成旧标识。

若捕获到以下启动行，GUI 会显示并检查它：

```text
TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200 max=4096
```

不兼容的启动信息或 MASTER 状态会在 SPI 扫描/传输前终止任务。若启动信息已错过，只要新鲜 STATUS 完整有效，仍可识别正在运行的测试固件；身份栏会注明 `startup READY not captured`。普通正式业务响应不能替代 TEST_SPI 状态行。每个用例之后都会再次检查 STATUS，RX1/TX2 文本按原样记录，包括八位十六进制偏移和每行最多 32 字节的数据。

v1.0.1 测试固件在原有 READY 前新增 `APP version=1.0.1 build=<编译日期> <编译时间>` 独立行，READY 和 STATUS 格式不变。GUI 可将该行保存在 UART 原始日志中，身份识别仍依据 READY/STATUS。版本行中的时间来自 `__DATE__` / `__TIME__`，不是 RTC；仅收到 STATUS 时不能推断已运行 APP 的版本或编译时间。

## 失败原因

最终 GUI 状态和 session log 保留具体原因，不会将所有预检失败都显示成缺少启动信息：

| 状态中的关键文本 | 含义与处理 |
| --- | --- |
| `No fresh valid STATUS within 2500 ms` | 未收到新鲜、完整、格式正确的 STATUS；检查 COM 选择、串口占用、供电和实际固件 |
| `UART I/O` | 串口建立、STATUS 写入、读取或 UART 日志记录失败；查看完整错误文本和系统错误码 |
| `Incompatible firmware role/banner` | 固件角色或 READY 内容不兼容；目标必须是 TEST_SPI 双 SLAVE |
| `Pending payload: queued=... byte(s); FIFO must be empty.` | FIFO 仍有待处理数据；先保留记录并查清前一次任务状态 |
| `Firmware error/drop counters (zero required): ...` | 状态行有效，但至少一个错误/丢失计数非零；日志会列出每个值 |
| `JSPISetVio(33) failed ... SDK=16` | 适配器已打开，但 VIO 配置通信超时；尚未开始 SPI 数据用例，检查该序列号适配器的 USB 连接/供电或更换适配器 |

例如 `Failed: Firmware error/drop counters ... spi1err=4 ...` 表示四次历史 SPI1 错误观察，不是 STATUS 超时，也不能等同于四个错误字节。保留故障日志、稳定接线后，可人工复位并重新检查；若复发应检查错误标志和波形。工具不会自动清计数、丢弃 FIFO、复位目标、重试失败读取或跳过检查。仅仅没有捕获启动 READY，不会阻止已通过新鲜 STATUS 检查的任务。

模拟故障名及覆盖范围如下，新增诊断名同样通过 `--mock-fault` 传入：

| 故障名 | 模拟内容 |
| --- | --- |
| `mismatch`、`stale` | 字节不匹配、陈旧数据 |
| `write`、`read`、`read-late` | 写失败、首次读失败、后续分块读失败；检查不重试及保留成功接收部分 |
| `mutate` | 模拟 SDK 改写传入缓冲区，检查原始比较数据受保护；该场景预期仍可通过 |
| `master`、`banner-master` | MASTER 状态，或仅启动 READY 报 MASTER；均应在 SPI 前拒绝 |
| `status` | 传输后状态报告 `overflow=1`，停止后续用例 |
| `no-banner` | 没有启动 READY，但有效 STATUS 仍允许测试 |
| `foreign` | 返回普通业务文本，无法形成有效 TEST_SPI STATUS |
| `spi1-history` | 没有启动 READY，但有效 STATUS 带历史 `spi1err=4`，必须显示计数原因 |
| `uart-io` | UART I/O 失败 |
| `queued` | 状态报告一个待处理字节 |

## 日志与证据

输出父目录必须位于 `test_spi` 内。真实 GUI/CLI 任务默认输出到 `test_spi/logs/runs`，模拟任务默认到 `test_spi/logs/gui_selftest`，这两个默认路径不受启动时工作目录影响。GUI 的 MOCK 复选框会在任务之间切换默认目录；显式传入的 `--out-dir` 始终保留。

每次任务创建包含 UTC 时间和 PID 的唯一运行目录，保存 `metadata.json`、`session.log`、`status.jsonl`、`summary.json`、`uart.raw.log`，以及 `case_000001_tx.bin` / `case_000001_rx.bin` 等文件。RX 文件只含成功接收的字节；JSON 区分缺失字节、不匹配、SDK 错误、UART 失败和取消。首次失败后即停止后续用例。

界面显示队列有容量限制，丢弃显示消息不影响持续写入的 UART 原始日志。**Save Log** 只导出当前可见会话日志，并拒绝覆盖已有文件。**Stop** / 关闭窗口等待工作线程和 UART 清理结束；SDK 关闭失败会明确报告，并保持 DLL 映射直到进程退出。

[原始硬件报告](../reports/hardware_20261015.md) 和[恢复报告](../reports/recovery_20261015.md) 保存历史覆盖、UART 字节核对和 GUI 截图索引，分别记录 84 例 / 45,031 字节及后续 49 例 / 29,610 字节。它们对应旧镜像和报告中记录的 GUI，不能证明新增版本行后的固件已完成同样测试。`logs`、`reports` 等目录可能未随源码或 Git 副本分发；缺少文件时需要配套归档才能复核。

## 控件 ID

下表供现有 GUI 自动化脚本定位控件，按钮名称保持实际界面英文：

| ID | 控件 |
| --- | --- |
| 101, 102 | `SPI1 serial`、`SPI2 serial` |
| 103, 104 | COM 名称、`Connect UART` 复选框 |
| 105, 106 | 双 SLAVE 明确确认、MOCK 复选框 |
| 107, 108 | `Scan`、原始十六进制输入 |
| 109, 110, 111, 112 | `Length`、模式下拉框、固定字节、`Generate` |
| 113, 114, 115, 116 | `Guard ms`、`Read chunk (0=full)`、`Repeat`、`Seed` |
| 117, 118, 119, 120 | `Send / Read / Compare`、`Autotest`、`Stop`、`Save Log` |
| 121, 122 | TX、RX 显示区 |
| 123, 124 | UART 显示区、session log |
| 125, 126, 127, 128 | 状态、进度、固件身份、`Test lengths` |

GUI 冒烟测试操作真实控件，覆盖无效/相同序列号、非法十六进制、缺少确认、全部数据生成模式、比较、扫描、Autotest、结果显示、进度、Save Log 不覆盖、Stop，以及任务活动时关闭窗口。它也检查历史 SPI1 错误与 STATUS 超时对应的最终界面文本，并验证错过启动信息时仍保留 STATUS 身份。Save Log 的文件选择对话框本身没有自动化覆盖；完整运行证据不依赖该对话框保存。
