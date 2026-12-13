#include "i2c.h"

#include <libopencm3/stm32/gpio.h>

#include "board.h"

static uint16_t SCL, SDA;  /* the bus in use */

static void i2c_wait(void) { delay_us(2); }  /* about 200 kHz: inside the chip's 400 kHz (400 kHz gained nothing measurable) */

static void i2c_start(void)
{
    gpio_set(GPIOB, SDA | SCL);
    i2c_wait();
    gpio_clear(GPIOB, SDA);
    i2c_wait();
    gpio_clear(GPIOB, SCL);
    i2c_wait();
}

static void i2c_stop(void)
{
    gpio_clear(GPIOB, SDA);
    i2c_wait();
    gpio_set(GPIOB, SCL);
    i2c_wait();
    gpio_set(GPIOB, SDA);
    i2c_wait();
}

/* Sends a byte; true when the chip acknowledged. */
static bool i2c_byte(uint8_t b)
{
    for (int i = 7; i >= 0; i--) {
        (b >> i) & 1 ? gpio_set(GPIOB, SDA) : gpio_clear(GPIOB, SDA);
        i2c_wait();
        gpio_set(GPIOB, SCL);
        i2c_wait();
        gpio_clear(GPIOB, SCL);
    }
    gpio_set(GPIOB, SDA);  /* released for the acknowledge */
    i2c_wait();
    gpio_set(GPIOB, SCL);
    i2c_wait();
    bool ack = !gpio_get(GPIOB, SDA);
    gpio_clear(GPIOB, SCL);
    i2c_wait();
    return ack;
}

void i2c_setup(const struct i2c_bus *b)
{
    gpio_set(GPIOB, b->scl | b->sda);
    gpio_set_mode(GPIOB, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_OPENDRAIN, b->scl | b->sda);
}

bool i2c_send(const struct i2c_bus *b, uint8_t address, uint8_t reg, const uint8_t *data, int n)
{
    SCL = b->scl;
    SDA = b->sda;
    i2c_start();
    bool good = i2c_byte((uint8_t)(address << 1)) && i2c_byte(reg);
    for (int k = 0; good && k < n; k++) good = i2c_byte(data[k]);
    i2c_stop();
    return good;
}

bool i2c_si5351(const struct i2c_bus *b, const struct si5351_write *w, int n)
{
    bool ok = true;
    for (int i = 0; i < n; i++) ok &= i2c_send(b, 0x60, w[i].reg, w[i].data, w[i].len);
    return ok;
}
