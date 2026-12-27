#pragma once
#include <atomic>

// Authorizations are exclusive. A caller must quiesce the old stack
// before releasing it. Recovery cannot be cleared without a new boot.
class UsbOwner {
public:
    enum class Role { Free, Console, TinyUsb, Hid, Host, Recovery };
    explicit UsbOwner(Role boot = Role::Console) : role(boot) {}
    Role current() const { return role.load(); }
    bool claim(Role next) {
        Role expected = Role::Free;
        return next != Role::Free && role.compare_exchange_strong(expected, next);
    }
    bool release(Role expected) {
        return expected != Role::Recovery && expected != Role::Free &&
               role.compare_exchange_strong(expected, Role::Free);
    }
    bool retireHost() {
        Role expected = Role::Host;
        return role.compare_exchange_strong(expected, Role::Recovery);
    }
private:
    std::atomic<Role> role;
};

inline UsbOwner &boardUsbOwner() {
    static UsbOwner owner; // normal boot reserves hardware CDC
    return owner;
}

constexpr bool bw16HardwareValidated = false;
static_assert(!bw16HardwareValidated, "Physical USB is excluded from this milestone");
