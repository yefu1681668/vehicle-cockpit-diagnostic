/*
 * S32K144 Bootloader
 * 双分区 + FlexNVM 元数据 + Ymodem（对齐 H:\bootloader\QT_APP）
 *
 * 串口：LPUART1 PTC6/PTC7 @ 115200
 * 命令：'1' 升级  '3' 跳 App  'v' 查版本  'c' 清断点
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

volatile int exit_code = 0;

static boot_meta_t s_meta;

static void Boot_PrintMenu(void)
{
	u1_printf("\r\n==== S32K144 Bootloader ====\r\n");
	u1_printf("Boot : 0x%08lX size=%luKB\r\n",
			  (unsigned long)BOOT_FLASH_BASE,
			  (unsigned long)(BOOT_FLASH_SIZE / 1024u));
	u1_printf("AppA : 0x%08lX\r\n", (unsigned long)APP_SLOT_A_BASE);
	u1_printf("AppB : 0x%08lX\r\n", (unsigned long)APP_SLOT_B_BASE);
	u1_printf("Meta : FlexNVM dual-copy\r\n");
	BootMeta_PrintVer(&s_meta);
	u1_printf("cmds: 1=Ymodem  3=Jump  v=VER  c=clear resume\r\n");
}

static void Boot_DoUpgrade(void)
{
	uint8_t target_slot;
	uint32_t target;
	uint32_t size = 0u;
	COM_StatusTypeDef st;
	boot_resume_t resume;

	/*
	 * 选槽规则：
	 * 1) A 无效 → 写 A（工厂首次升级用 AppA.bin）
	 * 2) B 无效 → 写 B（需 AppB.bin，链接 0x00048000）
	 * 3) 都有效 → 写 inactive，实现 A/B 轮换
	 */
	BootMeta_Load(&s_meta);
	if ((s_meta.a_valid == 0u) ||
		(BootJump_IsImageValid(APP_SLOT_A_BASE) != STATUS_SUCCESS))
	{
		target_slot = APP_SLOT_A_INDEX;
	}
	else if ((s_meta.b_valid == 0u) ||
			 (BootJump_IsImageValid(APP_SLOT_B_BASE) != STATUS_SUCCESS))
	{
		target_slot = APP_SLOT_B_INDEX;
	}
	else
	{
		target_slot = Boot_InactiveSlot(s_meta.active_slot);
	}

	target = Boot_SlotBase(target_slot);
	FLASH_If_SetTarget(target);

	u1_printf("Upgrade -> slot %u @ 0x%08lX\r\n",
			  (unsigned)target_slot, (unsigned long)target);
	u1_printf("TARGET:slot=%u,base=0x%08lX\r\n",
			  (unsigned)target_slot, (unsigned long)target);
	u1_printf("use %s.bin (link address must match)\r\n",
			  (target_slot == APP_SLOT_A_INDEX) ? "AppA" : "AppB");

	if (BootResume_Load(&resume) == STATUS_SUCCESS)
	{
		BootResume_Print(&resume);
	}
	else
	{
		u1_printf("RESUME:none\r\n");
	}

	BootUart_FlushRx();
	st = Ymodem_Receive(&size);
	if (st != COM_OK)
	{
		u1_printf("Ymodem fail st=%u\r\n", (unsigned)st);
		return;
	}

	u1_printf("Ymodem ok size=%lu, validate...\r\n", (unsigned long)size);
	if (BootJump_IsImageValid(target) != STATUS_SUCCESS)
	{
		u1_printf("image invalid, keep old slot\r\n");
		return;
	}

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

	addr = BootMeta_GetActiveAddr(&s_meta);
	if ((BootMeta_IsSlotValid(&s_meta, s_meta.active_slot) == 0u) ||
		(BootJump_IsImageValid(addr) != STATUS_SUCCESS))
	{
		u1_printf("active app invalid @ 0x%08lX\r\n", (unsigned long)addr);
		return;
	}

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

	FLASH_If_Init();
	u1_printf("Boot init MCU=%d MHz\r\n", mcu_freq);

	if (BootMeta_Load(&s_meta) != STATUS_SUCCESS)
	{
		BootMeta_SetDefault(&s_meta);
		BootMeta_Save(&s_meta);
		u1_printf("meta init default\r\n");
	}

	Boot_PrintMenu();

	/* 上电等待窗口：无串口命令则自动跳有效 App；有命令则留下 */
	{
		uint32_t wait_ms = 0u;
		u1_printf("auto-jump in 60s, send cmd to stay...\r\n");
		while (wait_ms < 60000u)
		{
			if (BootUart_GetByte(&ch, 50u) == STATUS_SUCCESS)
			{
				goto handle_cmd;
			}
			wait_ms += 50u;
		}
		Boot_DoJump();
		/* 跳失败则进菜单 */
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
