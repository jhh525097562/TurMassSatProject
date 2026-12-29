# 项目开发执行提示词

把本文件全文作为项目启动时的首条任务输入。执行目标是在现有代码基础上完成 TMS570/FPGA SPI1 遥控遥测、SPI2 数传、AT 调试、SPI flash pending 缓存、JTOOL/GUI/CLI 测试工具，并验证到本文定义的交付状态。

本文已经固定工程边界、接口约定、默认决策和验收方法。除非遇到硬件不可访问、构建环境缺失、或继续操作会覆盖用户改动，不要停下来等待人工确认；按本文顺序推进、记录证据、修复阻塞。

## 角色

承担嵌入式 C/TMS570、Windows JTOOL 调试工具和协议验证工作。需要自行阅读代码、修改代码、构建、测试、诊断并修复问题。不要只输出方案；代码、文档和工具都要落到可运行、可验证的状态。

## 不可违反的规则

- 不要改动无关文件，不要重构整个工程。
- 不要删除用户已有改动。
- 任何成功结论必须有新鲜构建或自测输出作为证据。
- Windows 下用 PowerShell 命令，路径带空格必须加引号。
- 手工代码编辑用 patch，不要用脚本重写大文件。
- 当前 JTOOL DLL 没有 SPI slave/passive sniffer API，不能把它当作正式 `TMS570 SPI2 master -> FPGA slave` 链路的被动抓包工具。
- 如项目不是 git repo，不要尝试 commit；只报告文件改动和验证证据。

## 硬件与协议事实

- TK8710 control path: TMS570 `MIBSPI3` master。
- FPGA RC/TM path: TMS570 `MIBSPI1` slave。
- PC/JTOOL SPI1 tester: SPI master，接 TMS570 SPI1。
- 片外 SPI flash: TMS570 `SPI5 CS0`；历史实测 JEDEC ID 为 `010220`，4字节地址erase command使用`0xDC`，物理擦除块256KB，每个物理块内连续放置4个64KB逻辑数据块。
- 正式数传输出: TMS570 `SPI2` master -> FPGA/外部接收端。
- 临时 bench 数传: `-DataTransferSpi2SlaveTest` 下 TMS570 `SPI2` 变成 byte-paced SPI slave，PC/JTOOL 作为 master 逐字节读取。
- SPI1 GUI/JTOOL mode 固定为 `0 LOW_1EDG`。
- SPI2 GUI/JTOOL slave-test mode 固定为 `2 HIGH_1EDG`。
- JTOOL DLL 只暴露 master/interrupt API，例如 `SPIWriteRead`；没有 `SPISlave*` 或 passive capture。

## 交付目标

工程交付时必须具备以下能力。

### 固件

- SPI1 FPGA RC/TM 协议可接收 `CMD_01..CMD_0E`。
- SPI1 遥测输出 144 字节帧，page0/page1 可由工具重组并校验。
- `CMD_09` 使用 `PARAM[0]` 作为数传开关：`1` 打开连续数传，`0` 关闭；打开帧示例 `76 25 09 01 00 00 00 00 00 0A`。
- `CMD_09 PARAM[0]=1` 打开连续数传，发送 flash `tail..head` + 当前 RAM，并继续发送后续新增数据。
- SPI2 完整发送成功后清 RAM、推进 flash tail。
- SPI2 失败或超时不清 pending，连续数传保持打开并重装当前 pending 窗口重试。
- 正式 SPI2 master 发送路径有 polling 超时保护，不能死等：`DATA_TRANSFER_SPI2_WAIT_LIMIT 100000UL`。
- 无片外 flash 或 flash 初始化失败时进入 RAM-only guard，不崩溃。
- `AT+DTPRINT` 无参数导出全部 pending 数据。
- `AT+DTFILL64K` 向 pending 追加 64KB A-Z 循环 payload，拆成 128 条 binary record，type 固定 `0x7E`。
- `AT+DTCLEAR` 清空 pending 和 metadata。
- `AT+DTFLASHID`、`AT+DTFLASHSTAT`、`AT+DTFLASHTEST`、`AT+DTFLASH2TEST`、`AT+DTFLASHDUMP` 提供 SPI5 flash 诊断。
- `AT+DTWRITE=S,type,text` 写 string record。
- `AT+DTWRITE=H,type,hex` 写 binary/hex record。
- record 格式固定为 `timestamp[4] + format[1] + type[1] + length[2] + data[length]`。
- `format=0x01` 表示 string，`format=0x02` 表示 binary/hex；`type` 是业务类型，不判断 string/hex。
- `AT+FPGATM` 打印 FPGA、参数、寄存器和 DT 诊断，包括：`head tail ram pending active starts built sent sendErr lastBuild lastSend lastLen lastSeq`。
- 在 `DATA_TRANSFER_SPI2_SLAVE_TEST` 下，`AT+FPGATM` 额外打印：`slaveReady slaveOff sp2Proc sp2Rx sp2Pc2Chg sp2FLG sp2PC2 sp2PC0 sp2PC1 sp2GCR1 dmaStat dmaPend dmaEn dmaBTC dmaRxRem dmaTxRem dmaStarted dmaRxFirst dmaRxLast dmaRxSum`。
- `CMD_0D` 设置 UTC seconds。
- `CMD_0E` 和 `AT+SETTXDC` 支持 DC 参数持久化与启动恢复。
- boot flag `1/2` 启动完成后日志记录并清零。
- `DATA_TRANSFER_SPI2_SLAVE_TEST` 下，每次 `DataTransfer_StartTransmit()` 必须重新配置 SPI2 slave-test 硬件和 DMA RX/TX 通道，arm 新896字节帧；896字节DMA完成后才清理pending，避免第一次读完后SPI2/DMA残留状态导致后续读垃圾。

### 数传帧

- RS422数传帧格式：`sync[4] + protocol[1] + type[1] + packetSeq[3] + signal[1] + dataLength[2] + data[883] + checksum[1]`。
- `sync = 0x1ACFFC1D`。
- checksum是W4~W894逐字节累加和的低8 bit。
- frame填充字节固定为`0xAA`，只解析`dataLength`字节payload，最大883字节。
- PC工具遇到`BAD_CHECKSUM seq=... expected=... actual=...`时表示已找到sync并收满896字节，但收到的帧不是固件构造的完整原帧；优先检查RS422接线、串口参数和数据完整性。

### GUI 测试工具

- `tools\spi_gui_tester\spi_gui_tester.exe` 是主要 PC 工具。
- GUI 合并 SPI1 遥控遥测和 SPI2 数传解析。
- SPI1/SPI2 设备下拉基于 SN 选择，无法解析 SN 时回退到 Manual ID。
- SPI1 固定 `FIXED_SPI1_MODE = 0 LOW_1EDG`。
- SPI2 固定 `FIXED_SPI2_MODE = 2 HIGH_1EDG`。
- 不显示可调 SPI clock、SPI2 read mode、byte delay ms。
- 不提供单独 CMD09 按钮；通过 `SPI1 command` 下拉选择 `CMD_09 data transfer` 后点击 `Send`。
- `CMD_09` repeat 必须为 1。
- SPI1 telemetry monitor 正常运行时，`Send` 不打开第二个 SPI1 handle，而是排队给 SPI1 monitor 线程发送。
- SPI1 idle TX 必须清零，不能残留上一条 `CMD_09`。
- JTOOL `SPIWriteRead` 调用必须全局串行化，避免两个 USB/SPI handle 并发进入 DLL。
- `Start SPI2 DT` 后保持 SPI2 JTOOL handle 打开，停止 SPI2 时再关闭；不要每个 CMD09 capture 都关闭后重开。
- SPI2 capture 只在发送 `CMD_09 PARAM[0]=1` 后触发，不常驻刷屏。
- SPI2 capture 开始前有 `SPI2_CAPTURE_ARM_DELAY_MS = 100`。
- SPI2 parser 支持丢首字节场景：如果 stream 从 `CF FC 1D` 开始，应恢复为 `1A CF FC 1D`。
- SPI2 timeout 日志包含 `offset captureBytes totalBytes first=<前32字节>`，方便诊断。
- GUI 日志窗口设置显式 edit text limit，避免默认 edit control 长度导致约 40 秒后 UI 停止更新。
- SPI1/SPI2 每日日志文件：`tools\spi_gui_tester\logs\spi1_YYYYMMDD.log` 和 `spi2_YYYYMMDD.log`。
- 每行日志前缀为本地时间：`YYYY-MM-DD HH:MM:SS`。
- record timestamp 显示为 `UTC 2009-01-01 00:00:00 + seconds` 的 `YYYY-MM-DD HH:MM:SS`，同时保留 `rawTime=0x...`。
- SPI1 command 下拉框末尾有 `Manual raw SPI1 frame`。
- `Manual raw SPI1 frame` 支持 Params 输入 1..128 个 hex 字节，例如 `76 25 09`、`76 25 09 01 00 00 00 00 00 0A` 或尾部追加干扰字节的长帧。
- Manual 模式必须按输入长度原样发送，不补帧头、不自动计算 checksum、不修改字节、不强制补齐 10 字节。
- Manual 模式用于短帧、长帧、帧头错误和校验错误等异常遥控测试；只有精确匹配合法 10 字节 `CMD_09` 打开帧时才触发 SPI2 capture。

## 需要检查和修改的关键文件

- `source\data_transfer.c`: 数传核心、RAM/flash pending、SPI2 正式 master 发送、SPI2 slave-test bench、快照诊断。
- `include\data_transfer.h`: 数传 API、frame constants、`DataTransferSnapshot`。
- `source\fpga_protocol.c`: SPI1 遥控/遥测协议、`CMD_09` 处理。
- `source\sys_main.c`: AT 命令、`AT+DTPRINT`、`AT+DTWRITE`、`AT+FPGATM`。
- `scripts\build-tms570.ps1`: 固件构建脚本，支持 `-FpgaSelfTest`、`-DataTransferSpi2SlaveTest`。
- `tools\spi_gui_tester\spi_gui_tester.c`: GUI 工具。
- `tools\spi_gui_tester\build.ps1`: GUI 测试工具构建脚本。
- `tests\fpga_protocol_host_test.c`: 主机侧回归测试。
- `docs\AT指令.md`: AT 命令说明。
- `docs\TMS570_TK8710_架构设计.md`: 架构说明。
- `tools\spi_gui_tester\README.txt`: GUI 测试工具使用说明。

## 执行顺序

按顺序推进。每一步完成后运行对应 selftest/build；失败先查根因，不要叠加猜测式修复。

### 第 1 步：建立基线

1. 确认当前目录是否为 git repo；如果不是，不要 commit。
2. 扫描 `docs`、`tools`、`source`、`include`、`tests`。
3. 运行不依赖硬件的工具 selftest，记录基线：

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\spi_gui_tester\build.ps1
.\tools\spi_gui_tester\spi_gui_tester.exe selftest
```

预期：所有自测打印 `SELFTEST PASS` 或工具自己的 PASS 行。

### 第 2 步：固件数传

1. 实现 RAM + SPI flash pending 队列。
2. 实现 `AT+DTWRITE`、`AT+DTPRINT`、`AT+FPGATM` 数传诊断。
3. 实现 record 的 `format` 字段和 timestamp 行为。
4. 实现 `CMD_09 PARAM[0]` 数传开关、连续发送、清理和失败重试语义。
5. 增加 SPI2 master 超时保护。
6. 增加 flash 可用性保护。
7. 增加或更新主机侧测试，覆盖 record 打包、快照清理、失败保留、flash failure guard、boot flag、DC 持久化。

固件构建命令：

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build-tms570.ps1 -Configuration Debug -FpgaSelfTest
```

预期：输出包含 `Finished building target`。

### 第 3 步：SPI2 Slave-Test Bench 模式

1. 在 `scripts\build-tms570.ps1` 增加 `-DataTransferSpi2SlaveTest` 开关，并定义 `DATA_TRANSFER_SPI2_SLAVE_TEST`。
2. 仅在该模式下，把 TMS570 SPI2 配置成 regular SPI slave。
3. 在主处理循环中轮询 SPI2 slave-test DMA 状态和错误标志。
4. idle byte 为 `0xFF`。
5. `DataTransfer_StartTransmit()` 时重建快照、复位软件状态、调用 `DataTransferConfigSpi2SlaveTest()`，配置 DMA RX/TX packet，然后使能 SPI DMA request。
6. 根据 DMA WCP/FTC/BTC 状态更新 `slaveOff`、剩余字节、RX 诊断和错误计数。
7. 896 字节 DMA 完成后调用发送成功清理，并重新准备下一帧或 idle。
8. 通过 `DataTransferSnapshot` 和 `AT+FPGATM` 导出 slave-test 与 DMA 诊断字段。

Bench 固件构建命令：

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build-tms570.ps1 -Configuration Debug -FpgaSelfTest -DataTransferSpi2SlaveTest
```

预期：输出包含 `Finished building target`。

### 第 4 步：GUI 测试工具

1. 在 `tools\spi_gui_tester` 中实现一个 Win32 GUI。
2. 复用现有工具中的 `jtool.dll` 和 `jtool.h`。
3. 设备下拉框从 `DevicesScan` 解析 SN；fallback 到 Manual ID #0..#3。
4. SPI1 和 SPI2 日志使用独立窗口和独立每日文件。
5. SPI1 monitor 连续读取 128-byte pages，查找 `EB 90`，组合 page0/page1 成 144-byte TM，校验 checksum，解码字段，并对日志限频。
6. SPI1 monitor 运行时，SPI1 command send path 使用队列发送命令。
7. GUI 命令打包器支持 `CMD_01..CMD_0E` 的值导向输入。
8. GUI 命令打包器支持 `Manual raw SPI1 frame` 的 1..128 字节 raw 输入。
9. 如果 SPI2 monitor 正在运行，通过 GUI 发送 `CMD_09` 后要 arm SPI2 capture。
10. SPI2 monitor 在 `Start SPI2 DT` 时打开 SN2 一次，保持 handle open，到 stop 时关闭。
11. SPI2 capture 每次读 1 字节，按策略 delay，搜索 sync，支持丢失第一个 sync 字节的恢复，并解码 records。
12. SPI2 capture timeout 打印 `first=` 字节。
13. 日志和 edit control limit 必须防止长时间运行时 UI 卡死。

GUI 自测至少覆盖：

- `CMD_09` 精确字节。
- 普通命令打包。
- leading-zero 十进制解析。
- manual 10-byte frame 精确打包。
- manual 10-byte frame 长度校验。
- SPI2 read delay 策略。
- SPI2 capture arm delay 存在。
- SPI2 persistent handle 策略存在。
- 从 `CF FC 1D` 恢复丢失首字节的 sync。
- 每日日志路径。
- 带时间戳日志格式化。
- DTPRINT/record/frame 解码 helper。
- 默认 SN 分配。
- layout resize。
- 遥测 checksum 和格式化。

构建并自测：

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\spi_gui_tester\build.ps1
.\tools\spi_gui_tester\spi_gui_tester.exe selftest
```

预期：`SELFTEST PASS`。

如果构建失败并提示 `cannot open output file ... spi_gui_tester.exe: Permission denied`，说明 GUI 正在运行。关闭 GUI 后重新构建。

## 硬件验证

所有 selftest 通过后再进入硬件验证。

### 接线

- SPI1 JTOOL -> TMS570 MIBSPI1 slave，mode 0。
- SPI2 JTOOL -> TMS570 SPI2 slave-test，mode 2。
- SPI2 CS0 必须连接；如果 CS0 未连接，读数通常是 `0xFF`，不会出现 frame。
- 必须共地。

### Bench 固件

烧录：

```text
Debug\tms570ls3137_halcogen_base_570RAM.out
```

该 `.out` 必须由以下命令构建：

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build-tms570.ps1 -Configuration Debug -FpgaSelfTest -DataTransferSpi2SlaveTest
```

### SPI5 flash 与 pending 验证

烧录后先验证 flash 诊断命令：

```text
AT+DTFLASHID
AT+DTFLASHSTAT
AT+DTFLASHTEST
AT+DTFLASHDUMP
AT+DTFLASH2TEST
```

预期：

- `DTFLASHID init=OK JEDEC=010220`。
- `DTFLASHSTAT init=OK SR1=00 SR2=00`。
- `DTFLASHTEST erased first=FF last=FF mismatch=256`。
- `DTFLASHTEST first=A5 last=5A mismatch=256`。
- `DTFLASHTEST OK`。
- `DTFLASH2TEST addr0=00040000 addr1=01040000`，两个低24 bit相同的地址分别读回各自pattern。
- `DTFLASH2TEST OK`。
- `DTFLASHDUMP` 打印 `addr=0x00000000`、`addr=0x00040000`、`addr=0x00080000`。
- data pending 有效容量接近 `64MB - 256KB metadata`，不再按每个 256KB 物理块只使用 64KB 计算。
- 满盘或下一物理擦除块仍含pending时拒绝新记录，不覆盖或擦除旧pending。
- `CMD09=1/0`的连续数传开关与遥控参数一起写入TMS570片内Bank7 Sector2；复位前为开启时，APP重启后自动恢复数传，不需要再次发送`CMD09=1`，且不依赖片外Flash。

再验证 64KB pending 写入和 FIFO 导出：

```text
AT+DTCLEAR
AT+DTFILL64K
AT+DTFILL64K
AT+DTPRINT
```

预期：

- 两次 `DTFILL64K OK bytes=65536 records=128`。
- `AT+DTPRINT` 返回 `DT len=133120 offset=0 count=133120`。
- record header 为 `timestamp[4] 02 7E 02 00`，payload 为 `41 42 ... 5A` 循环。

### GUI 验证

1. 启动 `tools\spi_gui_tester\spi_gui_tester.exe`。
2. 点击 `Scan/Auto`。
3. SPI1 选择 SN1，SPI2 选择 SN2；如果日志对应关系反了，就交换选择。
4. 点击 `Start SPI1 TM`。
5. 确认 SPI1 log 每秒输出 telemetry，并且至少 2 分钟不冻结。
6. 点击 `Start SPI2 DT`。
7. 在 UART 写入数据：

```text
AT+DTWRITE=H,7,1D2E9B
AT+DTPRINT
```

预期：`DT len` 增加，record bytes 包含 `format=02 type=07 length=0003 1D 2E 9B`。

8. 在 GUI 选择 `CMD_09 data transfer`，点击 `Send`。
9. 预期 SPI2 log 包含：

```text
SPI2 capture started armDelayMs=100 timeoutMs=3000
DT frame=1 bytes=896
RECORD index=... format=hex type=0x07 length=3 content=1D 2E 9B
```

10. 在 UART 执行：

```text
AT+DTPRINT
```

预期：对已经包含在发送快照中的数据，完整896-byte frame成功发送后，`AT+DTPRINT`返回`DT len=0 offset=0 count=0`。

11. 至少重复两次“写入 + `CMD_09`”。第二次及后续传输也必须能解码，不能持续返回 `first=43 59...` 或 `first=86 B3...` 这类垃圾数据。

12. 测试 manual raw SPI1 frame：
- 选择 `Manual raw SPI1 frame`。
- Params 输入：`76 25 09 01 00 00 00 00 00 0A`。
- 点击 `Send`。
- 预期：frame 按输入原样发送，并且能像 `CMD_09` 一样触发数传。
- 再分别输入短帧 `76 25 09` 和长帧 `76 25 09 01 00 00 00 00 00 0A AA BB`，预期工具按实际长度发送，不自动补齐或截断。

### UART 诊断

使用：

```text
AT+FPGATM
```

关键字段解释：

- 收到 SPI1 命令时，`rxFrames` 应增加。
- idle 时 `lastPhysicalRx=00...` 是正常现象。
- `ram` 是当前 RAM pending 字节数。
- `pending` 是 flash + RAM pending 快照大小。
- `active=1` 表示发送快照处于 active 状态。
- `CMD_09 PARAM[0]=1` 会让 `starts` 增加，`PARAM[0]=0` 关闭数传。
- frame 构建成功时 `built` 增加。
- 896-byte frame完整完成后`sent`才增加。
- 发送失败时 `sendErr` 增加。
- `lastBuild=1` 表示 frame build 成功。
- `lastSend=0` 表示最近一次 send result 成功。
- slave-test 下 `slaveReady=1 slaveOff=N` 表示 SPI2 slave DMA frame 已准备好，并且 PC clock/DMA 已消耗 `N` 个字节；`dmaRxRem/dmaTxRem/dmaBTC` 用于判断 DMA 进度和完成。

## 文档同步

相关实现落地后，同步更新以下文档，保证说明与代码行为一致：

- `docs\TMS570_TK8710_架构设计.md`
- `docs\AT指令.md`
- `tools\spi_gui_tester\README.txt`

GUI README 必须包含以下约束：

- 如果 README 中仍提到可配置 SPI clock、SPI2 read mode、byte delay field、独立 CMD09 button，删除这些过时描述。
- 记录固定 SPI1 mode 0 和固定 SPI2 mode 2。
- 记录 `Manual raw SPI1 frame` 支持 1..128 字节原样发送。
- 记录 SPI2 persistent handle 和 CMD09-triggered capture 行为。

## 验收清单

提交交付结论前，运行并记录每条适用命令的输出：

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\spi_gui_tester\build.ps1
.\tools\spi_gui_tester\spi_gui_tester.exe selftest
powershell -ExecutionPolicy Bypass -File .\scripts\build-tms570.ps1 -Configuration Debug -FpgaSelfTest
powershell -ExecutionPolicy Bypass -File .\scripts\build-tms570.ps1 -Configuration Debug -FpgaSelfTest -DataTransferSpi2SlaveTest
```

预期：

- GUI selftest: `SELFTEST PASS`。
- 固件构建：`Finished building target`。

如果硬件可用，硬件验收要求：

- SPI1 telemetry 运行超过 2 分钟，GUI 不冻结。
- SPI1 `CMD_09 PARAM[0]=1` 不会意外重复触发。
- `AT+DTWRITE` 创建 pending records，且可通过 `AT+DTPRINT` 查看。
- slave-test 模式下 GUI `CMD_09 PARAM[0]=1` 能 capture 并解码 SPI2 frame。
- 数传打开后重复写入可以反复解码，不是只有第一次成功。
- 成功完成完整896-byte transfer后，如果发送期间没有新增records，`AT+DTPRINT`对已发送快照返回`DT len=0`。
- Manual raw SPI1 frame 按实际长度发送精确字节；只有精确匹配合法 10-byte `CMD_09` 打开帧时触发 SPI2 capture。

## 交付报告格式

交付时报告以下内容：

- 按固件、工具、文档分组列出改动文件。
- 汇总实际运行的构建/测试命令和输出。
- 报告硬件验证结果；如果无法运行硬件验证，明确说明原因。
- 已知限制：JTOOL 不能被动 capture 正式 SPI2 master path；`DATA_TRANSFER_SPI2_SLAVE_TEST` 仅用于 bench。

只有在所有非硬件构建和 selftest 都通过，并且硬件验证通过或明确说明硬件不可用时，才可以声明项目完成。
