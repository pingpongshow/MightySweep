#include "battery.h"

#include <libopencm3/stm32/adc.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>

#include "../common/engine.h"
#include "board.h"

/* ---- battery on PC0, ADC2 channel 10 ---- */

uint32_t engine_battery_mv(void)
{
    uint32_t sum = 0;
    for (int i = 0; i < 100; i++) {
        ADC_CR2(ADC2) |= ADC_CR2_ADON;  /* starts a conversion when already on */
        uint32_t start = millis();
        while (!(ADC_SR(ADC2) & ADC_SR_EOC) && millis() - start < 5) {
        }
        sum += ADC_DR(ADC2) & 0xFFF;
    }
    /* The stock scaling: sum of 100 readings x 2400 / 145000. */
    return (uint32_t)((uint64_t)sum * 2400 / 145000);
}

void battery_setup(void)
{
    rcc_periph_clock_enable(RCC_ADC2);
    gpio_set_mode(GPIOC, GPIO_MODE_INPUT, GPIO_CNF_INPUT_ANALOG, GPIO0);
    /* ADC2: single conversions of channel 10 (PC0), long sample time. */
    ADC_CR1(ADC2) = 0;
    ADC_SMPR1(ADC2) = ADC_SMPR_SMP_239DOT5CYC << 0;  /* channel 10 */
    ADC_SQR1(ADC2) = 0;
    ADC_SQR3(ADC2) = 10;
    ADC_CR2(ADC2) = ADC_CR2_ADON;
    delay_ms(1);
    ADC_CR2(ADC2) |= ADC_CR2_RSTCAL;
    while (ADC_CR2(ADC2) & ADC_CR2_RSTCAL) {
    }
    ADC_CR2(ADC2) |= ADC_CR2_CAL;
    while (ADC_CR2(ADC2) & ADC_CR2_CAL) {
    }
}
