/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <stdlib.h>

extern uint32_t __StackTop;
extern unsigned char __data_start__, __data_end__, __data_load__;
extern unsigned char __bss_start__, __bss_end__;
extern void initialise_monitor_handles(void);
extern int main(void);

void Reset_Handler(void)
{
    /* Match the SDK's hard-float ABI by enabling CP10 and CP11. */
    *(volatile uint32_t *)0xe000ed88u |= 0xfu << 20;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");

    const unsigned char *src = &__data_load__;
    for (unsigned char *dst = &__data_start__; dst < &__data_end__; ++dst)
        *dst = *src++;
    for (unsigned char *dst = &__bss_start__; dst < &__bss_end__; ++dst)
        *dst = 0;

    initialise_monitor_handles();
    exit(main());
}

static void Unexpected_Handler(void)
{
    _Exit(1);
}

__attribute__((used, section(".isr_vector")))
const uintptr_t vectors[] = {
    (uintptr_t)&__StackTop, (uintptr_t)Reset_Handler,
    (uintptr_t)Unexpected_Handler, (uintptr_t)Unexpected_Handler,
    (uintptr_t)Unexpected_Handler, (uintptr_t)Unexpected_Handler,
    (uintptr_t)Unexpected_Handler, (uintptr_t)Unexpected_Handler,
};
