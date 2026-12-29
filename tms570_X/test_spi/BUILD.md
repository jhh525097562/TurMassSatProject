# 测试固件与正式固件编译指南

四类主要目标为根 prod、根 test、`test_spi/default` 和 `test_spi/bench`，全部使用 **TMS570 LIN UART，当前已验证主机端口 COM47，115200 8N1**。独立 default 是 SPI1 从机 / SPI2 主机，bench 是双从机；两者 UART 相同，版本仍为 `1.0.1`。2026-10-16 四类构建、两个 GUI 和产物校验已完成。重插适配器后，根协议 64 KiB 传输和 raw GUI 的 42 个实板用例均通过；主机配置接收端仍未验证。结果及当前 GUI 哈希见[重插后报告](../reports/four_modes_lin_20261015/replug_followup.md)。

当前 COM47 已收到 `spi2=SLAVE uart=LIN_UART` 的 STATUS，作为工具默认端口。CH340 此前枚举为 COM55，但测试中无响应；本轮收尾仅枚举到 COM47，COM39/COM56 是历史端口选择。MCU 的 `scilinREG` LIN 外设与主机 USB 设备名称、COM 编号是不同概念，应按实际响应选择端口，不能依据 CH340/XDS100 名称推断 MCU 外设。历史报告和日志保留原记录。raw GUI 的 COM 输入框可编辑，CLI 用 `--com`、板级和硬件 GUI 测试脚本用 `-Port` 覆盖默认值。

本指南分别说明独立 `test_spi` 原始字节测试固件、根工程正式业务固件和 Windows GUI 的构建。**编译与打包不会烧录板卡**，本地存在 HEX 或成功构建不能证明该镜像已经在板上运行。

所有命令都在 Windows PowerShell 5.1 中、从**整个工程根目录**执行：

```text
F:\opencode\02-new-projects\02-embedded-software\tms570ls3137_halcogen_base_570RAM
```

如果终端已经位于 `test_spi` 内，测试构建命令的脚本路径可改为 `.\scripts\build_firmware.ps1`。本文其余相对路径仍以整个工程根目录为准，不要混用这两种起点。

## 选择构建目标

| 主要目标 | MCU SPI1 | MCU SPI2 | 使用场景与入口 |
| --- | --- | --- | --- |
| `test_spi` 的 `bench` | SLAVE，mode 0 | SLAVE，mode 1 | 当前两台 JTOOL MASTER 的原始字节测试；`test_spi/scripts/build_firmware.ps1 -Variant bench` |
| `test_spi` 的 `default` | SLAVE，mode 0 | MASTER，mode 1 | SPI2 外接 SLAVE 的原始字节测试；`-Variant default` |
| 根 prod 正式业务固件 | SLAVE，mode 0 | MASTER，mode 1 | TK8710 等业务流程；`scripts/build-tms570.ps1 -Configuration Debug`，不带测试开关 |
| 根 test 协议测试固件 | SLAVE，mode 0 | SLAVE，mode 1 | `scripts/build-tms570.ps1 -Configuration Debug -DataTransferSpi2SlaveTest`；无 TK8710 时另加 `-FpgaSelfTest` |

正式业务运行需要匹配的 SPI 对端和实际 TK8710，两个SPI均为8-bit、MSB first：SPI1由外部主机提供完整128字节页，SPI2由MCU提供CLK/CS0/SIMO并在每次CS内发送512字节帧。JTOOL主机可测试其SPI1，不能作为从机接收其SPI2；不能把当前两台 USB 主机原样接入后直接用原始字节 GUI 测试。`test_spi/default` 仅是测试固件的默认角色组合，不是完整业务固件。

根 test 保留根工程的协议页/数传帧，使用 `tools/combined_spi_gui_tester`；独立 bench 才使用 `test_spi/gui/bin/spi_bench.exe` 做任意 `1..4096` 原始字节回环。当前连接下，两套 GUI 的串口均应设为 LIN/COM47/115200/8N1，协议不可混用。根角色构建选项由根工程单独维护。

## 环境与输入

| 依赖 | 当前机器路径或要求 | 用途 |
| --- | --- | --- |
| Windows PowerShell | 5.1，命令入口 `powershell` | 执行构建脚本；不使用 PowerShell 7 的 `&&` 语法 |
| TI ARM CGT | 20.2.7.LTS，`F:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS` | 两种 ARM 固件编译、链接；需包含 `bin\armcl.exe`、头文件和运行库 |
| Node.js | `node` 在 PATH 中；安装支持现有脚本的版本，建议使用当前受支持的 LTS | Boot/APP 打包及离线脚本，无需安装 npm 包 |
| CCS / GNU make | `F:\ti\ccs1281\ccs`，其中 `utils\bin\gmake.exe` | 根工程构建脚本依赖；独立测试构建不需要 CCS 的 make 工程 |
| F021 Flash API | 02.01.01，`F:\ti\Hercules\F021 Flash API\02.01.01` | 仅正式业务固件需要 `include` 和 `F021_API_CortexR4_BE_V3D16.lib` |
| 32 位 MinGW GCC | `C:\MinGW\bin\gcc.exe` | 仅在重编译 GUI 时需要，与 TI ARM 工具链分开 |
| 原始 Boot ELF | `test_spi\boot\TurMass.out` | 两种固件的合并镜像输入 |
| 本地 JTOOL SDK | `test_spi\vendor\jtool\jtool.dll`、`jtool.h` | GUI 独立分发与重编译；DLL 必须为 32 位 |

`test_spi` 固件不链接 F021 Flash API。根工程脚本先检查 CGT、F021 和 GNU make，再选择已有 CCS makefile 或直接 `armcl` 回退构建，因此即使走直接编译路径，也要满足脚本的 make 检查。编译阶段不需要 UniFlash、串口或 SPI 适配器。

已知原始 Boot 的 SHA256 为：

```text
2c98204f743e08816fc5de5d0a19a330c74142be1394912341009afb93d6075f
```

打包器会核对这个值，不接受随意替换的 Boot。`TurMass.out` 是必需输入，不是可以随手删除的中间文件；`vendor/jtool/jtool.dll` 也是需要保留的供应商依赖。现有 `.gitignore` 含 `*.out`、`*.dll` 以及输出/日志目录规则。当前工作副本不是 Git 仓库；若通过 Git 或仅源码压缩包分发，应另行确认这两个二进制输入随交付保留，不能假定它们能从源码自动恢复。

本地 HAL/启动文件已导入，来源见 [vendor/imports.json](vendor/imports.json)。`test_spi/scripts/bootstrap.js` 只用于最初的一次性导入，正常编译不要重跑，也不需要重新从根工程同步业务源码。

## 编译测试固件

当前双 USB 主机接线使用 `bench`：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\build_firmware.ps1 -Variant bench
```

成功时脚本完成编译、链接、合并镜像打包，并重新解析 HEX 文件逐字节校验。中间文件位于 `test_spi/build/bench`，稳定开发输出位于 `test_spi/images/bench`。任一步失败应先处理错误，不应将该目录中上一次保留的文件当作新产物。

所有变体都使用同一测试源码，宏选择如下：

| `-Variant` | `TEST_SPI_SPI2_SLAVE` | SPI2 / UART 标识 | 用途 |
| --- | --- | --- | --- |
| `bench` | 1 | SLAVE / `LIN_UART` | 主要双从机配置 |
| `default` | 0 | MASTER / `LIN_UART` | 主要默认配置 |
| `slave_lin` | 1 | SLAVE / `LIN_UART` | 保留已有脚本/目录名称，行为等同 bench |
| `master_legacy` | 0 | MASTER / `LIN_UART` | 保留已有脚本/目录名称，行为等同 default |

SPI1 始终为 SLAVE mode 0，SPI2 为 mode 1。UART 固定使用 `scilinREG`（`0xFFF7E400`）及同一组引脚，当前通过主机 COM47 通信，115200 8N1；没有旧 UART 分支。`TEST_SPI_UART_LEGACY` 已移除，旧命令传入此宏会报错。省略 `-Variant` 等同于 `default`，使用双 USB 主机接线时应显式传入 `bench`。

新元数据 `build.json` 与 `manifest.json.appBuild` 包含：`variant`（请求的名称）、`spi2Slave`（0/1）、`uart="LIN_UART"`、`uartPeripheral="scilinREG"`、`uartBaud=115200`、`uartFormat="8N1"`，不包含 `uartLegacy`。编译和链接只传入角色宏 `TEST_SPI_SPI2_SLAVE`，UART 寄存器/名称由头文件固定。历史名称别名保留独立输出目录，不修改已有快照；只有重新构建才获得新内容与元数据。

其他变体命令：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\build_firmware.ps1 -Variant default
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\build_firmware.ps1 -Variant slave_lin
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\build_firmware.ps1 -Variant master_legacy
```

如需覆盖编译器路径，在命令末尾增加 `-CgtRoot`：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\build_firmware.ps1 -Variant bench -CgtRoot "F:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS"
```

每个 `test_spi/images/<variant>` 包含：

| 文件 | 用途 |
| --- | --- |
| `turmass_boot_app_flash.hex` | 包含 Boot 和 APP 地址的 Intel HEX |
| `app.out` | ARM ELF32 BE32 APP，保留调试信息 |
| `app.bin` | APP 原始二进制，基址为 `0x00180000` |
| `boot.bin` | Boot 原始二进制，基址为 `0x00000000` |
| `app.map`、`linkInfo.xml` | 链接布局、RAM/Flash 占用和链接信息 |
| `build.json` | 变体、宏值、编译/链接参数、输入文件哈希 |
| `manifest.json` | 构建元数据、ELF/HEX 哈希、BIN CRC、加载段、打包时间及校验字节数 |

重新构建会更新对应变体目录。当前 CRC 和 SHA256 必须读取该次清单；启动版本行及 `__DATE__` / `__TIME__` 会影响 APP 内容，即使版本号不变，重新编译也可能产生不同哈希。

## 编译正式固件

正式业务 APP 使用根工程的 `source`、`include` 和 TK8710 相关源码。基础命令为：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-tms570.ps1 -Configuration Debug
```

**根 prod 构建不加 `-FpgaSelfTest` 或 `-DataTransferSpi2SlaveTest`。** 两个开关独立：`-FpgaSelfTest` 在共享接口校验/缓存参数，并隔离 TK8710 初始化、校准和后台射频执行，覆盖启动参数恢复和 UART 设置；`-DataTransferSpi2SlaveTest` 选择 SPI2 从机，仅前者仍是 SPI2 主机。协议、队列和持久化功能保留。根工程支持的具体构建路径以其脚本为准，CCS 工程设置也须使用匹配的宏。

根 test 的无 TK8710 双从机协议测试使用以下两个开关，结果为 SPI1 SLAVE mode 0 / SPI2 SLAVE mode 1；默认构建仍为 SPI2 MASTER mode 1：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-tms570.ps1 -Configuration Debug -FpgaSelfTest -DataTransferSpi2SlaveTest
```

该构建和根 prod 共用 Debug 输出目录，每次构建成功后应立即打包到不同的新目录，保存实际命令和参数；不能后构建 test 再把同一个 Debug ELF 当成 prod 打包。此根角色开关由独立根工程变更提供，不能通过修改 `test_spi` 的宏代替。

路径可通过三个参数覆盖，包含空格的 F021 路径必须加引号：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-tms570.ps1 -Configuration Debug -CgtRoot "F:\ti\ccs1281\ccs\tools\compiler\ti-cgt-arm_20.2.7.LTS" -CcsRoot "F:\ti\ccs1281\ccs" -F021Root "F:\ti\Hercules\F021 Flash API\02.01.01"
```

`Debug` / `Release` 选择构建配置和输出目录，不选择 SPI 主从角色。当前直接 `armcl` 回退路径对这两个配置都使用 `-O2 -g`；不能仅凭名称认为 Debug 不优化或 Release 没有调试信息。若走 CCS makefile，实际参数以该配置的生成文件为准。`-Clean` 只执行清理，之后仍须重新运行不带 `-Clean` 的编译命令。

成功的 Debug APP 为 `Debug/tms570ls3137_halcogen_base_570RAM.out`，同目录有链接 map 和链接信息 XML。当前根打包器 [build-turmass-test-image.js](../scripts/build-turmass-test-image.js) **固定读取这个 Debug ELF**，既不编译源码，也不接受 Release APP 路径参数。只构建 Release 后调用它，会读取旧 Debug 文件或因缺失而失败。

### 构建成功后再打包

下面完整流程先检查新输出目录，再编译正式 Debug APP，只有返回码为零且 ELF 存在时才打包。不要在编译失败后单独继续运行打包命令，否则可能把残留的旧 Debug ELF 当成新固件。

```powershell
& {
    $ErrorActionPreference = 'Stop'
    $productionOut = '.\combined\production_' + (Get-Date -Format 'yyyyMMdd_HHmmss_fff')
    if (Test-Path -LiteralPath $productionOut) {
        throw '输出目录已存在，请为本次构建选择新的目录。'
    }

    powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-tms570.ps1 -Configuration Debug
    if ($LASTEXITCODE -ne 0) {
        throw '正式固件编译失败，停止打包；不要使用残留的 Debug ELF。'
    }
    if (-not (Test-Path -LiteralPath '.\Debug\tms570ls3137_halcogen_base_570RAM.out' -PathType Leaf)) {
        throw '未找到本次流程需要的 Debug APP。'
    }

    node .\scripts\build-turmass-test-image.js .\test_spi\boot\TurMass.out $productionOut
    if ($LASTEXITCODE -ne 0) {
        throw '正式固件打包失败，本次输出不得作为成功交付。'
    }
}
```

重复构建时将 `$productionOut` 改为新的输出目录，保留已交付版本。使用其他安装位置时，把上一节的路径覆盖参数加到该流程中的编译命令上。脚本名中的 `test-image` 不决定固件业务类型；上述流程的 APP 来自不带 `-FpgaSelfTest` 的根工程正式构建。

正式打包目录含 `turmass_boot_app_flash.hex`、`app.out`、`app.bin`、`boot.bin`、`manifest.json`。根打包器只说明使用了已有 Debug ELF，不会推断编译宏或自动记录完整编译参数，因此正式交付还应保留该次构建日志、命令及 Debug 链接信息。打包成功也不表示正式业务已在真实 TK8710 环境验证。

## 交付路径

本轮最终归档见[四模式交付清单](../combined/four_modes_lin_20261015/README.md)：`root_production_r2` / `DE1C7894`、`root_test_r2` / `54046823`、`test_spi_default` / `4A53BF68`、`test_spi_bench` / `33192361`，均在 `combined/four_modes_lin_20261015` 下。每类使用 canonical `turmass_boot_app_flash.hex` 及同目录 manifest/profile。当前板上为 `root_test_r2`；两类 SPI2 MASTER 镜像本轮未烧录。

同级不带 `_r2` 的根目录和 `combined/main_spi_roles_restored_20261015` 为历史产物。default 中额外保留的 `turmass_boot_app_flash_v1.0.1.hex` 对应旧 APP CRC `D1FEB738`，不是当前 `4A53BF68` 镜像。独立构建仍更新 `test_spi/images/<variant>`，归档需另行保存。

以下目录保存此前 v1.0.1 的历史交付快照，不能代替上面的当前镜像。每批产物均以同目录清单为准：

| 交付内容 | 相对于整个工程根目录的 HEX 路径 |
| --- | --- |
| 历史业务固件（SPI 角色回退前） | `combined/firmware_v1.0.1_20261015/production/turmass_boot_app_flash.hex` |
| 历史双 SLAVE / `LEGACY_SCILIN` 标签（同 LIN 外设） | `combined/firmware_v1.0.1_20261015/test_spi_bench/turmass_boot_app_flash.hex` |
| 可选默认测试变体 | `combined/firmware_v1.0.1_20261015/test_spi_default/turmass_boot_app_flash.hex` |
| 可选双 SLAVE / LIN UART 测试 | `combined/firmware_v1.0.1_20261015/test_spi_slave_lin/turmass_boot_app_flash.hex` |
| 历史 SPI2 MASTER / `LEGACY_SCILIN` 标签（同 LIN 外设） | `combined/firmware_v1.0.1_20261015/test_spi_master_legacy/turmass_boot_app_flash.hex` |

测试构建脚本只更新 `test_spi/images/<variant>`，不会自动填充上述 `combined` 目录。新交付应使用新的归档目录，并把对应目录的全部产物和清单作为同一批保存；不要仅替换 HEX 而保留旧 manifest，也不要覆盖上述历史快照。正式业务的打包目录由上一节的 `$productionOut` 指定。

目录名中的 `20261015` 是这批交付的命名标识，不等于编译器时间。本节 CRC 对应上述归档；以后重新构建的 CRC、SHA256 和时间应读取新批次清单及启动日志，不能沿用本批数值。

## 镜像格式与地址

| 文件类型 | 使用方式 |
| --- | --- |
| `turmass_boot_app_flash.hex` | Intel HEX 已自带地址，包含 Boot `0x00000000` 和 APP `0x00180000`；不要再将整份 HEX 平移到 APP 基址 |
| `app.out` | APP ELF，包含段地址及调试信息，可供 CCS/JTAG 符号调试或支持 ELF 的工具使用；不包含原始 Boot |
| `app.bin` | 无地址元数据的原始 APP 字节，加载/烧录基址必须明确为 `0x00180000` |
| `boot.bin` | 无地址元数据的原始 Boot 字节，基址必须明确为 `0x00000000` |

两个打包器均检查可执行 ARM ELF32 BE32、Boot/APP 的允许 Flash 范围、原始 Boot 哈希和兼容入口指令。APP 入口在 `0x00180000`，向量表在 `0x00180020`。打包依据 ELF `PT_LOAD` 的文件字节和加载地址，包含需存于 Flash 的初始化数据，映像内部空洞填 `FF`，随后重新解析 HEX 并逐字节比对。

合并 HEX 不包含 RAM/BSS 目标地址、Bank7 或 ECC 地址记录，ECC 由配置正确的烧录器生成。没有 Bank7 记录只说明镜像内容，不代表任何烧录器擦除配置都会保留 Bank7；板级写入和回读属于独立流程。

`test_spi/scripts/board.ps1` 是 bench 接线的专用工具，默认 COM47。在访问目标前校验 `images/bench` 的双从机宏、新 LIN 元数据和 HEX 哈希，并依赖对应基线备份；旧 `uartLegacy` 清单被拒绝并提示重新构建。它不能用作根 prod/test 或独立 default 的通用烧录命令。相关 bench 工具说明见 [README.md](README.md)。

## 确认版本输出

当前两套 APP 的版本均为 `1.0.1`，但版本定义来自各自现有源码：

| APP | 版本与输出位置 |
| --- | --- |
| 独立测试 | [firmware/test_spi_config.h](firmware/test_spi_config.h) 的 `TEST_SPI_VERSION`；[firmware/main.c](firmware/main.c) 在原 READY 前输出独立版本行 |
| 正式业务 | [include/fpga_protocol.h](../include/fpga_protocol.h) 的 `FPGA_PROTOCOL_VERSION_MAJOR/MINOR/PATCH` 为 `1/0/1`；[source/sys_main.c](../source/sys_main.c) 已输出版本行 |

正式业务版本和打印逻辑已经存在，无需为了编译另加一套定义。两套 APP 启动时的版本行格式示例如下，其中日期和时间仅示范格式，不是本次构建记录：

```text
APP version=1.0.1 build=Oct 15 2026 14:23:45
```

`build` 来自编译器 `__DATE__` 和 `__TIME__`，表示相关源文件编译时的本地日期和时间；不是板卡 RTC、启动时间、打包时间或烧录时间。`manifest.json` 的 `created` 则是打包时的 UTC 时间。测试 bench 的下一行仍为：

```text
TEST_SPI READY spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200 max=4096
```

其他独立测试变体只按宏改变 `spi2`，`uart` 一律为 `LIN_UART`。测试 STATUS 字段格式保持不变，GUI 继续使用 READY/新鲜 STATUS 检查角色和错误；仅为已有历史固件兼容读取同一 LIN 外设的 `LEGACY_SCILIN` 标签。只有版本行不能满足预检。错过启动日志后，STATUS 能识别运行中的测试固件，但不含版本或编译时间，不能替代版本记录。

## 可选 GUI 构建

GUI 与 ARM APP 分开构建。以下命令使用 32 位 MinGW，并将本地供应商 DLL 复制到 `test_spi/gui/bin`：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\build_gui.ps1
```

构建脚本当前固定使用 `C:\MinGW\bin\gcc.exe`，没有 `-CgtRoot` 或 GCC 路径参数。若要构建后执行不访问硬件的模拟检查：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\build_gui.ps1 -Test
```

`-Test` 使用模拟/内存测试，不加载 JTOOL、不打开 COM。仅复制 DLL 的构建步骤也不会访问适配器。更多 `--self-test`、`--gui-smoke`、`--mock` 和 UART 诊断回归用法见 [GUI README](gui/README.md)。

## 检查与历史边界

无需编译固件即可检查构建参数和板级元数据拒绝规则，全程使用配置表达式与内存清单，不运行板级脚本或硬件工具：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\test_spi\scripts\verify_lin_contracts.ps1
```

单次测试构建已包含打包校验。后续 default/bench 及 GUI 均已生成时，可额外运行不连接硬件的产物检查：

```powershell
node .\test_spi\scripts\verify_artifacts.js
# 已重新构建全部历史名称别名时：
node .\test_spi\scripts\verify_artifacts.js default bench slave_lin master_legacy
```

该脚本默认需要 default/bench，额外变体通过参数显式选择；还需要导入清单、GUI/SDK 文件及 `test_spi/logs` 输出目录。它核对新 LIN 元数据、宏、源码和产物哈希、链接布局，并新建带时间戳的校验汇总，保留旧汇总。未重建的历史镜像会被拒绝，不应手工改清单绕过；该检查不是业务运行测试或烧录验证。

[84 例 / 45,031 字节的历史报告](reports/hardware_20261015.md)与[后续 49 例 / 29,610 字节的恢复报告](reports/recovery_20261015.md)对应旧版 bench 镜像。新增版本行后需要独立记录新构建及实际验证结果，不能复用旧 CRC 或将历史通过结论直接标到新镜像。历史报告、日志和备份可能不在 Git/源码分发中；证据缺失时不能声称已经复核。本指南提供构建方法和预期输出，不声明任何新镜像已烧录或完成硬件全量测试。
