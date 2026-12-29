// AuraEffect @TheMakimo - port ASI (GTA SA 1.0 US, SA-MP 0.3.7 R1/R3)
#include <windows.h>
#include <d3d9.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include <MinHook.h>
#include "imgui.h"
#include "imgui_impl_dx9.h"
#include "imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static HMODULE self;
static std::string dir;
static bool menu = false, ready = false, cmdDone = false;
static int aura = 0, jumlah = 30, warnaMode = 0;
static float ukuran = 1.0f, kecepatan = 1.0f, tinggi = 0.08f, hue = 0.55f;

static void Log(const char* text) {
    FILE* f = nullptr;
    if (fopen_s(&f, (dir + "AuraEffect.log").c_str(), "a") || !f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "[%02d:%02d:%02d] %s\n", t.wHour, t.wMinute, t.wSecond, text);
    fclose(f);
}

// ---------- setting ----------
static void Put(const char* k, float v) {
    char b[32]; sprintf_s(b, "%.3f", v);
    WritePrivateProfileStringA("main", k, b, (dir + "AuraEffect.ini").c_str());
}
static float Get(const char* k, float def) {
    char b[32];
    GetPrivateProfileStringA("main", k, "", b, sizeof b, (dir + "AuraEffect.ini").c_str());
    return b[0] ? (float)atof(b) : def;
}
static void Save() {
    Put("aura", (float)aura); Put("jumlah", (float)jumlah); Put("mode", (float)warnaMode);
    Put("ukuran", ukuran); Put("kecepatan", kecepatan); Put("tinggi", tinggi); Put("hue", hue);
}
static void Load() {
    aura = (int)Get("aura", 0); jumlah = (int)Get("jumlah", 30); warnaMode = (int)Get("mode", 0);
    ukuran = Get("ukuran", 1); kecepatan = Get("kecepatan", 1);
    tinggi = Get("tinggi", 0.08f); hue = Get("hue", 0.55f);
}

// ---------- kursor & kamera ----------
static void Patch(DWORD addr, const void* data, size_t n) {
    DWORD old;
    VirtualProtect((void*)addr, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void*)addr, data, n);
    VirtualProtect((void*)addr, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)addr, n);
}
static void SetMenu(bool open) {
    static BYTE oldUpdate[5], oldSetPos;
    if (open == menu) return;
    menu = open;
    if (open) {
        memcpy(oldUpdate, (void*)0x541DF5, 5); oldSetPos = *(BYTE*)0x6194A0;
        BYTE nop[5] = { 0x90, 0x90, 0x90, 0x90, 0x90 }, ret = 0xC3;
        Patch(0x541DF5, nop, 5); Patch(0x6194A0, &ret, 1);
    } else {
        Patch(0x541DF5, oldUpdate, 5); Patch(0x6194A0, &oldSetPos, 1);
        ((void(__cdecl*)())0x541BD0)(); // bersihkan riwayat mouse
        Save();
    }
    Log(open ? "Menu dibuka" : "Menu ditutup");
}

// ---------- perintah SA-MP ----------
static void __cdecl CmdAura(const char*) { SetMenu(!menu); }
static void RegisterCommand() {
    BYTE* samp = (BYTE*)GetModuleHandleA("samp.dll");
    if (!samp) return;
    auto nt = (IMAGE_NT_HEADERS*)(samp + ((IMAGE_DOS_HEADER*)samp)->e_lfanew);
    DWORD entry = nt->OptionalHeader.AddressOfEntryPoint, input = 0, add = 0;
    if (entry == 0x31DF13) { input = 0x21A0E8; add = 0x65AD0; }      // R1
    else if (entry == 0xCC4D0) { input = 0x26E8CC; add = 0x69000; }  // R3
    else { cmdDone = true; Log("Versi SA-MP belum didukung, pakai F3"); return; }
    void* p = *(void**)(samp + input);
    if (!p) return; // SA-MP belum siap, coba frame berikutnya
    typedef void(__thiscall* Add_t)(void*, const char*, void(__cdecl*)(const char*));
    ((Add_t)(samp + add))(p, "auraeffct", CmdAura);
    ((Add_t)(samp + add))(p, "auraeffect", CmdAura);
    cmdDone = true;
    Log("Perintah /auraeffct terdaftar");
}

// ---------- gambar 3D ----------
struct P3 { float x, y, z; };
static ImDrawList* dl;
static bool Proj(P3 p, ImVec2& out, float& s) {
    const float* m = (const float*)0xB6FA2C; // view matrix
    float x = m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12];
    float y = m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13];
    float z = m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14];
    if (z < 1.0f) return false;
    float w = (float)*(int*)0xC17044, h = (float)*(int*)0xC17048;
    out = ImVec2(x * w / z, y * h / z);
    s = h / z;
    return true;
}
static ImU32 Warna(float r, float g, float b) {
    if (warnaMode) {
        float h = warnaMode == 1 ? hue : (float)fmod(ImGui::GetTime() * 0.15, 1.0);
        ImGui::ColorConvertHSVtoRGB(h, 0.9f, 1.0f, r, g, b);
    }
    return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, 1));
}
static void Garis(P3 a, P3 b, float lebar) {
    ImVec2 p, q; float s, s2;
    if (!Proj(a, p, s) || !Proj(b, q, s2)) return;
    float w = fmaxf(2.6f, lebar * s * 2.4f);
    dl->AddLine(p, q, Warna(0.08f, 0.5f, 1), w);
    dl->AddLine(p, q, IM_COL32(220, 245, 255, 255), fmaxf(1, w * 0.38f));
}
static float Acak(float n) { float v = sinf(n * 12.9898f) * 43758.5453f; return v - floorf(v); }
static P3 Titik(P3 c, float r, float a, float h) { return { c.x + cosf(a) * r, c.y + sinf(a) * r, c.z + h }; }
static void Cincin(P3 c, float r, float h, float lebar, float rot, float miring) {
    P3 prev{};
    for (int i = 0; i <= 36; i++) {
        float a = i / 36.0f * 6.2831853f;
        P3 p = Titik(c, r, a + rot, h + cosf(a) * miring);
        if (i) Garis(prev, p, lebar);
        prev = p;
    }
}
static void Petir(const P3* path, int n, float seed, float goyang, float lebar) {
    P3 prev = path[0];
    for (int k = 0; k + 1 < n; k++)
        for (int i = 1; i <= 4; i++) {
            float u = i / 4.0f, q = seed + k * 10 + i, g = i < 4 ? goyang : 0;
            P3 a = path[k], b = path[k + 1];
            P3 p = { a.x + (b.x - a.x) * u + (Acak(q) - 0.5f) * g,
                     a.y + (b.y - a.y) * u + (Acak(q + 31) - 0.5f) * g,
                     a.z + (b.z - a.z) * u + (Acak(q + 67) - 0.5f) * g * 0.6f };
            Garis(prev, p, lebar);
            prev = p;
        }
}
static void Electric(P3 c, float t) {
    const float TAU = 6.2831853f, s = ukuran;
    float seed = floorf(t * 9) * 17;
    Cincin(c, 0.87f * s, -0.98f + tinggi, 0.011f, 0, 0);
    Cincin(c, 0.66f * s, 0.12f, 0.008f, t * 2.4f, 0.30f * s);
    Cincin(c, 0.60f * s, 0.22f, 0.006f, -t * 2 + 2, -0.20f * s);
    Cincin(c, 0.55f * s, 0.00f, 0.005f, t * 1.6f + 4, 0.14f * s);
    for (int i = 0; i < 4; i++) {
        float a = i * TAU / 4 + 0.15f + sinf(t * 0.7f) * 0.2f;
        P3 path[4] = { Titik(c, 0.28f * s, a - 0.4f, 0.72f), Titik(c, 0.6f * s, a, 0.2f),
                       Titik(c, 0.55f * s, a + 0.3f, -0.3f), Titik(c, 0.87f * s, a + 0.1f, -0.98f + tinggi) };
        Petir(path, 4, seed + i * 200, 0.17f, 0.011f);
    }
    for (int i = 1; i <= jumlah; i++) {
        float u = (float)fmod(t * 0.6f + Acak((float)i), 1.0);
        P3 p = Titik(c, (0.3f + Acak(i + 100.f) * 0.6f) * s, Acak(i + 7.f) * TAU,
                     -0.6f + Acak(i + 200.f) * 1.5f + u * 0.3f);
        ImVec2 o; float k;
        if (Proj(p, o, k)) dl->AddCircleFilled(o, fmaxf(1.8f, 0.0165f * k * sinf(u * 3.14159f)), Warna(0.3f, 0.72f, 1), 10);
    }
}
static void DrawAura() {
    BYTE* ped = *(BYTE**)0xB6F5F0;
    if (!aura || !ped) return;
    BYTE* mat = *(BYTE**)(ped + 0x14);
    if (!mat) return;
    dl = ImGui::GetBackgroundDrawList();
    Electric(*(P3*)(mat + 0x30), (float)ImGui::GetTime() * kecepatan);
}

// ---------- menu ----------
static void DrawMenu() {
    if (!menu) return;
    bool open = true;
    ImGui::SetNextWindowSize(ImVec2(420, 0), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Aura Effect By TheMakimo", &open)) {
        ImGui::RadioButton("Matikan", &aura, 0); ImGui::SameLine();
        ImGui::RadioButton("Electric", &aura, 1);
        ImGui::SliderInt("Jumlah partikel", &jumlah, 8, 60);
        ImGui::SliderFloat("Ukuran", &ukuran, 0.6f, 1.8f, "%.1f");
        ImGui::SliderFloat("Kecepatan", &kecepatan, 0.3f, 2.5f, "%.1f");
        ImGui::SliderFloat("Tinggi dari jalan", &tinggi, 0.0f, 0.5f, "%.2f");
        ImGui::Combo("Warna", &warnaMode, "Asli\0Warnamu\0Pelangi\0");
        ImGui::SliderFloat("Geser warna", &hue, 0, 1);
    }
    ImGui::End();
    if (!open) SetMenu(false);
}

// ---------- hook ----------
typedef HRESULT(__stdcall* EndScene_t)(IDirect3DDevice9*);
typedef HRESULT(__stdcall* Reset_t)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
static EndScene_t oEndScene;
static Reset_t oReset;
static WNDPROC oWndProc;

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_KEYDOWN && w == VK_F3 && !(l & 0x40000000)) { SetMenu(!menu); return 0; }
    if (menu) {
        if (m == WM_KEYDOWN && w == VK_ESCAPE) { SetMenu(false); return 0; }
        ImGui_ImplWin32_WndProcHandler(h, m, w, l);
        if ((m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || m == WM_CHAR || m == WM_KEYDOWN) return 0;
    }
    return CallWindowProcA(oWndProc, h, m, w, l);
}
static HRESULT __stdcall hkEndScene(IDirect3DDevice9* dev) {
    if (!ready) {
        D3DDEVICE_CREATION_PARAMETERS cp;
        dev->GetCreationParameters(&cp);
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        ImGui_ImplWin32_Init(cp.hFocusWindow);
        ImGui_ImplDX9_Init(dev);
        oWndProc = (WNDPROC)SetWindowLongPtrA(cp.hFocusWindow, GWLP_WNDPROC, (LONG_PTR)WndProc);
        ready = true;
        Log("Menu dan hook siap");
    }
    if (!cmdDone) RegisterCommand();
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::GetIO().MouseDrawCursor = menu;
    ImGui::NewFrame();
    DrawAura();
    DrawMenu();
    ImGui::EndFrame();
    ImGui::Render();
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
    return oEndScene(dev);
}
static HRESULT __stdcall hkReset(IDirect3DDevice9* dev, D3DPRESENT_PARAMETERS* pp) {
    if (ready) ImGui_ImplDX9_InvalidateDeviceObjects();
    return oReset(dev, pp);
}
static DWORD WINAPI Init(LPVOID) {
    while (!*(IDirect3DDevice9**)0xC97C28) Sleep(100);
    Sleep(3000);
    void** vt = *(void***)*(IDirect3DDevice9**)0xC97C28;
    if (MH_Initialize() != MH_OK ||
        MH_CreateHook(vt[42], (void*)hkEndScene, (void**)&oEndScene) != MH_OK ||
        MH_CreateHook(vt[16], (void*)hkReset, (void**)&oReset) != MH_OK ||
        MH_EnableHook(MH_ALL_HOOKS) != MH_OK) Log("GAGAL memasang hook");
    return 0;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        self = h;
        DisableThreadLibraryCalls(h);
        char path[MAX_PATH];
        GetModuleFileNameA(self, path, MAX_PATH);
        dir = path;
        dir.erase(dir.find_last_of('\\') + 1);
        DeleteFileA((dir + "AuraEffect.log").c_str());
        Load();
        Log("AuraEffect.asi dimuat");
        CloseHandle(CreateThread(nullptr, 0, Init, nullptr, 0, nullptr));
    }
    return TRUE;
}
