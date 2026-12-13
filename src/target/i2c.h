/* I2C by hand on port B, about 200 kHz. */
#ifndef I2C_H
#define I2C_H

#include <stdbool.h>
#include <stdint.h>

#include "../common/si5351.h"

struct i2c_bus {
    uint16_t scl, sda;
};

/* The lines open drain and released. */
void i2c_setup(const struct i2c_bus *b);
/* To the chip at `address` (7 bits): register, then n bytes. True when it acknowledged all of it. */
bool i2c_send(const struct i2c_bus *b, uint8_t address, uint8_t reg, const uint8_t *data, int n);
/* All writes of a plan; true when the Si5351 took every one. */
bool i2c_si5351(const struct i2c_bus *b, const struct si5351_write *w, int n);

#endif
