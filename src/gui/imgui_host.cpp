#include "gui/imgui_host.h"
#include "gui/resource.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>
#include <wincodec.h>
#include <shlobj.h>

#include "modules/battery.h"
#include "modules/cleaner.h"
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
constexpr int kAppIconResource = 101;
constexpr size_t kHistorySize = 60;
constexpr size_t kVolumeCapacity = 32;

struct AppState {
    HWND window = nullptr;
    ID3D11Device *device = nullptr;
    ID3D11DeviceContext *context = nullptr;
    IDXGISwapChain *swap_chain = nullptr;
    ID3D11RenderTargetView *render_target = nullptr;
    ID3D11ShaderResourceView *logo_texture = nullptr;
    ID3D11ShaderResourceView *wordmark_texture = nullptr;
    HICON app_icon = nullptr;
    bool owns_app_icon = false;
    bool com_initialized = false;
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
    std::mutex fs_mutex;
    std::thread fs_worker;
    std::atomic<bool> fs_cancel{false};
    bool fs_running = false;
    bool fs_done = false;
    int fs_kind = 0;
    MpmStatus fs_status = MPM_OK;
    MpmStorageScanResult storage_scan{};
    MpmStorageScanResult storage_progress{};
    MpmCleanupPlan cleaner_plan{};
    bool cleaner_plan_valid = false;
    MpmCleanupSummary cleaner_summary{};
    MpmCleanupSummary cleaner_progress{};
    bool cleaner_ready = false;
    bool cleaner_preview_reviewed = false;
    wchar_t folder_path[1024]{};
    wchar_t scan_error[256]{};
    uint32_t cleaner_categories = MPM_CLEAN_USER_TEMP | MPM_CLEAN_WIN_TEMP;
};

AppState *g_app = nullptr;

int worker_cancel(void *ctx) {
    return static_cast<AppState *>(ctx)->fs_cancel.load(std::memory_order_relaxed) ? 1 : 0;
}

void storage_progress_cb(const MpmStorageScanResult *partial, void *ctx) {
    AppState *app = static_cast<AppState *>(ctx);
    std::lock_guard<std::mutex> lock(app->fs_mutex);
    app->storage_progress = *partial;
}

void cleaner_progress_cb(const MpmCleanupSummary *partial, void *ctx) {
    AppState *app = static_cast<AppState *>(ctx);
    std::lock_guard<std::mutex> lock(app->fs_mutex);
    app->cleaner_progress = *partial;
}

void release_cleaner_plan(AppState &app) {
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        if (app.cleaner_plan_valid) {
            mpm_cleaner_plan_free(&app.cleaner_plan);
            app.cleaner_plan_valid = false;
        }
        app.cleaner_ready = false;
    }
}

void start_storage_scan(AppState &app) {
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        if (app.fs_running) return;
    }
    if (app.fs_worker.joinable()) app.fs_worker.join();
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        app.fs_running = true;
        app.fs_done = false;
        app.fs_kind = 1;
        app.fs_status = MPM_OK;
        app.storage_progress = {};
        app.storage_scan = {};
        app.fs_cancel.store(false, std::memory_order_relaxed);
    }
    const std::wstring path(app.folder_path);
    app.fs_worker = std::thread([&app, path]() {
        MpmStorageScanResult result{};
        const MpmStatus status = mpm_storage_scan_folder(path.c_str(), worker_cancel,
                                                         storage_progress_cb, &app, &result);
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        app.storage_scan = result;
        app.fs_status = status;
        app.fs_running = false;
        app.fs_done = true;
    });
}

void start_cleaner_scan(AppState &app) {
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        if (app.fs_running) return;
    }
    if (app.fs_worker.joinable()) app.fs_worker.join();
    release_cleaner_plan(app);
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        app.fs_running = true;
        app.fs_done = false;
        app.fs_kind = 2;
        app.fs_status = MPM_OK;
        app.cleaner_ready = false;
        app.cleaner_preview_reviewed = false;
        app.cleaner_progress = {};
        app.cleaner_summary = {};
        app.fs_cancel.store(false, std::memory_order_relaxed);
    }
    const uint32_t categories = app.cleaner_categories;
    app.fs_worker = std::thread([&app, categories]() {
        const MpmStatus status = mpm_cleaner_scan(categories, worker_cancel,
                                                   cleaner_progress_cb, &app,
                                                   &app.cleaner_plan);
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        app.fs_status = status;
        app.cleaner_summary = app.cleaner_plan.preview_summary;
        if (status == MPM_OK) {
            app.cleaner_plan_valid = true;
            app.cleaner_ready = true;
        } else {
            mpm_cleaner_plan_free(&app.cleaner_plan);
            app.cleaner_plan_valid = false;
        }
        app.fs_running = false;
        app.fs_done = true;
    });
}

void start_cleaner_execute(AppState &app) {
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        if (app.fs_running) return;
        if (!app.cleaner_plan_valid || !app.cleaner_ready) return;
    }
    if (app.fs_worker.joinable()) app.fs_worker.join();
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        if (!app.cleaner_plan_valid) return;
        app.fs_running = true;
        app.fs_done = false;
        app.fs_kind = 3;
        app.cleaner_ready = false;
        app.cleaner_preview_reviewed = false;
        app.cleaner_progress = {};
        app.fs_cancel.store(false, std::memory_order_relaxed);
    }
    const uint32_t categories =
        app.cleaner_categories & app.cleaner_plan.scanned_categories;
    app.fs_worker = std::thread([&app, categories]() {
        MpmCleanupSummary report{};
        const MpmStatus status = mpm_cleaner_execute_plan(
            &app.cleaner_plan, categories, 1, worker_cancel,
            cleaner_progress_cb, &app, &report);
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        app.fs_status = status;
        app.cleaner_summary = report;
        app.cleaner_ready = false;
        app.fs_running = false;
        app.fs_done = true;
    });
}

void collect_worker(AppState &app) {
    bool done;
    int kind = 0;
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        done = app.fs_done;
        kind = app.fs_kind;
    }
    if (done && app.fs_worker.joinable()) {
        app.fs_worker.join();
        if (kind == 3) release_cleaner_plan(app);
    }
}

bool worker_active(AppState &app) {
    std::lock_guard<std::mutex> lock(app.fs_mutex);
    return app.fs_running;
}

bool decode_resource_image(HINSTANCE instance, int resource_id, UINT width, UINT height,
                           REFWICPixelFormatGUID pixel_format,
                           std::vector<uint8_t> &pixels) {
    HRSRC resource = FindResourceW(instance, MAKEINTRESOURCEW(resource_id), RT_RCDATA);
    if (resource == nullptr) return false;
    const DWORD resource_size = SizeofResource(instance, resource);
    HGLOBAL loaded = LoadResource(instance, resource);
    BYTE *resource_bytes = static_cast<BYTE *>(LockResource(loaded));
    if (resource_bytes == nullptr || resource_size == 0) return false;

    IWICImagingFactory *factory = nullptr;
    IWICStream *stream = nullptr;
    IWICBitmapDecoder *decoder = nullptr;
    IWICBitmapFrameDecode *frame = nullptr;
    IWICBitmapScaler *scaler = nullptr;
    IWICFormatConverter *converter = nullptr;
    HRESULT result = CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                                      CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (SUCCEEDED(result)) result = factory->CreateStream(&stream);
    if (SUCCEEDED(result)) result = stream->InitializeFromMemory(resource_bytes, resource_size);
    if (SUCCEEDED(result))
        result = factory->CreateDecoderFromStream(stream, nullptr,
                                                  WICDecodeMetadataCacheOnLoad, &decoder);
    if (SUCCEEDED(result)) result = decoder->GetFrame(0, &frame);
    if (SUCCEEDED(result)) result = factory->CreateBitmapScaler(&scaler);
    if (SUCCEEDED(result))
        result = scaler->Initialize(frame, width, height, WICBitmapInterpolationModeFant);
    if (SUCCEEDED(result)) result = factory->CreateFormatConverter(&converter);
    if (SUCCEEDED(result))
        result = converter->Initialize(scaler, pixel_format, WICBitmapDitherTypeNone,
                                       nullptr, 0.0, WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(result)) {
        pixels.resize(static_cast<size_t>(width) * height * 4);
        result = converter->CopyPixels(nullptr, width * 4,
                                       static_cast<UINT>(pixels.size()), pixels.data());
    }

    if (converter != nullptr) converter->Release();
    if (scaler != nullptr) scaler->Release();
    if (frame != nullptr) frame->Release();
    if (decoder != nullptr) decoder->Release();
    if (stream != nullptr) stream->Release();
    if (factory != nullptr) factory->Release();
    if (FAILED(result)) pixels.clear();
    return SUCCEEDED(result);
}

ID3D11ShaderResourceView *create_image_texture(AppState &app, HINSTANCE instance,
                                                int resource_id, UINT width, UINT height) {
    std::vector<uint8_t> pixels;
    if (!decode_resource_image(instance, resource_id, width, height,
                               GUID_WICPixelFormat32bppRGBA, pixels)) return nullptr;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA initial{};
    initial.pSysMem = pixels.data();
    initial.SysMemPitch = width * 4;
    ID3D11Texture2D *texture = nullptr;
    ID3D11ShaderResourceView *view = nullptr;
    HRESULT result = app.device->CreateTexture2D(&desc, &initial, &texture);
    if (SUCCEEDED(result)) result = app.device->CreateShaderResourceView(texture, nullptr, &view);
    if (texture != nullptr) texture->Release();
    return SUCCEEDED(result) ? view : nullptr;
}

HICON create_app_icon(HINSTANCE instance) {
    constexpr UINT icon_size = 256;
    std::vector<uint8_t> pixels;
    if (!decode_resource_image(instance, IDR_MPM_APP_IMAGE, icon_size, icon_size,
                               GUID_WICPixelFormat32bppBGRA, pixels)) return nullptr;
    BITMAPINFO bitmap_info{};
    bitmap_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmap_info.bmiHeader.biWidth = icon_size;
    bitmap_info.bmiHeader.biHeight = -static_cast<LONG>(icon_size);
    bitmap_info.bmiHeader.biPlanes = 1;
    bitmap_info.bmiHeader.biBitCount = 32;
    bitmap_info.bmiHeader.biCompression = BI_RGB;
    void *bitmap_bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP color_bitmap = CreateDIBSection(screen, &bitmap_info, DIB_RGB_COLORS,
                                            &bitmap_bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (color_bitmap == nullptr || bitmap_bits == nullptr) {
        if (color_bitmap != nullptr) DeleteObject(color_bitmap);
        return nullptr;
    }
    std::memcpy(bitmap_bits, pixels.data(), pixels.size());
    const size_t mask_pitch = ((icon_size + 15u) / 16u) * 2u;
    std::vector<uint8_t> mask(mask_pitch * icon_size, 0);
    HBITMAP mask_bitmap = CreateBitmap(icon_size, icon_size, 1, 1, mask.data());
    ICONINFO icon_info{};
    icon_info.fIcon = TRUE;
    icon_info.hbmColor = color_bitmap;
    icon_info.hbmMask = mask_bitmap;
    HICON icon = mask_bitmap != nullptr ? CreateIconIndirect(&icon_info) : nullptr;
    if (mask_bitmap != nullptr) DeleteObject(mask_bitmap);
    DeleteObject(color_bitmap);
    return icon;
}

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

void draw_cactus_mark(ImDrawList *draw, ImVec2 pos, float size) {
    const ImU32 outline = IM_COL32(234, 244, 255, 255);
    draw->AddRect(pos, ImVec2(pos.x + size, pos.y + size), IM_COL32(74, 128, 169, 255),
                  size * 0.24f, 0, size * 0.045f);
    const float cx = pos.x + size * 0.5f;
    const float y0 = pos.y + size * 0.25f;
    const float y1 = pos.y + size * 0.67f;
    const float foot = pos.y + size * 0.79f;
    const float arm = size * 0.21f;
    const float sw = size * 0.065f;
    // Geometric cactus fork, based on the supplied Shine Cactus emblem.
    draw->AddLine(ImVec2(cx, foot), ImVec2(cx, y0), outline, sw);
    draw->AddLine(ImVec2(cx, y1), ImVec2(cx - arm, y1 - size * 0.12f), outline, sw);
    draw->AddLine(ImVec2(cx - arm, y1 - size * 0.12f),
                  ImVec2(cx - arm, y0 + size * 0.16f), outline, sw);
    draw->AddLine(ImVec2(cx - arm, y0 + size * 0.16f),
                  ImVec2(cx - arm - size * 0.09f, y0 + size * 0.10f), outline, sw);
    draw->AddLine(ImVec2(cx - arm - size * 0.09f, y0 + size * 0.10f),
                  ImVec2(cx - arm - size * 0.09f, y1 - size * 0.14f), outline, sw);
    draw->AddLine(ImVec2(cx, y1), ImVec2(cx + arm, y1 - size * 0.12f), outline, sw);
    draw->AddLine(ImVec2(cx + arm, y1 - size * 0.12f),
                  ImVec2(cx + arm, y0 + size * 0.16f), outline, sw);
    draw->AddLine(ImVec2(cx + arm, y0 + size * 0.16f),
                  ImVec2(cx + arm + size * 0.09f, y0 + size * 0.10f), outline, sw);
    draw->AddLine(ImVec2(cx + arm + size * 0.09f, y0 + size * 0.10f),
                  ImVec2(cx + arm + size * 0.09f, y1 - size * 0.14f), outline, sw);
}

void draw_sparkline(const float *history, size_t count, ImVec2 size, ImU32 color) {
    if (size.x < 0.0f) size.x = ImGui::GetContentRegionAvail().x;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y),
                        IM_COL32(13, 21, 32, 255), 5.0f);
    if (history != nullptr && count > 1) {
        const float pad = 5.0f;
        const float w = size.x - pad * 2.0f;
        const float h = size.y - pad * 2.0f;
        ImVec2 points[kHistorySize];
        for (size_t i = 0; i < count; ++i) {
            const float x = pad + w * static_cast<float>(i) / static_cast<float>(count - 1);
            const float y = pad + h * (1.0f - std::clamp(history[i], 0.0f, 100.0f) / 100.0f);
            points[i] = ImVec2(origin.x + x, origin.y + y);
        }
        draw->AddPolyline(points, static_cast<int>(count), color, 0, 2.0f);
        draw->AddCircleFilled(points[count - 1], 3.0f, color);
    }
    ImGui::Dummy(size);
}

void draw_history_chart(const char *title, const char *subtitle,
                        const float *history, size_t count, bool valid,
                        float current, ImVec2 size, ImU32 accent) {
    ImGui::BeginChild(title, size, true, ImGuiWindowFlags_NoScrollbar);
    ImGui::Text("%s", title);
    ImGui::SameLine(ImGui::GetWindowWidth() - 112.0f);
    if (valid) ImGui::TextColored(ImVec4(0.91f, 0.95f, 1.0f, 1.0f), "%.0f%%", current);
    else ImGui::TextDisabled("Unavailable");
    ImGui::TextDisabled("%s", subtitle);
    ImGui::Spacing();
    const ImVec2 plot_origin = ImGui::GetCursorScreenPos();
    const float plot_width = ImGui::GetContentRegionAvail().x;
    const float plot_height = ImGui::GetContentRegionAvail().y - 21.0f;
    const ImVec2 plot_end(plot_origin.x + plot_width, plot_origin.y + plot_height);
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(plot_origin, plot_end, IM_COL32(13, 20, 31, 255), 5.0f);
    constexpr float left = 34.0f;
    constexpr float right = 9.0f;
    constexpr float top = 10.0f;
    constexpr float bottom = 15.0f;
    const float graph_left = plot_origin.x + left;
    const float graph_right = plot_end.x - right;
    const float graph_top = plot_origin.y + top;
    const float graph_bottom = plot_end.y - bottom;
    const float graph_height = graph_bottom - graph_top;
    for (int i = 0; i <= 4; ++i) {
        const float y = graph_top + graph_height * static_cast<float>(i) / 4.0f;
        draw->AddLine(ImVec2(graph_left, y), ImVec2(graph_right, y),
                      IM_COL32(49, 64, 82, 115), 1.0f);
        char label[8];
        std::snprintf(label, sizeof(label), "%d", 100 - i * 25);
        draw->AddText(ImVec2(plot_origin.x + 4, y - 6), IM_COL32(118, 136, 157, 255), label);
    }
    if (valid && history != nullptr && count > 1 && graph_right > graph_left && graph_height > 1) {
        ImVec2 points[kHistorySize + 2];
        points[0] = ImVec2(graph_left, graph_bottom);
        for (size_t i = 0; i < count; ++i) {
            const float x = graph_left + (graph_right - graph_left) *
                            static_cast<float>(i) / static_cast<float>(count - 1);
            const float y = graph_bottom - graph_height *
                            std::clamp(history[i], 0.0f, 100.0f) / 100.0f;
            points[i + 1] = ImVec2(x, y);
        }
        points[count + 1] = ImVec2(graph_right, graph_bottom);
        const ImU32 fill = (accent & 0x00FFFFFFu) | IM_COL32(0, 0, 0, 35);
        for (size_t i = 1; i < count; ++i)
            draw->AddQuadFilled(points[i], points[i + 1],
                                ImVec2(points[i + 1].x, graph_bottom),
                                ImVec2(points[i].x, graph_bottom), fill);
        draw->AddPolyline(points + 1, static_cast<int>(count), accent, 0, 2.5f);
        draw->AddCircleFilled(points[count], 4.0f, accent);
    } else {
        draw->AddText(ImVec2(graph_left + 12, graph_top + 14),
                      IM_COL32(129, 146, 166, 255), "Collecting samples...");
    }
    ImGui::Dummy(ImVec2(plot_width, plot_height));
    ImGui::EndChild();
}

void draw_metric_card(const char *title, const char *icon, bool valid,
                      double value, const char *unit, const float *history,
                      size_t history_count, const char *detail, ImU32 accent) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(22, 32, 47, 255));
    ImGui::BeginChild(title, ImVec2(0, 182), true, ImGuiWindowFlags_NoScrollbar);
    ImGui::TextColored(ImVec4(0.49f, 0.69f, 0.91f, 1.0f), "%s", icon);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", title);
    ImGui::Spacing();
    if (valid) ImGui::Text("%.0f%s", value, unit);
    else ImGui::TextDisabled("Unavailable");
    ImGui::TextDisabled("%s", detail);
    ImGui::Spacing();
    if (history_count > 1) {
        draw_sparkline(history, history_count, ImVec2(-1, 48), accent);
    } else if (valid && std::strcmp(title, "Disk Usage") == 0) {
        ImGui::SetNextItemWidth(-1);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, accent);
        ImGui::ProgressBar(static_cast<float>(value / 100.0), ImVec2(-1, 14), "");
        ImGui::PopStyleColor();
    } else if (std::strcmp(title, "Network Activity") == 0) {
        ImGui::TextDisabled("No throughput sample available");
    } else {
        draw_sparkline(nullptr, 0, ImVec2(-1, 48), accent);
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
                         app.cpu_history_count, "Current processor load", IM_COL32(63, 194, 232, 255));
            else if (i == 1) draw_metric_card("Memory Usage", "RAM", app.snapshot.memory_valid,
                         app.snapshot.memory_usage_percent, "%", app.memory_history.data(),
                         app.memory_history_count, "Physical memory in use", IM_COL32(118, 153, 255, 255));
            else if (i == 2) draw_metric_card("Disk Usage", "DISK", app.snapshot.disk_valid,
                         app.snapshot.disk_usage_percent, "%", nullptr, 0,
                         app.snapshot.disk_valid ? "Windows system drive" : "System drive unavailable",
                         IM_COL32(242, 176, 83, 255));
            else draw_metric_card("Network Activity", "NET", false, 0, "", nullptr, 0,
                         "Throughput source not connected", IM_COL32(114, 133, 154, 255));
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    if (ImGui::BeginTable("overview_graphs", 2, ImGuiTableFlags_SizingStretchProp |
                                                   ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("CPU trend", ImGuiTableColumnFlags_WidthStretch, 1.55f);
        ImGui::TableSetupColumn("Memory trend", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        draw_history_chart("CPU performance", "Live history · 60-second window",
                           app.cpu_history.data(), app.cpu_history_count,
                           app.snapshot.cpu_valid,
                           static_cast<float>(app.snapshot.cpu_usage_percent),
                           ImVec2(-1, 270), IM_COL32(63, 194, 232, 255));
        ImGui::TableNextColumn();
        draw_history_chart("Memory pressure", "Physical memory utilization",
                           app.memory_history.data(), app.memory_history_count,
                           app.snapshot.memory_valid,
                           static_cast<float>(app.snapshot.memory_usage_percent),
                           ImVec2(-1, 270), IM_COL32(118, 153, 255, 255));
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
    collect_worker(app);
    const bool busy = worker_active(app);
    bool worker_done = false;
    int worker_kind = 0;
    MpmStatus worker_status = MPM_OK;
    MpmStorageScanResult final_scan{};
    MpmStorageScanResult progress{};
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        worker_done = app.fs_done;
        worker_kind = app.fs_kind;
        worker_status = app.fs_status;
        final_scan = app.storage_scan;
        progress = app.storage_progress;
    }
    ImGui::Text("Volumes");
    ImGui::SameLine();
    if (ImGui::SmallButton("Refresh volumes")) refresh_volumes(app);
    if (app.storage_status != MPM_OK) ImGui::TextDisabled("Volume information unavailable");
    else if (ImGui::BeginTable("volume_table", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                                                    ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Drive", ImGuiTableColumnFlags_WidthFixed, 76);
        ImGui::TableSetupColumn("Volume label", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("Total", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Used", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Free", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < app.volume_count; ++i) {
            const auto &v = app.volumes[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::Text("%s", wide_to_utf8(v.root_path).c_str());
            ImGui::TableNextColumn(); ImGui::Text("%s", wide_to_utf8(v.volume_name[0] ? v.volume_name : L"Local volume").c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(v.capacity_available ? format_size(v.total_bytes).c_str() : "Unavailable");
            ImGui::TableNextColumn(); ImGui::TextUnformatted(v.capacity_available ? format_size(v.used_bytes).c_str() : "Unavailable");
            ImGui::TableNextColumn(); ImGui::TextUnformatted(v.capacity_available ? format_size(v.free_bytes).c_str() : "Unavailable");
        }
        ImGui::EndTable();
    }

    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    ImGui::Text("Read-only folder scan");
    ImGui::TextDisabled("%s", app.folder_path[0] ? wide_to_utf8(app.folder_path).c_str() : "No folder selected");
    ImGui::SameLine();
    if (ImGui::Button("Choose folder") && !busy) {
        BROWSEINFOW browse{};
        browse.hwndOwner = app.window;
        browse.lpszTitle = L"Choose a folder to scan (read-only)";
        browse.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        PIDLIST_ABSOLUTE item = SHBrowseForFolderW(&browse);
        if (item != nullptr) {
            SHGetPathFromIDListW(item, app.folder_path);
            CoTaskMemFree(item);
        }
    }
    bool running = false;
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        running = app.fs_running && app.fs_kind == 1;
    }
    if (!busy && ImGui::Button("Scan folder")) {
        if (app.folder_path[0] != L'\0') start_storage_scan(app);
        else ImGui::OpenPopup("Folder required");
    }
    ImGui::SameLine();
    if (running && ImGui::Button("Cancel scan")) app.fs_cancel.store(true, std::memory_order_relaxed);
    if (ImGui::BeginPopupModal("Folder required", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Choose or enter a folder path first.");
        if (ImGui::Button("OK")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (running) {
        ImGui::Text("Scanning…  %llu files · %s", static_cast<unsigned long long>(progress.file_count),
                    format_size(progress.total_bytes).c_str());
        ImGui::ProgressBar(-1.0f, ImVec2(-1, 10), "");
    }
    if (worker_done && worker_kind == 1) {
        if (worker_status == MPM_OK) ImGui::TextColored(ImVec4(0.35f, 0.82f, 0.65f, 1), "Scan complete");
        else if (worker_status == MPM_ERR_CANCELLED) ImGui::TextColored(ImVec4(0.9f, 0.7f, 0.35f, 1), "Scan cancelled");
        else ImGui::TextColored(ImVec4(1, 0.48f, 0.38f, 1), "Scan failed: %s", mpm_status_to_string(worker_status));
        ImGui::Text("%llu files · %llu folders · %llu skipped · %s total",
                    static_cast<unsigned long long>(final_scan.file_count),
                    static_cast<unsigned long long>(final_scan.folder_count),
                    static_cast<unsigned long long>(final_scan.skipped_count),
                    format_size(final_scan.total_bytes).c_str());
        if (worker_status == MPM_OK && final_scan.file_count == 0) {
            ImGui::TextDisabled("No files found in the selected folder.");
        }
        if (ImGui::BeginTable("largest_files", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                                                     ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
                              ImVec2(-1, 220))) {
            ImGui::TableSetupColumn("Largest files", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Path", ImGuiTableColumnFlags_WidthStretch, 2.0f);
            ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 110);
            ImGui::TableHeadersRow();
            for (size_t i = 0; i < final_scan.largest_count; ++i) {
                const auto &f = final_scan.largest_files[i];
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(wide_to_utf8(f.name).c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(wide_to_utf8(f.path).c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(format_size(f.size_bytes).c_str());
            }
            ImGui::EndTable();
        }
    }
}

void draw_cleaner_page(AppState &app) {
    collect_worker(app);
    const bool busy = worker_active(app);
    bool worker_done = false;
    int worker_kind = 0;
    MpmStatus worker_status = MPM_OK;
    bool cleaner_ready = false;
    bool cleaner_plan_valid = false;
    bool cleaner_preview_reviewed = false;
    MpmCleanupPlan *plan = nullptr;
    MpmCleanupSummary summary{};
    MpmCleanupSummary progress{};
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        worker_done = app.fs_done;
        worker_kind = app.fs_kind;
        worker_status = app.fs_status;
        cleaner_ready = app.cleaner_ready;
        cleaner_plan_valid = app.cleaner_plan_valid;
        cleaner_preview_reviewed = app.cleaner_preview_reviewed;
        if (cleaner_plan_valid) plan = &app.cleaner_plan;
        summary = app.cleaner_summary;
        progress = app.cleaner_progress;
    }
    ImGui::TextDisabled("Only allow-listed temporary locations and the Recycle Bin are eligible.");
    bool user_temp = (app.cleaner_categories & MPM_CLEAN_USER_TEMP) != 0;
    bool windows_temp = (app.cleaner_categories & MPM_CLEAN_WIN_TEMP) != 0;
    bool recycle = (app.cleaner_categories & MPM_CLEAN_RECYCLE_BIN) != 0;
    ImGui::BeginDisabled(busy || cleaner_ready);
    if (ImGui::Checkbox("Current-user temporary files##clean_user", &user_temp)) {
        if (user_temp) app.cleaner_categories |= MPM_CLEAN_USER_TEMP; else app.cleaner_categories &= ~MPM_CLEAN_USER_TEMP;
    }
    if (ImGui::Checkbox("Windows temporary files##clean_windows", &windows_temp)) {
        if (windows_temp) app.cleaner_categories |= MPM_CLEAN_WIN_TEMP; else app.cleaner_categories &= ~MPM_CLEAN_WIN_TEMP;
    }
    if (ImGui::Checkbox("Recycle Bin##clean_recycle", &recycle)) {
        if (recycle) app.cleaner_categories |= MPM_CLEAN_RECYCLE_BIN; else app.cleaner_categories &= ~MPM_CLEAN_RECYCLE_BIN;
    }
    if (ImGui::Button("Scan and preview")) {
        if (app.cleaner_categories == 0) ImGui::OpenPopup("Category required");
        else start_cleaner_scan(app);
    }
    ImGui::EndDisabled();
    if (ImGui::BeginPopupModal("Category required", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Select at least one approved cleaning category.");
        if (ImGui::Button("OK")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    bool running = false;
    {
        std::lock_guard<std::mutex> lock(app.fs_mutex);
        running = app.fs_running && (app.fs_kind == 2 || app.fs_kind == 3);
    }
    if (running) {
        ImGui::SameLine();
        if (ImGui::Button("Cancel operation")) app.fs_cancel.store(true, std::memory_order_relaxed);
        if (worker_kind == 2) {
            ImGui::Text("Scanning · %llu candidate files · %s",
                        static_cast<unsigned long long>(progress.file_count),
                        format_size(progress.total_bytes).c_str());
        } else {
            ImGui::Text("Cleaning · %llu removed · %llu skipped · %llu failed · %s recovered",
                        static_cast<unsigned long long>(progress.deleted_files),
                        static_cast<unsigned long long>(progress.skipped_count),
                        static_cast<unsigned long long>(progress.failed_count),
                        format_size(progress.reclaimed_bytes).c_str());
        }
        ImGui::ProgressBar(-1.0f, ImVec2(-1, 10), "");
    }
    if (worker_done && worker_kind == 2) {
        if (worker_status == MPM_OK) ImGui::TextColored(ImVec4(0.35f, 0.82f, 0.65f, 1), "Preview ready");
        else if (worker_status == MPM_ERR_CANCELLED) ImGui::TextColored(ImVec4(0.9f, 0.7f, 0.35f, 1), "Preview cancelled");
        else ImGui::TextColored(ImVec4(1, 0.48f, 0.38f, 1), "Preview failed: %s", mpm_status_to_string(worker_status));
    }
    if (cleaner_ready && plan != nullptr) {
        const auto &s = summary;
        ImGui::Text("%llu candidate files · %s potential recovery · %llu skipped",
                    static_cast<unsigned long long>(s.file_count), format_size(s.total_bytes).c_str(),
                    static_cast<unsigned long long>(s.skipped_count));
        ImGui::Text("%llu candidate folders · %llu candidate items",
                    static_cast<unsigned long long>(s.folder_count),
                    static_cast<unsigned long long>(plan->count));
        if (s.recycle_bin_available) {
            ImGui::Text("%llu Recycle Bin items · %s",
                        static_cast<unsigned long long>(s.recycle_bin_items),
                        format_size(s.recycle_bin_bytes).c_str());
        }
        if (s.was_truncated) ImGui::TextColored(ImVec4(1, 0.7f, 0.35f, 1), "Candidate limit reached; preview is truncated.");
        if (plan->count == 0) {
            ImGui::TextDisabled("No eligible temporary files or folders were found.");
        }
        if (ImGui::BeginTable("cleaner_preview", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                                                     ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
                              ImVec2(-1, 260))) {
            ImGui::TableSetupColumn("Candidate path", ImGuiTableColumnFlags_WidthStretch, 2.2f);
            ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 90);
            ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 110);
            ImGui::TableHeadersRow();
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(plan->count));
            while (clipper.Step()) for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const auto &c = plan->items[i];
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(wide_to_utf8(c.path).c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(c.is_dir ? "Folder" : "File");
                ImGui::TableNextColumn(); ImGui::TextUnformatted(c.is_dir ? "—" : format_size(c.size_bytes).c_str());
            }
            ImGui::EndTable();
        }
        if (!cleaner_preview_reviewed) {
            if (ImGui::Button("Preview candidates")) {
                std::lock_guard<std::mutex> lock(app.fs_mutex);
                app.cleaner_preview_reviewed = true;
            }
        } else {
            if (ImGui::Button("Execute cleaning")) ImGui::OpenPopup("Confirm cleanup");
        }
        if (ImGui::BeginPopupModal("Confirm cleanup", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextWrapped("Delete the %llu previewed temporary files and empty folders? Personal folders and Downloads are never scanned.",
                               static_cast<unsigned long long>(s.file_count));
            ImGui::Text("Potential recovery: %s", format_size(s.total_bytes).c_str());
            if (ImGui::Button("Confirm and clean", ImVec2(170, 0))) {
                ImGui::CloseCurrentPopup(); start_cleaner_execute(app);
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(100, 0))) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    if (worker_done && worker_kind == 3) {
        if (worker_status == MPM_OK) {
            ImGui::TextColored(ImVec4(0.35f, 0.82f, 0.65f, 1), "Cleanup complete");
        } else if (worker_status == MPM_ERR_CANCELLED) {
            ImGui::TextColored(ImVec4(0.9f, 0.7f, 0.35f, 1), "Cleanup cancelled");
        } else {
            ImGui::TextColored(ImVec4(1, 0.48f, 0.38f, 1), "Cleanup failed: %s",
                               mpm_status_to_string(worker_status));
        }
        ImGui::Text("Cleanup report: %llu files removed · %llu folders removed · %llu skipped · %llu failed · %s recovered",
                    static_cast<unsigned long long>(summary.deleted_files),
                    static_cast<unsigned long long>(summary.deleted_folders),
                    static_cast<unsigned long long>(summary.skipped_count),
                    static_cast<unsigned long long>(summary.failed_count),
                    format_size(summary.reclaimed_bytes).c_str());
        ImGui::Text("Recycle Bin: %s",
                    summary.recycle_bin_emptied ? "emptied" : "not emptied");
    }
}

const char *kPages[] = {"Overview", "System Monitor", "Storage Scanner", "Power Management",
                        "Safe Cleaner", "Network Tools", "Battery", "Windows Maintenance", "Settings"};

void draw_placeholder(int page) {
    const char *notes[] = {
        "", "", "",
        "Power actions are not connected to this dashboard.",
        "",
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
    ImGui::Dummy(ImVec2(1, 5));
    if (app.logo_texture != nullptr) {
        ImGui::Image(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(app.logo_texture))),
                     ImVec2(49, 49));
        ImGui::SameLine(0, 4);
    } else {
        const ImVec2 mark = ImGui::GetCursorScreenPos();
        draw_cactus_mark(ImGui::GetWindowDrawList(), mark, 49.0f);
        ImGui::Dummy(ImVec2(53, 49));
        ImGui::SameLine(0, 4);
    }
    if (app.wordmark_texture != nullptr) {
        ImGui::Image(ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(app.wordmark_texture))),
                     ImVec2(117, 66));
    } else {
        ImGui::BeginGroup();
        ImGui::Text("SHINE");
        ImGui::TextColored(ImVec4(0.37f, 0.76f, 0.94f, 1), "CACTUS");
        ImGui::TextDisabled("PC MANAGER");
        ImGui::EndGroup();
    }
    ImGui::Spacing(); ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    const char *nav_codes[] = {"OV", "CPU", "DR", "PM", "CL", "NW", "BT", "WM", "ST"};
    for (int i = 0; i < static_cast<int>(sizeof(kPages) / sizeof(kPages[0])); ++i) {
        const bool selected = i == app.page;
        if (selected) ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(31, 74, 111, 255));
        else ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(15, 22, 34, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(34, 51, 72, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(42, 89, 129, 255));
        const ImVec2 button_pos = ImGui::GetCursorScreenPos();
        char button_id[32];
        std::snprintf(button_id, sizeof(button_id), "##sidebar_nav_%d", i);
        if (ImGui::Button(button_id, ImVec2(-1, 42))) app.page = i;
        ImDrawList *draw = ImGui::GetWindowDrawList();
        const ImU32 badge_bg = selected ? IM_COL32(67, 144, 190, 255) : IM_COL32(32, 45, 62, 255);
        draw->AddRectFilled(ImVec2(button_pos.x + 8, button_pos.y + 7),
                            ImVec2(button_pos.x + 43, button_pos.y + 35), badge_bg, 5.0f);
        draw->AddText(ImVec2(button_pos.x + (i == 1 ? 12.0f : 13.0f), button_pos.y + 15),
                      IM_COL32(231, 241, 250, 255), nav_codes[i]);
        draw->AddText(ImVec2(button_pos.x + 55, button_pos.y + 14),
                      selected ? IM_COL32(244, 249, 255, 255) : IM_COL32(177, 192, 208, 255),
                      kPages[i]);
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
    if (ImGui::GetIO().Fonts->Fonts.Size > 1) ImGui::PushFont(ImGui::GetIO().Fonts->Fonts[1]);
    ImGui::Text("%s", kPages[app.page]);
    if (ImGui::GetIO().Fonts->Fonts.Size > 1) ImGui::PopFont();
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
    else if (app.page == 4) draw_cleaner_page(app);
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
    app.fs_cancel.store(true, std::memory_order_relaxed);
    if (app.fs_worker.joinable()) app.fs_worker.join();
    release_cleaner_plan(app);
    if (ImGui::GetCurrentContext() != nullptr) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }
    if (app.logo_texture) { app.logo_texture->Release(); app.logo_texture = nullptr; }
    if (app.wordmark_texture) { app.wordmark_texture->Release(); app.wordmark_texture = nullptr; }
    release_render_target(app);
    if (app.swap_chain) { app.swap_chain->Release(); app.swap_chain = nullptr; }
    if (app.context) { app.context->Release(); app.context = nullptr; }
    if (app.device) { app.device->Release(); app.device = nullptr; }
    if (app.window) { DestroyWindow(app.window); app.window = nullptr; }
    UnregisterClassW(kWindowClass, instance);
    if (app.owns_app_icon && app.app_icon != nullptr) DestroyIcon(app.app_icon);
    app.app_icon = nullptr;
    if (app.com_initialized) CoUninitialize();
    g_app = nullptr;
}

} // namespace

extern "C" int mpm_imgui_host_run(HINSTANCE instance, int show_command) {
    AppState app;
    g_app = &app;
    mpm_monitor_init_cpu_sampler(&app.cpu_sampler);
    const HRESULT com_result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    app.com_initialized = SUCCEEDED(com_result);
    if (app.com_initialized) {
        app.app_icon = create_app_icon(instance);
        app.owns_app_icon = app.app_icon != nullptr;
    }
    if (app.app_icon == nullptr)
        app.app_icon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_MPM_APP_ICON));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = app.app_icon;
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&wc)) {
        shutdown(app, instance);
        return 1;
    }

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
    app.logo_texture = create_image_texture(app, instance, IDR_MPM_LOGO_IMAGE, 256, 256);
    app.wordmark_texture = create_image_texture(app, instance, IDR_MPM_WORDMARK_IMAGE, 900, 506);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 16.0f);
    io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\seguisb.ttf", 19.0f);
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(20, 18);
    style.FramePadding = ImVec2(12, 8);
    style.ItemSpacing = ImVec2(10, 10);
    style.WindowRounding = 7;
    style.ChildRounding = 8;
    style.FrameRounding = 5;
    style.GrabRounding = 5;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.075f, 0.105f, 1.0f);
    style.Colors[ImGuiCol_ChildBg] = ImVec4(0.075f, 0.095f, 0.13f, 1.0f);
    style.Colors[ImGuiCol_Border] = ImVec4(0.15f, 0.19f, 0.25f, 1.0f);
    style.Colors[ImGuiCol_Text] = ImVec4(0.91f, 0.94f, 0.98f, 1.0f);
    style.Colors[ImGuiCol_TextDisabled] = ImVec4(0.52f, 0.59f, 0.68f, 1.0f);
    style.Colors[ImGuiCol_Separator] = ImVec4(0.16f, 0.22f, 0.29f, 1.0f);
    style.Colors[ImGuiCol_FrameBg] = ImVec4(0.08f, 0.12f, 0.18f, 1.0f);
    style.Colors[ImGuiCol_PlotHistogram] = ImVec4(0.24f, 0.69f, 0.86f, 1.0f);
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
