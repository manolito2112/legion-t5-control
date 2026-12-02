#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <wbemidl.h>
#include <oleauto.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

// ============================================================================
// Control IDs & Constants
// ============================================================================
enum ControlId : int {
    IDC_BTN_PRESET_RAINBOW = 1001,
    IDC_BTN_PRESET_CYAN,
    IDC_BTN_PRESET_DUAL,
    IDC_BTN_PRESET_STEALTH,

    IDC_CMB_FAN_TARGET = 1101,
    IDC_CMB_RGB_MODE,
    IDC_TXT_HEX,
    IDC_BTN_COLOR_PICK,
    IDC_SLD_R,
    IDC_SLD_G,
    IDC_SLD_B,
    IDC_LBL_R,
    IDC_LBL_G,
    IDC_LBL_B,
    IDC_SLD_RGB_BRIGHT,
    IDC_LBL_RGB_BRIGHT,
    IDC_SLD_RGB_SPEED,
    IDC_LBL_RGB_SPEED,
    IDC_BTN_APPLY_RGB,
    IDC_BTN_OFF_RGB,

    IDC_SWATCH_BASE = 1200, // 1200..1208

    IDC_CMB_LOGO_MODE = 1301,
    IDC_CMB_INT_MODE,
    IDC_SLD_BIOS_BRIGHT,
    IDC_LBL_BIOS_BRIGHT,
    IDC_BTN_APPLY_BIOS,

    IDC_BTN_MODE_QUIET = 1401,
    IDC_BTN_MODE_BALANCE,
    IDC_BTN_MODE_PERF,
    IDC_BTN_MODE_FULL,

    IDC_LBL_USB_STATUS = 1501,
    IDC_LBL_WMI_STATUS,
    IDC_LBL_CPU_TEMP,
    IDC_LBL_CUR_MODE,
    IDC_LBL_STATUSBAR,
    IDC_HDR_RGB,
    IDC_HDR_BIOS,
    IDC_HDR_FAN,
    IDC_BTN_STARTUP_TOGGLE,
    IDC_BTN_RESTORE_SAVED,
    IDC_LBL_STARTUP_INFO,

    IDT_TELEMETRY = 2001
};

struct ColorSwatch {
    const wchar_t* name;
    COLORREF rgb;
};

static const ColorSwatch kSwatches[] = {
    { L"Red",     RGB(255,   0,   0) },
    { L"Orange",  RGB(255,  85,   0) },
    { L"Yellow",  RGB(255, 216,   0) },
    { L"Green",   RGB(  0, 255,   0) },
    { L"Cyan",    RGB(  0, 255, 255) },
    { L"Blue",    RGB(  0,  68, 255) },
    { L"Purple",  RGB(160,   0, 255) },
    { L"Magenta", RGB(255,   0, 170) },
    { L"White",   RGB(255, 255, 255) },
};

struct RgbModeItem {
    const wchar_t* label;
    uint8_t code;
};

static const RgbModeItem kRgbModes[] = {
    { L"Static",       0x01 },
    { L"Rainbow Wave", 0x09 },
    { L"Breathing",    0x03 },
    { L"Sparkle",      0x02 },
    { L"Wave",         0x04 },
    { L"Mode 0x05",    0x05 },
    { L"Specter",      0x06 },
    { L"Random",       0x0A },
    { L"Off",          0x00 },
};

struct BiosModeItem {
    const wchar_t* label;
    uint32_t code;
};

static const BiosModeItem kBiosModes[] = {
    { L"Off",       1 },
    { L"Static",    2 },
    { L"Blink",     3 },
    { L"Breathing", 4 },
};

// ============================================================================
// Native USB HID Controller: ITE Device(8297) (VID 17EF, PID C955, 0xFF89/0xCC)
// ============================================================================
class HidRgbController {
public:
    ~HidRgbController() { Close(); }

    bool IsOpen() const { return handle_ != INVALID_HANDLE_VALUE; }

    void Close() {
        if (handle_ != INVALID_HANDLE_VALUE) {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
    }

    bool Open() {
        Close();
        GUID hidGuid{};
        HidD_GetHidGuid(&hidGuid);
        HDEVINFO info = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (info == INVALID_HANDLE_VALUE) return false;

        SP_DEVICE_INTERFACE_DATA ifData{};
        ifData.cbSize = sizeof(ifData);
        for (DWORD idx = 0; SetupDiEnumDeviceInterfaces(info, nullptr, &hidGuid, idx, &ifData); ++idx) {
            DWORD reqSize = 0;
            SetupDiGetDeviceInterfaceDetailW(info, &ifData, nullptr, 0, &reqSize, nullptr);
            if (reqSize == 0) continue;

            std::vector<uint8_t> buf(reqSize);
            auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buf.data());
            detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (!SetupDiGetDeviceInterfaceDetailW(info, &ifData, detail, reqSize, nullptr, nullptr))
                continue;

            HANDLE h = CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h == INVALID_HANDLE_VALUE) continue;

            HIDD_ATTRIBUTES attrs{};
            attrs.Size = sizeof(attrs);
            bool okAttr = HidD_GetAttributes(h, &attrs) != FALSE;

            PHIDP_PREPARSED_DATA pp = nullptr;
            HIDP_CAPS caps{};
            bool okCaps = false;
            if (okAttr && HidD_GetPreparsedData(h, &pp)) {
                okCaps = (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS);
                HidD_FreePreparsedData(pp);
            }

            if (okAttr && okCaps &&
                attrs.VendorID == 0x17EF &&
                attrs.ProductID == 0xC955 &&
                caps.UsagePage == 0xFF89 &&
                caps.Usage == 0x00CC &&
                caps.FeatureReportByteLength == 64) {
                handle_ = h;
                SetupDiDestroyDeviceInfoList(info);
                return true;
            }
            CloseHandle(h);
        }
        SetupDiDestroyDeviceInfoList(info);
        return false;
    }

    bool SetZone(uint8_t zone, uint8_t mode, uint8_t speed, uint8_t bright, uint8_t r, uint8_t g, uint8_t b) {
        uint8_t pkt[64]{};
        pkt[0] = 0xCC;
        pkt[1] = zone;
        pkt[2] = mode;
        pkt[3] = speed;
        pkt[4] = bright;
        pkt[5] = r;
        pkt[6] = g;
        pkt[7] = b;
        return SendFeature64(pkt);
    }

    bool ApplyFans() {
        uint8_t pkt[64]{};
        pkt[0] = 0xCC;
        pkt[1] = 0x28;
        pkt[2] = 0x0F;
        return SendFeature64(pkt);
    }

private:
    bool SendFeature64(uint8_t pkt[64]) {
        if (!IsOpen() && !Open()) return false;
        Sleep(55);
        return HidD_SetFeature(handle_, pkt, 64) != FALSE;
    }

    HANDLE handle_ = INVALID_HANDLE_VALUE;
};

// ============================================================================
// Native COM WMI Controller: root\WMI\LENOVO_GAMEZONE_DATA
// ============================================================================
struct BstrGuard {
    BSTR ptr = nullptr;
    explicit BstrGuard(const wchar_t* s) : ptr(SysAllocString(s)) {}
    ~BstrGuard() { if (ptr) SysFreeString(ptr); }
    operator BSTR() const { return ptr; }
};

class WmiGameZoneController {
public:
    ~WmiGameZoneController() { Close(); }

    bool IsConnected() const { return services_ != nullptr && classObj_ != nullptr && !instancePath_.empty(); }

    void Close() {
        if (classObj_) { classObj_->Release(); classObj_ = nullptr; }
        if (services_) { services_->Release(); services_ = nullptr; }
        instancePath_.clear();
    }

    bool Connect() {
        Close();
        IWbemLocator* locator = nullptr;
        HRESULT hr = CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_IWbemLocator, reinterpret_cast<void**>(&locator));
        if (FAILED(hr) || !locator) return false;

        BstrGuard ns(L"ROOT\\WMI");
        hr = locator->ConnectServer(ns, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services_);
        locator->Release();
        if (FAILED(hr) || !services_) return false;

        hr = CoSetProxyBlanket(services_, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                               RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
        if (FAILED(hr)) { Close(); return false; }

        BstrGuard clsName(L"LENOVO_GAMEZONE_DATA");
        hr = services_->GetObject(clsName, 0, nullptr, &classObj_, nullptr);
        if (FAILED(hr) || !classObj_) { Close(); return false; }

        IEnumWbemClassObject* enumerator = nullptr;
        hr = services_->CreateInstanceEnum(clsName, WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
                                           nullptr, &enumerator);
        if (FAILED(hr) || !enumerator) { Close(); return false; }

        IWbemClassObject* inst = nullptr;
        ULONG returned = 0;
        hr = enumerator->Next(WBEM_INFINITE, 1, &inst, &returned);
        enumerator->Release();
        if (FAILED(hr) || returned == 0 || !inst) { Close(); return false; }

        VARIANT vPath;
        VariantInit(&vPath);
        hr = inst->Get(L"__PATH", 0, &vPath, nullptr, nullptr);
        if (SUCCEEDED(hr) && vPath.vt == VT_BSTR && vPath.bstrVal) {
            instancePath_ = vPath.bstrVal;
        }
        VariantClear(&vPath);
        inst->Release();

        if (instancePath_.empty()) { Close(); return false; }
        return true;
    }

    bool CallNoArg(const wchar_t* methodName, uint32_t& outData) {
        return ExecMethodInternal(methodName, nullptr, 0, &outData);
    }

    bool CallWithUInt32(const wchar_t* methodName, const wchar_t* argName, uint32_t argVal, uint32_t* outData = nullptr) {
        return ExecMethodInternal(methodName, argName, argVal, outData);
    }

    bool GetSmartFanMode(uint32_t& mode) { return CallNoArg(L"GetSmartFanMode", mode); }
    bool SetSmartFanMode(uint32_t mode)  { return CallWithUInt32(L"SetSmartFanMode", L"Data", mode); }
    bool GetCpuTemp(uint32_t& tempC)     { return CallWithUInt32(L"GetSensorTemperature", L"idx", 2, &tempC); }
    bool GetLed(uint32_t idx, uint32_t& data) { return CallWithUInt32(L"GetLED", L"idx", idx, &data); }

    bool SetLed(uint32_t ledId, uint32_t modeCode, uint32_t brightness) {
        uint32_t packed = ((brightness & 0xFFu) << 16) | ((modeCode & 0xFFu) << 8) | (ledId & 0xFFu);
        bool ok = CallWithUInt32(L"SetLED", L"Data", packed);
        Sleep(90);
        return ok;
    }

private:
    bool ExecMethodInternal(const wchar_t* methodName, const wchar_t* argName, uint32_t argVal, uint32_t* outData) {
        if (!IsConnected()) return false;

        IWbemClassObject* inDef = nullptr;
        IWbemClassObject* inInst = nullptr;
        BstrGuard bMethod(methodName);

        if (argName != nullptr) {
            HRESULT hr = classObj_->GetMethod(bMethod, 0, &inDef, nullptr);
            if (FAILED(hr) || !inDef) return false;
            hr = inDef->SpawnInstance(0, &inInst);
            inDef->Release();
            if (FAILED(hr) || !inInst) return false;

            VARIANT vArg;
            VariantInit(&vArg);
            vArg.vt = VT_I4;
            vArg.lVal = static_cast<LONG>(argVal);
            hr = inInst->Put(argName, 0, &vArg, 0);
            VariantClear(&vArg);
            if (FAILED(hr)) { inInst->Release(); return false; }
        }

        IWbemClassObject* outParams = nullptr;
        BstrGuard bPath(instancePath_.c_str());
        HRESULT hr = services_->ExecMethod(bPath, bMethod, 0, nullptr, inInst, &outParams, nullptr);
        if (inInst) inInst->Release();
        if (FAILED(hr)) {
            if (outParams) outParams->Release();
            return false;
        }

        if (outData && outParams) {
            VARIANT vOut;
            VariantInit(&vOut);
            if (SUCCEEDED(outParams->Get(L"Data", 0, &vOut, nullptr, nullptr))) {
                if (vOut.vt == VT_I4)      *outData = static_cast<uint32_t>(vOut.lVal);
                else if (vOut.vt == VT_UI4) *outData = static_cast<uint32_t>(vOut.ulVal);
                else if (vOut.vt == VT_BSTR && vOut.bstrVal) *outData = static_cast<uint32_t>(wcstoul(vOut.bstrVal, nullptr, 10));
            }
            VariantClear(&vOut);
        }
        if (outParams) outParams->Release();
        return true;
    }

    IWbemServices* services_ = nullptr;
    IWbemClassObject* classObj_ = nullptr;
    std::wstring instancePath_;
};

// ============================================================================
// Theme & Application State
// ============================================================================
static const COLORREF kColBg         = RGB(14, 17, 23);
static const COLORREF kColCard       = RGB(22, 27, 34);
static const COLORREF kColCardBorder = RGB(42, 49, 60);
static const COLORREF kColEditBg     = RGB(13, 17, 23);
static const COLORREF kColText       = RGB(230, 237, 243);
static const COLORREF kColMuted      = RGB(139, 148, 158);
static const COLORREF kColAccent     = RGB(31, 111, 235);
static const COLORREF kColAccentBdr  = RGB(88, 166, 255);
static const COLORREF kColBtnBg      = RGB(33, 38, 45);
static const COLORREF kColBtnHover   = RGB(48, 54, 61);
static const COLORREF kColBtnBdr     = RGB(54, 61, 72);
static const COLORREF kColGreen      = RGB(63, 185, 80);
static const COLORREF kColOrange     = RGB(240, 165, 60);
static const COLORREF kColRed        = RGB(248, 81, 73);

struct FanRgbState {
    uint8_t mode = 0x09;   // Default Rainbow Wave
    uint8_t speed = 2;
    uint8_t bright = 4;
    uint8_t r = 0, g = 255, b = 255;
};

struct SavedConfig {
    bool exists = false;
    FanRgbState rear{};
    FanRgbState front{};
    uint32_t logoMode = 2;     // Static
    uint32_t internalMode = 2; // Static
    uint32_t biosBright = 4;
    uint32_t thermalMode = 2;  // Balance
    int fanTargetIdx = 0;      // Both
};

struct AppState {
    HWND hwnd = nullptr;
    HidRgbController hid;
    WmiGameZoneController wmi;
    SavedConfig cfg{};
    bool startupEnabled = false;

    HFONT fontNormal = nullptr;
    HFONT fontBold   = nullptr;
    HFONT fontTitle  = nullptr;
    HFONT fontTemp   = nullptr;
    HFONT fontMono   = nullptr;

    HBRUSH brBg   = nullptr;
    HBRUSH brCard = nullptr;
    HBRUSH brEdit = nullptr;

    int dpi = 96;
    uint8_t curR = 0, curG = 255, curB = 255;
    uint32_t activeThermalMode = 0;
    uint32_t lastCpuTemp = 0;
    bool updatingColor = false;
    bool statusIsError = false;
    COLORREF customColors[16]{};

    RECT rcCardHeader{}, rcCardPresets{}, rcCardRgb{}, rcCardBios{}, rcCardFan{}, rcCardStartup{};
    RECT rcColorPreview{};

    int S(int px) const { return MulDiv(px, dpi, 96); }
};

static AppState gApp;

// ============================================================================
// Persistence (LegionControl.ini) & Startup Scheduled Task (Elevated, No UAC)
// ============================================================================
static const wchar_t* kStartupTaskName = L"LegionControlRestoreOnLogon";

static std::wstring GetExePath() {
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return std::wstring(buf, n);
}

static std::wstring GetConfigPath() {
    std::wstring exe = GetExePath();
    size_t pos = exe.find_last_of(L"\\/");
    std::wstring dir = (pos != std::wstring::npos) ? exe.substr(0, pos + 1) : L"";
    return dir + L"LegionControl.ini";
}

static void WriteIniUInt(const std::wstring& path, const wchar_t* sec, const wchar_t* key, uint32_t val) {
    wchar_t buf[32];
    swprintf(buf, 32, L"%u", val);
    WritePrivateProfileStringW(sec, key, buf, path.c_str());
}

static void SaveConfigToDisk() {
    std::wstring path = GetConfigPath();
    WriteIniUInt(path, L"Meta", L"Saved", 1);
    WriteIniUInt(path, L"Meta", L"FanTargetIdx", static_cast<uint32_t>(gApp.cfg.fanTargetIdx));

    WriteIniUInt(path, L"RearFan", L"Mode",   gApp.cfg.rear.mode);
    WriteIniUInt(path, L"RearFan", L"Speed",  gApp.cfg.rear.speed);
    WriteIniUInt(path, L"RearFan", L"Bright", gApp.cfg.rear.bright);
    WriteIniUInt(path, L"RearFan", L"R",      gApp.cfg.rear.r);
    WriteIniUInt(path, L"RearFan", L"G",      gApp.cfg.rear.g);
    WriteIniUInt(path, L"RearFan", L"B",      gApp.cfg.rear.b);

    WriteIniUInt(path, L"FrontFan", L"Mode",   gApp.cfg.front.mode);
    WriteIniUInt(path, L"FrontFan", L"Speed",  gApp.cfg.front.speed);
    WriteIniUInt(path, L"FrontFan", L"Bright", gApp.cfg.front.bright);
    WriteIniUInt(path, L"FrontFan", L"R",      gApp.cfg.front.r);
    WriteIniUInt(path, L"FrontFan", L"G",      gApp.cfg.front.g);
    WriteIniUInt(path, L"FrontFan", L"B",      gApp.cfg.front.b);

    WriteIniUInt(path, L"BiosLights", L"FrontLogoMode",     gApp.cfg.logoMode);
    WriteIniUInt(path, L"BiosLights", L"InternalLightMode", gApp.cfg.internalMode);
    WriteIniUInt(path, L"BiosLights", L"Brightness",        gApp.cfg.biosBright);

    WriteIniUInt(path, L"Thermal", L"Mode", gApp.cfg.thermalMode);
    gApp.cfg.exists = true;
}

static void LoadConfigFromDisk() {
    std::wstring path = GetConfigPath();
    UINT saved = GetPrivateProfileIntW(L"Meta", L"Saved", 0, path.c_str());
    gApp.cfg.exists = (saved != 0);
    if (!gApp.cfg.exists) return;

    gApp.cfg.fanTargetIdx = static_cast<int>(GetPrivateProfileIntW(L"Meta", L"FanTargetIdx", 0, path.c_str()));

    gApp.cfg.rear.mode   = static_cast<uint8_t>(GetPrivateProfileIntW(L"RearFan", L"Mode",   0x09, path.c_str()));
    gApp.cfg.rear.speed  = static_cast<uint8_t>(std::clamp<UINT>(GetPrivateProfileIntW(L"RearFan", L"Speed",  2, path.c_str()), 1, 4));
    gApp.cfg.rear.bright = static_cast<uint8_t>(std::clamp<UINT>(GetPrivateProfileIntW(L"RearFan", L"Bright", 4, path.c_str()), 1, 4));
    gApp.cfg.rear.r      = static_cast<uint8_t>(GetPrivateProfileIntW(L"RearFan", L"R",      0,   path.c_str()));
    gApp.cfg.rear.g      = static_cast<uint8_t>(GetPrivateProfileIntW(L"RearFan", L"G",      255, path.c_str()));
    gApp.cfg.rear.b      = static_cast<uint8_t>(GetPrivateProfileIntW(L"RearFan", L"B",      255, path.c_str()));

    gApp.cfg.front.mode   = static_cast<uint8_t>(GetPrivateProfileIntW(L"FrontFan", L"Mode",   0x09, path.c_str()));
    gApp.cfg.front.speed  = static_cast<uint8_t>(std::clamp<UINT>(GetPrivateProfileIntW(L"FrontFan", L"Speed",  2, path.c_str()), 1, 4));
    gApp.cfg.front.bright = static_cast<uint8_t>(std::clamp<UINT>(GetPrivateProfileIntW(L"FrontFan", L"Bright", 4, path.c_str()), 1, 4));
    gApp.cfg.front.r      = static_cast<uint8_t>(GetPrivateProfileIntW(L"FrontFan", L"R",      0,   path.c_str()));
    gApp.cfg.front.g      = static_cast<uint8_t>(GetPrivateProfileIntW(L"FrontFan", L"G",      255, path.c_str()));
    gApp.cfg.front.b      = static_cast<uint8_t>(GetPrivateProfileIntW(L"FrontFan", L"B",      255, path.c_str()));

    gApp.cfg.logoMode     = std::clamp<UINT>(GetPrivateProfileIntW(L"BiosLights", L"FrontLogoMode",     2, path.c_str()), 1, 4);
    gApp.cfg.internalMode = std::clamp<UINT>(GetPrivateProfileIntW(L"BiosLights", L"InternalLightMode", 2, path.c_str()), 1, 4);
    gApp.cfg.biosBright   = std::clamp<UINT>(GetPrivateProfileIntW(L"BiosLights", L"Brightness",        4, path.c_str()), 1, 4);

    gApp.cfg.thermalMode  = std::clamp<UINT>(GetPrivateProfileIntW(L"Thermal", L"Mode", 2, path.c_str()), 1, 4);
}

static bool ApplySavedConfigToHardware() {
    if (!gApp.cfg.exists) return false;
    bool okHid = true;
    if (gApp.hid.IsOpen() || gApp.hid.Open()) {
        okHid = gApp.hid.SetZone(0x11, gApp.cfg.rear.mode,  gApp.cfg.rear.speed,  gApp.cfg.rear.bright,
                                 gApp.cfg.rear.r, gApp.cfg.rear.g, gApp.cfg.rear.b) &&
                gApp.hid.SetZone(0x13, gApp.cfg.front.mode, gApp.cfg.front.speed, gApp.cfg.front.bright,
                                 gApp.cfg.front.r, gApp.cfg.front.g, gApp.cfg.front.b) &&
                gApp.hid.ApplyFans();
    } else {
        okHid = false;
    }

    bool okWmi = true;
    if (gApp.wmi.IsConnected() || gApp.wmi.Connect()) {
        okWmi = gApp.wmi.SetLed(1, gApp.cfg.logoMode, gApp.cfg.biosBright) &&
                gApp.wmi.SetLed(2, gApp.cfg.internalMode, gApp.cfg.biosBright) &&
                gApp.wmi.SetSmartFanMode(gApp.cfg.thermalMode);
    } else {
        okWmi = false;
    }
    return okHid || okWmi;
}

static DWORD RunHiddenProcess(std::wstring cmdLine) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return 1;
    }
    WaitForSingleObject(pi.hProcess, 10000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return exitCode;
}

static std::wstring XmlEscape(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 16);
    for (wchar_t c : s) {
        if (c == L'&') out += L"&amp;";
        else if (c == L'<') out += L"&lt;";
        else if (c == L'>') out += L"&gt;";
        else if (c == L'"') out += L"&quot;";
        else out += c;
    }
    return out;
}

static bool IsStartupTaskEnabled() {
    std::wstring cmd = std::wstring(L"schtasks.exe /Query /TN \"") + kStartupTaskName + L"\"";
    return RunHiddenProcess(cmd) == 0;
}

static bool SetStartupTaskEnabled(bool enable) {
    if (!enable) {
        std::wstring cmd = std::wstring(L"schtasks.exe /Delete /TN \"") + kStartupTaskName + L"\" /F";
        return RunHiddenProcess(cmd) == 0;
    }

    // Build a Task Scheduler XML so spaces in exe path & HighestAvailable run level work reliably
    wchar_t tmpDir[MAX_PATH]{};
    wchar_t tmpFile[MAX_PATH]{};
    if (GetTempPathW(MAX_PATH, tmpDir) == 0 || GetTempFileNameW(tmpDir, L"lct", 0, tmpFile) == 0)
        return false;

    std::wstring exeEsc = XmlEscape(GetExePath());
    std::wstring xml =
        L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n"
        L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n"
        L"  <RegistrationInfo><Description>Restore Lenovo Legion T5-28IMB05 RGB and fan preset on logon</Description></RegistrationInfo>\r\n"
        L"  <Triggers><LogonTrigger><Enabled>true</Enabled><Delay>PT3S</Delay></LogonTrigger></Triggers>\r\n"
        L"  <Principals><Principal id=\"Author\"><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>\r\n"
        L"  <Settings>\r\n"
        L"    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>\r\n"
        L"    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>\r\n"
        L"    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>\r\n"
        L"    <AllowHardTerminate>true</AllowHardTerminate>\r\n"
        L"    <StartWhenAvailable>true</StartWhenAvailable>\r\n"
        L"    <RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable>\r\n"
        L"    <ExecutionTimeLimit>PT1M</ExecutionTimeLimit>\r\n"
        L"    <Enabled>true</Enabled>\r\n"
        L"  </Settings>\r\n"
        L"  <Actions Context=\"Author\"><Exec><Command>" + exeEsc + L"</Command><Arguments>--apply-saved</Arguments></Exec></Actions>\r\n"
        L"</Task>\r\n";

    HANDLE hf = CreateFileW(tmpFile, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    uint16_t bom = 0xFEFF;
    DWORD written = 0;
    WriteFile(hf, &bom, sizeof(bom), &written, nullptr);
    WriteFile(hf, xml.data(), static_cast<DWORD>(xml.size() * sizeof(wchar_t)), &written, nullptr);
    CloseHandle(hf);

    std::wstring cmd = std::wstring(L"schtasks.exe /Create /TN \"") + kStartupTaskName +
                       L"\" /XML \"" + tmpFile + L"\" /F";
    DWORD rc = RunHiddenProcess(cmd);
    DeleteFileW(tmpFile);
    return rc == 0;
}

static int RgbModeCodeToIndex(uint8_t code) {
    for (int i = 0; i < static_cast<int>(std::size(kRgbModes)); ++i) {
        if (kRgbModes[i].code == code) return i;
    }
    return 0;
}

static void SetStatusText(const std::wstring& msg, bool isErr = false) {
    gApp.statusIsError = isErr;
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t buf[512];
    swprintf(buf, 512, L"[%02u:%02u:%02u] %ls", st.wHour, st.wMinute, st.wSecond, msg.c_str());
    HWND h = GetDlgItem(gApp.hwnd, IDC_LBL_STATUSBAR);
    if (h) {
        SetWindowTextW(h, buf);
        InvalidateRect(h, nullptr, TRUE);
    }
}

static void SyncColorUI(bool updateHexBox) {
    gApp.updatingColor = true;
    SendDlgItemMessageW(gApp.hwnd, IDC_SLD_R, TBM_SETPOS, TRUE, gApp.curR);
    SendDlgItemMessageW(gApp.hwnd, IDC_SLD_G, TBM_SETPOS, TRUE, gApp.curG);
    SendDlgItemMessageW(gApp.hwnd, IDC_SLD_B, TBM_SETPOS, TRUE, gApp.curB);

    wchar_t num[16];
    swprintf(num, 16, L"%u", gApp.curR); SetDlgItemTextW(gApp.hwnd, IDC_LBL_R, num);
    swprintf(num, 16, L"%u", gApp.curG); SetDlgItemTextW(gApp.hwnd, IDC_LBL_G, num);
    swprintf(num, 16, L"%u", gApp.curB); SetDlgItemTextW(gApp.hwnd, IDC_LBL_B, num);

    if (updateHexBox) {
        wchar_t hex[16];
        swprintf(hex, 16, L"#%02X%02X%02X", gApp.curR, gApp.curG, gApp.curB);
        SetDlgItemTextW(gApp.hwnd, IDC_TXT_HEX, hex);
    }
    InvalidateRect(gApp.hwnd, &gApp.rcColorPreview, FALSE);
    gApp.updatingColor = false;
}

static void SetColorRGB(uint8_t r, uint8_t g, uint8_t b, bool updateHex = true) {
    gApp.curR = r; gApp.curG = g; gApp.curB = b;
    SyncColorUI(updateHex);
}

static const wchar_t* ThermalModeLabel(uint32_t m) {
    switch (m) {
        case 1: return L"Quiet (1)";
        case 2: return L"Balance (2)";
        case 3: return L"Performance (3)";
        case 4: return L"FullSpeed (4)";
        default: return L"--";
    }
}

static void RefreshTelemetry() {
    if (!gApp.wmi.IsConnected()) return;
    uint32_t m = 0, t = 0;
    if (gApp.wmi.GetSmartFanMode(m)) gApp.activeThermalMode = m;
    if (gApp.wmi.GetCpuTemp(t))      gApp.lastCpuTemp = t;

    wchar_t buf[64];
    if (gApp.lastCpuTemp > 0 && gApp.lastCpuTemp < 150)
        swprintf(buf, 64, L"CPU: %u \x00B0" L"C", gApp.lastCpuTemp);
    else
        wcscpy(buf, L"CPU: -- \x00B0" L"C");
    SetDlgItemTextW(gApp.hwnd, IDC_LBL_CPU_TEMP, buf);

    swprintf(buf, 64, L"Mode: %ls", ThermalModeLabel(gApp.activeThermalMode));
    SetDlgItemTextW(gApp.hwnd, IDC_LBL_CUR_MODE, buf);

    InvalidateRect(GetDlgItem(gApp.hwnd, IDC_LBL_CPU_TEMP), nullptr, TRUE);
    for (int id = IDC_BTN_MODE_QUIET; id <= IDC_BTN_MODE_FULL; ++id) {
        InvalidateRect(GetDlgItem(gApp.hwnd, id), nullptr, FALSE);
    }
}

static void ApplyRgbFromUI() {
    int targetIdx = static_cast<int>(SendDlgItemMessageW(gApp.hwnd, IDC_CMB_FAN_TARGET, CB_GETCURSEL, 0, 0));
    int modeIdx   = static_cast<int>(SendDlgItemMessageW(gApp.hwnd, IDC_CMB_RGB_MODE, CB_GETCURSEL, 0, 0));
    if (modeIdx < 0 || modeIdx >= static_cast<int>(std::size(kRgbModes))) modeIdx = 0;

    uint8_t bright = static_cast<uint8_t>(SendDlgItemMessageW(gApp.hwnd, IDC_SLD_RGB_BRIGHT, TBM_GETPOS, 0, 0));
    uint8_t speed  = static_cast<uint8_t>(SendDlgItemMessageW(gApp.hwnd, IDC_SLD_RGB_SPEED, TBM_GETPOS, 0, 0));
    uint8_t mode   = kRgbModes[modeIdx].code;

    bool ok = true;
    if (targetIdx == 1) {
        ok = gApp.hid.SetZone(0x13, mode, speed, bright, gApp.curR, gApp.curG, gApp.curB);
        if (ok) gApp.cfg.front = { mode, speed, bright, gApp.curR, gApp.curG, gApp.curB };
    } else if (targetIdx == 2) {
        ok = gApp.hid.SetZone(0x11, mode, speed, bright, gApp.curR, gApp.curG, gApp.curB);
        if (ok) gApp.cfg.rear = { mode, speed, bright, gApp.curR, gApp.curG, gApp.curB };
    } else {
        ok = gApp.hid.SetZone(0x11, mode, speed, bright, gApp.curR, gApp.curG, gApp.curB) &&
             gApp.hid.SetZone(0x13, mode, speed, bright, gApp.curR, gApp.curG, gApp.curB);
        if (ok) {
            gApp.cfg.rear  = { mode, speed, bright, gApp.curR, gApp.curG, gApp.curB };
            gApp.cfg.front = { mode, speed, bright, gApp.curR, gApp.curG, gApp.curB };
        }
    }
    if (ok) ok = gApp.hid.ApplyFans();

    if (ok) {
        gApp.cfg.fanTargetIdx = targetIdx;
        SaveConfigToDisk();
        wchar_t msg[180];
        swprintf(msg, 180, L"RGB applied & saved: %ls #%02X%02X%02X (Brightness %u, Speed %u)",
                 kRgbModes[modeIdx].label, gApp.curR, gApp.curG, gApp.curB, bright, speed);
        SetStatusText(msg);
    } else {
        SetStatusText(L"Failed to send commands to USB ITE 8297 controller.", true);
    }
}

static void ApplyBiosFromUI() {
    if (!gApp.wmi.IsConnected()) {
        SetStatusText(L"WMI BIOS unavailable (run as Administrator).", true);
        return;
    }
    int logoIdx = static_cast<int>(SendDlgItemMessageW(gApp.hwnd, IDC_CMB_LOGO_MODE, CB_GETCURSEL, 0, 0));
    int intIdx  = static_cast<int>(SendDlgItemMessageW(gApp.hwnd, IDC_CMB_INT_MODE, CB_GETCURSEL, 0, 0));
    if (logoIdx < 0 || logoIdx >= static_cast<int>(std::size(kBiosModes))) logoIdx = 1;
    if (intIdx  < 0 || intIdx  >= static_cast<int>(std::size(kBiosModes))) intIdx  = 1;
    uint32_t bright = static_cast<uint32_t>(SendDlgItemMessageW(gApp.hwnd, IDC_SLD_BIOS_BRIGHT, TBM_GETPOS, 0, 0));

    bool ok = gApp.wmi.SetLed(1, kBiosModes[logoIdx].code, bright) &&
              gApp.wmi.SetLed(2, kBiosModes[intIdx].code, bright);
    if (ok) {
        gApp.cfg.logoMode     = kBiosModes[logoIdx].code;
        gApp.cfg.internalMode = kBiosModes[intIdx].code;
        gApp.cfg.biosBright   = bright;
        SaveConfigToDisk();
        wchar_t msg[180];
        swprintf(msg, 180, L"BIOS lights applied & saved: Front Logo=%ls, Internal=%ls, Brightness=%u",
                 kBiosModes[logoIdx].label, kBiosModes[intIdx].label, bright);
        SetStatusText(msg);
    } else {
        SetStatusText(L"Failed to apply BIOS lights via WMI.", true);
    }
}

static void ApplyThermalMode(uint32_t mode) {
    if (!gApp.wmi.IsConnected()) {
        SetStatusText(L"WMI BIOS unavailable.", true);
        return;
    }
    if (gApp.wmi.SetSmartFanMode(mode)) {
        gApp.cfg.thermalMode = mode;
        SaveConfigToDisk();
        RefreshTelemetry();
        wchar_t msg[128];
        swprintf(msg, 128, L"Thermal mode changed & saved: %ls.", ThermalModeLabel(mode));
        SetStatusText(msg);
    } else {
        SetStatusText(L"Failed to change thermal mode.", true);
    }
}

static void OpenNativeColorPicker() {
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner   = gApp.hwnd;
    cc.lpCustColors = gApp.customColors;
    cc.rgbResult   = RGB(gApp.curR, gApp.curG, gApp.curB);
    cc.Flags       = CC_FULLOPEN | CC_RGBINIT;
    if (ChooseColorW(&cc)) {
        SetColorRGB(GetRValue(cc.rgbResult), GetGValue(cc.rgbResult), GetBValue(cc.rgbResult), true);
    }
}

// ============================================================================
// UI Creation & Owner-Draw Painting
// ============================================================================
static HWND MakeLabel(HWND parent, int id, const wchar_t* text, int x, int y, int w, int h, HFONT font, DWORD extraStyle = 0) {
    HWND ctrl = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_NOTIFY | extraStyle,
                                gApp.S(x), gApp.S(y), gApp.S(w), gApp.S(h),
                                parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    return ctrl;
}

static HWND MakeButton(HWND parent, int id, const wchar_t* text, int x, int y, int w, int h, HFONT font) {
    HWND ctrl = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                gApp.S(x), gApp.S(y), gApp.S(w), gApp.S(h),
                                parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    return ctrl;
}

static HWND MakeSlider(HWND parent, int id, int x, int y, int w, int h, int lo, int hi, int val) {
    HWND ctrl = CreateWindowExW(0, TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
                                gApp.S(x), gApp.S(y), gApp.S(w), gApp.S(h),
                                parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageW(ctrl, TBM_SETRANGE, TRUE, MAKELONG(lo, hi));
    SendMessageW(ctrl, TBM_SETPOS, TRUE, val);
    return ctrl;
}

static void DrawRoundedCard(HDC hdc, const RECT& r, COLORREF fill, COLORREF border, int radius) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldBr = SelectObject(hdc, br);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    RoundRect(hdc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(br);
    DeleteObject(pen);
}

static void HandleDrawItem(const DRAWITEMSTRUCT* dis) {
    if (!dis || dis->CtlType != ODT_BUTTON) return;
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int id = static_cast<int>(dis->CtlID);
    bool pressed  = (dis->itemState & ODS_SELECTED) != 0;
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;

    // Paint parent card background behind rounded corners
    FillRect(hdc, &rc, gApp.brCard);

    // Circular color swatches
    if (id >= IDC_SWATCH_BASE && id < IDC_SWATCH_BASE + static_cast<int>(std::size(kSwatches))) {
        int sIdx = id - IDC_SWATCH_BASE;
        COLORREF swCol = kSwatches[sIdx].rgb;
        bool isCurrent = (GetRValue(swCol) == gApp.curR && GetGValue(swCol) == gApp.curG && GetBValue(swCol) == gApp.curB);
        RECT er = rc;
        InflateRect(&er, -1, -1);
        HBRUSH br = CreateSolidBrush(swCol);
        HPEN pen = CreatePen(PS_SOLID, isCurrent ? 2 : 1, isCurrent ? RGB(255, 255, 255) : RGB(80, 88, 100));
        HGDIOBJ ob = SelectObject(hdc, br);
        HGDIOBJ op = SelectObject(hdc, pen);
        Ellipse(hdc, er.left, er.top, er.right, er.bottom);
        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(br);
        DeleteObject(pen);
        return;
    }

    bool isPrimary = (id == IDC_BTN_APPLY_RGB || id == IDC_BTN_APPLY_BIOS);
    bool isActiveMode = false;
    bool isGreenOn = (id == IDC_BTN_STARTUP_TOGGLE && gApp.startupEnabled);
    if (id >= IDC_BTN_MODE_QUIET && id <= IDC_BTN_MODE_FULL) {
        uint32_t btnMode = static_cast<uint32_t>(id - IDC_BTN_MODE_QUIET + 1);
        isActiveMode = (btnMode == gApp.activeThermalMode);
    }

    COLORREF bg  = isGreenOn ? RGB(35, 134, 54) : ((isPrimary || isActiveMode) ? kColAccent : kColBtnBg);
    COLORREF bdr = isGreenOn ? kColGreen : ((isPrimary || isActiveMode) ? kColAccentBdr : kColBtnBdr);
    COLORREF txt = disabled ? kColMuted : ((isPrimary || isActiveMode || isGreenOn) ? RGB(255, 255, 255) : kColText);
    if (pressed && !disabled) bg = isGreenOn ? RGB(28, 108, 44) : ((isPrimary || isActiveMode) ? RGB(22, 86, 190) : kColBtnHover);

    DrawRoundedCard(hdc, rc, bg, bdr, gApp.S(8));

    wchar_t text[128]{};
    GetWindowTextW(dis->hwndItem, text, 128);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, txt);
    HGDIOBJ oldFont = SelectObject(hdc, gApp.fontBold);
    DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);
}

static void CreateAllControls(HWND hwnd) {
    gApp.fontNormal = CreateFontW(-gApp.S(13), 0, 0, 0, FW_NORMAL,   FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    gApp.fontBold   = CreateFontW(-gApp.S(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    gApp.fontTitle  = CreateFontW(-gApp.S(18), 0, 0, 0, FW_BOLD,     FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    gApp.fontTemp   = CreateFontW(-gApp.S(17), 0, 0, 0, FW_BOLD,     FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    gApp.fontMono   = CreateFontW(-gApp.S(13), 0, 0, 0, FW_BOLD,     FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");

    gApp.brBg   = CreateSolidBrush(kColBg);
    gApp.brCard = CreateSolidBrush(kColCard);
    gApp.brEdit = CreateSolidBrush(kColEditBg);

    auto MkRect = [](int x, int y, int w, int h) -> RECT {
        return { gApp.S(x), gApp.S(y), gApp.S(x + w), gApp.S(y + h) };
    };

    // Card 1: Header
    gApp.rcCardHeader = MkRect(16, 14, 688, 68);
    MakeLabel(hwnd, 0, L"LENOVO LEGION T5-28IMB05", 32, 24, 340, 24, gApp.fontTitle);
    MakeLabel(hwnd, IDC_LBL_USB_STATUS, gApp.hid.IsOpen() ? L"USB ITE 8297: Connected" : L"USB ITE 8297: Not detected", 32, 52, 195, 20, gApp.fontNormal);
    MakeLabel(hwnd, IDC_LBL_WMI_STATUS, gApp.wmi.IsConnected() ? L"WMI BIOS: Connected" : L"WMI BIOS: No access", 235, 52, 210, 20, gApp.fontNormal);
    MakeLabel(hwnd, IDC_LBL_CPU_TEMP, L"CPU: -- \x00B0" L"C", 510, 24, 178, 24, gApp.fontTemp, SS_RIGHT);
    MakeLabel(hwnd, IDC_LBL_CUR_MODE, L"Mode: --", 510, 52, 178, 20, gApp.fontNormal, SS_RIGHT);

    // Card 2: Quick Presets
    gApp.rcCardPresets = MkRect(16, 94, 688, 52);
    MakeLabel(hwnd, 0, L"Quick Presets:", 32, 111, 115, 20, gApp.fontBold);
    MakeButton(hwnd, IDC_BTN_PRESET_RAINBOW, L"Rainbow Gaming", 156, 105, 130, 30, gApp.fontBold);
    MakeButton(hwnd, IDC_BTN_PRESET_CYAN,    L"Cyber Cyan",     296, 105, 118, 30, gApp.fontBold);
    MakeButton(hwnd, IDC_BTN_PRESET_DUAL,    L"Green / Blue",   424, 105, 122, 30, gApp.fontBold);
    MakeButton(hwnd, IDC_BTN_PRESET_STEALTH, L"Stealth (Off)",  556, 105, 132, 30, gApp.fontBold);

    // Card 3: RGB Fans
    gApp.rcCardRgb = MkRect(16, 158, 688, 232);
    MakeLabel(hwnd, IDC_HDR_RGB, L"RGB FANS (USB ITE 8297 \x2014 Rear 0x11 / Front 0x13)", 32, 170, 560, 20, gApp.fontBold);

    MakeLabel(hwnd, 0, L"Target Fan", 32, 196, 200, 18, gApp.fontNormal);
    HWND hTarget = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
                                   gApp.S(32), gApp.S(215), gApp.S(318), gApp.S(160),
                                   hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CMB_FAN_TARGET)), nullptr, nullptr);
    SendMessageW(hTarget, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontNormal), FALSE);
    SendMessageW(hTarget, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Both Fans (0x11 + 0x13)"));
    SendMessageW(hTarget, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Front Fan Only (0x13)"));
    SendMessageW(hTarget, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Rear Fan Only (0x11)"));
    SendMessageW(hTarget, CB_SETCURSEL, 0, 0);

    MakeLabel(hwnd, 0, L"Effect", 368, 196, 200, 18, gApp.fontNormal);
    HWND hMode = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
                                 gApp.S(368), gApp.S(215), gApp.S(320), gApp.S(220),
                                 hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CMB_RGB_MODE)), nullptr, nullptr);
    SendMessageW(hMode, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontNormal), FALSE);
    for (const auto& m : kRgbModes) {
        SendMessageW(hMode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(m.label));
    }
    SendMessageW(hMode, CB_SETCURSEL, 0, 0);

    // Swatches + Preview + Hex + Color Picker button
    for (int i = 0; i < static_cast<int>(std::size(kSwatches)); ++i) {
        MakeButton(hwnd, IDC_SWATCH_BASE + i, L"", 32 + i * 32, 254, 26, 26, gApp.fontNormal);
    }
    gApp.rcColorPreview = MkRect(442, 254, 42, 26);
    HWND hHex = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"#00FFFF", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_UPPERCASE,
                                gApp.S(492), gApp.S(255), gApp.S(86), gApp.S(24),
                                hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TXT_HEX)), nullptr, nullptr);
    SendMessageW(hHex, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontMono), FALSE);
    MakeButton(hwnd, IDC_BTN_COLOR_PICK, L"Pick Color...", 586, 254, 102, 26, gApp.fontBold);

    // R, G, B Sliders
    MakeLabel(hwnd, 0, L"R", 32, 294, 16, 20, gApp.fontBold);
    MakeSlider(hwnd, IDC_SLD_R, 48, 292, 134, 24, 0, 255, gApp.curR);
    MakeLabel(hwnd, IDC_LBL_R, L"0", 184, 294, 30, 20, gApp.fontNormal, SS_RIGHT);

    MakeLabel(hwnd, 0, L"G", 254, 294, 16, 20, gApp.fontBold);
    MakeSlider(hwnd, IDC_SLD_G, 270, 292, 134, 24, 0, 255, gApp.curG);
    MakeLabel(hwnd, IDC_LBL_G, L"255", 406, 294, 30, 20, gApp.fontNormal, SS_RIGHT);

    MakeLabel(hwnd, 0, L"B", 476, 294, 16, 20, gApp.fontBold);
    MakeSlider(hwnd, IDC_SLD_B, 492, 292, 134, 24, 0, 255, gApp.curB);
    MakeLabel(hwnd, IDC_LBL_B, L"255", 628, 294, 30, 20, gApp.fontNormal, SS_RIGHT);

    // Brightness, Speed & Apply buttons
    MakeLabel(hwnd, 0, L"Brightness:", 32, 330, 76, 18, gApp.fontNormal);
    MakeLabel(hwnd, IDC_LBL_RGB_BRIGHT, L"4 / 4", 170, 330, 42, 18, gApp.fontBold, SS_RIGHT);
    MakeSlider(hwnd, IDC_SLD_RGB_BRIGHT, 32, 350, 180, 24, 1, 4, 4);

    MakeLabel(hwnd, 0, L"Speed:", 236, 330, 72, 18, gApp.fontNormal);
    MakeLabel(hwnd, IDC_LBL_RGB_SPEED, L"2 / 4", 374, 330, 42, 18, gApp.fontBold, SS_RIGHT);
    MakeSlider(hwnd, IDC_SLD_RGB_SPEED, 236, 350, 180, 24, 1, 4, 2);

    MakeButton(hwnd, IDC_BTN_APPLY_RGB, L"Apply RGB", 464, 344, 122, 32, gApp.fontBold);
    MakeButton(hwnd, IDC_BTN_OFF_RGB,   L"Turn Off",  594, 344,  94, 32, gApp.fontBold);

    // Card 4: BIOS Case Lights
    gApp.rcCardBios = MkRect(16, 402, 688, 100);
    MakeLabel(hwnd, IDC_HDR_BIOS, L"CASE LIGHTS (WMI BIOS \x2014 Front 'Y' Logo 0x01 / Internal Light 0x02)", 32, 414, 620, 20, gApp.fontBold);

    MakeLabel(hwnd, 0, L"Front 'Y' Logo (0x01)", 32, 439, 170, 18, gApp.fontNormal);
    HWND hLogo = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
                                 gApp.S(32), gApp.S(458), gApp.S(182), gApp.S(160),
                                 hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CMB_LOGO_MODE)), nullptr, nullptr);
    SendMessageW(hLogo, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontNormal), FALSE);

    MakeLabel(hwnd, 0, L"Internal Light (0x02)", 226, 439, 170, 18, gApp.fontNormal);
    HWND hInt = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST,
                                gApp.S(226), gApp.S(458), gApp.S(182), gApp.S(160),
                                hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CMB_INT_MODE)), nullptr, nullptr);
    SendMessageW(hInt, WM_SETFONT, reinterpret_cast<WPARAM>(gApp.fontNormal), FALSE);

    for (const auto& bm : kBiosModes) {
        SendMessageW(hLogo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(bm.label));
        SendMessageW(hInt,  CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(bm.label));
    }
    SendMessageW(hLogo, CB_SETCURSEL, 1, 0);
    SendMessageW(hInt,  CB_SETCURSEL, 1, 0);

    MakeLabel(hwnd, 0, L"Brightness", 422, 439, 80, 18, gApp.fontNormal);
    MakeLabel(hwnd, IDC_LBL_BIOS_BRIGHT, L"4 / 4", 514, 439, 36, 18, gApp.fontBold, SS_RIGHT);
    MakeSlider(hwnd, IDC_SLD_BIOS_BRIGHT, 420, 458, 132, 24, 1, 4, 4);

    MakeButton(hwnd, IDC_BTN_APPLY_BIOS, L"Apply Lights", 564, 454, 124, 30, gApp.fontBold);

    // Card 5: Fan / Thermal Modes
    gApp.rcCardFan = MkRect(16, 514, 688, 86);
    MakeLabel(hwnd, IDC_HDR_FAN, L"FAN SPEED / THERMAL MODE (WMI BIOS)", 32, 526, 540, 20, gApp.fontBold);
    MakeButton(hwnd, IDC_BTN_MODE_QUIET,   L"Quiet (1)",       32, 554, 156, 32, gApp.fontBold);
    MakeButton(hwnd, IDC_BTN_MODE_BALANCE, L"Balance (2)",    198, 554, 156, 32, gApp.fontBold);
    MakeButton(hwnd, IDC_BTN_MODE_PERF,    L"Performance (3)",364, 554, 156, 32, gApp.fontBold);
    MakeButton(hwnd, IDC_BTN_MODE_FULL,    L"FullSpeed (4)",  530, 554, 158, 32, gApp.fontBold);

    // Card 6: Persistence & Startup
    gApp.startupEnabled = IsStartupTaskEnabled();
    gApp.rcCardStartup = MkRect(16, 612, 688, 52);
    MakeButton(hwnd, IDC_BTN_STARTUP_TOGGLE,
               gApp.startupEnabled ? L"Startup Restore: ON" : L"Startup Restore: OFF",
               32, 623, 174, 30, gApp.fontBold);
    MakeButton(hwnd, IDC_BTN_RESTORE_SAVED, L"Apply Saved Now", 216, 623, 140, 30, gApp.fontBold);
    MakeLabel(hwnd, IDC_LBL_STARTUP_INFO, L"Auto-saved to LegionControl.ini (runs elevated at logon)", 368, 630, 324, 18, gApp.fontNormal);

    // Status bar
    MakeLabel(hwnd, IDC_LBL_STATUSBAR, L"Ready.", 20, 672, 680, 20, gApp.fontNormal);

    // Restore saved RGB UI controls if LegionControl.ini exists
    if (gApp.cfg.exists) {
        const FanRgbState& uiFan = (gApp.cfg.fanTargetIdx == 1) ? gApp.cfg.front : gApp.cfg.rear;
        SendMessageW(hTarget, CB_SETCURSEL, std::clamp(gApp.cfg.fanTargetIdx, 0, 2), 0);
        SendMessageW(hMode, CB_SETCURSEL, RgbModeCodeToIndex(uiFan.mode), 0);
        SendDlgItemMessageW(hwnd, IDC_SLD_RGB_BRIGHT, TBM_SETPOS, TRUE, uiFan.bright);
        SendDlgItemMessageW(hwnd, IDC_SLD_RGB_SPEED,  TBM_SETPOS, TRUE, uiFan.speed);
        wchar_t btxt[16];
        swprintf(btxt, 16, L"%u / 4", uiFan.bright); SetDlgItemTextW(hwnd, IDC_LBL_RGB_BRIGHT, btxt);
        swprintf(btxt, 16, L"%u / 4", uiFan.speed);  SetDlgItemTextW(hwnd, IDC_LBL_RGB_SPEED, btxt);
        SetColorRGB(uiFan.r, uiFan.g, uiFan.b, true);
    }

    // Disable WMI controls if not connected
    if (!gApp.wmi.IsConnected()) {
        EnableWindow(GetDlgItem(hwnd, IDC_BTN_APPLY_BIOS), FALSE);
        for (int id = IDC_BTN_MODE_QUIET; id <= IDC_BTN_MODE_FULL; ++id)
            EnableWindow(GetDlgItem(hwnd, id), FALSE);
    } else {
        // Initialize BIOS LED dropdowns from live hardware state
        uint32_t d1 = 0, d2 = 0;
        if (gApp.wmi.GetLed(1, d1) && gApp.wmi.GetLed(2, d2)) {
            uint32_t m1 = (d1 >> 8) & 0xFFu;
            uint32_t m2 = (d2 >> 8) & 0xFFu;
            uint32_t br = (d1 >> 16) & 0xFFu;
            if (m1 >= 1 && m1 <= 4) { SendMessageW(hLogo, CB_SETCURSEL, m1 - 1, 0); gApp.cfg.logoMode = m1; }
            if (m2 >= 1 && m2 <= 4) { SendMessageW(hInt,  CB_SETCURSEL, m2 - 1, 0); gApp.cfg.internalMode = m2; }
            if (br >= 1 && br <= 4) {
                SendDlgItemMessageW(hwnd, IDC_SLD_BIOS_BRIGHT, TBM_SETPOS, TRUE, br);
                wchar_t btxt[16]; swprintf(btxt, 16, L"%u / 4", br);
                SetDlgItemTextW(hwnd, IDC_LBL_BIOS_BRIGHT, btxt);
                gApp.cfg.biosBright = br;
            }
        }
        RefreshTelemetry();
        if (gApp.activeThermalMode >= 1 && gApp.activeThermalMode <= 4) {
            gApp.cfg.thermalMode = gApp.activeThermalMode;
        }
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        gApp.hwnd = hwnd;
        CreateAllControls(hwnd);
        SetTimer(hwnd, IDT_TELEMETRY, 2000, nullptr);
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT client{};
        GetClientRect(hwnd, &client);
        FillRect(hdc, &client, gApp.brBg);

        int rad = gApp.S(12);
        DrawRoundedCard(hdc, gApp.rcCardHeader,  kColCard, kColCardBorder, rad);
        DrawRoundedCard(hdc, gApp.rcCardPresets, kColCard, kColCardBorder, rad);
        DrawRoundedCard(hdc, gApp.rcCardRgb,     kColCard, kColCardBorder, rad);
        DrawRoundedCard(hdc, gApp.rcCardBios,    kColCard, kColCardBorder, rad);
        DrawRoundedCard(hdc, gApp.rcCardFan,     kColCard, kColCardBorder, rad);
        DrawRoundedCard(hdc, gApp.rcCardStartup, kColCard, kColCardBorder, rad);

        // Live color preview rectangle
        DrawRoundedCard(hdc, gApp.rcColorPreview, RGB(gApp.curR, gApp.curG, gApp.curB), RGB(90, 100, 115), gApp.S(6));

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_LBUTTONUP: {
        POINT pt{ static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
        if (PtInRect(&gApp.rcColorPreview, pt)) {
            OpenNativeColorPicker();
        }
        return 0;
    }

    case WM_DRAWITEM:
        HandleDrawItem(reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
        return TRUE;

    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        HWND ctrl = reinterpret_cast<HWND>(lParam);
        int id = GetDlgCtrlID(ctrl);
        SetBkMode(hdc, OPAQUE);

        if (id == IDC_LBL_STATUSBAR) {
            SetBkColor(hdc, kColBg);
            SetTextColor(hdc, gApp.statusIsError ? kColRed : kColMuted);
            return reinterpret_cast<LRESULT>(gApp.brBg);
        }

        SetBkColor(hdc, kColCard);
        if (id == IDC_LBL_USB_STATUS) {
            SetTextColor(hdc, gApp.hid.IsOpen() ? kColGreen : kColRed);
        } else if (id == IDC_LBL_WMI_STATUS) {
            SetTextColor(hdc, gApp.wmi.IsConnected() ? kColGreen : kColOrange);
        } else if (id == IDC_LBL_CPU_TEMP) {
            SetTextColor(hdc, gApp.lastCpuTemp >= 80 ? kColRed : (gApp.lastCpuTemp >= 65 ? kColOrange : kColGreen));
        } else if (id == IDC_LBL_CUR_MODE || id == IDC_LBL_R || id == IDC_LBL_G || id == IDC_LBL_B || id == IDC_LBL_STARTUP_INFO) {
            SetTextColor(hdc, kColMuted);
        } else if (id == IDC_HDR_RGB || id == IDC_HDR_BIOS || id == IDC_HDR_FAN) {
            SetTextColor(hdc, kColAccentBdr);
        } else {
            wchar_t txt[16]{};
            GetWindowTextW(ctrl, txt, 16);
            if (wcscmp(txt, L"R") == 0) SetTextColor(hdc, kColRed);
            else if (wcscmp(txt, L"G") == 0) SetTextColor(hdc, kColGreen);
            else if (wcscmp(txt, L"B") == 0) SetTextColor(hdc, kColAccentBdr);
            else SetTextColor(hdc, kColText);
        }
        return reinterpret_cast<LRESULT>(gApp.brCard);
    }

    case WM_CTLCOLOREDIT: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetBkColor(hdc, kColEditBg);
        SetTextColor(hdc, kColText);
        return reinterpret_cast<LRESULT>(gApp.brEdit);
    }

    case WM_HSCROLL: {
        HWND src = reinterpret_cast<HWND>(lParam);
        int id = GetDlgCtrlID(src);
        if (id == IDC_SLD_R || id == IDC_SLD_G || id == IDC_SLD_B) {
            gApp.curR = static_cast<uint8_t>(SendDlgItemMessageW(hwnd, IDC_SLD_R, TBM_GETPOS, 0, 0));
            gApp.curG = static_cast<uint8_t>(SendDlgItemMessageW(hwnd, IDC_SLD_G, TBM_GETPOS, 0, 0));
            gApp.curB = static_cast<uint8_t>(SendDlgItemMessageW(hwnd, IDC_SLD_B, TBM_GETPOS, 0, 0));
            SyncColorUI(true);
        } else if (id == IDC_SLD_RGB_BRIGHT) {
            wchar_t b[16]; swprintf(b, 16, L"%d / 4", static_cast<int>(SendMessageW(src, TBM_GETPOS, 0, 0)));
            SetDlgItemTextW(hwnd, IDC_LBL_RGB_BRIGHT, b);
        } else if (id == IDC_SLD_RGB_SPEED) {
            wchar_t b[16]; swprintf(b, 16, L"%d / 4", static_cast<int>(SendMessageW(src, TBM_GETPOS, 0, 0)));
            SetDlgItemTextW(hwnd, IDC_LBL_RGB_SPEED, b);
        } else if (id == IDC_SLD_BIOS_BRIGHT) {
            wchar_t b[16]; swprintf(b, 16, L"%d / 4", static_cast<int>(SendMessageW(src, TBM_GETPOS, 0, 0)));
            SetDlgItemTextW(hwnd, IDC_LBL_BIOS_BRIGHT, b);
        }
        return 0;
    }

    case WM_COMMAND: {
        int id   = LOWORD(wParam);
        int code = HIWORD(wParam);

        if (id == IDC_TXT_HEX && code == EN_CHANGE && !gApp.updatingColor) {
            wchar_t buf[32]{};
            GetDlgItemTextW(hwnd, IDC_TXT_HEX, buf, 32);
            const wchar_t* p = (buf[0] == L'#') ? (buf + 1) : buf;
            if (wcslen(p) == 6) {
                wchar_t* endp = nullptr;
                unsigned long val = wcstoul(p, &endp, 16);
                if (endp && *endp == L'\0') {
                    SetColorRGB(static_cast<uint8_t>((val >> 16) & 0xFF),
                                static_cast<uint8_t>((val >> 8) & 0xFF),
                                static_cast<uint8_t>(val & 0xFF), false);
                }
            }
            return 0;
        }

        if (code != BN_CLICKED) break;

        if (id >= IDC_SWATCH_BASE && id < IDC_SWATCH_BASE + static_cast<int>(std::size(kSwatches))) {
            COLORREF c = kSwatches[id - IDC_SWATCH_BASE].rgb;
            SetColorRGB(GetRValue(c), GetGValue(c), GetBValue(c), true);
            for (int i = 0; i < static_cast<int>(std::size(kSwatches)); ++i)
                InvalidateRect(GetDlgItem(hwnd, IDC_SWATCH_BASE + i), nullptr, FALSE);
            return 0;
        }

        switch (id) {
        case IDC_BTN_COLOR_PICK:
            OpenNativeColorPicker();
            return 0;

        case IDC_BTN_APPLY_RGB:
            ApplyRgbFromUI();
            return 0;

        case IDC_BTN_OFF_RGB:
            if (gApp.hid.SetZone(0x11, 0x00, 1, 1, 0, 0, 0) &&
                gApp.hid.SetZone(0x13, 0x00, 1, 1, 0, 0, 0) &&
                gApp.hid.ApplyFans()) {
                gApp.cfg.rear  = { 0x00, 1, 1, 0, 0, 0 };
                gApp.cfg.front = { 0x00, 1, 1, 0, 0, 0 };
                SaveConfigToDisk();
                SetStatusText(L"RGB fans turned off & saved.");
            } else {
                SetStatusText(L"Failed to turn off RGB fans.", true);
            }
            return 0;

        case IDC_BTN_APPLY_BIOS:
            ApplyBiosFromUI();
            return 0;

        case IDC_BTN_MODE_QUIET:   ApplyThermalMode(1); return 0;
        case IDC_BTN_MODE_BALANCE: ApplyThermalMode(2); return 0;
        case IDC_BTN_MODE_PERF:    ApplyThermalMode(3); return 0;
        case IDC_BTN_MODE_FULL:    ApplyThermalMode(4); return 0;

        case IDC_BTN_STARTUP_TOGGLE: {
            bool want = !gApp.startupEnabled;
            if (want && !gApp.cfg.exists) {
                SaveConfigToDisk();
            }
            if (SetStartupTaskEnabled(want)) {
                gApp.startupEnabled = want;
                HWND hBtn = GetDlgItem(hwnd, IDC_BTN_STARTUP_TOGGLE);
                SetWindowTextW(hBtn, want ? L"Startup Restore: ON" : L"Startup Restore: OFF");
                InvalidateRect(hBtn, nullptr, FALSE);
                SetStatusText(want
                    ? L"Windows startup restore ENABLED (scheduled task 'LegionControlRestoreOnLogon')."
                    : L"Windows startup restore DISABLED.");
            } else {
                SetStatusText(L"Failed to update Windows startup task (requires Administrator).", true);
            }
            return 0;
        }

        case IDC_BTN_RESTORE_SAVED:
            LoadConfigFromDisk();
            if (!gApp.cfg.exists) {
                SetStatusText(L"No saved preset yet. Apply any color, light, or mode first.", true);
                return 0;
            }
            if (ApplySavedConfigToHardware()) {
                SendDlgItemMessageW(hwnd, IDC_CMB_LOGO_MODE, CB_SETCURSEL, gApp.cfg.logoMode - 1, 0);
                SendDlgItemMessageW(hwnd, IDC_CMB_INT_MODE,  CB_SETCURSEL, gApp.cfg.internalMode - 1, 0);
                SendDlgItemMessageW(hwnd, IDC_SLD_BIOS_BRIGHT, TBM_SETPOS, TRUE, gApp.cfg.biosBright);
                wchar_t btxt[16]; swprintf(btxt, 16, L"%u / 4", gApp.cfg.biosBright);
                SetDlgItemTextW(hwnd, IDC_LBL_BIOS_BRIGHT, btxt);
                RefreshTelemetry();
                SetStatusText(L"Saved preset from LegionControl.ini applied to hardware.");
            } else {
                SetStatusText(L"Failed to apply saved preset.", true);
            }
            return 0;

        case IDC_BTN_PRESET_RAINBOW:
            SendDlgItemMessageW(hwnd, IDC_CMB_RGB_MODE, CB_SETCURSEL, 1, 0);
            gApp.hid.SetZone(0x11, 0x09, 2, 4, 255, 255, 255);
            gApp.hid.SetZone(0x13, 0x09, 2, 4, 255, 255, 255);
            gApp.hid.ApplyFans();
            gApp.cfg.rear  = { 0x09, 2, 4, 255, 255, 255 };
            gApp.cfg.front = { 0x09, 2, 4, 255, 255, 255 };
            gApp.cfg.fanTargetIdx = 0;
            if (gApp.wmi.IsConnected()) {
                gApp.wmi.SetLed(1, 2, 4);
                gApp.wmi.SetLed(2, 2, 4);
                gApp.wmi.SetSmartFanMode(3);
                gApp.cfg.logoMode = 2; gApp.cfg.internalMode = 2; gApp.cfg.biosBright = 4; gApp.cfg.thermalMode = 3;
                SendDlgItemMessageW(hwnd, IDC_CMB_LOGO_MODE, CB_SETCURSEL, 1, 0);
                SendDlgItemMessageW(hwnd, IDC_CMB_INT_MODE,  CB_SETCURSEL, 1, 0);
                RefreshTelemetry();
            }
            SaveConfigToDisk();
            SetStatusText(L"Preset 'Rainbow Gaming' applied & saved.");
            return 0;

        case IDC_BTN_PRESET_CYAN:
            SetColorRGB(0, 255, 255, true);
            SendDlgItemMessageW(hwnd, IDC_CMB_RGB_MODE, CB_SETCURSEL, 0, 0);
            gApp.hid.SetZone(0x11, 0x01, 2, 4, 0, 255, 255);
            gApp.hid.SetZone(0x13, 0x01, 2, 4, 0, 255, 255);
            gApp.hid.ApplyFans();
            gApp.cfg.rear  = { 0x01, 2, 4, 0, 255, 255 };
            gApp.cfg.front = { 0x01, 2, 4, 0, 255, 255 };
            gApp.cfg.fanTargetIdx = 0;
            if (gApp.wmi.IsConnected()) {
                gApp.wmi.SetLed(1, 4, 4);
                gApp.wmi.SetLed(2, 2, 4);
                gApp.wmi.SetSmartFanMode(2);
                gApp.cfg.logoMode = 4; gApp.cfg.internalMode = 2; gApp.cfg.biosBright = 4; gApp.cfg.thermalMode = 2;
                SendDlgItemMessageW(hwnd, IDC_CMB_LOGO_MODE, CB_SETCURSEL, 3, 0);
                SendDlgItemMessageW(hwnd, IDC_CMB_INT_MODE,  CB_SETCURSEL, 1, 0);
                RefreshTelemetry();
            }
            SaveConfigToDisk();
            SetStatusText(L"Preset 'Cyber Cyan' applied & saved.");
            return 0;

        case IDC_BTN_PRESET_DUAL:
            gApp.hid.SetZone(0x13, 0x01, 2, 4, 0, 255, 0);
            gApp.hid.SetZone(0x11, 0x01, 2, 4, 0, 68, 255);
            gApp.hid.ApplyFans();
            gApp.cfg.front = { 0x01, 2, 4, 0, 255, 0 };
            gApp.cfg.rear  = { 0x01, 2, 4, 0, 68, 255 };
            if (gApp.wmi.IsConnected()) {
                gApp.wmi.SetLed(1, 2, 4);
                gApp.wmi.SetLed(2, 2, 4);
                gApp.cfg.logoMode = 2; gApp.cfg.internalMode = 2; gApp.cfg.biosBright = 4;
                SendDlgItemMessageW(hwnd, IDC_CMB_LOGO_MODE, CB_SETCURSEL, 1, 0);
                SendDlgItemMessageW(hwnd, IDC_CMB_INT_MODE,  CB_SETCURSEL, 1, 0);
            }
            SaveConfigToDisk();
            SetStatusText(L"Preset 'Green / Blue' applied & saved.");
            return 0;

        case IDC_BTN_PRESET_STEALTH:
            gApp.hid.SetZone(0x11, 0x00, 1, 1, 0, 0, 0);
            gApp.hid.SetZone(0x13, 0x00, 1, 1, 0, 0, 0);
            gApp.hid.ApplyFans();
            gApp.cfg.rear  = { 0x00, 1, 1, 0, 0, 0 };
            gApp.cfg.front = { 0x00, 1, 1, 0, 0, 0 };
            gApp.cfg.fanTargetIdx = 0;
            if (gApp.wmi.IsConnected()) {
                gApp.wmi.SetLed(1, 1, 4);
                gApp.wmi.SetLed(2, 1, 4);
                gApp.wmi.SetSmartFanMode(1);
                gApp.cfg.logoMode = 1; gApp.cfg.internalMode = 1; gApp.cfg.biosBright = 4; gApp.cfg.thermalMode = 1;
                SendDlgItemMessageW(hwnd, IDC_CMB_LOGO_MODE, CB_SETCURSEL, 0, 0);
                SendDlgItemMessageW(hwnd, IDC_CMB_INT_MODE,  CB_SETCURSEL, 0, 0);
                RefreshTelemetry();
            }
            SaveConfigToDisk();
            SetStatusText(L"Preset 'Stealth' applied & saved.");
            return 0;
        }
        return 0;
    }

    case WM_TIMER:
        if (wParam == IDT_TELEMETRY) RefreshTelemetry();
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, IDT_TELEMETRY);
        if (gApp.fontNormal) DeleteObject(gApp.fontNormal);
        if (gApp.fontBold)   DeleteObject(gApp.fontBold);
        if (gApp.fontTitle)  DeleteObject(gApp.fontTitle);
        if (gApp.fontTemp)   DeleteObject(gApp.fontTemp);
        if (gApp.fontMono)   DeleteObject(gApp.fontMono);
        if (gApp.brBg)       DeleteObject(gApp.brBg);
        if (gApp.brCard)     DeleteObject(gApp.brCard);
        if (gApp.brEdit)     DeleteObject(gApp.brEdit);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR lpCmdLine, int nCmdShow) {
    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(hrCom)) {
        CoInitializeSecurity(nullptr, -1, nullptr, nullptr,
                             RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE,
                             nullptr, EOAC_NONE, nullptr);
    }

    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES };
    InitCommonControlsEx(&icc);

    LoadConfigFromDisk();

    // Silent startup restore mode (--apply-saved): retries briefly while boot services settle
    if (lpCmdLine && wcsstr(lpCmdLine, L"--apply-saved") != nullptr) {
        if (!gApp.cfg.exists) {
            CoUninitialize();
            return 0;
        }
        bool ok = false;
        for (int attempt = 0; attempt < 5; ++attempt) {
            if (!gApp.hid.IsOpen()) gApp.hid.Open();
            if (!gApp.wmi.IsConnected()) gApp.wmi.Connect();
            if (gApp.hid.IsOpen() && gApp.wmi.IsConnected()) {
                ok = ApplySavedConfigToHardware();
                if (ok) break;
            }
            Sleep(1000);
        }
        if (!ok) ApplySavedConfigToHardware();
        gApp.wmi.Close();
        gApp.hid.Close();
        CoUninitialize();
        return ok ? 0 : 1;
    }

    bool hidOk = gApp.hid.Open();
    bool wmiOk = gApp.wmi.Connect();

    // Support non-interactive self-test for build verification
    if (lpCmdLine && wcsstr(lpCmdLine, L"--selftest") != nullptr) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            FILE* f = nullptr;
            freopen_s(&f, "CONOUT$", "w", stdout);
        }
        uint32_t mode = 0, temp = 0, led1 = 0, led2 = 0;
        if (wmiOk) {
            gApp.wmi.GetSmartFanMode(mode);
            gApp.wmi.GetCpuTemp(temp);
            gApp.wmi.GetLed(1, led1);
            gApp.wmi.GetLed(2, led2);
        }
        wprintf(L"NATIVE SELF-TEST OK | HID=%d | WMI=%d | Mode=%u | CpuTemp=%uC | LED1=0x%06X | LED2=0x%06X | HasIni=%d\n",
                hidOk ? 1 : 0, wmiOk ? 1 : 0, mode, temp, led1, led2, gApp.cfg.exists ? 1 : 0);
        fflush(stdout);
        gApp.wmi.Close();
        gApp.hid.Close();
        CoUninitialize();
        return (hidOk && wmiOk) ? 0 : 1;
    }

    HDC screenDC = GetDC(nullptr);
    gApp.dpi = GetDeviceCaps(screenDC, LOGPIXELSX);
    ReleaseDC(nullptr, screenDC);
    if (gApp.dpi <= 0) gApp.dpi = 96;

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon         = LoadIconW(nullptr, IDI_APPLICATION);
    wc.lpszClassName = L"LegionT5ControlWndClass";
    RegisterClassExW(&wc);

    RECT wr{ 0, 0, gApp.S(720), gApp.S(702) };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int winW = wr.right - wr.left;
    int winH = wr.bottom - wr.top;
    int posX = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
    int posY = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Legion T5-28IMB05 Control Center",
                                style, posX, posY, winW, winH,
                                nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return 1;

    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    gApp.wmi.Close();
    gApp.hid.Close();
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
