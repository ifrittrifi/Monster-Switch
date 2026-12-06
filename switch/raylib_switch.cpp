// Pengganti subset raylib untuk ps2xRuntime di Switch.
// Tampilan: MesaBO2 (Vulkan). Input: libnx. Suara: belum ada.
#include <switch.h>
#include <mesabo2/mesabo2.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <thread>
#include <chrono>
extern "C" {
#include "raylib.h"
}

namespace {
constexpr int kScreenW = 1280, kScreenH = 720, kSlots = MESABO2_FRAMES_IN_FLIGHT;

// Log ke SD card, aktif sebelum main().
__attribute__((constructor)) void openLog() {
    if (freopen("/switch/monster-switch/log.txt", "w", stdout)) setvbuf(stdout, nullptr, _IOLBF, 0);
    if (freopen("/switch/monster-switch/error.txt", "w", stderr)) setvbuf(stderr, nullptr, _IONBF, 0);
    setenv("PS2X_PERF_LOG", "1", 1);
}

std::atomic<unsigned> frameCount{0}, uploadCount{0};

// Detak tiap 5 detik dari loop tampilan (tanpa thread tambahan).
extern "C" uint32_t ps2_debug_pc_sample(uint32_t);
extern "C" uint32_t ps2_debug_pc_count(void);
extern "C" void ps2_debug_dump_threads(void);

// Fungsi guest yang paling sering dipanggil sejak detak terakhir (petunjuk loop tunggu).
void printHotFunctions() {
    static uint32_t prev = 0;
    const uint32_t now = ps2_debug_pc_count();
    uint32_t n = now - prev > 256 ? 256 : now - prev;
    prev = now;
    uint32_t pcs[256], cnt[256], used = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t pc = ps2_debug_pc_sample(now - 1 - i);
        uint32_t k = 0;
        while (k < used && pcs[k] != pc) ++k;
        if (k == used) { pcs[used] = pc; cnt[used++] = 0; }
        ++cnt[k];
    }
    for (int top = 0; top < 5 && used; ++top) {
        uint32_t b = 0;
        for (uint32_t k = 1; k < used; ++k) if (cnt[k] > cnt[b]) b = k;
        fprintf(stderr, "  [fungsi] 0x%08x x%u\n", pcs[b], cnt[b]);
        cnt[b] = 0;
        if (--used != b) { pcs[b] = pcs[used]; cnt[b] = cnt[used]; }
    }
    fprintf(stderr, "  [dispatch_total] %u\n", now);
}

void heartbeat() {
    static u64 last = armGetSystemTick();
    static int t = 0;
    const u64 now = armGetSystemTick();
    if (now - last < 5 * armGetSystemTickFreq()) return;
    last = now;
    t += 5;
    fprintf(stderr, "[detak] t=%ds frame_ditampilkan=%u tekstur_diperbarui=%u\n", t, frameCount.load(), uploadCount.load());
    printHotFunctions();
    ps2_debug_dump_threads();
}

MesaBo2Context ctx;
bool ready = false;
PadState pad;

// Satu tekstur framebuffer (hanya itu yang dibuat runtime).
unsigned char *pixels = nullptr;
int texW = 0, texH = 0;
Rectangle srcRect, dstRect;
bool drawTexture = false;

struct Slot {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory bufferMemory = VK_NULL_HANDLE;
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory imageMemory = VK_NULL_HANDLE;
    void *mapped = nullptr;
} slots[kSlots];

#define DEVICE_FNS(X) X(vkCreateBuffer) X(vkGetBufferMemoryRequirements) X(vkAllocateMemory) \
    X(vkBindBufferMemory) X(vkMapMemory) X(vkCreateImage) X(vkGetImageMemoryRequirements) \
    X(vkBindImageMemory) X(vkCmdPipelineBarrier) X(vkCmdCopyBufferToImage) X(vkCmdBlitImage)
#define DECL(n) PFN_##n n##_ = nullptr;
DEVICE_FNS(DECL)
#undef DECL
PFN_vkGetPhysicalDeviceMemoryProperties memoryProperties_ = nullptr;

uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties p;
    memoryProperties_(ctx.physical_device, &p);
    for (uint32_t i = 0; i < p.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (p.memoryTypes[i].propertyFlags & want) == want) return i;
    fprintf(stderr, "[switch] tipe memori tidak ditemukan\n");
    abort();
}

void check(VkResult r, const char *what) {
    if (r != VK_SUCCESS) { fprintf(stderr, "[switch] %s gagal: %d\n", what, (int)r); abort(); }
}

VkDeviceMemory allocate(const VkMemoryRequirements &req, VkMemoryPropertyFlags flags) {
    VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    info.allocationSize = req.size;
    info.memoryTypeIndex = memoryType(req.memoryTypeBits, flags);
    VkDeviceMemory memory;
    check(vkAllocateMemory_(ctx.device, &info, nullptr, &memory), "vkAllocateMemory");
    return memory;
}

void createSlots() {
    for (Slot &s : slots) {
        VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        b.size = (VkDeviceSize)texW * texH * 4;
        b.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        check(vkCreateBuffer_(ctx.device, &b, nullptr, &s.buffer), "vkCreateBuffer");
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements_(ctx.device, s.buffer, &req);
        s.bufferMemory = allocate(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        check(vkBindBufferMemory_(ctx.device, s.buffer, s.bufferMemory, 0), "vkBindBufferMemory");
        check(vkMapMemory_(ctx.device, s.bufferMemory, 0, VK_WHOLE_SIZE, 0, &s.mapped), "vkMapMemory");

        VkImageCreateInfo i{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        i.imageType = VK_IMAGE_TYPE_2D;
        i.format = VK_FORMAT_R8G8B8A8_UNORM;
        i.extent = {(uint32_t)texW, (uint32_t)texH, 1};
        i.mipLevels = i.arrayLayers = 1;
        i.samples = VK_SAMPLE_COUNT_1_BIT;
        i.tiling = VK_IMAGE_TILING_OPTIMAL;
        i.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        check(vkCreateImage_(ctx.device, &i, nullptr, &s.image), "vkCreateImage");
        vkGetImageMemoryRequirements_(ctx.device, s.image, &req);
        s.imageMemory = allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkBindImageMemory_(ctx.device, s.image, s.imageMemory, 0), "vkBindImageMemory");
    }
}

void barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier_(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                          0, 0, nullptr, 0, nullptr, 1, &b);
}

int clampTo(float v, int hi) { return v < 0 ? 0 : v > hi ? hi : (int)v; }

u64 held() {
    padUpdate(&pad);
    return padGetButtons(&pad);
}
} // namespace

extern "C" {

void SetConfigFlags(unsigned int) {}
void SetTargetFPS(int) {} // vsync dari swapchain

void InitWindow(int, int, const char *title) {
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    MesaBo2Config cfg{};
    cfg.app_name = title;
    cfg.width = kScreenW;
    cfg.height = kScreenH;
    cfg.vsync = 1;
    cfg.fps_counter = 1;
    mesabo2_prepare();
    if (mesabo2_init(&cfg, &ctx) != 0) { fprintf(stderr, "[switch] mesabo2_init gagal\n"); return; }
#define LOAD(n) n##_ = (PFN_##n)ctx.gdpa(ctx.device, #n);
    DEVICE_FNS(LOAD)
#undef LOAD
    memoryProperties_ = (PFN_vkGetPhysicalDeviceMemoryProperties)ctx.gipa(ctx.instance, "vkGetPhysicalDeviceMemoryProperties");
    ready = true;
}

bool IsWindowReady(void) { return ready; }
void CloseWindow(void) { if (ready) { mesabo2_shutdown(&ctx); ready = false; } }
int GetScreenWidth(void) { return kScreenW; }
int GetScreenHeight(void) { return kScreenH; }

// Keluar: tahan + dan - bersamaan.
bool WindowShouldClose(void) {
    const u64 quit = HidNpadButton_Plus | HidNpadButton_Minus;
    return !appletMainLoop() || (held() & quit) == quit;
}

Image GenImageColor(int width, int height, Color color) {
    Color *data = (Color *)malloc((size_t)width * height * sizeof(Color));
    for (int i = 0; data && i < width * height; ++i) data[i] = color;
    return Image{data, width, height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
}
void UnloadImage(Image image) { free(image.data); }

Texture2D LoadTextureFromImage(Image image) {
    texW = image.width;
    texH = image.height;
    pixels = (unsigned char *)malloc((size_t)texW * texH * 4);
    if (pixels && image.data) memcpy(pixels, image.data, (size_t)texW * texH * 4);
    if (ready) createSlots();
    return Texture2D{1, texW, texH, 1, image.format};
}
void UpdateTexture(Texture2D, const void *data) {
    if (pixels) memcpy(pixels, data, (size_t)texW * texH * 4);
    ++uploadCount;
}
void UnloadTexture(Texture2D) { free(pixels); pixels = nullptr; }

void BeginDrawing(void) { drawTexture = false; }
void ClearBackground(Color) {}
void DrawTexturePro(Texture2D, Rectangle source, Rectangle dest, Vector2, float, Color) {
    srcRect = source;
    dstRect = dest;
    drawTexture = true;
}
// Dipakai backend GS hanya sebagai primitif host; belum digambar.
void DrawLine(int, int, int, int, Color) {}
void DrawTriangle(Vector2, Vector2, Vector2, Color) {}

void EndDrawing(void) {
    if (!ready) return;
    ++frameCount;
    heartbeat();
    MesaBo2Frame f;
    if (mesabo2_begin_frame(&ctx, &f) != 0) return;
    mesabo2_clear(&ctx, &f, 0.0f, 0.0f, 0.0f, 1.0f);
    if (drawTexture && pixels) {
        Slot &s = slots[f.frame_slot];
        memcpy(s.mapped, pixels, (size_t)texW * texH * 4);
        barrier(f.cmd, s.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {(uint32_t)texW, (uint32_t)texH, 1};
        vkCmdCopyBufferToImage_(f.cmd, s.buffer, s.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        barrier(f.cmd, s.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        barrier(f.cmd, f.image, f.layout, f.layout); // clear selesai sebelum blit

        const int w = (int)ctx.extent.width, h = (int)ctx.extent.height;
        VkImageBlit blit{};
        blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[0] = {clampTo(srcRect.x, texW), clampTo(srcRect.y, texH), 0};
        blit.srcOffsets[1] = {clampTo(srcRect.x + srcRect.width, texW), clampTo(srcRect.y + srcRect.height, texH), 1};
        blit.dstOffsets[0] = {clampTo(dstRect.x, w), clampTo(dstRect.y, h), 0};
        blit.dstOffsets[1] = {clampTo(dstRect.x + dstRect.width, w), clampTo(dstRect.y + dstRect.height, h), 1};
        vkCmdBlitImage_(f.cmd, s.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, f.image, f.layout, 1, &blit, VK_FILTER_LINEAR);
    }
    mesabo2_end_frame(&ctx, &f);
}

bool IsKeyDown(int) { return false; }
bool IsGamepadAvailable(int gamepad) { return gamepad == 0; }

bool IsGamepadButtonDown(int gamepad, int button) {
    if (gamepad != 0) return false;
    u64 mask = 0;
    switch (button) { // posisi tombol, bukan huruf
    case GAMEPAD_BUTTON_LEFT_FACE_UP: mask = HidNpadButton_Up; break;
    case GAMEPAD_BUTTON_LEFT_FACE_RIGHT: mask = HidNpadButton_Right; break;
    case GAMEPAD_BUTTON_LEFT_FACE_DOWN: mask = HidNpadButton_Down; break;
    case GAMEPAD_BUTTON_LEFT_FACE_LEFT: mask = HidNpadButton_Left; break;
    case GAMEPAD_BUTTON_RIGHT_FACE_UP: mask = HidNpadButton_X; break;
    case GAMEPAD_BUTTON_RIGHT_FACE_RIGHT: mask = HidNpadButton_A; break;
    case GAMEPAD_BUTTON_RIGHT_FACE_DOWN: mask = HidNpadButton_B; break;
    case GAMEPAD_BUTTON_RIGHT_FACE_LEFT: mask = HidNpadButton_Y; break;
    case GAMEPAD_BUTTON_LEFT_TRIGGER_1: mask = HidNpadButton_L; break;
    case GAMEPAD_BUTTON_LEFT_TRIGGER_2: mask = HidNpadButton_ZL; break;
    case GAMEPAD_BUTTON_RIGHT_TRIGGER_1: mask = HidNpadButton_R; break;
    case GAMEPAD_BUTTON_RIGHT_TRIGGER_2: mask = HidNpadButton_ZR; break;
    case GAMEPAD_BUTTON_MIDDLE_LEFT: mask = HidNpadButton_Minus; break;
    case GAMEPAD_BUTTON_MIDDLE_RIGHT: mask = HidNpadButton_Plus; break;
    case GAMEPAD_BUTTON_LEFT_THUMB: mask = HidNpadButton_StickL; break;
    case GAMEPAD_BUTTON_RIGHT_THUMB: mask = HidNpadButton_StickR; break;
    default: return false;
    }
    return (held() & mask) != 0;
}

float GetGamepadAxisMovement(int gamepad, int axis) {
    if (gamepad != 0) return 0.0f;
    const u64 buttons = held();
    const HidAnalogStickState l = padGetStickPos(&pad, 0), r = padGetStickPos(&pad, 1);
    switch (axis) {
    case GAMEPAD_AXIS_LEFT_X: return l.x / 32767.0f;
    case GAMEPAD_AXIS_LEFT_Y: return -l.y / 32767.0f;
    case GAMEPAD_AXIS_RIGHT_X: return r.x / 32767.0f;
    case GAMEPAD_AXIS_RIGHT_Y: return -r.y / 32767.0f;
    case GAMEPAD_AXIS_LEFT_TRIGGER: return (buttons & HidNpadButton_ZL) ? 1.0f : -1.0f;
    case GAMEPAD_AXIS_RIGHT_TRIGGER: return (buttons & HidNpadButton_ZR) ? 1.0f : -1.0f;
    default: return 0.0f;
    }
}

// Suara belum diimplementasikan.
void InitAudioDevice(void) {}
void CloseAudioDevice(void) {}
bool IsAudioDeviceReady(void) { return false; }
AudioStream LoadAudioStream(unsigned int, unsigned int, unsigned int) { return AudioStream{}; }
bool IsAudioStreamValid(AudioStream) { return false; }
void SetAudioStreamCallback(AudioStream, AudioCallback) {}
void PlayAudioStream(AudioStream) {}
void StopAudioStream(AudioStream) {}
void UnloadAudioStream(AudioStream) {}
Wave LoadWaveFromMemory(const char *, const unsigned char *, int) { return Wave{}; }
void UnloadWave(Wave) {}
Sound LoadSoundFromWave(Wave) { return Sound{}; }
void PlaySound(Sound) {}
void StopSound(Sound) {}
bool IsSoundPlaying(Sound) { return false; }
void SetSoundPitch(Sound, float) {}
void SetSoundVolume(Sound, float) {}
void UnloadSound(Sound) {}

} // extern "C"
