#include "usb_session.h"
#include "usb_owner.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include <cstring>
#include <cstdio>
#define PROGMEM
#include "../../../../lib/TFT_eSPI/Fonts/glcdfont.c"
#undef PROGMEM

#if !CONFIG_IDF_TARGET_ESP32S3 || !CONFIG_ESP_CONSOLE_NONE || CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG_ENABLED || CONFIG_USJ_ENABLE_USB_SERIAL_JTAG
#error Standalone S3 diagnostic requires diagnostic.defaults and no USB console
#endif

extern "C" Bw16Transport *bw16PhysicalTransport();
static spi_device_handle_t lcd;
static uint32_t ms() { return esp_timer_get_time() / 1000; }
static void pauseMs(unsigned n) { vTaskDelay(pdMS_TO_TICKS(n) + 1); }

static void writeLcd(bool data, const void *buf, unsigned size) {
    ESP_ERROR_CHECK(gpio_set_level(GPIO_NUM_16, data));
    spi_transaction_t t{};
    t.length = size * 8;
    t.tx_buffer = buf;
    ESP_ERROR_CHECK(spi_device_polling_transmit(lcd, &t));
}
static void cmd(uint8_t op) { writeLcd(false, &op, 1); }
static void output(gpio_num_t pin, int level) {
    ESP_ERROR_CHECK(gpio_set_level(pin, level));
    ESP_ERROR_CHECK(gpio_set_direction(pin, GPIO_MODE_OUTPUT));
}
static void displayInit() {
    output(GPIO_NUM_21, 0);
    output(GPIO_NUM_12, 1);
    output(GPIO_NUM_13, 1);
    output(GPIO_NUM_44, 1);
    output(GPIO_NUM_16, 0);
    spi_bus_config_t bus{};
    bus.mosi_io_num = 9;
    bus.miso_io_num = bus.quadwp_io_num = bus.quadhd_io_num = -1;
    bus.sclk_io_num = 11;
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    spi_device_interface_config_t dev{};
    dev.clock_speed_hz = 10000000;
    dev.spics_io_num = 41;
    dev.queue_size = 1;
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev, &lcd));
    cmd(0x01); pauseMs(150);
    cmd(0x11); pauseMs(150);
    const uint8_t format = 0x55;
    cmd(0x3a); writeLcd(true, &format, 1);
    cmd(0x21); cmd(0x29);
}

// Portrait ST7789, 35-column offset. One 13-character line per event.
static void line(unsigned row, const char *msg) {
    uint8_t x[] = {0,35,0,204};
    unsigned y0 = row * 20;
    uint8_t y[] = {uint8_t(y0>>8), uint8_t(y0), uint8_t((y0+19)>>8), uint8_t(y0+19)};
    cmd(0x2a); writeLcd(true,x,4);
    cmd(0x2b); writeLcd(true,y,4);
    cmd(0x2c);
    unsigned n = strlen(msg);
    for (unsigned r = 0; r < 20; ++r) {
        uint16_t pixels[170]{};
        for (unsigned i = 0; i < n && i < 13 && r < 16; ++i)
            for (unsigned j = 0; j < 10; ++j)
                if (font[unsigned(msg[i])*5+j/2] & (1u<<(r/2))) pixels[6+i*12+j] = 0xffff;
        writeLcd(true, pixels, sizeof pixels);
    }
}

extern "C" void app_main() {
    displayInit();
    for (int row=0; row<16; ++row) line(row, "");
    line(0, "BW16 0.9.5");
    line(1, "NO CONSOLE");
    output(GPIO_NUM_21, 1);
    auto *io = bw16PhysicalTransport();
    if (!io) {
        line(2, "HOST LOCKED");
        line(3, "NO USB TEST");
        return;
    }
    // Unreachable in this checkpoint. The dedicated image has no other USB clients.
    if (!boardUsbOwner().release(UsbOwner::Role::Console)) {
        line(2, "OWNER FAULT");
        return;
    }
    Bw16Session s(*io);
    static Bw16SerialNet records[64];
    bool requested = false;
    uint32_t started = ms();
    s.start(started);
    line(2, "HOST INIT");
    int last = -1;
    while (ms()-started < 45000) {
        s.poll(ms());
        auto state = s.state();
        using S = Bw16Session::State;
        if (state == S::Error || s.fault() == Bw16Session::Fault::Removed) break;
        if (last != int(state)) {
            last = int(state);
            if (state == S::Waiting) line(3, "WAIT CH340");
            if (state == S::Connecting) line(4, "CH340 FOUND");
            if (state == S::Connected && !requested) {
                line(5, "PING INFO OK");
                requested = s.scan(ms(), records, 64);
                if (!requested) break;
                line(6, "SCAN 5");
            } else if (state == S::Connected) {
                char text[14];
                snprintf(text, sizeof text, "NETS %u", unsigned(s.count()) % 100);
                line(7, text);
                line(8, "WAIT REMOVAL");
            }
        }
        pauseMs(5);
    }
    char result[14];
    snprintf(result, sizeof result, "FAULT %u", unsigned(s.fault()) % 100);
    line(9, s.fault() == Bw16Session::Fault::Removed ? "REMOVED" :
            s.fault() == Bw16Session::Fault::None ? "TIME LIMIT" : result);
    s.stop();
    line(10, io->healthy() && boardUsbOwner().current() == UsbOwner::Role::Free ?
             "RELEASED" : "RESET NEEDED");
}
