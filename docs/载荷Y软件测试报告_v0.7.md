# 载荷Y软件测试报告（第一阶段）

## 一、测试结论

依据《载荷Y软件测试方案 V0.7》的第一阶段编号和《TurMass卫星搭载窄带通信载荷遥控遥测接口协议_草案 V0.4》的接口判据，共评价 **143 项：通过 122 项、部分覆盖 6 项、失败 7 项、未测 4 项、跳过 4 项**。RF-10～RF-13 的通过结论限定为16用户板内回环和约10分钟稳定性。由于存在明确失败项及未覆盖项，第一阶段结论为 **不通过**。第二阶段因无整机未执行。

本报告记录的测试日期为2026-10-13及2026-10-21至2026-10-27。各项目的测试条件及限定范围写在逐项依据中。

| 类别 | 通过 | 部分 | 失败 | 未测 | 跳过 | 合计 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 第一阶段 | 122 | 6 | 7 | 4 | 4 | 143 |

## 二、依据与环境

| 项目 | 内容 |
| --- | --- |
| 测试编号 | `docs/载荷Y软件测试方案_v0.7.md` 第一阶段 |
| 接口判据 | `docs/TurMass卫星搭载窄带通信载荷遥控遥测接口协议_草案_v0.4.md`；与测试方案不一致时按接口协议执行 |
| 目标板 | TMS570LS3137；最终应用为 AppB 1.0.20 |
| 测试镜像 | AppA/AppB/Default 1.0.20 Release完成构建和烧录校验；参数、容量、故障位及RF写读专项包含1.0.14～1.0.19记录，逐项版本以日志为准 |
| 3.9测试镜像 | 现场 AppA 0.5.0 及独立诊断镜像；专项结论按该测试条件接收 |
| 已连接接口 | CAN A：JTool 206B358B3543；CAN B：2075357E3543，均500 kbps。AT COM47/921600，RS422 COM43/921600；TK8710及片外64 MiB Flash（JEDEC 010220）已连接 |
| 未连接设备 | 外部看门狗未接；无可电脑控制的电源、无匹配空口终端及受控RF量测装置 |
| 时间输入 | UTC 由 CAN 星上时间广播输入；不要求 PPS 输入 |
| 主要帧判据 | 遥控 `0x0F` 收到确认帧、`0x10` 退出上注；遥测 200 字节/26 帧；RS422 帧头 `1A CF FC 1D` |
| 镜像验证 | AppA/AppB 1.0.18分别完成RS422上注、试运行、确认和复位，原始启动报告及请求记录经独立CRC校验；三个1.0.20应用完成烧录校验；AppB 1.0.18执行模式0～7及100轮闭环，1.0.20另执行本次交付回归。镜像长度、CRC及文件SHA-256分别见firmware_manifest_118.json、firmware_manifest_120.json |

## 三、主要问题与限制

| 编号 | 结论 | 影响 |
| --- | --- | --- |
| ER-10 | 失败 | 缺少模块心跳监督、故障分级决策及运行故障记录/恢复链，需补齐设计与实现。 |
| AT-50 | 失败 | RF接收增益写0x7E后读回0x3F/0xFF，实际写读校验不通过。 |
| RF-01、RF-14 | 失败 | RF索引2配置寄存器及通道组合后的寄存器状态异常，不能仅凭CAN配置回读认定8路物理使能正确。 |
| RF-02 | 失败 | 扫频在规定观察窗口未完成，第三路噪底不能认定为有效RF测量值。 |
| RF-04 | 失败 | 第三路ACM I/Q为0，而有效掩码报告该路有效。 |
| RF-16 | 失败 | 模式组合后重新配置速率2，两轮均未在观察窗口完成重新入网。 |
| 数传RAM尾部 | 保持限制 | 332800字节样本的5120字节RAM尾部复位丢失；满容量样本的65336字节RAM尾部同样丢失。已落Flash的数据保持，最后一条跨块记录可能不完整，不能保证全部待发记录掉电保持。 |
| 射频量测 | 部分覆盖 | RF专项试验中的功率、频点和逐路RF输出缺少独立仪器核对。 |
| ACM、扫频与空口 | 部分覆盖 | 有效校准因子、完整扫频点及方案要求的全部空口业务和长期稳定性未关闭。 |
| UP-04、UP-07 | 限定范围通过 | 坏 CRC 镜像、接收中断、超时重试与启动记录回退已测试；MIC 规则未定义，记录写入瞬间的物理掉电未注入。 |
| 物理故障注入 | 未测 | 写参数时真实断电、硬件ECC不可纠正注错、外部看门狗复位未执行；主机切点和软件复位不能代替。 |
| 软件保护边界 | 限定范围 | owner白名单、默认关闭扇区写使能及失败返回已验证；未配置MPU特权隔离，不能保证任意特权代码无法重新开启写使能。 |
| Flash写入期间CAN响应 | 功能通过、严格时序待测 | AppB 1.0.18在片外Flash连续填充时完成CAN B的100轮200字节遥测，PC整帧接收最长454 ms；CAN A的20次变更均恰好确认和执行一次，PC确认延迟15～16 ms。传输间隙已服务CAN并延后执行遥控；PC软件计时不能作为20 us～2 ms首应答时限的验收证据。 |

## 四、证据索引

2026-10-21的原始命令、时间、退出码与响应保存在 `docs/evidence/phase1_v04_20261021/`。以下简称供逐项结果引用。

| 简称 | 证据范围 |
| --- | --- |
| C | `can_a_v04.log`、`can_bad_*.log`、`host_can_v04_run.log`、`host_can_hal_run.log`：CAN A确认帧、200字节遥测、错误帧和CAN B主机路径。 |
| T | `tm_stability_retest.log`、`tm_interleave.log`：连续轮询和遥测帧间插入遥控。 |
| D | `dt_*.log`：RS422格式、边界、停止/重启、复位恢复及并行。 |
| U | `utc_broadcast_send.log`、`utc_broadcast_record.log`：CAN时间广播与记录时间戳。 |
| O | `ota_*.log`、`board_backup_verify.log`、`host_upgrade_run.log`：上注、试运行、确认、超时重试和回滚。 |
| A | `at_*.log`：AT查询、解析、边界、缓存和复位。 |
| R | `rc_config.log`、`rc_config_retest.log`、`recovery_stop_mode_fixed.log`：模式0配置和退出状态。 |
| X | `fix_rc_config_ack_106.log`、`fix_at_setparam_106.log`、`fix_can_at_config_regression.log`、`fix_slotconfig_preserve.log`、`fix_adp_params_host.log`：配置、参数校验、交叉接口及保存回归。 |
| N | `tc33_mode_0_7_107.log`、`tc33_rc_config_107.log`、`tc33_negative_107.log`、`tc33_register_direct_*.log`、`tc33_cc07_burst_appa_107.log`、`tc33_tm_interleave_*.log`：模式、配置、负向参数、读寄存器、连续遥控和复帧插入。 |
| Z | `tc33_appa_107_confirmed_boot_state.bin`、`tc33_appa_107_final_can.log`、`tc33_appa_107_final_rs422.log`、`tc33_final_board_state.log`：镜像状态、CAN A和RS422回归。 |
| F | `followup_tm04.log`、`followup_tm06.log`、`followup_utc_100.log`、`followup_utc_edges_v3.log`、`followup_dt05_wrap.log`、`followup_dt08_pause.log`：遥测、UTC、帧号回绕及接收暂停补测。 |
| G | `followup_up_prepare_timeout_board_109_fixed.log`、`followup_up02_bad_meta_fixed.log`、`followup_up02_bad_data_fixed.log`、`followup_up03_duplicate.log`、`followup_up03_gap_retry.log`、`followup_up04_bad_crc_109.log`、`followup_after_bad_crc_records.log`、`followup_up07_write_interrupt.log`、`followup_up07_recovery_appa_109.log`：升级异常、CRC 和接收中断恢复；其他探索日志也保留。 |
| H | `followup_at_registers_110.log`、`followup_at_register_negative_110.log`、`followup_reserved_can_final_110.log`、`followup_final_can_110.log`、`followup_final_rs422_110.log`、`followup_final_at_110.log`、`followup_appb_110_confirmed_state.bin`：最终寄存器、保留命令与接口回归。 |
| J | `followup_tc13_reserved_utc_111_v2.log`、`followup_at_modes_111_v2.log`、`followup_at_sweep_bounds_111.log`、`followup_at40_matrix_111.log`、`followup_at_sweepresult_111.log`、`followup_at_dtwrite_boundaries_111.log`、`followup_at45_clear_active_111.log`、`followup_at50_read_matrix_111.log`、`followup_at51_acm_running_111.log`、`followup_stability_100_v2.log`、`followup_boot_faults.log`：保留 UTC、AT 模式/边界/诊断、100 轮闭环和状态记录补测。 |
| K | `followup_upload_appa_111_retry.log`、`followup_appa_111_confirm.log`、`followup_upload_appb_111_com41.log`、`followup_appb_111_trial_state.log`、`followup_appb_111_confirmed_state.log`、`followup_final_can_111.log`、`followup_final_rs422_111.log`、`followup_final_clear_111.log`：1.0.11 上注确认和最终接口状态。 |
| L | `followup_at52_txdc_111.log`、`followup_post_txdc_can_111.log`、`followup_post_txdc_rs422_111.log`、`followup_post_txdc_clear_111.log`、`followup_post_txdc_boot_111.log`：AT 直流参数边界、运行态寄存器即时读回、复位保持、原值恢复及最终接口/启动状态回归。 |
| RF | 3.9专项逐项记录：`run2/`、`run3/`、`board_loopback_retry/`、`final_assessment.json`；原始目录当前不在工作区。 |
| P | `docs/evidence/parameter_v4_20261026/`，包含2026-10-26～27参数专项及接口补测；文件索引见下表。 |
| Q | `docs/evidence/parameter_v4_20261026/`：`at_matrix_reproduce_118.log`、`at_parser_119_final.log`、`at_states_119.log`、`at_transfer_busy_119_final.log`、`at_acm_busy_119.log`、`at_rf_119.log`、`rf_read_timing_119.log`、`fault_bitmap_board_119.log`、`payload_reproduce_119.log`、`host_phase1_120.log`、`contracts_119.log`、`monitor_contracts_119.log`，以及下述1.0.20交付回归记录。 |
| Q交付回归 | `at_parser_120.log`、`at_states_120.log`、`at_transfer_busy_120.log`、`at_acm_120.log`、`config_concurrency_120.log`、`followup_120.log`、`final_can_a_120.log`、`final_can_b_120.log`、`final_rs422_120.log`、`final_baseline_120.log`、`confirmed_baseline_120.log`、`check_final_baseline_120.log`、`ota_appa_120.log`、`ota_appb_120.log`、`check_trial_appa_120.log`、`check_trial_appb_120.log`、`check_confirmed_appb_120.log`、`confirmed_appb_120/`、`firmware_manifest_120.json`；三个应用的构建/烧录日志为`build_appa_120.log`、`build_appb_120.log`、`build_default_120.log`、`flash_appa_120.log`、`flash_appb_120.log`、`flash_default_120.log`。 |

| P证据类别 | 文件 |
| --- | --- |
| 参数、保护及接口主机测试 | `host_params_118.log`、`host_phase1_118.log`、`contracts_118.log`、`boot_boundaries_117.log`、`protection_board.log`、`migration_board_1_0_14.log`、`repair_board.log` |
| 参数及配置板测 | `board_regression_118.log`、`config_concurrency_118.log`、`followup_baseline_fixed_118.log`、`registers_118.log`、`reserved_registers_118.log` |
| 模式与稳定性 | `modes_118.log`、`stability_118.log` |
| CAN A/B与广播 | `can_a.log`、`can_b.log`、`can_silence.log`、`can_broadcast.log`、`snapshot.log`、`final_can_a_118.log`、`final_can_b_118.log` |
| 片外Flash及并发 | `external_flash_118.log`、`cache_board_118.log`、`capacity_117.log`、`external_service_118.log`、`can_b_during_flash_118.log`；全容量测试应用为1.0.17，其他上述测试为1.0.18 |
| 上注及启动 | `ota_appa_118.log`、`ota_appb_118.log`、`trial_appa_118/`、`trial_appb_118/`、`confirmed_appa_118/`、`final_appb_118/`、`check_confirmed_appa_118.log`、`check_trial_appb_118.log`、`check_final_appb_118.log` |
| 交付状态及镜像 | `final_baseline_118.log`、`final_rs422_118.log`、`check_final_baseline_118.log`、`firmware_manifest_118.json`、`flash_MiaoyueAppA_118.log`、`flash_MiaoyueAppB_118.log`、`flash_MiaoyueDefault_118.log`；`before/`为部署前原始备份 |

## 五、第一阶段逐项结果

`通过`按逐项列明的限定范围计数；`部分`不计入通过，`跳过`按逐项理由单独计数。

### 3.3 遥控指令与组合

| 编号 | 结论 | 判定依据与限定范围 |
| --- | --- | --- |
| TC-01 | 通过 | P 在AppB 1.0.18逐项执行模式0～7，CAN确认、200字节遥测和AT状态对应，逐项STOP成功，8项失败数为0。 |
| TC-02 | 通过 | N 验证速率 0/1/2 的执行响应与 `DATA21` 回读，非法 3 被拒且值保持。 |
| TC-03 | 通过 | N 验证时隙 1/128/255 的执行响应与 `DATA22` 回读，非法 0 被拒且值保持。 |
| TC-04 | 通过 | N 验证功率参数 0/4 的执行响应与 `DATA23` 回读。 |
| TC-05 | 通过 | N 验证 473200000/492800000 Hz 的执行响应与 `DATA24~27` 回读。 |
| TC-06 | 通过 | N 验证 0、8个单路 bit、0x55/0xAA/0xFF 的执行响应与 `DATA28` 回读。 |
| TC-07 | 通过 | N 的合法 `0x07` 使已确认镜像重启并保持启动槽；DLC=7 的非法复位帧未执行，版本与状态保持。 |
| TC-08 | 通过 | O/N 完成升级准备、RS422上注、试运行与确认；操作值 3 返回 `RC ERR reason=range`，控制状态保持。 |
| TC-09 | 通过 | D 完成数传启动、停止和重启；N 的参数 2 返回 `RC ERR reason=range`，`pending=0 dtActive=0` 保持。 |
| TC-10 | 通过 | H 对 `0xC020`、`0xC024` 下发保留 `0x0A`，均返回 `unsupported`；AT 读数和后续 `0x0B` 遥测均保持原值。仅判定保留命令不会误写。 |
| TC-11 | 通过 | N 用 `0x0B` 读取 `0xC020`，CAN遥测 `DATA63~70` 给出设备0、地址 `0xC020`、值 `0xF6097E0F`，与 AT+RREG 一致。 |
| TC-12 | 通过 | O 验证未确认试运行复位回滚；N 的预留 `0x0C` 返回 `RC ERR reason=unsupported`，版本及控制状态保持。 |
| TC-13 | 通过 | J 在 AppA 1.0.11 上下发保留 `0x0D`，收到 `unsupported`；随后数传记录时间戳仍跟随 CAN 广播 UTC，未被遥控参数改写。 |
| TC-14 | 通过 | P 以CAN 0x0E分别修改8路直流I值，全部收到RC OK CMD_0E；软件复位后8路寄存器值逐项匹配，随后恢复全部基线值。 |
| CC-01 | 通过 | N 连续设置模式、速率、时隙、功率、频率及8路通道掩码，逐项执行响应与最终200字节遥测一致。 |
| CC-02 | 通过 | X 的 CAN 配置逐次覆盖后以 200 字节遥测核对最终 active 值，并验证 AT 修改其他参数不清掉时隙。 |
| CC-03 | 通过 | N 穿插错 ID、DLC、标识和非法参数帧，遥测速率保持1；随后合法遥控执行确认，速率回读变为2。 |
| CC-04 | 通过 | D 完成 RAM 缓存记录、启动、停止、重启、RS422发送边界和帧序。 |
| CC-05 | 通过 | O 完成升级准备、上注、待升级区试运行、确认。 |
| CC-06 | 通过 | O 完成未确认回滚及确认后复位保持；0x0C 预留路径另见 TC-12。 |
| CC-07 | 通过 | N 连续下发同一速率遥控100次，收到100条执行确认、错误0；每10次轮询一次，10轮均重组200字节且字段稳定。 |
| CC-08 | 通过 | P 按JTool序列号分别打开物理CAN A/B，两路遥控确认、26帧200字节遥测及0x55→0x66恢复应答通过。 |

### 3.4 遥测

| 编号 | 结论 | 判定依据与限定范围 |
| --- | --- | --- |
| TM-01 | 通过 | P 验证CAN A/B轮询响应；CAN B连续65秒未轮询时无主动输出，之后双路通信恢复正常。 |
| TM-02 | 通过 | C/T 实板重组 200 字节、26 帧，长度 `C8 00`。 |
| TM-03 | 通过 | C/T 验证 `90 EB`、DATA199 与复帧 SUM 校验。 |
| TM-04 | 通过 | F 连续10轮核对可判定的固定字段、版本、运行时间和 ADC 等数据，复帧校验正确、运行时间递增；TBD 编码及无法独立量测的 RF 物理量不作数值判定。 |
| TM-05 | 通过 | T 连续 10 轮均完整，uptime 递增；不外推为长期稳定性。 |
| TM-06 | 通过 | F 在首帧后插入 `0x0B`，收到命令确认；插入前后均完整重组26帧，校验及 `0xC020` 寄存器字段正确，未拼接新旧快照。 |
| TM-07 | 通过 | F 连续发送100次 CAN UTC 广播，每10次交错轮询一次，共10轮200字节遥测完整；导出记录时间戳落在末次广播后的预期窗口。 |
| TM-08 | 未测 | 无持续空口数据源；D 中 CAN/RS422 并行另见 FL-05。 |
| TM-09 | 通过 | P 从CAN B发送34字节轨道、38字节姿态复帧及各一帧坏校验广播；JTAG回读缓存与合法载荷逐字节相同，有效标志均为1，错误计数2，坏广播未覆盖有效数据。 |

### 3.5 数传

| 编号 | 结论 | 判定依据与限定范围 |
| --- | --- | --- |
| DT-01 | 通过 | P 连续写入332800字节，其中327680字节写入片外Flash；复位后这部分经RS422导出372帧，帧序、校验及数据逐字节一致。5120字节RAM尾部未持久化，完整待发缓存的掉电保证不在此结论内。 |
| DT-02 | 通过 | D 验证 896 字节、`1A CF FC 1D`、地址/类型/计数/长度/填充/Sum8。 |
| DT-03 | 通过 | D 实测 0/882/883/884 字节边界，884 分为 883+1。 |
| DT-04 | 通过 | D 短帧和末包 `0xAA` 填充逐字节检查。 |
| DT-05 | 通过 | D 验证板上连续帧号；F 对生产组帧逻辑验证 `FFFFFE→FFFFFF→000000` 的24 bit边界。未在板上连续发送 `2^24` 帧。 |
| DT-06 | 通过 | D 发送完成后 `pending=0`、`dtActive=1`，1500 ms 无新 RS422 输出。 |
| DT-07 | 通过 | D 停止后静默、重启序号和待发数据闭环。 |
| DT-08 | 通过 | D 验证软件复位后恢复；F 在 COM38 接收端关闭期间发送数据，重开后取得896字节完整新帧，帧序及内容正确。协议不保证暂停期间数据重传。 |
| DT-09 | 通过 | P验证64KB逻辑块、256KB物理擦除块、跨16MiB寻址及64 MiB容量边界。第1005次填充触发容量拒写，重复写不覆盖；0/16/32/48MiB及尾部抽样匹配，清空后可重用。按容量、拒写保护和释放重用验收，供电掉电不纳入本项。 |

### 3.6 OTA升级

| 编号 | 结论 | 判定依据与限定范围 |
| --- | --- | --- |
| UP-01 | 通过 | O/G 验证 CAN 升级准备、接收状态、待升级槽写入及原已确认镜像可启动；本次未覆盖全部无效参数组合。 |
| UP-02 | 通过 | O/G 完成 896 字节帧上注；主机核对帧字段，板上验证坏元数据和坏数据帧校验和被拒且可重新准备。 |
| UP-03 | 通过 | G 验证顺序接收写入、接收前/元数据后超时立即重试、重复包、序号跳变和完整重试；未对整个待升级区逐字节比对。 |
| UP-04 | 通过 | O/G 验证正确镜像 CRC 后试运行、坏 CRC 镜像不进入 `READY` 且原镜像仍可启动。V0.4 未规定 MIC 算法，本次仅按现有 CRC 校验判定。 |
| UP-05 | 通过 | O 的 JTAG 正确快照证实 AppB TRIAL、槽 2/动作 2/CRC 有效。 |
| UP-06 | 通过 | O 证实未确认复位回滚 AppA，确认 AppB 后复位保持，随后确认恢复 AppA。 |
| UP-07 | 通过 | O/G 覆盖接收超时、立即重试、TRIAL 未确认回滚及接收两个数据帧后 JTAG 复位；原确认镜像可启动并可完整重试。J 模拟损坏及半写状态记录回退；物理掉电未注入。 |

### 3.7 UTC、寄存器与存储

| 编号 | 结论 | 判定依据与限定范围 |
| --- | --- | --- |
| UT-01 | 通过 | U 广播 `AA 11 78 56 34 12 00 00`，导出时间戳 `0x12345684` 落入预期窗口。 |
| UT-02 | 通过 | F 连续广播 UTC 100次并交错轮询10次，记录时间戳落在末次广播后的预期窗口；仅按 CAN 广播更新时间，不作外部绝对时钟精度验收。 |
| UT-04 | 部分 | U/P 验证CAN UTC进入RAM记录并导出，P验证片外缓存的记录头及载荷经复位后导出；没有匹配空口终端，UTC与真实RSSI/SNR逐包关联未测。 |
| UT-05 | 通过 | F 验证错误长度/类型不更新时基、零秒、FFFFFFFF回绕、重复和迟到广播；按已定义的解析及边界判据通过。实现接收迟到广播并更新时基，协议未定义额外跳时拒绝策略。 |
| RG-01 | 通过 | H 验证保留 `0x0A` 对 `0xC020`、`0xC024` 均返回 `unsupported`，寄存器前后值不变；V0.4 不要求其写入功能。 |
| RG-02 | 通过 | H 对 `0xC020`、`0xC024` 分别以 CAN `0x0B` 读取，`DATA63~70` 的设备、地址、值与 AT 读数一致；仅验收本次指定地址。 |
| ME-01 | 通过 | O 的板上快照验证启动槽、TRIAL/CONFIRMED/回滚记录；J 的原记录编解码和模拟 Flash 接口验证序号、CRC、损坏及半写记录不被采信。物理写入瞬间掉电未注入。 |
| ME-02 | 通过 | P 片外Flash JEDEC=010220，单块及0x00040000/0x01040000两地址擦写读回一致；跨64KB/256KB缓存和复位后327680字节导出匹配。 |
| ME-03 | 通过 | P 主机用生产记录解码及启动决策验证空片、全无效、magic/版本/长度异常、最新CRC错误及提交撕裂；有效旧记录被保留，无有效请求时按可启动AppA→AppB→Default→恢复等待选择。按模块注入范围判定，未在板上破坏启动记录。 |
| ME-04 | 通过 | P 审查并测试：Bank7 Sector0报告、Sector1请求、Sector2/3参数，由owner白名单限制；镜像写入口不能写参数区，片外缓存使用独立SPI驱动及地址边界。板上关闭扇区使能后写/擦被阻止，A与Sector0/1未改变。权限隔离范围见第八节。 |

### 3.8 复位、异常与稳定性

| 编号 | 结论 | 判定依据与限定范围 |
| --- | --- | --- |
| ER-01 | 通过 | P 在AppB 1.0.18验证AT/CAN软件复位、14字段及8路DC恢复，模式0～7、CAN及RS422闭环通过。 |
| ER-02 | 未测 | 无受控看门狗故障注入。 |
| ER-04 | 通过 | P 物理CAN A/B分别验证恢复应答；连续65秒静默后两路再次均可完整遥测。未人为注入电气bus-off；自动恢复计数未作精确前后差值判定。 |
| ER-05 | 通过 | O/G 验证上注超时后即时重试、坏校验和及序号跳变不启动损坏镜像；物理链路拔插未注入。 |
| ER-06 | 通过 | N 连续100次发送同一速率遥控，执行确认100、错误0，10轮遥测正常；判定范围为重复命令压力。 |
| ER-07 | 通过 | P 在AppB 1.0.18连续100轮CAN遥控/200字节遥测、UTC、RAM记录和RS422导出，失败0；结论限定为此台架闭环。 |
| ER-08 | 通过 | O 验证未确认 AppB 回滚至 AppA；J 在启动决策桩中验证确认槽损坏选有效 Default、全部镜像无效进入恢复等待，未破坏板上镜像。 |
| ER-09 | 部分 | A/O 多次软件复位有记录；未按方案建议完成 3 次冷启动接管矩阵。 |
| ER-10 | 失败 | Q完成源码审查及故障位、喂狗、APP_TO_BOOT故障字段的主机注入。当前仅有故障位锁存和无条件喂狗，未实现模块心跳监督、故障分级决策以及运行故障写入APP_TO_BOOT并请求恢复的完整链路；现有基础接口测试不能替代这些功能。外部看门狗物理复位未测。 |
| ER-11 | 通过 | P 代码审查确认：AT ISR仅收字节入环，TK8710 GIO ISR仅计数/置标志，CAN通知仅接收入队；解析和业务在主循环执行，App经记录与复位交接Boot，未直接调用Bootloader运行函数。Flash等待与中断边界见第八节。 |
| ER-12 | 部分 | P 主机验证CAN队列8帧满后第9帧拒绝、缓冲复制及恢复。AppB 1.0.18连续20次片外Flash填充期间，CAN A变更均确认/执行各一次，缓存长度及参数双副本正常；并发CAN B的100轮200字节遥测完整，PC整帧接收最长454 ms。硬件首应答时限、完整DMA争用及物理看门狗间隔未验收。 |
| ER-13 | 通过 | Q按第八节实际接口映射完成R/U核查：TTS四入口、ADP全部16类动作/256命令码、Runtime四入口、PayloadOps九入口、故障/喂狗及启动记录接口。验证空指针、长度、枚举、缺失回调、下层失败、失败不发布配置、缓冲复制和队列生命周期；AT输入与忙态在板上补测。读取当前配置失败仍继续写入的问题已修复，主机回归通过。 |

### 3.9 基带与射频软件功能

| 编号 | 结论 | 判定依据与限定范围 |
| --- | --- | --- |
| RF-01 | 失败 | 参数配置：CAN三档速率/频点/功率/mask回读正确；复位后复测，RF索引2的8个配置寄存器仍全部为0xFF，其余7路正常。证据：run3/RF-01.json。 |
| RF-02 | 失败 | 底噪检测：模式0早期8路噪底字段刷新、CAN校验正常；扩展扫频504～508 MHz/125 kHz在450秒内仅推进31/33点，未收到0x04完整扫频记录，未完成两轮。第三路噪底固定-140 dBm/Hz，不认定为有效RF噪底。证据：run2/RF-02.json及原始CAN/UART。 |
| RF-03 | 通过 | 单tone模式：模式4启停及CAN模式回读通过，人工确认发送Tone模式工作正常；实际tone频点、受控输出和无误发射未作定量验收。证据：run2/RF-03.json。 |
| RF-04 | 失败 | ACM校准：模式5产生新ACM结果，运行态UART与CAN的8路I/Q逐项一致；索引2的I/Q均为0，而有效掩码报告0xFF，不能通过8路有效校准。证据：run3/RF-04.json。 |
| RF-05 | 通过 | 信号采集：mode6生成generation=1，8天线各32768字节，共262144字节；RS422重组256条0x03分块、偏移/长度完整，采集错误计数0。仅证明采集/缓存/数传通路，RF索引2的物理有效性仍受限。证据：run2/RF-05.json及rs422_raw.bin。 |
| RF-06 | 通过 | 模式A/B/C：模式A/B/C逐次切换，CAN模式/速率/频点/mask连续两帧确认；切换有TRM停止/初始化日志，模式C真实业务见RF-07～09。后续重新入网异常另列RF-16。证据：run3/RF-06.json。 |
| RF-07 | 通过 | 单用户/速率0双向收发：协议速率0/Driver6/NS1：3包唯一payload均TXSTATUS7且匹配指定网关MQTT上行；同轮17条首用户记录，RX增量40等于接收IRQ增量40，TX增量7。下行证据为ACK，非任意应用下行。证据：run3/RF-07.json、business_counter_check.json。 |
| RF-08 | 通过 | 单用户/速率1双向收发：协议速率1/Driver7/NS2：3/3包上行+ACK闭环；同轮13条首用户记录，RX增量33等于接收IRQ增量33，TX增量6。证据：run3/RF-08.json、business_counter_check.json。 |
| RF-09 | 通过 | 单用户/速率2双向收发：协议速率2/Driver8/NS3：3/3包上行+ACK闭环；同轮12条首用户记录，RX增量39等于接收IRQ增量39，TX增量6。样本规模不作为误包率门限验收。证据：run3/RF-09.json、business_counter_check.json。 |
| RF-10 | 通过 | 多用户/速率0双向收发（16用户回环）：按用户指定替代范围：速率0/Driver6、16用户×10帧；rx_valid=tx_submit=tx_complete=160，各错误计数0。非32用户真实空口。证据：board_loopback_retry/loopback_short_uart.log。 |
| RF-11 | 通过 | 多用户/速率1双向收发（16用户回环）：速率1/Driver7、16用户×10帧；rx_valid=tx_submit=tx_complete=160，各错误计数0。非32用户真实空口。证据：board_loopback_retry/loopback_short_uart.log。 |
| RF-12 | 通过 | 多用户/速率2双向收发（16用户回环）：速率2/Driver8、16用户×10帧；rx_valid=tx_submit=tx_complete=160，各错误计数0。非32用户真实空口。证据：board_loopback_retry/loopback_short_uart.log。 |
| RF-13 | 通过 | 多用户稳定性（约10分钟回环）：按用户指定时长：速率2、16用户、3350帧；UART用例START至SUMMARY窗口602.848秒，rx_valid=tx_submit=tx_complete=53600，各错误计数0。不是32用户空口或24小时试验。证据：board_loopback_retry/loopback_long_uart.log、results.json。 |
| RF-14 | 失败 | 8通道逐路/组合：8个单路mask及0x55/0xAA/0xFF共11组合的CAN回读可用；组合切换后的RF矩阵仅索引6保留正常值，其余为0xFF，不能通过实际通道使能/无交叉状态。未用仪器测逐路输出。证据：run2/RF-14.json。 |
| RF-15 | 通过 | 灵敏度测试模式：模式7进入、运行观测和退出已执行，人工确认该模式工作正常；匹配固定帧长的已知信号注入、结果闭环和定量灵敏度未验收。证据：run2/RF-15.json。 |
| RF-16 | 失败 | 空口状态迁移：空闲/运行转换可观测，但在模式A/B/C组合后重新配置速率2，终端70秒未重新达到NWKINFO:4，未完成停止/重入后的业务闭环；两轮均复现。证据：run2、run3/RF-16.json。 |
| RF-17 | 跳过 | 参数/TK8710初始化失败：板测原始CAN时隙0被拒绝，active配置不变；Host在应用调用边界注入TK8710Init失败，调用1次即返回ERR_DRIVER且未启动，显式再次调用可恢复。该注入绕过Driver内部配置步骤，不能据此断言整个驱动无重试；配置失败自动重试成功/耗尽的完整分支未验收。证据：run3/RF-17.json、rf17_host_fault.log。 |
| RF-18 | 跳过 | 周期超时：方案3.9/Q-07仍将周期上限及恢复条件列为待冻结；未定义可判定的周期超限注入规程，未以正常运行替代超时恢复测试。 |
| RF-19 | 跳过 | 收发和输出失败：主机注入覆盖TX失败后恢复、无可读RX时保持快照、首用户记录输出失败后恢复及采数输出失败后的有限重试；状态输出、完整统计/监测守护上报和物理故障未覆盖。证据：rf19_host_fault.log。 |
| RF-20 | 跳过 | 组解包与统计接口：已验证三档唯一业务payload、ACK/MQTT匹配、CAN RX计数与IRQ一致、RS422记录解包及RSSI/SNR字段；未覆盖任意下行业务、逐包UTC、平均链路质量/最大平均并发等完整adp接口契约，MAC3.1细则待配套协议。 |

### 3.10 完整流程与组合流程

| 编号 | 结论 | 判定依据与限定范围 |
| --- | --- | --- |
| FL-01 | 部分 | C/U/P已完成CAN配置、UTC、片外Flash缓存及RS422通路；缺少匹配空口终端，未完成真实空口业务的整链验证。 |
| FL-02 | 通过 | X 的配置覆盖、CMD01 应用和 200 字节遥测确认闭环通过。 |
| FL-03 | 通过 | N 穿插错 ID、DLC、标识和非法参数帧，状态保持；随后合法速率遥控收到确认并在遥测回读更新。 |
| FL-04 | 通过 | F 在26帧复帧发送期间插入 `0x0B`，命令收到确认；前后遥测均完整且寄存器字段正确，无复帧错序或状态残留。 |
| FL-05 | 通过 | D 的 RS422 数传期间 AT+VER、完整 CAN 遥测及匹配记录同时取得。 |
| FL-06 | 通过 | D 的数传停止/重启、静默和恢复发送完整。 |
| FL-07 | 通过 | U/J/P验证CAN UTC与RAM记录时间关联，并验证片外Flash缓存记录复位后RS422导出。按记录与数传通路判定，RAM尾部保持限制见第三节。 |
| FL-08 | 通过 | H 对 `0xC020`、`0xC024` 发 CAN `0x0B`，后续遥测 `DATA63~70` 与 AT 寄存器读数一致；限定为本次指定地址。 |
| FL-09 | 通过 | P 在AppB 1.0.18软件复位后工作参数与8路直流保持，CAN/AT/RS422回归正常。 |
| FL-10 | 未测 | 未受控注入看门狗。 |
| FL-11 | 通过 | N 连续下发100次速率遥控并每10次轮询一次，收到100次执行确认、错误0，10轮200字节遥测字段稳定。 |
| FL-12 | 通过 | P 连续100轮CAN遥控/遥测、UTC、RAM缓存和RS422匹配，失败0；片外缓存专项另由P的327680字节复位导出验证，未包含真实空口。 |
| FL-13 | 通过 | O 覆盖 READY、TRIAL、确认以及未确认复位回滚。 |
| FL-14 | 通过 | P 验证8种合法速率、14字段配置回读及跨复位保持；8路直流修改后复位寄存器一致，L另有运行态即时读回。按配置与回读判据验收，不作射频物理效果判定。 |
| FL-15 | 通过 | J 在 AppA 1.0.11 逐一验证 AT 模式 0～6 进入、STATE/TM 回读、STOP 后 `CONTROL_READY`，并再次进入模式 0。 |
| FL-16 | 通过 | P 实测上注准备后6类AT变更被拒、3类只读查询可用、CAN 0x10退出后控制恢复；O/G另覆盖超时重试，J覆盖活动数传清理。未注入写入瞬间物理掉电。 |

### 3.11 调试串口与AT命令

| 编号 | 结论 | 判定依据与限定范围 |
| --- | --- | --- |
| AT-01 | 通过 | A 验证 AT/HELP、CR/LF/CRLF、空行、连续行、分段输入和提示符；响应符合当前构建。 |
| AT-02 | 通过 | P 读取VER=1.0.18，与AppB构建、烧录校验及启动记录对应；AppA/AppB/Default三个槽位均部署1.0.18。 |
| AT-03 | 通过 | A 记录 `AT+RST` 应答、实际重启及接口恢复。 |
| AT-04 | 通过 | P 通过MIAOYUETM/MIAOYUE_SLOTS逐一回读SETPARAM的14字段，与设置值和复位后的值一致。 |
| AT-05 | 通过 | X非法输入拒绝且参数保持；P逐项验证rate=5/6/7/8/9/10/11/18，并修改全部14字段、回读及复位保持。按软件配置判据，不作RF物理量验收。 |
| AT-06 | 通过 | X验证AT/CAN参数隔离；P验证健康同值100次不新增记录、8路DC同值不增序号，主机注入保存失败和双区切点。单副本不同值被拒、同值修复已实板验证。 |
| AT-07 | 通过 | P 全部14个SETPARAM字段及8路直流逐项改值后，经真实软件复位和启动版本横幅确认再回读，值一致；最后恢复基线。 |
| AT-08 | 通过 | A 的每次异常输入后恢复基线，最终复位并逐字段检查。 |
| AT-09 | 通过 | J 逐项核对模式 0～6 的 STATE/MODE 与实际入口，STOP 后返回 `CONTROL_READY/MODE=255`；启动槽与升级回滚另由 O 的记录核对。 |
| AT-10 | 通过 | A/D/C/J 的 TM、CAN 200字节遥测、RS422帧与可观察状态相符；仅验收当前可观测字段，不把旧 SPI/FPGA 字段当作载荷Y链路证据。 |
| AT-11 | 未测 | 无空口数据与诊断计数对照。 |
| AT-12 | 通过 | D/J/P验证待发长度、分页查询、片外缓存327680字节复位保持及RS422导出、清空，查询不消费数据。RAM尾部未持久化单列于第三节。 |
| AT-13 | 通过 | U/J 核对 CAN UTC 广播与 RAM 记录导出时间戳，保留 `0x0D` 未改变时间基；现有 AT 无独立 UTC 查询字段。 |
| AT-14 | 通过 | Q在AppB 1.0.19通过调试器临时注入RAM故障位，覆盖0、bit0～13分别置位及0x3FFF组合；SELFTEST和CAN遥测位图16组均一致，结束恢复原值0。此项验证已锁存故障的报告链；SELFTEST不主动重新执行硬件自检。 |
| AT-15 | 通过 | J 验证 AT 模式 0～6 分别开始，并以 STATE/TM 核对 SWEEP、RUNNING、TONE、CALIBRATING、CAPTURING 的实际映射。 |
| AT-16 | 部分 | J 已观察各模式运行状态；扫频无已完成点、ACM仅取得部分有效因子，其余模式缺少完整结果数据，不能认定全部业务完成。 |
| AT-17 | 通过 | J 对 AT 模式 0～6 逐一 STOP，状态均回 `CONTROL_READY/MODE=255` 且可再次进入模式 0；HAL 停止调用由板上日志记录。 |
| AT-18 | 通过 | Q对当前无参命令验证多余参数拒绝，对带参入口补错误数量、非法字符、枚举及数值溢出；验证合法查询、基带写读、配置/直流同值、十进制/0x等价、CR/LF/CRLF、分段、退格、连续命令及后续恢复。PRINTMODE为保留未实现入口，格式错误和不支持均明确返回ERROR。各业务合法执行及边界另见AT-40～52和P板测。 |
| AT-19 | 通过 | Q在模式0～7验证SELFTEST/Flash只读查询可执行、两种Flash擦写诊断均拒绝；数传活动时两种诊断拒绝；空闲但pending非空时拒绝且原数据不变；空闲无数据时两种擦写诊断通过。ACM空闲/灵敏度态拒绝，模式1受理，pending时重复请求拒绝，STOP及复位后恢复；上注互斥见AT-20。 |
| AT-20 | 通过 | P 在上注准备状态验证SETPARAM、SETTXDC、WREG(C020)、SETMODE、DTCLEAR、RST均返回ERROR upgrade busy，VER/STATE/PARAMSTORE允许查询，CAN 0x10可退出；J验证数传活动时DTCLEAR清空。 |
| AT-21 | 通过 | P 连续20轮无等待提交AT完整参数与CAN频率遥控，交替主机提交顺序；两命令均执行成功，最终值符合完整命令的先后覆盖关系。每轮复位后14字段逐项匹配，两参数副本健康，全部基线恢复；X另验证顺序交叉配置、频率/功率隔离及时隙保留。 |
| AT-22 | 通过 | P 在AT串口输入未结束的C020写命令后，经CAN复位，再发送尾部字符；尾部被当作未知命令拒绝，C020保持原值。代码审查确认Bootloader无AT解释器，App初始化清接收环与硬件残留。 |
| AT-23 | 通过 | C/T/D/U/O/A/R/X/N/Z/F/G/H 原始命令、响应、时间与异常均保存。 |
| AT-24 | 通过 | P 在HELP输出期间发送20000字节长行，观察到command too long，后续VER正常；按超长输入拒绝与恢复判据通过，不宣称UART持续过载无丢字节。 |
| AT-25 | 通过 | P 已审查统一FlashTxn的owner、地址、对齐与长度检查；启动请求/报告、参数、镜像写入使用各自权限。无SaveBootFlag/SaveResetCount写入口。实板硬件禁写及主机越界拒绝通过；不宣称MPU可阻止任意特权野指针。 |
| AT-40 | 通过 | J 验证3参数、start非0、end倒置、mode超界、1024点可接收/1025点拒绝及mode 0～3受理，最后设置回504～508 MHz/mode 1；模式0实际使用固定扫频参数，结果完成情况由RF-02/AT-41单列。 |
| AT-41 | 部分 | J 验证count 1/8返回空页、0/9拒绝；当前扫频 `completed=0/33`，没有有效点可做分页值核对。 |
| AT-42 | 通过 | J 验证0～6进入/停止、再次启动模式0、重复启动与重复STOP均响应成功，非法8/255被拒且状态保持；模式保存跨复位另见AT-07。 |
| AT-43 | 通过 | D/A/J 验证S/H、type 0/255、494/495字节接受与496拒绝、奇数位/非法字符、type=256；空载荷被接受为0字节记录，S模式保留空格，H模式空格被拒，记录可读且不自动开启数传。 |
| AT-44 | 通过 | P 连续5次DTFILL64K产生332800字节，327680字节写入Flash，复位后逐字节经RS422核对；全容量第1005次填充返回容量错误，重复写保持已有数据，清空后可重用。 |
| AT-45 | 通过 | A/J 验证空闲态清空；数传活动状态下 `DTCLEAR OK`，之后 `pending=0 dtActive=0`、`DTPRINT len=0`，未留下待发记录。 |
| AT-46 | 通过 | A 的 1014 字节 RAM 队列核对无参、1/511/512/513、末尾及越界偏移；513 被截为 512，查询后 `pending=1014` 未改变。 |
| AT-47 | 通过 | P DTFLASHTEST及DTFLASH2TEST通过；0x00040000和0x01040000两处数据独立，擦写回读匹配，无16MiB地址回卷。 |
| AT-48 | 通过 | P DTFLASHID连续验证支持型号010220，状态SR1/SR2为00，固定地址dump与已写数据一致；可用性另以擦写回读证明。 |
| AT-49 | 通过 | P 在1.0.18对C020/C024分别AT写入不同模式值，AT及CAN 0x0B读回一致，随后恢复F6097E0F/2C348939。CAN 0x0A均返回unsupported且不改变值；H另有非法参数边界验证。 |
| AT-50 | 失败 | Q完成RF接收增益写地址0x8C/读地址0x0C的8个单路mask、0/0x55/0xAA/0xFF以及非法索引/地址/mask/值测试。写入当前配置值0x7E均返回OK，24次被选通路读回均不匹配：索引2为0xFF，其余为0x3F。延后读取底层结果寄存器仍相同。AT解析及传输返回正常，实际写读校验失败；测试结束复位恢复配置。 |
| AT-51 | 通过 | Q验证空闲ACM拒绝、模式1请求返回受理、pending时重复请求拒绝、完成后pending/running归零且completed增加；新结果generation增加、valid=1、validCount=1、last=1、antMask=0xFF，8路I/Q字段均可读取且在18位范围内。validCount及正数last表示有效校准次数；本项按命令—完成—结果发布链判定，物理校准质量按RF-04判定。 |
| AT-52 | 通过 | L 在天线0/7验证 I/Q 改值、十进制与0x等价输入，antenna=8、I/Q超16位及负数均被拒；运行态 `0x08C8/0x78C8` 立即读回，复位后保持，再恢复原值并复位核对。未用外部仪器测量模拟直流输出。 |

## 六、板卡交付状态

交付应用为 **AppB 1.0.20**，AppA及Default也为1.0.20。JTAG快照及独立CRC校验显示：启动槽2、正常启动动作1、镜像CRC有效，升级请求为CONFIRMED。AppA/AppB 1.0.20各完成287个数据帧上注、试运行和确认；AppB确认后复位及原始记录CRC校验通过。参数A/B最新序号均为2118，256字节记录完全相同；保存模式0、速率6、频率504308000 Hz、8路直流及数传关闭状态均与基线一致。

AT最终状态为 `CONTROL_READY/MODE=255`、`freqHz=504308000`、`rate=6`、`txGain=46`、`rfMask=255`、`pending=0`、`dtActive=0`，参数状态 `copies=3 readErrors=0 isolated=0`。8路直流寄存器已逐项核对，其中 `0x08C8=0x04000350`、`0x78C8=0x049004A0`；`0xC020=0xF6097E0F`、`0xC024=0x2C348939`。CAN A/B确认、200字节遥测及恢复应答、COM43的RS422 896字节数传帧回归通过，测试缓存已清理。

待完成条件包括真实断电、外部看门狗连接、匹配空口终端及受控RF量测。数传RAM尾部尚无持久化保证，CAN严格首应答时间需硬件测量，ER-10心跳监督与分级恢复功能需补齐设计和实现，AT-50 RF写读不一致需进一步定位。RF-01、RF-02、RF-04、RF-14、RF-16按逐项结论计为失败。第二阶段待整机条件具备后执行。

## 七、参数存储专项

以下为新增参数机制的专项证据，不重复增加第一阶段143项总数。

| 检查项 | 结果与证据 |
| --- | --- |
| 记录格式与CRC | V4固定256字节，大端字段编码，CRC-32/ISO-HDLC；标准向量123456789得到CBF43926，逐字节损坏不能通过解码。 |
| 双区保存 | A为Bank7 Sector2（0xF0208000），B为Sector3（0xF020C000），成功后同序号双份；正文/CRC回读后最后写提交标志。 |
| 旧格式迁移 | 板上V3有效记录首次同值保存迁移到V4，先B后A；后续同值保存序号不变。V1/2/3迁移共108个主机故障切点通过。 |
| 单副本与修复 | 板上仅保留A后，不同值被拒；同值请求补回B，序号保持，两区恢复一致。 |
| 硬件写保护 | 关闭Bank7扇区写使能后尝试直接FAPI编程/擦除，FSM状态17，字节未变；A及启动记录区未受影响。暂用RAM诊断程序不进入发布镜像。 |
| 软件写保护 | 主机验证错误owner、越界、未对齐、长度溢出和事务占用被拒；写入结束关闭扇区使能。未验证MPU特权隔离。 |
| 相同值去重 | AppB 1.0.18重复保存相同14字段100次，序号不变；8路直流同值重复设置也不增加序号。 |
| 复位保持 | 14工作字段及8路直流改值后实际执行AT+RST，观察启动版本横幅再回读，全部匹配，恢复基线成功。 |
| 满区回收 | 板上连续130次频率改值，跨越两轮64槽扇区回收，复位后保留最新值；主机37个满区擦写切点通过。 |
| 中断与读错 | 主机35个写入切点、读失败、未知schema、冲突记录、64位序号耗尽通过；这不是物理断电试验。 |
| 合法payload识别 | V4直流Q字段及V3直流I字段含4650/4750/FFFF组合，主机验证不误判嵌套旧头；V4单副本256个逐字节损坏均从另一副本恢复并修复。实板验证Q3/Q4/Q5碰撞组合跨复位保持，随后恢复基线。 |
| 运行栈 | 主栈8KB，异常栈预留0x500；模式0～7及100轮CAN/UTC/RS422闭环通过。没有以此替代所有业务组合的栈峰值测量。 |
| 片外Flash并发 | AppB 1.0.18连续20次填充与CAN A改值同时执行，确认/执行均无重复，参数双副本健康；CAN B并发100轮完整遥测通过。证据为external_service_118.log及can_b_during_flash_118.log。 |
| OTA与互斥 | AppA、AppB 1.0.18分别完成286个数据帧上注、试运行、确认和复位，镜像CRC与构建值相符；启动报告及请求CRC独立校验通过。上注期间6类AT变更被拒，只读查询允许，0x10退出恢复。 |
| 真实掉电 | 未测。电源不能由电脑控制，后续需在正文、提交、第二副本及回收阶段分别切断供电验证。 |

## 八、分层、接口及区域隔离审查

| 对象 | 核查的实现及边界 |
| --- | --- |
| AT收发与调试职责 | sys_main.c的linHighLevelInterrupt只搬运字节/记录溢出，SatMainProcessConsole在主循环解析；初始化清接收环和SCI残留；Bootloader没有AT命令解释器。 |
| CAN与TTS | canMessageNotification接收入队，主循环ProcessQueued解析；TTS复制8字节命令，遥测200字节打成26帧。test_phase1_contracts验证空输入、长度、容量及缓冲复制。 |
| ADP与业务适配 | miaoyue_adp.c调用payload ops；缺失回调和下层失败不会返回普通成功，失败寄存器读不会发布新值，pending字段不残留。实际工作参数/DC由SatPayloadApp及参数存储服务处理。 |
| 运行状态与Boot交接 | SatPayloadApp状态处理在主循环；App与Boot通过启动请求/报告记录及复位交接。App没有对Bootloader运行函数的直接调用。 |
| TK8710中断 | tk8710_tms570.c的GIO ISR计数并置pending，TK8710Tms570PollIrq在主循环取出pending并调用处理函数。 |
| 内部Flash分区 | PARAMS仅允许Sector2/3；REPORT仅Sector0；REQUEST仅Sector1；IMAGE仅允许应用槽范围。ticket持有者、地址、长度、对齐、当前处理器模式均受检查。 |
| 外部Flash分区 | spi_flash.c检查地址及长度，不跨64 MiB设备边界；缓存从0x40000开始，metadata与数据分区独立，擦除块256KiB。其参数与片内工作参数区互不共用。 |
| Flash与中断 | 主代码Flash忙窗口屏蔽IRQ/FIQ并从RAM执行，完成后恢复原中断状态；参数Bank7等待不长期关中断。FSM等待有限，超时隔离。 |
| 看门狗 | 主循环、升级处理、片内Flash等待及片外SPI服务间隙存在喂狗操作；外部看门狗未接，复位效果和片外Flash长操作期间的喂狗间隔尚未完成物理验证。 |
| 接口验收映射 | msu落实为AppFaults/ExternalWatchdog，tts为MiaoyueTts，adp为MiaoyueAdp/Runtime/PayloadOps，tsm为应用/Boot状态记录，dbg为AT控制台。按下表验证现有接口契约；监测守护缺失独立计入ER-10。 |


### ER-13 接口用例映射

| 模块 | 实际接口 | 证据与判据 |
| --- | --- | --- |
| msu | AppFaults_Init/Set/GetBitmap；ExternalWatchdog_Init/Process | monitor_contracts：32位逐位、重复置位、越界索引、复位清除；100次喂狗翻转及时钟回绕输入。板上14个定义位与组合的AT/CAN报告一致。 |
| tts | CanRxInit、ParseCanCommand、CanRxAccept、PackTelemetry | contracts：空指针、7/8/9字节长度、帧头/ID/主从/复帧类型、200字节遥测、25/26帧容量和输入复制。 |
| adp | InitContext、TranslateCommand、ExecuteAction | contracts：全部256命令码、合法与越界参数；16类动作分别注入缺失回调、下层失败及成功；失败读不发布新值，配置临时标志清除。 |
| 运行分发 | Runtime_Init/SetLog/ProcessCanFrame/ProcessLegacyCommand；CAN队列 | contracts：空输入、长度/校验和、错误日志及计数、后续合法恢复；八槽满队列拒绝第九项、调用方缓冲修改不影响排队数据、延期确认不重入业务。 |
| 载荷适配 | PayloadOps_Init/InitTarget/SetBootSlots/SetBootRequestSequence、LoadBootRequestWithFlash、RequestUpgradeWithFlash、ApplyConfirmedBootRequest、ConfirmTrialWithFlash、RequestRollbackWithFlash | payload_contracts：九入口空参数/缺少Flash回调拒绝、确认记录自有副本；读取当前配置失败不调用写入，写失败不发布候选值，合法配置可恢复执行。真实升级/确认/回滚链另有O/G/P证据。 |
| tsm | BootState_Crc32、两类记录Encode/Decode/FindLatest；Boot决策 | monitor_contracts及boot_faults：空参数/长度、标准CRC向量、故障字段编码、损坏记录/尾部提交拒绝、有效前项回退及应用槽回退；编码结果和解码对象不借用输入缓冲。 |
| dbg | SatMainProcessConsole及现有AT命令入口 | at_parser/at_states/at_transfer_busy/at_acm_busy：公共行输入层、逐命令错误参数、底层返回及共享缓存/运行状态保护。 |
