/* The NanoVNA-H4's board: STM32F303, 72 MHz from an 8 MHz crystal. Pins as in NanoVNA-D (github.com/DiSlord/NanoVNA-D,
 * GPL-3.0-or-later). The firmware starts at the flash's beginning; the way back is the processor's ROM bootloader (DFU):
 * the jog held in while switching on, or board_dfu(). */
#include "../board.h"

#include <libopencm3/cm3/cortex.h>
#include <libopencm3/cm3/nvic.h>
#include <libopencm3/cm3/scb.h>
#include <libopencm3/cm3/systick.h>
#include <libopencm3/cm3/vector.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/syscfg.h>

/* The wait states only (see ../board.c). */
#define FLASH_ACR_REG (*(volatile uint32_t *)0x40022000u)

static volatile uint32_t ticks;
static bool crystal = true;

bool board_has_crystal(void) { return crystal; }

/* PA1 the jog's left, PA2 in, PA3 right; high while held. */
uint8_t board_buttons(void)
{
    uint16_t in = gpio_port_read(GPIOA);
    return (uint8_t)((in & GPIO1 ? BUTTON_LEFT : 0) | (in & GPIO2 ? BUTTON_MIDDLE : 0) | (in & GPIO3 ? BUTTON_RIGHT : 0));
}

uint32_t millis(void) { return ticks; }

uint32_t micros(void)
{
    uint32_t t, v;
    do {
        t = ticks;
        v = STK_CVR;
    } while (t != ticks);
    uint32_t reload = STK_RVR + 1;
    return t * 1000u + (reload - 1 - v) * 1000u / reload;
}

void delay_ms(uint32_t ms)
{
    uint32_t start = ticks;
    while (ticks - start < ms) {
    }
}

void delay_exact_us(uint32_t us)
{
    uint32_t reload = STK_RVR + 1, needed = us * ((reload + 999) / 1000);
    uint32_t t0 = ticks, v0 = STK_CVR;
    for (;;) {
        uint32_t t = ticks, v = STK_CVR;
        if (t != ticks) continue;
        if ((t - t0) * reload + v0 - v >= needed) return;
    }
}
void delay_us(uint32_t us) { delay_exact_us(us); }

void sys_tick_handler(void)
{
    if (++ticks % 500 == 0) gpio_toggle(GPIOC, GPIO13);  /* heartbeat on the LED */
}

static bool wait_for(volatile uint32_t *reg, uint32_t mask, uint32_t want, uint32_t loops)
{
    while (loops--)
        if ((*reg & mask) == want) return true;
    return false;
}

static void clocks(void)
{
    /* The ROM bootloader may have left the PLL running: from the internal clock while it is rebuilt. */
    RCC_CR |= RCC_CR_HSION;
    wait_for(&RCC_CR, RCC_CR_HSIRDY, RCC_CR_HSIRDY, 1000000);
    RCC_CFGR &= ~3u;
    wait_for(&RCC_CFGR, 3u << RCC_CFGR_SWS_SHIFT, 0, 1000000);
    RCC_CR &= ~RCC_CR_PLLON;
    wait_for(&RCC_CR, RCC_CR_PLLRDY, 0, 1000000);
    FLASH_ACR_REG = 1u << 4 | 2u;                    /* prefetch, two wait states */
    RCC_CFGR2 = 0;                                   /* crystal undivided */
    RCC_CFGR3 = RCC_CFGR3_I2C1SW;                    /* I2C1 from the 72 MHz */
    /* AHB /1, APB1 /2, APB2 /1, USB PLL / 1.5. */
    RCC_CFGR = (RCC_CFGR_PPRE_DIV2 << RCC_CFGR_PPRE1_SHIFT);
    RCC_CR |= RCC_CR_HSEON;
    if (!wait_for(&RCC_CR, RCC_CR_HSERDY, RCC_CR_HSERDY, 3000000)) {
        crystal = false;
        RCC_CR &= ~RCC_CR_HSEON;
        return;
    }
    RCC_CFGR |= RCC_CFGR_PLLSRC | RCC_CFGR_PLLMUL_MUL9 << RCC_CFGR_PLLMUL_SHIFT;
    RCC_CR |= RCC_CR_PLLON;
    wait_for(&RCC_CR, RCC_CR_PLLRDY, RCC_CR_PLLRDY, 3000000);
    RCC_CFGR |= 2u;                                  /* the PLL */
    wait_for(&RCC_CFGR, 3u << RCC_CFGR_SWS_SHIFT, 2u << RCC_CFGR_SWS_SHIFT, 1000000);
    rcc_ahb_frequency = CPU_HZ;
    rcc_apb1_frequency = CPU_HZ / 2;
    rcc_apb2_frequency = CPU_HZ;
}

/* A word that outlives a reset, for board_dfu. */
static uint32_t wish __attribute__((section(".noinit")));
#define WISH 0xB0071DF0u
#define ROM_START 0x1FFFD800u

void board_dfu(void)
{
    wish = WISH;
    scb_reset_system();
}

static void rom_bootloader(void)
{
    rcc_periph_clock_enable(RCC_SYSCFG);
    SYSCFG_MEMRM = (SYSCFG_MEMRM & ~3u) | 1u;        /* the ROM, its vectors with it, at address 0 */
    const uint32_t *rom = (const uint32_t *)ROM_START;
    __asm__ volatile("msr msp, %0\n bx %1" : : "r"(rom[0]), "r"(rom[1]));
    __builtin_unreachable();
}

void board_init(void)
{
    /* The processor's own 8 KB are not cleared by the start-up code. */
    extern uint32_t _ccm, _eccm;
    for (uint32_t *p = &_ccm; p < &_eccm; p++) *p = 0;
    const bool dfu = wish == WISH;
    wish = 0;
    if (dfu) rom_bootloader();
    cm_disable_interrupts();
    SCB_VTOR = (uint32_t)&vector_table;
    STK_CSR = 0;
    SCB_ICSR = SCB_ICSR_PENDSTCLR | SCB_ICSR_PENDSVCLR;
    for (int i = 0; i < 3; i++) {
        NVIC_ICER(i) = 0xFFFFFFFF;
        NVIC_ICPR(i) = 0xFFFFFFFF;
    }
    /* Everything the ROM bootloader may have used, back to its reset state. */
    RCC_APB1RSTR = 0xFFFFFFFF;
    RCC_APB2RSTR = 0xFFFFFFFF;
    RCC_AHBRSTR = 0xFFFFFFFF;
    RCC_APB1RSTR = 0;
    RCC_APB2RSTR = 0;
    RCC_AHBRSTR = 0;
    clocks();

    rcc_periph_clock_enable(RCC_GPIOA);
    rcc_periph_clock_enable(RCC_GPIOB);
    rcc_periph_clock_enable(RCC_GPIOC);
    rcc_periph_clock_enable(RCC_DMA1);
    rcc_periph_clock_enable(RCC_SYSCFG);
    systick_set_clocksource(STK_CSR_CLKSOURCE_AHB);
    systick_set_reload((crystal ? CPU_HZ : 8000000) / 1000 - 1);
    systick_interrupt_enable();
    systick_counter_enable();
    cm_enable_interrupts();

    gpio_mode_setup(GPIOA, GPIO_MODE_INPUT, GPIO_PUPD_PULLDOWN, GPIO1 | GPIO2 | GPIO3);
    gpio_set(GPIOC, GPIO13);
    gpio_mode_setup(GPIOC, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, GPIO13);
    /* The card shares the display's lines: never selected. */
    gpio_set(GPIOB, GPIO11);
    gpio_mode_setup(GPIOB, GPIO_MODE_OUTPUT, GPIO_PUPD_PULLUP, GPIO11);
}
