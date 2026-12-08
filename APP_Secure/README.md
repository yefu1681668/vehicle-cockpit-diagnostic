# S32K144 APP Secure

该工程生成 Slot A 和 Slot B 的应用镜像。复位后由 [bootloader_Secure](../bootloader_Secure/README.md) 校验 AES-128 CMAC，验证通过后串口会显示槽位及 `APP Secure heartbeat`。

## 编译和打包

1. 在 S32DS 导入本目录，构建 `Debug_FLASH`。
2. 在本目录运行 `powershell -ExecutionPolicy Bypass -File .\build_ab.ps1`，生成 `out\AppA.bin` 和 `out\AppB.bin`。
3. 用与目标板 CSEc `KEY_1` 对应的 16 字节密钥打包。Python 依赖 `cryptography`。

```powershell
python .\pack_secure.py A .\out\AppA.bin .\out\AppA_Secure.bin --key-file <KEY_1.bin 的路径>
python .\pack_secure.py B .\out\AppB.bin .\out\AppB_Secure.bin --key-file <KEY_1.bin 的路径>
```

| 目标槽 | 链接地址 | Ymodem 文件 |
| --- | --- | --- |
| A | `0x00010000` | `AppA_Secure.bin` |
| B | `0x00048000` | `AppB_Secure.bin` |

每个封包为 `224 KiB`。从前到后依次是应用 BIN、`0xFF` 填充、16 字节镜像描述符和 16 字节 CMAC。描述符由 `SEC1` 标识、槽基地址、原始 BIN 长度和格式版本 `1` 组成。CMAC 覆盖末尾标签之前的所有内容。发布给学员时可提供工程和演示封包，签发密钥由板卡维护者保管。
