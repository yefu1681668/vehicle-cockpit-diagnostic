/*
 * 技术探索者所有
 * S32K144 应用入口，初始化 CAN、确认启动槽并循环处理诊断和转速。
 */

#include "Cpu.h"
#include "app_uds.h"
#include "boot_meta.h"
#include "can.h"
#include "flash.h"
#include "osif.h"
#include "uart.h"

/* PTC12 加速、PTC13 减速，按键为高电平有效。 */
#define KEY_INCREASE_PIN    (1u << 12)
#define KEY_DECREASE_PIN    (1u << 13)
#define KEY_DEBOUNCE_MS     20u
#define KEY_REPEAT_START_MS 400u
#define KEY_REPEAT_MS       120u
/* 0x301 发送两字节小端转速原始值，每单位为 100 RPM。 */
#define RPM_CAN_ID          0x301u
#define RPM_X10_MAX         80u
#define RPM_RETRY_MS        100u

extern const uint32_t __VECTOR_TABLE[];
volatile int exit_code = 0;

typedef struct
{
    bool raw;
    bool pressed;
    uint32_t changed_at;
    uint32_t fired_at;
} key_state_t;

/* 只在确认按下或长按重复时返回 true，松开仅更新按键状态。 */
static bool Key_Poll(key_state_t *key, bool raw, uint32_t now)
{
    if (raw != key->raw) {
        key->raw = raw;
        key->changed_at = now;
    }
    /* 输入稳定到消抖时间之后，才更新按键的确认状态。 */
    uint32_t held = now - key->changed_at;
    if (held < KEY_DEBOUNCE_MS) {
        return false;
    }
    if (raw != key->pressed) {
        key->pressed = raw;
        key->fired_at = now;
        return raw;
    }
    /* 长按达到起始时间后，按重复周期产生新的按下事件。 */
    if (raw && (held >= KEY_REPEAT_START_MS) && ((now - key->fired_at) >= KEY_REPEAT_MS)) {
        key->fired_at = now;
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

    /* A/B 由不同链接脚本生成，从向量表符号识别当前运行槽。 */
    uint32_t running_base = (uint32_t)(uintptr_t)__VECTOR_TABLE;
    (void)Flash_Init();
    app_uds_init(running_base);
    EcuDiag_Init(app_uds_handle);
    if (CAN1_AppInit() != STATUS_SUCCESS) {
        if (uart_ready) {
            u1_printf("ECU APP: CAN1 init failed\r\n");
        }
        for (;;) {
        }
    }

    /* CAN 初始化成功后尝试确认当前镜像。普通启动或从已经生效的槽启动时无需提交。 */
    status_t confirmation = BootMeta_Confirm(running_base);
    if (uart_ready) {
        u1_printf("ECU APP image=0x%08lX, CAN1 500 kbps\r\n", (unsigned long)running_base);
        if (confirmation != STATUS_SUCCESS) {
            u1_printf("ECU APP: slot confirmation failed\r\n");
        }
    }

    key_state_t increase = {0};
    key_state_t decrease = {0};
    uint16_t rpm = 0u;
    /* 上电安排一次初始转速上报。把发送时间提前一个间隔，首轮直接发送。 */
    bool rpm_pending = true;
    uint32_t last_tx = OSIF_GetMilliseconds() - RPM_RETRY_MS;
    uint32_t last_led = OSIF_GetMilliseconds();

    for (;;) {
        /* 先处理 CAN 诊断队列，完整请求由 app_uds_handle() 响应。 */
        EcuDiag_Poll();

        uint32_t now = OSIF_GetMilliseconds();
        uint32_t keys = PINS_DRV_ReadPins(PTC);
        uint16_t previous = rpm;
        if (Key_Poll(&increase, (keys & KEY_INCREASE_PIN) != 0u, now) && (rpm < RPM_X10_MAX)) {
            ++rpm;
        }
        if (Key_Poll(&decrease, (keys & KEY_DECREASE_PIN) != 0u, now) && (rpm > 0u)) {
            --rpm;
        }
        /* 更新 DID 0x0200 使用的数据，并立即安排一次转速报文。 */
        if (rpm != previous) {
            app_uds_set_rpm_x10(rpm);
            rpm_pending = true;
            last_tx = now - RPM_RETRY_MS;
        }
        if (rpm_pending && ((now - last_tx) >= RPM_RETRY_MS)) {
            const uint8_t data[2] = { (uint8_t)rpm, (uint8_t)(rpm >> 8u) };
            last_tx = now;
            /* 发送成功后清掉待发标志。发送失败且转速未变时，每 100 ms 重试。 */
            rpm_pending = CAN1_SendStd(RPM_CAN_ID, data, sizeof(data)) != STATUS_SUCCESS;
        }
        if ((now - last_led) >= 500u) {
            PINS_DRV_TogglePins(PTD, (1u << 15) | (1u << 16));
            last_led = now;
        }
    }
}
