/* The H4's display: ST7796S, 480 x 320, on SPI1 (PB3 clock, PB4 in, PB5 out, PB6 select, PB7 data or command, PA15
 * reset), and its backlight from the DAC on PA5. The panel's set-up values are NanoVNA-D's. */
#include "../lcd.h"

#include <libopencm3/stm32/dac.h>
#include <libopencm3/stm32/dma.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/spi.h>

#include "../../common/out.h"
#include "../board.h"

#define CS GPIO6
#define DATA GPIO7
#define TX DMA_CHANNEL3
static uint32_t id;

/* Until the last word has left the port, its own little memory included. */
static void idle(void)
{
    while (SPI_SR(SPI1) & (SPI_SR_FTLVL_FIFO_FULL | SPI_SR_BSY)) {
    }
}

/* Words of 8 or 16 bits, at 72 MHz divided by 2 to the (slow + 1). */
static void width(bool wide, uint32_t slow)
{
    idle();
    SPI_CR1(SPI1) = 0;
    SPI_CR2(SPI1) = wide ? SPI_CR2_DS_16BIT : SPI_CR2_DS_8BIT | SPI_CR2_FRXTH;
    SPI_CR1(SPI1) = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_CPHA | SPI_CR1_CPOL | slow << 3 | SPI_CR1_SPE;
}

static void send(uint8_t v)
{
    while (!(SPI_SR(SPI1) & SPI_SR_TXE)) {
    }
    SPI_DR8(SPI1) = v;
}

static void command(uint8_t c, const uint8_t *d, int n)
{
    idle();
    gpio_clear(GPIOB, DATA | CS);
    send(c);
    idle();
    gpio_set(GPIOB, DATA);
    while (n--) send(*d++);
    idle();
}

static uint8_t receive(void)
{
    while (SPI_SR(SPI1) & SPI_SR_RXNE) (void)SPI_DR8(SPI1);
    send(0xFF);
    while (!(SPI_SR(SPI1) & SPI_SR_RXNE)) {
    }
    return SPI_DR8(SPI1);
}

static uint32_t ask(uint8_t c)
{
    width(false, 3);
    command(c, 0, 0);
    while (SPI_SR(SPI1) & (SPI_SR_RXNE | SPI_SR_BSY)) (void)SPI_DR8(SPI1);
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) v = v << 8 | receive();
    gpio_set(GPIOB, CS);
    width(false, 0);
    return v;
}

static const uint8_t setup[] = {                     /* command, number of bytes, bytes */
    0x01, 0, 0x28, 0, 0xB0, 1, 0x00, 0xB1, 1, 0x0A, 0xB4, 1, 0x02, 0xB6, 3, 0x02, 0x02, 0x3B, 0xB7, 1, 0xC6,
    0xC0, 2, 0x17, 0x15, 0xC1, 1, 0x41, 0xC5, 3, 0x00, 0x12, 0x80, 0x36, 1, 0x28, 0x3A, 1, 0x55, 0x51, 1, 0xFF,
    0x11, 0, 0x29, 0, 0,
};

uint32_t lcd_init(bool from_reset)
{
    (void)from_reset;                                /* always: nothing has set it up before */
    rcc_periph_clock_enable(RCC_SPI1);
    gpio_set(GPIOB, CS | DATA);
    gpio_set_output_options(GPIOB, GPIO_OTYPE_PP, GPIO_OSPEED_100MHZ, CS | DATA | GPIO3 | GPIO5);
    gpio_mode_setup(GPIOB, GPIO_MODE_OUTPUT, GPIO_PUPD_PULLUP, CS | DATA);
    gpio_set_af(GPIOB, GPIO_AF5, GPIO3 | GPIO4 | GPIO5);
    gpio_mode_setup(GPIOB, GPIO_MODE_AF, GPIO_PUPD_PULLUP, GPIO3 | GPIO4 | GPIO5);
    gpio_clear(GPIOA, GPIO15);
    gpio_mode_setup(GPIOA, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, GPIO15);
    delay_ms(5);
    gpio_set(GPIOA, GPIO15);
    delay_ms(5);
    width(false, 0);
    DMA_CPAR(DMA1, TX) = (uint32_t)&SPI_DR(SPI1);
    for (const uint8_t *p = setup; *p; p += 2 + p[1]) {
        command(p[0], p + 2, p[1]);
        gpio_set(GPIOB, CS);
        delay_ms(*p == 0x01 || *p == 0x11 ? 120 : 2);  /* the controller's own times after reset and waking */
    }
    id = ask(0xD3) & 0xFFFFFF;
    lcd_fill(0, 0, LCD_WIDTH, LCD_HEIGHT, 0);
    return id;
}
uint32_t lcd_id(void) { return id; }

static void window(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    uint16_t r = (uint16_t)(x + w - 1), b = (uint16_t)(y + h - 1);
    command(0x2A, (const uint8_t[]){(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(r >> 8), (uint8_t)r}, 4);
    command(0x2B, (const uint8_t[]){(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(b >> 8), (uint8_t)b}, 4);
    command(0x2C, 0, 0);
}

/* n pixels, high byte first as the panel takes them. */
static void pixels(const uint16_t *px, uint32_t n, bool same)
{
    width(true, 0);
    SPI_CR2(SPI1) |= SPI_CR2_TXDMAEN;
    while (n) {
        uint32_t k = n > 65535 ? 65535 : n;
        DMA_CCR(DMA1, TX) = 0;
        DMA_IFCR(DMA1) = DMA_IFCR_CIF(TX);
        DMA_CMAR(DMA1, TX) = (uint32_t)px;
        DMA_CNDTR(DMA1, TX) = k;
        DMA_CCR(DMA1, TX) = DMA_CCR_DIR | DMA_CCR_PSIZE_16BIT | DMA_CCR_MSIZE_16BIT | DMA_CCR_PL_MEDIUM << DMA_CCR_PL_SHIFT |
                            (same ? 0 : DMA_CCR_MINC) | DMA_CCR_EN;
        while (!(DMA_ISR(DMA1) & DMA_ISR_TCIF(TX))) {
        }
        n -= k;
    }
    DMA_CCR(DMA1, TX) = 0;
    width(false, 0);
    gpio_set(GPIOB, CS);
}

void lcd_fill(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    static uint16_t c;                               /* where the DMA can read it */
    c = color;
    window(x, y, w, h);
    pixels(&c, (uint32_t)w * h, true);
}

void lcd_blit(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *px)
{
    window(x, y, w, h);
    pixels(px, (uint32_t)w * h, false);
}

void lcd_probe(int argc, char **argv)
{
    (void)argv;
    if (argc) {
        out_line("lcd: what the panel answers to its questions 04, 09, 0C and D3");
        return;
    }
    static const uint8_t q[] = {0x04, 0x09, 0x0C, 0xD3};
    for (int i = 0; i < 4; i++) {
        out_hex(q[i], 2);
        out_str(": ");
        out_hex(ask(q[i]), 8);
        out_crlf();
    }
}

static double level;
void backlight_init(void)
{
    rcc_periph_clock_enable(RCC_DAC1);
    gpio_mode_setup(GPIOA, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO5);
    DAC_CR(DAC1) |= DAC_CR_EN2;
    backlight_set(.7);
}
void backlight_set(double duty)
{
    level = duty < 0 ? 0 : duty > 1 ? 1 : duty;
    DAC_DHR12R2(DAC1) = (uint32_t)(700 + level * 3300);  /* NanoVNA-D's range */
}
double backlight_duty(void) { return level; }

/* It has no beeper. */
void beeper_init(void) {}
void beeper(bool on) { (void)on; }
