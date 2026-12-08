/*
 * 技术探索者所有
 * S32K144 Bootloader 入口，负责选槽、转交执行权和等待 CAN 刷写。
 */

#include "Cpu.h"
#include "boot_jump.h"
#include "boot_meta.h"
#include "can.h"
#include "ecu_prog.h"
#include "flash.h"
#include "osif.h"
#include "uart.h"

volatile int exit_code = 0;

/* 待试启动镜像始终位于非生效槽。原生效槽保留到 APP 确认为止。 */
static bool Boot_SelectSlot(boot_meta_t *meta, uint8_t *selected)
{
    uint8_t active = meta->active_slot;
    uint8_t other = Boot_InactiveSlot(active);

    if ((meta->flags & BOOT_FLAG_PENDING) != 0u) {
        /* flags 低两位保存状态，其余位保存已经尝试启动的次数。 */
        uint8_t attempts = meta->flags / BOOT_TRIAL_STEP;
        if ((attempts < BOOT_TRIAL_LIMIT) && BootMeta_ImageUsable(meta, other)) {
            /* 必须先持久化本次尝试次数，才允许跳转到待启动镜像。 */
            meta->flags += BOOT_TRIAL_STEP;
            if (BootMeta_Save(meta) == STATUS_SUCCESS) {
                *selected = other;
                return true;
            }
        }
        /* 候选镜像试启动失败后将其作废，避免后续检查又把它当作回退镜像。 */
        meta->flags = 0u;
        BootMeta_SetImage(meta, other, false, 0u, 0u, 0u);
        (void)BootMeta_Save(meta);
    }

    /* 常规启动优先检查已生效槽，再检查另一槽，两个槽均不可用时留在 Bootloader。 */
    if (BootMeta_ImageUsable(meta, active)) {
        *selected = active;
        return true;
    }
    if (BootMeta_ImageUsable(meta, other)) {
        meta->active_slot = other;
        (void)BootMeta_Save(meta);
        *selected = other;
        return true;
    }
    return false;
}

int main(void)
{
    CLOCK_SYS_Init(g_clockManConfigsArr, CLOCK_MANAGER_CONFIG_CNT,
                   g_clockManCallbacksArr, CLOCK_MANAGER_CALLBACK_CNT);
    CLOCK_SYS_UpdateConfiguration(0u, CLOCK_MANAGER_POLICY_AGREEMENT);
    OSIF_TimeDelay(0u);
    PINS_DRV_Init(NUM_OF_CONFIGURED_PINS, g_pin_mux_InitConfigArr);
    bool uart_ready = LPUART_DRV_Init(INST_LPUART1, &lpuart1_State, &lpuart1_InitConfig0) == STATUS_SUCCESS;
    (void)Flash_Init();

    boot_meta_t meta;
    /* 编程请求存放在 FlexNVM，软件复位后仍可读到。 */
    BootMeta_Load(&meta);
    uint8_t slot;
    if (((meta.flags & BOOT_FLAG_PROGRAMMING) == 0u) && Boot_SelectSlot(&meta, &slot)) {
        uint32_t base = Boot_SlotBase(slot);
        if (uart_ready) {
            u1_printf("ECU Bootloader: jump 0x%08lX\r\n", (unsigned long)base);
            /* 跳转前释放 Bootloader 使用的 UART，APP 会重新初始化。 */
            (void)LPUART_DRV_Deinit(INST_LPUART1);
        }
        BootJump_ToApp(base);
    }

    if (uart_ready) {
        u1_printf("ECU Bootloader: CAN1 UDS 0x7E0/0x7E8\r\n");
        if (!Flash_HasDataSpace(2u * FLEXNVM_SECTOR_SIZE)) {
            u1_printf("ECU Bootloader: FlexNVM metadata unavailable\r\n");
        }
    }
    /* 只有留在 Bootloader 时才启用 CAN，并让诊断请求进入刷写处理函数。 */
    EcuDiag_Init(EcuProg_Handle);
    if (CAN1_AppInit() != STATUS_SUCCESS) {
        if (uart_ready) {
            u1_printf("ECU Bootloader: CAN1 init failed\r\n");
        }
        for (;;) {
        }
    }
    for (;;) {
        EcuDiag_Poll();
    }
}
