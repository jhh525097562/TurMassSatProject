同步参数（第15项，可选）：
AT+SETPARAM=6,0,0,0,0,52,0,52,0,477800000,126,46,255,255,1
1为本地同步，0为外部同步；省略第15项时为本地同步。
配置进入待生效工作参数，执行AT+SETMODE后应用；外部同步需要实际外部脉冲。上电默认本地同步，目前不保存外部同步选择到Flash，也未新增FPGA/CAN遥控命令字。

模式6：
AT+SETPARAM=6,0,0,0,0,52,0,52,0,477800000,126,46,255,255
AT+SETMODE=2
AT+STATE
AT+TM
AT+STOP

直流参数：
AT+SETTXDC=<antenna>,<i16>,<q16>
执行成功后按 antenna=0..7 分别持久化 I/Q DC 参数；TMS570 重启时会逐个恢复已配置天线。

运行期自检：
AT+SELFTEST
执行一次 APP 自检，检查遥控参数保存区状态、ECC/ESM 状态、ADC1~4 转换/FIFO状态，并打印当前运行期异常告警bitmap：
SELFTEST faults=0xXXXXXXXX
该 bitmap 复位后清零；置位后持续上报到本次复位结束，并同步到遥测 DATA49..DATA52。

数传打印：
AT+DTPRINT=<offset>,<length>
按十六进制打印指定范围待数传数据，单次最多 512 字节。

AT+DTPRINT
按十六进制打印全部待数传数据，可粘贴到 `tools/data_transfer_tester` 解析成逐条记录。

数传记录格式：
timestamp[4] + format[1] + type[1] + length[2] + payload[length]
format=0x01 表示字符串，format=0x02 表示 hex/二进制。SPI2 数传帧格式为 sync[4] + dataLength[2] + packetSeq[2] + data[0..501] + checksum[2]。单条记录可跨多个 512 字节 SPI2 帧；例如 512 字节 payload 加 8 字节记录头会拆为至少 2 包。中途停止允许重传和重复接收。正常提交到 Flash 的数据可在重启后读出；未写满 128 KiB 的 SRAM 尾部以及掉电中断的写入允许丢失，不保证断电后的数据完整性。内部元数据仍按 8 KiB 更新，只接受校验通过且地址合法、8 KiB 对齐的记录，兼容旧队列；异常时阻止继续写入，避免使用损坏的指针。

数传64K测试数据写入：
AT+DTFILL64K
向数传 pending 区追加 65536 字节测试 payload。数据按英文大写字母 `A` 到 `Z` 循环生成，内部拆成 128 条 binary record，每条 payload 512 字节，record type 固定为 `0x7E`。执行成功打印：
DTFILL64K OK bytes=65536 records=128
DTFILL64K STORAGE flashBytes=0 flashCapacity=66838528 flashPct=0 flashValid=1 ram=66560
上面的数值对应空队列、无其他数据源、数传发送关闭时的首次写入。2026-12-03 起，两块数传缓存 `ram`、`txRam` 均位于片外 SRAM，各为 128 KiB；累计满 128 KiB（含记录头）才触发整批写 Flash。内部每 8 KiB 校验并保存指针，以兼容旧队列和掉电保护；256 KiB 管理块从空队列开始依次容纳两批 128 KiB，第二批不重复擦除。旧队列指针可能是任意合法的 8 KiB 边界，新批次会按实际地址跨块/回绕。
首次执行 `AT+DTFILL64K` 的 66560 字节全部留在 SRAM；第二次执行后，Flash 为 131072 字节，SRAM 为 2048 字节。可用 `AT+DTPRINT` 导出查看，每 512 字节 payload 前仍包含 8 字节 record header。Flash 初始化失败时可暂存最多 128 KiB，满后拒绝追加；SRAM 自检失败时拒绝数传读写和发送。开启数传后，不足 128 KiB 的数据也可直接发送，不必等待落盘。
Flash 遥测是向下取整的百分比。空队列连续执行 11 次后，已落盘 729088 字节、RAM 剩余 3072 字节，`flashPct=1`。不要在每次写入之间执行 `AT+DTCLEAR`。详细步骤见 [片外FLASH占用率AT验证_20261126.md](片外FLASH占用率AT验证_20261126.md)。

数传pending清空：
AT+DTCLEAR
清空当前待数传 pending 数据和 metadata。做 64K/128K 测试前建议先执行一次，避免旧 metadata 指向的历史 flash 内容出现在 `AT+DTPRINT` 开头。执行成功打印：
DTCLEAR OK
这条指令会丢弃全部待数传数据，并擦除元数据所在的 256KB 管理块、重新保存空队列状态；数据区在后续重新使用时按 256KB 管理块擦除。驱动按芯片 ID 适配实际物理擦除大小：`010220` 一次擦除 256KB；`20BA20` 连续擦除 4 个相邻 64KB。

SPI5 flash写读诊断：
AT+DTFLASHTEST
破坏性诊断，会先清空 pending，然后擦除数传 data 起始 sector，写入 256 字节测试 pattern 并读回校验。成功打印：
DTFLASHTEST first=A5 last=5A mismatch=256
DTFLASHTEST OK
如果读回仍为 `FF` 或某字节不匹配，会打印首尾字节和第一个 mismatch offset，并返回 `DTFLASHTEST verify=FAIL`。

SPI5 flash双sector写读诊断：
AT+DTFLASH2TEST
破坏性诊断，会先清空 pending，然后分别擦写数传 data sector 0 和 data sector 1 的第一页，再回读两个 sector，验证擦写第二个 sector 是否破坏第一个 sector。成功打印：
DTFLASH2TEST s0 first=A5 last=5A mismatch=256
DTFLASH2TEST s1 first=5A last=A5 mismatch=256
DTFLASH2TEST OK
如果擦写第二个 sector 后第一个 sector 变成 `FF`，通常表示 erase 地址或 flash 命令集不匹配。

SPI5 flash状态诊断：
AT+DTFLASHID
读取 JEDEC ID，用于确认 flash 型号和指令集。原板卡示例：
DTFLASHID JEDEC=010220
当前驱动另支持 `20BA20`（64KB 物理擦除）；未知 ID 的擦除操作返回失败，不猜测擦除范围。

SPI5 flash状态诊断：
AT+DTFLASHSTAT
读取 flash status register 1/2，用于判断 block protect、quad enable 等状态位。成功打印：
DTFLASHSTAT SR1=00 SR2=00

SPI5 flash固定地址dump：
AT+DTFLASHDUMP
读取 metadata 起始地址、data sector 0 起始地址、下一个 256KB 管理块起始地址各 16 字节，用于对比擦写是否生效。每个管理块内连续放置 32 个 8KB 逻辑数据块，物理擦除大小由芯片 ID 决定。输出示例：
addr=00000000 data=...
addr=00040000 data=...
addr=00080000 data=...

模式6：
AT+SETPARAM=6,0,0,0,0,52,0,52,0,477800000,126,46,255,255
AT+SETMODE=3
AT+STATE
AT+TM
AT+STOP

模式7：
AT+SETPARAM=6,0,0,0,0,52,0,52,0,509100000,126,46,255,255
AT+SETMODE=3
AT+STATE
AT+TM
AT+STOP

模式8：
AT+SETPARAM=8,0,0,0,0,52,0,52,0,477800000,126,46,255,255
AT+SETMODE=3
AT+STATE
AT+TM
AT+STOP

发送Tone：
AT+SETPARAM=8,0,0,0,0,52,0,52,0,477800000,126,46,255,255
AT+SETMODE=4
AT+STOP

ACM校准：
AT+SETPARAM=6,0,0,0,0,52,0,52,0,477800000,126,46,255,255
AT+SETMODE=5

扫频：
AT+SETPARAM=6,0,0,0,0,52,0,52,0,477800000,126,46,255,255
AT+SETMODE=0

采数：
AT+SETPARAM=6,0,0,0,0,52,0,52,0,477800000,126,46,255,255
AT+SETMODE=6

接收灵敏度：

AT+STOP
AT+SETPARAM=6,0,11776,0,0,0,0,22,69536,509100000,126,42,255,255
AT+SETMODE=7
AT+STATE
AT+TM

数传掉电保护（2026-11-25）：
`AT+DTFILL64K` 返回 `flashErr=7` 表示下一写入位置不是空白，可能是上次掉电留下的未提交数据；`flashErr=8` 表示元数据读取失败、记录损坏或地址不合法；`flashErr=6` 表示元数据擦除、写入或读回校验失败。这些状态会阻止继续入队或开始新的数传发送，不使用异常指针访问内存。确认可以丢弃队列后，执行 `AT+DTCLEAR`；只有它成功返回后才重新写入。
本保护允许丢失断电前的数据，不提供任意断电时刻的数据恢复保证。当前正式板使用片外 SRAM；数传、采集、FFT 和扫频均依赖 SRAM 自检通过。`flashErr=9` 表示 SRAM 不可用，并非 Flash 擦写错误。

片外 SRAM 检查（2026-12-03）：
`AT+FPGATM` 的 `DT` 行输出 `ramCapacity=131072 flashBatch=131072 sram=1/0`，分别为缓冲容量、写 Flash 触发量、自检状态。启动时自动执行全片 1 MiB 自检，包括不带 8710 的测试固件。
`AT+SRAMTEST` 会覆盖 SRAM，必须先 `AT+STOP`、通过 `CMD_09=0` 关闭数传，并确保 RAM 队列与发送快照为空、SPI2 DMA 空闲，否则返回 busy。只存于 Flash 的待发数据可保留。若通过 `AT+DTCLEAR` 清空 RAM，也会丢弃全部 Flash 待发数据；请只在允许丢弃时使用。测试完成不会自动恢复工作模式。
