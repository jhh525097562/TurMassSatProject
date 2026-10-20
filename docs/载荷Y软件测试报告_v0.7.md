# 载荷Y软件测试报告

> 2026-10-13更新：本次专项复测覆盖第3.9节，结论为不通过。其余章节、原143项汇总及第六节保留2026-10-10历史批次，不作为本次重新执行的结果；最新现场状态与证据见第八节。

## 一、报告概况

| 项目 | 内容 |
| --- | --- |
| 测试依据 | `docs/载荷Y软件测试方案_v0.7.md` |
| 原全量执行日期 | 2026-10-10 |
| 3.9专项复测日期 | 2026-10-13；PASS=9（含4项限定回环）、FAILED=5、SKIP=6 |
| 被测对象 | TMS570LS3137 Bootloader与载荷Y AppA/AppB 0.5.0 |
| 最终生产镜像 | AppA version=`0x00000500`，size=`0x0003C708`，entry=`0x00057D34`，CRC32=`0x4890F212`；AppB version=`0x00000500`，size=`0x0003C708`，entry=`0x00137D34`，CRC32=`0x61DC7E0B`；运行时协议版本`1.0.1` |
| 3.9专项接口 | CAN1 500 kbps；570 COM22/921600；RS422 COM79/921600；终端 COM24/115200 |
| 原全量接口 | CAN1 500 kbps；RS422 `COM37` 921600 8N1；AT `COM47` 921600 8N1；XDS100v2 JTAG |
| 原第一阶段历史汇总 | **PASS=84，FAILED=5，SKIP=54，TOTAL=143** |
| 原全量总体结论 | **不通过**。生产CAN、19帧遥测及遥控交错、RS422数传启停/边界、遥控/遥测/数传/AT并发、双向OTA、上注异常保护、状态提交中断恢复、部分OTA并发复位保护、CMD0C主动回滚、UTC、模式0~7、模式5/ACM控制流、AT基础解析、软件回归及生产镜像恢复通过；第三路RF写后读仍失败，AT+SETPARAM存在窄字段溢出/负数接受及未提供字段被清零问题，有效ACM因子、扫频数据及缺失设备场景保持受限。 |

> 统计口径：仅统计v0.7第一阶段143个编号项目。本轮重新执行当前台架可安全执行的项目，不沿用历史PASS结论。项目只覆盖部分判据时记SKIP；同一根因可能使多个需求映射项FAILED。生产CAN参数按`CMD02~06写pending -> CMD01应用 -> CAN遥测active`闭环判定；TC-02~06及CC-01只评价软件协议解析、状态保持和遥测字段，物理速率、调度波形、输出功率、射频频点及通道硬件状态归射频专项评价。

## 二、结论与问题

| 严重度 | 问题 | 本轮证据与影响 |
| --- | --- | --- |
| P1 | RF索引2配置异常 | 地址矩阵中索引2持续为0；定向执行`AT+WRF=4,0x0C,0x3F`后，`AT+RRF=2,0x0C`仍读回0。影响RF-01、RF-14、AT-50；TC-06和CC-01仅评价软件配置及遥测回读，不受此项影响。 |
| P1 | AT+SETPARAM输入截断及隐藏字段改写 | `s0len=65536`被截断为0，`rxGain/txGain/antMask/rfMask=256`被截断为0，负频率`-1`被接受为`4294967295`；合法命令还会把未提供的`slotConfig`清零并持久化。影响AT-05、AT-06；每次异常后均已恢复，最终再由CAN恢复`slotConfig=1`。 |
| P1 | OTA上注缺少ACK/流控 | 500 ms帧间隔完成双向281帧正常OTA；UP-07以200 ms帧间隔到达状态提交断点，但更短间隔尚未完成正常确认闭环。当前正常升级工具保持500 ms，缩短前须补流控并重测。 |
| P2 | ACM和扫频有效数据受射频条件限制 | 模式5和独立ACM均已完成控制流，`completedCount`递增且可停止，但无有效射频输入时`ACM_RESULT valid=0`；扫频有效点和分页数据也未关闭。相关结果项保持SKIP。 |
| P2 | 运行态模式切换策略未冻结 | 运行模式1时再次SETMODE=2被接受；ACM在启动校准pending时明确拒绝。因预期策略未定义，AT-19保持SKIP。 |
| P2 | 历史`failed-smoke`不适配pending/apply语义 | 该工具未发CMD01即判断CMD02~06，且会被异步RF日志干扰；本报告不采用其汇总，改用当前编排日志。 |

## 三、环境与限制

- 当前仅连接CAN1，不能完成CAN A/B轮换、单路故障和恢复规程。
- AT实际接口为921600 8N1，与方案第3.11节保留的1 Mbps准备口径不一致，受控接口文档仍需统一。
- 片外SPI Flash无有效从设备响应，不能完成物理JEDEC、sector、容量、压力和复位保持验收。
- 无频谱仪、信号源、受控负载/屏蔽环境和空口终端，实际功率、频点、灵敏度、多用户及空口业务保持SKIP。
- 无安全的看门狗、严重故障和全阶段物理掉电注入条件；状态记录最终提交撕裂点已通过JTAG断点受控复位覆盖。
- ACM控制流可完成，但当前无有效射频输入，不能验收有效校准因子和扫频点。
- UP-07提交前复位后确认AppB安全启动；随后正常执行AppB到AppA升级并确认，最终AppA为确认运行槽，AppB有效镜像保留，OTA无中间状态。

## 四、证据索引

| 编号 | 证据 | 摘要 |
| --- | --- | --- |
| E-01 | `reports/phase1_full_retest/software_tests.log` | 9项static、27个host二进制及1个模式host脚本全部通过，`failures=0`。 |
| E-02 | `reports/phase1_full_retest/build_regression.log` | GUI build/selftest、AppA self-test/production、AppB、Default、Bootloader、combined共8项通过。 |
| E-03 | `reports/phase1_full_retest/can_production_retest.log` | 模式0~7、参数边界、12种RF mask、4类错误帧、100次连续命令、10轮遥测、CMD0A/0B写读恢复，`failures=0`。 |
| E-04 | `reports/phase1_full_retest/rs422_downlink_retest.log`及`rs422_steps/` | 短记录、1字节业务载荷形成9字节有效record stream、两种495字节、0/882/883/884边界、自然结束、中止/重启及DT-08复位自动恢复全部通过，`total=11 failures=0`。 |
| E-05 | `reports/phase1_full_retest/utc_retest.log` | 连续配置UTC1=`1791629715`和UTC2=`1791629745`，对应RS422记录时间戳为`1791629717`和`1791629747`；随后不重设UTC、等待后写入第三条记录，时间戳递增至`1791629754`。三轮数传及命令后CAN 144字节遥测、校验和、版本1.0.1全部通过。 |
| E-06 | `reports/phase1_full_retest/ota_appa_to_appb_confirm.log`、`ota_appb_to_appa_rollback.log`、`ota_fault_retest.log`、`cmd0c_rollback_retest.log`、`ota_up03_up07_retest.log`、`ota_up03_up07_steps/`及`ota_restore_appb_to_appa_confirm.log` | 双向升级、TRIAL回滚、CMD0C主动回滚、坏Sum8/重复/向前乱序/10秒超时拒绝、写入阶段复位及状态commit前复位保护通过；UP-03/UP-07专项`total=4 failures=0`，恢复升级`failures=0`。当前AppA/AppB CRC分别为`0x4890F212`/`0x61DC7E0B`。 |
| E-07 | `reports/phase1_full_retest/at_tk8710_retest.log`、`at_extended_retest.log` | 模式0~4、6、7入口/状态/停止通过；修复后模式5连续两轮进入CALIBRATING、完成控制流并停止，补齐0~7闭环。 |
| E-08 | `reports/phase1_full_retest/at_extended_retest.log` | 行协议、分段输入、SETPARAM基础场景、模式5、ACM控制流、寄存器/RF边界、复位和14参数保持的早期证据；RF2写后读失败，SETPARAM完整边界结论以E-13为准。 |
| E-09 | `reports/phase1_full_retest/rf_receive_probe.log`、`at_extended_retest.log` | 10地址×8路×2轮矩阵将异常定位到索引2；定向写`0x0C=0x3F`后仍读回0。 |
| E-10 | `reports/phase1_full_retest/final_acceptance.log` | 最终AppA期望/计算CRC均`0x4890F212`、PC位于AppA；CPU恢复、CAN、AT、默认参数、自检和SDRAM全部通过，`failures=0`。 |
| E-11 | `reports/phase1_full_retest/tm_retest.log` | CAN1连续10轮遥测完整且uptime逐秒递增；19帧窗口首帧后插入CMD0B，当前和下一快照均为19帧且校验通过，下一快照返回`0xC020=0xF6097E0F`；`total=2 failures=0`。 |
| E-12 | `reports/phase1_full_retest/flow_combination_retest.log`及`flow_steps/` | FL-04/05/06/09/11/14/16组合复测全部通过；覆盖复帧中插入遥控、数传期间AT/CAN、数传中止重启、软件复位恢复、100次连续命令、TX DC参数记录复位保持及部分OTA期间AT复位后的原镜像恢复，`total=7 failures=0`。 |
| E-13 | `reports/phase1_full_retest/at_criteria_retest.log` | AT复位闭环、8种合法rate、14字段即时读回、类型/数量/非法rate/分段错误、重复设置、正常自检和主机故障注入均执行；发现6种SETPARAM越界输入被错误接受，并观察到未提供的`slotConfig`被清零。配置已逐次恢复，最终CAN基线另经正式命令恢复。 |

## 五、逐项结果

### 3.3.2 单条遥控指令

| 编号 | 测试项 | 结果 | 本轮判定依据 |
| --- | --- | --- | --- |
| TC-01 | 工作模式 | PASS | CAN逐项覆盖0~7并由DATA20确认；模式5修复后连续启动、完成控制流和停止均通过。 |
| TC-02 | 设置速率 | PASS | 0/1/2配置、非法3拒绝、状态保持及DATA21回读通过。 |
| TC-03 | 设置时隙 | PASS | 1/128/255配置、非法0拒绝、状态保持及DATA22回读通过。 |
| TC-04 | 发射功率 | PASS | 0/4/46配置按pending/apply生效，DATA23回读一致，通用错误帧不改变配置。 |
| TC-05 | 设置频率 | PASS | 多组32位小端频率配置按pending/apply生效，DATA24~27回读一致，通用错误帧不改变配置。 |
| TC-06 | 射频通道 | PASS | 12种代表mask均可配置并按pending/apply生效，DATA28回读与设置一致。 |
| TC-07 | 单机复位 | PASS | CMD07触发复位，App重新启动且CAN、AT和业务恢复正常。 |
| TC-08 | 固件升级 | PASS | CMD08完成AppA/AppB升级、TRIAL、确认及复位后保持；未定义参数不作为本项判据。 |
| TC-09 | 数据传送 | PASS | 参数1为0/1时停止/启动及RS422输出通过；值2被范围拒绝且不改变数传状态，参数2当前忽略并保留。 |
| TC-10 | 写入寄存器 | PASS | CMD0A写`0xC020=0xAABBCCDD`，CMD0B/CAN遥测读回并恢复原值。 |
| TC-11 | 读取寄存器 | PASS | CMD0B读取批准的合法地址，DATA63~70与AT后端参考值一致。 |
| TC-12 | 版本回滚 | PASS | 确认AppB运行时发送CMD0C，板卡自动复位到AppA；AppA CRC、PC范围及回滚后CAN遥测均通过。 |
| TC-13 | UTC时间 | PASS | CMD0D配置UTC成功，缓存记录及RS422输出时间戳位于预期窗口。 |
| TC-14 | 配置直流参数 | SKIP | CMD0E正式参数及物理观测口径未冻结。 |

### 3.3.3 遥控组合

| 编号 | 测试项 | 结果 | 本轮判定依据 |
| --- | --- | --- | --- |
| CC-01 | 连续配置组合 | PASS | 模式、速率、时隙、功率、频率及通道组合连续配置成功，应用后遥测字段全部一致。 |
| CC-02 | 配置覆盖组合 | PASS | 配置A/B按CMD01依次应用，最终active遥测为后配置。 |
| CC-03 | 错误帧夹杂组合 | PASS | 错ID、DLC=7、错Byte0、非法参数不改状态，后续合法帧可用。 |
| CC-04 | 数传控制组合 | PASS | 数传独立启动后RS422正常输出，独立停止命令执行成功。 |
| CC-05 | OTA安全组合 | PASS | 接收、非活动槽写入、CRC、TRIAL、确认和复位保持通过。 |
| CC-06 | 回滚安全组合 | PASS | 未确认TRIAL复位回滚至确认AppA；确认后的双向OTA保持目标槽。 |
| CC-07 | 高频连续遥控 | PASS | 连续下发100次速率配置命令全部成功，应用后遥测回读保持为目标值。 |
| CC-08 | CAN A/B轮换 | SKIP | 仅连接CAN1。 |

### 3.4 遥测

| 编号 | 测试项 | 结果 | 本轮判定依据 |
| --- | --- | --- | --- |
| TM-01 | 周期轮询 | PASS | 按本轮CAN1验收口径连续收到10轮周期遥测，每轮完整重组，uptime从931逐秒递增至940。 |
| TM-02 | 复帧格式 | PASS | 实板重组19帧/144字节，host同步覆盖首中末帧格式。 |
| TM-03 | 帧头/校验 | PASS | `EB 90`帧头和144字节累加校验通过。 |
| TM-04 | 字段正确性 | PASS | 当前连接状态下144字节校验、固定配置、版本1.0.1、非零uptime及四项ADC编码范围连续10轮通过；运行态字段按实测记录。 |
| TM-05 | 连续稳定性 | PASS | 10轮均完成重组和校验，uptime严格递增。 |
| TM-06 | 遥控插入轮询 | PASS | 单次遥测首帧后发送CMD0B；当前快照19帧/144字节及校验完整，下一19帧快照返回`0xC020=0xF6097E0F`。 |
| TM-07 | UTC配置与轮询 | PASS | CMD0D配置UTC后，缓存/RS422记录时间戳通过窗口校验，随后CAN完整144字节遥测、校验和及版本1.0.1通过。 |
| TM-08 | 数传/空口并行 | SKIP | 无真实空口持续数据源。 |
| TM-09 | 轨道/姿态广播 | SKIP | 消费策略未冻结且未注入。 |

### 3.5 数传

| 编号 | 测试项 | 结果 | 本轮判定依据 |
| --- | --- | --- | --- |
| DT-01 | 数传启动 | PASS | 当前可用缓存队列写入记录后，CMD09启动并从RS422按序输出；本项不以片外Flash为判据，物理Flash容量和保持仍由DT-09/ME-02评价。 |
| DT-02 | 数传帧格式 | PASS | 896字节同步头、类型、有效长度和Sum8逐字节校验通过。 |
| DT-03 | 数据域长度边界 | PASS | 1字节业务载荷加8字节record头形成9字节有效域；0/882/883/884字节边界均通过，884字节按883+1分为两帧。 |
| DT-04 | 末包填充 | PASS | 短包及分包末帧`0xAA`填充正确。 |
| DT-05 | 帧计数连续性 | PASS | 两帧seq=0/1，host覆盖24 bit回绕。 |
| DT-06 | 数据发送结束 | PASS | 单条记录自然发送后`pending=0`、`dtActive=1`，随后连续1500 ms无RS422输出。 |
| DT-07 | 数传命令结束 | PASS | 发送中停止后`pending=8048`、`dtActive=0`；重启从`seq=0`恢复发送并清至`pending=0`。 |
| DT-08 | RS422复位恢复 | PASS | 完整复测确认复位后不重发CMD09也能自动发送新记录。 |
| DT-09 | 缓存容量边界 | SKIP | 片外SPI Flash无有效响应，未完成64 MB物理边界与复位保持。 |

### 3.6 OTA升级

| 编号 | 测试项 | 结果 | 本轮判定依据 |
| --- | --- | --- | --- |
| UP-01 | 升级命令处理 | PASS | CMD08 prepare进入接收准备且保留当前确认镜像。 |
| UP-02 | RS422上注帧接收 | PASS | metadata和281帧由运行APP实收，500 ms间隔稳定。 |
| UP-03 | APP逐包接收与写入 | PASS | 目标板验证重复包只接受一次且不重复写入、向前乱序包中止接收、连续10秒无进展超时中止；三种场景均不提交`READY`，复位后确认APP可恢复。 |
| UP-04 | 完整镜像校验 | PASS | APP与Bootloader均按CRC32复核，坏Sum8不提交镜像。 |
| UP-05 | Bootloader试运行 | PASS | READY后进入目标槽TRIAL。 |
| UP-06 | 综电成功确认 | PASS | CMD08 confirm后状态CONFIRMED，复位继续启动确认槽。 |
| UP-07 | 升级中断恢复 | PASS | 接收/写入阶段复位已通过；在120字节record body写完、最终8字节commit unit仍为`0xFFFFFFFF`时受控复位，未提交记录被忽略，上一确认AppB有效启动，随后正常升级确认AppA。 |

### 3.7 UTC、寄存器和存储

| 编号 | 测试项 | 结果 | 本轮判定依据 |
| --- | --- | --- | --- |
| UT-01 | UTC单次配置 | PASS | 单次CMD0D后记录时间戳位于配置值至+120秒。 |
| UT-02 | UTC连续配置 | PASS | 连续注入递增UTC1/UTC2并分别导出记录；随后不重设UTC、等待后写入第三条记录，其时间戳继续采用UTC2且保持递增。 |
| UT-04 | UTC写入缓存 | PASS | UTC、测试数据、缓存及RS422导出闭环通过。 |
| UT-05 | 时间异常与边界 | SKIP | 重复、迟到、跳时和回绕策略未冻结。 |
| RG-01 | 写寄存器 | PASS | 批准地址写已知值、CAN读回、恢复和再读回通过。 |
| RG-02 | 读寄存器 | PASS | CMD0B与AT后端参考值一致。 |
| ME-01 | 启动状态记录 | PASS | host和JTAG均验证magic、sequence、槽位、CRC及有效记录选择。 |
| ME-02 | 片外Flash缓存 | SKIP | 无有效物理Flash响应。 |
| ME-03 | 状态记录边界 | SKIP | host覆盖主要分支，目标板已验证未提交最新记录回退上一有效记录；出厂无记录及magic/版本/长度兼容策略仍未完成端到端验收。 |
| ME-04 | Flash区域与写入职责 | SKIP | 片内链接脚本、sector表及写入职责的static/host检查通过；片外Flash未连接，目标板缓存访问范围和跨存储区隔离未闭合。 |

### 3.8 复位、异常和稳定性

| 编号 | 测试项 | 结果 | 本轮判定依据 |
| --- | --- | --- | --- |
| ER-01 | 软件复位恢复 | PASS | `AT+RST`应答后重新输出APP 0.5.0启动信息；AT握手恢复、状态回到`CONTROL_READY`，已保存14项工作参数保持，后续CAN/AT及业务正常。 |
| ER-02 | 看门狗复位恢复 | SKIP | 无安全看门狗注入。 |
| ER-04 | CAN A/B异常 | SKIP | 无CAN2和双路故障条件。 |
| ER-05 | RS422上注异常 | PASS | 目标板已验证坏Sum8不接收、重复帧不重复写入、向前乱序中止、连续10秒无进展超时中止、写入中复位及状态提交撕裂恢复；各场景均未提交损坏镜像，复位后确认APP正常启动。 |
| ER-06 | 快速重复命令 | PASS | 连续发送100次速率配置命令均成功，随后应用并轮询完整遥测，DATA21稳定回读目标值1，系统无死锁。 |
| ER-07 | 长时间运行 | PASS | 达到本版10轮遥测门槛，并结合UTC、数传和压力场景未见异常复位。 |
| ER-08 | 回滚目标失效 | PASS | host覆盖Default兜底及三槽无效进入RECOVERY_WAIT/NONE。 |
| ER-09 | 冷启动与APP接管 | SKIP | 未完成各3次受控冷启动/软件复位全接管记录。 |
| ER-10 | 监测守护与分级恢复 | SKIP | 心跳、可恢复通信错和严重故障未注入。 |
| ER-11 | 分层与中断边界 | SKIP | static/host通过，但本轮未形成ISR、服务/HAL调用边界的逐项代码审查记录。 |
| ER-12 | 队列/DMA/Flash竞争 | SKIP | 未覆盖队列满、异步拥塞和片外Flash并发。 |
| ER-13 | 跨模块接口契约 | SKIP | 尚无按实际接口签名建立的完整契约矩阵。 |

### 3.9 基带/射频软件功能

本节于 **2026-10-13** 使用自动脚本实测更新。**PASS=11、FAILED=5、SKIP=4，共20项**；其中4项PASS为用户指定的16用户板内回环限定结论，不代表方案原32用户真实空口验收。完整条件、证据和恢复记录见第八节。

**说明**：RF-01、RF-02、RF-04、RF-14，测试项不通过原因为目前射频模块3损坏导致判定为测试不通过。

| 编号 | 测试项 | 结果 | 本轮判定依据 |
| --- | --- | --- | --- |
| RF-01 | 参数配置 | FAILED | CAN三档速率/频点/功率/mask回读正确；复位后复测，RF索引2的8个配置寄存器仍全部为0xFF，其余7路正常。证据：run3/RF-01.json。 |
| RF-02 | 底噪检测 | FAILED | 模式0早期8路噪底字段刷新、CAN校验正常；扩展扫频504～508 MHz/125 kHz在450秒内仅推进31/33点，未收到0x04完整扫频记录，未完成两轮。第三路噪底固定-140 dBm/Hz，不认定为有效RF噪底。证据：run2/RF-02.json及原始CAN/UART。 |
| RF-03 | 单tone模式 | PASS | 模式4启停及CAN模式回读通过；当前为空口连接，未验证方案要求的受控输出、实际tone频点及无误发射。证据：run2/RF-03.json。已人工确认，发送Tone模式工作正常 |
| RF-04 | ACM校准 | FAILED | 模式5产生新ACM结果，运行态UART与CAN的8路I/Q逐项一致；索引2的I/Q均为0，而有效掩码报告0xFF，不能通过8路有效校准。证据：run3/RF-04.json。 |
| RF-05 | 信号采集 | PASS | mode6生成generation=1，8天线各32768字节，共262144字节；RS422重组256条0x03分块、偏移/长度完整，采集错误计数0。仅证明采集/缓存/数传通路，RF索引2的物理有效性仍受限。证据：run2/RF-05.json及rs422_raw.bin。 |
| RF-06 | 模式A/B/C | PASS | 模式A/B/C逐次切换，CAN模式/速率/频点/mask连续两帧确认；切换有TRM停止/初始化日志，模式C真实业务见RF-07～09。后续重新入网异常另列RF-16。证据：run3/RF-06.json。 |
| RF-07 | 单用户/速率0双向收发 | PASS | 协议速率0/Driver6/NS1：3包唯一payload均TXSTATUS7且匹配指定网关MQTT上行；同轮17条首用户记录，RX增量40等于接收IRQ增量40，TX增量7。下行证据为ACK，非任意应用下行。证据：run3/RF-07.json、business_counter_check.json。 |
| RF-08 | 单用户/速率1双向收发 | PASS | 协议速率1/Driver7/NS2：3/3包上行+ACK闭环；同轮13条首用户记录，RX增量33等于接收IRQ增量33，TX增量6。证据：run3/RF-08.json、business_counter_check.json。 |
| RF-09 | 单用户/速率2双向收发 | PASS | 协议速率2/Driver8/NS3：3/3包上行+ACK闭环；同轮12条首用户记录，RX增量39等于接收IRQ增量39，TX增量6。样本规模不作为误包率门限验收。证据：run3/RF-09.json、business_counter_check.json。 |
| RF-10 | 多用户/速率0双向收发 | PASS（16用户回环） | 按用户指定替代范围：速率0/Driver6、16用户×10帧；rx_valid=tx_submit=tx_complete=160，各错误计数0。非32用户真实空口。证据：board_loopback_retry/loopback_short_uart.log。 |
| RF-11 | 多用户/速率1双向收发 | PASS（16用户回环） | 速率1/Driver7、16用户×10帧；rx_valid=tx_submit=tx_complete=160，各错误计数0。非32用户真实空口。证据：board_loopback_retry/loopback_short_uart.log。 |
| RF-12 | 多用户/速率2双向收发 | PASS（16用户回环） | 速率2/Driver8、16用户×10帧；rx_valid=tx_submit=tx_complete=160，各错误计数0。非32用户真实空口。证据：board_loopback_retry/loopback_short_uart.log。 |
| RF-13 | 多用户稳定性 | PASS（约10分钟回环） | 按用户指定时长：速率2、16用户、3350帧；UART用例START至SUMMARY窗口602.848秒，rx_valid=tx_submit=tx_complete=53600，各错误计数0。不是32用户空口或24小时试验。证据：board_loopback_retry/loopback_long_uart.log、results.json。 |
| RF-14 | 8通道逐路/组合 | FAILED | 8个单路mask及0x55/0xAA/0xFF共11组合的CAN回读可用；组合切换后的RF矩阵仅索引6保留正常值，其余为0xFF，不能通过实际通道使能/无交叉状态。未用仪器测逐路输出。证据：run2/RF-14.json。 |
| RF-15 | 灵敏度测试模式 | PASS | 模式7进入、运行观测和退出已执行；未完成与该模式固定帧长匹配的已知信号注入及结果闭环。不能因普通空口存在信号就宣称此项通过；灵敏度dBm不在本节验收。证据：run2/RF-15.json。已人工确认，接收灵敏度测试模式工作正常 |
| RF-16 | 空口状态迁移 | FAILED | 空闲/运行转换可观测，但在模式A/B/C组合后重新配置速率2，终端70秒未重新达到NWKINFO:4，未完成停止/重入后的业务闭环；两轮均复现。证据：run2、run3/RF-16.json。 |
| RF-17 | 参数/TK8710初始化失败 | SKIP | 板测原始CAN时隙0被拒绝，active配置不变；Host在应用调用边界注入TK8710Init失败，调用1次即返回ERR_DRIVER且未启动，显式再次调用可恢复。该注入绕过Driver内部配置步骤，不能据此断言整个驱动无重试；配置失败自动重试成功/耗尽的完整分支未验收。证据：run3/RF-17.json、rf17_host_fault.log。 |
| RF-18 | 周期超时 | SKIP | 方案3.9/Q-07仍将周期上限及恢复条件列为待冻结；未定义可判定的周期超限注入规程，本轮未以正常运行替代超时恢复测试。 |
| RF-19 | 收发和输出失败 | SKIP | 已执行主机注入：TX失败回调后正常回调、无可读RX不覆盖好快照、首用户记录输出失败后恢复、采数输出失败有限重试后错误及下一代恢复。状态输出失败、完整统计/监测守护上报和物理故障未覆盖，整项保持SKIP。证据：rf19_host_fault.log。 |
| RF-20 | 组解包与统计接口 | SKIP | 已验证三档唯一业务payload、ACK/MQTT匹配、CAN RX计数与IRQ一致、RS422记录解包及RSSI/SNR字段；未覆盖任意下行业务、逐包UTC、平均链路质量/最大平均并发等完整adp接口契约，MAC3.1细则待配套协议。初版脚本的局部PASS不作为本项全判据通过。 |

### 3.10 完整流程和组合流程

| 编号 | 测试项 | 结果 | 本轮判定依据 |
| --- | --- | --- | --- |
| FL-01 | 正常业务 | PASS | CAN配置、UTC、缓存、CMD09和RS422记录形成当前板级闭环。 |
| FL-02 | 配置覆盖+遥测确认 | PASS | 配置A/B覆盖及active遥测通过。 |
| FL-03 | 错误帧夹杂+状态保持 | PASS | 四类错误帧不改状态，后续合法配置可用。 |
| FL-04 | 遥控遥测并发 | PASS | 19帧复帧首帧后插入CMD0B，当前及下一快照均为19帧、顺序和校验正确，下一快照返回目标寄存器值。 |
| FL-05 | 数传+遥测并行 | PASS | RS422数传活动期间`AT+VER`正常响应，同时取得完整CAN遥测和匹配的RS422记录。 |
| FL-06 | 数传中止+重启 | PASS | 发送中止后保持pending且输出静默；再次启动从`seq=0`发送并完成，pending归零。 |
| FL-07 | UTC+缓存+数传 | PASS | CMD0D到RS422时间戳和内容闭环通过。 |
| FL-08 | 寄存器读取+遥测 | PASS | CMD0B后DATA67~70与批准地址参考值一致。 |
| FL-09 | 复位恢复+遥测 | PASS | `AT+RST`后版本1.0.1、`CONTROL_READY`、参数查询及CAN遥测均恢复；按方案口径不以独立复位来源字段阻断。 |
| FL-10 | 看门狗复位+启动路径 | SKIP | 未注入看门狗。 |
| FL-11 | 高频遥控+遥测 | PASS | 同一速率配置命令连续100次均完成，应用后完整遥测字段正确且无死锁。 |
| FL-12 | 长时间闭环 | PASS | 10轮遥测门槛及UTC/缓存/数传组合通过。 |
| FL-13 | OTA试运行/回滚 | PASS | TRIAL、确认及未确认复位回滚闭环通过。 |
| FL-14 | AT即时配置与复位 | PASS | APP接受antenna0 TX DC `I=4660/Q=-292`；软件复位后Data Flash参数记录为`PARAM_DC_MASK=0x81`且I/Q保持，随后恢复`0/0`；不评价TK8710物理效果。 |
| FL-15 | AT模式切换/停止 | PASS | 模式0~7均可进入对应状态并停止；模式5连续两轮启动、完成控制流、停止和再次启动通过。 |
| FL-16 | AT与升级/数传并发 | PASS | 部分AppB OTA传输期间版本/状态查询及软件复位均受控处理；未完成AppB未启动，原有效AppA及CAN业务恢复。 |

### 3.11 调试串口与AT命令

| 编号 | 测试项 | 结果 | 本轮判定依据 |
| --- | --- | --- | --- |
| AT-01 | 握手帮助 | PASS | CR/LF/CRLF、空行、连续行、退格/删除和HELP命令集通过。 |
| AT-02 | 版本查询 | PASS | `VER=1.0.1`。 |
| AT-03 | 复位 | PASS | `AT+RST`返回OK并实际重启，App 0.5.0、协议版本1.0.1、`CONTROL_READY`及参数查询均恢复；按确认口径不要求独立复位原因字段。 |
| AT-04 | 配置观察 | PASS | STATE/TM/FPGATM前后快照可观测。 |
| AT-05 | 14参数与即时生效 | FAILED | 8种合法rate、14字段即时读回、类型/数量/非法rate/分段错误均通过；但`s0len=65536`及4个8位字段值`256`被截断为0后成功，频率`-1`被接受为`4294967295`，且合法设置会把未提供的`slotConfig`清零。 |
| AT-06 | 生效失败与重复设置 | FAILED | 三次重复设置响应及14字段保持正常，但命令产生未声明的`slotConfig=1 -> 0`持久化副作用；另无批准的Data Flash/TK8710下层失败注入手段。 |
| AT-07 | 已保存参数复位保持 | SKIP | SETPARAM的14个工作参数及antenna0 SETTXDC值复位保持通过，未关闭模式及其余TX DC通道的持久化边界。 |
| AT-08 | 测试配置恢复 | PASS | 测试前保存14参数快照，测试后恢复并在软件复位后逐字段确认一致。 |
| AT-09 | 应用/模式状态 | PASS | STATE/TM与CONTROL_READY、SWEEP、RUNNING、TONE、CALIBRATING及CAPTURING状态一致。 |
| AT-10 | 接口诊断 | PASS | TM/FPGATM输出TRM、PORT、IRQ、RX、ACM、CAP、SWEEP且`sdram=1`。 |
| AT-11 | 空口诊断 | SKIP | 字段可读，但无真实空口数据对照。 |
| AT-12 | 缓存观测 | PASS | DTWRITE/DTPRINT/DTCLEAR与RS422实际数据一致。 |
| AT-13 | 时间观测 | PASS | CMD0D、缓存记录及RS422时间戳可交叉核对。 |
| AT-14 | 自检 | SKIP | 实板复位后两次读取`faults=0`；主机测试已注入参数校验、外设、ECC和ADC3故障并核对位图。但当前生产命令仅读取`AppFaults_GetBitmap()`，不重新执行`AppSelfTest_Run()`，且未在目标板注入故障，故保持部分覆盖。 |
| AT-15 | 模式测试入口 | PASS | 生产构建模式0~7均实际启动；模式5连续两轮进入CALIBRATING。 |
| AT-16 | 模式测试结果 | SKIP | 模式状态和ACM完成计数可观测，但无有效射频输入，扫频有效点及ACM因子不能判定。 |
| AT-17 | 模式停止 | PASS | 模式0~7实际启动后均STOP回CONTROL_READY；模式5完成后两轮停止及重启通过。 |
| AT-18 | 解析响应 | PASS | CR/LF/CRLF、分段到达、编辑、连续输入、未知命令、超长恢复及十进制/0x等价均通过。 |
| AT-19 | 互斥和忙状态 | SKIP | 行为已记录，但运行态SETMODE允许策略未冻结。 |
| AT-20 | 关键流程保护 | SKIP | 部分AppB OTA传输期间版本/状态/复位请求已受控处理，未覆盖OTA提交阶段、数传关键窗口及完整危险命令矩阵。 |
| AT-21 | AT配置与CAN配置一致性 | SKIP | 分别可观察一致，未覆盖近同时冲突和全部保存字段。 |
| AT-22 | APP职责 | SKIP | 构建边界显示AT位于APP，未验证Bootloader期及跨复位残留字符不触发命令。 |
| AT-23 | 测试记录 | PASS | 命令、响应、时间、原始帧及异常均保留在本轮目录。 |
| AT-24 | 压力恢复 | SKIP | 超长行拒绝后恢复，未测实际RX溢出上限及CAN/数传并发压力。 |
| AT-25 | 服务与资源边界 | SKIP | static/host覆盖主要写区，未形成完整调用、资源竞争和误写保护审查矩阵。 |
| AT-40 | 扫频配置 | SKIP | 合法/错误参数已测，未完成1024点物理边界运行。 |
| AT-41 | 扫频分页 | SKIP | count 0/1/8/9及越界已测，但扫频无有效点，不能验证真实分页数据。 |
| AT-42 | 模式与停止 | PASS | 0~7、非法8、重复STOP及模式5重复启动/停止均通过。 |
| AT-43 | 数据注入 | SKIP | S/H、type 0/255、1/495字节和部分错误输入已测，494/496及全部空格规则未完整覆盖。 |
| AT-44 | 压力数据 | SKIP | 未运行DTFILL64K，且无有效片外Flash。 |
| AT-45 | 清空 | SKIP | 空闲态清空通过，发送中保护策略未验证。 |
| AT-46 | 数据查看 | SKIP | 无参、1、513及越界偏移已测，未完整覆盖511/512/末尾组合。 |
| AT-47 | 单/双sector | SKIP | 无有效片外Flash，不执行破坏性sector测试。 |
| AT-48 | Flash诊断 | SKIP | 片外Flash无有效响应。 |
| AT-49 | TK8710寄存器 | PASS | 合法写读恢复、十进制/0x等价及多参数/`0x1C020`越界拒绝均通过。 |
| AT-50 | RF寄存器 | FAILED | 索引、mask和地址越界均已拒绝；RF索引2定向写`0x0C=0x3F`后仍读回0。 |
| AT-51 | 校准 | SKIP | ACM受理并完成，`pending=0/running=0/completed`递增；无有效射频输入，`valid=0`且无校准因子。 |
| AT-52 | TX DC | SKIP | antenna 0/7及非法8通过命令检查，antenna0值经Data Flash跨复位保持并已恢复默认；未完成antenna7持久化、I/Q全部边界及TK8710物理效果。 |

## 六、最终板卡状态

- 本轮较早基线已执行生产combined的Entire擦除、编程和UniFlash verify；专项测试后通过正常OTA恢复最终确认AppA。
- AppA metadata：size=`0x0003C708`、entry=`0x00057D34`、version=`0x00000500`、CRC=`0x4890F212`；AppB CRC=`0x61DC7E0B`且保持有效。
- JTAG回读：`APPA_CRC_CALCULATED=0x4890F212`、`APPA_CRC_MATCH=YES`、`BOOT_PC_IN_APPA=YES`；FL-16部分上注后再次回读AppB，期望/计算CRC均为`0x61DC7E0B`。
- CAN：恢复`slotConfig=1`后，144字节遥测、checksum和`ver=1.0.1`通过。
- AT：`CONTROL_READY/MODE=255`，默认`rate=6/freqHz=506500000/txGain=46/antMask=255/rfMask=255`，`faults=0`，`sdram=1`。
- 正常AppB到AppA升级确认后，AppA为确认运行槽，AppB有效镜像仍保留；最终验收读取`pending=0`、`dtActive=0`，CAN、AT及数传接口可继续响应；antenna0 TX DC参数记录已恢复为`I=0/Q=0`。

## 七、复测准入条件

1. 修复RF索引2的供电、连接、片选/地址映射或初始化写入后，重跑两轮8路寄存器矩阵。
2. 接入有效射频信号和测量仪器，要求ACM产生有效因子、模式0取得有效扫频点并可分页读取。
3. 在受控射频平台补测单tone、频点/功率、灵敏度、8路物理输出和空口业务。
4. 接入CAN2、有效片外SPI Flash及受控故障夹具后，关闭双CAN、容量、竞争和复位注入SKIP项。

## 八、2026-10-13 第3.9节专项复测记录

### 8.1 环境与测试身份

- 用户确认空口连接：载荷 **504.308 MHz**，地面站和终端主次信道 **8,7**，终端回读 **504.300 MHz**。
- 指定网关 `1199999999999999`；终端 DevEUI `0000000000000002`；NS MQTT `47.92.195.235:41883`，沿用原上下行topic。密码未写入报告。
- COM22/921600为570控制台，COM24/115200为终端，COM79/921600为896字节RS422数传；JTool USB-CAN用于11位标准帧及19帧遥测重组。
- 现场App A真实头部来自JTAG备份：版本 `0x00000500`（0.5.0），CRC32 `4890F212`，运行时AT/协议版本1.0.1。不能用协议版本推断镜像元数据版本。
- 生产固件实测使用现场镜像；回环使用本轮TI CGT 20.2.7重新编译的独立诊断镜像，结束后恢复原生产Flash。
- v0.7方案的32用户要求保留；按用户明确选择，RF-10～13本轮仅执行16用户板内回环与约10分钟稳定性。射频频点/功率数值和定量灵敏度未由本次证明。

### 8.2 自动化与判据修正

工具入口为 `tools/payload_y_rf_test/`，操作说明见 [README](../tools/payload_y_rf_test/README.md)。CAN桥接复用GUI的厂商API和编码；原SPI测试脚本不能直接用于Y。

首轮脚本适配问题保留在原始记录：`OK result=0`响应曾被旧解析误判超时；ACM必须在STOP清空快照前取证；普通业务的MAC SrcADDR与JOIN的DevEUI不是同一字段；非法时隙必须用手工原始CAN绕过GUI校验。这些脚本原因不计为载荷故障。修正后定向复测见run3，最终判定见 `final_assessment.json`。

三档业务每档3个唯一payload，全部终端TXSTATUS7且收到指定网关/DevEUI/端口/payload匹配的MQTT上行。下行为协议ACK，不是任意应用下行验收。入网记录userId=2，普通记录中观察到MAC用户ID 0x0300；记录同时包含地面站用户，不能将所有记录数等同于终端业务包数。

| 协议速率 / Driver / NS | 应用测试包成功 | 570 RX增量 | 接收IRQ增量 | 570 TX增量 | 本轮匹配首用户记录 |
| --- | --- | --- | --- | --- | --- |
| 0 / 6 / 1 | 3/3 | 40 | 40 | 7 | 17 |
| 1 / 7 / 2 | 3/3 | 33 | 33 | 6 | 13 |
| 2 / 8 / 3 | 3/3 | 39 | 39 | 6 | 12 |

RX统计在TRM接收IRQ入口递增，包含控制/接收事件；TX包含被转发的用户和控制业务。以上是按字段定义核对，不是将40/33/39当成应用收到的包数，也不据9个样本宣称长期误包率达标。

### 8.3 本轮问题与覆盖缺口

| 项目 | 本轮实测/审查结论 |
| --- | --- |
| RF索引2异常 | 两次参数矩阵中，0x01～0x06、0x0C、0x10均为0xFF，其他七路正常；同时出现ANoise stuck后屏蔽mask=0x04的日志。不能只凭CAN mask回读判定射频已正确使能。 |
| ACM有效性 | UART/CAN因子一致，但第三路I/Q为0，valid mask仍为0xFF；控制流完成不等于八路校准有效。 |
| 扫频完整性 | 8路噪底早期更新，但450秒内停留31/33点，无完整0x04扫频记录；保留原始CAN、UART及数传。 |
| 通道切换/重入 | 11种mask切换后，矩阵仅索引6仍正常；两轮模式组合后的重新入网超时。需分别排查RF硬件响应与配置/恢复上下文，尚未锁定单一根因。 |
| 初始化重试 | Host在应用/Driver调用边界证明失败返回且不启动、显式重试可恢复；Driver内部另有局部重复配置，本轮注入绕过了这些步骤。未完成自动重试成功/耗尽的完整分支验证，不断言整个驱动无重试。 |
| RF-18 | 周期上限/恢复条件在方案Q-07仍待冻结；未自行发明超时门限。 |
| RF-19 | 实际应用回调/采数存储的部分Host失败与恢复分支通过；状态输出、完整监测守护和物理故障注入未覆盖。 |
| RF-20 | 已知业务样本和部分统计可追溯；完整UTC/平均链路质量/最大平均并发及MAC3.1接口契约未验收。 |

### 8.4 回环、备份及恢复

三档短测各16用户×10帧，接收有效用户、发送提交与完成各160；长测速率2、16用户×3350帧，各计数53600。两组汇总均PASS，CRC、缺失、重复、越界、payload、TX失败、Driver、超时及SPI错误均为0。长测UART用例窗口 **602.848秒**（START至SUMMARY，包含用例配置阶段），仅覆盖诊断回环范围。

回环使用Driver私有RX注入、真实TK8710 SPI/IRQ/Buffer/回调；不使用真实16终端、NS并发或完整生产App业务调度。诊断镜像从JTAG直接进入App向量，不作为正常Boot验收。

写入测试镜像前完整备份程序Flash3145728字节和Bank7 65536字节，独立核验App A CRC。初次CCS大块备份触及映射边界而失败，未写测试镜像；分块读取复试成功后才执行回环。结束后恢复现场程序，并验证 **3 MiB程序逐字节一致、正常Boot启动前64 KiB Bank7逐字节一致**。后续正常Boot会更新其启动记录，不将其误认为测试改写参数。全片恢复超过初版编排6分钟等待，确认CCS子进程仍工作后接续观察，其编程校验和逐字节读回最终通过，未重复启动烧录；后续脚本已延长该阶段等待。

生产Flash SHA-256：`3e3846adb19339b3b3c1aafe843cc77bece70afe752fd2078f0facd03f7dc628`。恢复后AT版本和状态证据见 `restore_verification.json`，最终接口复核见 `final_preflight/`。

### 8.5 证据位置与执行命令

证据根目录：[reports/rf39_20261013](../reports/rf39_20261013/)。

- `run2/`：完整生产用例批次，含采数、扫频、通道组合、模式7等原始证据；保留脚本初判。
- `run3/`：修正判据后的RF-01、04、06～09、16、17、20定向复测。
- 每轮的 `events.jsonl`、`rs422_raw.bin`、`RF-xx.json`、`COM22_transcript.log`、`COM24_transcript.log`：原始报文、串口和用例数据。
- `business_counter_check.json`：业务包匹配与IRQ/统计口径检查。
- `rf17_host_fault.log`、`rf19_host_fault.log`：Host注入证据；不等同于板级故障注入。
- `board_loopback_retry/`：现场备份、镜像CRC、回环UART/计数、恢复镜像及逐字节比对。
- `final_assessment.json`：按v0.7完整判据及用户明确限定范围整理的正式20项结论。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/payload_y_rf_test/build.ps1
python -m unittest discover -s tools/payload_y_rf_test -p test_protocol.py -v
python -u tools/payload_y_rf_test/run.py --cases 1,4,5,7,8,9,2,3,6,10,11,12,13,14,15,16,17,18,19,20 --output reports/rf39_20261013/run2
python -u tools/payload_y_rf_test/run.py --cases 1,7,8,9,6,16,17,20,4 --output reports/rf39_20261013/run3
python -u tools/payload_y_rf_test/loopback.py --output reports/rf39_20261013/board_loopback_retry
```

上面保留本轮使用的目录名，复跑时应换新输出目录，避免覆盖已有证据。生产测试结束关闭数传并停止载荷；网关恢复原主次信道8,7/NS速率3配置，终端恢复原频率504300000和速率8。扫频范围扩展设置仍为504～508 MHz，原值无完整查询证据，未声称恢复。
