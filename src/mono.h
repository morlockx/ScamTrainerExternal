// developed by morlock
// Resolves Mono classes and fields BY NAME from outside the game, so normal game
// updates do not break the trainer. The struct offsets below were taken from the
// mono-2.0-bdwgc.dll that ships with the game (Unity 6000.3.26f1).
#pragma once
#include "process.h"
#include <map>

class Mono {
    // MonoClass
    static constexpr int kParent = 0x30, kName = 0x48, kNamespace = 0x50, kVtableSize = 0x5C,
                         kFields = 0x98, kRuntimeInfo = 0xD0, kFieldCount = 0x100, kNextInCache = 0x108,
                         kClassKind = 0x1B;
    // MonoImage
    static constexpr int kImageName = 0x30, kClassCache = 0x4D0, kHashSize = 0x18, kHashTable = 0x20;
    // Others
    static constexpr int kAssemblyImage = 0x60, kDomainId = 0x94, kVtableFlags = 0x30, kVtableSlots = 0x48;

    const Process& p;
    std::map<std::string, ptr> exports;
    std::map<std::string, ptr> images;
    std::map<std::string, ptr> classes;
    std::map<std::string, int> offsets;
    int domainId = 0;

    void ReadExports(ptr base) {
        auto nt = base + p.Read<uint32_t>(base + 0x3C);
        auto dir = base + p.Read<uint32_t>(nt + 24 + 112);
        IMAGE_EXPORT_DIRECTORY d = p.Read<IMAGE_EXPORT_DIRECTORY>(dir);
        if (!d.NumberOfNames || d.NumberOfNames > 20000) return;
        std::vector<uint32_t> names(d.NumberOfNames), funcs(d.NumberOfFunctions);
        std::vector<uint16_t> ords(d.NumberOfNames);
        p.ReadRaw(base + d.AddressOfNames, names.data(), names.size() * 4);
        p.ReadRaw(base + d.AddressOfFunctions, funcs.data(), funcs.size() * 4);
        p.ReadRaw(base + d.AddressOfNameOrdinals, ords.data(), ords.size() * 2);
        for (size_t i = 0; i < names.size(); i++) {
            std::string n = p.ReadStr(base + names[i]);
            if (n.rfind("mono_", 0) == 0 && ords[i] < funcs.size()) exports[n] = base + funcs[ords[i]];
        }
    }

    bool Matches(const char* fn, std::initializer_list<uint8_t> sig) {
        auto it = exports.find(fn);
        if (it == exports.end()) return false;
        std::vector<uint8_t> b(sig.size());
        return p.ReadRaw(it->second, b.data(), b.size()) && std::equal(sig.begin(), sig.end(), b.begin());
    }

    // Address of the global used by the first "mov reg, [rip+rel32]" with the given opcode.
    ptr GlobalIn(const char* fn, uint8_t modrm) {
        uint8_t b[128];
        auto it = exports.find(fn);
        if (it == exports.end() || !p.ReadRaw(it->second, b, sizeof(b))) return 0;
        for (int i = 0; i + 7 <= (int)sizeof(b); i++)
            if (b[i] == 0x48 && b[i + 1] == 0x8B && b[i + 2] == modrm) {
                int32_t rel;
                memcpy(&rel, b + i + 3, 4);
                return it->second + i + 7 + rel;
            }
        return 0;
    }

    // Generic instances (kind 3) keep their fields but take the count from the definition.
    int FieldCount(ptr k) const {
        int kind = p.Read<uint8_t>(k + kClassKind) & 7;
        if (kind == 3) k = p.Read<ptr>(p.Read<ptr>(k + 0xF0));
        else if (kind != 1 && kind != 2) return 0;
        int n = p.Read<int>(k + kFieldCount);
        return n > 0 && n < 4096 ? n : 0;
    }

public:
    std::string error;
    explicit Mono(const Process& proc) : p(proc) {}

    bool Init() {
        exports.clear(); images.clear(); classes.clear(); offsets.clear();
        ptr base = p.Module(L"mono-2.0-bdwgc.dll");
        if (!base) { error = "Waiting for the game to load..."; return false; }
        ReadExports(base);

        // Refuse to touch anything if the engine was updated and the layout moved.
        if (!Matches("mono_class_get_name",      {0x48, 0x8B, 0x41, kName, 0xC3}) ||
            !Matches("mono_class_get_namespace", {0x48, 0x8B, 0x41, kNamespace, 0xC3}) ||
            !Matches("mono_class_get_parent",    {0x48, 0x8B, 0x41, kParent, 0xC3}) ||
            !Matches("mono_assembly_get_image",  {0x48, 0x8B, 0x41, kAssemblyImage, 0xC3}) ||
            !Matches("mono_image_get_name",      {0x48, 0x8B, 0x41, kImageName, 0xC3})) {
            error = "Unsupported Mono version (game engine updated)";
            return false;
        }
        ptr domain = p.Read<ptr>(GlobalIn("mono_get_root_domain", 0x05));
        domainId = p.Read<int>(domain + kDomainId);
        ptr node = p.Read<ptr>(GlobalIn("mono_assembly_foreach", 0x0D));
        for (int i = 0; node && i < 2048; i++, node = p.Read<ptr>(node + 8)) {
            ptr image = p.Read<ptr>(p.Read<ptr>(node) + kAssemblyImage);
            images[p.ReadStr(p.Read<ptr>(image + kImageName))] = image;
        }
        if (!domain || images.empty()) { error = "Waiting for Mono..."; return false; }
        error.clear();
        return true;
    }

    // Only finds classes the game has already loaded; misses are retried later.
    ptr Class(const std::string& image, const std::string& fullName) {
        auto it = classes.find(fullName);
        if (it != classes.end()) return it->second;
        auto im = images.find(image);
        if (im == images.end()) return 0;
        ptr cache = im->second + kClassCache;
        int size = p.Read<int>(cache + kHashSize);
        if (size <= 0 || size > 1000000) return 0;
        std::vector<ptr> buckets(size);
        if (!p.ReadRaw(p.Read<ptr>(cache + kHashTable), buckets.data(), size * sizeof(ptr))) return 0;
        ptr found = 0;
        for (ptr k : buckets)
            for (int guard = 0; k && guard < 4096; guard++, k = p.Read<ptr>(k + kNextInCache))
                if (FullName(k) == fullName) found = k;
        if (found) classes[fullName] = found;
        return found;
    }

    std::string FullName(ptr klass) const {
        std::string ns = p.ReadStr(p.Read<ptr>(klass + kNamespace)), n = p.ReadStr(p.Read<ptr>(klass + kName));
        return ns.empty() ? n : ns + "." + n;
    }

    // Object -> vtable -> class
    ptr ClassOf(ptr object) const { return p.Read<ptr>(p.Read<ptr>(object)); }

    // Field offset by name, searching base classes too. -1 when missing.
    int Field(ptr klass, const std::string& name) {
        std::string key = std::to_string(klass) + ":" + name;
        auto it = offsets.find(key);
        if (it != offsets.end()) return it->second;
        for (ptr k = klass; k; k = p.Read<ptr>(k + kParent)) {
            ptr f = p.Read<ptr>(k + kFields);
            int n = FieldCount(k);
            for (int i = 0; f && i < n; i++, f += 0x20)
                if (p.ReadStr(p.Read<ptr>(f + 8)) == name) return offsets[key] = p.Read<int>(f + 0x18);
        }
        return -1;
    }

    // Address of a field inside an object, or 0.
    ptr At(ptr object, const std::string& field) {
        if (!object) return 0;
        int o = Field(ClassOf(object), field);
        return o < 0x10 ? 0 : object + o;
    }

    // Address of a static field, or 0 when the class is not initialised yet.
    ptr Static(ptr klass, const std::string& field) {
        if (!klass) return 0;
        ptr info = p.Read<ptr>(klass + kRuntimeInfo);
        if (!info) return 0;
        // Usually the root domain, but Unity may run scripts in a child domain.
        int maxDomain = p.Read<uint16_t>(info);
        ptr vt = domainId <= maxDomain ? p.Read<ptr>(info + 8 + 8ull * domainId) : 0;
        for (int d = 0; !vt && d <= maxDomain && d < 16; d++) vt = p.Read<ptr>(info + 8 + 8ull * d);
        if (!vt || !(p.Read<uint8_t>(vt + kVtableFlags) & 4)) return 0;
        ptr data = p.Read<ptr>(vt + kVtableSlots + 8ull * p.Read<int>(klass + kVtableSize));
        int o = Field(klass, field);
        return data && o >= 0 ? data + o : 0;
    }

    template <class T> T Get(ptr object, const std::string& field) {
        ptr a = At(object, field);
        return a ? p.Read<T>(a) : T{};
    }
    template <class T> bool Set(ptr object, const std::string& field, T v) {
        ptr a = At(object, field);
        return a && p.Write<T>(a, v);
    }
};
