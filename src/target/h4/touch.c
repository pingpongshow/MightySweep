/* The H4's touch panel, a bare resistive one read by the processor's converter (PA6 and PB0 the ends of one layer, PA7
 * and PB1 those of the other), and the battery's voltage. As NanoVNA-D reads them. */
#include "../touch.h"

#include <libopencm3/stm32/adc.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>

#include "../../common/engine.h"
#include "../battery.h"
#include "../board.h"

#define XP GPIO6      /* PA, ADC2 channel 3 */
#define YP GPIO7      /* PA, ADC2 channel 4 */
#define XN GPIO0      /* PB */
#define YN GPIO1      /* PB */
enum { X_CHANNEL = 3, Y_CHANNEL = 4, BATTERY_CHANNEL = 17, REFERENCE_CHANNEL = 18 };
#define TOUCHED 2000
#define SAMPLES 7

static void converter(uint32_t adc)
{
    ADC_CR(adc) = 0;
    ADC_CR(adc) = ADC_CR_ADVREGEN_ENABLE;
    delay_us(20);
    ADC_CR(adc) |= ADC_CR_ADCAL;
    for (uint32_t from = millis(); (ADC_CR(adc) & ADC_CR_ADCAL) && millis() - from < 5;) {
    }
    delay_us(2);
    ADC_CR(adc) |= ADC_CR_ADEN;
    for (uint32_t from = millis(); !(ADC_ISR(adc) & ADC_ISR_ADRDY) && millis() - from < 5;) {
    }
    ADC_SMPR1(adc) = 7u << 9 | 7u << 12;             /* channels 3, 4: 601.5 cycles, 17 us */
    ADC_SMPR2(adc) = 7u << 21 | 7u << 24;            /* 17, 18 */
    ADC_CFGR1(adc) = 0;
}

static uint16_t convert(uint32_t adc, int channel)
{
    ADC_SQR1(adc) = (uint32_t)channel << 6;
    ADC_ISR(adc) = ADC_ISR_EOC | ADC_ISR_EOS | ADC_ISR_OVR;
    ADC_CR(adc) |= ADC_CR_ADSTART;
    for (uint32_t from = micros(); !(ADC_ISR(adc) & ADC_ISR_EOC);)
        if (micros() - from > 200) return 0;
    return (uint16_t)ADC_DR(adc);
}

static void output(uint32_t port, uint16_t pin, bool high)
{
    if (high) gpio_set(port, pin);
    else gpio_clear(port, pin);
    gpio_mode_setup(port, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, pin);
}

/* One layer held high, the other pulled down: a touch lifts it. */
static void watch(void)
{
    gpio_mode_setup(GPIOB, GPIO_MODE_INPUT, GPIO_PUPD_NONE, YN);
    gpio_mode_setup(GPIOA, GPIO_MODE_INPUT, GPIO_PUPD_PULLDOWN, YP);
    output(GPIOB, XN, true);
    output(GPIOA, XP, true);
}
static bool touched(void) { return convert(ADC2, Y_CHANNEL) > TOUCHED; }

void touch_init(void)
{
    rcc_periph_clock_enable(RCC_ADC12);
    ADC12_CCR = ADC_CCR_CKMODE_DIV2 | ADC_CCR_VBATEN | ADC_CCR_VREFEN;
    converter(ADC1);
    converter(ADC2);
    watch();
}

static void sort(uint16_t *v, int n)
{
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && v[j - 1] > v[j]; j--) {
            uint16_t t = v[j];
            v[j] = v[j - 1];
            v[j - 1] = t;
        }
}
/* The middle three of SAMPLES; false when they wander. */
static bool middle(int channel, uint16_t *out)
{
    uint16_t v[SAMPLES];
    delay_us(100);                                   /* the layer's charge */
    for (int i = 0; i < SAMPLES; i++) v[i] = convert(ADC2, channel);
    sort(v, SAMPLES);
    const uint16_t *m = v + SAMPLES / 2;
    *out = (uint16_t)((m[-1] + m[0] + m[1]) / 3);
    return m[1] - m[-1] <= 40;
}

bool touch_read(uint16_t *x, uint16_t *y)
{
    if (!touched()) return false;
    uint16_t mx, my;
    /* Down the screen: current through the first layer, read on the second. */
    output(GPIOB, XN, false);
    gpio_mode_setup(GPIOA, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, YP);
    bool good = middle(Y_CHANNEL, &my);
    /* Across: the other way round. */
    output(GPIOB, YN, true);
    output(GPIOA, YP, false);
    gpio_mode_setup(GPIOB, GPIO_MODE_INPUT, GPIO_PUPD_NONE, XN);
    gpio_mode_setup(GPIOA, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, XP);
    good &= middle(X_CHANNEL, &mx);
    watch();
    delay_us(100);
    if (!good || !touched()) return false;           /* let go while reading */
    *x = mx;
    *y = my;
    return true;
}

/* ---- the battery, at the VBAT pin ---- */

#define REFERENCE_AT_3300 (*(const volatile uint16_t *)0x1FFFF7BAu)  /* measured at the factory */
#define DIODE_MV 420                                 /* between battery and pin; NanoVNA-D's start value */
void battery_setup(void) {}
uint32_t engine_battery_mv(void)
{
    uint32_t v = 0, r = 0;
    convert(ADC1, BATTERY_CHANNEL);
    for (int i = 0; i < 8; i++) v += convert(ADC1, BATTERY_CHANNEL);
    convert(ADC1, REFERENCE_CHANNEL);
    for (int i = 0; i < 8; i++) r += convert(ADC1, REFERENCE_CHANNEL);
    if (!r) return 0;
    uint32_t mv = 2 * 3300u * (v / 8) / 4095 * REFERENCE_AT_3300 / (r / 8);
    return mv < 100 ? 0 : mv + DIODE_MV;
}
