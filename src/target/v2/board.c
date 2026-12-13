/* The NanoVNA V2's board (GD32F303CC) and the LiteVNA 64's (AT32F403A): 72 MHz from the 24 MHz oscillator. Pins and
 * the way into the bootloader as in the V2's own firmware and V2-DipStick (github.com/nanovna-v2/NanoVNA2-firmware,
 * GPL-2.0-or-later) and AetherVNA (GPL-3.0-or-later); written anew. Both processors have the STM32F103's registers for
 * everything used here.
 *
 * The bootloader in the first 16 KB stays. It waits for a firmware when the jog is held (V2: to the left; LiteVNA: in) while
 * switching on, or when its word is at the end of the RAM after a reset. */
#include "../board.h"

#include <libopencm3/cm3/cortex.h>
#include <libopencm3/cm3/nvic.h>
#include <libopencm3/cm3/scb.h>
#include <libopencm3/cm3/systick.h>
#include <libopencm3/cm3/vector.h>
#include <libopencm3/stm32/adc.h>
#include <libopencm3/stm32/dma.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>

/* The wait states only (see ../board.c). */
#define FLASH_ACR_REG (*(volatile uint32_t *)0x40022000u)

#define BOOT_WORD 0xDEADBABEu
#define BOOT_WORD_AT(kb) (*(volatile uint32_t *)(0x20000000u + (kb) * 1024u - 4))

static bool crystal = true;
bool board_has_crystal(void) { return crystal; }

static bool wait_for(volatile uint32_t *reg, uint32_t mask, uint32_t want, uint32_t loops)
{
    while (loops--)
        if ((*reg & mask) == want) return true;
    return false;
}

#ifdef BOARD_V2
/* The jog: PB11 left, PB12 in, PB13 right, low while held. */
uint8_t board_buttons(void)
{
    uint16_t in = gpio_port_read(GPIOB);
    return (uint8_t)((in & GPIO11 ? 0 : BUTTON_LEFT) | (in & GPIO12 ? 0 : BUTTON_MIDDLE) | (in & GPIO13 ? 0 : BUTTON_RIGHT));
}
void board_heartbeat(void) { gpio_toggle(GPIOA, GPIO6); }
static void ready_to_reset(void) {}
/* On some SAA-2Ns the bootloader only works on USB when a running firmware starts it (V2-DipStick's doc/INSTALL.md): a
 * crash ends there too. */
void hard_fault_handler(void) { board_dfu(); }

#else
/* The wheel: right pulls PB13 low. Left is on PB1 with other resistors, whose rest is too near a logic level to read it as
 * one: ADC2, channel 9, below 0.8 V. Pushing it in can't be read. */
uint8_t board_buttons(void)
{
    uint8_t b = gpio_get(GPIOB, GPIO13) ? 0 : BUTTON_RIGHT;
    ADC_SR(ADC2) = 0;
    ADC_CR2(ADC2) |= ADC_CR2_SWSTART;
    if (wait_for(&ADC_SR(ADC2), ADC_SR_EOC, ADC_SR_EOC, 10000) && ADC_DR(ADC2) < 1000) b |= BUTTON_LEFT;
    return b;
}
void board_heartbeat(void) {}

static void wheel_setup(void)
{
    rcc_periph_clock_enable(RCC_ADC2);
    ADC_CR1(ADC2) = 0;
    ADC_SMPR2(ADC2) = ADC_SMPR_SMP_55DOT5CYC << (3 * 9);
    ADC_SQR1(ADC2) = 0;
    ADC_SQR3(ADC2) = 9;
    ADC_CR2(ADC2) = ADC_CR2_ADON;
    delay_ms(1);
    ADC_CR2(ADC2) |= ADC_CR2_RSTCAL;
    wait_for(&ADC_CR2(ADC2), ADC_CR2_RSTCAL, 0, 100000);
    ADC_CR2(ADC2) |= ADC_CR2_CAL;
    wait_for(&ADC_CR2(ADC2), ADC_CR2_CAL, 0, 100000);
    ADC_CR2(ADC2) = ADC_CR2_ADON | ADC_CR2_EXTTRIG | ADC_CR2_EXTSEL_SWSTART;
}

void board_wait_release(void)
{
    for (int quiet = 0; quiet < 50; delay_ms(2)) quiet = board_buttons() ? 0 : quiet + 1;
}
static void ready_to_reset(void) { board_wait_release(); }
#endif

void board_dfu(void)
{
    ready_to_reset();
    cm_disable_interrupts();
    BOOT_WORD_AT(48) = BOOT_WORD;
#ifdef BOARD_LITEVNA64
    BOOT_WORD_AT(96) = BOOT_WORD;                    /* its bootloader looks at the end of the RAM it finds */
#endif
    scb_reset_system();
}

static void clocks(void)
{
    /* From the internal clock while the PLL is rebuilt: the bootloader left it running. */
    RCC_CR |= RCC_CR_HSION;
    wait_for(&RCC_CR, RCC_CR_HSIRDY, RCC_CR_HSIRDY, 1000000);
    RCC_CFGR &= ~3u;
    wait_for(&RCC_CFGR, RCC_CFGR_SWS, 0, 1000000);
    RCC_CR &= ~RCC_CR_PLLON;
    wait_for(&RCC_CR, RCC_CR_PLLRDY, 0, 1000000);
    FLASH_ACR_REG = 1u << 4 | 2u;                    /* prefetch, two wait states */
#ifdef BOARD_V2
    RCC_CFGR2 &= ~(1u << 29 | 1u << 30);             /* GD32F303: the ADC's clock from APB2, the PLL's from the crystal */
#else
    /* AT32F403A: the internal clock at 8 MHz, and not for USB (CRM_MISC3, CRM_MISC1). */
    *(volatile uint32_t *)(RCC_BASE + 0x54) &= ~(1u << 9 | 1u << 8);
    *(volatile uint32_t *)(RCC_BASE + 0x30) &= ~(1u << 25);
    RCC_CIR = 0x00BF0000;                            /* no clock interrupts, none waiting */
#endif
    /* AHB /1, APB1 and APB2 /2, ADC /6 of that: 6 MHz. USB: 72 MHz / 1.5. */
    RCC_CFGR = (RCC_CFGR_PPRE_DIV2 << RCC_CFGR_PPRE1_SHIFT) | (RCC_CFGR_PPRE_DIV2 << RCC_CFGR_PPRE2_SHIFT) |
               (RCC_CFGR_ADCPRE_DIV6 << RCC_CFGR_ADCPRE_SHIFT);
    RCC_CR |= RCC_CR_HSEON;
    if (!wait_for(&RCC_CR, RCC_CR_HSERDY, RCC_CR_HSERDY, 3000000)) {
        crystal = false;
        RCC_CR &= ~RCC_CR_HSEON;
        return;
    }
    RCC_CFGR |= RCC_CFGR_PLLSRC | RCC_CFGR_PLLMUL_PLL_CLK_MUL3 << RCC_CFGR_PLLMUL_SHIFT;
    RCC_CR |= RCC_CR_PLLON;
    wait_for(&RCC_CR, RCC_CR_PLLRDY, RCC_CR_PLLRDY, 3000000);
    RCC_CFGR |= RCC_CFGR_SW_SYSCLKSEL_PLLCLK;
    wait_for(&RCC_CFGR, RCC_CFGR_SWS, RCC_CFGR_SWS_SYSCLKSEL_PLLCLK << RCC_CFGR_SWS_SHIFT, 1000000);
    rcc_ahb_frequency = CPU_HZ;
    rcc_apb1_frequency = CPU_HZ / 2;
    rcc_apb2_frequency = CPU_HZ / 2;
}

void board_init(void)
{
    cm_disable_interrupts();
    SCB_VTOR = (uint32_t)&vector_table;
    STK_CSR = 0;
    SCB_ICSR = SCB_ICSR_PENDSTCLR | SCB_ICSR_PENDSVCLR;
    for (int i = 0; i < 3; i++) {
        NVIC_ICER(i) = 0xFFFFFFFF;
        NVIC_ICPR(i) = 0xFFFFFFFF;
    }
    for (int ch = 1; ch <= 7; ch++) DMA_CCR(DMA1, ch) = 0;
    RCC_APB1RSTR = 0xFFFFFFFF;
    RCC_APB2RSTR = 0xFFFFFFFF;
    RCC_APB1RSTR = 0;
    RCC_APB2RSTR = 0;
    clocks();

    rcc_periph_clock_enable(RCC_GPIOA);
    rcc_periph_clock_enable(RCC_GPIOB);
    rcc_periph_clock_enable(RCC_GPIOC);
    rcc_periph_clock_enable(RCC_AFIO);
    rcc_periph_clock_enable(RCC_DMA1);
    systick_set_clocksource(STK_CSR_CLKSOURCE_AHB);
    systick_set_reload((crystal ? CPU_HZ : 8000000) / 1000 - 1);
    systick_interrupt_enable();
    systick_counter_enable();
    cm_enable_interrupts();

    /* JTAG off, SWD kept; SPI1 on PB3 to PB5. */
    gpio_primary_remap(AFIO_MAPR_SWJ_CFG_JTAG_OFF_SW_ON, AFIO_MAPR_SPI1_REMAP);
    /* The display and the touch controller not selected. */
    gpio_set(GPIOA, GPIO15);
    gpio_set(GPIOB, GPIO7);
    gpio_set_mode(GPIOA, GPIO_MODE_OUTPUT_50_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO15);
    gpio_set_mode(GPIOB, GPIO_MODE_OUTPUT_50_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO7);
#ifdef BOARD_V2
    gpio_set(GPIOB, GPIO11 | GPIO12 | GPIO13);
    gpio_set_mode(GPIOB, GPIO_MODE_INPUT, GPIO_CNF_INPUT_PULL_UPDOWN, GPIO11 | GPIO12 | GPIO13);
    gpio_set(GPIOA, GPIO6 | GPIO7);
    gpio_set_mode(GPIOA, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO6 | GPIO7);
    /* The way back, should anything after this fail: the jog held in, or to the side that isn't the bootloader's own (on
     * some the jog sits the other way round). */
    delay_ms(10);
    if (board_buttons() & (BUTTON_MIDDLE | BUTTON_RIGHT)) {
        delay_ms(50);
        if (board_buttons() & (BUTTON_MIDDLE | BUTTON_RIGHT)) board_dfu();
    }
#else
    /* The memory card shares the display's lines: never selected. */
    gpio_set(GPIOB, GPIO1 | GPIO9 | GPIO13);
    gpio_set_mode(GPIOB, GPIO_MODE_INPUT, GPIO_CNF_INPUT_PULL_UPDOWN, GPIO1 | GPIO9 | GPIO13);
    wheel_setup();
#endif
}
