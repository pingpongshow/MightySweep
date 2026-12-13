/* Stands in for DipStick's hw.h: its drivers then run on this computer and print what they do to the pins. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#define REG(a) (*fake_reg(a))
#define GPIOA 0x40010800
#define GPIOB 0x40010C00
#define GPIOC 0x40011000
#define GPIOD 0x40011400
#define GPIOE 0x40011800
#define G_IDR(p) 0u
#define PIN_HI(port, n) fake_pin(port, n, 1)
#define PIN_LO(port, n) fake_pin(port, n, 0)
#define PIN_SET(port, n, v) fake_pin(port, n, (v) ? 1 : 0)
#define PM_ANALOG 0
#define PM_IN 4
#define PM_IN_PUD 8
#define PM_OUT2 2
#define PM_OUT50 3
#define PM_OD50 7
#define PM_AF50 11
volatile uint32_t *fake_reg(uint32_t a);
void fake_pin(uint32_t port, int n, int v);
void pin_mode(uint32_t port, int pin, uint32_t mode);
void delay_ms(uint32_t ms);
void udelay(uint32_t us);
uint32_t now_ms(void);
static inline void spin(uint32_t n) { (void)n; }
