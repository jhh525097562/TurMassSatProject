# TMS570L与FPGA接口和协议定义



## 修订记录

| 修订时间   | 版本 | 修订描述                                                     | 修订人 |
| ---------- | ---- | ------------------------------------------------------------ | ------ |
| 2026-11-06 | V0.8 | 1）修改2.4章节上注流程，FPGA收到上注指令后，复位TMS570L，由FPGA与bootload完成上注<br />2）修改2.5章节回滚流程，FPGA收到回滚指令后，复位TMS570L，由FPGA与bootload完成回滚<br />3）修改3.1章节，FPGA与bootloader之间的交互接口改成UART<br />4）修改3.2章节，EEPROM emulation 0xF020_4000~0xF020_7FFF改为预留空间 | Dennis |
| 2026-10-10 | V0.7 | 1）修改3.2章节，片内3M flash空间的定义，bank0留给bootloader使用，bank1留给app<br />2）定义boot跳转到app的绝对地址，在0x0180_0000 | Dennis |
| 2026-09-21 | V0.6 | 1）遥控指令中，工作模式增加一个模式7，用于接收灵敏度测试     | Dennis |
| 2026-08-31 | V0.5 | 1）遥控指令中，寄存器写入指令作为保留项<br />2）遥测中，增加ADC1~4的具体定义和说明<br />3）遥测中，数据源DATA18~19的定义，修改为当前频率索引<br />4）遥控指令中，数传指令，定义参数1用于指示开启或关闭数传<br />5）增加了1.2.1章节，定义了遥测的error字段<br />6）增加1.3章节，定义了数传数据的格式<br />7）补充遥测帧中DATA53~60的定义 | Dennis |
| 2026-08-05 | V0.4 | 1）修改遥测数据中，通道1~通道8的ACM校准值，原定义是每通道4个字节，现修改为8字节每通道，因此数据总长变为144字节；<br />2）增加EEPROM中，bootloader与app之间关于升级、回滚、正常启动的定义说明<br />3）版本归滚遥控指令中的参数，暂时作为预留<br />4）修订2.2中，关于遥测的工作流程，FPGA持续在SPI1上发送SPI_CS和SPI_CLK，而非所谓全0的指令 | Dennis |
|            |      |                                                              |        |
|            |      |                                                              |        |

---



[TOC]

## 一、接口帧定义

### 1.1 遥控帧结构

遥控指令通过SPI1，FPGA作为SPI master，具体帧结构如下：

|  | Byte0 | Byte1 | Byte2 | Byte3 | Byte4 | Byte5 | Byte6 | Byte7 | Byte8 | Byte9 | 备注 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 指令内容 | 帧头1 | 帧头2 | 命令字 | 内容1 | 内容2 | 内容3 | 内容4 | 内容5 | 内容6 | 校验 |  |
| 工作模式 | 76H | 25H | 01H | 参数1 | AAH | AAH | AAH | AAH | AAH | B2~B8累加和 | 参数1有效范围0~7，越界拒绝执行并输出错误日志 |
| 设置速率 | 76H | 25H | 02H | 参数1 | AAH | AAH | AAH | AAH | AAH | B2~B8累加和 | 参数1有效范围0~2；DUT内部映射为TK8710 rateMode 6/7/8，遥测仍显示0/1/2 |
| 设置时隙 | 76H | 25H | 03H | 参数1 | AAH | AAH | AAH | AAH | AAH | B2~B8累加和 |  |
| 发射功率 | 76H | 25H | 04H | 参数1 | AAH | AAH | AAH | AAH | AAH | B2~B8累加和 |  |
| 设置频率 | 76H | 25H | 05H | 参数1 | 参数2 | 参数3 | 参数4 | AAH | AAH | B2~B8累加和 |  |
| 设置射频通道 | 76H | 25H | 06H | 参数1 | AAH | AAH | AAH | AAH | AAH | B2~B8累加和 |  |
| 单机复位 | 76H | 25H | 07H | 参数1 | AAH | AAH | AAH | AAH | AAH | B2~B8累加和 |  |
| 固件升级 | 76H | 25H | 08H | 参数1 | 参数2 | 参数3 | 参数4 | 参数5 | 参数6 | B2~B8累加和 |  |
| 数据传送 | 76H | 25H | 09H | 参数1 | 参数2 | AAH | AAH | AAH | AAH | B2~B8累加和 | 参数1：0—关闭数传，1—开启数传 |
| 写入寄存器 | 76H | 25H | 0AH | 参数1 | 参数2 | 参数3 | 参数4 | 参数5 | 参数6 | B2~B8累加和 | 保留 |
| 读取寄存器 | 76H | 25H | 0BH | 参数1 | 参数2 | 参数3 | 参数4 | AAH | AAH | B2~B8累加和 |  |
| 版本回滚 | 76H | 25H | 0CH | 参数1 | 参数2 | 参数3 | 参数4 | 参数5 | 参数6 | B2~B8累加和 | 归滚指令中的参数作为预留 |
| UTC时间 | 76H | 25H | 0DH | 参数1 | 参数2 | 参数3 | 参数4 | AAH | AAH | B2~B8累加和 | 无符号整型，以UTC时间2009年1月1日0时0分0秒为起点的累积秒值整秒 |
| 配置直流参数 | 76H | 25H | 0EH | 参数1 | 参数2 | 参数3 | 参数4 | 参数5 | 参数6 | B2~B8累加和 | 参数1为天线编号1~8；参数2~3为I DC big-endian i16；参数4~5为Q DC big-endian i16 |

​                                                                                                            表1 遥控指令表(MIBSPI1)

### 1.2 遥测帧结构

遥测数据指令通过SPI1，FPGA作为SPI master，FPGA发送全0数据，TMS570L作为SPI slave设备，回复完整遥测数据帧，具体帧结构如下：

| 遥测帧格式: | 遥测帧格式: | 遥测帧格式: | 遥测帧格式: | 遥测帧格式: | 遥测帧格式: |
| --- | --- | --- | --- | --- | --- |
| **数据域** | DATA0-1 | bit15~0 | 帧头 | EB90H | 备注 |
| **数据域** | DATA2-3 |  | 通道1背景噪声水平 | -255 ~0 单位dBm |  |
| **数据域** | DATA4-5 |  | 通道2背景噪声水平 | -255 ~0 单位dBm |  |
| **数据域** | DATA6-7 |  | 通道3背景噪声水平 | -255 ~0 单位dBm |  |
| **数据域** | DATA8-9 |  | 通道4背景噪声水平 | -255 ~0 单位dBm |  |
| **数据域** | DATA10-11 |  | 通道5背景噪声水平 | -255 ~0 单位dBm |  |
| **数据域** | DATA12-13 |  | 通道6背景噪声水平 | -255 ~0 单位dBm |  |
| **数据域** | DATA14-15 |  | 通道7背景噪声水平 | -255 ~0 单位dBm |  |
| **数据域** | DATA16-17 |  | 通道8背景噪声水平 | -255 ~0 单位dBm |  |
| **数据域** | DATA18-19 |  | 当前扫频频率索引 | 0~31，一共32个频率索引 |  |
| **数据域** | DATA20 |  | 工作模式 | 0-底噪检测、1-模式A、2-模式B、3-模式C、4-单tone模式、5-ACM校准、6-信号采集、7-灵敏度测试 |  |
| **数据域** | DATA21 |  | 速率配置 | 0-速率0、1-速率1、2-速率2 | 该字段显示协议速率值0~2，不显示内部TK8710 rateMode 6~8 |
| **数据域** | DATA22 |  | 时隙配置 | 8bit，范围1~255，代表时隙数量 |  |
| **数据域** | DATA23 |  | 发射功率 | 8bit，范围0~255<br />例如：15-发射功率27dBm、14-发射功率24dBm、13-发射功率21dBm |  |
| **数据域** | DATA24-27 |  | 工作频率 | 32bit，范围0 ~ 4294967295（0~0xFFFFFFFF）<br />例如：503300000-代表频率506.3MHz |  |
| **数据域** | DATA28 |  | 射频通道 | 8bit，每bit对应射频通道1~8，bit=1，表示对应射频通道开启；bit=0，表示对应射频通道关闭 |  |
| **数据域** | DATA29-31 |  | 版本号 | 按照x.x.x规则定义版本号，<br>主版本号.次版本号.流水号 |  |
| **数据域** | DATA32-35 |  | 上电运行时间 | 32bit，范围0 ~ 4294967295，运行时间，单位秒 |  |
| **数据域** | DATA36-39 |  | 收包总数 | 32bit，范围0 ~ 4294967295，收包总数 |  |
| **数据域** | DATA40-43 |  | 发包总数 | 32bit，范围0 ~ 4294967295，发包总数 |  |
| **数据域** | DATA44 |  | 复位次数 | 8bit，范围0 ~ 255，复位次数 |  |
| **数据域** | DATA45 |  | 复位来源 | 8bit，范围0~255 |  |
| **数据域** | DATA46 |  | RAM占用率 | 8bit，范围0~99，RAM占用率（%） |  |
| **数据域** | DATA47 |  | Flash占用率 | 8bit，范围0~99，Flash占用率（%） |  |
| **数据域** | DATA48 |  | CPU占用率 | 8bit，范围0~99，CPU占用率（%） |  |
| **数据域** | DATA49-52 |  | 异常告警次数/类型 | 32bit，复位后清零；DATA49为bit31..24，DATA50为bit23..16，DATA51为bit15..8，DATA52为bit7..0 |  |
| **数据域** | DATA53-60 |  | 终端用户接收状态 | DATA53——RSSI，最近一次接收<br />DATA54——SNR，最近一次接收<br />DATA55-56——频偏<br />DATA57——帧序号<br />DATA58-60——保留 |  |
| **数据域** | DATA61-62 |  | TK8710终端计数器 | 16bit，范围0~65535，中断次数 |  |
| **数据域** | DATA63-70 |  | 寄存器读取结果 | 8bytes，包含设备（2B）、寄存器地址（2B）、寄存器内容（4B） |  |
| **数据域** | DATA71-78 |  | 通道1 ACM校准结果 | 8bytes，通道1 ACM校准结果 |  |
| **数据域** | DATA79-86 |  | 通道2 ACM校准结果 | 8bytes，通道2 ACM校准结果 |  |
| **数据域** | DATA87-94 |  | 通道3 ACM校准结果 | 8bytes，通道3 ACM校准结果 |  |
| **数据域** | DATA95-102 |  | 通道4 ACM校准结果 | 8bytes，通道4 ACM校准结果 |  |
| **数据域** | DATA103-110 |  | 通道5 ACM校准结果 | 8bytes，通道5 ACM校准结果 |  |
| **数据域** | DATA111-118 |  | 通道6 ACM校准结果 | 8bytes，通道6 ACM校准结果 |  |
| **数据域** | DATA119-126 |  | 通道7 ACM校准结果 | 8bytes，通道7 ACM校准结果 |  |
| **数据域** | DATA127-134 |  | 通道8 ACM校准结果 | 8bytes，通道8 ACM校准结果 |  |
| **数据域** | DATA135-136 |  | ADC1采集数据 | int16，范围-55 ~ + 125℃，基带板温度 |  |
| **数据域** | DATA137-138 |  | ADC2采集数据 | int16，范围-55 ~ + 125℃，射频板温度 |  |
| **数据域** | DATA139-140 |  | ADC3采集数据 | uint16，范围0 ~ 5000mV，TK8710 3.3V电源电压 | 外部硬件电路会有1/2分压，上报结果已自动乘以2补偿 |
| **数据域** | DATA141-142 |  | ADC4采集数据 | uint16，范围0 ~ 5000mV，TK8710 1.2V电源电压 | 外部硬件电路会有1/2分压，上报结果已自动乘以2补偿 |
| **数据域** | DATA143 |  | 遥测数据校验和 | DATA2-142的校验和 |  |

​                                                                                                                        表2 遥测信息表（MIBSPI1）



### 1.2.1 遥测异常告警bitmap

DATA49-52 异常告警bitmap定义：

|    bit | 含义                                |
| -----: | ----------------------------------- |
|      0 | 启动自检异常或外设访问失败          |
|      1 | 遥控参数保存区 CRC/checksum 异常    |
|      2 | ECC 告警                            |
|      3 | TK8710 初始化或底层通信失败         |
|      4 | TK8710 工作模式配置失败             |
|      5 | TK8710 速率、频率或 RF 参数配置失败 |
|      6 | TK8710 时隙配置失败                 |
|      7 | TK8710 发射功率配置失败             |
|      8 | TK8710 DC 参数配置失败              |
|      9 | ADC1 异常                           |
|     10 | ADC2 异常                           |
|     11 | ADC3 异常                           |
|     12 | ADC4 异常                           |
|     13 | boot flag 写入或读回验证失败        |
| 14..31 | 预留                                |

异常告警bitmap仅表示本次 APP 运行期已经发生过的异常，采用 latch 语义：对应 bit 置位后持续上报到本次复位结束，不写入 Flash。



### 1.3 数传帧结构

数传帧固定最长512字节，数据内容最长502字节，具体格式如下：

| 包头       | 包头                           | 包头          | 数据域                                                      | 包尾                                          |
| ---------- | ------------------------------ | ------------- | ----------------------------------------------------------- | --------------------------------------------- |
| 数传包头   | 数据长度                       | 包序号        | 数据                                                        | 和校验                                        |
| 32bit      | 16bit                          | 16bit         | 长度可变，字节数为双字节，不足填充0x5A，一包数据最长502字节 | 16bit                                         |
| 0x1ACFFC1D | 0x0001~0xFFFF                  | 0x0000~0xFFFF | 长度可变，字节数为双字节，不足填充0x5A，一包数据最长502字节 | 0x0000~0xFFFF                                 |
| 固定值     | 数据域长度字节，不包含填充字节 | /             | 长度可变，字节数为双字节，不足填充0x5A，一包数据最长502字节 | 包含包头、数<br>据域，双字节<br>求和取低16bit |

​                                                                                                                    表3 数传信息表（MIBSPI2）



## 二、协议交互流程

### 2.1 遥控流程

遥控基本流程，按照如下步骤进行：

（1）遥控命令，初始由地面测控站，发送给卫星

（2）接收到遥控命令/时间计划后，整星综电发起遥控动作

（3）综电通过CAN总线，按照固定格式下发给载荷的FPGA（格式在其他文档中另行定义）

（4）FPGA收到遥控命令解析后，按照本文表1.1定义的格式通过SPI1下发

（5）TMS570L作为SPI1的slave设备，接收遥控指令

（6）TMS570L解析遥控帧后，按照命令和参数进行相应配置，完成遥控操作

（7）遥控操作没有反馈或确认

```mermaid
sequenceDiagram
    participant G as 地面测控站
    participant S as 卫星
    participant O as 整星综电
    participant F as FPGA
    participant T as TMS570L

    G->>S: 发送遥控命令
    S->>O: 下发遥控命令或时间计划
    O->>O: 发起遥控动作
    O->>F: CAN下发固定格式遥控命令
    F->>F: 解析遥控命令
    F->>T: SPI1按表1.1格式下发
    T->>T: 解析遥控帧并完成配置
    Note over T: 遥控操作无反馈或确认
```



### 2.2 遥测流程

遥测基本流程，按照如下步骤进行：

（1）FPGA根据预定的时间周期，例如1~4秒，启动遥测

（2）FPGA通过SPI1向TMS570L发送SPI_CS和SPI_CLK

（3）作为SPI slave设备，TMS570L定时将遥测数据，发送到SPI1的MISO上，顺序发送给FPGA

（4）若此时正好有遥控指令操作，TMS570L也会在接收遥控指令的同时，将遥测数据上报

（5）遥测操作没有反馈或确认

```mermaid
sequenceDiagram
    participant F as FPGA
    participant T as TMS570L

    loop 1到4秒周期
        F->>T: SPI1发送SPI_CS和SPI_CLK
        T->>F: 顺序返回完整遥测数据帧
    end
    opt 与遥控指令并发
        T->>F: 接收遥控指令同时上报遥测数据
    end
    Note over F,T: 遥测操作无反馈或确认
```

### 2.3 数传流程

数传基本流程，按照如下步骤进行：

（1）整星综电发起数传启动操作

（2）综电通过CAN总线，按照固定格式（格式在其他文档中另行定义），下发数传遥控指令给FPGA

（3）FPGA收到数传命令解析后，按照本文表1.1定义的格式通过SPI1下发

（4）TMS570L作为SPI1的slave设备，接收到数传启动指令

（5）TMS570L按照本文表3定义的格式，持续将本地flash中存储的特定数据，通过SPI2发送给FPGA

（6）SPI2上，TMS570L作为master，FPGA作为slave

（7）数传的结束，可以由TMS570L决定（全部数据发送完毕，即可停止）；也可以由整星综电发起数传结束操作

```mermaid
sequenceDiagram
    participant O as 整星综电
    participant F as FPGA
    participant T as TMS570L
    participant M as 本地Flash

    O->>O: 发起数传启动操作
    O->>F: CAN下发数传遥控指令
    F->>F: 解析数传命令
    F->>T: SPI1按表1.1格式下发启动指令
    T->>M: 读取本地Flash特定数据
    loop 数传持续发送
        T->>F: SPI2按表3格式发送数传数据
    end
    alt 数据发送完毕
        T->>T: 停止数传
    else 综电发起结束
        O->>F: CAN下发数传结束指令
        F->>T: SPI1转发结束指令
        T->>T: 停止数传
    end
```



### 2.4 OTA升级流程

OTA基本流程，按照如下步骤进行：

（1）OTA命令，初始由地面测控站，发送给卫星（OTA升级包，也同时上传给卫星）

（2）接收到OTA命令/时间计划后，整星综电发起OTA动作

（3）综电通过CAN总线，按照固定格式（格式在其他文档中另行定义），下发OTA升级命令给载荷的FPGA

（4）FPGA收到OTA命令解析后，识别出OTA指令，将TMS570L进行复位

（5）bootloader启动之后，通过UART向FPGA查询启动类型，FPGA回复需要OTA升级包

（6）bootloader通过UART（TMS570L与FPGA之间），接收OTA升级包

（7）bootloader接收完整OTA升级包，并校验通过后，写入对应flash区域，然后启动升级后的app

```mermaid
sequenceDiagram
    participant G as 地面测控站
    participant S as 卫星
    participant O as 整星综电
    participant F as FPGA
    participant A as TMS570L APP
    participant B as Bootloader
    participant M as Flash

    G->>S: 发送OTA命令和升级包
    S->>O: 下发OTA命令或时间计划
    O->>O: 发起OTA动作
    O->>F: CAN下发OTA升级命令
    F->>F: 解析OTA命令
    F->>B: RESET复位TMS570L
    B->>F: UART查询启动类型
    F-->>B: UART回复需要OTA升级包
    O->>F: RS422发送OTA升级包
    F->>B: UART转发OTA升级包
    B->>B: 接收完整升级包并校验
    B->>M: 写入对应Flash区域
    B->>A: 启动后续APP
```





### 2.5 回滚流程

回滚基本流程，按照如下步骤进行：

（1）回滚命令，初始由地面测控站，发送给卫星

（2）接收到回滚命令/时间计划后，整星综电发起回滚动作

（3）综电通过CAN总线，按照固定格式（格式在其他文档中另行定义），下发回滚命令给载荷的FPGA

（4）FPGA收到回滚命令解析后，识别出回滚指令，FPGA复位TMS570L

（5）bootloader启动之后，通过UART向FPGA查询启动模式。FPGA可以明确回复回滚模式；当FPGA超时不反馈启动模式时，Bootloader也会进入回滚模式

（6）bootloader执行回滚操作，将存储的默认固件，拷贝到APP固件区域，然后跳转到APP加载启动，完成回滚

```mermaid
sequenceDiagram
    participant G as 地面测控站
    participant S as 卫星
    participant O as 整星综电
    participant F as FPGA
    participant B as Bootloader
    participant M as Flash

    G->>S: 发送回滚命令
    S->>O: 下发回滚命令或时间计划
    O->>O: 发起回滚动作
    O->>F: CAN下发回滚命令
    F->>F: 解析回滚命令
    F->>B: RESET复位TMS570L
    B->>F: UART查询启动方式
    alt FPGA明确回复回滚模式
        F-->>B: UART返回回滚模式
    else FPGA超时未反馈启动模式
        B->>B: 等待启动模式回复超时
    end
    B->>B: 进入回滚模式
    B->>M: 拷贝预存初始版本固件后加载
    B->>B: 完成回滚操作
    B->>B: 启动初始版本固件
```

### 2.6 UTC时间下发

TUC时间下发基本流程，按照如下步骤进行：

（1）整星综电，每秒钟通过CAN下发UTC遥控命令

（2）FPGA通过CAN总线，按照固定格式，接收到UTC遥控命令，通过SPI1转发给TMS570L

（3）TMS570L接收到UTC时间后，持续维护本地时间定时器

（4）TMS570L每接收到一包空口数据包，会按照特定格式，加入UTC时间、接收RSSI/SNR等信息，存入片外flash



## 三、资源定义

本章节主要定义TMS570L的硬件资源，包括与FPGA之间的接口资源分配，也包含TMS570L内部和外部flash等资源的分配。

### 3.1 对外接口

![img](data:image/svg+xml;base64,PHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHN0eWxlPSJiYWNrZ3JvdW5kOiB0cmFuc3BhcmVudDsgYmFja2dyb3VuZC1jb2xvcjogdHJhbnNwYXJlbnQ7IGNvbG9yLXNjaGVtZTogZGFyazsiIHhtbG5zOnhsaW5rPSJodHRwOi8vd3d3LnczLm9yZy8xOTk5L3hsaW5rIiB2ZXJzaW9uPSIxLjEiIHdpZHRoPSI0OTlweCIgaGVpZ2h0PSIyNTJweCIgdmlld0JveD0iMCAwIDQ5OSAyNTIiPjxkZWZzPjxjbGlwUGF0aCBpZD0ibXgtbGFiZWwtZ2FwLXp5eTFhcCI+PHBhdGggY2xpcC1ydWxlPSJldmVub2RkIiBkPSJNIC05IC0xNTcuMDQgTCA0NTUgLTE1Ny4wNCBMIDQ1NSAyMzcgTCAtOSAyMzcgWiBNIDIxMS4xMyAzMi40MSBMIDI0MC44OCAzMi40MSBMIDI0MC44OCA0NS42IEwgMjExLjEzIDQ1LjYgWiIvPjwvY2xpcFBhdGg+PGNsaXBQYXRoIGlkPSJteC1sYWJlbC1nYXAtODczeWE1Ij48cGF0aCBjbGlwLXJ1bGU9ImV2ZW5vZGQiIGQ9Ik0gLTUgLTEyNSBMIDQ1MyAtMTI1IEwgNDUzIDI2NSBMIC01IDI2NSBaIE0gMjEyLjA3IDYyLjQxIEwgMjM1LjkzIDYyLjQxIEwgMjM1LjkzIDc1LjYgTCAyMTIuMDcgNzUuNiBaIi8+PC9jbGlwUGF0aD48Y2xpcFBhdGggaWQ9Im14LWxhYmVsLWdhcC0xOW9qeXQ1Ij48cGF0aCBjbGlwLXJ1bGU9ImV2ZW5vZGQiIGQ9Ik0gLTUgLTk1IEwgNDUzIC05NSBMIDQ1MyAyOTUgTCAtNSAyOTUgWiBNIDIxMi4wNyA5Mi40MSBMIDIzNS45MyA5Mi40MSBMIDIzNS45MyAxMDUuNiBMIDIxMi4wNyAxMDUuNiBaIi8+PC9jbGlwUGF0aD48Y2xpcFBhdGggaWQ9Im14LWxhYmVsLWdhcC13b3o5N3giPjxwYXRoIGNsaXAtcnVsZT0iZXZlbm9kZCIgZD0iTSAtNyAtNjUgTCA0NTEgLTY1IEwgNDUxIDMyNSBMIC03IDMyNSBaIE0gMjEzIDEyNC40MSBMIDIzNSAxMjQuNDEgTCAyMzUgMTM3LjYgTCAyMTMgMTM3LjYgWiIvPjwvY2xpcFBhdGg+PGNsaXBQYXRoIGlkPSJteC1sYWJlbC1nYXAtMTBhdXU1aiI+PHBhdGggY2xpcC1ydWxlPSJldmVub2RkIiBkPSJNIC0xODkgLTEzNyBMIDI3NSAtMTM3IEwgMjc1IDI1NyBMIC0xODkgMjU3IFogTSAyOC4xMyA1NC40MSBMIDU3Ljg4IDU0LjQxIEwgNTcuODggNjcuNiBMIDI4LjEzIDY3LjYgWiIvPjwvY2xpcFBhdGg+PGNsaXBQYXRoIGlkPSJteC1sYWJlbC1nYXAtdnB0dzBqIj48cGF0aCBjbGlwLXJ1bGU9ImV2ZW5vZGQiIGQ9Ik0gLTE4OSAtODcgTCAyNzUgLTg3IEwgMjc1IDMwNyBMIC0xODkgMzA3IFogTSAyOC4zNSAxMDQuNDEgTCA1NS42NiAxMDQuNDEgTCA1NS42NiAxMTcuNiBMIDI4LjM1IDExNy42IFoiLz48L2NsaXBQYXRoPjxjbGlwUGF0aCBpZD0ibXgtbGFiZWwtZ2FwLTEwaTlxamgiPjxwYXRoIGNsaXAtcnVsZT0iZXZlbm9kZCIgZD0iTSAtNTcuOTMgLTUyIEwgMzIxLjkzIC01MiBMIDMyMS45MyAzODIgTCAtNTcuOTMgMzgyIFogTSAxMjAuMDcgMTU2LjQxIEwgMTQzLjkzIDE1Ni40MSBMIDE0My45MyAxNjkuNiBMIDEyMC4wNyAxNjkuNiBaIi8+PC9jbGlwUGF0aD48Y2xpcFBhdGggaWQ9Im14LWxhYmVsLWdhcC10djc3bnAiPjxwYXRoIGNsaXAtcnVsZT0iZXZlbm9kZCIgZD0iTSAyMjEgLTE1MSBMIDY4NSAtMTUxIEwgNjg1IDI0MyBMIDIyMSAyNDMgWiBNIDQ0MS4zOSAzOS40MSBMIDQ2NC42MSAzOS40MSBMIDQ2NC42MSA1Mi42IEwgNDQxLjM5IDUyLjYgWiIvPjwvY2xpcFBhdGg+PGNsaXBQYXRoIGlkPSJteC1sYWJlbC1nYXAtMW83dXRzaCI+PHBhdGggY2xpcC1ydWxlPSJldmVub2RkIiBkPSJNIDIyMSAtMTE3LjUgTCA2ODUgLTExNy41IEwgNjg1IDI3Ni41IEwgMjIxIDI3Ni41IFogTSA0MzguMTkgNzIuNDEgTCA0NzEuODIgNzIuNDEgTCA0NzEuODIgODUuNiBMIDQzOC4xOSA4NS42IFoiLz48L2NsaXBQYXRoPjxjbGlwUGF0aCBpZD0ibXgtbGFiZWwtZ2FwLTF0Y3p0NW4iPjxwYXRoIGNsaXAtcnVsZT0iZXZlbm9kZCIgZD0iTSAyMjEgLTg1IEwgNjg1IC04NSBMIDY4NSAzMDkgTCAyMjEgMzA5IFogTSA0MzkuOTkgMTA1LjQxIEwgNDYyLjAxIDEwNS40MSBMIDQ2Mi4wMSAxMTguNiBMIDQzOS45OSAxMTguNiBaIi8+PC9jbGlwUGF0aD48Y2xpcFBhdGggaWQ9Im14LWxhYmVsLWdhcC1nNXlrN3AiPjxwYXRoIGNsaXAtcnVsZT0iZXZlbm9kZCIgZD0iTSAyMjEgLTU3IEwgNjg1IC01NyBMIDY4NSAzMzcgTCAyMjEgMzM3IFogTSA0NDIgMTMyLjQxIEwgNDY0IDEzMi40MSBMIDQ2NCAxNDUuNiBMIDQ0MiAxNDUuNiBaIi8+PC9jbGlwUGF0aD48L2RlZnM+PGc+PGcgZGF0YS1jZWxsLWlkPSIwIj48ZyBkYXRhLWNlbGwtaWQ9IjEiPjxnIGRhdGEtY2VsbC1pZD0ibTQ3cWVXYjE3dmJpZkZWejkycVctMSI+PGcgdHJhbnNmb3JtPSJ0cmFuc2xhdGUoMC41LDAuNSkiPjxyZWN0IHg9Ijc4IiB5PSIyNSIgd2lkdGg9IjExMCIgaGVpZ2h0PSIxMTAiIGZpbGw9IiNmZmZmZmYiIHN0cm9rZT0iIzAwMDAwMCIgcG9pbnRlci1ldmVudHM9ImFsbCIgc3R5bGU9ImZpbGw6IHJnYigyNTUsIDI1NSwgMjU1KTsgc3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PC9nPjxnPjxnPjxzd2l0Y2g+PGZvcmVpZ25PYmplY3Qgc3R5bGU9Im92ZXJmbG93OiB2aXNpYmxlOyB0ZXh0LWFsaWduOiBsZWZ0OyIgcG9pbnRlci1ldmVudHM9Im5vbmUiIHdpZHRoPSIxMDAlIiBoZWlnaHQ9IjEwMCUiIHJlcXVpcmVkRmVhdHVyZXM9Imh0dHA6Ly93d3cudzMub3JnL1RSL1NWRzExL2ZlYXR1cmUjRXh0ZW5zaWJpbGl0eSI+PGRpdiB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMTk5OS94aHRtbCIgc3R5bGU9ImRpc3BsYXk6IGZsZXg7IGFsaWduLWl0ZW1zOiB1bnNhZmUgY2VudGVyOyBqdXN0aWZ5LWNvbnRlbnQ6IHVuc2FmZSBjZW50ZXI7IHdpZHRoOiAxMDhweDsgaGVpZ2h0OiAxcHg7IHBhZGRpbmctdG9wOiA4MHB4OyBtYXJnaW4tbGVmdDogNzlweDsiPjxkaXYgc3R5bGU9ImJveC1zaXppbmc6IGJvcmRlci1ib3g7IGZvbnQtc2l6ZTogMDsgdGV4dC1hbGlnbjogY2VudGVyOyBjb2xvcjogIzAwMDAwMDsgIj48ZGl2IHN0eWxlPSJkaXNwbGF5OiBpbmxpbmUtYmxvY2s7IGZvbnQtc2l6ZTogMTJweDsgZm9udC1mYW1pbHk6IEhlbHZldGljYTsgY29sb3I6ICMwMDAwMDA7IGxpbmUtaGVpZ2h0OiAxLjI7IHBvaW50ZXItZXZlbnRzOiBhbGw7IHdoaXRlLXNwYWNlOiBub3JtYWw7IHdvcmQtd3JhcDogbm9ybWFsOyAiPlRNUzU3MEw8ZGl2PuWwj+ezu+e7nzwvZGl2PjwvZGl2PjwvZGl2PjwvZGl2PjwvZm9yZWlnbk9iamVjdD48dGV4dCB4PSIxMzMiIHk9Ijc3IiBmaWxsPSIjMDAwMDAwIiBmb250LWZhbWlseT0iSGVsdmV0aWNhIiBmb250LXNpemU9IjEycHgiIHRleHQtYW5jaG9yPSJtaWRkbGUiIHN0eWxlPSJmaWxsOiByZ2IoMCwgMCwgMCk7Ij48dHNwYW4geD0iMTMzIiB5PSI3NyI+VE1TNTcwTDwvdHNwYW4+PHRzcGFuIHg9IjEzMyIgeT0iOTEiPuWwj+ezu+e7nzwvdHNwYW4+PC90ZXh0Pjwvc3dpdGNoPjwvZz48L2c+PC9nPjxnIGRhdGEtY2VsbC1pZD0ibTQ3cWVXYjE3dmJpZkZWejkycVctMiI+PGcgdHJhbnNmb3JtPSJ0cmFuc2xhdGUoMC41LDAuNSkiPjxyZWN0IHg9IjI1OCIgeT0iMCIgd2lkdGg9IjE2MCIgaGVpZ2h0PSIxNjAiIGZpbGw9IiNmZmZmZmYiIHN0cm9rZT0iIzAwMDAwMCIgcG9pbnRlci1ldmVudHM9ImFsbCIgc3R5bGU9ImZpbGw6IHJnYigyNTUsIDI1NSwgMjU1KTsgc3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PC9nPjxnPjxnPjxzd2l0Y2g+PGZvcmVpZ25PYmplY3Qgc3R5bGU9Im92ZXJmbG93OiB2aXNpYmxlOyB0ZXh0LWFsaWduOiBsZWZ0OyIgcG9pbnRlci1ldmVudHM9Im5vbmUiIHdpZHRoPSIxMDAlIiBoZWlnaHQ9IjEwMCUiIHJlcXVpcmVkRmVhdHVyZXM9Imh0dHA6Ly93d3cudzMub3JnL1RSL1NWRzExL2ZlYXR1cmUjRXh0ZW5zaWJpbGl0eSI+PGRpdiB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMTk5OS94aHRtbCIgc3R5bGU9ImRpc3BsYXk6IGZsZXg7IGFsaWduLWl0ZW1zOiB1bnNhZmUgY2VudGVyOyBqdXN0aWZ5LWNvbnRlbnQ6IHVuc2FmZSBjZW50ZXI7IHdpZHRoOiAxNThweDsgaGVpZ2h0OiAxcHg7IHBhZGRpbmctdG9wOiA4MHB4OyBtYXJnaW4tbGVmdDogMjU5cHg7Ij48ZGl2IHN0eWxlPSJib3gtc2l6aW5nOiBib3JkZXItYm94OyBmb250LXNpemU6IDA7IHRleHQtYWxpZ246IGNlbnRlcjsgY29sb3I6ICMwMDAwMDA7ICI+PGRpdiBzdHlsZT0iZGlzcGxheTogaW5saW5lLWJsb2NrOyBmb250LXNpemU6IDEycHg7IGZvbnQtZmFtaWx5OiBIZWx2ZXRpY2E7IGNvbG9yOiAjMDAwMDAwOyBsaW5lLWhlaWdodDogMS4yOyBwb2ludGVyLWV2ZW50czogYWxsOyB3aGl0ZS1zcGFjZTogbm9ybWFsOyB3b3JkLXdyYXA6IG5vcm1hbDsgIj5GUEdBPGJyIC8+PGRpdj7lsI/ns7vnu588L2Rpdj48L2Rpdj48L2Rpdj48L2Rpdj48L2ZvcmVpZ25PYmplY3Q+PHRleHQgeD0iMzM4IiB5PSI3NyIgZmlsbD0iIzAwMDAwMCIgZm9udC1mYW1pbHk9IkhlbHZldGljYSIgZm9udC1zaXplPSIxMnB4IiB0ZXh0LWFuY2hvcj0ibWlkZGxlIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyI+PHRzcGFuIHg9IjMzOCIgeT0iNzciPkZQR0E8L3RzcGFuPjx0c3BhbiB4PSIzMzgiIHk9IjkxIj7lsI/ns7vnu588L3RzcGFuPjwvdGV4dD48L3N3aXRjaD48L2c+PC9nPjwvZz48ZyBkYXRhLWNlbGwtaWQ9Im00N3FlV2IxN3ZiaWZGVno5MnFXLTMiPjxnIHRyYW5zZm9ybT0idHJhbnNsYXRlKDAuNSwwLjUpIj48cmVjdCB4PSIxMDgiIHk9IjIwMCIgd2lkdGg9IjUwIiBoZWlnaHQ9IjUwIiBmaWxsPSIjZmZmZmZmIiBzdHJva2U9IiMwMDAwMDAiIHBvaW50ZXItZXZlbnRzPSJhbGwiIHN0eWxlPSJmaWxsOiByZ2IoMjU1LCAyNTUsIDI1NSk7IHN0cm9rZTogcmdiKDAsIDAsIDApOyIvPjwvZz48Zz48Zz48c3dpdGNoPjxmb3JlaWduT2JqZWN0IHN0eWxlPSJvdmVyZmxvdzogdmlzaWJsZTsgdGV4dC1hbGlnbjogbGVmdDsiIHBvaW50ZXItZXZlbnRzPSJub25lIiB3aWR0aD0iMTAwJSIgaGVpZ2h0PSIxMDAlIiByZXF1aXJlZEZlYXR1cmVzPSJodHRwOi8vd3d3LnczLm9yZy9UUi9TVkcxMS9mZWF0dXJlI0V4dGVuc2liaWxpdHkiPjxkaXYgeG1sbnM9Imh0dHA6Ly93d3cudzMub3JnLzE5OTkveGh0bWwiIHN0eWxlPSJkaXNwbGF5OiBmbGV4OyBhbGlnbi1pdGVtczogdW5zYWZlIGNlbnRlcjsganVzdGlmeS1jb250ZW50OiB1bnNhZmUgY2VudGVyOyB3aWR0aDogNDhweDsgaGVpZ2h0OiAxcHg7IHBhZGRpbmctdG9wOiAyMjVweDsgbWFyZ2luLWxlZnQ6IDEwOXB4OyI+PGRpdiBzdHlsZT0iYm94LXNpemluZzogYm9yZGVyLWJveDsgZm9udC1zaXplOiAwOyB0ZXh0LWFsaWduOiBjZW50ZXI7IGNvbG9yOiAjMDAwMDAwOyAiPjxkaXYgc3R5bGU9ImRpc3BsYXk6IGlubGluZS1ibG9jazsgZm9udC1zaXplOiAxMnB4OyBmb250LWZhbWlseTogSGVsdmV0aWNhOyBjb2xvcjogIzAwMDAwMDsgbGluZS1oZWlnaHQ6IDEuMjsgcG9pbnRlci1ldmVudHM6IGFsbDsgd2hpdGUtc3BhY2U6IG5vcm1hbDsgd29yZC13cmFwOiBub3JtYWw7ICI+NjRNQjxkaXY+Zmxhc2g8L2Rpdj48L2Rpdj48L2Rpdj48L2Rpdj48L2ZvcmVpZ25PYmplY3Q+PHRleHQgeD0iMTMzIiB5PSIyMjIiIGZpbGw9IiMwMDAwMDAiIGZvbnQtZmFtaWx5PSJIZWx2ZXRpY2EiIGZvbnQtc2l6ZT0iMTJweCIgdGV4dC1hbmNob3I9Im1pZGRsZSIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsiPjx0c3BhbiB4PSIxMzMiIHk9IjIyMiI+NjRNQjwvdHNwYW4+PHRzcGFuIHg9IjEzMyIgeT0iMjM2Ij5mbGFzaDwvdHNwYW4+PC90ZXh0Pjwvc3dpdGNoPjwvZz48L2c+PC9nPjxnIGRhdGEtY2VsbC1pZD0ibTQ3cWVXYjE3dmJpZkZWejkycVctNCI+PGcgdHJhbnNmb3JtPSJ0cmFuc2xhdGUoMC41LDAuNSkiIGNsaXAtcGF0aD0idXJsKCNteC1sYWJlbC1nYXAtenl5MWFwKSI+PHBhdGggZD0iTSAxOTQuMzcgMzkuOTYgTCAyNTEuNjMgNDAiIGZpbGw9Im5vbmUiIHN0cm9rZT0iIzAwMDAwMCIgc3Ryb2tlLW1pdGVybGltaXQ9IjEwIiBwb2ludGVyLWV2ZW50cz0ic3Ryb2tlIiBzdHlsZT0ic3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PHBhdGggZD0iTSAxODkuMTIgMzkuOTYgTCAxOTYuMTIgMzYuNDYgTCAxOTQuMzcgMzkuOTYgTCAxOTYuMTIgNDMuNDYgWiIgZmlsbD0iIzAwMDAwMCIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJhbGwiIHN0eWxlPSJmaWxsOiByZ2IoMCwgMCwgMCk7IHN0cm9rZTogcmdiKDAsIDAsIDApOyIvPjxwYXRoIGQ9Ik0gMjU2Ljg4IDQwIEwgMjQ5Ljg4IDQzLjUgTCAyNTEuNjMgNDAgTCAyNDkuODggMzYuNSBaIiBmaWxsPSIjMDAwMDAwIiBzdHJva2U9IiMwMDAwMDAiIHN0cm9rZS1taXRlcmxpbWl0PSIxMCIgcG9pbnRlci1ldmVudHM9ImFsbCIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsgc3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PC9nPjxnIGRhdGEtY2VsbC1pZD0ibTQ3cWVXYjE3dmJpZkZWejkycVctOCI+PGc+PGc+PHN3aXRjaD48Zm9yZWlnbk9iamVjdCBzdHlsZT0ib3ZlcmZsb3c6IHZpc2libGU7IHRleHQtYWxpZ246IGxlZnQ7IiBwb2ludGVyLWV2ZW50cz0ibm9uZSIgd2lkdGg9IjEwMCUiIGhlaWdodD0iMTAwJSIgcmVxdWlyZWRGZWF0dXJlcz0iaHR0cDovL3d3dy53My5vcmcvVFIvU1ZHMTEvZmVhdHVyZSNFeHRlbnNpYmlsaXR5Ij48ZGl2IHhtbG5zPSJodHRwOi8vd3d3LnczLm9yZy8xOTk5L3hodG1sIiBzdHlsZT0iZGlzcGxheTogZmxleDsgYWxpZ24taXRlbXM6IHVuc2FmZSBjZW50ZXI7IGp1c3RpZnktY29udGVudDogdW5zYWZlIGNlbnRlcjsgd2lkdGg6IDFweDsgaGVpZ2h0OiAxcHg7IHBhZGRpbmctdG9wOiAzOXB4OyBtYXJnaW4tbGVmdDogMjI2cHg7Ij48ZGl2IHN0eWxlPSJib3gtc2l6aW5nOiBib3JkZXItYm94OyBmb250LXNpemU6IDA7IHRleHQtYWxpZ246IGNlbnRlcjsgY29sb3I6ICMwMDAwMDA7ICI+PGRpdiBzdHlsZT0iZGlzcGxheTogaW5saW5lLWJsb2NrOyBmb250LXNpemU6IDExcHg7IGZvbnQtZmFtaWx5OiBIZWx2ZXRpY2E7IGNvbG9yOiAjMDAwMDAwOyBsaW5lLWhlaWdodDogMS4yOyBwb2ludGVyLWV2ZW50czogYWxsOyB3aGl0ZS1zcGFjZTogbm93cmFwOyAiPlVBUlQ8L2Rpdj48L2Rpdj48L2Rpdj48L2ZvcmVpZ25PYmplY3Q+PHRleHQgeD0iMjI2IiB5PSI0MyIgZmlsbD0iIzAwMDAwMCIgZm9udC1mYW1pbHk9IkhlbHZldGljYSIgZm9udC1zaXplPSIxMXB4IiB0ZXh0LWFuY2hvcj0ibWlkZGxlIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyI+VUFSVDwvdGV4dD48L3N3aXRjaD48L2c+PC9nPjwvZz48L2c+PGcgZGF0YS1jZWxsLWlkPSJtNDdxZVdiMTd2YmlmRlZ6OTJxVy01Ij48ZyB0cmFuc2Zvcm09InRyYW5zbGF0ZSgwLjUsMC41KSIgY2xpcC1wYXRoPSJ1cmwoI214LWxhYmVsLWdhcC04NzN5YTUpIj48cGF0aCBkPSJNIDE5Ni4zNyA3MCBMIDI1MS42MyA3MCIgZmlsbD0ibm9uZSIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJzdHJva2UiIHN0eWxlPSJzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48cGF0aCBkPSJNIDE5MS4xMiA3MCBMIDE5OC4xMiA2Ni41IEwgMTk2LjM3IDcwIEwgMTk4LjEyIDczLjUgWiIgZmlsbD0iIzAwMDAwMCIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJhbGwiIHN0eWxlPSJmaWxsOiByZ2IoMCwgMCwgMCk7IHN0cm9rZTogcmdiKDAsIDAsIDApOyIvPjxwYXRoIGQ9Ik0gMjU2Ljg4IDcwIEwgMjQ5Ljg4IDczLjUgTCAyNTEuNjMgNzAgTCAyNDkuODggNjYuNSBaIiBmaWxsPSIjMDAwMDAwIiBzdHJva2U9IiMwMDAwMDAiIHN0cm9rZS1taXRlcmxpbWl0PSIxMCIgcG9pbnRlci1ldmVudHM9ImFsbCIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsgc3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PC9nPjxnIGRhdGEtY2VsbC1pZD0ibTQ3cWVXYjE3dmJpZkZWejkycVctOSI+PGc+PGc+PHN3aXRjaD48Zm9yZWlnbk9iamVjdCBzdHlsZT0ib3ZlcmZsb3c6IHZpc2libGU7IHRleHQtYWxpZ246IGxlZnQ7IiBwb2ludGVyLWV2ZW50cz0ibm9uZSIgd2lkdGg9IjEwMCUiIGhlaWdodD0iMTAwJSIgcmVxdWlyZWRGZWF0dXJlcz0iaHR0cDovL3d3dy53My5vcmcvVFIvU1ZHMTEvZmVhdHVyZSNFeHRlbnNpYmlsaXR5Ij48ZGl2IHhtbG5zPSJodHRwOi8vd3d3LnczLm9yZy8xOTk5L3hodG1sIiBzdHlsZT0iZGlzcGxheTogZmxleDsgYWxpZ24taXRlbXM6IHVuc2FmZSBjZW50ZXI7IGp1c3RpZnktY29udGVudDogdW5zYWZlIGNlbnRlcjsgd2lkdGg6IDFweDsgaGVpZ2h0OiAxcHg7IHBhZGRpbmctdG9wOiA2OXB4OyBtYXJnaW4tbGVmdDogMjI0cHg7Ij48ZGl2IHN0eWxlPSJib3gtc2l6aW5nOiBib3JkZXItYm94OyBmb250LXNpemU6IDA7IHRleHQtYWxpZ246IGNlbnRlcjsgY29sb3I6ICMwMDAwMDA7ICI+PGRpdiBzdHlsZT0iZGlzcGxheTogaW5saW5lLWJsb2NrOyBmb250LXNpemU6IDExcHg7IGZvbnQtZmFtaWx5OiBIZWx2ZXRpY2E7IGNvbG9yOiAjMDAwMDAwOyBsaW5lLWhlaWdodDogMS4yOyBwb2ludGVyLWV2ZW50czogYWxsOyB3aGl0ZS1zcGFjZTogbm93cmFwOyAiPlNQSTE8L2Rpdj48L2Rpdj48L2Rpdj48L2ZvcmVpZ25PYmplY3Q+PHRleHQgeD0iMjI0IiB5PSI3MiIgZmlsbD0iIzAwMDAwMCIgZm9udC1mYW1pbHk9IkhlbHZldGljYSIgZm9udC1zaXplPSIxMXB4IiB0ZXh0LWFuY2hvcj0ibWlkZGxlIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyI+U1BJMTwvdGV4dD48L3N3aXRjaD48L2c+PC9nPjwvZz48L2c+PGcgZGF0YS1jZWxsLWlkPSJtNDdxZVdiMTd2YmlmRlZ6OTJxVy02Ij48ZyB0cmFuc2Zvcm09InRyYW5zbGF0ZSgwLjUsMC41KSIgY2xpcC1wYXRoPSJ1cmwoI214LWxhYmVsLWdhcC0xOW9qeXQ1KSI+PHBhdGggZD0iTSAxOTYuMzcgMTAwIEwgMjUxLjYzIDEwMCIgZmlsbD0ibm9uZSIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJzdHJva2UiIHN0eWxlPSJzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48cGF0aCBkPSJNIDE5MS4xMiAxMDAgTCAxOTguMTIgOTYuNSBMIDE5Ni4zNyAxMDAgTCAxOTguMTIgMTAzLjUgWiIgZmlsbD0iIzAwMDAwMCIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJhbGwiIHN0eWxlPSJmaWxsOiByZ2IoMCwgMCwgMCk7IHN0cm9rZTogcmdiKDAsIDAsIDApOyIvPjxwYXRoIGQ9Ik0gMjU2Ljg4IDEwMCBMIDI0OS44OCAxMDMuNSBMIDI1MS42MyAxMDAgTCAyNDkuODggOTYuNSBaIiBmaWxsPSIjMDAwMDAwIiBzdHJva2U9IiMwMDAwMDAiIHN0cm9rZS1taXRlcmxpbWl0PSIxMCIgcG9pbnRlci1ldmVudHM9ImFsbCIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsgc3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PC9nPjxnIGRhdGEtY2VsbC1pZD0ibTQ3cWVXYjE3dmJpZkZWejkycVctMTAiPjxnPjxnPjxzd2l0Y2g+PGZvcmVpZ25PYmplY3Qgc3R5bGU9Im92ZXJmbG93OiB2aXNpYmxlOyB0ZXh0LWFsaWduOiBsZWZ0OyIgcG9pbnRlci1ldmVudHM9Im5vbmUiIHdpZHRoPSIxMDAlIiBoZWlnaHQ9IjEwMCUiIHJlcXVpcmVkRmVhdHVyZXM9Imh0dHA6Ly93d3cudzMub3JnL1RSL1NWRzExL2ZlYXR1cmUjRXh0ZW5zaWJpbGl0eSI+PGRpdiB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMTk5OS94aHRtbCIgc3R5bGU9ImRpc3BsYXk6IGZsZXg7IGFsaWduLWl0ZW1zOiB1bnNhZmUgY2VudGVyOyBqdXN0aWZ5LWNvbnRlbnQ6IHVuc2FmZSBjZW50ZXI7IHdpZHRoOiAxcHg7IGhlaWdodDogMXB4OyBwYWRkaW5nLXRvcDogOTlweDsgbWFyZ2luLWxlZnQ6IDIyNHB4OyI+PGRpdiBzdHlsZT0iYm94LXNpemluZzogYm9yZGVyLWJveDsgZm9udC1zaXplOiAwOyB0ZXh0LWFsaWduOiBjZW50ZXI7IGNvbG9yOiAjMDAwMDAwOyAiPjxkaXYgc3R5bGU9ImRpc3BsYXk6IGlubGluZS1ibG9jazsgZm9udC1zaXplOiAxMXB4OyBmb250LWZhbWlseTogSGVsdmV0aWNhOyBjb2xvcjogIzAwMDAwMDsgbGluZS1oZWlnaHQ6IDEuMjsgcG9pbnRlci1ldmVudHM6IGFsbDsgd2hpdGUtc3BhY2U6IG5vd3JhcDsgIj5TUEkyPC9kaXY+PC9kaXY+PC9kaXY+PC9mb3JlaWduT2JqZWN0Pjx0ZXh0IHg9IjIyNCIgeT0iMTAyIiBmaWxsPSIjMDAwMDAwIiBmb250LWZhbWlseT0iSGVsdmV0aWNhIiBmb250LXNpemU9IjExcHgiIHRleHQtYW5jaG9yPSJtaWRkbGUiIHN0eWxlPSJmaWxsOiByZ2IoMCwgMCwgMCk7Ij5TUEkyPC90ZXh0Pjwvc3dpdGNoPjwvZz48L2c+PC9nPjwvZz48ZyBkYXRhLWNlbGwtaWQ9Im00N3FlV2IxN3ZiaWZGVno5MnFXLTciPjxnIHRyYW5zZm9ybT0idHJhbnNsYXRlKDAuNSwwLjUpIiBjbGlwLXBhdGg9InVybCgjbXgtbGFiZWwtZ2FwLXdvejk3eCkiPjxwYXRoIGQ9Ik0gMTk0LjM3IDEzMCBMIDI0OS42MyAxMzAiIGZpbGw9Im5vbmUiIHN0cm9rZT0iIzAwMDAwMCIgc3Ryb2tlLW1pdGVybGltaXQ9IjEwIiBwb2ludGVyLWV2ZW50cz0ic3Ryb2tlIiBzdHlsZT0ic3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PHBhdGggZD0iTSAxODkuMTIgMTMwIEwgMTk2LjEyIDEyNi41IEwgMTk0LjM3IDEzMCBMIDE5Ni4xMiAxMzMuNSBaIiBmaWxsPSIjMDAwMDAwIiBzdHJva2U9IiMwMDAwMDAiIHN0cm9rZS1taXRlcmxpbWl0PSIxMCIgcG9pbnRlci1ldmVudHM9ImFsbCIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsgc3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PHBhdGggZD0iTSAyNTQuODggMTMwIEwgMjQ3Ljg4IDEzMy41IEwgMjQ5LjYzIDEzMCBMIDI0Ny44OCAxMjYuNSBaIiBmaWxsPSIjMDAwMDAwIiBzdHJva2U9IiMwMDAwMDAiIHN0cm9rZS1taXRlcmxpbWl0PSIxMCIgcG9pbnRlci1ldmVudHM9ImFsbCIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsgc3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PC9nPjxnIGRhdGEtY2VsbC1pZD0ibTQ3cWVXYjE3dmJpZkZWejkycVctMTEiPjxnPjxnPjxzd2l0Y2g+PGZvcmVpZ25PYmplY3Qgc3R5bGU9Im92ZXJmbG93OiB2aXNpYmxlOyB0ZXh0LWFsaWduOiBsZWZ0OyIgcG9pbnRlci1ldmVudHM9Im5vbmUiIHdpZHRoPSIxMDAlIiBoZWlnaHQ9IjEwMCUiIHJlcXVpcmVkRmVhdHVyZXM9Imh0dHA6Ly93d3cudzMub3JnL1RSL1NWRzExL2ZlYXR1cmUjRXh0ZW5zaWJpbGl0eSI+PGRpdiB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMTk5OS94aHRtbCIgc3R5bGU9ImRpc3BsYXk6IGZsZXg7IGFsaWduLWl0ZW1zOiB1bnNhZmUgY2VudGVyOyBqdXN0aWZ5LWNvbnRlbnQ6IHVuc2FmZSBjZW50ZXI7IHdpZHRoOiAxcHg7IGhlaWdodDogMXB4OyBwYWRkaW5nLXRvcDogMTMxcHg7IG1hcmdpbi1sZWZ0OiAyMjRweDsiPjxkaXYgc3R5bGU9ImJveC1zaXppbmc6IGJvcmRlci1ib3g7IGZvbnQtc2l6ZTogMDsgdGV4dC1hbGlnbjogY2VudGVyOyBjb2xvcjogIzAwMDAwMDsgIj48ZGl2IHN0eWxlPSJkaXNwbGF5OiBpbmxpbmUtYmxvY2s7IGZvbnQtc2l6ZTogMTFweDsgZm9udC1mYW1pbHk6IEhlbHZldGljYTsgY29sb3I6ICMwMDAwMDA7IGxpbmUtaGVpZ2h0OiAxLjI7IHBvaW50ZXItZXZlbnRzOiBhbGw7IHdoaXRlLXNwYWNlOiBub3dyYXA7ICI+UlNUPC9kaXY+PC9kaXY+PC9kaXY+PC9mb3JlaWduT2JqZWN0Pjx0ZXh0IHg9IjIyNCIgeT0iMTM0IiBmaWxsPSIjMDAwMDAwIiBmb250LWZhbWlseT0iSGVsdmV0aWNhIiBmb250LXNpemU9IjExcHgiIHRleHQtYW5jaG9yPSJtaWRkbGUiIHN0eWxlPSJmaWxsOiByZ2IoMCwgMCwgMCk7Ij5SU1Q8L3RleHQ+PC9zd2l0Y2g+PC9nPjwvZz48L2c+PC9nPjxnIGRhdGEtY2VsbC1pZD0ibTQ3cWVXYjE3dmJpZkZWejkycVctMTIiPjxnIHRyYW5zZm9ybT0idHJhbnNsYXRlKDAuNSwwLjUpIiBjbGlwLXBhdGg9InVybCgjbXgtbGFiZWwtZ2FwLTEwYXV1NWopIj48cGF0aCBkPSJNIDE0LjM3IDYwIEwgNzEuNjMgNjAiIGZpbGw9Im5vbmUiIHN0cm9rZT0iIzAwMDAwMCIgc3Ryb2tlLW1pdGVybGltaXQ9IjEwIiBwb2ludGVyLWV2ZW50cz0ic3Ryb2tlIiBzdHlsZT0ic3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PHBhdGggZD0iTSA5LjEyIDYwIEwgMTYuMTIgNTYuNSBMIDE0LjM3IDYwIEwgMTYuMTIgNjMuNSBaIiBmaWxsPSIjMDAwMDAwIiBzdHJva2U9IiMwMDAwMDAiIHN0cm9rZS1taXRlcmxpbWl0PSIxMCIgcG9pbnRlci1ldmVudHM9ImFsbCIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsgc3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PHBhdGggZD0iTSA3Ni44OCA2MCBMIDY5Ljg4IDYzLjUgTCA3MS42MyA2MCBMIDY5Ljg4IDU2LjUgWiIgZmlsbD0iIzAwMDAwMCIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJhbGwiIHN0eWxlPSJmaWxsOiByZ2IoMCwgMCwgMCk7IHN0cm9rZTogcmdiKDAsIDAsIDApOyIvPjwvZz48ZyBkYXRhLWNlbGwtaWQ9Im00N3FlV2IxN3ZiaWZGVno5MnFXLTE0Ij48Zz48Zz48c3dpdGNoPjxmb3JlaWduT2JqZWN0IHN0eWxlPSJvdmVyZmxvdzogdmlzaWJsZTsgdGV4dC1hbGlnbjogbGVmdDsiIHBvaW50ZXItZXZlbnRzPSJub25lIiB3aWR0aD0iMTAwJSIgaGVpZ2h0PSIxMDAlIiByZXF1aXJlZEZlYXR1cmVzPSJodHRwOi8vd3d3LnczLm9yZy9UUi9TVkcxMS9mZWF0dXJlI0V4dGVuc2liaWxpdHkiPjxkaXYgeG1sbnM9Imh0dHA6Ly93d3cudzMub3JnLzE5OTkveGh0bWwiIHN0eWxlPSJkaXNwbGF5OiBmbGV4OyBhbGlnbi1pdGVtczogdW5zYWZlIGNlbnRlcjsganVzdGlmeS1jb250ZW50OiB1bnNhZmUgY2VudGVyOyB3aWR0aDogMXB4OyBoZWlnaHQ6IDFweDsgcGFkZGluZy10b3A6IDYxcHg7IG1hcmdpbi1sZWZ0OiA0M3B4OyI+PGRpdiBzdHlsZT0iYm94LXNpemluZzogYm9yZGVyLWJveDsgZm9udC1zaXplOiAwOyB0ZXh0LWFsaWduOiBjZW50ZXI7IGNvbG9yOiAjMDAwMDAwOyAiPjxkaXYgc3R5bGU9ImRpc3BsYXk6IGlubGluZS1ibG9jazsgZm9udC1zaXplOiAxMXB4OyBmb250LWZhbWlseTogSGVsdmV0aWNhOyBjb2xvcjogIzAwMDAwMDsgbGluZS1oZWlnaHQ6IDEuMjsgcG9pbnRlci1ldmVudHM6IGFsbDsgd2hpdGUtc3BhY2U6IG5vd3JhcDsgIj5VQVJUPC9kaXY+PC9kaXY+PC9kaXY+PC9mb3JlaWduT2JqZWN0Pjx0ZXh0IHg9IjQzIiB5PSI2NCIgZmlsbD0iIzAwMDAwMCIgZm9udC1mYW1pbHk9IkhlbHZldGljYSIgZm9udC1zaXplPSIxMXB4IiB0ZXh0LWFuY2hvcj0ibWlkZGxlIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyI+VUFSVDwvdGV4dD48L3N3aXRjaD48L2c+PC9nPjwvZz48L2c+PGcgZGF0YS1jZWxsLWlkPSJtNDdxZVdiMTd2YmlmRlZ6OTJxVy0xMyI+PGcgdHJhbnNmb3JtPSJ0cmFuc2xhdGUoMC41LDAuNSkiIGNsaXAtcGF0aD0idXJsKCNteC1sYWJlbC1nYXAtdnB0dzBqKSI+PHBhdGggZD0iTSAxNC4zNyAxMTAgTCA3MS42MyAxMTAiIGZpbGw9Im5vbmUiIHN0cm9rZT0iIzAwMDAwMCIgc3Ryb2tlLW1pdGVybGltaXQ9IjEwIiBwb2ludGVyLWV2ZW50cz0ic3Ryb2tlIiBzdHlsZT0ic3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PHBhdGggZD0iTSA5LjEyIDExMCBMIDE2LjEyIDEwNi41IEwgMTQuMzcgMTEwIEwgMTYuMTIgMTEzLjUgWiIgZmlsbD0iIzAwMDAwMCIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJhbGwiIHN0eWxlPSJmaWxsOiByZ2IoMCwgMCwgMCk7IHN0cm9rZTogcmdiKDAsIDAsIDApOyIvPjxwYXRoIGQ9Ik0gNzYuODggMTEwIEwgNjkuODggMTEzLjUgTCA3MS42MyAxMTAgTCA2OS44OCAxMDYuNSBaIiBmaWxsPSIjMDAwMDAwIiBzdHJva2U9IiMwMDAwMDAiIHN0cm9rZS1taXRlcmxpbWl0PSIxMCIgcG9pbnRlci1ldmVudHM9ImFsbCIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsgc3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PC9nPjxnIGRhdGEtY2VsbC1pZD0ibTQ3cWVXYjE3dmJpZkZWejkycVctMTUiPjxnPjxnPjxzd2l0Y2g+PGZvcmVpZ25PYmplY3Qgc3R5bGU9Im92ZXJmbG93OiB2aXNpYmxlOyB0ZXh0LWFsaWduOiBsZWZ0OyIgcG9pbnRlci1ldmVudHM9Im5vbmUiIHdpZHRoPSIxMDAlIiBoZWlnaHQ9IjEwMCUiIHJlcXVpcmVkRmVhdHVyZXM9Imh0dHA6Ly93d3cudzMub3JnL1RSL1NWRzExL2ZlYXR1cmUjRXh0ZW5zaWJpbGl0eSI+PGRpdiB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMTk5OS94aHRtbCIgc3R5bGU9ImRpc3BsYXk6IGZsZXg7IGFsaWduLWl0ZW1zOiB1bnNhZmUgY2VudGVyOyBqdXN0aWZ5LWNvbnRlbnQ6IHVuc2FmZSBjZW50ZXI7IHdpZHRoOiAxcHg7IGhlaWdodDogMXB4OyBwYWRkaW5nLXRvcDogMTExcHg7IG1hcmdpbi1sZWZ0OiA0MnB4OyI+PGRpdiBzdHlsZT0iYm94LXNpemluZzogYm9yZGVyLWJveDsgZm9udC1zaXplOiAwOyB0ZXh0LWFsaWduOiBjZW50ZXI7IGNvbG9yOiAjMDAwMDAwOyAiPjxkaXYgc3R5bGU9ImRpc3BsYXk6IGlubGluZS1ibG9jazsgZm9udC1zaXplOiAxMXB4OyBmb250LWZhbWlseTogSGVsdmV0aWNhOyBjb2xvcjogIzAwMDAwMDsgbGluZS1oZWlnaHQ6IDEuMjsgcG9pbnRlci1ldmVudHM6IGFsbDsgd2hpdGUtc3BhY2U6IG5vd3JhcDsgIj5KVEFHPC9kaXY+PC9kaXY+PC9kaXY+PC9mb3JlaWduT2JqZWN0Pjx0ZXh0IHg9IjQyIiB5PSIxMTQiIGZpbGw9IiMwMDAwMDAiIGZvbnQtZmFtaWx5PSJIZWx2ZXRpY2EiIGZvbnQtc2l6ZT0iMTFweCIgdGV4dC1hbmNob3I9Im1pZGRsZSIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsiPkpUQUc8L3RleHQ+PC9zd2l0Y2g+PC9nPjwvZz48L2c+PC9nPjxnIGRhdGEtY2VsbC1pZD0ibTQ3cWVXYjE3dmJpZkZWejkycVctMTYiPjxnIHRyYW5zZm9ybT0idHJhbnNsYXRlKDAuNSwwLjUpIiBjbGlwLXBhdGg9InVybCgjbXgtbGFiZWwtZ2FwLTEwaTlxamgpIj48cGF0aCBkPSJNIDEzMi41IDE4OC42MyBMIDEzMi41IDE0MS4zNyIgZmlsbD0ibm9uZSIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJzdHJva2UiIHN0eWxlPSJzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48cGF0aCBkPSJNIDEzMi41IDE5My44OCBMIDEyOSAxODYuODggTCAxMzIuNSAxODguNjMgTCAxMzYgMTg2Ljg4IFoiIGZpbGw9IiMwMDAwMDAiIHN0cm9rZT0iIzAwMDAwMCIgc3Ryb2tlLW1pdGVybGltaXQ9IjEwIiBwb2ludGVyLWV2ZW50cz0iYWxsIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyBzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48cGF0aCBkPSJNIDEzMi41IDEzNi4xMiBMIDEzNiAxNDMuMTIgTCAxMzIuNSAxNDEuMzcgTCAxMjkgMTQzLjEyIFoiIGZpbGw9IiMwMDAwMDAiIHN0cm9rZT0iIzAwMDAwMCIgc3Ryb2tlLW1pdGVybGltaXQ9IjEwIiBwb2ludGVyLWV2ZW50cz0iYWxsIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyBzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48L2c+PGcgZGF0YS1jZWxsLWlkPSJtNDdxZVdiMTd2YmlmRlZ6OTJxVy0xOCI+PGc+PGc+PHN3aXRjaD48Zm9yZWlnbk9iamVjdCBzdHlsZT0ib3ZlcmZsb3c6IHZpc2libGU7IHRleHQtYWxpZ246IGxlZnQ7IiBwb2ludGVyLWV2ZW50cz0ibm9uZSIgd2lkdGg9IjEwMCUiIGhlaWdodD0iMTAwJSIgcmVxdWlyZWRGZWF0dXJlcz0iaHR0cDovL3d3dy53My5vcmcvVFIvU1ZHMTEvZmVhdHVyZSNFeHRlbnNpYmlsaXR5Ij48ZGl2IHhtbG5zPSJodHRwOi8vd3d3LnczLm9yZy8xOTk5L3hodG1sIiBzdHlsZT0iZGlzcGxheTogZmxleDsgYWxpZ24taXRlbXM6IHVuc2FmZSBjZW50ZXI7IGp1c3RpZnktY29udGVudDogdW5zYWZlIGNlbnRlcjsgd2lkdGg6IDFweDsgaGVpZ2h0OiAxcHg7IHBhZGRpbmctdG9wOiAxNjNweDsgbWFyZ2luLWxlZnQ6IDEzMnB4OyI+PGRpdiBzdHlsZT0iYm94LXNpemluZzogYm9yZGVyLWJveDsgZm9udC1zaXplOiAwOyB0ZXh0LWFsaWduOiBjZW50ZXI7IGNvbG9yOiAjMDAwMDAwOyAiPjxkaXYgc3R5bGU9ImRpc3BsYXk6IGlubGluZS1ibG9jazsgZm9udC1zaXplOiAxMXB4OyBmb250LWZhbWlseTogSGVsdmV0aWNhOyBjb2xvcjogIzAwMDAwMDsgbGluZS1oZWlnaHQ6IDEuMjsgcG9pbnRlci1ldmVudHM6IGFsbDsgd2hpdGUtc3BhY2U6IG5vd3JhcDsgIj5TUEk1PC9kaXY+PC9kaXY+PC9kaXY+PC9mb3JlaWduT2JqZWN0Pjx0ZXh0IHg9IjEzMiIgeT0iMTY2IiBmaWxsPSIjMDAwMDAwIiBmb250LWZhbWlseT0iSGVsdmV0aWNhIiBmb250LXNpemU9IjExcHgiIHRleHQtYW5jaG9yPSJtaWRkbGUiIHN0eWxlPSJmaWxsOiByZ2IoMCwgMCwgMCk7Ij5TUEk1PC90ZXh0Pjwvc3dpdGNoPjwvZz48L2c+PC9nPjwvZz48ZyBkYXRhLWNlbGwtaWQ9Im00N3FlV2IxN3ZiaWZGVno5MnFXLTE5Ij48ZyB0cmFuc2Zvcm09InRyYW5zbGF0ZSgwLjUsMC41KSIgY2xpcC1wYXRoPSJ1cmwoI214LWxhYmVsLWdhcC10djc3bnApIj48cGF0aCBkPSJNIDQyNC4zNyA0NiBMIDQ4MS42MyA0NiIgZmlsbD0ibm9uZSIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJzdHJva2UiIHN0eWxlPSJzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48cGF0aCBkPSJNIDQxOS4xMiA0NiBMIDQyNi4xMiA0Mi41IEwgNDI0LjM3IDQ2IEwgNDI2LjEyIDQ5LjUgWiIgZmlsbD0iIzAwMDAwMCIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJhbGwiIHN0eWxlPSJmaWxsOiByZ2IoMCwgMCwgMCk7IHN0cm9rZTogcmdiKDAsIDAsIDApOyIvPjxwYXRoIGQ9Ik0gNDg2Ljg4IDQ2IEwgNDc5Ljg4IDQ5LjUgTCA0ODEuNjMgNDYgTCA0NzkuODggNDIuNSBaIiBmaWxsPSIjMDAwMDAwIiBzdHJva2U9IiMwMDAwMDAiIHN0cm9rZS1taXRlcmxpbWl0PSIxMCIgcG9pbnRlci1ldmVudHM9ImFsbCIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsgc3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PC9nPjxnIGRhdGEtY2VsbC1pZD0ibTQ3cWVXYjE3dmJpZkZWejkycVctMjAiPjxnPjxnPjxzd2l0Y2g+PGZvcmVpZ25PYmplY3Qgc3R5bGU9Im92ZXJmbG93OiB2aXNpYmxlOyB0ZXh0LWFsaWduOiBsZWZ0OyIgcG9pbnRlci1ldmVudHM9Im5vbmUiIHdpZHRoPSIxMDAlIiBoZWlnaHQ9IjEwMCUiIHJlcXVpcmVkRmVhdHVyZXM9Imh0dHA6Ly93d3cudzMub3JnL1RSL1NWRzExL2ZlYXR1cmUjRXh0ZW5zaWJpbGl0eSI+PGRpdiB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMTk5OS94aHRtbCIgc3R5bGU9ImRpc3BsYXk6IGZsZXg7IGFsaWduLWl0ZW1zOiB1bnNhZmUgY2VudGVyOyBqdXN0aWZ5LWNvbnRlbnQ6IHVuc2FmZSBjZW50ZXI7IHdpZHRoOiAxcHg7IGhlaWdodDogMXB4OyBwYWRkaW5nLXRvcDogNDZweDsgbWFyZ2luLWxlZnQ6IDQ1M3B4OyI+PGRpdiBzdHlsZT0iYm94LXNpemluZzogYm9yZGVyLWJveDsgZm9udC1zaXplOiAwOyB0ZXh0LWFsaWduOiBjZW50ZXI7IGNvbG9yOiAjMDAwMDAwOyAiPjxkaXYgc3R5bGU9ImRpc3BsYXk6IGlubGluZS1ibG9jazsgZm9udC1zaXplOiAxMXB4OyBmb250LWZhbWlseTogSGVsdmV0aWNhOyBjb2xvcjogIzAwMDAwMDsgbGluZS1oZWlnaHQ6IDEuMjsgcG9pbnRlci1ldmVudHM6IGFsbDsgd2hpdGUtc3BhY2U6IG5vd3JhcDsgIj5DQU48L2Rpdj48L2Rpdj48L2Rpdj48L2ZvcmVpZ25PYmplY3Q+PHRleHQgeD0iNDUzIiB5PSI0OSIgZmlsbD0iIzAwMDAwMCIgZm9udC1mYW1pbHk9IkhlbHZldGljYSIgZm9udC1zaXplPSIxMXB4IiB0ZXh0LWFuY2hvcj0ibWlkZGxlIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyI+Q0FOPC90ZXh0Pjwvc3dpdGNoPjwvZz48L2c+PC9nPjwvZz48ZyBkYXRhLWNlbGwtaWQ9Im00N3FlV2IxN3ZiaWZGVno5MnFXLTIxIj48ZyB0cmFuc2Zvcm09InRyYW5zbGF0ZSgwLjUsMC41KSIgY2xpcC1wYXRoPSJ1cmwoI214LWxhYmVsLWdhcC0xbzd1dHNoKSI+PHBhdGggZD0iTSA0MjQuMzcgNzkuNSBMIDQ4MS42MyA3OS41IiBmaWxsPSJub25lIiBzdHJva2U9IiMwMDAwMDAiIHN0cm9rZS1taXRlcmxpbWl0PSIxMCIgcG9pbnRlci1ldmVudHM9InN0cm9rZSIgc3R5bGU9InN0cm9rZTogcmdiKDAsIDAsIDApOyIvPjxwYXRoIGQ9Ik0gNDE5LjEyIDc5LjUgTCA0MjYuMTIgNzYgTCA0MjQuMzcgNzkuNSBMIDQyNi4xMiA4MyBaIiBmaWxsPSIjMDAwMDAwIiBzdHJva2U9IiMwMDAwMDAiIHN0cm9rZS1taXRlcmxpbWl0PSIxMCIgcG9pbnRlci1ldmVudHM9ImFsbCIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsgc3Ryb2tlOiByZ2IoMCwgMCwgMCk7Ii8+PHBhdGggZD0iTSA0ODYuODggNzkuNSBMIDQ3OS44OCA4MyBMIDQ4MS42MyA3OS41IEwgNDc5Ljg4IDc2IFoiIGZpbGw9IiMwMDAwMDAiIHN0cm9rZT0iIzAwMDAwMCIgc3Ryb2tlLW1pdGVybGltaXQ9IjEwIiBwb2ludGVyLWV2ZW50cz0iYWxsIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyBzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48L2c+PGcgZGF0YS1jZWxsLWlkPSJtNDdxZVdiMTd2YmlmRlZ6OTJxVy0yMiI+PGc+PGc+PHN3aXRjaD48Zm9yZWlnbk9iamVjdCBzdHlsZT0ib3ZlcmZsb3c6IHZpc2libGU7IHRleHQtYWxpZ246IGxlZnQ7IiBwb2ludGVyLWV2ZW50cz0ibm9uZSIgd2lkdGg9IjEwMCUiIGhlaWdodD0iMTAwJSIgcmVxdWlyZWRGZWF0dXJlcz0iaHR0cDovL3d3dy53My5vcmcvVFIvU1ZHMTEvZmVhdHVyZSNFeHRlbnNpYmlsaXR5Ij48ZGl2IHhtbG5zPSJodHRwOi8vd3d3LnczLm9yZy8xOTk5L3hodG1sIiBzdHlsZT0iZGlzcGxheTogZmxleDsgYWxpZ24taXRlbXM6IHVuc2FmZSBjZW50ZXI7IGp1c3RpZnktY29udGVudDogdW5zYWZlIGNlbnRlcjsgd2lkdGg6IDFweDsgaGVpZ2h0OiAxcHg7IHBhZGRpbmctdG9wOiA3OXB4OyBtYXJnaW4tbGVmdDogNDU1cHg7Ij48ZGl2IHN0eWxlPSJib3gtc2l6aW5nOiBib3JkZXItYm94OyBmb250LXNpemU6IDA7IHRleHQtYWxpZ246IGNlbnRlcjsgY29sb3I6ICMwMDAwMDA7ICI+PGRpdiBzdHlsZT0iZGlzcGxheTogaW5saW5lLWJsb2NrOyBmb250LXNpemU6IDExcHg7IGZvbnQtZmFtaWx5OiBIZWx2ZXRpY2E7IGNvbG9yOiAjMDAwMDAwOyBsaW5lLWhlaWdodDogMS4yOyBwb2ludGVyLWV2ZW50czogYWxsOyB3aGl0ZS1zcGFjZTogbm93cmFwOyAiPlJTNDIyPC9kaXY+PC9kaXY+PC9kaXY+PC9mb3JlaWduT2JqZWN0Pjx0ZXh0IHg9IjQ1NSIgeT0iODIiIGZpbGw9IiMwMDAwMDAiIGZvbnQtZmFtaWx5PSJIZWx2ZXRpY2EiIGZvbnQtc2l6ZT0iMTFweCIgdGV4dC1hbmNob3I9Im1pZGRsZSIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsiPlJTNDIyPC90ZXh0Pjwvc3dpdGNoPjwvZz48L2c+PC9nPjwvZz48ZyBkYXRhLWNlbGwtaWQ9Im00N3FlV2IxN3ZiaWZGVno5MnFXLTIzIj48ZyB0cmFuc2Zvcm09InRyYW5zbGF0ZSgwLjUsMC41KSIgY2xpcC1wYXRoPSJ1cmwoI214LWxhYmVsLWdhcC0xdGN6dDVuKSI+PHBhdGggZD0iTSA0MjQuMzcgMTEyIEwgNDgxLjYzIDExMiIgZmlsbD0ibm9uZSIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJzdHJva2UiIHN0eWxlPSJzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48cGF0aCBkPSJNIDQxOS4xMiAxMTIgTCA0MjYuMTIgMTA4LjUgTCA0MjQuMzcgMTEyIEwgNDI2LjEyIDExNS41IFoiIGZpbGw9IiMwMDAwMDAiIHN0cm9rZT0iIzAwMDAwMCIgc3Ryb2tlLW1pdGVybGltaXQ9IjEwIiBwb2ludGVyLWV2ZW50cz0iYWxsIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyBzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48cGF0aCBkPSJNIDQ4Ni44OCAxMTIgTCA0NzkuODggMTE1LjUgTCA0ODEuNjMgMTEyIEwgNDc5Ljg4IDEwOC41IFoiIGZpbGw9IiMwMDAwMDAiIHN0cm9rZT0iIzAwMDAwMCIgc3Ryb2tlLW1pdGVybGltaXQ9IjEwIiBwb2ludGVyLWV2ZW50cz0iYWxsIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyBzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48L2c+PGcgZGF0YS1jZWxsLWlkPSJtNDdxZVdiMTd2YmlmRlZ6OTJxVy0yNCI+PGc+PGc+PHN3aXRjaD48Zm9yZWlnbk9iamVjdCBzdHlsZT0ib3ZlcmZsb3c6IHZpc2libGU7IHRleHQtYWxpZ246IGxlZnQ7IiBwb2ludGVyLWV2ZW50cz0ibm9uZSIgd2lkdGg9IjEwMCUiIGhlaWdodD0iMTAwJSIgcmVxdWlyZWRGZWF0dXJlcz0iaHR0cDovL3d3dy53My5vcmcvVFIvU1ZHMTEvZmVhdHVyZSNFeHRlbnNpYmlsaXR5Ij48ZGl2IHhtbG5zPSJodHRwOi8vd3d3LnczLm9yZy8xOTk5L3hodG1sIiBzdHlsZT0iZGlzcGxheTogZmxleDsgYWxpZ24taXRlbXM6IHVuc2FmZSBjZW50ZXI7IGp1c3RpZnktY29udGVudDogdW5zYWZlIGNlbnRlcjsgd2lkdGg6IDFweDsgaGVpZ2h0OiAxcHg7IHBhZGRpbmctdG9wOiAxMTJweDsgbWFyZ2luLWxlZnQ6IDQ1MXB4OyI+PGRpdiBzdHlsZT0iYm94LXNpemluZzogYm9yZGVyLWJveDsgZm9udC1zaXplOiAwOyB0ZXh0LWFsaWduOiBjZW50ZXI7IGNvbG9yOiAjMDAwMDAwOyAiPjxkaXYgc3R5bGU9ImRpc3BsYXk6IGlubGluZS1ibG9jazsgZm9udC1zaXplOiAxMXB4OyBmb250LWZhbWlseTogSGVsdmV0aWNhOyBjb2xvcjogIzAwMDAwMDsgbGluZS1oZWlnaHQ6IDEuMjsgcG9pbnRlci1ldmVudHM6IGFsbDsgd2hpdGUtc3BhY2U6IG5vd3JhcDsgIj5QUFM8L2Rpdj48L2Rpdj48L2Rpdj48L2ZvcmVpZ25PYmplY3Q+PHRleHQgeD0iNDUxIiB5PSIxMTUiIGZpbGw9IiMwMDAwMDAiIGZvbnQtZmFtaWx5PSJIZWx2ZXRpY2EiIGZvbnQtc2l6ZT0iMTFweCIgdGV4dC1hbmNob3I9Im1pZGRsZSIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsiPlBQUzwvdGV4dD48L3N3aXRjaD48L2c+PC9nPjwvZz48L2c+PGcgZGF0YS1jZWxsLWlkPSJtNDdxZVdiMTd2YmlmRlZ6OTJxVy0yNiI+PGcgdHJhbnNmb3JtPSJ0cmFuc2xhdGUoMC41LDAuNSkiIGNsaXAtcGF0aD0idXJsKCNteC1sYWJlbC1nYXAtZzV5azdwKSI+PHBhdGggZD0iTSA0MjQuMzcgMTQwIEwgNDgxLjYzIDE0MCIgZmlsbD0ibm9uZSIgc3Ryb2tlPSIjMDAwMDAwIiBzdHJva2UtbWl0ZXJsaW1pdD0iMTAiIHBvaW50ZXItZXZlbnRzPSJzdHJva2UiIHN0eWxlPSJzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48cGF0aCBkPSJNIDQxOS4xMiAxNDAgTCA0MjYuMTIgMTM2LjUgTCA0MjQuMzcgMTQwIEwgNDI2LjEyIDE0My41IFoiIGZpbGw9IiMwMDAwMDAiIHN0cm9rZT0iIzAwMDAwMCIgc3Ryb2tlLW1pdGVybGltaXQ9IjEwIiBwb2ludGVyLWV2ZW50cz0iYWxsIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyBzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48cGF0aCBkPSJNIDQ4Ni44OCAxNDAgTCA0NzkuODggMTQzLjUgTCA0ODEuNjMgMTQwIEwgNDc5Ljg4IDEzNi41IFoiIGZpbGw9IiMwMDAwMDAiIHN0cm9rZT0iIzAwMDAwMCIgc3Ryb2tlLW1pdGVybGltaXQ9IjEwIiBwb2ludGVyLWV2ZW50cz0iYWxsIiBzdHlsZT0iZmlsbDogcmdiKDAsIDAsIDApOyBzdHJva2U6IHJnYigwLCAwLCAwKTsiLz48L2c+PGcgZGF0YS1jZWxsLWlkPSJtNDdxZVdiMTd2YmlmRlZ6OTJxVy0yNyI+PGc+PGc+PHN3aXRjaD48Zm9yZWlnbk9iamVjdCBzdHlsZT0ib3ZlcmZsb3c6IHZpc2libGU7IHRleHQtYWxpZ246IGxlZnQ7IiBwb2ludGVyLWV2ZW50cz0ibm9uZSIgd2lkdGg9IjEwMCUiIGhlaWdodD0iMTAwJSIgcmVxdWlyZWRGZWF0dXJlcz0iaHR0cDovL3d3dy53My5vcmcvVFIvU1ZHMTEvZmVhdHVyZSNFeHRlbnNpYmlsaXR5Ij48ZGl2IHhtbG5zPSJodHRwOi8vd3d3LnczLm9yZy8xOTk5L3hodG1sIiBzdHlsZT0iZGlzcGxheTogZmxleDsgYWxpZ24taXRlbXM6IHVuc2FmZSBjZW50ZXI7IGp1c3RpZnktY29udGVudDogdW5zYWZlIGNlbnRlcjsgd2lkdGg6IDFweDsgaGVpZ2h0OiAxcHg7IHBhZGRpbmctdG9wOiAxMzlweDsgbWFyZ2luLWxlZnQ6IDQ1M3B4OyI+PGRpdiBzdHlsZT0iYm94LXNpemluZzogYm9yZGVyLWJveDsgZm9udC1zaXplOiAwOyB0ZXh0LWFsaWduOiBjZW50ZXI7IGNvbG9yOiAjMDAwMDAwOyAiPjxkaXYgc3R5bGU9ImRpc3BsYXk6IGlubGluZS1ibG9jazsgZm9udC1zaXplOiAxMXB4OyBmb250LWZhbWlseTogSGVsdmV0aWNhOyBjb2xvcjogIzAwMDAwMDsgbGluZS1oZWlnaHQ6IDEuMjsgcG9pbnRlci1ldmVudHM6IGFsbDsgd2hpdGUtc3BhY2U6IG5vd3JhcDsgIj7lhYnlj6M8L2Rpdj48L2Rpdj48L2Rpdj48L2ZvcmVpZ25PYmplY3Q+PHRleHQgeD0iNDUzIiB5PSIxNDIiIGZpbGw9IiMwMDAwMDAiIGZvbnQtZmFtaWx5PSJIZWx2ZXRpY2EiIGZvbnQtc2l6ZT0iMTFweCIgdGV4dC1hbmNob3I9Im1pZGRsZSIgc3R5bGU9ImZpbGw6IHJnYigwLCAwLCAwKTsiPuWFieWPozwvdGV4dD48L3N3aXRjaD48L2c+PC9nPjwvZz48L2c+PC9nPjwvZz48L2c+PHN3aXRjaD48ZyByZXF1aXJlZEZlYXR1cmVzPSJodHRwOi8vd3d3LnczLm9yZy9UUi9TVkcxMS9mZWF0dXJlI0V4dGVuc2liaWxpdHkiLz48YSB0cmFuc2Zvcm09InRyYW5zbGF0ZSgwLC01KSIgeGxpbms6aHJlZj0iaHR0cHM6Ly93d3cuZHJhd2lvLmNvbS9kb2MvZmFxL3N2Zy1leHBvcnQtdGV4dC1wcm9ibGVtcyIgdGFyZ2V0PSJfYmxhbmsiPjx0ZXh0IHRleHQtYW5jaG9yPSJtaWRkbGUiIGZvbnQtc2l6ZT0iMTBweCIgeD0iNTAlIiB5PSIxMDAlIj5UZXh0IGlzIG5vdCBTVkcgLSBjYW5ub3QgZGlzcGxheTwvdGV4dD48L2E+PC9zd2l0Y2g+PC9zdmc+)




| 接口名称 | 数量 | 方向                                        | 功能                                           |
| -------- | ---- | ------------------------------------------- | ---------------------------------------------- |
| CAN      | 1    | 综电与FPGA之间                              | 用于综电与载荷之间遥控、遥测                   |
| RS422    | 1    | 综电与FPGA之间                              | 用于综电与载荷之间OTA上注                      |
| PPS      | 1    | 综电与FPGA之间                              | 预留，用于综电向载荷输出PPS秒脉冲              |
| 光口     | 1    | 综电与FPGA之间                              | 用于综电与载荷之间数传                         |
| UART     | 1    | FPGA与TMS570L之间                           | 用于TMS570L的bootloader与FPGA交互，接收OTA固件 |
| SPI1     | 1    | FPGA（主）、TMS570L（从）                   | 用于遥控、遥测传送                             |
| SPI2     | 1    | FPGA（从）、TMS570L（主）                   | 用于数传                                       |
| RST      | 1    | FPGA（out）/看门狗（out）、TMS570L（input） | 用于FPGA或看门狗复位TMS570L                    |
| UART     | 1    | /                                           | 用于TMS570L的debug调试                         |
| JTAG     | 1    | /                                           | 用于TMS570L的debug调试                         |



### 3.2 flash资源

TMS570L的flash资源分为片内和片外，其中片内有一块3MB flash，1块64KB EEPROM（模拟EEPROM，实际是flash），片外有一颗64MB flash；

- 片内3MB flash用于bootloader、app和回滚固件存储；
- 片内EEPROM用于bootloader与app交互、直流校准结果、参数存储；
- 片外64MB flash专门用于数传数据的本地缓存



**片内3MB flash**

| Name      | 片选 | Start       | End         | Size    | 用途           |      |
| --------- | ---- | ----------- | ----------- | ------- | -------------- | ---- |
| TCM flash | CS0  | 0x0000_0000 | 0x0001_FFFF | 128KB   | 存储bootloader |      |
| TCM flash | CS0  | 0x0002_0000 | 0x017F_FFFF | 1.372MB | 存储回滚固件   |      |
| TCM flash | CS0  | 0x0180_0000 | 0x02FF_FFFF | 1.5MB   | 存储正常app    |      |

app的执行的第一条指令在0x0180_0000处，boot固定跳转到该地址，启动app



**片内64KB EEPROM**

| Name             | Start       | End         | Size | 用途           |
| ---------------- | ----------- | ----------- | ---- | -------------- |
| EEPROM emulation | 0xF020_0000 | 0xF020_3FFF | 16KB | bootloader使用 |
| EEPROM emulation | 0xF020_4000 | 0xF020_7FFF | 16KB | 预留空间       |
| EEPROM emulation | 0xF020_8000 | 0xF020_BFFF | 16KB | 参数表         |
| EEPROM emulation | 0xF020_C000 | 0xF020_FFFF | 16KB | 校准结果       |



**片外 SPI flash 64MB**

| Name      | 片选 | Start | End  | Size | 用途       |
| --------- | ---- | ----- | ---- | ---- | ---------- |
| SPI flash | /    |       |      | 64MB | 数传的缓存 |
