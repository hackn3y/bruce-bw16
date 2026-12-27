#if BW16_USB_POC
#include "usb_session.h"
#include "usb_owner.h"
#if defined(BW16_MOCK_DRIVERS) && !defined(ESP_PLATFORM) && !defined(ARDUINO) && !defined(__XTENSA__)
#include "test_driver_api.h"
#else
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "usb/usb_host.h"
#include "usb/cdc_acm_host.h"
#include "usb/vcp_ch34x.h"
#endif
#include <cstring>

namespace {
// Keep the locked branch measurable under LTO. Only the native fake API
// provides its own approval function. No runtime setting can open this gate.
#ifndef BW16_FAKE_API_ACTIVE
[[gnu::noipa]] bool hardwareApproved() { return bw16HardwareValidated; }
#endif
static_assert(CH340_PID_1 == 0x7523 && NANJING_QINHENG_MICROE_VID == 0x1A86);

// One owner task for the entire session, including CDC install/uninstall.
// Static lifetime protects callback context if cleanup needs reboot recovery.
class Ch340 final : public Bw16Transport {
    StreamBufferHandle_t rx = nullptr;
    SemaphoreHandle_t stopped = nullptr;
    cdc_acm_dev_hdl_t device = nullptr;
    std::atomic<bool> attached{false}, removed{false}, failed{false}, stopping{false};
    bool leased = false, installed = false, daemon = false, cdc = false;

    static void discover(usb_device_handle_t handle);
    static bool receive(const uint8_t *bytes, size_t n, void *arg) {
        auto &self = *static_cast<Ch340 *>(arg);
        if (n && xStreamBufferSend(self.rx, bytes, n, 0) != n) self.failed = true;
        return true;
    }
    static void event(const cdc_acm_host_dev_event_data_t *e, void *arg) {
        auto &self = *static_cast<Ch340 *>(arg);
        if (e->type == CDC_ACM_HOST_DEVICE_DISCONNECTED) {
            self.attached = false;
            self.removed = true; // preserve even if discovery races poll()
        } else if (e->type == CDC_ACM_HOST_ERROR) self.failed = true;
    }
    static void events(void *arg) {
        auto &self = *static_cast<Ch340 *>(arg);
        bool draining = false;
        for (;;) {
            if (self.stopping && !draining) {
                esp_err_t err = usb_host_device_free_all();
                if (err == ESP_OK) break;
                if (err != ESP_ERR_NOT_FINISHED) { self.failed = true; break; }
                draining = true;
            }
            uint32_t flags = 0;
            esp_err_t err = usb_host_lib_handle_events(pdMS_TO_TICKS(25), &flags);
            if (err != ESP_OK && err != ESP_ERR_TIMEOUT) { self.failed = true; break; }
            if (draining && (flags & USB_HOST_LIB_EVENT_FLAGS_ALL_FREE)) break;
        }
        xSemaphoreGive(self.stopped);
        vTaskDelete(nullptr);
    }
    void quarantine() {
        failed = true;
        boardUsbOwner().retireHost();
        leased = false;
    }
public:
    bool healthy() const override { return !failed.load(); }
    bool begin() override {
        if (!hardwareApproved() || !boardUsbOwner().claim(UsbOwner::Role::Host)) return false;
        leased = true;
        attached = removed = failed = stopping = false;
        rx = xStreamBufferCreate(4096, 1);
        stopped = xSemaphoreCreateBinary();
        if (!rx || !stopped) return false;
        usb_host_config_t host{};
        host.root_port_unpowered = true; // never request port power in this POC
        host.intr_flags = ESP_INTR_FLAG_LEVEL1;
        if (usb_host_install(&host) != ESP_OK) return false;
        installed = true;
        if (xTaskCreate(events, "bw16-host", 4096, this, 5, nullptr) != pdPASS) return false;
        daemon = true;
        cdc_acm_host_driver_config_t cfg{};
        cfg.driver_task_stack_size = 4096;
        cfg.driver_task_priority = 6;
        cfg.xCoreID = tskNO_AFFINITY;
        cfg.new_dev_cb = discover;
        cdc = cdc_acm_host_install(&cfg) == ESP_OK;
#if defined(BW16_STANDALONE_DIAGNOSTIC)
        // IDF cannot enumerate on an unpowered logical root port. Only a future
        // reviewed standalone build may start it. This does not control the BQ25896.
        if (!cdc || !hardwareApproved()) return false;
        return usb_host_lib_set_root_port_power(true) == ESP_OK;
#else
        return cdc;
#endif
    }
    bool present(uint16_t vid, uint16_t pid) override {
        if (removed.exchange(false)) return false;
        return vid == NANJING_QINHENG_MICROE_VID && pid == CH340_PID_1 && attached;
    }
    Result open() override {
        if (!cdc || failed || !attached) return Result::Failed;
        cdc_acm_host_device_config_t cfg{};
        cfg.connection_timeout_ms = 100;
        cfg.out_buffer_size = 64;
        cfg.in_buffer_size = 256;
        cfg.data_cb = receive;
        cfg.event_cb = event;
        cfg.user_arg = this;
        esp_err_t err = ch34x_vcp_open(CH340_PID_1, 0, &cfg, &device);
        if (err == ESP_ERR_NOT_FOUND || err == ESP_ERR_TIMEOUT) return Result::Pending;
        return err == ESP_OK ? Result::Ready : Result::Failed;
    }
    bool configure(uint32_t baud, unsigned bits, char parity, unsigned stops) override {
        if (!device || baud != 115200 || bits != 8 || parity != 'N' || stops != 1) return false;
        cdc_acm_line_coding_t coding{};
        coding.dwDTERate = baud;
        coding.bDataBits = bits; // parity and stop encoding zero means N,1
        return cdc_acm_host_line_coding_set(device, &coding) == ESP_OK;
    }
    bool send(const char *cmd) override {
        if (!device || !cmd || failed || removed) return false;
        size_t n = strnlen(cmd, 65);
        return n && n <= 64 && cdc_acm_host_data_tx_blocking(
            device, reinterpret_cast<const uint8_t *>(cmd), n, 150) == ESP_OK;
    }
    int read(uint8_t *buf, size_t size) override {
        if (!device || failed || removed) return -1;
        return int(xStreamBufferReceive(rx, buf, size, 0));
    }
    void close() override {
        if (!leased) return;
        if (device && cdc_acm_host_close(device) != ESP_OK) return quarantine();
        device = nullptr;
        if (rx && xStreamBufferReset(rx) != pdPASS) failed = true;
    }
    void end() override {
        if (!leased) return;
        if (device) close();
        if (!leased) return;
        if (cdc && cdc_acm_host_uninstall() != ESP_OK) return quarantine();
        cdc = false;
        if (daemon) {
            stopping = true;
            if (!xSemaphoreTake(stopped, pdMS_TO_TICKS(2000))) return quarantine();
            daemon = false;
        }
        if (installed && usb_host_uninstall() != ESP_OK) return quarantine();
        installed = false;
        if (stopped) vSemaphoreDelete(stopped);
        if (rx) vStreamBufferDelete(rx);
        rx = nullptr;
        stopped = nullptr;
        boardUsbOwner().release(UsbOwner::Role::Host);
        leased = false;
    }
};

// A global polymorphic instance roots its vtable (and much of libusb)
// even in the mock image. Keep it reachable only from the driver factory.
Ch340 &instance() {
    static Ch340 adapter;
    return adapter;
}

void Ch340::discover(usb_device_handle_t handle) {
    const usb_device_desc_t *desc = nullptr;
    if (usb_host_get_device_descriptor(handle, &desc) == ESP_OK &&
        desc->idVendor == NANJING_QINHENG_MICROE_VID && desc->idProduct == CH340_PID_1)
        instance().attached = true;
}
} // namespace

// No menu or startup path calls this factory.
extern "C" Bw16Transport *bw16PhysicalTransport() {
    return hardwareApproved() ? &instance() : nullptr;
}
#endif
