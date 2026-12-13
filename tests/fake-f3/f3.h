/* As much of the STM32F303 as src/target/h4/receiver.c touches, for tests/h4_receiver.c: the registers are plain
 * numbers, but the DMA's count moves on, with the codec's samples, whenever it is looked at. */
#pragma once
#include <stdint.h>
extern uint32_t reg_any;
uint32_t *dma_left(void);
#define DMA_CNDTR(d, c) (*dma_left())
#define DMA_CCR(d, c) reg_any
#define DMA_CPAR(d, c) reg_any
#define DMA_CMAR(d, c) reg_any
#define SPI_DR(s) reg_any
#define SPI_CR1(s) reg_any
#define SPI_CR2(s) reg_any
#define SPI_I2SPR(s) reg_any
#define SPI_I2SCFGR(s) reg_any
enum { DMA1, SPI2, DMA_CHANNEL4, GPIOB, GPIO_AF5, GPIO_MODE_AF, GPIO_PUPD_PULLUP, RCC_SPI2, GPIO8, GPIO9, GPIO12, GPIO13, GPIO15,
       DMA_CCR_MINC, DMA_CCR_CIRC, DMA_CCR_PSIZE_16BIT, DMA_CCR_MSIZE_16BIT, DMA_CCR_PL_VERY_HIGH, DMA_CCR_PL_SHIFT, DMA_CCR_EN,
       SPI_CR2_RXDMAEN, SPI_I2SCFGR_I2SMOD, SPI_I2SCFGR_I2SCFG_SLAVE_RECEIVE, SPI_I2SCFGR_I2SCFG_LSB, SPI_I2SCFGR_I2SSTD_PCM,
       SPI_I2SCFGR_I2SSTD_LSB, SPI_I2SCFGR_PCMSYNC, SPI_I2SCFGR_I2SE };
static inline void rcc_periph_clock_enable(int p) {}
static inline void gpio_set_af(int p, int f, int b) {}
static inline void gpio_mode_setup(int p, int m, int u, int b) {}
