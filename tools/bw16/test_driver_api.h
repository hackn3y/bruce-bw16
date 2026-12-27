#pragma once
#if !defined(BW16_MOCK_DRIVERS) || defined(ESP_PLATFORM) || defined(ARDUINO) || defined(__XTENSA__)
#error This shim is for desktop tests only
#endif
#define BW16_FAKE_API_ACTIVE
#include <cassert>
#include <string>
#include <cstring>
#include <algorithm>

// No SDK symbols or USB calls are linked. Drive the real adapter deterministically.
using esp_err_t = int;
using StreamBufferHandle_t = std::string *;
using SemaphoreHandle_t = bool *;
struct usb_device_desc_t { uint16_t idVendor, idProduct; };
using usb_device_handle_t = usb_device_desc_t *;
using cdc_acm_dev_hdl_t = usb_device_handle_t;
struct usb_host_config_t { bool root_port_unpowered; int intr_flags; };
struct cdc_acm_host_dev_event_data_t { int type; };
struct cdc_acm_host_driver_config_t {
    int driver_task_stack_size, driver_task_priority, xCoreID;
    void (*new_dev_cb)(usb_device_handle_t);
};
struct cdc_acm_host_device_config_t {
    int connection_timeout_ms, out_buffer_size, in_buffer_size;
    bool (*data_cb)(const uint8_t *, size_t, void *);
    void (*event_cb)(const cdc_acm_host_dev_event_data_t *, void *);
    void *user_arg;
};
struct cdc_acm_line_coding_t { unsigned dwDTERate, bDataBits, bParityType, bCharFormat; };
enum { ESP_OK, ESP_ERR_NOT_FINISHED, ESP_ERR_TIMEOUT, ESP_ERR_NOT_FOUND, ESP_INTR_FLAG_LEVEL1,
       CDC_ACM_HOST_DEVICE_DISCONNECTED, CDC_ACM_HOST_ERROR, USB_HOST_LIB_EVENT_FLAGS_ALL_FREE = 2,
       pdPASS = 1, tskNO_AFFINITY = -1, NANJING_QINHENG_MICROE_VID = 0x1a86, CH340_PID_1 = 0x7523 };

struct FakeDriver {
    enum Failure { None, Host, Task, Cdc, Root, Tx, Uninstall } failure = None;
    int rootStarts = 0;
    bool allow = false, host = false, cdc = false, dev = false, done = false, stream = false;
    void (*worker)(void *) = nullptr;
    void *ctx = nullptr;
    std::string input, command;
    usb_device_desc_t desc{0x1a86, 0x7523};
    cdc_acm_host_driver_config_t config{};
    cdc_acm_host_device_config_t callbacks{};
    void receive(const std::string &s) {
        assert(dev);
        callbacks.data_cb(reinterpret_cast<const uint8_t *>(s.data()), s.size(), callbacks.user_arg);
    }
} fake;
#ifdef BW16_STANDALONE_DIAGNOSTIC
static int usb_host_lib_set_root_port_power(bool enable) {
    assert(enable && fake.allow && fake.host && fake.cdc && fake.worker);
    ++fake.rootStarts;
    return fake.failure == FakeDriver::Root ? ESP_ERR_TIMEOUT : ESP_OK;
}
#endif
static bool hardwareApproved() { return fake.allow; }
static int pdMS_TO_TICKS(int ms) { return ms; }
static StreamBufferHandle_t xStreamBufferCreate(int n, int) {
    assert(n == 4096 && !fake.stream);
    fake.stream = true;
    return &fake.input;
}
static size_t xStreamBufferSend(StreamBufferHandle_t b, const uint8_t *p, size_t n, int) {
    n = std::min(n, 4096 - b->size());
    b->append(reinterpret_cast<const char *>(p), n);
    return n;
}
static size_t xStreamBufferReceive(StreamBufferHandle_t b, uint8_t *p, size_t n, int) {
    n = std::min(n, b->size());
    memcpy(p, b->data(), n);
    b->erase(0, n);
    return n;
}
static int xStreamBufferReset(StreamBufferHandle_t b) { b->clear(); return pdPASS; }
static void vStreamBufferDelete(StreamBufferHandle_t b) { b->clear(); fake.stream = false; }
static SemaphoreHandle_t xSemaphoreCreateBinary() { fake.done = false; return &fake.done; }
static void xSemaphoreGive(bool *flag) { *flag = true; }
static bool xSemaphoreTake(bool *flag, int wait) {
    assert(wait == 2000 && fake.worker);
    fake.worker(fake.ctx);
    fake.worker = nullptr;
    return *flag;
}
static void vSemaphoreDelete(bool *) {}
static void vTaskDelete(void *) {}
static int xTaskCreate(void (*fn)(void *), const char *, int, void *ctx, int, void *) {
    if (fake.failure == FakeDriver::Task) return 0;
    fake.worker = fn;
    fake.ctx = ctx;
    return pdPASS;
}
static int usb_host_install(usb_host_config_t *cfg) {
    assert(!fake.host && cfg->root_port_unpowered);
    fake.host = fake.failure != FakeDriver::Host;
    return fake.host ? ESP_OK : -1;
}
static int usb_host_device_free_all() { assert(!fake.cdc); return ESP_ERR_NOT_FINISHED; }
static int usb_host_lib_handle_events(int, uint32_t *flags) {
    *flags = USB_HOST_LIB_EVENT_FLAGS_ALL_FREE;
    return ESP_OK;
}
static int usb_host_uninstall() {
    assert(fake.host && !fake.cdc && !fake.worker);
    if (fake.failure == FakeDriver::Uninstall) return -1;
    fake.host = false;
    return ESP_OK;
}
static int cdc_acm_host_install(cdc_acm_host_driver_config_t *cfg) {
    assert(fake.host && fake.worker);
    fake.config = *cfg;
    fake.cdc = fake.failure != FakeDriver::Cdc;
    return fake.cdc ? ESP_OK : -1;
}
static int cdc_acm_host_uninstall() { assert(!fake.dev); fake.cdc = false; return ESP_OK; }
static int usb_host_get_device_descriptor(usb_device_handle_t h, const usb_device_desc_t **d) {
    *d = h;
    return ESP_OK;
}
static int ch34x_vcp_open(int pid, int iface, cdc_acm_host_device_config_t *cfg, cdc_acm_dev_hdl_t *dev) {
    assert(fake.cdc && !fake.dev && pid == 0x7523 && !iface && cfg->connection_timeout_ms == 100);
    fake.callbacks = *cfg;
    fake.dev = true;
    *dev = &fake.desc;
    return ESP_OK;
}
static int cdc_acm_host_close(cdc_acm_dev_hdl_t) { assert(fake.dev); fake.dev = false; return ESP_OK; }
static int cdc_acm_host_line_coding_set(cdc_acm_dev_hdl_t, cdc_acm_line_coding_t *c) {
    assert(c->dwDTERate == 115200 && c->bDataBits == 8 && !c->bParityType && !c->bCharFormat);
    return ESP_OK;
}
static int cdc_acm_host_data_tx_blocking(cdc_acm_dev_hdl_t, const uint8_t *p, size_t n, int wait) {
    assert(fake.dev && wait == 150);
    fake.command.assign(reinterpret_cast<const char *>(p), n);
    return fake.failure == FakeDriver::Tx ? ESP_ERR_TIMEOUT : ESP_OK;
}
