# S32K144 ECU

`ECU_APP` 和 `ECU_Bootloader` 可以作为现有工程导入 S32 Design Studio，使用 `Debug_FLASH` 配置编译。IDE 的 APP 配置链接到 Slot A。工作区下的 Makefile 会同时生成 A、B 两个版本。

在 `E:/S32DSWorkSpace` 下执行以下 PowerShell 命令，工具链路径对应本机安装。

```powershell
$s32BuildTools = 'E:/S32DS/S32DS/build_tools'
$env:Path = "$s32BuildTools/gcc_v11.4/gcc-11.4-arm32-eabi/bin;$s32BuildTools/msys32/usr/bin;$env:Path"
& "$s32BuildTools/msys32/usr/bin/make.exe" -C ECU_Bootloader -j8
& "$s32BuildTools/msys32/usr/bin/make.exe" -C ECU_APP -j8
```

| 镜像 | 链接地址 | 分区容量 |
| --- | --- | ---: |
| `ECU_Bootloader/out/ECU_Bootloader.bin` | `0x00000000` | 64 KiB |
| `ECU_APP/out/ECU_APP_A.bin` | `0x00010000` | 224 KiB |
| `ECU_APP/out/ECU_APP_B.bin` | `0x00048000` | 224 KiB |

空板可先写入 Bootloader 和 Slot A。APP 使用 PTC12、PTC13 两个高电平按键调节转速，通过 CAN ID `0x301` 发送两字节小端值，单位为 100 RPM。FlexCAN1 使用 PTA12 接收、PTA13 发送，速率为 500 kbit/s。

中控按现有 F103 ECU 路由访问 DoIP 逻辑地址 `0x00E1`，CAN 诊断请求为 `0x7E0`，响应为 `0x7E8`。在 `Car_OTA` 的 F103 ECU 入口选择 S32K144 的 `.bin`，文件须对应 `F010` 返回的空闲槽。F103 和 S32K144 共享这组诊断 ID，联调时同一总线上接入其中一个 ECU。

Bootloader 擦写前将目标槽标记为无效，校验 CRC32 和镜像向量后才标记为待启动。APP 初始化 CAN 后确认该槽。若连续三次复位试启动均未确认，Bootloader 回退到可用的原槽。FlexNVM 的前 4 KiB 用于保存双备份元数据。
