#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/i2c.h"
#include "hardware/sync.h"
#include "pico/stdio_uart.h"
#include "tusb.h"
#include "font16x32.h"

// FLYDEK screen pins (SPI0)
#define SPI_PORT spi0
#define PIN_DC 16
#define PIN_CS 17
#define PIN_SCK 18
#define PIN_MOSI 19
#define PIN_RST 20
#define PIN_BL 21

// Screen direction. If everything is upside down, change 0x28 to 0xE8.
#define SCREEN_DIR 0x28
#define SCREEN_W 480
#define SCREEN_H 320

// Colors (RGB565)
#define BLACK 0x0000
#define WHITE 0xFFFF
#define GREY  0x4208
#define CYAN  0x07FF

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

    // 5. Screen direction: sideways, 480 wide and 320 tall
    lcd_cmd(0x36);
    lcd_data(SCREEN_DIR);

    // 6. Display on
    lcd_cmd(0x29);
}

// Choose the area that the next pixels go into
static void lcd_window(int x, int y, int w, int h) {
    int x2 = x + w - 1, y2 = y + h - 1;
    lcd_cmd(0x2A);                              // columns
    lcd_data(x >> 8);  lcd_data(x & 0xFF);
    lcd_data(x2 >> 8); lcd_data(x2 & 0xFF);
    lcd_cmd(0x2B);                              // rows
    lcd_data(y >> 8);  lcd_data(y & 0xFF);
    lcd_data(y2 >> 8); lcd_data(y2 & 0xFF);
    lcd_cmd(0x2C);                              // pixels come next
}

// Send many bytes at once (much faster than one lcd_data per byte)
static void lcd_send(const uint8_t *buf, size_t len) {
    gpio_put(PIN_DC, 1);
    gpio_put(PIN_CS, 0);
    spi_write_blocking(SPI_PORT, buf, len);
    gpio_put(PIN_CS, 1);
}

static void lcd_rect(int x, int y, int w, int h, uint16_t color) {
    static uint8_t row[SCREEN_W * 2];
    for (int i = 0; i < w; i++) {
        row[2 * i] = color >> 8;
        row[2 * i + 1] = color & 0xFF;
    }
    lcd_window(x, y, w, h);
    for (int i = 0; i < h; i++) lcd_send(row, w * 2);
}

static void lcd_char(int x, int y, char c, uint16_t color) {
    static uint8_t px[FONT_W * FONT_H * 2];
    if (c < FONT_FIRST || c > FONT_LAST) c = ' ';
    const uint16_t *glyph = font16x32[c - FONT_FIRST];
    int n = 0;
    for (int r = 0; r < FONT_H; r++) {
        for (int b = 15; b >= 0; b--) {
            uint16_t p = (glyph[r] >> b) & 1 ? color : BLACK;
            px[n++] = p >> 8;
            px[n++] = p & 0xFF;
        }
    }
    lcd_window(x, y, FONT_W, FONT_H);
    lcd_send(px, sizeof px);
}

static void lcd_text(int x, int y, const char *text, uint16_t color) {
    for (; *text; text++, x += FONT_W) lcd_char(x, y, *text, color);
}

// ------------------ Key labels ------------------
// Left to right. Corner labels: 4 letters at most. The rest: 5. Capitals only.
static const char *TOP_LABEL[6]    = {"AP", "HDG", "NAV", "APPR", "ALT", "VS"};
static const char *BOTTOM_LABEL[6] = {"GEAR", "FLP-", "FLP+", "LIGHT", "BRK", "VIEW"};

// Middle of each key, in screen pixels
static const int KEY_X[6] = {22, 109, 196, 284, 371, 458};

static void draw_label(int key_x, int y, const char *text) {
    int w = strlen(text) * FONT_W;
    int x = key_x - w / 2;
    if (x < 2) x = 2;                                   // stay on the screen
    if (x + w > SCREEN_W - 2) x = SCREEN_W - 2 - w;
    lcd_text(x, y, text, WHITE);
}

static void draw_screen(void) {
    lcd_rect(0, 0, SCREEN_W, SCREEN_H, BLACK);
    for (int i = 0; i < 6; i++) {
        lcd_rect(KEY_X[i] - 10, 0, 20, 5, CYAN);                // mark next to the key
        lcd_rect(KEY_X[i] - 10, SCREEN_H - 5, 20, 5, CYAN);
        draw_label(KEY_X[i], 12, TOP_LABEL[i]);
        draw_label(KEY_X[i], SCREEN_H - 12 - FONT_H, BOTTOM_LABEL[i]);
    }
    lcd_rect(0, 54, SCREEN_W, 2, GREY);
    lcd_rect(0, SCREEN_H - 56, SCREEN_W, 2, GREY);
    lcd_text((SCREEN_W - 6 * FONT_W) / 2, (SCREEN_H - FONT_H) / 2, "FLYDEK", CYAN);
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
#define MCP_OLATA 0x14
#define MCP_OLATB 0x15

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

#define NUM_BTN 7
static const uint BTN_PIN[NUM_BTN] = {2, 7, 12, 11, 13, 14, 15};
static const char *BTN_NAME[NUM_BTN] = {"knob1 push", "knob2 push", "WARN", "CAUT",
                                        "GEAR UP", "GEAR OFF", "GEAR DN"};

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


// ------------------ WARN / CAUT lights ------------------
#define BTN_WARN 2                  // places in BTN_PIN
#define BTN_CAUT 3

// Each light is on while its button is held. Writes only when something changes.
static void lights_task(void) {
    static bool warn_on, caut_on;
    bool w = btn_down[BTN_WARN], c = btn_down[BTN_CAUT];
    if (w != warn_on) { mcp_write_reg(MCP_OLATA, w ? 0x80 : 0x00); warn_on = w; }
    if (c != caut_on) { mcp_write_reg(MCP_OLATB, c ? 0x80 : 0x00); caut_on = c; }
}

// ------------------ USB HID gamepad ------------------
// Button bits (the computer shows bit 0 as "button 1"):
//   0-15  MCP keys (7 and 15 are the light pins, always off)
//   16-23 knob clicks: knob1 outer +/- = 16/17, knob1 inner = 18/19,
//                      knob2 outer +/- = 20/21, knob2 inner = 22/23
//   24-30 knob1 push, knob2 push, WARN, CAUT, GEAR UP, GEAR OFF, GEAR DN
#define PULSE_MS 25                 // one click = 25 ms press, then 25 ms release
#define PULSE_MAX_QUEUE 20

typedef struct {
    uint8_t pending;                // clicks still to send
    bool on;                        // button pressed right now
    uint32_t t;                     // when it last changed (ms)
} pulse_t;

static pulse_t enc_pulse[NUM_ENC][2];   // [encoder][0 = +, 1 = -]

static void pulse_add(pulse_t *p, int n) {
    int v = p->pending + n;
    p->pending = (v > PULSE_MAX_QUEUE) ? PULSE_MAX_QUEUE : v;
}

static void pulse_update(pulse_t *p, uint32_t now) {
    if (now - p->t < PULSE_MS) return;
    if (p->on) {
        p->on = false;
        p->t = now;
    } else if (p->pending > 0) {
        p->on = true;
        p->pending--;
        p->t = now;
    }
}

// Pack every input into one 32-bit number
static uint32_t hid_buttons(uint16_t keys) {
    uint32_t b = keys;
    for (int i = 0; i < NUM_ENC; i++) {
        if (enc_pulse[i][0].on) b |= 1u << (16 + 2 * i);
        if (enc_pulse[i][1].on) b |= 1u << (17 + 2 * i);
    }
    for (int i = 0; i < NUM_BTN; i++) {
        if (btn_down[i]) b |= 1u << (24 + i);
    }
    return b;
}

// Send a report whenever the buttons change
static void hid_task(uint16_t keys) {
    static uint32_t last_buttons;
    uint32_t buttons = hid_buttons(keys);

    if (buttons == last_buttons || !tud_hid_ready()) return;

    hid_gamepad_report_t report = {0};
    report.hat = GAMEPAD_HAT_CENTERED;
    report.buttons = buttons;
    if (tud_hid_report(0, &report, sizeof report)) last_buttons = buttons;
}

int main()
{
    // Debug text goes out on GP28 (115200 baud), because USB is now the gamepad
    stdio_uart_init_full(uart0, 115200, 28, -1);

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

    // Screen setup, scan, key chip setup, labels
    lcd_init();
    i2c_scan();
    mcp_init();
    input_init();
    draw_screen();

    // Start USB after drawing the screen, so the computer never waits for it
    tusb_init();

    uint16_t last_raw = 0xFFFF;     // previous read, for debounce
    uint16_t keys = 0;              // bit k = 1 while key k is pressed
    uint32_t next_poll = 0;

    while(true) {
        tud_task();                 // USB work: must run on every pass
        uint32_t now = to_ms_since_boot(get_absolute_time());

        // Every 10 ms, without sleeping
        if ((int32_t)(now - next_poll) >= 0) {
            next_poll = now + 10;
            uint8_t a = mcp_read_reg(MCP_GPIOA);
            uint8_t b = mcp_read_reg(MCP_GPIOB);
            uint16_t raw = ((b << 8) | a) | 0x8080;    // ignore the light pins

            // Debounce: only believe a key after two equal reads in a row
            if (raw == last_raw && (uint16_t)~raw != keys) {
                keys = ~raw;
                printf("keys: 0x%04X\n", keys);
            }
            last_raw = raw;

            lights_task();
        }

        // Knobs: each click becomes a short button press
        for (int i = 0; i < NUM_ENC; i++) {
            int n = enc_take(i);
            if (n) printf("%s: %+d\n", ENC_NAME[i], n);
            if (n > 0) pulse_add(&enc_pulse[i][0], n);
            if (n < 0) pulse_add(&enc_pulse[i][1], -n);
            pulse_update(&enc_pulse[i][0], now);
            pulse_update(&enc_pulse[i][1], now);
        }

        // Knob pushes, WARN/CAUT, gear: debug text only
        for (int i = 0; i < NUM_BTN; i++) {
            if (btn_take_pressed(i))  printf("%s down\n", BTN_NAME[i]);
            if (btn_take_released(i)) printf("%s up\n", BTN_NAME[i]);
        }

        hid_task(keys);
    }
}
