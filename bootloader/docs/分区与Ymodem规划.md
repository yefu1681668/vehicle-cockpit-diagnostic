# S32K144 双分区 + Ymodem 升级规划

对齐上位机：`H:\bootloader\QT_APP`  
操作细节见：`烧录与升级步骤.md`

## 1. Flash 划分（512KB P-Flash）

| 区域 | 起始 | 大小 | 工程 |
|------|------|------|------|
| Bootloader | `0x00000000` | 64KB | `E:\S32DSWorkSpace\bootloader` |
| App Slot A | `0x00010000` | 224KB | `APP` + `S32K144_64_flash.ld` |
| App Slot B | `0x00048000` | 224KB | `APP` + `S32K144_64_flash_slotB.ld` |

- Boot 含 `0x400` Flash Config  
- P-Flash 扇区 **4KB**  
- 跳转前 `VTOR = slot_base`

## 2. 启动元数据（FlexNVM 模拟 EEPROM）

| 内容 | 地址 | 大小 |
|------|------|------|
| Meta Copy0 | `0x10000000` | 2KB |
| Meta Copy1 | `0x10000800` | 2KB |
| Ymodem Resume | `0x10001000` | 2KB |

## 3. QT_APP 协议

波特率 **115200**

| 键 | 作用 |
|----|------|
| `1` | 打印 `TARGET`/`RESUME`，Ymodem 写入目标槽 |
| `v` | `VER:slot=..,A=..,B=..,A_valid=..,B_valid=..` |
| `c` | 清断点 |
| `3` | 跳 active App |

选槽：A 无效优先写 A；否则 B 无效写 B；否则写 inactive。

## 4. 已实现

- [x] 分区宏 / 链接脚本（Boot / AppA / AppB）
- [x] FlexNVM 双备份 meta + resume
- [x] Boot 菜单、跳转、Ymodem 收包
- [x] 与 QT_APP 命令/RESUME/VER 对齐
- [x] `out/bootloader.bin`、`out/AppA.bin` 导出

## 5. 待你板级验证

- [ ] 调试器烧 Boot + 串口升 AppA  
- [ ] 再升 AppB，确认 A/B 轮换  
- [ ] 断点续传（中断一次再 `'1'`）  
