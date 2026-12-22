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
读取并打印当前 APP 已锁存的异常告警 bitmap。本命令不重新触发参数区、ECC/ESM、ADC或TK8710硬件自检：
SELFTEST faults=0xXXXXXXXX
该 bitmap 复位后清零；置位后持续上报到本次复位结束，并同步到遥测 DATA49..DATA52。
当前检测入口包括 ADC读取失败和直流初始化失败；其他已定义故障位不能仅凭命令返回OK认定检测能力已经实现。参数区读取状态另用`AT+PARAMSTORE`查询。

打印模式保留入口：
AT+PRINTMODE=<target>,<mode>
当前没有实现打印模式切换。参数格式错误返回`ERROR PRINTMODE needs 2 values`，格式正确返回`ERROR PRINTMODE unsupported`。

RF寄存器接口：
AT+RRF=<index>,<address>：index=0..7，为单路索引。
AT+WRF=<mask>,<address>,<value>：mask=0..255，为八路选择位图；mask=0不选择任何RF。
AT层接收16位地址和32位值，当前RF驱动实际读取地址低7位、写入数据低8位。接收增益的写命令地址为0x8C，读地址为0x0C。WRF返回OK表示底层传输已返回成功，寄存器实际写入效果需RRF核对。

ACM结果：
AT+ACM返回`OK result=1`表示请求受理。`AT+TM`中的pending/running/completed用于区分排队与完成。
`ACM_RESULT validCount`是有效校准次数，不是有效天线数；`last`保留驱动的校准返回值，正数表示有效校准次数。八路因子见`ACM_FACTOR ant=1..8`，天线位图见`antMask`。

数传打印：
AT+DTPRINT=<offset>,<length>
按十六进制打印指定范围待数传数据，单次最多 512 字节。

AT+DTPRINT
按十六进制打印全部待数传数据，可粘贴到 `tools/data_transfer_tester` 解析成逐条记录。

数传记录格式：
timestamp[4] + format[1] + type[1] + length[2] + payload[length]
format=0x01 表示字符串，format=0x02 表示 hex/二进制。RS422数传帧固定896字节：sync[4] + protocol[1] + type[1] + packetSeq[3] + signal[1] + dataLength[2] + data[883] + checksum[1]。数据不足883字节时填充0xAA；单条记录连同8字节记录头超过883字节时可跨多个RS422帧。停止数传后可重发尚未清理的数据；复位后已持久化的Flash部分可恢复，尚在RAM的尾部不能保证保持，跨块记录可能不完整。该缓存机制不提供全部pending数据的掉电保持保证。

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
破坏性诊断，仅允许在CONTROL_READY、数传关闭、pending为空时执行。模式运行或数传活动返回`ERROR flash diagnostic busy`；pending非空返回`ERROR flash diagnostic pending data`。需要由操作者先明确执行STOP/停止数传及DTCLEAR，不自动清掉待发数据。准备成功后擦除数传 data 起始 sector，写入256字节pattern并读回校验。成功打印：
DTFLASHTEST first=A5 last=5A mismatch=256
DTFLASHTEST OK
如果读回仍为 `FF` 或某字节不匹配，会打印首尾字节和第一个 mismatch offset，并返回 `DTFLASHTEST verify=FAIL`。

SPI5 flash 4字节地址写读诊断：
AT+DTFLASH2TEST
破坏性诊断，状态及pending保护与DTFLASHTEST相同。准备成功后分别擦写`0x00040000`和`0x01040000`的第一页。两个地址的低24 bit相同，用于检查64 MiB Flash的4字节地址读、写、擦除不会发生16 MiB回卷。成功打印：
DTFLASH2TEST addr0=00040000 addr1=01040000
DTFLASH2TEST s0 first=A5 last=5A mismatch=256
DTFLASH2TEST s1 first=5A last=A5 mismatch=256
DTFLASH2TEST OK
如果两个地址读回相同或低地址在高地址擦写后改变，通常表示地址被截断为24 bit或flash命令集不匹配。

SPI5 flash状态诊断：
AT+DTFLASHID
读取 JEDEC ID，用于确认 flash 型号和指令集。当前驱动支持的设备 ID 为 `010220`，正常响应示例：
DTFLASHID init=OK JEDEC=010220

初始化需通过就绪检查，并连续三次读到 `010220`；ID 不匹配或读取失败时返回 `init=FAIL`。状态寄存器为 `00` 不能单独证明 Flash 可用。该命令即使初始化失败也会尝试打印本次读取的 ID，便于定位通信问题；初始化通过仍不代表擦写回读测试通过。

SPI5 flash状态诊断：
AT+DTFLASHSTAT
读取 flash status register 1/2，用于判断 block protect、quad enable 等状态位。成功打印：
DTFLASHSTAT init=OK SR1=00 SR2=00

片内参数存储状态（只读，升级接收期间也允许查询）：
AT+PARAMSTORE
示例：PARAMSTORE state=0 version=4 seqHi=0x00000000 seqLo=0x000005E5 copies=3 readErrors=0 isolated=0
state=0表示健康；非0为《参数存储读写机制与保护设计_v1.0》返回码的绝对值。
version为实际读取的格式版本；seqHi/seqLo组成64位保存序号。
copies=1/2/3分别表示A/B/两区具有最新记录；readErrors按A/B位报告读取错误。
isolated=1表示Flash事务已隔离，需要复位后重新检查；查询本身不写Flash。
健康状态下重复保存同值不增加序号；单副本同值保存会修复另一份。
升级接收期间，设置参数、写寄存器、清缓存和AT复位等变更命令返回ERROR upgrade busy；可用CAN 0x10退出上注。

SPI5 flash固定地址dump：
AT+DTFLASHDUMP
读取 metadata 起始地址、data sector 0 起始地址、下一个 256KB 物理擦除块起始地址各 16 字节，用于对比擦写是否生效。当前 flash 按 256KB 物理块擦除，每个物理块内连续放置 4 个 64KB 逻辑数据块。输出示例：
addr=00000000 data=...
addr=00040000 data=...
addr=00080000 data=...

模式7：
AT+SETPARAM=7,0,0,0,0,52,0,52,0,477800000,126,46,255,255
AT+SETMODE=2
AT+STATE
AT+TM
AT+STOP

模式8：
AT+SETPARAM=8,0,0,0,0,52,0,52,0,477800000,126,46,255,255
AT+SETMODE=2
AT+STATE
AT+TM
AT+STOP
发送Tone：
AT+SETPARAM=8,0,0,0,0,52,0,52,0,477800000,126,46,255,255
AT+SETMODE=4
AT+STOP
