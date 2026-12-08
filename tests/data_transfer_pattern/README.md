# 每 5 秒生成递减数传数据的测试固件

适用正式板：连接 TK8710，SPI1 从机、SPI2 主机（Mode 0，509.554 kHz）；SPI3 使用当前正式配置 CS1 / Mode 0 / 8 MHz，调试串口为 LIN UART 115200、8N1。版本号沿用 1.0.3，启动日志中的 `DT PATTERN enabled` 用于识别本测试固件。

## 运行行为

- 完成正常初始化、进入控制主循环后开始计时，第 5 秒生成第一批，此后每 5 秒尝试入队一次。
- 每批 **512 字节载荷**：`FF FE FD ... 02 01 00 FF FE FD ... 02 01 00`，每批从 FF 重新开始。
- 使用现有数传队列：`ram`、`txRam` 各为 128 KiB 片外 SRAM，依赖 SRAM 自检通过；Flash 可用时满 128 KiB 才整批写入，内部每 8 KiB 校验并保存指针；Flash 初始化失败时最多在 SRAM 暂存 128 KiB（含记录头）。
- 测试记录类型为 `0x7D`，二进制格式为 `0x02`。每条记录包含 8 字节记录头和 512 字节载荷，共 520 字节。
- 不自动打开数传。FPGA 仍通过原有 `CMD_09` 开启 SPI2 发送。开启后队列发送完保持使能，不发空帧；后续每 5 秒生成的数据自动发送，直到收到 `CMD_09 OFF`。包号跨空闲期连续递增，重复 ON 不重置包号；OFF 后重新 ON 从 0 开始。
- 正常 8710 初始化、工作参数、AT 指令和业务逻辑继续生效。工作模式产生的其他数据可能共用队列，可按记录类型区分测试数据。
- 入队失败后等待下一次 5 秒时机，不忙重试、不补发积压的定时事件。主循环继续处理串口、遥控遥测和看门狗。

生成的是数传**载荷**，不是直接把 SPI2 整帧替换为递减字节。SPI2 仍为每帧 512 字节，带同步头、长度、包号、校验及 5A 填充；每帧最多携带 502 字节记录流。若只发送一条 520 字节记录，会分成两帧（502 + 18 字节）。连续记录按现有字节流拼接，可跨 SPI2 帧。

## 查看结果

启动时：

```text
DT PATTERN enabled: period=5000ms payload=512 type=0x7D pattern=FF..00x2; TX via CMD_09
```

每次尝试只打印一行 UART 日志，不打印载荷内容，也不把这行日志追加到数传队列：

```text
DT PATTERN attempt=1 bytes=512 queued pending=520 ram=520 flashErr=0
```

失败时 `queued` 改成 `FAIL`。`attempt` 是尝试次数，包含失败次数；`pending` 是队列中待发送的总字节数；`ram` 是写入缓存当前字节数。SPI2 完整发送一帧后，现有日志打印 `DT TX seq=<包号>`。

可用 `AT+FPGATM` 查看队列状态，用 `AT+DTPRINT=0,64` 查看队首记录。队首恰为测试记录时，前 8 字节为记录头（UTC 时间戳 4 字节、`02 7D 02 00`），其后应从 `FF FE FD FC ...` 开始。

当队列初始为空、只生成测试记录、没有开启发送时：

- Flash 正常：第 253 批（约 1265 秒）使总量达到 131560 字节，写入前 131072 字节到 Flash，SRAM 留下 488 字节。
- Flash 未初始化成功：前 252 批占 131040 字节，第 253 批起因空间不足整条拒绝，不写入半条记录；每 5 秒报告一次失败。发送并释放队列后，下一次定时尝试可以继续入队。
- `flashErr=0` 不能单独证明 Flash 正常；当前驱动的初始化失败可能表现为 ID/状态读取失败，而该字段仍为 0。

本固件仍要求 TK8710 正常完成初始化。若启动停在 `TK8710 version is invalid` 等错误处，尚未进入定时生成主循环。

## 编译和烧录文件

在项目根目录执行：

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build-tms570.ps1 -Configuration Debug -DataTransferPatternTest

powershell -ExecutionPolicy Bypass -File .\scripts\build-combined-image.ps1 -AppImage Diagnostics/DataTransferPatternTest/Debug/tms570_data_transfer_pattern_test.out -OutputDirectory Diagnostics/DataTransferPatternTest/Debug/combined
```

第二条命令复用 `bootloader/Debug/tms570ls3137_bootloader.out`；如本机尚未编译 Boot，先按项目编译说明生成 Boot。

输出位于 `Diagnostics/DataTransferPatternTest/Debug/`：

| 文件 | 用途 |
| --- | --- |
| `tms570_data_transfer_pattern_test.out` | TI 调试器 APP 文件 |
| `tms570_data_transfer_pattern_test.hex` | APP Intel HEX，地址 0x00180000 |
| `tms570_data_transfer_pattern_test.bin` | APP 原始二进制，写入地址 0x00180000 |
| `combined/tms570_boot_app_flash.hex` | **推荐整包烧录：Boot + 本测试 APP + 匹配的启动长度/CRC 元数据** |

单独 APP HEX/BIN 不包含旧 Boot 所需的长度/CRC 元数据，使用旧 Boot 时应烧录上述合并文件。未带 `-DataTransferPatternTest` 的正式编译不包含定时生成代码；该开关不能与无 8710、SPI2 从机、寄存器测试或回滚开关混用。

## 验证

`tests/data_transfer_pattern_test.c` 使用真实数传队列实现和模拟 Flash/SPI 发送，覆盖定时与时钟回绕、递减字节、跨 128 KiB 门槛落盘、SPI2 帧校验与完整数据、Flash 不可用时的有界失败和发送后恢复，以及单次 ON 跨空队列自动发送下一批、OFF 后仅入队不发送。

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\run-host-tests.ps1
```

本次交付完成主机回归、TI 编译及 HEX/BIN/合并文件的一致性检查；未进行本次板上烧录测试。
