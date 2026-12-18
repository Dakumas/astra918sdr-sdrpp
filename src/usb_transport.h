#pragma once
#include "cmx918_protocol.h"
#include <memory>
namespace cmx {
// Firmware RF reconfiguration can take eight seconds, plus relay/reset delays.
constexpr unsigned control_timeout_ms = 15000;
struct Transport {
  virtual ~Transport() = default;
  virtual void write_control(const Bytes &) = 0;
  virtual Bytes read_control(size_t maximum, unsigned timeout_ms) = 0;
  virtual Bytes read_iq(size_t maximum, unsigned timeout_ms) = 0;
  /// Antrasis I/Q endpointas (0x86). TCP simuliatorius jo neturi -- tada
  /// grąžinamas tuščias rinkinys.
  virtual Bytes read_iq_second(size_t maximum, unsigned timeout_ms) {
    (void)maximum;
    (void)timeout_ms;
    return {};
  }
  /// Treciasis I/Q endpointas (0x87) -- 120k int16 su 3 EP.
  virtual Bytes read_iq_third(size_t maximum, unsigned timeout_ms) {
    (void)maximum;
    (void)timeout_ms;
    return {};
  }
  /// Ar irenginys turi du (tris) I/Q srautus (USB); simuliatorius -- ne.
  virtual bool has_second_iq() const { return false; }
  virtual bool has_third_iq() const { return false; }
};
struct DeviceInfo {
  std::string serial, label;
  bool present = true;
};
std::vector<DeviceInfo> enumerate_usb();
std::unique_ptr<Transport> open_usb(const std::string &serial);
std::unique_ptr<Transport> open_tcp(const std::string &address);
std::string simulator_cat(const std::string &address,
                          const std::string &command);
} // namespace cmx
