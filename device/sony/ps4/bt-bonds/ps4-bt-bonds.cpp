// Adds the DualShock 4 pairings of the PS4 system software to Android.
//
// The loader stores 32 records of the Orbis registry (see
// payload/ps4-kexec-common/bond_capture.c); the kernel offers them once in
// /sys/firmware/ps4-bluetooth/bonds. This runs before Bluetooth starts and
// merges them into bt_config.conf. The record layout is the one documented by
// bond_sync.c in loreps/initramfsps4-loreps-v.
//
// A controller holds one pairing at a time, so the newest one wins: a record is
// imported only when its key differs from the last imported one. A controller
// that was paired again in Android, or removed there, is therefore left alone
// until it is paired again in the PS4 system software.
//
// Link keys and addresses never go to the log.

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <openssl/sha.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "ds4_descriptor.h"

namespace {

constexpr char kSource[] = "/sys/firmware/ps4-bluetooth/bonds";
constexpr char kConfigDir[] = "/data/misc/bluedroid";
constexpr char kConfigName[] = "/bt_config.conf";
constexpr char kStateName[] = "/ps4_orbis_bonds";
constexpr unsigned kBluetoothId = 1002;  // AID_BLUETOOTH
constexpr size_t kFileLimit = 8 * 1024 * 1024;

constexpr size_t kSlots = 32;
constexpr size_t kRecordSize = 1000;
constexpr size_t kHeaderSize = 32;
constexpr size_t kSlotSize = 8 + kRecordSize;
constexpr size_t kCaptureSize = kHeaderSize + kSlots * kSlotSize;

struct Bond {
    std::string address;  // aa:bb:cc:dd:ee:ff, as the Bluetooth stack writes it
    std::string key;      // hex in the stack's byte order
    std::string digest;
    uint16_t product;
};

struct Section {
    std::string name;
    std::vector<std::string> lines;
};

// Only root may open /dev/kmsg, so main() opens it before it changes the user.
int log_fd = -1;

void Log(const char* format, ...) {
    char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    dprintf(log_fd >= 0 ? log_fd : STDERR_FILENO, "ps4-bt-bonds: %s\n", text);
}

uint32_t Le32(const uint8_t* p) {
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24;
}

uint16_t Le16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | p[1] << 8);
}

std::string Hex(const uint8_t* data, size_t size) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < size; i++) {
        out += digits[data[i] >> 4];
        out += digits[data[i] & 15];
    }
    return out;
}

bool AllZero(const uint8_t* data, size_t size) {
    return std::all_of(data, data + size, [](uint8_t b) { return b == 0; });
}

bool ReadFd(int fd, std::string* out) {
    char buffer[4096];
    out->clear();
    for (;;) {
        ssize_t n = TEMP_FAILURE_RETRY(read(fd, buffer, sizeof(buffer)));
        if (n < 0) return false;
        if (n == 0) return true;
        out->append(buffer, n);
        if (out->size() > kFileLimit) return false;
    }
}

// A missing file is not an error: *exists tells the difference.
bool ReadFile(const std::string& path, std::string* out, bool* exists) {
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    *exists = fd >= 0;
    if (fd < 0) return errno == ENOENT;
    bool ok = ReadFd(fd, out);
    close(fd);
    return ok;
}

bool ReplaceFile(const std::string& dir, const char* name, const std::string& data) {
    std::string path = dir + name, temporary = path + ".ps4";
    unlink(temporary.c_str());
    int fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0660);
    if (fd < 0) return false;
    bool ok = fchmod(fd, 0660) == 0;
    for (size_t done = 0; ok && done < data.size();) {
        ssize_t n = TEMP_FAILURE_RETRY(write(fd, data.data() + done, data.size() - done));
        if (n <= 0) ok = false;
        else done += n;
    }
    ok = ok && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    if (!ok || rename(temporary.c_str(), path.c_str()) != 0) {
        unlink(temporary.c_str());
        return false;
    }
    int directory = open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory >= 0) {
        fsync(directory);
        close(directory);
    }
    return true;
}

bool ParseCapture(const std::string& data, std::vector<Bond>* bonds) {
    const uint8_t* capture = reinterpret_cast<const uint8_t*>(data.data());
    if (data.size() != kCaptureSize || memcmp(capture, "BONDREC1", 8) != 0 ||
        Le32(capture + 8) != 1 || Le32(capture + 16) != kSlots ||
        Le32(capture + 20) != kRecordSize) {
        return false;
    }
    for (size_t i = 0; i < kSlots; i++) {
        const uint8_t* slot = capture + kHeaderSize + i * kSlotSize;
        const uint8_t* record = slot + 8;
        if (Le32(slot) != 0x12010100u + i * 0x10000u) return false;
        if (Le32(slot + 4) != 0) continue;  // the registry has no such record
        const uint8_t* key = record + 0x10;
        uint16_t product = Le16(record + 0x2a);
        // Flag 0x2000: the key is valid. Type 2: DualShock 4.
        if (!(Le32(record + 0x24) & 0x2000) || record[0x2f] != 2 ||
            Le16(record + 0x28) != 0x054c || (product != 0x05c4 && product != 0x09cc) ||
            AllZero(record, 6) || AllZero(key, 16)) {
            continue;
        }
        Bond bond;
        char address[18];
        snprintf(address, sizeof(address), "%02x:%02x:%02x:%02x:%02x:%02x", record[5], record[4],
                 record[3], record[2], record[1], record[0]);
        bond.address = address;
        // The registry has the key as it goes over HCI; the stack keeps it
        // reversed (STREAM_TO_ARRAY16).
        uint8_t reversed[16];
        std::reverse_copy(key, key + 16, reversed);
        bond.key = Hex(reversed, sizeof(reversed));
        uint8_t digest[SHA256_DIGEST_LENGTH];
        SHA256(key, 16, digest);
        bond.digest = Hex(digest, sizeof(digest));
        bond.product = product;
        bonds->push_back(bond);
    }
    return true;
}

std::string Trim(const std::string& text) {
    size_t start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

// Same rules as the stack's LegacyConfigFile::Read, which drops the whole file
// on a bad line. Such a file is left for the stack to deal with.
bool ParseConfig(const std::string& data, std::vector<Section>* sections) {
    size_t position = 0;
    while (position < data.size()) {
        size_t end = data.find('\n', position);
        if (end == std::string::npos) end = data.size();
        std::string line = Trim(data.substr(position, end - position));
        position = end + 1;
        if (line.empty() || line[0] == '#' || line[0] == '\0') {
            if (!sections->empty() && !line.empty()) sections->back().lines.push_back(line);
        } else if (line[0] == '[') {
            if (line.back() != ']') return false;
            sections->push_back({line.substr(1, line.size() - 2), {}});
        } else {
            if (sections->empty() || line.find('=') == std::string::npos) return false;
            sections->back().lines.push_back(line);
        }
    }
    return true;
}

std::string WriteConfig(const std::vector<Section>& sections) {
    std::string out;
    for (const Section& section : sections) {
        out += "[" + section.name + "]\n";
        for (const std::string& line : section.lines) out += line + "\n";
        out += "\n";
    }
    return out;
}

Section* Find(std::vector<Section>* sections, const std::string& name) {
    for (Section& section : *sections) {
        if (strcasecmp(section.name.c_str(), name.c_str()) == 0) return &section;
    }
    return nullptr;
}

std::string* FindLine(Section* section, const std::string& key) {
    for (std::string& line : section->lines) {
        if (line[0] != '#' && Trim(line.substr(0, line.find('='))) == key) return &line;
    }
    return nullptr;
}

void Set(Section* section, const std::string& key, const std::string& value) {
    std::string text = key + " = " + value;
    if (std::string* line = FindLine(section, key)) *line = text;
    else section->lines.push_back(text);
}

void Merge(std::vector<Section>* sections, const Bond& bond) {
    // The stack discards a file without an Adapter section.
    if (!Find(sections, "Adapter")) {
        sections->insert(sections->begin(), {"Adapter", {"DiscoveryTimeout = 120"}});
    }
    if (!Find(sections, bond.address)) sections->push_back({bond.address, {}});
    Section* device = Find(sections, bond.address);

    Set(device, "LinkKey", bond.key);
    Set(device, "LinkKeyType", "4");  // unauthenticated combination key
    Set(device, "PinLength", "0");
    if (FindLine(device, "HidDescriptor")) return;  // paired in Android before

    Set(device, "Name", "Wireless Controller");
    Set(device, "DevClass", "9480");  // 0x2508: peripheral, gamepad
    Set(device, "DevType", "1");      // BR/EDR
    Set(device, "AddrType", "0");
    // HID and PnP Information
    Set(device, "Service",
        "00001124-0000-1000-8000-00805f9b34fb 00001200-0000-1000-8000-00805f9b34fb");
    Set(device, "HidDbVersion", "1");
    // Virtual cable, reconnect initiate, battery power, remote wake
    Set(device, "HidAttrMask", std::to_string(0x01 | 0x04 | 0x10 | 0x20));
    Set(device, "HidSubClass", "8");
    Set(device, "HidAppId", "0");
    Set(device, "HidVendorId", std::to_string(0x054c));
    Set(device, "HidProductId", std::to_string(bond.product));
    Set(device, "HidVersion", std::to_string(0x0100));
    Set(device, "HidCountryCode", "0");
    Set(device, "HidSSRMaxLatency", "65535");
    Set(device, "HidSSRMinTimeout", "65535");
    Set(device, "HidDescriptor", Hex(kDs4Descriptor, sizeof(kDs4Descriptor)));
    Set(device, "HidReConnectAllowed", "1");
}

int Import(int source, const std::string& dir) {
    std::string data;
    std::vector<Bond> bonds;
    if (!ReadFd(source, &data)) {
        Log("cannot read the pairings: %s", strerror(errno));
        return 1;
    }
    if (!ParseCapture(data, &bonds)) {
        Log("the pairings from the PS4 system software are not understood");
        return 1;
    }

    std::string text;
    bool exists;
    std::map<std::string, std::string> state;
    if (!ReadFile(dir + kStateName, &text, &exists)) {
        Log("cannot read the import state: %s", strerror(errno));
        return 1;
    }
    for (size_t position = 0; exists && position < text.size();) {
        size_t end = std::min(text.find('\n', position), text.size());
        std::string line = text.substr(position, end - position);
        size_t space = line.find(' ');
        if (space != std::string::npos) state[line.substr(0, space)] = line.substr(space + 1);
        position = end + 1;
    }

    std::vector<Section> sections;
    std::string config;
    if (!ReadFile(dir + kConfigName, &config, &exists)) {
        Log("cannot read the pairing file: %s", strerror(errno));
        return 1;
    }
    if (exists && !ParseConfig(config, &sections)) {
        Log("the pairing file is damaged, leaving it alone");
        return 1;
    }

    size_t imported = 0;
    for (const Bond& bond : bonds) {
        auto known = state.find(bond.address);
        if (known != state.end() && known->second == bond.digest) continue;
        Merge(&sections, bond);
        state[bond.address] = bond.digest;
        imported++;
    }
    if (imported) {
        std::string new_state;
        for (const auto& [address, digest] : state) new_state += address + " " + digest + "\n";
        // Pairing file first: if the state is lost, the import only repeats.
        if (!ReplaceFile(dir, kConfigName, WriteConfig(sections)) ||
            !ReplaceFile(dir, kStateName, new_state)) {
            Log("cannot save the pairings: %s", strerror(errno));
            return 1;
        }
    }
    Log("%zu DualShock 4 pairing(s) from the PS4 system software, %zu new", bonds.size(), imported);
    return 0;
}

}  // namespace

// Without arguments: the device. With SOURCE DIRECTORY: the host test.
int main(int argc, char** argv) {
    if (argc != 1 && argc != 3) return 2;
    if (argc == 1) log_fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    int source = open(argc == 3 ? argv[1] : kSource, O_RDONLY | O_CLOEXEC);
    if (source < 0) {
        if (errno == ENOENT) return 0;
        Log("cannot open the pairings: %s", strerror(errno));
        return 1;
    }
    if (argc == 1) {
        // Only opening the source and the log needs root; the files belong to bluetooth.
        gid_t group = kBluetoothId;
        if (setgroups(1, &group) != 0 || setresgid(group, group, group) != 0 ||
            setresuid(kBluetoothId, kBluetoothId, kBluetoothId) != 0) {
            Log("cannot change to the bluetooth user: %s", strerror(errno));
            return 1;
        }
    }
    int status = Import(source, argc == 3 ? argv[2] : kConfigDir);
    close(source);
    return status;
}
