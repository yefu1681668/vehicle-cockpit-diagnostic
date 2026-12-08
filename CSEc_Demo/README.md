# S32K144 CSEc 硬件 AES-128 与 CMAC

这个独立工程沿用 AES_Demo 的 S32K144 启动和串口配置。通过 CSE_PRAM 提交命令，由 CSEc 执行硬件 AES 和 CMAC。

## 演示顺序

1. 用 `LOAD_PLAIN_KEY` 将公开测试密钥写入临时 `RAM_KEY`。
2. 用 `ENC_ECB` 加密一个 16 字节块，与前一讲的软件 AES 标准密文比较。
3. 换一组 CMAC 测试密钥，用 `GENERATE_MAC` 生成完整的 16 字节标签。
4. 用 `VERIFY_MAC` 验证原报文，再翻转报文中的一位，用原标签复验。

[CSEc 寄存器驱动](Sources/csec.c) · [演示流程和测试向量](Sources/csec_demo.c)

## 用 J-Link 重跑

1. 在 S32DS 导入本目录，构建 **Debug_RAM**。目标板需已经启用 CSEc。本工程启动时检查分区和 EEPROM 就绪状态，条件不满足时串口打印 `Result = BLOCKED`。
2. 连接 J-Link SWD 和 LPUART1 串口。板端 TX 为 PTC7，接串口模块 RX 并共地。测试用 COM3，**115200、8N1**。
3. 启动 J-Link GDB Server，在 GDB 中打开 `Debug_RAM/CSEc_Demo.elf`。以下示例使用 GDB Server 端口 2441。

```gdb
target remote localhost:2441
monitor reset
load
compare-sections
set $xpsr = 0x01000000
set $sp = *(unsigned int *)0x1fff8000
set $pc = Reset_Handler
set {unsigned int}0xe000ed08 = 0x1fff8000
continue
```

4. 串口应打印 `Result = PASS`。退出测试后复位，板子从 Flash 启动。下载 RAM 版前可用 ELF 的节地址确认所有加载段位于 SRAM。

## 实板结果

```text
AES ciphertext = 69c4e0d86a7b0430d8cdb78070b4c55a
AES known answer = PASS
CMAC tag = 070a16b46b4d4144f79bdd9dd04a287c
CMAC known answer = PASS
CMAC original = ACCEPT
CMAC changed message = REJECT
Result = PASS
```

测试板通过 `PGMPART` 启用 CSEc，`DEPART=0xA`，分配 **16 KiB D-Flash** 和 **48 KiB EEPROM 备份区**。该初始化会清空原 FlexNVM 内容，属于单独的板卡配置步骤。演示代码只使用临时 RAM 密钥。

[CSEc 应用说明 AN5401](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/S32K/3002/1/AN5401.pdf) · [NIST FIPS 197（2001）附录 C.1](https://csrc.nist.gov/files/pubs/fips/197/final/docs/fips-197.pdf) · [NIST AES-CMAC 测试向量](https://csrc.nist.gov/CSRC/media/Projects/Cryptographic-Standards-and-Guidelines/documents/examples/AES_CMAC.pdf)
