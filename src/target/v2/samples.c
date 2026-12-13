#include "samples.h"

#include <libopencm3/cm3/nvic.h>
#include <libopencm3/stm32/adc.h>
#include <libopencm3/stm32/dma.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/timer.h>
#include <math.h>

#include "../../common/detector.h"
#include "../board.h"

static uint16_t ring[DET_RING];
static volatile int skipping, left;
static volatile int64_t acc_re, acc_im;
static volatile bool clipped;
static int weight[SAMPLES_MAX];                      /* the last block's first */
static uint32_t ended;

void tim6_isr(void)
{
    TIM_SR(TIM6) = ~TIM_SR_UIF;
    if (!left) return;
    int end = detector_aligned_end((DET_RING - (int)DMA_CNDTR(DMA1, DMA_CHANNEL1)) % DET_RING);
    if (skipping > 0) {
        skipping--;
        return;
    }
    int64_t re, im;
    detector_block(ring, end, &re, &im);
    int w = weight[left - 1];
    acc_re += re * w;
    acc_im += im * w;
    for (int n = 0, k = end - DET_BLOCK < 0 ? end - DET_BLOCK + DET_RING : end - DET_BLOCK; n < DET_BLOCK; n++) {
        if (ring[k] >= 4048 || ring[k] < 48) clipped = true;
        if (++k == DET_RING) k = 0;
    }
    left--;
}

struct cplx samples_take(int skip, int blocks, bool fade, bool *clip)
{
    static int shape;
    int sum = 0;
    if (shape != (fade ? -blocks : blocks)) {
        shape = fade ? -blocks : blocks;
        for (int i = 0; i < blocks; i++) weight[i] = fade ? (int)lrint(128 - 128 * cos(2 * M_PI * (i + .5) / blocks)) : 1;
    }
    for (int i = 0; i < blocks; i++) sum += weight[i];
    nvic_disable_irq(NVIC_TIM6_IRQ);
    acc_re = acc_im = 0;
    clipped = false;
    skipping = skip;
    left = blocks;
    nvic_enable_irq(NVIC_TIM6_IRQ);
    uint32_t start = millis();
    while (left && millis() - start < 20) {
    }
    ended = micros();
    if (clip) *clip = clipped;
    return (struct cplx){(double)acc_re * 14 / sum, (double)acc_im * 14 / sum};
}
uint32_t samples_at(void) { return ended; }

static void wait_cal(uint32_t bit)
{
    ADC_CR2(ADC1) |= bit;
    for (uint32_t n = 100000; n && ADC_CR2(ADC1) & bit; n--) {
    }
}

void samples_init(void)
{
    rcc_periph_clock_enable(RCC_ADC1);
    gpio_set_mode(GPIOA, GPIO_MODE_INPUT, GPIO_CNF_INPUT_ANALOG, GPIO0);
    DMA_CPAR(DMA1, DMA_CHANNEL1) = (uint32_t)&ADC_DR(ADC1);
    DMA_CMAR(DMA1, DMA_CHANNEL1) = (uint32_t)ring;
    DMA_CNDTR(DMA1, DMA_CHANNEL1) = DET_RING;
    DMA_CCR(DMA1, DMA_CHANNEL1) = DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_PSIZE_16BIT | DMA_CCR_MSIZE_16BIT | DMA_CCR_PL_HIGH | DMA_CCR_EN;

    /* Continuous, 7.5 cycles of sampling: 20 of the ADC's clocks at 6 MHz each. */
    ADC_CR1(ADC1) = 0;
    ADC_SMPR2(ADC1) = ADC_SMPR_SMP_7DOT5CYC;
    ADC_SQR1(ADC1) = 0;
    ADC_SQR3(ADC1) = 0;
    ADC_CR2(ADC1) = ADC_CR2_ADON;
    delay_ms(1);
    wait_cal(ADC_CR2_RSTCAL);
    wait_cal(ADC_CR2_CAL);
    ADC_CR2(ADC1) = ADC_CR2_ADON | ADC_CR2_CONT | ADC_CR2_DMA | ADC_CR2_EXTTRIG | ADC_CR2_EXTSEL_SWSTART;
    ADC_CR2(ADC1) |= ADC_CR2_SWSTART;

    /* 72 MHz / 2 / 3000: an interrupt for each cycle of the IF. */
    rcc_periph_clock_enable(RCC_TIM6);
    TIM_PSC(TIM6) = 1;
    TIM_ARR(TIM6) = 2999;
    TIM_DIER(TIM6) = TIM_DIER_UIE;
    TIM_EGR(TIM6) = TIM_EGR_UG;
    TIM_SR(TIM6) = 0;
    TIM_CR1(TIM6) = TIM_CR1_CEN;
    nvic_set_priority(NVIC_TIM6_IRQ, 0x00);          /* above USB */
    nvic_enable_irq(NVIC_TIM6_IRQ);
}
