/**
 * @file    main.c
 * @brief   Secure Bootloader 主流程
 *
 * 双分区 A/B + FlexNVM meta + Ymodem 升级 + CSEc CMAC 安全校验
 * 串口：LPUART1 PTC6/PTC7 @ 115200
 * 命令：'1' 升级  '3' 跳 App  'v' 查版本  'c' 清断点
 *
 * 与非 Secure 版差异：
 * - 跳转前必须 SecureImage_Verify 通过
 * - 升级写入后先验 CMAC，失败不激活
 * - 跳转前 SecureBoot_Confirm（BOOT_OK）
 */
#include "Cpu.h"
#include "uart.h"
#include "delay.h"
#include "flash.h"
#include "boot_partition.h"
#include "boot_meta.h"
#include "boot_jump.h"
#include "boot_uart.h"
#include "flash_if.h"
#include "ymodem.h"
#include "secure_image.h"

volatile int exit_code = 0;

static boot_meta_t s_meta;

static void Boot_PrintMenu(void)
{
	u1_printf("\r\n==== S32K144 Bootloader Secure ====\r\n");
	u1_printf("Boot : 0x%08lX size=%luKB\r\n",
			  (unsigned long)BOOT_FLASH_BASE,
			  (unsigned long)(BOOT_FLASH_SIZE / 1024u));
	u1_printf("AppA : 0x%08lX\r\n", (unsigned long)APP_SLOT_A_BASE);
	u1_printf("AppB : 0x%08lX\r\n", (unsigned long)APP_SLOT_B_BASE);
	u1_printf("Meta : FlexNVM dual-copy\r\n");
	BootMeta_PrintVer(&s_meta);
	u1_printf("cmds: 1=Ymodem  3=Jump  v=VER  c=clear resume\r\n");
}

/**
 * 按 meta 优先顺序找一个 CMAC 通过的 App
 * 先验 active，失败再验另一槽（可回滚）
 */
static uint32_t Boot_FindAuthenticatedApp(void)
{
	uint32_t base = Boot_SlotBase(s_meta.active_slot);

	/* 1. 先验当前 active 槽 */
	if (SecureImage_Verify(base, NULL))
	{
		return base;
	}

	/* 2. 再试非 active，用于回滚到旧镜像 */
	base = Boot_SlotBase(Boot_InactiveSlot(s_meta.active_slot));
	if (SecureImage_Verify(base, NULL))
	{
		return base;
	}
	return 0u;
}

static void Boot_DoUpgrade(void)
{
	uint8_t target_slot;
	uint32_t target;
	uint32_t size = 0u;
	COM_StatusTypeDef st;
	boot_resume_t resume;

	/* 1. Boot 自身未通过片内认证则禁止升级 */
	if (!SecureBoot_IsBootloaderAuthenticated())
	{
		u1_printf("Secure upgrade blocked: Bootloader CMAC unavailable or failed\r\n");
		return;
	}

	/* 2. 选“非当前可启动槽”写入，避免覆盖正在可信的镜像 */
	BootMeta_Load(&s_meta);
	target_slot = (Boot_FindAuthenticatedApp() == APP_SLOT_A_BASE)
				? APP_SLOT_B_INDEX : APP_SLOT_A_INDEX;

	target = Boot_SlotBase(target_slot);
	FLASH_If_SetTarget(target);

	u1_printf("Upgrade -> slot %u @ 0x%08lX\r\n",
			  (unsigned)target_slot, (unsigned long)target);
	u1_printf("TARGET:slot=%u,base=0x%08lX\r\n",
			  (unsigned)target_slot, (unsigned long)target);
	u1_printf("use %s_Secure.bin (CMAC package)\r\n",
			  (target_slot == APP_SLOT_A_INDEX) ? "AppA" : "AppB");

	if (BootResume_Load(&resume) == STATUS_SUCCESS)
	{
		BootResume_Print(&resume);
	}
	else
	{
		u1_printf("RESUME:none\r\n");
	}

	/* 3. Ymodem 收包写入目标槽 */
	BootUart_FlushRx();
	st = Ymodem_Receive(&size);
	if (st != COM_OK)
	{
		u1_printf("Ymodem fail st=%u\r\n", (unsigned)st);
		return;
	}

	/* 4. 写入后必须 CMAC 通过才激活；失败保留旧槽 */
	u1_printf("Ymodem ok size=%lu, validate...\r\n", (unsigned long)size);
	if (!SecureImage_Verify(target, &size))
	{
		u1_printf("Secure upgrade rejected, keep previous slot\r\n");
		return;
	}

	/* 5. 更新 meta 并复位 */
	{
		uint32_t ver;
		BootMeta_Load(&s_meta);
		if (target_slot == APP_SLOT_A_INDEX)
		{
			ver = s_meta.a_version + 1u;
		}
		else
		{
			ver = s_meta.b_version + 1u;
		}
		if (ver == 0u)
		{
			ver = 1u;
		}
		if (BootMeta_ActivateSlot(&s_meta, target_slot, ver, size, 0u) != STATUS_SUCCESS)
		{
			u1_printf("meta save fail\r\n");
			return;
		}
	}

	u1_printf("activate slot %u ok, reset...\r\n", (unsigned)target_slot);
	delay_ms(50);
	SystemSoftwareReset();
}

static void Boot_DoJump(void)
{
	uint32_t addr;

	if (BootMeta_Load(&s_meta) != STATUS_SUCCESS)
	{
		BootMeta_SetDefault(&s_meta);
		BootMeta_Save(&s_meta);
	}

	/* 1. Boot 自身认证 */
	if (!SecureBoot_IsBootloaderAuthenticated())
	{
		u1_printf("Secure boot blocked: Bootloader CMAC unavailable or failed\r\n");
		return;
	}

	/* 2. 找到 CMAC 通过的 App */
	addr = Boot_FindAuthenticatedApp();
	if (addr == 0u)
	{
		u1_printf("Secure boot blocked: no authenticated App\r\n");
		return;
	}

	/* 3. CSEc BOOT_OK 收尾 */
	if (!SecureBoot_Confirm())
	{
		u1_printf("Secure boot blocked: CSEc BOOT_OK failed\r\n");
		return;
	}

	/* 4. 设 VTOR 并跳转 */
	u1_printf("Jump to 0x%08lX\r\n", (unsigned long)addr);
	delay_ms(20);
	BootJump_ToApp(addr);
	u1_printf("jump failed\r\n");
}

int main(void)
{
	uint8_t ch;
	int mcu_freq;

#ifdef PEX_RTOS_INIT
	PEX_RTOS_INIT();
#endif

	/* 1. 时钟 / 引脚 / 串口 */
	CLOCK_SYS_Init(g_clockManConfigsArr, CLOCK_MANAGER_CONFIG_CNT,
				   g_clockManCallbacksArr, CLOCK_MANAGER_CALLBACK_CNT);
	CLOCK_SYS_UpdateConfiguration(0U, CLOCK_MANAGER_POLICY_AGREEMENT);

	mcu_freq = delay_init();
	PINS_DRV_Init(NUM_OF_CONFIGURED_PINS, g_pin_mux_InitConfigArr);
	LPUART_DRV_Init(INST_LPUART1, &lpuart1_State, &lpuart1_InitConfig0);
	if (BootUart_StartRx() != STATUS_SUCCESS)
	{
		u1_printf("Boot UART RX init failed\r\n");
	}

	/* 2. Flash 接口 + 打印 Boot 认证状态 */
	FLASH_If_Init();
	u1_printf("Boot init MCU=%d MHz\r\n", mcu_freq);
	u1_printf("SECURE Bootloader: CMAC %s (FCSESTAT=0x%02X)\r\n",
			  SecureBoot_IsBootloaderAuthenticated() ? "PASS" : "FAIL",
			  (unsigned)FTFC->FCSESTAT);

	if (BootMeta_Load(&s_meta) != STATUS_SUCCESS)
	{
		BootMeta_SetDefault(&s_meta);
		BootMeta_Save(&s_meta);
		u1_printf("meta init default\r\n");
	}

	Boot_PrintMenu();

	/* 3. 上电窗口：5s 无命令则自动安全跳转；有命令则留菜单 */
	{
		uint32_t wait_ms = 0u;
		u1_printf("auto-jump in 5s, send cmd to stay...\r\n");
		while (wait_ms < 5000u)
		{
			if (BootUart_GetByte(&ch, 50u) == STATUS_SUCCESS)
			{
				goto handle_cmd;
			}
			wait_ms += 50u;
		}
		Boot_DoJump();
		Boot_PrintMenu();
	}

	while (1)
	{
		if (BootUart_GetByte(&ch, 1000u) != STATUS_SUCCESS)
		{
			continue;
		}
handle_cmd:
		switch (ch)
		{
		case BOOT_CMD_UPGRADE:
			Boot_DoUpgrade();
			Boot_PrintMenu();
			break;
		case BOOT_CMD_JUMP:
			Boot_DoJump();
			break;
		case BOOT_CMD_VERSION:
			BootMeta_Load(&s_meta);
			BootMeta_PrintVer(&s_meta);
			break;
		case BOOT_CMD_CLEAR_RESUME:
			BootResume_Clear();
			u1_printf("RESUME cleared\r\n");
			u1_printf("RESUME:none\r\n");
			break;
		default:
			break;
		}
	}

#ifdef PEX_RTOS_START
	PEX_RTOS_START();
#endif
	for (;;)
	{
		if (exit_code != 0)
		{
			break;
		}
	}
	return exit_code;
}
