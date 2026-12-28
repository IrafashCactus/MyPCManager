#include "gui/imgui_host.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>

#include "modules/battery.h"
#include "modules/monitor.h"
#include "modules/storage.h"

#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"
#include "imgui.h"

// The official backend header intentionally leaves this declaration commented
// out to avoid pulling Windows headers into every backend consumer.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
    HWND window, UINT message, WPARAM wparam, LPARAM lparam);

namespace {

constexpr wchar_t kWindowClass[] = L"ShineCactusPCManagerImGui";
constexpr size_t kHistorySize = 60;
constexpr size_t kVolumeCapacity = 32;

struct AppState {
    HWND window = nullptr;
    ID3D11Device *device = nullptr;
    ID3D11DeviceContext *context = nullptr;
    IDXGISwapChain *swap_chain = nullptr;
    ID3D11RenderTargetView *render_target = nullptr;
    MpmCpuSampler cpu_sampler{};
    MpmSystemSnapshot snapshot{};
    MpmBatteryInfo battery{};
    std::array<float, kHistorySize> cpu_history{};
    std::array<float, kHistorySize> memory_history{};
    size_t cpu_history_count = 0;
    size_t memory_history_count = 0;
    MpmVolumeInfo volumes[kVolumeCapacity]{};
    size_t volume_count = 0;
    MpmStatus monitor_status = MPM_ERR_SYSTEM;
    MpmStatus battery_status = MPM_ERR_SYSTEM;
    MpmStatus storage_status = MPM_ERR_SYSTEM;
    std::chrono::steady_clock::time_point next_metrics{};
    std::chrono::steady_clock::time_point next_battery{};
    int page = 0;
    bool first_battery_sample = true;
};

AppState *g_app = nullptr;

void release_render_target(AppState &app) {
    if (app.render_target != nullptr) {
        app.render_target->Release();
        app.render_target = nullptr;
    }
}

bool create_render_target(AppState &app) {
    ID3D11Texture2D *back_buffer = nullptr;
    HRESULT result = app.swap_chain->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                               reinterpret_cast<void **>(&back_buffer));
    if (FAILED(result)) return false;
    result = app.device->CreateRenderTargetView(back_buffer, nullptr, &app.render_target);
    back_buffer->Release();
    return SUCCEEDED(result);
}

bool create_device(AppState &app) {
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = app.window;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;

    D3D_FEATURE_LEVEL feature_level{};
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    HRESULT result = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels,
        static_cast<UINT>(sizeof(levels) / sizeof(levels[0])), D3D11_SDK_VERSION,
        &desc, &app.swap_chain, &app.device, &feature_level, &app.context);
    if (FAILED(result)) {
        result = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels,
            static_cast<UINT>(sizeof(levels) / sizeof(levels[0])), D3D11_SDK_VERSION,
            &desc, &app.swap_chain, &app.device, &feature_level, &app.context);
    }
    return SUCCEEDED(result) && create_render_target(app);
}

void push_history(std::array<float, kHistorySize> &history, size_t &count, float value) {
    if (count < history.size()) {
        history[count++] = value;
    } else {
        std::move(history.begin() + 1, history.end(), history.begin());
        history.back() = value;
    }
}

void refresh_metrics(AppState &app, bool include_battery) {
    app.monitor_status = mpm_monitor_sample(&app.cpu_sampler, &app.snapshot);
    if (app.snapshot.cpu_valid) {
        push_history(app.cpu_history, app.cpu_history_count,
                     static_cast<float>(app.snapshot.cpu_usage_percent));
    }
    if (app.snapshot.memory_valid) {
        push_history(app.memory_history, app.memory_history_count,
                     static_cast<float>(app.snapshot.memory_usage_percent));
    }
    if (include_battery) {
        app.battery_status = mpm_battery_query(&app.battery);
        app.first_battery_sample = false;
    }
}

void refresh_volumes(AppState &app) {
    app.storage_status = mpm_storage_list_volumes(app.volumes, kVolumeCapacity,
                                                   &app.volume_count);
}

std::string wide_to_utf8(const wchar_t *wide) {
    if (wide == nullptr || wide[0] == L'\0') return {};
    int length = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (length <= 1) return {};
    std::string converted(static_cast<size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, converted.data(), length, nullptr, nullptr);
    converted.resize(static_cast<size_t>(length - 1));
    return converted;
}

std::string format_size(uint64_t bytes) {
    wchar_t formatted[32]{};
    mpm_storage_format_size(bytes, formatted, sizeof(formatted) / sizeof(formatted[0]));
    return wide_to_utf8(formatted);
}

void draw_metric_card(const char *title, const char *icon, bool valid,
                      double value, const char *unit, const float *history,
                      size_t history_count, const char *detail) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(20, 29, 43, 255));
    ImGui::BeginChild(title, ImVec2(0, 168), true, ImGuiWindowFlags_NoScrollbar);
    ImGui::TextColored(ImVec4(0.25f, 0.76f, 0.94f, 1.0f), "%s", icon);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", title);
    ImGui::Spacing();
    if (valid) ImGui::Text("%.0f%s", value, unit);
    else ImGui::TextDisabled("Unavailable");
    ImGui::TextDisabled("%s", detail);
    if (history_count > 1) {
        ImGui::PushStyleColor(ImGuiCol_PlotLines, IM_COL32(56, 190, 230, 255));
        ImGui::PlotLines("##trend", history, static_cast<int>(history_count), 0,
                         nullptr, 0.0f, 100.0f, ImVec2(-1, 43));
        ImGui::PopStyleColor();
    } else {
        ImGui::Dummy(ImVec2(1, 43));
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void draw_overview(AppState &app) {
    ImGui::TextDisabled("A clear view of your PC's current condition.");
    ImGui::Spacing();
    const int card_columns = ImGui::GetContentRegionAvail().x < 1000.0f ? 2 : 4;
    if (ImGui::BeginTable("overview_cards", card_columns, ImGuiTableFlags_SizingStretchSame |
                                                   ImGuiTableFlags_NoBordersInBody)) {
        for (int i = 0; i < 4; ++i) {
            if (i % card_columns == 0) ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (i == 0) draw_metric_card("CPU Usage", "CPU", app.snapshot.cpu_valid,
                         app.snapshot.cpu_usage_percent, "%", app.cpu_history.data(),
                         app.cpu_history_count, "Current processor load");
            else if (i == 1) draw_metric_card("Memory Usage", "RAM", app.snapshot.memory_valid,
                         app.snapshot.memory_usage_percent, "%", app.memory_history.data(),
                         app.memory_history_count, "Physical memory in use");
            else if (i == 2) draw_metric_card("Disk Usage", "DISK", app.snapshot.disk_valid,
                         app.snapshot.disk_usage_percent, "%", nullptr, 0,
                         app.snapshot.disk_valid ? "Windows system drive" : "System drive unavailable");
            else draw_metric_card("Network Activity", "NET", false, 0, "", nullptr, 0,
                         "Throughput source not connected");
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    if (ImGui::BeginTable("overview_lower", 2, ImGuiTableFlags_SizingStretchProp |
                                                   ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("System summary", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("Battery and health", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::BeginChild("system_summary", ImVec2(0, 210), true);
        ImGui::Text("System summary");
        ImGui::Separator();
        if (app.snapshot.memory_valid) {
            const std::string used = format_size(app.snapshot.memory_used_bytes);
            const std::string total = format_size(app.snapshot.memory_total_bytes);
            ImGui::Text("Memory   %s of %s", used.c_str(), total.c_str());
        } else ImGui::TextDisabled("Memory   Unavailable");
        if (app.snapshot.disk_valid) {
            const std::string used = format_size(app.snapshot.disk_used_bytes);
            const std::string total = format_size(app.snapshot.disk_total_bytes);
            const std::string drive = wide_to_utf8(app.snapshot.system_drive);
            ImGui::Text("System drive   %s  ·  %s of %s", drive.c_str(), used.c_str(), total.c_str());
        } else ImGui::TextDisabled("System drive   Unavailable");
        ImGui::TextDisabled("Sampling once per second");
        ImGui::EndChild();
        ImGui::TableNextColumn();
        ImGui::BeginChild("battery_summary", ImVec2(0, 210), true);
        ImGui::Text("Battery and application status");
        ImGui::Separator();
        if (app.first_battery_sample || app.battery_status != MPM_OK) {
            ImGui::TextDisabled("Battery information unavailable");
        } else if (!app.battery.is_present) {
            ImGui::TextDisabled("No battery detected");
        } else {
            if (app.battery.percent_valid) ImGui::Text("Charge   %u%%", app.battery.charge_percent);
            else ImGui::TextDisabled("Charge   Unavailable");
            ImGui::Text("Power   %s", app.battery.is_charging ? "Charging" :
                         (app.battery.is_plugged_in == 1 ? "Plugged in" : "On battery"));
            if (app.battery.capacity_valid && app.battery.design_capacity_mwh != 0) {
                const double health = 100.0 * app.battery.full_charge_capacity_mwh /
                                      app.battery.design_capacity_mwh;
                ImGui::Text("Capacity health   %.0f%%", std::min(health, 100.0));
            } else ImGui::TextDisabled("Capacity health   Unavailable");
        }
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.32f, 0.8f, 0.65f, 1), "Monitoring active");
        ImGui::TextDisabled("Read-only system inspection");
        ImGui::EndChild();
        ImGui::EndTable();
    }
}

void draw_monitor_page(AppState &app) {
    ImGui::TextDisabled("Live measurements sampled at one-second intervals.");
    ImGui::Spacing();
    ImGui::Text("CPU");
    if (app.snapshot.cpu_valid) ImGui::Text("%.1f%%", app.snapshot.cpu_usage_percent);
    else ImGui::TextDisabled("Collecting baseline or unavailable");
    if (app.cpu_history_count > 1)
        ImGui::PlotLines("CPU usage · last 60 samples", app.cpu_history.data(),
                         static_cast<int>(app.cpu_history_count), 0, nullptr, 0, 100,
                         ImVec2(-1, 190));
    ImGui::Spacing();
    ImGui::Text("Memory");
    if (app.snapshot.memory_valid) {
        const std::string used = format_size(app.snapshot.memory_used_bytes);
        const std::string total = format_size(app.snapshot.memory_total_bytes);
        ImGui::Text("%.1f%% · %s of %s", app.snapshot.memory_usage_percent,
                    used.c_str(), total.c_str());
    } else ImGui::TextDisabled("Unavailable");
    if (app.memory_history_count > 1)
        ImGui::PlotLines("Memory usage · last 60 samples", app.memory_history.data(),
                         static_cast<int>(app.memory_history_count), 0, nullptr, 0, 100,
                         ImVec2(-1, 160));
    ImGui::Separator();
    if (app.snapshot.disk_valid) {
        const std::string used = format_size(app.snapshot.disk_used_bytes);
        const std::string total = format_size(app.snapshot.disk_total_bytes);
        const std::string free_bytes = format_size(app.snapshot.disk_free_bytes);
        const std::string drive = wide_to_utf8(app.snapshot.system_drive);
        ImGui::Text("System drive %s: %.1f%% used · %s / %s · %s free",
                    drive.c_str(), app.snapshot.disk_usage_percent,
                    used.c_str(), total.c_str(), free_bytes.c_str());
    } else ImGui::TextDisabled("System drive information unavailable");
}

void draw_storage_page(AppState &app) {
    ImGui::TextDisabled("Logical volumes reported by Windows. Folder analysis is not connected here yet.");
    ImGui::SameLine();
    if (ImGui::Button("Refresh volumes")) refresh_volumes(app);
    if (app.storage_status != MPM_OK) {
        ImGui::TextColored(ImVec4(1.0f, 0.48f, 0.38f, 1), "Volume information unavailable");
        return;
    }
    if (ImGui::BeginTable("volume_table", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                                                ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Drive", ImGuiTableColumnFlags_WidthFixed, 100);
        ImGui::TableSetupColumn("Volume", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("Capacity", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Free", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < app.volume_count; ++i) {
            const auto &volume = app.volumes[i];
            ImGui::TableNextRow();
            const std::string root = wide_to_utf8(volume.root_path);
            const std::string label = wide_to_utf8(volume.volume_name[0] ? volume.volume_name : L"Local volume");
            ImGui::TableNextColumn(); ImGui::Text("%s", root.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%s", label.c_str());
            ImGui::TableNextColumn();
            if (volume.capacity_available) {
                const std::string used = format_size(volume.used_bytes);
                const std::string total = format_size(volume.total_bytes);
                ImGui::Text("%s / %s", used.c_str(), total.c_str());
            } else ImGui::TextDisabled("Unavailable");
            ImGui::TableNextColumn();
            if (volume.capacity_available) {
                const std::string free_bytes = format_size(volume.free_bytes);
                ImGui::Text("%s", free_bytes.c_str());
            } else ImGui::TextDisabled("Unavailable");
        }
        ImGui::EndTable();
    }
}

const char *kPages[] = {"Overview", "System Monitor", "Storage Scanner", "Power Management",
                        "Safe Cleaner", "Network Tools", "Battery", "Windows Maintenance", "Settings"};

void draw_placeholder(int page) {
    const char *notes[] = {
        "", "", "Drive capacity is connected. Recursive folder scan controls are not connected to this dashboard yet.",
        "Power actions are not connected to this dashboard.",
        "Cleanup preview and confirmation controls are not connected to this dashboard.",
        "Adapter and diagnostics views are not connected to this dashboard.",
        "Battery status is shown on Overview; a detailed battery page is not connected yet.",
        "Read-only process, startup, and Windows Update inspection is not connected to this dashboard yet.",
        "Application preferences are not available yet."
    };
    ImGui::BeginChild("placeholder_panel", ImVec2(-1, 190), true);
    ImGui::TextColored(ImVec4(0.25f, 0.76f, 0.94f, 1), "%s", kPages[page]);
    ImGui::Spacing();
    ImGui::TextWrapped("%s", notes[page]);
    ImGui::EndChild();
}

void draw_sidebar(AppState &app) {
    ImGui::BeginChild("sidebar", ImVec2(218, 0), false);
    ImGui::Dummy(ImVec2(1, 10));
    ImGui::TextColored(ImVec4(0.20f, 0.78f, 0.96f, 1), "◆  SHINE CACTUS");
    ImGui::TextDisabled("     PC MANAGER");
    ImGui::Spacing(); ImGui::Spacing();
    for (int i = 0; i < static_cast<int>(sizeof(kPages) / sizeof(kPages[0])); ++i) {
        if (i == app.page) ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(35, 94, 145, 255));
        else ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(15, 22, 34, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(36, 65, 94, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(42, 108, 162, 255));
        if (ImGui::Button(kPages[i], ImVec2(-1, 38))) app.page = i;
        ImGui::PopStyleColor(3);
    }
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 56);
    ImGui::TextDisabled("Read-only monitoring");
    ImGui::EndChild();
}

void draw_dashboard(AppState &app) {
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("My PC Manager", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    draw_sidebar(app);
    ImGui::SameLine(0, 18);
    ImGui::BeginChild("main_content", ImVec2(0, 0), false);
    ImGui::Text("%s", kPages[app.page]);
    ImGui::SameLine(ImGui::GetWindowWidth() - 310);
    if (app.monitor_status == MPM_OK)
        ImGui::TextColored(ImVec4(0.30f, 0.82f, 0.64f, 1), "●  Monitoring active");
    else
        ImGui::TextColored(ImVec4(1.0f, 0.66f, 0.39f, 1), "●  Metrics unavailable");
    SYSTEMTIME local_time{};
    GetLocalTime(&local_time);
    char date_time[64]{};
    std::snprintf(date_time, sizeof(date_time),
                  "%02u/%02u/%04u  %02u:%02u", local_time.wMonth,
                  local_time.wDay, local_time.wYear, local_time.wHour,
                  local_time.wMinute);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", date_time);
    ImGui::Separator();
    if (app.page == 0) draw_overview(app);
    else if (app.page == 1) draw_monitor_page(app);
    else if (app.page == 2) draw_storage_page(app);
    else draw_placeholder(app.page);
    ImGui::EndChild();
    ImGui::End();
}

LRESULT WINAPI window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (ImGui_ImplWin32_WndProcHandler(window, message, wparam, lparam)) return TRUE;
    switch (message) {
        case WM_SIZE:
            if (g_app != nullptr && g_app->device != nullptr && wparam != SIZE_MINIMIZED) {
                release_render_target(*g_app);
                if (SUCCEEDED(g_app->swap_chain->ResizeBuffers(0, LOWORD(lparam), HIWORD(lparam),
                                                               DXGI_FORMAT_UNKNOWN, 0)))
                    create_render_target(*g_app);
            }
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        default: return DefWindowProcW(window, message, wparam, lparam);
    }
}

void shutdown(AppState &app, HINSTANCE instance) {
    if (ImGui::GetCurrentContext() != nullptr) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }
    release_render_target(app);
    if (app.swap_chain) { app.swap_chain->Release(); app.swap_chain = nullptr; }
    if (app.context) { app.context->Release(); app.context = nullptr; }
    if (app.device) { app.device->Release(); app.device = nullptr; }
    if (app.window) { DestroyWindow(app.window); app.window = nullptr; }
    UnregisterClassW(kWindowClass, instance);
    g_app = nullptr;
}

} // namespace

extern "C" int mpm_imgui_host_run(HINSTANCE instance, int show_command) {
    AppState app;
    g_app = &app;
    mpm_monitor_init_cpu_sampler(&app.cpu_sampler);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&wc)) return 1;

    RECT rect{0, 0, 1400, 900};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    app.window = CreateWindowExW(0, kWindowClass, L"Shine Cactus PC Manager",
                                  WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                  rect.right - rect.left, rect.bottom - rect.top,
                                  nullptr, nullptr, instance, nullptr);
    if (app.window == nullptr || !create_device(app)) {
        shutdown(app, instance);
        MessageBoxW(nullptr, L"The desktop window or Direct3D 11 renderer could not be initialized.",
                    L"Shine Cactus PC Manager", MB_ICONERROR | MB_OK);
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(20, 18);
    style.FramePadding = ImVec2(12, 8);
    style.ItemSpacing = ImVec2(10, 10);
    style.WindowRounding = 5;
    style.ChildRounding = 5;
    style.FrameRounding = 4;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.075f, 0.105f, 1.0f);
    style.Colors[ImGuiCol_ChildBg] = ImVec4(0.075f, 0.095f, 0.13f, 1.0f);
    style.Colors[ImGuiCol_Border] = ImVec4(0.15f, 0.19f, 0.25f, 1.0f);
    style.Colors[ImGuiCol_Text] = ImVec4(0.91f, 0.94f, 0.98f, 1.0f);
    style.Colors[ImGuiCol_TextDisabled] = ImVec4(0.52f, 0.59f, 0.68f, 1.0f);
    if (!ImGui_ImplWin32_Init(app.window) || !ImGui_ImplDX11_Init(app.device, app.context)) {
        shutdown(app, instance);
        MessageBoxW(nullptr, L"Dear ImGui could not initialize its Windows renderer.",
                    L"Shine Cactus PC Manager", MB_ICONERROR | MB_OK);
        return 1;
    }

    ShowWindow(app.window, show_command);
    UpdateWindow(app.window);
    refresh_volumes(app);
    auto now = std::chrono::steady_clock::now();
    app.next_metrics = now;
    app.next_battery = now;

    MSG message{};
    bool running = true;
    while (running) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) { running = false; break; }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (!running) break;

        now = std::chrono::steady_clock::now();
        bool query_battery = now >= app.next_battery;
        if (now >= app.next_metrics) {
            refresh_metrics(app, query_battery);
            app.next_metrics = now + std::chrono::seconds(1);
        } else if (query_battery) {
            app.battery_status = mpm_battery_query(&app.battery);
            app.first_battery_sample = false;
        }
        if (query_battery) app.next_battery = now + std::chrono::seconds(15);

        if (IsIconic(app.window)) { WaitMessage(); continue; }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        draw_dashboard(app);
        ImGui::Render();
        const float clear_color[4] = {0.035f, 0.047f, 0.069f, 1.0f};
        app.context->OMSetRenderTargets(1, &app.render_target, nullptr);
        app.context->ClearRenderTargetView(app.render_target, clear_color);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        app.swap_chain->Present(1, 0);
    }

    shutdown(app, instance);
    return static_cast<int>(message.wParam);
}
