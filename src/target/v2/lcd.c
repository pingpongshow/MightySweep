/* The display of the NanoVNA V2 (4 inch) and the LiteVNA 64: ST7796S, 480 x 320, on SPI1 (PB3 clock, PB4 in, PB5 out,
 * PA15 select, PB6 data or command). Set-up values: V2-DipStick's and AetherVNA's. The touch controller shares the
 * lines (../touch.c). */
#include "../lcd.h"

#include <libopencm3/stm32/dma.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/spi.h>

#include "../../common/out.h"
#include "../board.h"

#define SELECT_LOW() gpio_clear(GPIOA, GPIO15)
#define SELECT_HIGH() gpio_set(GPIOA, GPIO15)
#define DATA GPIO6
#define TX DMA_CHANNEL3

/* SPI1 gets 36 MHz, divided by 2 to the (slow + 1): 18 MHz on the V2 as in its own firmware, 9 on the LiteVNA (AetherVNA: 12). */
#ifdef BOARD_V2
#define FAST 0
#else
#define FAST 1
#endif
#define READING 4
/* Memory access: landscape, blue and red in place. The other: half a turn. */
#define UPRIGHT 0x28
#define TURNED 0xE8
static uint8_t direction = MODEL_TURNED ? TURNED : UPRIGHT;
static uint32_t id;

static void idle(void)
{
    while ((SPI_SR(SPI1) & (SPI_SR_TXE | SPI_SR_BSY)) != SPI_SR_TXE) {
    }
}

/* Words of 8 or 16 bits. */
static void width(bool wide, uint32_t slow)
{
    idle();
    SPI_CR1(SPI1) = 0;
    SPI_CR2(SPI1) = 0;
    SPI_CR1(SPI1) = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_CPHA | SPI_CR1_CPOL | slow << 3 | (wide ? SPI_CR1_DFF : 0);
    SPI_CR1(SPI1) |= SPI_CR1_SPE;
}

static void send(uint8_t v)
{
    while (!(SPI_SR(SPI1) & SPI_SR_TXE)) {
    }
    SPI_DR(SPI1) = v;
}

static void command(uint8_t c, const uint8_t *d, int n)
{
    idle();
    gpio_clear(GPIOB, DATA);
    SELECT_LOW();
    send(c);
    idle();
    gpio_set(GPIOB, DATA);
    while (n--) send(*d++);
    idle();
}

static uint32_t ask(uint8_t c)
{
    width(false, READING);
    command(c, 0, 0);
    (void)SPI_DR(SPI1);
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        while (SPI_SR(SPI1) & SPI_SR_RXNE) (void)SPI_DR(SPI1);
        send(0xFF);
        while (!(SPI_SR(SPI1) & SPI_SR_RXNE)) {
        }
        v = v << 8 | (SPI_DR(SPI1) & 0xFF);
    }
    SELECT_HIGH();
    width(false, FAST);
    return v;
}

static const uint8_t setup[] = {                     /* command, number of bytes, bytes */
#ifdef BOARD_V2
    0x01, 0, 0x28, 0, 0xB0, 1, 0x00, 0xB1, 2, 0x50, 0x10, 0xB4, 1, 0x00, 0xB6, 3, 0x02, 0x02, 0x3B, 0xB7, 1, 0xC6, 0xC1, 1, 0x41,
    0xC5, 3, 0x00, 0x12, 0x80, 0x3A, 1, 0x55,
    0xE0, 15, 0x00, 0x03, 0x09, 0x08, 0x16, 0x0A, 0x3F, 0x78, 0x4C, 0x09, 0x0A, 0x08, 0x16, 0x1A, 0x0F,
    0xE1, 15, 0x00, 0x16, 0x19, 0x03, 0x0F, 0x05, 0x32, 0x45, 0x46, 0x04, 0x0E, 0x0D, 0x35, 0x37, 0x0F,
    0x11, 0, 0x29, 0, 0,
#else
    0x01, 0, 0x11, 0, 0x3A, 1, 0x55, 0x20, 0, 0x29, 0, 0,
#endif
};

uint32_t lcd_init(bool from_reset)
{
    (void)from_reset;                                /* always */
    rcc_periph_clock_enable(RCC_SPI1);
    gpio_set(GPIOB, DATA);
    gpio_set_mode(GPIOB, GPIO_MODE_OUTPUT_50_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, DATA);
    gpio_set_mode(GPIOB, GPIO_MODE_OUTPUT_50_MHZ, GPIO_CNF_OUTPUT_ALTFN_PUSHPULL, GPIO3 | GPIO5);
    gpio_set(GPIOB, GPIO4);
    gpio_set_mode(GPIOB, GPIO_MODE_INPUT, GPIO_CNF_INPUT_PULL_UPDOWN, GPIO4);
    width(false, FAST);
    DMA_CPAR(DMA1, TX) = (uint32_t)&SPI_DR(SPI1);
    for (const uint8_t *p = setup; *p; p += 2 + p[1]) {
        command(p[0], p + 2, p[1]);
        SELECT_HIGH();
        delay_ms(*p == 0x01 || *p == 0x11 ? 150 : 2);
    }
    command(0x36, &direction, 1);
    SELECT_HIGH();
#ifdef BOARD_V2
    id = ask(0xD3) & 0xFFFFFF;                       /* the LiteVNA's can't be read */
    if (id == 0xFFFFFF) id = 0;
#endif
    lcd_fill(0, 0, LCD_WIDTH, LCD_HEIGHT, 0);
    return id;
}
uint32_t lcd_id(void) { return id; }

void lcd_turn(bool turned)
{
    uint8_t d = turned ? TURNED : UPRIGHT;
    if (d == direction) return;
    direction = d;
    command(0x36, &d, 1);
    SELECT_HIGH();
}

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
    width(true, FAST);
    SPI_CR2(SPI1) |= SPI_CR2_TXDMAEN;
    while (n) {
        uint32_t k = n > 65535 ? 65535 : n;
        DMA_CCR(DMA1, TX) = 0;
        DMA_IFCR(DMA1) = DMA_IFCR_CTCIF(TX);
        DMA_CMAR(DMA1, TX) = (uint32_t)px;
        DMA_CNDTR(DMA1, TX) = k;
        DMA_CCR(DMA1, TX) = DMA_CCR_DIR | DMA_CCR_PSIZE_16BIT | DMA_CCR_MSIZE_16BIT | DMA_CCR_PL_MEDIUM | (same ? 0 : DMA_CCR_MINC) | DMA_CCR_EN;
        while (!(DMA_ISR(DMA1) & DMA_ISR_TCIF(TX))) {
        }
        n -= k;
        if (!same) px += k;
    }
    DMA_CCR(DMA1, TX) = 0;
    width(false, FAST);
    SELECT_HIGH();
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

static double level = 1;
double backlight_duty(void) { return level; }
#ifdef BOARD_V2
/* Always on. */
void backlight_init(void) {}
void backlight_set(double duty) { (void)duty; }
#else
/* PA5, from the second DAC, as AetherVNA sets it: 0.6 to 2 V, and the pin simply high for all of it. */
#define DAC_CONTROL (*(volatile uint32_t *)0x40007400u)
#define DAC_LEVEL2 (*(volatile uint32_t *)0x40007414u)
void backlight_init(void)
{
    rcc_periph_clock_enable(RCC_DAC);
    backlight_set(1);
}
void backlight_set(double duty)
{
    level = duty < 0 ? 0 : duty > 1 ? 1 : duty;
    if (level >= 1) {
        DAC_CONTROL &= ~(1u << 16);
        gpio_set(GPIOA, GPIO5);
        gpio_set_mode(GPIOA, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO5);
        return;
    }
    DAC_LEVEL2 = (uint32_t)((0.6 + 1.4 * level) / 3.3 * 4095);
    DAC_CONTROL |= 1u << 16;
    gpio_set_mode(GPIOA, GPIO_MODE_INPUT, GPIO_CNF_INPUT_ANALOG, GPIO5);
}
#endif

/* No beeper on either. */
void beeper_init(void) {}
void beeper(bool on) { (void)on; }
