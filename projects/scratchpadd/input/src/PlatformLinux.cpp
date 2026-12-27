// Linux's pads, through evdev: the devices in /dev/input whose kernel
// driver gives them the gamepad buttons (BTN_SOUTH...), looked for once a
// second, read without waiting. Reading them needs read access to the
// device (the `input` group).
#if defined(__linux__)
#include <ScratchPadd/Input/Devices.hpp>

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <climits>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ScratchPadd::Input {

namespace {

struct Device {
  std::string path;
  int fd = -1;
  EvdevPad pad;
  std::chrono::steady_clock::time_point lastEvent{};
  Device(std::string p, int f, std::uint16_t vendor, const std::string &driver)
      : path(std::move(p)), fd(f), pad(vendor, driver) {}
  ~Device() {
    if (fd >= 0)
      close(fd);
  }
};

constexpr int kBitsPerLong = sizeof(unsigned long) * 8;
using KeyBits = unsigned long[KEY_MAX / kBitsPerLong + 1];  // a bit for each key and button
using AxisBits = unsigned long[ABS_MAX / kBitsPerLong + 1]; // and for each axis

bool hasBit(std::span<const unsigned long> bits, int bit) {
  return (bits[static_cast<std::size_t>(bit / kBitsPerLong)] >> (bit % kBitsPerLong)) & 1;
}

// The kernel's driver for an event device ("event5"), by its name in sysfs
// ("xpad", "playstation"...), or empty if it has none there
std::string driverOf(const std::string &event) {
  // (the event device's input device's own device: the USB or HID one)
  const std::string link = "/sys/class/input/" + event + "/device/device/driver";
  char target[PATH_MAX];
  const ssize_t length = readlink(link.c_str(), target, sizeof target);
  if (length <= 0)
    return {};
  const std::string driver(target, static_cast<std::size_t>(length));
  return driver.substr(driver.rfind('/') + 1);
}

// Where the pad is now, read whole: its events say only what changes
void readState(Device &device) {
  KeyBits held = {};
  ioctl(device.fd, EVIOCGKEY(sizeof held), held); // (none held, if it can't be read)
  device.pad.setState([&](int type, int code) -> std::optional<int> {
    if (type == EV_KEY)
      return hasBit(held, code);
    input_absinfo info{};
    if (ioctl(device.fd, EVIOCGABS(code), &info) < 0)
      return std::nullopt;
    return info.value;
  });
}

// A gamepad's device opened ("event5"), or nullptr
std::unique_ptr<Device> openPad(const std::string &event, const std::string &path) {
  const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0)
    return nullptr;
  KeyBits keys = {};
  AxisBits axes = {};
  input_id id{};
  if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 || !hasBit(keys, BTN_GAMEPAD) ||
      ioctl(fd, EVIOCGBIT(EV_ABS, sizeof axes), axes) < 0 || ioctl(fd, EVIOCGID, &id) < 0) {
    close(fd);
    return nullptr;
  }
  auto device = std::make_unique<Device>(path, fd, id.vendor, driverOf(event));
  // (each axis it has: EVIOCGABS answers zeros for one it hasn't)
  for (int code = 0; code <= ABS_MAX; ++code) {
    input_absinfo info{};
    if (hasBit(axes, code) && ioctl(fd, EVIOCGABS(code), &info) == 0)
      device->pad.setRange(code, {info.minimum, info.maximum});
  }
  readState(*device);
  return device;
}

} // namespace

Gamepad readPlatformPad() {
  static std::vector<std::unique_ptr<Device>> devices;
  static std::chrono::steady_clock::time_point lastLooked{};
  const auto now = std::chrono::steady_clock::now();
  if (now - lastLooked >= std::chrono::seconds(1)) {
    lastLooked = now;
    if (DIR *dir = opendir("/dev/input")) {
      while (const dirent *entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name.rfind("event", 0) != 0)
          continue;
        const std::string path = "/dev/input/" + name;
        bool known = false;
        for (const auto &device : devices)
          known = known || device->path == path;
        if (!known)
          if (auto device = openPad(name, path))
            devices.push_back(std::move(device));
      }
      closedir(dir);
    }
  }
  Device *newest = nullptr;
  for (auto it = devices.begin(); it != devices.end();) {
    Device &device = **it;
    input_event event{};
    bool gone = false;
    for (;;) {
      const ssize_t got = ::read(device.fd, &event, sizeof event);
      if (got == sizeof event) {
        if (!device.pad.apply(event.type, event.code, event.value))
          readState(device);
        device.lastEvent = now;
        continue;
      }
      gone = got < 0 && errno == ENODEV; // unplugged
      break;
    }
    if (gone) {
      it = devices.erase(it);
      continue;
    }
    if (!newest || device.lastEvent > newest->lastEvent)
      newest = &device;
    ++it;
  }
  return newest ? newest->pad.pad() : Gamepad{};
}

} // namespace ScratchPadd::Input
#endif
