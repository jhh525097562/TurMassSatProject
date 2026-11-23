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
format=0x01 表示字符串，format=0x02 表示 hex/二进制。SPI2 数传帧格式为 sync[4] + dataLength[2] + packetSeq[2] + data[0..501] + checksum[2]。单条记录可跨多个 512 字节 SPI2 帧；例如 512 字节 payload 加 8 字节记录头会拆为至少 2 包。中途停止、掉电或重启时，未确认清理的 pending 数据保留，允许重传和重复接收，但不允许丢失 pending 数据。

数传64K测试数据写入：
AT+DTFILL64K
向数传 pending 区追加 65536 字节测试 payload。数据按英文大写字母 `A` 到 `Z` 循环生成，内部拆成 128 条 binary record，每条 payload 512 字节，record type 固定为 `0x7E`。执行成功打印：
DTFILL64K OK bytes=65536 records=128
连续调用两次后，会追加 128KB 的 A-Z 循环 payload，可用 `AT+DTPRINT` 导出查看；导出内容中每 512 字节 payload 前仍包含正常的 8 字节 record header。

数传pending清空：
AT+DTCLEAR
清空当前待数传 pending 数据和 metadata。做 64K/128K 测试前建议先执行一次，避免旧 metadata 指向的历史 flash 内容出现在 `AT+DTPRINT` 开头。执行成功打印：
DTCLEAR OK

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
读取 JEDEC ID，用于确认 flash 型号和指令集。当前硬件成功打印：
DTFLASHID JEDEC=010220

SPI5 flash状态诊断：
AT+DTFLASHSTAT
读取 flash status register 1/2，用于判断 block protect、quad enable 等状态位。成功打印：
DTFLASHSTAT SR1=00 SR2=00

SPI5 flash固定地址dump：
AT+DTFLASHDUMP
读取 metadata 起始地址、data sector 0 起始地址、下一个 256KB 物理擦除块起始地址各 16 字节，用于对比擦写是否生效。当前 flash 按 256KB 物理块擦除，每个物理块内连续放置 4 个 64KB 逻辑数据块。输出示例：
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
