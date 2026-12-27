#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/i2c.h"
#include "hardware/sync.h"

// FLYDEK screen pins (SPI0)
#define SPI_PORT spi0
#define PIN_DC 16
#define PIN_CS 17
#define PIN_SCK 18
#define PIN_MOSI 19
#define PIN_RST 20
#define PIN_BL 21

// FLYDEK I2C
#define I2C_PORT i2c1
#define I2C_SDA 26
#define I2C_SCL 27

static void lcd_cmd(uint8_t cmd) {
    gpio_put(PIN_DC, 0);
    gpio_put(PIN_CS, 0);
    spi_write_blocking(SPI_PORT, &cmd, 1);
    gpio_put(PIN_CS, 1);
}

static void lcd_data(uint8_t data) {
    gpio_put(PIN_DC, 1);
    gpio_put(PIN_CS, 0);
    spi_write_blocking(SPI_PORT, &data, 1);
    gpio_put(PIN_CS, 1);
}

static void lcd_init(void) {
    // 1. Hardware Reset
    gpio_put(PIN_RST, 1);
    sleep_ms(5);
    gpio_put(PIN_RST, 0);
    sleep_ms(10);
    gpio_put(PIN_RST, 1);
    sleep_ms(120);

    // 2. Software Reset
    lcd_cmd(0x01);
    sleep_ms(120);

    // 3. Wake up from sleep
    lcd_cmd(0x11);
    sleep_ms(120);

    // 4. Color mode: 16-bit
    lcd_cmd(0x3A);
    lcd_data(0x55);

    // 5. Screen direction
    lcd_cmd(0x36);
    lcd_data(0x48);

    // 6. Display on
    lcd_cmd(0x29);
}

static void lcd_fill(uint16_t color) {
    uint8_t hi = color >> 8;
    uint8_t lo = color & 0xFF;

    // Column range: 0 to 319
    lcd_cmd(0x2A);
    lcd_data(0x00);
    lcd_data(0x00);
    lcd_data(0x01);
    lcd_data(0x3F);

    // 1. Row range: 0 to 479
    lcd_cmd(0x2B);
    lcd_data(0x00);
    lcd_data(0x00);
    lcd_data(0x01);
    lcd_data(0xDF);

    // 2. Memory write: everything after is pixel data
    lcd_cmd(0x2C);

    // 3. 320 x 480 = 153,600 pixels
    for (uint32_t i = 0; i < 153600; i++) {
        lcd_data(hi);
        lcd_data(lo);
    }
}

static void i2c_scan(void) {
    printf("I2C scan:");
    int found = 0;
    for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
        uint8_t rx;
        if (i2c_read_timeout_us(I2C_PORT, addr, &rx, 1, false, 10000) == 1) {
            printf(" 0x%02X", addr);
            found++;
        }
    }
    if (found == 0) printf(" nothing found");
    printf("\n");
}
// MCP23017 (address 0x20, default BANK=0 layout)
#define MCP_ADDR 0x20
#define MCP_IODIRA 0x00
#define MCP_IODIRB 0x01
#define MCP_GPPUA 0x0C
#define MCP_GPPUB 0x0D
#define MCP_GPIOA 0x12
#define MCP_GPIOB 0x13

// Write one register: send {register, value}
static void mcp_write_reg(uint8_t reg, uint8_t value) {
    uint8_t buf[2] = {reg, value};
    i2c_write_blocking(I2C_PORT, MCP_ADDR, buf, 2, false);
}

// Read one register
static uint8_t mcp_read_reg(uint8_t reg) {
    uint8_t value = 0xFF;
    i2c_write_blocking(I2C_PORT, MCP_ADDR, &reg, 1, true);
    i2c_read_blocking(I2C_PORT, MCP_ADDR, &value, 1, false);
    return value;
}

// GPA0-6 / GPB0-6 = key inputs with pull-ups, GPA7 / GPB7 = WARN / CAUT LED outputs
static void mcp_init(void) {
    mcp_write_reg(MCP_IODIRA, 0x7F);
    mcp_write_reg(MCP_IODIRB, 0x7F);
    mcp_write_reg(MCP_GPPUA, 0x7F);
    mcp_write_reg(MCP_GPPUB, 0x7F);
}
// ------------------ Encoders + Pico Buttons ------------------
#define NUM_ENC 4
static const uint ENC_A[NUM_ENC] = {3, 1, 8, 6};
static const uint ENC_B[NUM_ENC] = {4, 0, 9, 5};
static const char *ENC_NAME[NUM_ENC] = {"knob1 outer", "knob1 inner", "knob2 outer", "knob2 inner"};

#define NUM_BTN 4
static const uint BTN_PIN[NUM_BTN] = {2, 7, 12, 11};
static const char *BTN_NAME[NUM_BTN] = {"knob1 push", "knob2 push", "WARN", "CAUT"};

#define DEBOUNCE_MS 20

// index = (previous 2 bits << 2) | current 2 bits  ->  -1, 0 or +1
static const int8_t ENC_TABLE[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
};

static uint8_t enc_prev[NUM_ENC];
static int8_t enc_acc[NUM_ENC];
static volatile int16_t enc_steps[NUM_ENC];

static volatile bool btn_down[NUM_BTN];
static uint8_t btn_count[NUM_BTN];
static volatile bool btn_pressed[NUM_BTN];
static volatile bool btn_released[NUM_BTN];

static struct repeating_timer input_timer;

static uint8_t enc_read(int i) {
    return (gpio_get(ENC_A[i]) << 1) | gpio_get(ENC_B[i]);
}

/// Runs every 1ms in BG
static bool input_tick(struct repeating_timer *t) {
    (void)t;

    for (int i = 0; i < NUM_ENC; i++) {
        uint8_t curr = enc_read(i);
        if (curr != enc_prev[i]) {
            enc_acc[i] += ENC_TABLE[(enc_prev[i] << 2) | curr];
            enc_prev[i] = curr;
            if (curr == 0x0 || curr == 0x3) {
                if(enc_acc[i] >= 2)        enc_steps[i]++;
                else if (enc_acc[i] <= -2) enc_steps[i]--;
                enc_acc[i] = 0;
            }
        }
    }
    for (int i = 0; i < NUM_BTN; i++) {
        bool raw = !gpio_get(BTN_PIN[i]);
        if (raw == btn_down[i]) {
            btn_count[i] = 0;
        } else if (++btn_count[i] >= DEBOUNCE_MS) {
            btn_down[i] = raw;
            btn_count[i] = 0;
            if (raw) btn_pressed[i] = true;
            else     btn_released[i] = true;
        }
    }
    return true;
}

static void input_init(void) {
    for (int i = 0; i < NUM_ENC; i++) {
        gpio_init(ENC_A[i]); gpio_set_dir(ENC_A[i], GPIO_IN); gpio_pull_up(ENC_A[i]);
        gpio_init(ENC_B[i]); gpio_set_dir(ENC_B[i], GPIO_IN); gpio_pull_up(ENC_B[i]);
    }
    for (int i = 0; i < NUM_BTN; i++) {
        gpio_init(BTN_PIN[i]); gpio_set_dir(BTN_PIN[i], GPIO_IN); gpio_pull_up(BTN_PIN[i]);
    }
    sleep_ms(1);                                // let the pull-ups settle
    for (int i = 0; i < NUM_ENC; i++) enc_prev[i] = enc_read(i);

    add_repeating_timer_ms(-1, input_tick, NULL, &input_timer);
}

// Clicks since last call: + one way, - the other
static int enc_take(int i) {
    uint32_t irq = save_and_disable_interrupts();
    int n = enc_steps[i];
    enc_steps[i] = 0;
    restore_interrupts(irq);
    return n;
}

static bool btn_take_pressed(int i) {
    uint32_t irq = save_and_disable_interrupts();
    bool p = btn_pressed[i];
    btn_pressed[i] = false;
    restore_interrupts(irq);
    return p;
}

static bool btn_take_released(int i) {
    uint32_t irq = save_and_disable_interrupts();
    bool r = btn_released[i];
    btn_released[i] = false;
    restore_interrupts(irq);
    return r;
}


int main()
{
    // USB serial
    stdio_init_all();
    sleep_ms(2000);

    // SPI + screen pins (backlight on)
    spi_init(SPI_PORT, 10 * 1000 * 1000);
    gpio_set_function(PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_MOSI, GPIO_FUNC_SPI);
    gpio_init(PIN_CS); gpio_set_dir(PIN_CS, GPIO_OUT); gpio_put(PIN_CS, 1);
    gpio_init(PIN_DC); gpio_set_dir(PIN_DC, GPIO_OUT);
    gpio_init(PIN_RST); gpio_set_dir(PIN_RST, GPIO_OUT);
    gpio_init(PIN_BL); gpio_set_dir(PIN_BL, GPIO_OUT); gpio_put(PIN_BL, 1);

    // I2C at 400kHz + pull-ups
    i2c_init(I2C_PORT, 400*1000);
    gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA);
    gpio_pull_up(I2C_SCL);

    // Screen setup, scan, key chip setup, red screen
    lcd_init();
    i2c_scan();
    mcp_init();
    input_init();
    lcd_fill(0xF800);

    // Read keys every 10ms
    uint16_t last = 0;

    while(true) {
        uint8_t a = mcp_read_reg(MCP_GPIOA);
        uint8_t b = mcp_read_reg(MCP_GPIOB);
        uint16_t pins = ((b << 8) | a) | 0x8080;   // ignore GPA7 and GPB7 (LED pins)

        if (pins != last) {
            printf("GPIOA=0x%02X GPIOB=0x%02X pressed:", a, b);
            int any = 0;
            for (int k = 0; k < 16; k++) {
                if (!(pins & (1u << k))) {
                    printf(" %d", k);
                    any = 1;
                }
            }
            if (!any) printf(" (none)");
            printf("\n");
            last = pins;
        }

        // Encoders: print clicks since last time
        for (int i = 0; i < NUM_ENC; i++) {
            int n = enc_take(i);
            if (n) printf("%s: %+d\n", ENC_NAME[i], n);
        }

        // Knob pushes + WARN/CAUT
        for (int i = 0; i < NUM_BTN; i++) {
            if (btn_take_pressed(i))  printf("%s down\n", BTN_NAME[i]);
            if (btn_take_released(i)) printf("%s up\n", BTN_NAME[i]);
        }

        sleep_ms(10);
    }
}