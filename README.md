# 车载智能座舱终端与诊断刷写系统

> 个人独立项目 · 2026.09 — 2026.11 · S32K144 车规 MCU + STM32H747 双核中央网关

面向车载中控场景的一套端到端固件方案：中央网关负责 DoIP 网关与 UDS 诊断路由，S32K144 ECU 节点负责 A/B 分区刷写、安全启动与 CAN 信号上报。代码按功能拆成 7 个可独立导入 S32 Design Studio 的工程。

## 技术栈

`C/C++` · `S32K144` · `STM32H747` · `FreeRTOS` · `OpenAMP` · `LVGL` · `DoIP` · `UDS` · `ISO-TP` · `FlexCAN` · `Bootloader` · `A/B OTA` · `Qt`

## 目录结构

| 目录 | 说明 |
| --- | --- |
| `ECU_APP/` | ECU 应用：FlexCAN 500 kbps 报文收发、UDS 诊断服务、ISO-TP 多帧、转速上报（CAN `0x301`）、A/B 槽确认 |
| `ECU_Bootloader/` | ECU Bootloader：上电验槽、Ymodem 刷写、FlexNVM 双备份元数据、CRC32 校验、三次试启动失败自动回退 |
| `APP/` + `bootloader/` | S32K144 基础 A/B 分区 + Ymodem 升级工程（Slot A `0x10000` / Slot B `0x48000`） |
| `APP_Secure/` + `bootloader_Secure/` | CSEc 安全启动版：AES-128 CMAC 验签、`SEC1` 镜像描述符、密钥装载与离线 BOOT_MAC 更新流程 |
| `CSEc_Demo/` | CSEc 硬件 AES/CMAC 独立验证工程，含 NIST 标准测试向量 |

## 核心设计

**1. 双核架构设计**：中央网关划分 CM7/CM4 职责，基于 OpenAMP 完成核间数据转发；双核独立看门狗，避免单核异常导致整机瘫痪。

**2. DoIP 网关 + UDS 诊断**：实现以太网转 CAN 诊断通路，支持本机应答与转发至车身 ECU，规范处理刷写过程中的 `0x78 pending` 响应；LVGL 仪表界面实时解析展示 CAN 总线数据。

**3. 双平台 A/B 升级**：H747 Flash 分区 + S32K144 FlexNVM 双备份启动元数据，Bootloader 完成擦写、CRC32 校验、试启动与失败自动回滚；应用程序不擦除自身运行区，降低 OTA 变砖风险。

**4. Qt 上位机开发**：基于 DoIP 实现诊断会话切换、Flash 擦除、分块传输与校验复位，搭建端到端刷写闭环，统一管理 ECU 诊断与升级流程。

## 关键参数

| 项目 | 数值 |
| --- | --- |
| ECU 诊断 CAN ID | 请求 `0x7E0` / 响应 `0x7E8` |
| 转速信号 | `0x301`，2 字节小端，单位 100 RPM |
| P-Flash 分区 | Boot `0x00000`（64 KB）/ Slot A `0x10000`（224 KB）/ Slot B `0x48000`（224 KB） |
| 启动元数据 | FlexNVM `0x10000000` 双备份，前 4 KiB 保存槽状态 |
| 试启动策略 | 连续 3 次未确认则回退到可用原槽 |
| CAN 波特率 | FlexCAN1 500 kbit/s（PTA12 收 / PTA13 发） |

## 编译与烧录

每个工程目录可独立导入 S32 Design Studio，用 `Debug_FLASH` 配置编译。ECU 两个工程也支持 Makefile 同时产出 A/B 镜像：

```powershell
$s32BuildTools = 'E:/S32DS/S32DS/build_tools'
$env:Path = "$s32BuildTools/gcc_v11.4/gcc-11.4-arm32-eabi/bin;$s32BuildTools/msys32/usr/bin;$env:Path"
& "$s32BuildTools/msys32/usr/bin/make.exe" -C ECU_Bootloader -j8
& "$s32BuildTools/msys32/usr/bin/make.exe" -C ECU_APP -j8
```

详见 `ECU_Bootloader/README.md`、`APP/docs/烧录与升级步骤.md`、`APP_Secure/README.md`、`bootloader_Secure/README.md`。

## 安全说明

本仓库**不含任何密钥文件**。安全启动相关的 `KEY_1.bin`、`master.bin`、`boot-key.bin`、`BOOT_MAC` 装载脚本与板卡装配记录均保留在本地，未上传。仓库中 `prepare_key_update.py` 只实现公开的 SHE 密钥派生算法，密钥由命令行参数传入，使用时需自行提供板卡密钥。

> 说明：本仓库聚焦 S32K144 ECU 侧与刷写链路；中央网关 H747 双核与 Qt 上位机部分见同账号下其他仓库。
