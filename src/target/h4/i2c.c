/* I2C1 on PB8 and PB9, 400 kHz, by the processor's own port. */
#include "../i2c.h"

#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/i2c.h>
#include <libopencm3/stm32/rcc.h>

#include "../board.h"

void i2c_setup(const struct i2c_bus *b)
{
    rcc_periph_clock_enable(RCC_I2C1);
    gpio_set_output_options(GPIOB, GPIO_OTYPE_OD, GPIO_OSPEED_50MHZ, b->scl | b->sda);
    gpio_set_af(GPIOB, GPIO_AF4, b->scl | b->sda);
    gpio_mode_setup(GPIOB, GPIO_MODE_AF, GPIO_PUPD_PULLUP, b->scl | b->sda);
    I2C_CR1(I2C1) = 0;
    /* 72 MHz / 9, then the reference manual's figures for 400 kHz at 8 MHz. */
    I2C_TIMINGR(I2C1) = 8u << I2C_TIMINGR_PRESC_SHIFT | 3u << I2C_TIMINGR_SCLDEL_SHIFT | 1u << I2C_TIMINGR_SDADEL_SHIFT |
                        3u << I2C_TIMINGR_SCLH_SHIFT | 9u << I2C_TIMINGR_SCLL_SHIFT;
    I2C_CR1(I2C1) = I2C_CR1_PE;
}

static bool wait_isr(uint32_t any)
{
    uint32_t from = micros();
    while (!(I2C_ISR(I2C1) & any))
        if (micros() - from > 2000) return false;
    return true;
}

bool i2c_send(const struct i2c_bus *b, uint8_t address, uint8_t reg, const uint8_t *data, int n)
{
    (void)b;
    bool good = true;
    I2C_ICR(I2C1) = I2C_ICR_STOPCF | I2C_ICR_NACKCF;
    I2C_CR2(I2C1) = (uint32_t)address << I2C_CR2_SADD_7BIT_SHIFT | (uint32_t)(n + 1) << I2C_CR2_NBYTES_SHIFT | I2C_CR2_AUTOEND | I2C_CR2_START;
    for (int i = 0; good && i <= n; i++) {
        good = wait_isr(I2C_ISR_TXIS | I2C_ISR_NACKF) && !(I2C_ISR(I2C1) & I2C_ISR_NACKF);
        if (good) I2C_TXDR(I2C1) = i ? data[i - 1] : reg;
    }
    good &= wait_isr(I2C_ISR_STOPF) && !(I2C_ISR(I2C1) & I2C_ISR_NACKF);
    if (!good) {                                     /* the port from the start, for the next one */
        I2C_CR1(I2C1) = 0;
        (void)I2C_CR1(I2C1);
        delay_us(2);
        I2C_CR1(I2C1) = I2C_CR1_PE;
    }
    return good;
}

bool i2c_si5351(const struct i2c_bus *b, const struct si5351_write *w, int n)
{
    bool ok = true;
    for (int i = 0; i < n; i++) ok &= i2c_send(b, 0x60, w[i].reg, w[i].data, w[i].len);
    return ok;
}
