# S32K144 Bootloader Secure

S32K144 的 CSEc 在复位时验证 `0x00000000` 起的 64 KiB Bootloader。Bootloader 确认 `SB=1` 且 `BOK=1` 后，使用 CSEc `KEY_1` 验证首选 App 槽。首选槽失败则验证另一槽。任意槽通过后执行 `BOOT_OK` 再跳转，两个槽都失败就停在 Bootloader 菜单。

## 课堂操作

- 串口用 `COM3`、`115200 8N1`。复位后有 5 秒操作窗口，发送 `v` 查询并停留菜单，或发送 `3` 立即验签跳转。
- 发送 `1` 后根据 `TARGET` 选择对应槽的 `AppA_Secure.bin` 或 `AppB_Secure.bin`。接收端优先保留当前可启动的已认证镜像，完整接收并通过 CMAC 校验后才更新活动槽、复位。
- 在 S32DS 导入本目录和 [APP_Secure](../APP_Secure/README.md)，两边都构建 `Debug_FLASH`。App 的 A/B 地址由各自的链接脚本决定。首级 CMAC 覆盖 Bootloader 整个 64 KiB，重新烧录 Bootloader 时需要同步更新 `BOOT_MAC`。
- 实验板采用非严格 Sequential 模式，J-Link 可继续调试和恢复。首级 CMAC 失败时，CPU 仍可执行 Bootloader。本工程检查硬件状态并停留菜单，CSEc 也会阻止使用带 `BOOT_PROTECTION` 的 App 密钥。量产的调试口保护、防降级和密钥生命周期需独立设计。

## CSEc 装配

当前实验板已完成装配，可直接演示。其他板应先确认 FlexNVM 已启用 CSEc，且 DFlash 仍有至少 16 KiB。安全版元数据位于 `0x10002000`、`0x10002800`，断点记录位于 `0x10003000`。

首次装配时，先用 J-Link 烧录并回读确认 Bootloader，然后准备 `MASTER_ECU_KEY`、`BOOT_MAC_KEY`、`KEY_1` 三个不同的 16 字节二进制密钥。下列输入文件为维护者持有的密钥。生成的 GDB 文件包含密钥装载消息，应与密钥一起保管。

```powershell
python .\prepare_key_update.py master.bin load-master.gdb --slot master
python .\prepare_key_update.py boot-key.bin load-boot-key.gdb --slot boot-key
python .\prepare_key_update.py KEY_1.bin load-app-key.gdb --slot app --boot-protected
```

在 J-Link GDB 已连接、目标已停止并且 CSEc 空闲的情况下，按顺序用 `source` 执行三个装载文件，再执行 `source define_boot_sequential.gdb`。各命令成功返回 `ERC=0x0001`。首次复位时 CSEc 记录 `BOOT_MAC`，再次复位后进入校验。该自动录入流程以 `BOOT_MAC` 槽为空为前提。已经装配的板应保留原密钥和计数记录，密钥更新计数必须递增。

Bootloader 更新时，须从板上回读完整的 `0x00000000..0x0000FFFF` 到 `boot-region.bin`，按 NXP AN5401 §4.4.3 计算新 `BOOT_MAC` 并用维护密钥授权写入。脚本支持从 64 KiB 回读文件计算该值。

```powershell
python .\prepare_key_update.py boot-region.bin load-boot-mac.gdb --slot boot-mac --boot-key boot-key.bin --authorizer master --old-key master.bin --counter 4
```

示例中的 `4` 要替换为该板当前 `BOOT_MAC` 槽的下一个计数。烧录新版后和复位前应核对新的完整镜像及 `BOOT_MAC`。

## 板上验证

见 [J-Link 验证日志](JLink_Verification.txt)。参考 [NXP AN5401](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/S32K/3002/1/AN5401.pdf) 和 [NXP A/B 信任链说明](https://community.nxp.com/t5/S32K/Questions-about-CSEc-Secure-Boot-Key-Management-IFR-and-Counters/td-p/2259709)。
