// Compiled shaders kept from one start to the next, on Direct3D 12.
//
// wgpu turns our WGSL into HLSL and has Microsoft's DXC compile it at every start, about a second for all programs, and again in the middle of the game when a
// setting asks for other ones. It has no cache of its own there. But it is told the path of dxcompiler.dll and asks that file for DxcCreateInstance: it gets the
// path of this program instead, which exports a function of that name. The compiler it hands out looks for the shader among the files kept here, and asks the
// real one only for what is not there. All else goes to the real one, which is loaded when it is needed.
//
// A file is named by a sum over the source, the options and which dxcompiler.dll it is; it holds the sum of its contents, so a damaged one is compiled again.
// (On Vulkan the driver keeps what it made; wgpu does no slow work before it.)
#include "shader_cache.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <unknwn.h>

#include "ps2/os.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

// What is needed of dxcapi.h (the toolchain has none)
struct Buffer { const void *data; std::size_t size; UINT encoding; };
struct Blob : IUnknown { virtual void *STDMETHODCALLTYPE GetBufferPointer() = 0; virtual std::size_t STDMETHODCALLTYPE GetBufferSize() = 0; };
struct Encoded : Blob { virtual HRESULT STDMETHODCALLTYPE GetEncoding(BOOL *known, UINT *page) = 0; };
struct Utf8 : Encoded { virtual const char *STDMETHODCALLTYPE GetStringPointer() = 0; virtual std::size_t STDMETHODCALLTYPE GetStringLength() = 0; };
struct Operation : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetStatus(HRESULT *) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResult(Blob **) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetErrorBuffer(Encoded **) = 0;
};
enum Kind : int { kNone = 0, kObject = 1, kErrors = 2 };
struct Outcome : Operation {
    virtual BOOL STDMETHODCALLTYPE HasOutput(int kind) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetOutput(int kind, REFIID, void **, IUnknown **name) = 0;
    virtual UINT STDMETHODCALLTYPE GetNumOutputs() = 0;
    virtual int STDMETHODCALLTYPE GetOutputByIndex(UINT) = 0;
    virtual int STDMETHODCALLTYPE PrimaryOutput() = 0;
};
struct Compiler : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Compile(const Buffer *, const wchar_t **options, UINT count, IUnknown *includes, REFIID, void **) = 0;
    virtual HRESULT STDMETHODCALLTYPE Disassemble(const Buffer *, REFIID, void **) = 0;
};
constexpr GUID kUnknown{0x00000000, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
constexpr GUID kBlob{0x8BA5FB08, 0x5195, 0x40E2, {0xAC, 0x58, 0x0D, 0x98, 0x9C, 0x3A, 0x01, 0x02}};
constexpr GUID kEncoded{0x7241D424, 0x2646, 0x4191, {0x97, 0xC0, 0x98, 0xE9, 0x6E, 0x42, 0xFC, 0x68}};
constexpr GUID kUtf8{0x3DA636C9, 0xBA71, 0x4024, {0xA3, 0x01, 0x30, 0xCB, 0xF1, 0x25, 0x30, 0x5B}};
constexpr GUID kOperation{0xCEDB484A, 0xD4E9, 0x445A, {0xB9, 0x91, 0xCA, 0x21, 0xCA, 0x15, 0x7D, 0xC2}};
constexpr GUID kOutcome{0x58346CDA, 0xDDE7, 0x4497, {0x94, 0x61, 0x6F, 0x87, 0xAF, 0x5E, 0x06, 0x59}};
constexpr GUID kCompiler{0x228B4687, 0x5A6A, 0x4730, {0x90, 0x0C, 0x97, 0x02, 0xB2, 0x20, 0x3F, 0x54}};
constexpr GUID kCompilerClass{0x73E22D93, 0xE6CE, 0x47F3, {0xB5, 0xBF, 0xF0, 0x66, 0x4F, 0x39, 0xC1, 0xB0}};
bool same(REFIID a, const GUID &b) { return std::memcmp(&a, &b, sizeof b) == 0; }

template <class T> struct Counted : T {
    std::atomic<ULONG> count{1};
    virtual ~Counted() = default;
    ULONG STDMETHODCALLTYPE AddRef() override { return ++count; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG left = --count;
        if (!left) delete this;
        return left;
    }
};

struct Bytes final : Counted<Utf8> {  // a compiled shader, or the empty text of its errors
    std::vector<char> bytes;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (!same(id, kUnknown) && !same(id, kBlob) && !same(id, kEncoded) && !same(id, kUtf8)) return *out = nullptr, E_NOINTERFACE;
        return *out = static_cast<Utf8 *>(this), AddRef(), S_OK;
    }
    void *STDMETHODCALLTYPE GetBufferPointer() override { return bytes.data(); }
    std::size_t STDMETHODCALLTYPE GetBufferSize() override { return bytes.size(); }
    HRESULT STDMETHODCALLTYPE GetEncoding(BOOL *known, UINT *page) override { return *known = TRUE, *page = CP_UTF8, S_OK; }
    const char *STDMETHODCALLTYPE GetStringPointer() override { return bytes.data(); }
    std::size_t STDMETHODCALLTYPE GetStringLength() override { return bytes.empty() ? 0 : bytes.size() - 1; }
};

struct Kept final : Counted<Outcome> {
    Bytes *object = new Bytes, *errors = new Bytes;
    Kept() { errors->bytes.assign(1, 0); }
    ~Kept() override { object->Release(), errors->Release(); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (!same(id, kUnknown) && !same(id, kOperation) && !same(id, kOutcome)) return *out = nullptr, E_NOINTERFACE;
        return *out = static_cast<Outcome *>(this), AddRef(), S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetStatus(HRESULT *status) override { return *status = S_OK, S_OK; }
    HRESULT STDMETHODCALLTYPE GetResult(Blob **out) override { return object->AddRef(), *out = object, S_OK; }
    HRESULT STDMETHODCALLTYPE GetErrorBuffer(Encoded **out) override { return errors->AddRef(), *out = errors, S_OK; }
    BOOL STDMETHODCALLTYPE HasOutput(int kind) override { return kind == kObject || kind == kErrors; }
    HRESULT STDMETHODCALLTYPE GetOutput(int kind, REFIID id, void **out, IUnknown **name) override {
        if (name) *name = nullptr;
        if (kind != kObject && kind != kErrors) return *out = nullptr, E_INVALIDARG;
        return (kind == kObject ? object : errors)->QueryInterface(id, out);
    }
    UINT STDMETHODCALLTYPE GetNumOutputs() override { return 2; }
    int STDMETHODCALLTYPE GetOutputByIndex(UINT i) override { return i == 0 ? kObject : i == 1 ? kErrors : kNone; }
    int STDMETHODCALLTYPE PrimaryOutput() override { return kObject; }
};

using Create = HRESULT(STDAPICALLTYPE *)(REFCLSID, REFIID, void **);
std::string g_dll;       // the real one
fs::path g_folder;
std::uint64_t g_stamp = 0;  // which one it is
std::atomic<unsigned> g_found{0}, g_made{0};
constexpr char kMagic[8] = {'D', 'W', '4', 'S', 'H', 'D', '0', '1'};
constexpr std::size_t kMostFiles = 160;  // a set is about 25; other versions and settings leave theirs behind

Create real() {
    static const Create create = [] {
        const HMODULE dll = LoadLibraryExW(ps2::os::path(g_dll).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        return dll ? reinterpret_cast<Create>(reinterpret_cast<void *>(GetProcAddress(dll, "DxcCreateInstance"))) : nullptr;
    }();
    return create;
}

struct Sum {  // two different sums of 64 bits
    std::uint64_t a = 0xCBF29CE484222325ull, b = 0x9E3779B97F4A7C15ull;
    void add(const void *data, std::size_t size) {
        const auto *p = static_cast<const unsigned char *>(data);
        for (std::size_t i = 0; i < size; ++i) a = (a ^ p[i]) * 0x100000001B3ull, b = (b + p[i] + 1) * 0xD6E8FEB86659FD93ull, b ^= b >> 29;
        a = (a ^ size) * 0x100000001B3ull;
    }
};

bool read(const fs::path &file, std::vector<char> &out) {
    std::FILE *f = _wfopen(file.c_str(), L"rb");
    if (!f) return false;
    struct { char magic[8]; std::uint64_t size, a, b; } head{};
    bool good = std::fread(&head, sizeof head, 1, f) == 1 && !std::memcmp(head.magic, kMagic, sizeof kMagic) && head.size > 0 && head.size < (64u << 20);
    if (good) out.resize(head.size), good = std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    Sum s;
    if (good) s.add(out.data(), out.size());
    return good && s.a == head.a && s.b == head.b;
}

void write(const fs::path &file, const void *data, std::size_t size) {
    static std::atomic<unsigned> number{0};
    std::error_code ec;
    fs::create_directories(g_folder, ec);
    const fs::path part = file.wstring() + L"." + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(number++) + L".part";
    std::FILE *f = _wfopen(part.c_str(), L"wb");
    if (!f) return;
    Sum s;
    s.add(data, size);
    struct { char magic[8]; std::uint64_t size, a, b; } head{{}, size, s.a, s.b};
    std::memcpy(head.magic, kMagic, sizeof kMagic);
    const bool good = std::fwrite(&head, sizeof head, 1, f) == 1 && std::fwrite(data, 1, size, f) == size;
    if (std::fclose(f) == 0 && good && MoveFileExW(part.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) return;
    fs::remove(part, ec);
}

struct Keeper final : Counted<Compiler> {
    std::mutex making;
    Compiler *compiler = nullptr;
    ~Keeper() override { if (compiler) compiler->Release(); }
    Compiler *actual() {
        std::lock_guard lock(making);
        if (!compiler && real()) real()(reinterpret_cast<REFCLSID>(kCompilerClass), reinterpret_cast<REFIID>(kCompiler), reinterpret_cast<void **>(&compiler));
        return compiler;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (same(id, kUnknown) || same(id, kCompiler)) return *out = static_cast<Compiler *>(this), AddRef(), S_OK;
        Compiler *c = actual();
        return c ? c->QueryInterface(id, out) : (*out = nullptr, E_NOINTERFACE);
    }
    HRESULT STDMETHODCALLTYPE Compile(const Buffer *source, const wchar_t **options, UINT count, IUnknown *includes, REFIID id, void **out) override {
        // The card's drawing program (card.wgsl) promises that a pixel lies no nearer than its corners say, so the card may leave out what is hidden before it is worked out. WGSL has no words for that.
        std::string promised(static_cast<const char *>(source->data), source->size);
        Buffer changed = *source;
        if (const std::size_t at = promised.find("SV_Depth;"); at != std::string::npos && promised.find("card_hit") != std::string::npos) {
            promised.replace(at, 8, "SV_DepthLessEqual");
            // (such a program has to take the pixel's place in this way; without several samples a pixel it is the same place)
            const std::size_t input = promised.find("struct FragmentInput_"), position = input == std::string::npos ? input : promised.find(" : SV_Position", input),
                              place = position == std::string::npos ? position : promised.rfind("float4 ", position);
            if (place != std::string::npos) promised.replace(place, 7, "linear noperspective centroid float4 ");
            if (static const std::string path = ps2::os::env("PS2_CARD_HLSL"); !path.empty())
                if (std::FILE *f = ps2::os::open(path.c_str(), "wb")) std::fwrite(promised.data(), 1, promised.size(), f), std::fclose(f);
            changed.data = promised.data(), changed.size = promised.size(), source = &changed;
        }
        Sum s;
        s.add(&g_stamp, sizeof g_stamp), s.add(&source->encoding, sizeof source->encoding), s.add(source->data, source->size);
        for (UINT i = 0; i < count; ++i) s.add(options[i], std::wcslen(options[i]) * sizeof(wchar_t));
        wchar_t name[48];
        std::swprintf(name, std::size(name), L"%016llx%016llx.dxil", static_cast<unsigned long long>(s.a), static_cast<unsigned long long>(s.b));
        const fs::path file = g_folder / name;
        auto *kept = new Kept;
        if (read(file, kept->object->bytes)) {
            ++g_found;
            const HRESULT result = kept->QueryInterface(id, out);
            kept->Release();
            if (SUCCEEDED(result)) return result;
        } else {
            kept->Release();
        }
        Compiler *c = actual();
        if (!c) return *out = nullptr, E_FAIL;
        const HRESULT result = c->Compile(source, options, count, includes, id, out);
        ++g_made;
        Outcome *made = nullptr;
        if (SUCCEEDED(result) && *out && SUCCEEDED(static_cast<IUnknown *>(*out)->QueryInterface(reinterpret_cast<REFIID>(kOutcome), reinterpret_cast<void **>(&made)))) {
            HRESULT status = E_FAIL;
            Blob *blob = nullptr;
            if (SUCCEEDED(made->GetStatus(&status)) && SUCCEEDED(status) && SUCCEEDED(made->GetOutput(kObject, reinterpret_cast<REFIID>(kBlob), reinterpret_cast<void **>(&blob), nullptr)) && blob) {
                if (blob->GetBufferSize()) write(file, blob->GetBufferPointer(), blob->GetBufferSize());
                blob->Release();
            }
            made->Release();
        }
        return result;
    }
    HRESULT STDMETHODCALLTYPE Disassemble(const Buffer *object, REFIID id, void **out) override {
        Compiler *c = actual();
        return c ? c->Disassemble(object, id, out) : (*out = nullptr, E_FAIL);
    }
};

}  // namespace

extern "C" __declspec(dllexport) HRESULT STDAPICALLTYPE DxcCreateInstance(REFCLSID what, REFIID id, void **out) {
    if (!out) return E_POINTER;
    if (same(what, kCompilerClass)) {
        auto *keeper = new Keeper;
        const HRESULT result = keeper->QueryInterface(id, out);
        keeper->Release();
        if (SUCCEEDED(result)) return result;
    }
    const Create create = real();
    return create ? create(what, id, out) : (*out = nullptr, E_FAIL);
}

namespace ps2::shader_cache {

std::string begin(const std::string &dxcompiler, const std::string &folder) {
    if (dxcompiler.empty() || folder.empty() || os::env("PS2_SHADER_CACHE") == "0") return dxcompiler;
    std::error_code ec;
    const fs::path dll = os::path(dxcompiler);
    Sum s;
    const std::uint64_t size = fs::file_size(dll, ec), time = static_cast<std::uint64_t>(fs::last_write_time(dll, ec).time_since_epoch().count());
    if (ec) return dxcompiler;
    s.add(&size, sizeof size), s.add(&time, sizeof time);
    wchar_t self[32768];
    const DWORD length = GetModuleFileNameW(nullptr, self, static_cast<DWORD>(std::size(self)));
    // wgpu finds the function in this program only if it was linked with the export
    if (!length || length >= std::size(self) || !GetProcAddress(GetModuleHandleW(nullptr), "DxcCreateInstance")) return dxcompiler;
    g_dll = dxcompiler, g_folder = os::path(folder), g_stamp = s.a;
    std::vector<fs::path> files;
    for (const auto &e : fs::directory_iterator(g_folder, ec))
        if (e.path().extension() == L".dxil" || e.path().extension() == L".part") files.push_back(e.path());
    if (files.size() > kMostFiles)
        for (const fs::path &f : files) fs::remove(f, ec);
    return os::utf8(fs::path(std::wstring(self, length)));
}

std::string report() {
    if (g_dll.empty()) return "";
    return std::to_string(g_found.load()) + " from the shader cache, " + std::to_string(g_made.load()) + " compiled";
}

}  // namespace ps2::shader_cache
#else
namespace ps2::shader_cache {
std::string begin(const std::string &dxcompiler, const std::string &) { return dxcompiler; }
std::string report() { return ""; }
}
#endif
