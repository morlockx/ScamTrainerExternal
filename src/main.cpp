// ScamTrainer External - developed by morlock
// Dear ImGui + DirectX 11. No injection: it only reads and writes the game's memory.
#include "game.h"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include <d3d11.h>
#include <cmath>
#include <cstdio>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static ID3D11Device* gDevice;
static ID3D11DeviceContext* gContext;
static IDXGISwapChain* gSwap;
static ID3D11RenderTargetView* gTarget;
static constexpr int kWidth = 440, kHeight = 770;

static const ImVec4 kAccent(0.42f, 0.78f, 1.00f, 1.0f);
static const ImVec4 kMuted(0.52f, 0.58f, 0.68f, 1.0f);
static const ImVec4 kGood(0.36f, 0.88f, 0.62f, 1.0f);
static const ImVec4 kWarn(1.00f, 0.72f, 0.36f, 1.0f);

static bool CreateD3D(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    D3D_FEATURE_LEVEL got, levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    for (D3D_DRIVER_TYPE type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP})
        if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, type, nullptr, 0, levels, 2, D3D11_SDK_VERSION,
                                                    &sd, &gSwap, &gDevice, &got, &gContext))) {
            ID3D11Texture2D* back = nullptr;
            gSwap->GetBuffer(0, IID_PPV_ARGS(&back));
            if (!back) return false;
            gDevice->CreateRenderTargetView(back, nullptr, &gTarget);
            back->Release();
            return gTarget != nullptr;
        }
    return false;
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (ImGui_ImplWin32_WndProcHandler(h, m, w, l)) return TRUE;
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l);
}

static void Style(float scale) {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0; s.ChildRounding = 8; s.FrameRounding = 6; s.GrabRounding = 6;
    s.WindowPadding = {20, 16}; s.FramePadding = {10, 7}; s.ItemSpacing = {10, 9};
    s.WindowBorderSize = 0; s.ChildBorderSize = 0;
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = {0.045f, 0.055f, 0.080f, 1};
    c[ImGuiCol_ChildBg] = {0.075f, 0.090f, 0.125f, 1};
    c[ImGuiCol_Text] = {0.90f, 0.94f, 0.99f, 1};
    c[ImGuiCol_FrameBg] = c[ImGuiCol_Button] = {0.12f, 0.15f, 0.21f, 1};
    c[ImGuiCol_FrameBgHovered] = c[ImGuiCol_ButtonHovered] = {0.17f, 0.23f, 0.32f, 1};
    c[ImGuiCol_FrameBgActive] = c[ImGuiCol_ButtonActive] = {0.22f, 0.32f, 0.44f, 1};
    c[ImGuiCol_SliderGrab] = c[ImGuiCol_SliderGrabActive] = kAccent;
    s.ScaleAllSizes(scale);
}

// Animated on/off switch with the hotkey shown on the right.
static void Toggle(const char* label, const char* key, bool* v) {
    float h = ImGui::GetFontSize() * 1.15f, w = h * 1.85f, row = ImGui::GetFrameHeight();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float full = ImGui::GetContentRegionAvail().x;
    ImGui::PushID(label);
    if (ImGui::InvisibleButton("##t", {full, row})) *v = !*v;
    bool hover = ImGui::IsItemHovered();
    float* a = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("anim"), *v ? 1.f : 0.f);
    *a += ((*v ? 1.f : 0.f) - *a) * (1.f - expf(-14.f * ImGui::GetIO().DeltaTime));
    ImGui::PopID();
    ImVec4 off(0.17f, 0.21f, 0.29f, 1);
    ImVec4 bg(off.x + (kAccent.x - off.x) * *a, off.y + (kAccent.y - off.y) * *a, off.z + (kAccent.z - off.z) * *a, 1);
    ImDrawList* d = ImGui::GetWindowDrawList();
    float alpha = ImGui::GetStyle().Alpha, y = p.y + (row - h) / 2, ty = p.y + (row - ImGui::GetFontSize()) / 2;
    bg.w = alpha;
    d->AddRectFilled({p.x, y}, {p.x + w, y + h}, ImGui::ColorConvertFloat4ToU32(bg), h / 2);
    d->AddCircleFilled({p.x + h / 2 + (w - h) * *a, y + h / 2}, h / 2 - 3, IM_COL32(245, 250, 255, (int)(255 * alpha)));
    d->AddText({p.x + w + 12, ty}, ImGui::GetColorU32(hover || *v ? ImGuiCol_Text : ImGuiCol_Text, hover || *v ? 1.f : 0.8f), label);
    ImVec4 m = kMuted; m.w = alpha;
    d->AddText({p.x + full - ImGui::CalcTextSize(key).x, ty}, ImGui::ColorConvertFloat4ToU32(m), key);
}

static void Stat(const char* name, const char* value) {
    ImGui::TextColored(kMuted, "%s", name);
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(value).x - ImGui::GetStyle().WindowPadding.x);
    ImGui::TextUnformatted(value);
}

static void Slider(const char* id, float* v, float lo, float hi, const char* fmt) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderFloat(id, v, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp);
}

static bool Pressed(int vk) {
    static bool down[256];
    bool now = (GetAsyncKeyState(vk) & 0x8000) != 0, hit = now && !down[vk];
    down[vk] = now;
    return hit;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    ImGui_ImplWin32_EnableDpiAwareness();
    float scale = ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY));
    int W = (int)(kWidth * scale), H = (int)(kHeight * scale);
    WNDCLASSEXW wc{sizeof(wc), CS_CLASSDC, WndProc, 0, 0, inst, nullptr, LoadCursor(nullptr, IDC_ARROW),
                   nullptr, nullptr, L"ScamTrainerExternal", nullptr};
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"ScamTrainer", WS_POPUP,
                                120, 120, W, H, nullptr, nullptr, inst, nullptr);
    if (!CreateD3D(hwnd)) { MessageBoxW(nullptr, L"DirectX 11 is not available.", L"ScamTrainer", MB_ICONERROR); return 1; }
    ShowWindow(hwnd, SW_SHOWDEFAULT);

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    char fontPath[MAX_PATH];
    GetWindowsDirectoryA(fontPath, MAX_PATH);
    strcat(fontPath, "\\Fonts\\segoeui.ttf");
    ImFont* title = nullptr;
    if (GetFileAttributesA(fontPath) != INVALID_FILE_ATTRIBUTES) {
        io.Fonts->AddFontFromFileTTF(fontPath, 17 * scale);
        title = io.Fonts->AddFontFromFileTTF(fontPath, 25 * scale);
    } else {
        ImFontConfig fc; fc.SizePixels = 15 * scale;
        io.Fonts->AddFontDefault(&fc);
    }
    ImGui::StyleColorsDark();
    Style(scale);
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(gDevice, gContext);

    Game game;
    ULONGLONG lastTick = 0;
    int amount = 1000;
    bool topmost = false, run = true;
    std::string notice;
    double noticeUntil = 0;

    while (run) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) run = false;
        }
        if (!run) break;

        ULONGLONG now = GetTickCount64();
        if (now - lastTick >= (game.attached ? 50u : 1000u)) { game.Tick(); lastTick = now; }

        auto act = [&](bool ok, const char* text) {
            notice = ok ? text : "Not available right now";
            noticeUntil = ImGui::GetTime() + 2.0;
        };

        // Hotkeys only while the game (or this window) has focus.
        DWORD focus = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &focus);
        bool f5 = Pressed(VK_F5), f7 = Pressed(VK_F7), f9 = Pressed(VK_F9), f10 = Pressed(VK_F10), f11 = Pressed(VK_F11);
        if (game.allowed && (focus == game.Pid() || focus == GetCurrentProcessId())) {
            if (f7) act(game.AddMoney(amount), "Personal money added");
            if (f5) act(game.AddTeamMoney(amount), "Team money added");
            if (f9) game.freezeDay = !game.freezeDay;
            if (f10) game.god = !game.god;
            if (f11) game.speed = !game.speed;
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);

        // Header
        if (title) ImGui::PushFont(title);
        ImGui::TextColored(kAccent, "ScamTrainer");
        if (title) ImGui::PopFont();
        float bw = 30 * scale;
        ImGui::SameLine(ImGui::GetWindowWidth() - 2 * bw - 26 * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 4 * scale));
        if (ImGui::Button("-", {bw, 0})) ShowWindow(hwnd, SW_MINIMIZE);
        ImGui::SameLine(0, 6 * scale);
        if (ImGui::Button("x", {bw, 0})) run = false;
        ImGui::PopStyleVar();
        ImGui::TextColored(game.allowed ? kGood : kWarn, "%s", game.status.c_str());

        // Drag the window from the header. The system loop handles the movement.
        if (ImGui::IsMouseClicked(0) && ImGui::GetMousePos().y < 60 * scale && !ImGui::IsAnyItemHovered()) {
            ReleaseCapture();
            SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            io.AddMouseButtonEvent(0, false);
        }

        auto card = [&](const char* id) {
            ImGui::BeginChild(id, {0, 0}, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
        };
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16 * scale, 12 * scale));

        char a[64];
        card("status");
        snprintf(a, sizeof a, "$%lld", game.money);                                Stat("Personal money", a);
        snprintf(a, sizeof a, "$%lld / $%d", game.teamMoney, game.quota);          Stat("Team money / quota", a);
        int t = (int)game.timeLeft;
        snprintf(a, sizeof a, "Day %d   %02d:%02d", game.day, t / 60, t % 60);     Stat("Shift", a);
        ImGui::EndChild();

        ImGui::BeginDisabled(!game.allowed);
        card("money");
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputInt("##amount", &amount, 500, 5000);
        amount = std::clamp(amount, 1, 1000000);
        float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        if (ImGui::Button("Add personal  F7", {half, 0})) act(game.AddMoney(amount), "Personal money added");
        ImGui::SameLine();
        if (ImGui::Button("Add team  F5", {half, 0})) act(game.AddTeamMoney(amount), "Team money added");
        ImGui::EndChild();

        card("player");
        Toggle("God mode", "F10", &game.god);
        Toggle("Speed", "F11", &game.speed);
        if (game.speed) Slider("##speed", &game.speedValue, 1.0f, 6.0f, "x%.1f");
        Toggle("High jump", "", &game.jump);
        if (game.jump) Slider("##jump", &game.jumpValue, 1.5f, 15.0f, "%.1f m");
        Toggle("Low gravity", "", &game.gravity);
        if (game.gravity) Slider("##grav", &game.gravityValue, -15.0f, -2.0f, "%.1f");
        Toggle("Freeze day timer", "F9", &game.freezeDay);
        if (ImGui::Button("+60 seconds", {-FLT_MIN, 0})) act(game.AddTime(60), "Time added");
        ImGui::EndChild();
        ImGui::EndDisabled();
        ImGui::PopStyleVar();

        bool before = topmost;
        Toggle("Always on top", "", &topmost);
        if (before != topmost)
            SetWindowPos(hwnd, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        bool showNotice = ImGui::GetTime() < noticeUntil;
        ImGui::TextColored(showNotice ? kAccent : kMuted, "%s", showNotice ? notice.c_str() : "developed by morlock");
        ImGui::End();

        ImGui::Render();
        const float clear[4] = {0.045f, 0.055f, 0.080f, 1};
        gContext->OMSetRenderTargets(1, &gTarget, nullptr);
        gContext->ClearRenderTargetView(gTarget, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        gSwap->Present(1, 0);
        if (IsIconic(hwnd)) Sleep(30);
    }

    game.Restore();   // leave the game as it was
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (gTarget) gTarget->Release();
    if (gSwap) gSwap->Release();
    if (gContext) gContext->Release();
    if (gDevice) gDevice->Release();
    DestroyWindow(hwnd);
    return 0;
}
