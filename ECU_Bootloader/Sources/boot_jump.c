/*
 * 技术探索者所有
 * 调整 Cortex-M4 的中断与栈，从目标槽向量表进入 APP 启动代码。
 */

#include "boot_jump.h"
#include "Cpu.h"

/*
 * 切换 MSP 后必须直接跳转，不能再使用原来的 C 栈帧。
 * naked 属性让编译器省去函数的入栈和出栈，r0、r1 分别传栈顶和复位入口。
 */
static void BootJump_Enter(uint32_t stack __attribute__((unused)),
                           uint32_t reset __attribute__((unused)))
    __attribute__((naked, noreturn));

static void BootJump_Enter(uint32_t stack __attribute__((unused)),
                           uint32_t reset __attribute__((unused)))
{
    __asm volatile(
        "msr msp, r0\n"
        "movs r2, #0\n"
        "msr control, r2\n"
        "isb\n"
        "bx r1\n");
}

void BootJump_ToApp(uint32_t base)
{
    /* 调用方已校验镜像。槽首偏移 0 和 4 分别保存初始 MSP 和复位向量。 */
    const volatile uint32_t *vectors = (const volatile uint32_t *)(uintptr_t)base;
    __asm volatile("cpsid i" ::: "memory");
    /* 停掉 Bootloader 的 SysTick，同时清除 SysTick、PendSV 的挂起状态。 */
    S32_SysTick->CSR = 0u;
    S32_SysTick->RVR = 0u;
    S32_SysTick->CVR = 0u;
    S32_SCB->ICSR = S32_SCB_ICSR_PENDSTCLR_MASK | S32_SCB_ICSR_PENDSVCLR_MASK;
    /* 清掉 NVIC 的外部中断使能和挂起位，APP 按自己的配置重新开启。 */
    for (uint32_t i = 0u; i < S32_NVIC_ICER_COUNT; ++i) {
        S32_NVIC->ICER[i] = UINT32_MAX;
        S32_NVIC->ICPR[i] = UINT32_MAX;
    }
    /* 先切换向量表并同步寄存器写入，再更换栈和程序入口。 */
    S32_SCB->VTOR = base;
    __asm volatile("dsb\nisb" ::: "memory");
    BootJump_Enter(vectors[0], vectors[1]);
}
