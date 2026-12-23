// ============================================================================
//  skill_editor_proto.cpp  —  技能節點編輯器「純 C++ 自繪」原型（不依賴 UE5、不依賴任何外部函式庫或圖檔）
//
//  用途：證明原型的畫面與規則可以只用 C++ 重現。
//    * 自己寫的軟體繪圖器（抗鋸齒圓／圓角矩形／描邊／漸層／光暈）
//    * 自己寫的 SVG 路徑解析與繪製：原型的 202 個圖示直接用「路徑資料」畫出（不需要圖檔）
//    * 自己寫的 PNG 輸出
//    * 原型的規則：運算式型別推導、自動轉型、型別警告（typeOf / accepts / typeProblems）
//      與排版演算法（主流程往下、細節往右、左對齊），移植自 template.html
//
//  編譯：g++ -O2 -std=c++17 skill_editor_proto.cpp -o skill_editor_proto
//  執行：./skill_editor_proto [輸出.png]      （預設輸出 skill_editor_proto.png，1500x900）
//        ./skill_editor_proto --selftest      （只跑規則與排版的自我檢查）
//
//  已知限制（誠實列出）：
//    * 沒有文字：因為不引入字型檔，中文標籤無法繪製；畫面上用灰色條代表文字，只有數字用內建點陣字畫出。
//    * 不是互動程式：輸出一張靜態畫面（原型預設範例）。互動邏輯（拖曳、磁吸）未移植到這支檔案。
//    * 光暈用「距離衰減」近似，細節和 CSS 不完全相同。
// ============================================================================
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

// ───────────────────────────── 基本型別 ─────────────────────────────
struct V2 { float x, y; };
struct Col { float r, g, b, a; };
static Col hex(uint32_t h, float a = 1.f) { return { ((h >> 16) & 255) / 255.f, ((h >> 8) & 255) / 255.f, (h & 255) / 255.f, a }; }
static Col rgbf(float r, float g, float b, float a = 1.f) { return { r / 255.f, g / 255.f, b / 255.f, a }; }
static Col withA(Col c, float a) { c.a = a; return c; }
static Col mix(Col a, Col b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t }; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

struct Stop { float t; Col c; };
static Col gradAt(const std::vector<Stop>& s, float t) {
    if (t <= s.front().t) return s.front().c;
    for (size_t i = 1; i < s.size(); i++)
        if (t <= s[i].t) { float u = (t - s[i - 1].t) / std::max(1e-6f, s[i].t - s[i - 1].t); return mix(s[i - 1].c, s[i].c, u); }
    return s.back().c;
}

// 影像（不透明 RGB，浮點）
struct Img {
    int W, H; std::vector<float> d;
    int cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;   // 裁切框
    Img(int w, int h) : W(w), H(h), d((size_t)w * h * 3, 0.f) { cx1 = w; cy1 = h; }
    void blend(int x, int y, const Col& c, float cov) {
        if (x < cx0 || y < cy0 || x >= cx1 || y >= cy1) return;
        float a = c.a * cov; if (a <= 0.f) return;
        float* p = &d[((size_t)y * W + x) * 3];
        p[0] += (c.r - p[0]) * a; p[1] += (c.g - p[1]) * a; p[2] += (c.b - p[2]) * a;
    }
    void clip(int x0, int y0, int x1, int y1) { cx0 = std::max(0, x0); cy0 = std::max(0, y0); cx1 = std::min(W, x1); cy1 = std::min(H, y1); }
    void unclip() { cx0 = 0; cy0 = 0; cx1 = W; cy1 = H; }
};

// ───────────────────────────── PNG 輸出（自己寫，zlib 用 stored 區塊） ─────────────────────────────
static uint32_t crcTable[256]; static bool crcInit = false;
static uint32_t crc32(const uint8_t* b, size_t n, uint32_t c = 0xFFFFFFFFu) {
    if (!crcInit) { for (uint32_t i = 0; i < 256; i++) { uint32_t x = i; for (int k = 0; k < 8; k++) x = (x & 1) ? 0xEDB88320u ^ (x >> 1) : x >> 1; crcTable[i] = x; } crcInit = true; }
    for (size_t i = 0; i < n; i++) c = crcTable[(c ^ b[i]) & 255] ^ (c >> 8);
    return c;
}
static void put32(std::vector<uint8_t>& v, uint32_t x) { v.push_back(x >> 24); v.push_back(x >> 16); v.push_back(x >> 8); v.push_back(x); }
static void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    put32(out, (uint32_t)data.size());
    std::vector<uint8_t> td(type, type + 4); td.insert(td.end(), data.begin(), data.end());
    out.insert(out.end(), td.begin(), td.end());
    put32(out, crc32(td.data(), td.size()) ^ 0xFFFFFFFFu);
}
static uint32_t ditherSeed = 7u;
static bool writePng(const Img& im, const char* path) {
    std::vector<uint8_t> raw; raw.reserve((size_t)(im.W * 3 + 1) * im.H);
    for (int y = 0; y < im.H; y++) {
        raw.push_back(0);
        for (int x = 0; x < im.W; x++) for (int k = 0; k < 3; k++) {
            float v = im.d[((size_t)y * im.W + x) * 3 + k]; v = v < 0 ? 0 : v > 1 ? 1 : v;
            ditherSeed = ditherSeed * 1664525u + 1013904223u; float dz = ((ditherSeed >> 8) & 0xFFFF) / 65536.f - .5f;   // 抖色，避免暗部漸層出現色帶
            raw.push_back((uint8_t)std::min(255L, std::max(0L, std::lround(v * 255 + dz))));
        }
    }
    std::vector<uint8_t> z = { 0x78, 0x01 }; size_t pos = 0; uint32_t s1 = 1, s2 = 0;
    for (uint8_t b : raw) { s1 = (s1 + b) % 65521; s2 = (s2 + s1) % 65521; }
    while (pos < raw.size()) {
        size_t n = std::min<size_t>(65535, raw.size() - pos); bool last = pos + n == raw.size();
        z.push_back(last ? 1 : 0); z.push_back(n & 255); z.push_back(n >> 8); z.push_back(~n & 255); z.push_back((~n >> 8) & 255);
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n); pos += n;
    }
    put32(z, (s2 << 16) | s1);
    std::vector<uint8_t> out = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    std::vector<uint8_t> ihdr; put32(ihdr, im.W); put32(ihdr, im.H); ihdr.push_back(8); ihdr.push_back(2); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    chunk(out, "IHDR", ihdr); chunk(out, "IDAT", z); chunk(out, "IEND", {});
    FILE* f = fopen(path, "wb"); if (!f) return false; fwrite(out.data(), 1, out.size(), f); fclose(f); return true;
}

// ───────────────────────────── 向量圖形：距離場填色 ─────────────────────────────
using SDF = std::function<float(float, float)>;
using CF = std::function<Col(float, float)>;
static float sdCircle(float px, float py, float cx, float cy, float r) { return std::hypot(px - cx, py - cy) - r; }
static float sdRR(float px, float py, float cx, float cy, float hw, float hh, float r) {
    r = std::min(r, std::min(hw, hh));
    float qx = std::fabs(px - cx) - hw + r, qy = std::fabs(py - cy) - hh + r;
    return std::min(std::max(qx, qy), 0.f) + std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) - r;
}
static float ringOf(float sd, float w) { return std::fabs(sd + w * 0.5f) - w * 0.5f; }   // 形狀內側寬 w 的環

static void fillSD(Img& im, float x0, float y0, float x1, float y1, const SDF& sd, const CF& cf, float mul = 1.f) {
    int ix0 = (int)std::floor(x0), iy0 = (int)std::floor(y0), ix1 = (int)std::ceil(x1), iy1 = (int)std::ceil(y1);
    for (int y = std::max(iy0, im.cy0); y < std::min(iy1, im.cy1); y++)
        for (int x = std::max(ix0, im.cx0); x < std::min(ix1, im.cx1); x++) {
            float px = x + .5f, py = y + .5f, cov = clamp01(.5f - sd(px, py)); if (cov <= 0) continue;
            im.blend(x, y, cf(px, py), cov * mul);
        }
}
static CF solid(Col c) { return [c](float, float) { return c; }; }
static CF linGrad(float x0, float y0, float x1, float y1, std::vector<Stop> st) {
    return [=](float x, float y) { float dx = x1 - x0, dy = y1 - y0; float t = ((x - x0) * dx + (y - y0) * dy) / std::max(1e-6f, dx * dx + dy * dy); return gradAt(st, clamp01(t)); };
}
static CF radGrad(float cx, float cy, float r, std::vector<Stop> st) {
    return [=](float x, float y) { return gradAt(st, clamp01(std::hypot(x - cx, y - cy) / r)); };
}
// 外擴光暈（距離衰減）
static void glowSD(Img& im, float x0, float y0, float x1, float y1, const SDF& sd, Col c, float R, float strength) {
    float m = R * 7;
    for (int y = std::max((int)(y0 - m), im.cy0); y < std::min((int)(y1 + m), im.cy1); y++)
        for (int x = std::max((int)(x0 - m), im.cx0); x < std::min((int)(x1 + m), im.cx1); x++) {
            float s = sd(x + .5f, y + .5f); float v = std::exp(-std::max(s, 0.f) / R) * strength; if (v < 0.004f) continue;
            im.blend(x, y, c, v);
        }
}
static std::vector<Stop> GOLD = { {0, hex(0x6e5220)}, {.22f, hex(0xe9cf86)}, {.48f, hex(0xa8812f)}, {.74f, hex(0xf4e2a6)}, {1, hex(0x7a5c24)} };

// 常用組件
static void circleBadge(Img& im, float cx, float cy, float r, std::vector<Stop> body, Col ring, float ringW, Col glow, float glowR) {
    SDF sd = [=](float x, float y) { return sdCircle(x, y, cx, cy, r); };
    if (glow.a > 0) glowSD(im, cx - r, cy - r, cx + r, cy + r, sd, glow, glowR, glow.a);
    fillSD(im, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, sd, radGrad(cx - r * .3f, cy - r * .4f, r * 1.5f, body));
    fillSD(im, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, [=](float x, float y) { return ringOf(sd(x, y), ringW); }, solid(ring));
}
static void goldCircle(Img& im, float cx, float cy, float r, float ringW = 2.f, float glowA = .5f) {
    SDF sd = [=](float x, float y) { return sdCircle(x, y, cx, cy, r); };
    if (glowA > 0) glowSD(im, cx - r, cy - r, cx + r, cy + r, sd, hex(0xffd678, glowA), 5.f, glowA);
    fillSD(im, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, sd, radGrad(cx - r * .3f, cy - r * .4f, r * 1.5f, { {0, hex(0x3a5aa8)}, {.72f, hex(0x0f1d4d)}, {1, hex(0x0a1438)} }));
    fillSD(im, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, [=](float x, float y) { return ringOf(sd(x, y), ringW); }, linGrad(cx - r, cy - r, cx + r, cy + r, GOLD));
}

// ───────────────────────────── 圖示資料：取自網頁原型的 ICON／MICON／EMB（SVG 路徑，viewBox 24） ─────────────────────────────
static const std::pair<const char*, const char*> ICON_DATA[] = {
    {R"SVG(act_summon)SVG", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 6l5 9H7z"/>)SVG"},
    {R"SVG(act_area)SVG", R"SVG(<path d="M3 13a9 9 0 0 1 18 0M6 13a6 6 0 0 1 12 0M9 13a3 3 0 0 1 6 0M3 18h18"/>)SVG"},
    {R"SVG(act_projectile)SVG", R"SVG(<path d="M4 20 20 4M20 4h-7M20 4v7M7 14l3 3"/>)SVG"},
    {R"SVG(act_technique)SVG", R"SVG(<path d="M5 19 17 7M14 4l6-1-1 6M4 20l3-3M7 14l3 3"/>)SVG"},
    {R"SVG(act_technique_shield)SVG", R"SVG(<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6zM12 8v8M8 12h8"/>)SVG"},
    {R"SVG(act_passive_continuous)SVG", R"SVG(<circle cx="12" cy="12" r="2"/><path d="M7 7a7 7 0 0 0 0 10M17 7a7 7 0 0 1 0 10M4 4a11 11 0 0 0 0 16M20 4a11 11 0 0 1 0 16"/>)SVG"},
    {R"SVG(act_passive_switch)SVG", R"SVG(<rect x="3" y="8" width="18" height="8" rx="4"/><circle cx="16" cy="12" r="2.5"/>)SVG"},
    {R"SVG(act_morph_speed)SVG", R"SVG(<path d="M5 6l6 6-6 6M12 6l6 6-6 6"/>)SVG"},
    {R"SVG(act_morph_flight)SVG", R"SVG(<path d="M3 17c5 0 9-3 11-9 2 3 5 5 7 5-3 1-5 4-6 8-3-1-7-3-12-4z"/>)SVG"},
    {R"SVG(act_morph_invisible)SVG", R"SVG(<path d="M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12zM4 4l16 16"/>)SVG"},
    {R"SVG(act_morph_strengthen)SVG", R"SVG(<path d="M12 20V6M6 12l6-6 6 6M6 20h12"/>)SVG"},
    {R"SVG(act_morph_possession)SVG", R"SVG(<path d="M9 5a3 3 0 1 0 6 0 3 3 0 0 0-6 0M5 21c0-4 3-7 7-7s7 3 7 7M12 11v3"/>)SVG"},
    {R"SVG(act_dash)SVG", R"SVG(<path d="M4 8h8M2 12h12M4 16h8M15 7l6 5-6 5"/>)SVG"},
    {R"SVG(act_teleport)SVG", R"SVG(<circle cx="12" cy="12" r="3"/><path d="M12 3v3M12 18v3M3 12h3M18 12h3M6 6l2 2M16 16l2 2M18 6l-2 2M8 16l-2 2"/>)SVG"},
    {R"SVG(act_dodge)SVG", R"SVG(<path d="M5 18c3-8 8-12 14-12M19 6l-5 1M19 6l-1 5"/>)SVG"},
    {R"SVG(act_portal)SVG", R"SVG(<path d="M5 21V10a7 7 0 0 1 14 0v11zM9 21v-8a3 3 0 0 1 6 0v8"/>)SVG"},
    {R"SVG(act_domain_barrier)SVG", R"SVG(<path d="M3 20a9 9 0 0 1 18 0zM12 3v3M6 6l2 2M18 6l-2 2"/>)SVG"},
    {R"SVG(act_domain_terrain)SVG", R"SVG(<path d="M3 19l5-9 4 6 3-4 6 7z"/>)SVG"},
    {R"SVG(act_domain_weather)SVG", R"SVG(<path d="M7 15a4 4 0 0 1 0-8 5 5 0 0 1 9.5-1A4 4 0 0 1 17 15M12 12l-2 4h3l-2 5"/>)SVG"},
    {R"SVG(flow_setvar)SVG", R"SVG(<path d="M8 4H5v16h3M16 4h3v16h-3M9 12h6"/>)SVG"},
    {R"SVG(flow_setprop)SVG", R"SVG(<path d="M9 4a3 3 0 1 0 6 0 3 3 0 0 0-6 0M5 20c0-4 3-6 7-6M17 14v6M14 17h6"/>)SVG"},
    {R"SVG(flow_wait)SVG", R"SVG(<path d="M7 3h10M7 21h10M8 3c0 5 8 5 8 9s-8 4-8 9"/>)SVG"},
    {R"SVG(flow_broadcast)SVG", R"SVG(<circle cx="12" cy="12" r="1.5"/><path d="M7 7a7 7 0 0 0 0 10M17 7a7 7 0 0 1 0 10M4 4a11 11 0 0 0 0 16M20 4a11 11 0 0 1 0 16"/>)SVG"},
    {R"SVG(flow_anchor)SVG", R"SVG(<path d="M10 5a2 2 0 1 0 4 0 2 2 0 0 0-4 0M12 7v14M5 13a7 7 0 0 0 14 0M8 11h8"/>)SVG"},
    {R"SVG(flow_rewind)SVG", R"SVG(<path d="M11 6 4 12l7 6zM20 6l-7 6 7 6z"/>)SVG"},
    {R"SVG(flow_end)SVG", R"SVG(<rect x="5" y="5" width="14" height="14" rx="2"/>)SVG"},
    {R"SVG(flow_loopctl)SVG", R"SVG(<path d="M4 12h10M10 8l4 4-4 4M20 5v14"/>)SVG"},
    {R"SVG(flow_call)SVG", R"SVG(<path d="M5 4.5h11a3 3 0 0 1 3 3V20H8a3 3 0 0 1-3-3zM8 20a3 3 0 0 1-3-3M10 10l4 2-4 2z"/>)SVG"},
    {R"SVG(flow_cast)SVG", R"SVG(<path d="M4 20 14 10M15 3l1.5 3 3 1.5-3 1.5L15 12l-1.5-3-3-1.5 3-1.5z"/>)SVG"},
    {R"SVG(act_summon:minion)SVG", R"SVG(<path d="M12 3c3 4 5 6 5 10a5 5 0 0 1-10 0c0-4 2-6 5-10z"/>)SVG"},
    {R"SVG(act_summon:turret)SVG", R"SVG(<path d="M7 20V10l2-2V4h6v4l2 2v10zM10 14h4"/>)SVG"},
    {R"SVG(act_summon:guardian)SVG", R"SVG(<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z"/>)SVG"},
    {R"SVG(act_summon:weapon)SVG", R"SVG(<path d="M5 19 17 7M14 4l6-1-1 6M4 20l3-3"/>)SVG"},
    {R"SVG(act_summon:building)SVG", R"SVG(<path d="M4 20V10l8-6 8 6v10zM10 20v-6h4v6"/>)SVG"},
    {R"SVG(act_summon:vehicle)SVG", R"SVG(<path d="M3 15h18v-4l-3-4H8L5 11zM5 18a2 2 0 1 0 4 0 2 2 0 1 0-4 0M15 18a2 2 0 1 0 4 0 2 2 0 1 0-4 0"/>)SVG"},
    {R"SVG(act_area:fan)SVG", R"SVG(<path d="M12 20 4 7a10 10 0 0 1 16 0z"/>)SVG"},
    {R"SVG(act_area:around)SVG", R"SVG(<circle cx="12" cy="12" r="8"/><circle cx="12" cy="12" r="2"/>)SVG"},
    {R"SVG(act_area:distant)SVG", R"SVG(<circle cx="12" cy="12" r="8"/><path d="M12 8v8M8 12h8"/>)SVG"},
    {R"SVG(act_area:beam)SVG", R"SVG(<path d="M3 12h18M3 9h14M3 15h14"/>)SVG"},
    {R"SVG(act_projectile:energy)SVG", R"SVG(<circle cx="12" cy="12" r="4"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M5 5l2 2M17 17l2 2M19 5l-2 2M7 17l-2 2"/>)SVG"},
    {R"SVG(act_projectile:physical)SVG", R"SVG(<path d="M6 18l-2-7 5-6 7 1 4 6-3 7z"/>)SVG"},
    {R"SVG(act_technique:sword)SVG", R"SVG(<path d="M5 19 17 7M14 4l6-1-1 6M4 20l3-3M7 14l3 3"/>)SVG"},
    {R"SVG(act_technique:punch)SVG", R"SVG(<path d="M7 11V7a2 2 0 0 1 4 0V6a2 2 0 0 1 4 1 2 2 0 0 1 3 2v6a6 6 0 0 1-6 6h-1a6 6 0 0 1-6-6z"/>)SVG"},
    {R"SVG(flow_loopctl:break)SVG", R"SVG(<path d="M4 12h10M10 8l4 4-4 4M20 5v14"/>)SVG"},
    {R"SVG(flow_loopctl:continue)SVG", R"SVG(<path d="M5 5l9 7-9 7zM18 5v14"/>)SVG"},
    {R"SVG(tr:WhileTrue)SVG", R"SVG(<path d="M3 17h3V7h12v10h3"/>)SVG"},
    {R"SVG(tr:RisingEdge)SVG", R"SVG(<path d="M3 17h8V7h10"/>)SVG"},
    {R"SVG(tr:FallingEdge)SVG", R"SVG(<path d="M3 7h8v10h10"/>)SVG"},
    {R"SVG(tr:FirstTrue)SVG", R"SVG(<path d="M9 6l3-2v16M8 20h8"/>)SVG"},
    {R"SVG(rp:Count)SVG", R"SVG(<path d="M9 4 7 20M17 4l-2 16M4 9h16M3 15h16"/>)SVG"},
    {R"SVG(rp:While)SVG", R"SVG(<path d="M19.5 12a7.5 7.5 0 1 1-2.6-5.7M19.5 4v4.2h-4.2M9 12l2 2 4-4"/>)SVG"},
    {R"SVG(rp:Until)SVG", R"SVG(<path d="M19.5 12a7.5 7.5 0 1 1-2.6-5.7M19.5 4v4.2h-4.2M9 9h6v6H9z"/>)SVG"},
    {R"SVG(rp:ForEachNearby)SVG", R"SVG(<path d="M6 8a2 2 0 1 0 4 0 2 2 0 1 0-4 0M14 8a2 2 0 1 0 4 0 2 2 0 1 0-4 0M10 16a2 2 0 1 0 4 0 2 2 0 1 0-4 0M12 11v3"/>)SVG"},
    {R"SVG(br:Random)SVG", R"SVG(<path d="M5 5h14v14H5zM9 9h.01M15 15h.01M12 12h.01"/>)SVG"},
    {R"SVG(br:Sequential)SVG", R"SVG(<path d="M5 12h14M15 8l4 4-4 4"/>)SVG"},
    {R"SVG(br:OddEven)SVG", R"SVG(<path d="M8 5v14M4 15l4 4 4-4M16 19V5M12 9l4-4 4 4"/>)SVG"},
    {R"SVG(count)SVG", R"SVG(<path d="M9 4 7 20M17 4l-2 16M4 9h16M3 15h16"/>)SVG"},
    {R"SVG(arms)SVG", R"SVG(<path d="M12 3v8M12 11 5 20M12 11l7 9"/>)SVG"},
    {R"SVG(radius)SVG", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 12h9"/>)SVG"},
    {R"SVG(dest)SVG", R"SVG(<circle cx="12" cy="12" r="8"/><circle cx="12" cy="12" r="2"/><path d="M12 2v4M12 18v4M2 12h4M18 12h4"/>)SVG"},
    {R"SVG(mod:white_dmg)SVG", R"SVG(<path d="M12 2l2 6 5-4-2 6 6 1-6 3 4 5-6-2-1 6-3-5-4 4 1-6-6-1 5-3-4-5 6 2z"/>)SVG"},
    {R"SVG(mod:white_pen)SVG", R"SVG(<path d="M3 12h18M17 8l4 4-4 4M9 5h3v14H9z"/>)SVG"},
    {R"SVG(mod:white_fixed)SVG", R"SVG(<path d="M12 3l7 4v10l-7 4-7-4V7zM9 10h6M9 14h6"/>)SVG"},
    {R"SVG(mod:white_crit)SVG", R"SVG(<circle cx="12" cy="12" r="8"/><circle cx="12" cy="12" r="4"/><path d="M12 12l8-8M16 4h4v4"/>)SVG"},
    {R"SVG(mod:white_multi_hit)SVG", R"SVG(<path d="M4 6l8 12M9 4l8 12M14 3l7 10"/>)SVG"},
    {R"SVG(mod:white_ignore_def)SVG", R"SVG(<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6zM12 3v5l-2 3 3 2-2 4"/>)SVG"},
    {R"SVG(mod:white_ignore_res)SVG", R"SVG(<circle cx="12" cy="12" r="8" stroke-dasharray="3 3"/><path d="M2 12h16M14 8l4 4-4 4"/>)SVG"},
    {R"SVG(mod:orange_push)SVG", R"SVG(<path d="M4 6v12M7 12h13M16 8l4 4-4 4"/>)SVG"},
    {R"SVG(mod:orange_slow)SVG", R"SVG(<path d="M3 17a9 9 0 0 1 18 0M12 17l-4-5M5 20h14"/>)SVG"},
    {R"SVG(mod:orange_pull)SVG", R"SVG(<path d="M3 12h6M6 9l3 3-3 3M21 12h-6M18 9l-3 3 3 3"/><circle cx="12" cy="12" r="1"/>)SVG"},
    {R"SVG(mod:orange_levitate)SVG", R"SVG(<circle cx="12" cy="9" r="5"/><path d="M12 14v4M7 20q2.5-2 5 0t5 0M9.5 7a3 3 0 0 1 2-1.500"/>)SVG"},
    {R"SVG(mod:orange_pos_swap)SVG", R"SVG(<path d="M4 8h14M14 4l4 4-4 4M20 16H6M10 12l-4 4 4 4"/>)SVG"},
    {R"SVG(mod:orange_rand_tp)SVG", R"SVG(<rect x="3" y="8" width="13" height="13" rx="2"/><path d="M7 12h.01M12 17h.01M7 17h.01M12 12h.01M19 3v5M16.500 5.500h5"/>)SVG"},
    {R"SVG(mod:orange_reflect_atk)SVG", R"SVG(<path d="M3 20h18M4 4l8 14 8-14M15 4h5v5"/>)SVG"},
    {R"SVG(mod:orange_charm)SVG", R"SVG(<path d="M12 12a1 1 0 0 1 2 0 3 3 0 0 1-6 0 5 5 0 0 1 10 0 7 7 0 0 1-14 0"/>)SVG"},
    {R"SVG(mod:blue_multi)SVG", R"SVG(<path d="M8 8h12v12H8zM4 4h12v4M4 4v12h4"/>)SVG"},
    {R"SVG(mod:blue_chargeable)SVG", R"SVG(<path d="M3 7h15v10H3zM18 10h3v4h-3M6 10v4M9 10v4M12 10v4"/>)SVG"},
    {R"SVG(mod:blue_no_interrupt)SVG", R"SVG(<path d="M8 3h8l5 5v8l-5 5H8l-5-5V8zM7 12h10"/>)SVG"},
    {R"SVG(mod:blue_quick_cancel)SVG", R"SVG(<path d="M7 7l10 10M17 7 7 17M20 12a8 8 0 1 1-2.300-5.700"/>)SVG"},
    {R"SVG(mod:blue_track_trail)SVG", R"SVG(<path d="M4 18c4 0 4-10 8-10s4 6 8 6" stroke-dasharray="2 3"/><circle cx="20" cy="14" r="1.800"/>)SVG"},
    {R"SVG(mod:blue_track_replay)SVG", R"SVG(<path d="M4 18c4 0 4-10 8-10s4 6 8 6M9 4 5 8l4 3"/>)SVG"},
    {R"SVG(mod:red_combo_break)SVG", R"SVG(<circle cx="6" cy="7" r="2.500"/><circle cx="6" cy="17" r="2.500"/><path d="M8 8.500l12 8M8 15.500 20 7.500"/>)SVG"},
    {R"SVG(mod:red_sense_deprive)SVG", R"SVG(<path d="M3 10c4 6 14 6 18 0M6 14l-2 3M12 16v3M18 14l2 3"/>)SVG"},
    {R"SVG(mod:red_stack_amplify)SVG", R"SVG(<path d="M5 9l7-5 7 5M5 15l7-5 7 5M5 21l7-5 7 5"/>)SVG"},
    {R"SVG(mod:red_effect_steal)SVG", R"SVG(<path d="M12 3l5 5-5 5-5-5zM12 13v4a3 3 0 0 0 6 0"/>)SVG"},
    {R"SVG(mod:red_target_replace)SVG", R"SVG(<circle cx="6" cy="14" r="3"/><circle cx="18" cy="14" r="3"/><path d="M7 8c2-3 8-3 10 0M14 5l3 3-4 1"/>)SVG"},
    {R"SVG(mod:red_dot)SVG", R"SVG(<path d="M8 3c2 3 3 4.500 3 6.500a3 3 0 0 1-6 0C5 7.500 6 6 8 3zM17 11c1.500 2.200 2.500 3.500 2.500 5a2.500 2.500 0 0 1-5 0c0-1.500 1-2.800 2.500-5zM9 18v3"/>)SVG"},
    {R"SVG(mod:red_ability_seal)SVG", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M5.600 18.400 18.400 5.600"/>)SVG"},
    {R"SVG(mod:red_ability_copy)SVG", R"SVG(<circle cx="9" cy="12" r="6"/><circle cx="15" cy="12" r="6" stroke-dasharray="3 2.500"/>)SVG"},
    {R"SVG(mod:red_ability_steal)SVG", R"SVG(<circle cx="8" cy="8" r="4"/><path d="M10.500 10.500 19 19M19 13v6h-6"/>)SVG"},
    {R"SVG(mod:green_shield)SVG", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M7 10a6 6 0 0 1 4-4M12 9v6M9 12h6"/>)SVG"},
    {R"SVG(mod:green_heal)SVG", R"SVG(<path d="M9 3h6v6h6v6h-6v6H9v-6H3V9h6z"/>)SVG"},
    {R"SVG(mod:green_death_replace)SVG", R"SVG(<path d="M12 21s-8-5-8-11a4.5 4.5 0 0 1 8-2.5A4.5 4.5 0 0 1 20 10c0 6-8 11-8 11z"/><ellipse cx="12" cy="3.200" rx="4" ry="1.300"/>)SVG"},
    {R"SVG(mod:green_dmg_to_heal)SVG", R"SVG(<path d="M2 12h8M7 9l3 3-3 3M18 8v8M14 12h8"/>)SVG"},
    {R"SVG(mod:green_observe)SVG", R"SVG(<circle cx="10" cy="10" r="6"/><path d="M14.500 14.500 20 20M10 7v6M7 10h6"/>)SVG"},
    {R"SVG(mod:green_evasion)SVG", R"SVG(<path d="M3 8h10a3 3 0 1 0-3-3M3 13h14a3 3 0 1 1-3 3M3 18h8"/>)SVG"},
    {R"SVG(mod:green_lifesteal)SVG", R"SVG(<path d="M3 8c3 4 15 4 18 0M7 11l1.500 6 1.500-5M14 12l1.500 5 1.500-6"/>)SVG"},
    {R"SVG(mod:green_reflect)SVG", R"SVG(<path d="M4 12h16M8 8l-4 4 4 4M16 8l4 4-4 4"/>)SVG"},
    {R"SVG(mod:green_tracking)SVG", R"SVG(<circle cx="18" cy="6" r="3"/><path d="M4 20c0-8 6-10 11-10" stroke-dasharray="3 2.500"/><path d="M12 7l3 3-3 3"/>)SVG"},
    {R"SVG(mod:green_mark)SVG", R"SVG(<path d="M6 21V4M6 4h11l-3 4 3 4H6"/>)SVG"},
    {R"SVG(mod:purple_rhythm)SVG", R"SVG(<path d="M9 18V5l10-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="16" cy="16" r="3"/>)SVG"},
    {R"SVG(mod:purple_puzzle)SVG", R"SVG(<path d="M5 7h5a2 2 0 1 1 4 0h5v5a2 2 0 1 0 0 4v4H5z"/>)SVG"},
    {R"SVG(mod:purple_bullet_ctrl)SVG", R"SVG(<path d="M6 8h12a4 4 0 0 1 4 4v2a3 3 0 0 1-5 2l-1-2H8l-1 2a3 3 0 0 1-5-2v-2a4 4 0 0 1 4-4zM8 11v3M6.500 12.500h3M16 12h.01M18 13.500h.01"/>)SVG"},
    {R"SVG(mod:purple_fps)SVG", R"SVG(<circle cx="12" cy="12" r="5"/><circle cx="12" cy="12" r="1"/><path d="M12 2v4M12 18v4M2 12h4M18 12h4"/>)SVG"},
    {R"SVG(mod:yellow_cd)SVG", R"SVG(<circle cx="12" cy="13" r="8"/><path d="M12 9v4l3 2M9 2h6M12 2v3"/>)SVG"},
    {R"SVG(mod:yellow_mp)SVG", R"SVG(<path d="M9 3h6M10 3v6l-5 10a2 2 0 0 0 2 3h10a2 2 0 0 0 2-3l-5-10V3M8 15h8"/>)SVG"},
    {R"SVG(mod:yellow_range)SVG", R"SVG(<path d="M3 8v8M21 8v8M3 12h18M7 9l-4 3 4 3M17 9l4 3-4 3"/>)SVG"},
    {R"SVG(mod:yellow_hp_cost)SVG", R"SVG(<path d="M12 21s-8-5-8-11a4.5 4.5 0 0 1 8-2.5A4.5 4.5 0 0 1 20 10c0 6-8 11-8 11zM12 8l-2 4 3 2-2 4"/>)SVG"},
    {R"SVG(mod:yellow_negative_cost)SVG", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 7v8M8 12l4 4 4-4"/>)SVG"},
    {R"SVG(mod:attach_status)SVG", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 7v6M12 16.500h.01"/>)SVG"},
    {R"SVG(mod:attach_element)SVG", R"SVG(<circle cx="12" cy="5" r="2.500"/><circle cx="19" cy="12" r="2.500"/><circle cx="12" cy="19" r="2.500"/><circle cx="5" cy="12" r="2.500"/><path d="M12 7.500v9M7.500 12h9"/>)SVG"},
    {R"SVG(mod:attach_law)SVG", R"SVG(<path d="M12 3v18M6 21h12M4 7h16M4 7l-2 7a3 3 0 0 0 6 0zM20 7l-2 7a3 3 0 0 0 4 0z"/>)SVG"},
    {R"SVG(mod:attach_status:暈眩)SVG", R"SVG(<path d="M6 7l1 2 2 1-2 1-1 2-1-2-2-1 2-1zM17 5l1 2 2 1-2 1-1 2-1-2-2-1 2-1zM12 14l1 2 2 1-2 1-1 2-1-2-2-1 2-1z"/>)SVG"},
    {R"SVG(mod:attach_status:燒傷)SVG", R"SVG(<path d="M12 21a6 6 0 0 1-6-6c0-4 3-5 3-9 3 2 4 4 4 6 1-1 1.5-2 1.5-3 2 2 3.5 4 3.5 6a6 6 0 0 1-6 6z"/>)SVG"},
    {R"SVG(mod:attach_status:流血)SVG", R"SVG(<path d="M12 3c4 5 6 8 6 11a6 6 0 0 1-12 0c0-3 2-6 6-11z"/>)SVG"},
    {R"SVG(mod:attach_status:石化)SVG", R"SVG(<path d="M4 20l2-9 4-6 5 3 4 6-1 6zM9 14l3-2 3 3"/>)SVG"},
    {R"SVG(mod:attach_status:恐懼)SVG", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M9 10h.01M15 10h.01M12 14a2 2.500 1 0 .01 0"/>)SVG"},
    {R"SVG(mod:attach_status:麻痺)SVG", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M13 6l-4 6h3l-1 6 4-7h-3z"/>)SVG"},
    {R"SVG(mod:attach_status:結凍)SVG", R"SVG(<path d="M12 3v18M4.200 7.500l15.600 9M4.200 16.500l15.600-9M9 4.500l3 2 3-2M9 19.500l3-2 3 2"/>)SVG"},
    {R"SVG(mod:attach_status:即死)SVG", R"SVG(<path d="M6 14a6 6 0 1 1 12 0v3H6zM9 17v3M12 17v3M15 17v3M9.5 12h.01M14.5 12h.01"/>)SVG"},
    {R"SVG(mod:attach_status:霸體)SVG", R"SVG(<path d="M8 3h8l5 5-2 13H5L3 8zM9 3l3 4 3-4"/>)SVG"},
    {R"SVG(mod:attach_status:無敵)SVG", R"SVG(<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6zM12 8l1.500 3 3 .5-2.200 2 .6 3-2.900-1.600-2.900 1.600.6-3-2.200-2 3-.5z"/>)SVG"},
    {R"SVG(mod:attach_element:金)SVG", R"SVG(<path d="M4 17l3-8h10l3 8zM8 13h8"/>)SVG"},
    {R"SVG(mod:attach_element:木)SVG", R"SVG(<path d="M12 21v-7M7 14a5 5 0 1 1 3-9 4 4 0 0 1 7 2 4 4 0 0 1-2 7z"/>)SVG"},
    {R"SVG(mod:attach_element:水)SVG", R"SVG(<path d="M3 9c3-3 6 3 9 0s6-3 9 0M3 15c3-3 6 3 9 0s6-3 9 0"/>)SVG"},
    {R"SVG(mod:attach_element:火)SVG", R"SVG(<path d="M12 21a6 6 0 0 1-6-6c0-4 3-5 3-9 3 2 4 4 4 6 1-1 1.5-2 1.5-3 2 2 3.5 4 3.5 6a6 6 0 0 1-6 6z"/>)SVG"},
    {R"SVG(mod:attach_element:土)SVG", R"SVG(<path d="M3 20h18M5 20l3-7h3l2-4 3 4h2l3 7"/>)SVG"},
    {R"SVG(mod:attach_element:冰)SVG", R"SVG(<path d="M12 2l4 8-4 12-4-12zM8 10h8"/>)SVG"},
    {R"SVG(mod:attach_element:風)SVG", R"SVG(<path d="M4 5h16M6 9h12M8 13h8M10 17h4M12 20h.01"/>)SVG"},
    {R"SVG(mod:attach_element:光)SVG", R"SVG(<circle cx="12" cy="12" r="4"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M5 5l2 2M17 17l2 2M19 5l-2 2M7 17l-2 2"/>)SVG"},
    {R"SVG(mod:attach_element:暗)SVG", R"SVG(<circle cx="12" cy="12" r="8"/><path d="M12 4a8 8 0 0 0 0 16z" fill="#f9e7b0"/>)SVG"},
    {R"SVG(mod:attach_element:雷)SVG", R"SVG(<path d="M13 2 5 13h6l-1 9 8-12h-6z"/>)SVG"},
    {R"SVG(mod:attach_element:毒)SVG", R"SVG(<circle cx="9" cy="15" r="4"/><circle cx="16" cy="8" r="3"/><circle cx="17" cy="18" r="2"/>)SVG"},
    {R"SVG(mod:attach_law:時間)SVG", R"SVG(<path d="M6 3h12M6 21h12M7 3v4l5 5-5 5v4M17 3v4l-5 5 5 5v4"/>)SVG"},
    {R"SVG(mod:attach_law:空間)SVG", R"SVG(<path d="M12 3l8 4.500v9L12 21l-8-4.500v-9zM12 12l8-4.500M12 12v9M12 12 4 7.500"/>)SVG"},
    {R"SVG(mod:attach_law:造化)SVG", R"SVG(<circle cx="12" cy="12" r="10"/><path d="M12 19v-6M12 13c-4 0-5-3-5-5 3 0 5 1 5 5M12 13c0-4 3-6 5-6 0 3-1 6-5 6"/>)SVG"},
    {R"SVG(mod:attach_law:因果)SVG", R"SVG(<path d="M10 14l4-4M8 12l-2 2a3.500 3.500 0 0 0 5 5l2-2M16 12l2-2a3.500 3.500 0 0 0-5-5l-2 2"/>)SVG"},
    {R"SVG(mod:attach_law:輪迴)SVG", R"SVG(<path d="M19.500 12a7.500 7.500 0 0 1-13 5M4.500 12a7.500 7.500 0 0 1 13-5M17.500 4v3.500h-3.500M6.500 20v-3.500H10"/>)SVG"},
    {R"SVG(mod:attach_law:生死)SVG", R"SVG(<path d="M12 13v8M8 17h8M12 13c-4 0-4-9 0-9s4 9 0 9"/>)SVG"},
    {R"SVG(mod:attach_law:靈魂)SVG", R"SVG(<path d="M12 8v12M12 12C8 4 3 6 4 11s5 4 8 1M12 12c4-8 9-6 8-1s-5 4-8 1"/>)SVG"},
    {R"SVG(mod:attach_law:陰陽)SVG", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 3a4.500 4.500 0 0 1 0 9 4.500 4.500 0 0 0 0 9M12 7.500h.01M12 16.500h.01"/>)SVG"},
    {R"SVG(mod:attach_law:極點)SVG", R"SVG(<path d="M12 2l2.500 7.500L22 12l-7.500 2.500L12 22l-2.500-7.500L2 12l7.500-2.500z"/>)SVG"},
    {R"SVG(mod:attach_law:無量)SVG", R"SVG(<path d="M12 12c-2-3-3-4-5-4a4 4 0 0 0 0 8c2 0 3-1 5-4 2 3 3 4 5 4a4 4 0 0 0 0-8c-2 0-3 1-5 4z"/>)SVG"},
    {R"SVG(mod:attach_law:創造)SVG", R"SVG(<path d="M4 20l1-5L16 4l4 4L9 19zM14 6l4 4"/>)SVG"},
    {R"SVG(mod:attach_law:次元)SVG", R"SVG(<rect x="4" y="4" width="12" height="12"/><rect x="8" y="8" width="12" height="12"/><path d="M4 4l4 4M16 4l4 4M4 16l4 4M16 16l4 4"/>)SVG"},
    {R"SVG(mod:attach_law:世界)SVG", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M3 12h18M12 3c-4 4-4 14 0 18M12 3c4 4 4 14 0 18"/>)SVG"},
    {R"SVG(mod:attach_law:混沌)SVG", R"SVG(<path d="M12 3v18M5 6l14 12M5 18 19 6"/><circle cx="12" cy="12" r="2"/>)SVG"},
    {R"SVG(form:Instant)SVG", R"SVG(<path d="M13 2 5 13h6l-1 9 8-12h-6z"/>)SVG"},
    {R"SVG(form:Declare)SVG", R"SVG(<path d="M5 21V4M5 4h13l-3 4.500 3 4.500H5"/>)SVG"},
    {R"SVG(form:Passive)SVG", R"SVG(<circle cx="12" cy="12" r="2.500"/><path d="M7 7a7 7 0 0 0 0 10M17 7a7 7 0 0 1 0 10M4 4a11 11 0 0 0 0 16M20 4a11 11 0 0 1 0 16"/>)SVG"},
    {R"SVG(sub:行動)SVG", R"SVG(<path d="M5 19 17 7M14 4l6-1-1 6M4 20l3-3M7 14l3 3"/>)SVG"},
    {R"SVG(sub:流程)SVG", R"SVG(<path d="M4 12h10M10 8l4 4-4 4M20 5v14"/>)SVG"},
    {R"SVG(sub:修飾)SVG", R"SVG(<circle cx="12" cy="5" r="2.500"/><circle cx="19" cy="12" r="2.500"/><circle cx="12" cy="19" r="2.500"/><circle cx="5" cy="12" r="2.500"/><path d="M12 7.500v9M7.500 12h9"/>)SVG"},
    {R"SVG(sub:分析)SVG", R"SVG(<path d="M6 5v6M3 8h6M14 8h6M5 15l5 5M10 15l-5 5M14 17h6M14 20h6"/>)SVG"},
    {R"SVG(attr:位置)SVG", R"SVG(<path d="M12 21s7-6 7-11a7 7 0 0 0-14 0c0 5 7 11 7 11z"/><circle cx="12" cy="10" r="2"/>)SVG"},
    {R"SVG(attr:面向)SVG", R"SVG(<circle cx="12" cy="12" r="8"/><path d="M12 12l5-5M13 7h4v4"/>)SVG"},
    {R"SVG(calc:dist)SVG", R"SVG(<circle cx="5" cy="12" r="2"/><circle cx="19" cy="12" r="2"/><path d="M7 12h10M10 9l-3 3 3 3M14 9l3 3-3 3"/>)SVG"},
    {R"SVG(calc:comp)SVG", R"SVG(<path d="M5 19V5M5 19h14M5 19l9-9M14 10v9M14 10H5" />)SVG"},
    {R"SVG(comp:x)SVG", R"SVG(<text x="12" y="17" text-anchor="middle" font-size="14" fill="#f9e7b0" stroke="none">x</text>)SVG"},
    {R"SVG(comp:y)SVG", R"SVG(<text x="12" y="17" text-anchor="middle" font-size="14" fill="#f9e7b0" stroke="none">y</text>)SVG"},
    {R"SVG(comp:z)SVG", R"SVG(<text x="12" y="17" text-anchor="middle" font-size="14" fill="#f9e7b0" stroke="none">z</text>)SVG"},
    {R"SVG(calc:logic)SVG", R"SVG(<path d="M5 11 9 5l4 6M11 13l4 6 4-6"/>)SVG"},
    {R"SVG(calc:xor)SVG", R"SVG(<path d="M5 4l7 12 7-12M5 20h14"/>)SVG"},
    {R"SVG(calc:ent)SVG", R"SVG(<circle cx="12" cy="12" r="10"/><path d="M10 9a2 2 0 1 0 4 0 2 2 0 0 0-4 0M8 18c0-3 2-5 4-5s4 2 4 5"/>)SVG"},
    {R"SVG(plus)SVG", R"SVG(<path d="M12 5v14M5 12h14"/>)SVG"},
    {R"SVG(calc:cmp)SVG", R"SVG(<path d="M9 6 4 12l5 6M15 6l5 6-5 6"/>)SVG"},
    {R"SVG(calc:and)SVG", R"SVG(<path d="M5 19 12 5l7 14"/>)SVG"},
    {R"SVG(calc:or)SVG", R"SVG(<path d="M5 5l7 14 7-14"/>)SVG"},
    {R"SVG(calc:not)SVG", R"SVG(<path d="M4 9h16v7"/>)SVG"},
    {R"SVG(calc:hurt)SVG", R"SVG(<path d="M12 3l2 5 5 1-4 4 1 6-4-3-4 3 1-6-4-4 5-1z"/>)SVG"},
    {R"SVG(calc:st)SVG", R"SVG(<path d="M5 12a7 7 0 0 1 12-5M17 3v4h-4M19 12a7 7 0 0 1-12 5M7 21v-4h4"/>)SVG"},
    {R"SVG(calc:const)SVG", R"SVG(<text x="12" y="16" text-anchor="middle" font-size="11" fill="#f9e7b0" stroke="none">123</text>)SVG"},
    {R"SVG(calc:pattr)SVG", R"SVG(<path d="M9 5a3 3 0 1 0 6 0 3 3 0 0 0-6 0M5 21c0-4 3-7 7-7s7 3 7 7"/>)SVG"},
    {R"SVG(calc:enemy)SVG", R"SVG(<path d="M9 5a3 3 0 1 0 6 0 3 3 0 0 0-6 0M5 21c0-4 3-7 7-7s7 3 7 7M8 3.500 9 6M16 3.500 15 6"/>)SVG"},
    {R"SVG(calc:eattr)SVG", R"SVG(<path d="M9 4a2.500 2.500 0 1 0 5 0 2.500 2.500 0 0 0-5 0M3 19c0-3 2-5 5.500-5M14 11h7M14 15h7M14 19h4"/>)SVG"},
    {R"SVG(calc:bin)SVG", R"SVG(<path d="M6 5v6M3 8h6M14 8h6M5 15l5 5M10 15l-5 5M14 17h6M14 20h6"/>)SVG"},
    {R"SVG(calc:var)SVG", R"SVG(<rect x="3" y="6" width="18" height="12" rx="2"/><path d="M9 10l6 4M15 10l-6 4"/>)SVG"},
    {R"SVG(calc:nen)SVG", R"SVG(<circle cx="12" cy="12" r="9" stroke-dasharray="3 3"/><circle cx="9" cy="10" r="1.500"/><circle cx="15" cy="10" r="1.500"/><circle cx="12" cy="15" r="1.500"/>)SVG"},
    {R"SVG(calc:npr)SVG", R"SVG(<circle cx="12" cy="12" r="9" stroke-dasharray="3 3"/><path d="M8 16l8-8M12 8h4v4"/>)SVG"},
    {R"SVG(calc:coord)SVG", R"SVG(<path d="M5 19V5M5 19h14M5 19l8-8"/>)SVG"},
    {R"SVG(calc:epos)SVG", R"SVG(<path d="M12 21s7-6 7-11a7 7 0 0 0-14 0c0 5 7 11 7 11z"/><circle cx="12" cy="10" r="2"/>)SVG"},
    {R"SVG(calc:vop)SVG", R"SVG(<path d="M3 19 12 5M12 5v5M12 5H7M13 19h8M18 16l3 3-3 3"/>)SVG"},
    {R"SVG(calc:selfent)SVG", R"SVG(<circle cx="12" cy="12" r="10"/><path d="M10 9a2 2 0 1 0 4 0 2 2 0 0 0-4 0M8 18c0-3 2-5 4-5s4 2 4 5"/>)SVG"},
    {R"SVG(calc:nearest)SVG", R"SVG(<circle cx="12" cy="12" r="6"/><circle cx="12" cy="12" r="1.500"/><path d="M12 2v4M12 18v4M2 12h4M18 12h4"/>)SVG"},
    {R"SVG(cmp:<)SVG", R"SVG(<path d="M16 6 8 12l8 6"/>)SVG"},
    {R"SVG(cmp:≤)SVG", R"SVG(<path d="M16 5 8 11l8 6M8 20h8"/>)SVG"},
    {R"SVG(cmp:=)SVG", R"SVG(<path d="M6 9h12M6 15h12"/>)SVG"},
    {R"SVG(cmp:≥)SVG", R"SVG(<path d="M8 5l8 6-8 6M8 20h8"/>)SVG"},
    {R"SVG(cmp:>)SVG", R"SVG(<path d="M8 6l8 6-8 6"/>)SVG"},
    {R"SVG(cmp:≠)SVG", R"SVG(<path d="M6 9h12M6 15h12M9 19l6-14"/>)SVG"},
    {R"SVG(op:＋)SVG", R"SVG(<path d="M12 5v14M5 12h14"/>)SVG"},
    {R"SVG(op:－)SVG", R"SVG(<path d="M5 12h14"/>)SVG"},
    {R"SVG(op:×)SVG", R"SVG(<path d="M6 6l12 12M18 6 6 18"/>)SVG"},
    {R"SVG(op:÷)SVG", R"SVG(<path d="M5 12h14M12 6h.01M12 18h.01"/>)SVG"},
    {R"SVG(attr:血量)SVG", R"SVG(<path d="M12 21s-8-5-8-11a4.500 4.500 0 0 1 8-2.500A4.500 4.500 0 0 1 20 10c0 6-8 11-8 11z"/>)SVG"},
    {R"SVG(attr:最大血量)SVG", R"SVG(<path d="M12 21s-8-5-8-11a4.500 4.500 0 0 1 8-2.500A4.500 4.500 0 0 1 20 10c0 6-8 11-8 11zM7 2h10"/>)SVG"},
    {R"SVG(attr:魔力)SVG", R"SVG(<path d="M12 3l2 6 6 3-6 3-2 6-2-6-6-3 6-3z"/>)SVG"},
    {R"SVG(attr:攻擊力)SVG", R"SVG(<path d="M5 19 17 7M14 4l6-1-1 6M4 20l3-3M7 14l3 3"/>)SVG"},
    {R"SVG(attr:防禦力)SVG", R"SVG(<path d="M12 3l8 3v6c0 5-3.500 8-8 9-4.500-1-8-4-8-9V6z"/>)SVG"},
    {R"SVG(attr:移動速度)SVG", R"SVG(<path d="M5 6l6 6-6 6M12 6l6 6-6 6"/>)SVG"},
    {R"SVG(st:施加)SVG", R"SVG(<path d="M12 4v10M8 10l4 4 4-4M5 19h14"/>)SVG"},
    {R"SVG(st:解除)SVG", R"SVG(<path d="M12 20V10M8 14l4-4 4 4M5 5h14"/>)SVG"},
    {R"SVG(mana:wu_dao)SVG", R"SVG(<path d="M5 19 19 5M14 5h5v5M19 19 5 5M5 10V5h5"/>)SVG"},
    {R"SVG(mana:xian_dao)SVG", R"SVG(<path d="M3 19h18M5.500 19 10 9l3 6 2-3 3.500 7"/><circle cx="17" cy="6" r="2"/>)SVG"},
    {R"SVG(mana:fa_dao)SVG", R"SVG(<path d="M12 3a9 9 0 1 0 0 18 4.500 4.500 0 0 1 0-9 4.500 4.500 0 0 0 0-9z"/>)SVG"},
    {R"SVG(mana:yi_dao)SVG", R"SVG(<path d="M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12z"/><circle cx="12" cy="12" r="3"/>)SVG"},
    {R"SVG(mana:hun_dao)SVG", R"SVG(<path d="M6 20V10a6 6 0 0 1 12 0v10l-3-2-3 2-3-2zM10 11h.01M14 11h.01"/>)SVG"},
    {R"SVG(mana:gui_dao)SVG", R"SVG(<path d="M12 12a1.500 1.500 0 1 1 3 0 4 4 0 1 1-8 0 6.500 6.500 0 1 1 13 0"/>)SVG"},
    {R"SVG(mana:mo_fa)SVG", R"SVG(<path d="M4 20 14 10M14 3v4M12 5h4M19 10v3M17.500 11.500h3M6 6v2M5 7h2"/>)SVG"},
    {R"SVG(mana:yao_li)SVG", R"SVG(<path d="M4 5l4 4h8l4-4v9a8 8 0 0 1-16 0zM9 14h.01M15 14h.01"/>)SVG"},
    {R"SVG(mana:ao_shu)SVG", R"SVG(<path d="M12 3l8 14H4zM12 21 4 7h16z"/>)SVG"},
    {R"SVG(mana:shen_sheng)SVG", R"SVG(<path d="M12 7v14M7 11h10"/><ellipse cx="12" cy="4" rx="4" ry="1.500"/>)SVG"},
    {R"SVG(mana:yuan_neng)SVG", R"SVG(<path d="M12 3l7 6-7 12L5 9zM5 9h14M12 3 9 9l3 12 3-12"/>)SVG"},
    {R"SVG(mana:xing_neng)SVG", R"SVG(<path d="M12 3l2.700 5.600 6.100.9-4.400 4.300 1 6.100L12 17l-5.400 2.900 1-6.100L3.200 9.500l6.100-.9z"/>)SVG"},
    {R"SVG(mana:ji_neng)SVG", R"SVG(<path d="M12 3l9 4-9 4-9-4zM3 12l9 4 9-4M3 17l9 4 9-4"/>)SVG"},
    {R"SVG(mana:zhi_ye)SVG", R"SVG(<path d="M12 3l8 3v6c0 5-3.500 8-8 9-4.500-1-8-4-8-9V6z"/>)SVG"},
    {R"SVG(mana:chao_neng)SVG", R"SVG(<path d="M13 3 5 14h6l-1 7 8-11h-6z"/>)SVG"},
    {R"SVG(mana:shen_li)SVG", R"SVG(<circle cx="12" cy="12" r="4"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M5 5l2 2M17 17l2 2M19 5l-2 2M7 17l-2 2"/>)SVG"},
    {R"SVG(mana:gai_nian)SVG", R"SVG(<path d="M3 12c3-6 6-6 9 0s6 6 9 0c-3-6-6-6-9 0s-6 6-9 0z"/>)SVG"},
    {R"SVG(mana:xun_neng)SVG", R"SVG(<circle cx="12" cy="12" r="9"/><path d="M15.500 8.500 13.500 13.500 8.500 15.500 10.500 10.500z"/>)SVG"},
    {R"SVG(emb:If)SVG", R"SVG(<path d="M12 21v-8M12 13 6 6.5M12 13l6-6.5M6 6.5h4M6 6.5v4M18 6.5h-4M18 6.5v4"/>)SVG"},
    {R"SVG(emb:Repeat)SVG", R"SVG(<path d="M19.5 12a7.5 7.5 0 1 1-2.6-5.7M19.5 4v4.2h-4.2"/>)SVG"},
    {R"SVG(emb:Branch)SVG", R"SVG(<path d="M12 20 4.5 7M12 20V4M12 20l7.5-13"/><circle cx="4.5" cy="7" r="1.4"/><circle cx="12" cy="4" r="1.4"/><circle cx="19.5" cy="7" r="1.4"/>)SVG"},
    {R"SVG(emb:Execute)SVG", R"SVG(<path d="M12 3c.8 4 5.5 5.3 5.5 10.2a5.5 5.5 0 0 1-11 0c0-2.2 1-3.4 2.2-4.6.1 2 .9 3 2 3.4.4-3.2-.2-5.4 1.3-9z"/>)SVG"},
    {R"SVG(emb:Choice)SVG", R"SVG(<path d="M7 3.5l11 7.5-5.3 1.3 3 5.7-2.4 1.2-3-5.7-3.3 3.8z"/>)SVG"},
    {R"SVG(emb:Energy)SVG", R"SVG(<path d="M13.5 2.5 5.5 13.5h5.5l-1 8 8.500-11.500H13z"/>)SVG"},
    {R"SVG(emb:Define)SVG", R"SVG(<path d="M5 4.5h11a3 3 0 0 1 3 3V20H8a3 3 0 0 1-3-3zM8 20a3 3 0 0 1-3-3M9 9h6M9 12.500h6"/>)SVG"},
    {R"SVG(emb:Require)SVG", R"SVG(<path d="M7.5 11V8a4.5 4.5 0 0 1 9 0v3M5 11h14v10H5zM12 15v3.2"/>)SVG"},
};

// ───────────────────────────── 線條描邊（含虛線、圓端點） ─────────────────────────────
using Poly = std::vector<V2>;
static float distSeg(float px, float py, V2 a, V2 b) {
    float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy; float t = l2 > 0 ? ((px - a.x) * dx + (py - a.y) * dy) / l2 : 0; t = clamp01(t);
    return std::hypot(px - (a.x + dx * t), py - (a.y + dy * t));
}
static std::vector<Poly> dashPolys(const std::vector<Poly>& in, float on, float off) {
    std::vector<Poly> out;
    for (const Poly& p : in) {
        float acc = 0; bool draw = true; Poly cur; if (!p.empty()) cur.push_back(p[0]);
        for (size_t i = 1; i < p.size(); i++) {
            V2 a = p[i - 1], b = p[i]; float L = std::hypot(b.x - a.x, b.y - a.y), pos = 0;
            while (pos < L) {
                float lim = draw ? on : off, step = std::min(lim - acc, L - pos); pos += step; acc += step;
                V2 q = { a.x + (b.x - a.x) * pos / std::max(L, 1e-6f), a.y + (b.y - a.y) * pos / std::max(L, 1e-6f) };
                if (draw) cur.push_back(q);
                if (acc >= lim - 1e-4f) { acc = 0; if (draw) { out.push_back(cur); cur.clear(); } draw = !draw; if (draw) cur.push_back(q); }
            }
        }
        if (draw && cur.size() > 1) out.push_back(cur);
    }
    return out;
}
static void strokePolys(Img& im, const std::vector<Poly>& polys, float w, Col c) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (auto& p : polys) for (auto& q : p) { x0 = std::min(x0, q.x); y0 = std::min(y0, q.y); x1 = std::max(x1, q.x); y1 = std::max(y1, q.y); }
    if (x0 > x1) return;
    float m = w / 2 + 2; int bx = (int)std::floor(x0 - m), by = (int)std::floor(y0 - m), bw = (int)std::ceil(x1 + m) - bx + 1, bh = (int)std::ceil(y1 + m) - by + 1;
    std::vector<float> mask((size_t)bw * bh, 0.f);
    for (auto& p : polys) {
        size_t n = p.size(); if (!n) continue;
        for (size_t i = 0; i < std::max<size_t>(n - 1, 1); i++) {
            V2 a = p[i], b = n > 1 ? p[i + 1] : p[i];
            int sx0 = (int)std::floor(std::min(a.x, b.x) - m) - bx, sx1 = (int)std::ceil(std::max(a.x, b.x) + m) - bx, sy0 = (int)std::floor(std::min(a.y, b.y) - m) - by, sy1 = (int)std::ceil(std::max(a.y, b.y) + m) - by;
            for (int y = std::max(sy0, 0); y <= std::min(sy1, bh - 1); y++) for (int x = std::max(sx0, 0); x <= std::min(sx1, bw - 1); x++) {
                float d = distSeg(bx + x + .5f, by + y + .5f, a, b), cv = clamp01(w / 2 + .5f - d); float& mk = mask[(size_t)y * bw + x]; if (cv > mk) mk = cv;
            }
        }
    }
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) { float cv = mask[(size_t)y * bw + x]; if (cv > 0) im.blend(bx + x, by + y, c, cv); }
}
static void fillPolys(Img& im, const std::vector<Poly>& polys, Col c) {   // 偶奇規則，4x4 超取樣
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (auto& p : polys) for (auto& q : p) { x0 = std::min(x0, q.x); y0 = std::min(y0, q.y); x1 = std::max(x1, q.x); y1 = std::max(y1, q.y); }
    for (int y = (int)std::floor(y0); y <= (int)std::ceil(y1); y++) for (int x = (int)std::floor(x0); x <= (int)std::ceil(x1); x++) {
        int hit = 0;
        for (int sy = 0; sy < 4; sy++) for (int sx = 0; sx < 4; sx++) {
            float px = x + (sx + .5f) / 4, py = y + (sy + .5f) / 4; int cross = 0;
            for (auto& p : polys) for (size_t i = 0; i < p.size(); i++) {
                V2 a = p[i], b = p[(i + 1) % p.size()];
                if ((a.y > py) != (b.y > py) && px < (b.x - a.x) * (py - a.y) / (b.y - a.y) + a.x) cross ^= 1;
            }
            hit += cross;
        }
        if (hit) im.blend(x, y, c, hit / 16.f);
    }
}

// ───────────────────────────── 點陣數字（3x5） ─────────────────────────────
static const char* DIGITS[10] = { "111101101101111", "010110010010111", "111001111100111", "111001111001111", "101101111001001", "111100111001111", "111100111101111", "111001001001001", "111101111101111", "111101111001111" };
static float textWidth(const std::string& s, float h) { return s.empty() ? 0 : (s.size() * 4 - 1) * (h / 5.f); }
static void drawDigits(Img& im, const std::string& s, float x, float y, float h, Col c) {
    float u = h / 5.f; float cx = x;
    for (char ch : s) {
        if (ch >= '0' && ch <= '9') {
            const char* g = DIGITS[ch - '0'];
            for (int r = 0; r < 5; r++) for (int k = 0; k < 3; k++) if (g[r * 3 + k] == '1') {
                float px = cx + k * u, py = y + r * u;
                fillSD(im, px - 1, py - 1, px + u + 1, py + u + 1, [=](float a, float b) { return sdRR(a, b, px + u / 2, py + u / 2, u / 2, u / 2, u * .25f); }, solid(c));
            }
        } else if (ch == '%') { fillSD(im, cx, y, cx + 3 * u, y + h, [=](float a, float b) { return sdCircle(a, b, cx + 1.5f * u, y + 2.5f * u, 1.1f * u); }, solid(c)); }
        cx += 4 * u;
    }
}

// ───────────────────────────── SVG 路徑解析與圖示繪製 ─────────────────────────────
static std::map<std::string, std::string>& iconTable() { static std::map<std::string, std::string> t; return t; }
struct SvgShape { std::vector<Poly> polys; bool fill = false; Col fillCol{ 1, 1, 1, 1 }; bool hasFillCol = false; float dash[2] = { 0, 0 }; bool isText = false; std::string text; float tx = 0, ty = 0, fs = 12; std::string anchor; };

static void arcTo(Poly& out, V2 p0, float rx, float ry, float phiDeg, bool large, bool sweep, V2 p1) {
    if (rx == 0 || ry == 0 || (p0.x == p1.x && p0.y == p1.y)) { out.push_back(p1); return; }
    rx = std::fabs(rx); ry = std::fabs(ry); float phi = phiDeg * (float)M_PI / 180.f, cp = std::cos(phi), sp = std::sin(phi);
    float dx = (p0.x - p1.x) / 2, dy = (p0.y - p1.y) / 2, x1p = cp * dx + sp * dy, y1p = -sp * dx + cp * dy;
    float lam = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry); if (lam > 1) { float s = std::sqrt(lam); rx *= s; ry *= s; }
    float num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p, den = rx * rx * y1p * y1p + ry * ry * x1p * x1p;
    float co = std::sqrt(std::max(0.f, num / std::max(den, 1e-9f))); if (large == sweep) co = -co;
    float cxp = co * rx * y1p / ry, cyp = -co * ry * x1p / rx, cx = cp * cxp - sp * cyp + (p0.x + p1.x) / 2, cy = sp * cxp + cp * cyp + (p0.y + p1.y) / 2;
    auto ang = [](float ux, float uy, float vx, float vy) { float a = std::atan2(ux * vy - uy * vx, ux * vx + uy * vy); return a; };
    float th1 = ang(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry), dth = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry);
    if (!sweep && dth > 0) dth -= 2 * (float)M_PI; else if (sweep && dth < 0) dth += 2 * (float)M_PI;
    int n = std::max(6, (int)std::ceil(std::fabs(dth) / ((float)M_PI / 16)));
    for (int i = 1; i <= n; i++) { float t = th1 + dth * i / n; float ex = rx * std::cos(t), ey = ry * std::sin(t); out.push_back({ cp * ex - sp * ey + cx, sp * ex + cp * ey + cy }); }
}
static std::vector<Poly> parsePathD(const std::string& d) {
    std::vector<Poly> res; Poly cur; V2 pt{ 0, 0 }, start{ 0, 0 }, lastC{ 0, 0 }; char cmd = 0, prev = 0; size_t i = 0, n = d.size();
    auto skip = [&]() { while (i < n && (d[i] == ' ' || d[i] == ',' || d[i] == '\n' || d[i] == '\t')) i++; };
    auto isNum = [&]() { skip(); return i < n && (std::isdigit((unsigned char)d[i]) || d[i] == '-' || d[i] == '+' || d[i] == '.'); };
    auto num = [&]() { skip(); char* e; double v = std::strtod(d.c_str() + i, &e); i = e - d.c_str(); return (float)v; };
    auto flag = [&]() { skip(); float v = d[i] == '1' ? 1.f : 0.f; i++; return v != 0; };
    auto flush = [&]() { if (cur.size() > 0) res.push_back(cur); cur.clear(); };
    while (true) {
        skip(); if (i >= n) break;
        if (std::isalpha((unsigned char)d[i])) { cmd = d[i++]; } else if (cmd == 'M') cmd = 'L'; else if (cmd == 'm') cmd = 'l';
        bool rel = std::islower((unsigned char)cmd); char C = (char)std::toupper((unsigned char)cmd);
        if (C == 'Z') { if (!cur.empty()) { cur.push_back(start); } flush(); pt = start; prev = 'Z'; continue; }
        if (!isNum()) { if (i >= n) break; continue; }
        auto P = [&](float x, float y) { return V2{ rel ? pt.x + x : x, rel ? pt.y + y : y }; };
        if (C == 'M') { float x = num(), y = num(); flush(); pt = P(x, y); start = pt; cur.push_back(pt); }
        else if (C == 'L') { float x = num(), y = num(); pt = P(x, y); cur.push_back(pt); }
        else if (C == 'H') { float x = num(); pt.x = rel ? pt.x + x : x; cur.push_back(pt); }
        else if (C == 'V') { float y = num(); pt.y = rel ? pt.y + y : y; cur.push_back(pt); }
        else if (C == 'C' || C == 'S' || C == 'Q' || C == 'T') {
            V2 c1, c2, e; bool cubic = (C == 'C' || C == 'S');
            if (C == 'C') { float a = num(), b = num(), c = num(), dd = num(), x = num(), y = num(); c1 = P(a, b); c2 = P(c, dd); e = P(x, y); }
            else if (C == 'S') { float c = num(), dd = num(), x = num(), y = num(); c1 = (prev == 'C' || prev == 'S') ? V2{ 2 * pt.x - lastC.x, 2 * pt.y - lastC.y } : pt; c2 = P(c, dd); e = P(x, y); }
            else if (C == 'Q') { float a = num(), b = num(), x = num(), y = num(); c1 = P(a, b); e = P(x, y); c2 = c1; }
            else { float x = num(), y = num(); c1 = (prev == 'Q' || prev == 'T') ? V2{ 2 * pt.x - lastC.x, 2 * pt.y - lastC.y } : pt; e = P(x, y); c2 = c1; }
            for (int s = 1; s <= 16; s++) {
                float t = s / 16.f, u = 1 - t; V2 q;
                if (cubic) q = { u * u * u * pt.x + 3 * u * u * t * c1.x + 3 * u * t * t * c2.x + t * t * t * e.x, u * u * u * pt.y + 3 * u * u * t * c1.y + 3 * u * t * t * c2.y + t * t * t * e.y };
                else q = { u * u * pt.x + 2 * u * t * c1.x + t * t * e.x, u * u * pt.y + 2 * u * t * c1.y + t * t * e.y };
                cur.push_back(q);
            }
            lastC = (C == 'C' || C == 'S') ? c2 : c1; pt = e;
        }
        else if (C == 'A') { float rx = num(), ry = num(), rot = num(); bool la = flag(), sw = flag(); float x = num(), y = num(); V2 e = P(x, y); arcTo(cur, pt, rx, ry, rot, la, sw, e); pt = e; }
        else { i++; }
        prev = C;
    }
    flush(); return res;
}
static std::string attrOf(const std::string& tag, const char* name) {
    std::string key = std::string(name) + "=\""; size_t p = 0;
    while ((p = tag.find(key, p)) != std::string::npos) { if (p == 0 || tag[p - 1] == ' ') { size_t e = tag.find('"', p + key.size()); return tag.substr(p + key.size(), e - p - key.size()); } p++; }
    return "";
}
static std::vector<SvgShape> parseSvg(const std::string& s) {
    std::vector<SvgShape> out; size_t i = 0;
    while ((i = s.find('<', i)) != std::string::npos) {
        size_t e = s.find('>', i); if (e == std::string::npos) break; std::string tag = s.substr(i + 1, e - i - 1); i = e + 1;
        SvgShape sh; std::string nm = tag.substr(0, tag.find_first_of(" /"));
        auto f = [&](const char* a, float dv = 0) { std::string v = attrOf(tag, a); return v.empty() ? dv : (float)atof(v.c_str()); };
        std::string da = attrOf(tag, "stroke-dasharray"); if (!da.empty()) sscanf(da.c_str(), "%f %f", &sh.dash[0], &sh.dash[1]);
        std::string fl = attrOf(tag, "fill"); if (!fl.empty() && fl != "none") { sh.fill = true; if (fl[0] == '#') { sh.fillCol = hex((uint32_t)strtoul(fl.c_str() + 1, nullptr, 16)); sh.hasFillCol = true; } }
        if (nm == "path") sh.polys = parsePathD(attrOf(tag, "d"));
        else if (nm == "circle" || nm == "ellipse") {
            float cx = f("cx"), cy = f("cy"), rx = nm == "circle" ? f("r") : f("rx"), ry = nm == "circle" ? f("r") : f("ry"); Poly p;
            for (int k = 0; k <= 48; k++) { float t = k / 48.f * 2 * (float)M_PI; p.push_back({ cx + rx * std::cos(t), cy + ry * std::sin(t) }); } sh.polys.push_back(p);
        } else if (nm == "rect") {
            float x = f("x"), y = f("y"), w = f("width"), h = f("height"), r = std::min(f("rx"), std::min(w, h) / 2); Poly p;
            auto arc = [&](float cx, float cy, float a0) { for (int k = 0; k <= 6; k++) { float t = a0 + k * (float)M_PI / 12; p.push_back({ cx + r * std::cos(t), cy + r * std::sin(t) }); } };
            arc(x + w - r, y + r, -(float)M_PI / 2); arc(x + w - r, y + h - r, 0); arc(x + r, y + h - r, (float)M_PI / 2); arc(x + r, y + r, (float)M_PI); p.push_back(p.front()); sh.polys.push_back(p);
        } else if (nm == "text") {
            size_t te = s.find("</text>", i); sh.isText = true; sh.text = s.substr(i, te - i); i = te + 7; sh.tx = f("x"); sh.ty = f("y"); sh.fs = f("font-size", 12); sh.anchor = attrOf(tag, "text-anchor");
        } else continue;
        out.push_back(sh);
    }
    return out;
}
static void drawSvg(Img& im, const std::string& svg, float cx, float cy, float size, Col col, float sw) {
    float sc = size / 24.f, ox = cx - size / 2, oy = cy - size / 2;
    for (SvgShape& sh : parseSvg(svg)) {
        if (sh.isText) { float h = sh.fs * sc * .72f; float w = textWidth(sh.text, h); float x = ox + sh.tx * sc - (sh.anchor == "middle" ? w / 2 : 0); drawDigits(im, sh.text, x, oy + sh.ty * sc - h, h, col); continue; }
        std::vector<Poly> ps = sh.polys; for (auto& p : ps) for (auto& q : p) { q.x = ox + q.x * sc; q.y = oy + q.y * sc; }
        if (sh.fill) fillPolys(im, ps, sh.hasFillCol ? withA(sh.fillCol, col.a) : col);
        if (sh.dash[0] > 0) ps = dashPolys(ps, sh.dash[0] * sc, std::max(.1f, sh.dash[1]) * sc);
        strokePolys(im, ps, sw * sc, col);
    }
}
static bool drawIcon(Img& im, const std::string& key, float cx, float cy, float size, Col col, float sw = 1.7f) {
    auto it = iconTable().find(key); if (it == iconTable().end()) return false; drawSvg(im, it->second, cx, cy, size, col, sw); return true;
}

// ───────────────────────────── 規則：運算式型別推導（移植自原型 typeOf / accepts / typeProblems） ─────────────────────────────
struct Expr; using EP = std::shared_ptr<Expr>;
struct Expr { std::string k, op, name, c, what; double v = 0, r = 0; int i = 0; EP a, b, e, s, x, y, z; };
static EP mk(const std::string& k) { auto p = std::make_shared<Expr>(); p->k = k; return p; }
static EP cst(double v) { auto p = mk("const"); p->v = v; return p; }
static EP selfEnt() { return mk("selfent"); }
static EP nearestEnt(int i, double r) { auto p = mk("nearest"); p->i = i; p->r = r; return p; }
static EP attrOfE(EP e, const std::string& n) { auto p = mk("attr"); p->e = e; p->name = n; return p; }
static EP binE(const std::string& op, EP a, EP b) { auto p = mk("bin"); p->op = op; p->a = a; p->b = b; return p; }
static EP cmpE(EP a, const std::string& op, EP b) { auto p = mk("cmp"); p->op = op; p->a = a; p->b = b; return p; }
static EP distE(EP a, EP b) { auto p = mk("dist"); p->a = a; p->b = b; return p; }
static EP coordE(EP x, EP y, EP z) { auto p = mk("coord"); p->x = x; p->y = y; p->z = z; return p; }
static EP nearE(const std::string& what, double r) { auto p = mk("near"); p->what = what; p->r = r; return p; }

static char asVal(char t) { return t == 'b' ? 'n' : t == 'e' ? 'v' : t; }
static char typeOf(const Expr* x) {
    if (!x) return 0;
    const std::string& k = x->k;
    if (k == "cmp" || k == "and" || k == "or" || k == "xor" || k == "not" || k == "hurt" || k == "st" || k == "txt") return 'b';
    if (k == "attr") return (x->name == "位置" || x->name == "面向") ? 'v' : 'n';
    if (k == "const" || k == "var" || k == "near" || k == "dist" || k == "comp") return 'n';
    if (k == "coord" || k == "epos" || k == "vop") return 'v';
    if (k == "selfent" || k == "nearest") return 'e';
    if (k == "bin") {
        char a = asVal(typeOf(x->a.get())), b = asVal(typeOf(x->b.get())); const std::string& o = x->op; bool pm = (o == "＋" || o == "－");
        if (a && b) {
            if (a == 'n' && b == 'n') return 'n';
            if (a == 'v' && b == 'v') return pm ? 'v' : 'x';
            if (a == 'v' && b == 'n') return (o == "×" || o == "÷") ? 'v' : 'x';
            if (a == 'n' && b == 'v') return o == "×" ? 'v' : 'x';
        }
        if (a == 'v' || b == 'v') return ((a == 'v' && !b && pm) || (b == 'v' && !a && pm)) ? 'v' : ((o == "×" && (a == 'v' || b == 'v')) ? 'v' : 0);
        if (a == 'n' && !b) return pm ? 'n' : 0;
        if (b == 'n' && !a) return pm ? 'n' : 0;
        return 0;
    }
    return 0;
}
static bool accepts(char slot, char t) {
    if (!t) return true;
    const char* acc = slot == 'b' ? "bnm" : slot == 'n' ? "nbm" : slot == 'v' ? "vem" : slot == 'e' ? "e" : slot == 'm' ? "nbvem" : "";
    return std::strchr(acc, t) != nullptr;
}
static const char* TYN(char t) { switch (t) { case 'b': return "條件"; case 'n': return "數值"; case 'v': return "座標"; case 'e': return "實體"; default: return "數值／座標"; } }
static std::string exprText(const Expr* x) {
    if (!x) return "？";
    auto t = [](const EP& p) { return exprText(p.get()); }; const std::string& k = x->k;
    if (k == "cmp") return t(x->a) + " " + x->op + " " + t(x->b);
    if (k == "const") { char b[32]; snprintf(b, sizeof b, "%g", x->v); return b; }
    if (k == "attr") return t(x->e) + "的" + x->name;
    if (k == "selfent") return "自己";
    if (k == "nearest") return "第 " + std::to_string(x->i + 1) + " 近的敵人";
    if (k == "bin") return "（" + t(x->a) + " " + x->op + " " + t(x->b) + "）";
    if (k == "dist") return "距離（" + t(x->a) + ", " + t(x->b) + "）";
    if (k == "near") return "附近" + x->what + "數量";
    if (k == "coord") return "座標（" + t(x->x) + ", " + t(x->y) + ", " + t(x->z) + "）";
    return k;
}
static std::vector<std::pair<const EP*, char>> slotsOf(const Expr* x) {
    std::vector<std::pair<const EP*, char>> v; const std::string& k = x->k;
    if (k == "cmp" || k == "bin") { v.push_back({ &x->a, 'm' }); v.push_back({ &x->b, 'm' }); }
    else if (k == "and" || k == "or" || k == "xor") { v.push_back({ &x->a, 'b' }); v.push_back({ &x->b, 'b' }); }
    else if (k == "not") v.push_back({ &x->a, 'b' });
    else if (k == "coord") { v.push_back({ &x->x, 'n' }); v.push_back({ &x->y, 'n' }); v.push_back({ &x->z, 'n' }); }
    else if (k == "dist" || k == "vop") { v.push_back({ &x->a, 'v' }); v.push_back({ &x->b, 'v' }); }
    else if (k == "comp") v.push_back({ &x->s, 'v' });
    else if (k == "attr") v.push_back({ &x->e, 'e' });
    return v;
}
static void typeProblems(const Expr* x, char slot, std::vector<std::string>& out) {
    if (!x) return;
    char t = typeOf(x);
    if (t == 'x') out.push_back("四則運算 " + exprText(x) + " 的組合不合理");
    else if (t && !accepts(slot, t)) out.push_back("「" + exprText(x) + "」算出的是" + TYN(t) + "，這格要放" + TYN(slot));
    if (x->k == "cmp") {
        char a = asVal(typeOf(x->a.get())), b = asVal(typeOf(x->b.get()));
        if (a && b && a != b) out.push_back("比較的兩邊型別不同：" + exprText(x));
        else if (a == 'v' && x->op != "=" && x->op != "≠") out.push_back("座標只能比「＝」「≠」：" + exprText(x));
    }
    for (auto& s : slotsOf(x)) typeProblems(s.first->get(), s.second, out);
}

// ───────────────────────────── 規則：節點、排版（移植自原型 computeLayout） ─────────────────────────────
static const float NODE_MIN_W = 200, HG = 88, VG = 40, PORTX = 34, MAINX = 46, SOCK_TOP = 46, SOCK_STEP = 38, SOCK_D = 30;
struct Action { std::string icon, opt; std::vector<std::pair<std::string, int>> mods; };
struct Node {
    int id = 0; std::string kind;                 // Energy / Require / If / Execute
    std::map<std::string, int> ports;
    std::string mana, trigger; EP expr; std::vector<Action> actions;
    float x = 0, y = 0, w = 0, h = 0;
};
static std::vector<std::string> portsOf(const Node& n) {
    if (n.kind == "Energy") return { "Out", "Gate" };
    if (n.kind == "If") return { "Then", "Else", "After" };
    if (n.kind == "Execute") return { "After" };
    return {};
}
static bool isMain(const std::string& p) { return p == "Out" || p == "After"; }
static std::vector<std::string> detailPorts(const Node& n) { std::vector<std::string> r; for (auto& p : portsOf(n)) if (!isMain(p)) r.push_back(p); return r; }
static float rowCenter(const Node& n, const std::string& p) { auto d = detailPorts(n); int di = (int)(std::find(d.begin(), d.end(), p) - d.begin()); return SOCK_TOP + di * SOCK_STEP + SOCK_D / 2; }
struct LayoutResult { float right, bottom; };
static void placeNode(std::map<int, Node>& N, std::vector<int>& seen, Node& n, float x, float y, LayoutResult& out) {
    seen.push_back(n.id); n.x = x; n.y = y; float right = x + n.w, bottom = y + n.h, cursor = y, cx = x + n.w + HG;
    for (auto& p : detailPorts(n)) {
        auto it = n.ports.find(p); if (it == n.ports.end()) continue; if (std::find(seen.begin(), seen.end(), it->second) != seen.end()) continue;
        Node& c = N[it->second]; float cy = std::max(y + rowCenter(n, p) - 18, cursor); LayoutResult r; placeNode(N, seen, c, cx, cy, r);
        cursor = r.bottom + VG * .6f; right = std::max(right, r.right); bottom = std::max(bottom, r.bottom);
    }
    for (auto& p : portsOf(n)) if (isMain(p)) {
        auto it = n.ports.find(p); if (it == n.ports.end() || std::find(seen.begin(), seen.end(), it->second) != seen.end()) break;
        Node& m = N[it->second]; LayoutResult r; placeNode(N, seen, m, x, bottom + VG, r); right = std::max(right, r.right); bottom = r.bottom; break;
    }
    out = { right, bottom };
}

// ───────────────────────────── 繪圖元件：Item（量尺寸＋繪製，像 UMG 的 Measure / Paint） ─────────────────────────────
struct Item { float w = 0, h = 0; std::function<void(Img&, float, float)> draw; };
static Col slotBorderCol(char t) { switch (t) { case 'b': return hex(0x4dffa0); case 'n': return hex(0xffe14d); case 'v': return hex(0xb58cff); case 'e': return hex(0xff7ac8); default: return hex(0xffb86a); } }
static Item rowOf(std::vector<Item> v, float gap = 4) {
    Item it; float w = 0, h = 0; for (auto& q : v) { w += q.w; h = std::max(h, q.h); } if (!v.empty()) w += gap * (v.size() - 1); it.w = w; it.h = h;
    it.draw = [v, gap, h](Img& im, float x, float y) { float cx = x; for (auto& q : v) { if (q.draw) q.draw(im, cx, y + (h - q.h) / 2); cx += q.w + gap; } }; return it;
}
static Item colOf(std::vector<Item> v, float gap = 4) {
    Item it; float w = 0, h = 0; for (auto& q : v) { w = std::max(w, q.w); h += q.h; } if (!v.empty()) h += gap * (v.size() - 1); it.w = w; it.h = h;
    it.draw = [v, gap](Img& im, float x, float y) { float cy = y; for (auto& q : v) { if (q.draw) q.draw(im, x, cy); cy += q.h + gap; } }; return it;
}
static Item boxOf(Item in, Col border, Col bg, float pad, float r, bool dashed = false) {
    Item it; it.w = in.w + pad * 2; it.h = in.h + pad * 2;
    it.draw = [=](Img& im, float x, float y) {
        float w = it.w, h = it.h; SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, r); };
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, solid(bg));
        if (dashed) { Poly p = { {x + r, y}, {x + w - r, y}, {x + w, y + r}, {x + w, y + h - r}, {x + w - r, y + h}, {x + r, y + h}, {x, y + h - r}, {x, y + r}, {x + r, y} }; strokePolys(im, dashPolys({ p }, 3, 3), 1.2f, border); }
        else fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.4f); }, solid(border));
        if (in.draw) in.draw(im, x + pad, y + pad);
    }; return it;
}
static Item badgeOf(const std::string& key, float d, int style = 0, Col tint = hex(0xffffff)) {
    Item it; it.w = d; it.h = d;
    it.draw = [=](Img& im, float x, float y) {
        float cx = x + d / 2, cy = y + d / 2, r = d / 2 - .5f;
        if (style == 0) goldCircle(im, cx, cy, r, 2.f, 0.f);
        else if (style == 1) circleBadge(im, cx, cy, r, { {0, hex(0xffb78a)}, {.75f, hex(0x7d1620)}, {1, hex(0x5a0e16)} }, hex(0xfff4dc), 2.f, hex(0xfff0d7, .5f), 4.f);
        else circleBadge(im, cx, cy, r, { {0, mix(tint, hex(0x25407f), .45f)}, {.8f, mix(tint, hex(0x0b1640), .72f)}, {1, hex(0x0b1640)} }, tint, 2.f, withA(tint, .5f), 3.5f);
        drawIcon(im, key, cx, cy, d * (style == 1 ? .6f : .62f), style == 1 ? hex(0xfff6e6) : style == 2 ? hex(0xfff8e0) : hex(0xf9e7b0), 1.7f);
    }; return it;
}
static Item numBoxOf(const std::string& s, float w = 34, float h = 20) {
    Item it; it.w = w; it.h = h;
    it.draw = [=](Img& im, float x, float y) {
        SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, 5); };
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, solid(rgbf(255, 255, 255, .1f)));
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.f); }, solid(rgbf(255, 255, 255, .22f)));
        float th = h * .5f; drawDigits(im, s, x + 7, y + (h - th) / 2, th, hex(0xe6e8ee));
    }; return it;
}
static Item barOf(float w, float h, Col c) { Item it; it.w = w; it.h = h; it.draw = [=](Img& im, float x, float y) { fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, h / 2); }, solid(c)); }; return it; }

static Item exprItem(const Expr* x, char slotT) {
    char t = typeOf(x), bt = (slotT == 'm' && x) ? asVal(t) : slotT; if (!bt || bt == 'x') bt = slotT;
    Col bc = slotBorderCol(bt), bg = withA(bc, .08f);
    if (!x) {
        if (slotT == 'n' || slotT == 'm') return boxOf(numBoxOf("", 34, 18), bc, bg, 2, 6, true);
        return boxOf(badgeOf("plus", 22, 0), bc, bg, 2, 6, true);
    }
    const std::string& k = x->k; std::vector<Item> r; float bd = 24;
    if (k == "cmp") { r = { exprItem(x->a.get(), 'm'), badgeOf("cmp:" + x->op, bd), exprItem(x->b.get(), 'm') }; }
    else if (k == "bin") { r = { exprItem(x->a.get(), 'm'), badgeOf("op:" + x->op, bd), exprItem(x->b.get(), 'm') }; }
    else if (k == "attr") { r = { exprItem(x->e.get(), 'e'), badgeOf("attr:" + x->name, bd) }; }
    else if (k == "selfent") r = { badgeOf("calc:selfent", bd) };
    else if (k == "nearest") r = { badgeOf("calc:nearest", bd), numBoxOf(std::to_string(x->i + 1), 30, 18), badgeOf("radius", bd), numBoxOf(std::to_string((int)x->r), 30, 18) };
    else if (k == "const") { char b[32]; snprintf(b, sizeof b, "%g", x->v); r = { numBoxOf(b, 44, 20) }; }
    else if (k == "dist") r = { exprItem(x->a.get(), 'v'), badgeOf("calc:dist", bd), exprItem(x->b.get(), 'v') };
    else if (k == "near") r = { badgeOf(x->what == "敵人" ? "calc:nen" : "calc:npr", bd), badgeOf("radius", bd), numBoxOf(std::to_string((int)x->r), 30, 18) };
    else if (k == "coord") r = { badgeOf("calc:coord", bd), exprItem(x->x.get(), 'n'), exprItem(x->y.get(), 'n'), exprItem(x->z.get(), 'n') };
    else r = { badgeOf("calc:" + k, bd) };
    return boxOf(rowOf(r, 4), bc, bg, 3, 7);
}

// ───────────────────────────── 節點內容（Execute 的動作＋修飾二維格子，移植自 layoutMods） ─────────────────────────────
static Col modColor(const std::string& id) {
    if (id.rfind("white_", 0) == 0) return hex(0xff4f9a);
    if (id.rfind("orange_", 0) == 0) return hex(0xff9a3c);
    if (id.rfind("blue_", 0) == 0) return hex(0x5a8dff);
    if (id.rfind("red_", 0) == 0 || id.rfind("attach_", 0) == 0) return hex(0xff5a5a);
    if (id.rfind("green_", 0) == 0) return hex(0x5fcf8f);
    if (id.rfind("purple_", 0) == 0) return hex(0xb07aff);
    return hex(0xffd84a);
}
static Item actionBarOf(const Action& a) {
    std::vector<Item> r = { badgeOf(a.icon, 34, 1) }; if (!a.opt.empty()) r.push_back(badgeOf(a.icon + ":" + a.opt, 26, 0));
    Item in = rowOf(r, 5); Item it; it.w = in.w + 10 + 26; it.h = in.h + 10; if (it.w < 118) it.w = 118;
    it.draw = [=](Img& im, float x, float y) {
        float w = it.w, h = it.h; SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, 8); };
        glowSD(im, x, y, x + w, y + h, sd, hex(0xff8a5a, .45f), 5.f, .45f);
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, linGrad(x, y, x + w, y, { {0, hex(0xb8372c)}, {.55f, hex(0xcf5a30)}, {1, hex(0xe58a30)} }));
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.6f); }, solid(hex(0xfff4dc)));
        in.draw(im, x + 5, y + 5);
    }; return it;
}
static Item modChipOf(const std::string& idopt, int num) {
    std::string id = idopt.substr(0, idopt.find(':')); Col c = modColor(id);
    std::vector<Item> r = { badgeOf("mod:" + id, 24, 2, c) }; if (idopt.find(':') != std::string::npos) r.push_back(badgeOf("mod:" + idopt, 20, 0));
    r.push_back(numBoxOf(std::to_string(num), 36, 20)); Item in = rowOf(r, 4);
    Item it; it.w = in.w + 7 + 17; it.h = in.h + 6;
    it.draw = [=](Img& im, float x, float y) {
        float w = it.w, h = it.h; SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, h / 2); };
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, linGrad(x, y, x + w, y, { {0, mix(c, hex(0x0a1432), .55f)}, {1, mix(c, hex(0x0a1432), .82f)} }));
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.3f); }, solid(withA(c, .8f)));
        in.draw(im, x + 4, y + 3);
    }; return it;
}
static Item actionBlockOf(const Action& a) {
    // 格子位置：動作在 (0,0)；修飾先填動作右邊三格，再換到下一列（每列最多 4 格）
    struct Cell { int x, y; Item it; }; std::vector<Cell> cells; cells.push_back({ 0, 0, actionBarOf(a) });
    for (size_t i = 0; i < a.mods.size(); i++) {
        int x, y; if ((int)i < 3) { x = (int)i + 1; y = 0; } else { int j = (int)i - 3; x = j % 4; y = 1 + j / 4; }
        cells.push_back({ x, y, modChipOf(a.mods[i].first, a.mods[i].second) });
    }
    int cols = 0, rows = 0; for (auto& c : cells) { cols = std::max(cols, c.x + 1); rows = std::max(rows, c.y + 1); }
    std::vector<float> cw(cols, 0), rh(rows, 0); for (auto& c : cells) { cw[c.x] = std::max(cw[c.x], c.it.w); rh[c.y] = std::max(rh[c.y], c.it.h); }
    const float G = 5; Item it; it.w = 0; it.h = 0; for (float v : cw) it.w += v; for (float v : rh) it.h += v; it.w += G * (cols - 1); it.h += G * (rows - 1);
    it.draw = [=](Img& im, float x, float y) {
        for (auto& c : cells) {
            float px = x, py = y; for (int i = 0; i < c.x; i++) px += cw[i] + G; for (int j = 0; j < c.y; j++) py += rh[j] + G;
            c.it.draw(im, px, py + (rh[c.y] - c.it.h) / 2);
        }
    }; return it;
}
static Item nodeContent(const Node& n) {
    if (n.kind == "Energy") return colOf({ rowOf({ badgeOf("mana:" + n.mana, 34, 0) }), barOf(150, 12, rgbf(255, 255, 255, .1f)) }, 8);
    if (n.kind == "Require") return exprItem(n.expr.get(), 'b');
    if (n.kind == "If") return rowOf({ badgeOf(n.trigger, 26, 0), exprItem(n.expr.get(), 'b') }, 6);
    std::vector<Item> bl; for (auto& a : n.actions) bl.push_back(actionBlockOf(a)); return colOf(bl, 6);
}
static void measureNode(Node& n) {
    Item c = nodeContent(n); n.w = std::max(NODE_MIN_W, c.w + 2 * 18 + 4); n.h = 36 + c.h + 2 * 8 + 14;
    int k = (int)detailPorts(n).size(); if (k) n.h = std::max(n.h, SOCK_TOP + k * SOCK_STEP + 8);
}

// ───────────────────────────── 節點、接孔、連線繪製 ─────────────────────────────
static uint32_t rngState = 12345u;
static float rnd() { rngState ^= rngState << 13; rngState ^= rngState >> 17; rngState ^= rngState << 5; return (rngState & 0xFFFFFF) / 16777216.f; }

static void drawNode(Img& im, const Node& n, float ox, float oy, const std::map<int, Node>& N) {
    float x = n.x + ox, y = n.y + oy, w = n.w, h = n.h;
    SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, 14); };
    glowSD(im, x, y, x + w, y + h, sd, rgbf(255, 105, 235, 1.f), 15.f, .85f);
    glowSD(im, x, y, x + w, y + h, [=](float px, float py) { return sd(px, py) - 2; }, rgbf(255, 235, 255, 1.f), 3.f, .55f);
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, linGrad(x, y, x, y + h, { {0, hex(0x2a3a70)}, {1, hex(0x141e4c)} }));
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 3.f); }, linGrad(x, y, x + w, y + h, GOLD));
    // 內框
    float ix = x + 10, iy = y + 34, iw = w - 20, ih = h - 34 - 12;
    SDF si = [=](float px, float py) { return sdRR(px, py, ix + iw / 2, iy + ih / 2, iw / 2, ih / 2, 9); };
    fillSD(im, ix - 1, iy - 1, ix + iw + 1, iy + ih + 1, si, solid(rgbf(8, 16, 44, .55f)));
    fillSD(im, ix - 1, iy - 1, ix + iw + 1, iy + ih + 1, [=](float px, float py) { return ringOf(si(px, py), 1.f); }, solid(rgbf(150, 175, 230, .25f)));
    // 頂冠與角飾
    fillPolys(im, { { {x + w / 2 - 18, y + 1}, {x + w / 2 - 9, y - 7}, {x + w / 2 + 9, y - 7}, {x + w / 2 + 18, y + 1} } }, hex(0xd6b866));
    for (int cx = 0; cx < 2; cx++) for (int cy = 0; cy < 2; cy++) {
        float px = cx ? x + w - 9 : x + 9, py = cy ? y + h - 9 : y + 9, sx = cx ? -1.f : 1.f, sy = cy ? -1.f : 1.f;
        strokePolys(im, { { {px + sx * 8, py}, {px, py}, {px, py + sy * 8} } }, 2.f, hex(0xe9cf86));
    }
    // 內容
    Item c = nodeContent(n); c.draw(im, x + 18, y + 44);
    // 徽記
    float ecx = x + 12, ecy = y + 8; Col ecol = n.kind == "Energy" ? hex(0xf9e7b0) : hex(0xf9e7b0);
    goldCircle(im, ecx, ecy, 26, 3.f, .55f);
    if (n.kind == "Energy") drawIcon(im, "mana:" + n.mana, ecx, ecy, 30, ecol, 1.8f); else drawIcon(im, "emb:" + n.kind, ecx, ecy, 30, ecol, 1.8f);
    // 接孔（圖騰外側）
    auto dps = detailPorts(n);
    for (size_t di = 0; di < dps.size(); di++) {
        const std::string& p = dps[di]; float sy = y + SOCK_TOP + di * SOCK_STEP + SOCK_D / 2, sx = x + w + 4 + SOCK_D / 2; bool gate = p == "Gate", used = n.ports.count(p) > 0;
        fillPolys(im, { { {x + w - 2, sy - 5}, {x + w + 6, sy - 3.5f}, {x + w + 10, sy}, {x + w + 6, sy + 3.5f}, {x + w - 2, sy + 5} } }, hex(0xd8b868));
        circleBadge(im, sx, sy, 13.5f, gate ? std::vector<Stop>{ {0, hex(0x5a4a1c)}, {.75f, hex(0x201a08)}, {1, hex(0x100c04)} } : std::vector<Stop>{ {0, hex(0x2c4d3f)}, {.75f, hex(0x0e1f1a)}, {1, hex(0x08120f)} }, hex(0xd8b868), 3.f, hex(0xffd678, used ? .5f : .2f), 5.f);
        std::string svg = p == "Gate" ? "<path d=\"M12 5 20 19H4z\"/>" : p == "Then" ? "<circle cx=\"12\" cy=\"12\" r=\"7\"/>" : "<path d=\"M6 6l12 12M18 6 6 18\"/>";
        drawSvg(im, svg, sx, sy, 19, p == "Gate" ? hex(0xffd84a) : p == "Then" ? hex(0x8df0b0) : hex(0xff9a9a), 2.6f);
    }
    // 主流程接點（往下，靠左）
    for (auto& p : portsOf(n)) if (isMain(p)) {
        bool used = n.ports.count(p) > 0; float mx = x + MAINX, my = y + h;
        circleBadge(im, mx, my, 10, used ? std::vector<Stop>{ {0, hex(0xfff3c4)}, {.65f, hex(0xd9a93a)}, {1, hex(0x8a6a1c)} } : std::vector<Stop>{ {0, hex(0xbcd6ff)}, {.65f, hex(0x3c6ec8)}, {1, hex(0x20407f)} }, mix(hex(0xffffff), hex(0x6aa9ff), .4f), 0.001f, used ? hex(0xffd264, .6f) : hex(0x6eaaff, .8f), 6.f);
    }
    (void)N;
}
static void lightning(Img& im, const std::vector<V2>& pts, Col col) {
    Poly path; float total = 0; for (size_t i = 1; i < pts.size(); i++) total += std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
    path.push_back(pts[0]);
    for (size_t i = 1; i < pts.size(); i++) {
        V2 a = pts[i - 1], b = pts[i]; float L = std::hypot(b.x - a.x, b.y - a.y); int n = std::max(1, (int)(L / 11)); float nx = -(b.y - a.y) / std::max(L, 1e-3f), ny = (b.x - a.x) / std::max(L, 1e-3f);
        for (int k = 1; k <= n; k++) { float t = (float)k / n; float j = (k == n && i == pts.size() - 1) ? 0 : (rnd() - .5f) * 7; path.push_back({ a.x + (b.x - a.x) * t + nx * j, a.y + (b.y - a.y) * t + ny * j }); }
    }
    strokePolys(im, { path }, 16, withA(col, .10f)); strokePolys(im, { path }, 8, withA(col, .20f)); strokePolys(im, { path }, 3.6f, withA(col, .75f)); strokePolys(im, { path }, 1.5f, hex(0xffffff, .95f));
    for (int f = 0; f < 3; f++) {   // 分岔火花
        size_t k = 1 + (size_t)(rnd() * (path.size() - 2)); V2 s = path[k]; Poly br = { s }; float ang = rnd() * 6.283f, len = 8 + rnd() * 16;
        V2 q = s; for (int m = 0; m < 3; m++) { ang += (rnd() - .5f) * 1.2f; q = { q.x + std::cos(ang) * len / 3, q.y + std::sin(ang) * len / 3 }; br.push_back(q); }
        strokePolys(im, { br }, 1.2f, hex(0xdfeaff, .8f));
    }
    for (int d = 0; d < 3; d++) {   // 流動光點
        float t = (d + .5f) / 3 * total; float acc = 0; for (size_t i = 1; i < pts.size(); i++) { float L = std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y); if (acc + L >= t) { float u = (t - acc) / std::max(L, 1e-3f); float px = pts[i - 1].x + (pts[i].x - pts[i - 1].x) * u, py = pts[i - 1].y + (pts[i].y - pts[i - 1].y) * u;
            glowSD(im, px - 3, py - 3, px + 3, py + 3, [=](float a, float b) { return sdCircle(a, b, px, py, 2.5f); }, withA(col, 1), 4.f, .9f); fillSD(im, px - 4, py - 4, px + 4, py + 4, [=](float a, float b) { return sdCircle(a, b, px, py, 2.6f); }, solid(hex(0xffffff))); break; } acc += L; }
    }
}
static void drawLinks(Img& im, const std::map<int, Node>& N, float ox, float oy) {
    for (auto& kv : N) {
        const Node& n = kv.second;
        for (auto& pr : n.ports) {
            auto cit = N.find(pr.second); if (cit == N.end()) continue; const Node& c = cit->second; std::vector<V2> pts; Col col;
            if (isMain(pr.first)) { float x1 = n.x + MAINX + ox, y1 = n.y + n.h + oy, x2 = c.x + MAINX + ox, y2 = c.y + oy, my = (y1 + y2) / 2; pts = { {x1, y1}, {x1, my}, {x2, my}, {x2, y2 - 1} }; col = hex(0x6ab4ff); }
            else { float x1 = n.x + n.w + PORTX + ox, y1 = n.y + rowCenter(n, pr.first) + oy, x2 = c.x + ox, y2 = c.y + 19 + oy, mx = x1 + (x2 - x1) / 2; pts = { {x1, y1}, {mx, y1}, {mx, y2}, {x2 - 1, y2} }; col = pr.first == "Gate" ? hex(0xffd84a) : hex(0x5fe6a0); }
            lightning(im, pts, col);
            for (int e = 0; e < 2; e++) { V2 q = e ? pts.back() : pts.front(); fillSD(im, q.x - 12, q.y - 12, q.x + 12, q.y + 12, [=](float a, float b) { return ringOf(sdCircle(a, b, q.x, q.y, 10), 1.4f); }, solid(withA(col, .7f))); }
        }
    }
}

// ───────────────────────────── 畫面：背景、面板、頂列 ─────────────────────────────
static void boxBlur(Img& im, int x0, int y0, int x1, int y1, int r, std::vector<float>& out) {
    int w = x1 - x0, h = y1 - y0; out.assign((size_t)w * h * 3, 0.f); std::vector<float> tmp(out.size());
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int k = 0; k < 3; k++) {
        float s = 0; int c = 0; for (int dx = -r; dx <= r; dx++) { int xx = std::min(std::max(x + dx, 0), w - 1); s += im.d[((size_t)(y0 + y) * im.W + x0 + xx) * 3 + k]; c++; } tmp[((size_t)y * w + x) * 3 + k] = s / c;
    }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int k = 0; k < 3; k++) {
        float s = 0; int c = 0; for (int dy = -r; dy <= r; dy++) { int yy = std::min(std::max(y + dy, 0), h - 1); s += tmp[((size_t)yy * w + x) * 3 + k]; c++; } out[((size_t)y * w + x) * 3 + k] = s / c;
    }
}
static void drawBackground(Img& im) {
    for (int y = 0; y < im.H; y++) for (int x = 0; x < im.W; x++) {
        float t = (float)y / im.H; Col c = gradAt({ {0, hex(0x3c6fd2)}, {.45f, hex(0x2552b4)}, {1, hex(0x0f2a74)} }, t);
        float gx = (x - 900.f) / 700.f, gy = (y - 420.f) / 420.f; float lift = std::exp(-(gx * gx + gy * gy)) * .12f; c = mix(c, hex(0x8a6ee0), lift);
        float* p = &im.d[((size_t)y * im.W + x) * 3]; p[0] = c.r; p[1] = c.g; p[2] = c.b;
    }
    for (int i = 0; i < 230; i++) {   // 光絮：往右上飄、帶短尾巴
        float x = rnd() * im.W, y = rnd() * im.H, L = 3 + rnd() * 12, a = .25f + rnd() * .65f, w = .8f + rnd() * 1.4f; float ang = -1.05f + (rnd() - .5f) * .3f;
        strokePolys(im, { { {x, y}, {x + std::cos(ang) * L, y + std::sin(ang) * L} } }, w, hex(0xffffff, a));
    }
    for (int i = 0; i < 150; i++) { float x = rnd() * im.W, y = rnd() * im.H, r = .6f + rnd() * 1.6f; fillSD(im, x - 3, y - 3, x + 3, y + 3, [=](float a, float b) { return sdCircle(a, b, x, y, r); }, solid(hex(0xffffff, .25f + rnd() * .6f))); }
    // 頂部亮色漸層
    for (int y = 0; y < 150; y++) { float t = y / 150.f; Col c = hex(0x96c8ff, .78f * (1 - t) * (1 - t * .3f)); for (int x = 0; x < im.W; x++) im.blend(x, y, c, 1.f); }
}
static void drawTotemTile(Img& im, float x, float y, float w, float h, const std::string& emb) {
    SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, 9); };
    fillSD(im, x - 4, y - 2, x + w + 4, y + h + 6, [=](float px, float py) { return sd(px, py - 3); }, solid(rgbf(0, 0, 20, .35f)));
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, linGrad(x, y, x, y + h, { {0, hex(0x969eb6)}, {1, hex(0x646d86)} }));
    for (int i = 0; i < (int)(w * h / 14); i++) { float px = x + rnd() * w, py = y + rnd() * h; fillSD(im, px - 1, py - 1, px + 1, py + 1, [=](float a, float b) { return sdCircle(a, b, px, py, .7f); }, solid(rgbf(255, 255, 255, .06f + rnd() * .1f))); }
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.2f); }, solid(rgbf(255, 255, 255, .28f)));
    float cx = x + w / 2, cy = y + 36; goldCircle(im, cx, cy, 26, 3.f, .35f); drawIcon(im, "emb:" + emb, cx, cy, 30, hex(0xf9e7b0), 1.8f);
    fillPolys(im, { { {x + w - 14, y + 36 - 5}, {x + w - 9, y + 36}, {x + w - 14, y + 36 + 5}, {x + w - 19, y + 36} } }, hex(0xf0cc6a));
    drawIcon(im, "", 0, 0, 0, hex(0), 0);
    fillSD(im, x, y, x + w, y + h, [=](float px, float py) { return sdRR(px, py, cx, y + h - 17, 32, 4, 4); }, solid(rgbf(255, 255, 255, .7f)));   // 文字標籤（以灰條代替）
}
static void drawLeftPanel(Img& im) {
    int x1 = 272; for (int y = 50; y < im.H; y++) { float t = (y - 50.f) / (im.H - 50); Col c = gradAt({ {0, rgbf(70, 112, 205, .62f)}, {.45f, rgbf(36, 68, 158, .62f)}, {1, rgbf(18, 40, 110, .7f)} }, t); for (int x = 0; x < x1; x++) im.blend(x, y, c, 1.f); }
    for (int y = 50; y < im.H; y++) im.blend(x1 - 1, y, rgbf(170, 205, 255, .35f), 1.f);
    // 圖騰／刻印開關
    SDF sw = [](float px, float py) { return sdRR(px, py, 135, 80, 126, 22, 10); };
    fillSD(im, 8, 56, 264, 106, sw, solid(rgbf(30, 44, 90, .75f))); fillSD(im, 8, 56, 264, 106, [=](float px, float py) { return ringOf(sw(px, py), 2.f); }, solid(rgbf(180, 200, 240, .35f)));
    SDF kn = [](float px, float py) { return sdRR(px, py, 74, 80, 60, 17, 8); };
    fillSD(im, 10, 60, 140, 102, kn, linGrad(14, 63, 14, 97, { {0, hex(0x8a93ad)}, {1, hex(0x606a86)} })); fillSD(im, 10, 60, 140, 102, [=](float px, float py) { return ringOf(kn(px, py), 1.2f); }, solid(rgbf(255, 255, 255, .35f)));
    fillPolys(im, { { {20, 80}, {24, 76}, {28, 80}, {24, 84} } }, hex(0xd8b868)); fillPolys(im, { { {122, 80}, {126, 76}, {130, 80}, {126, 84} } }, hex(0xd8b868));
    fillSD(im, 40, 74, 110, 86, [](float px, float py) { return sdRR(px, py, 75, 80, 28, 3.5f, 3); }, solid(hex(0xfff1c9, .9f))); fillSD(im, 150, 74, 250, 86, [](float px, float py) { return sdRR(px, py, 200, 80, 22, 3.5f, 3); }, solid(rgbf(255, 255, 255, .35f)));
    // 收合鈕（面板右緣的半透明小頁籤）
    SDF tab = [](float px, float py) { return sdRR(px, py, 272, 82, 20, 24, 12); };
    im.clip(272, 0, 400, 200); fillSD(im, 272, 58, 292, 106, tab, solid(rgbf(255, 255, 255, .2f))); fillSD(im, 272, 58, 292, 106, [=](float px, float py) { return ringOf(tab(px, py), 1.f); }, solid(rgbf(255, 255, 255, .4f)));
    drawSvg(im, "<path d=\"M12 6 6 12l6 6M19 6l-6 6 6 6\"/>", 282, 82, 14, hex(0xffffff), 2.2f); im.unclip();
    // 圖騰清單（兩欄）
    const char* kinds[8] = { "Energy", "Define", "If", "Repeat", "Branch", "Execute", "Choice", "Require" };
    for (int i = 0; i < 8; i++) drawTotemTile(im, 12 + (i % 2) * 128, 114 + (i / 2) * 102, 120, 94, kinds[i]);
}
static void glassButton(Img& im, float x, float y, float w, float h, float r, float a) {
    SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, r); };
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, solid(rgbf(255, 255, 255, a))); fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.f); }, solid(rgbf(255, 255, 255, .35f)));
}
static void drawTopBar(Img& im) {
    glassButton(im, 12, 10, 34, 30, 8, .16f); drawSvg(im, "<path d=\"M9 14 4 9l5-5M4 9h10a6 6 0 0 1 0 12h-3\"/>", 29, 25, 18, hex(0xffffff), 2.f);
    glassButton(im, 54, 12, 218, 26, 7, .14f); fillSD(im, 62, 20, 200, 30, [](float px, float py) { return sdRR(px, py, 100, 25, 36, 3.5f, 3); }, solid(rgbf(255, 255, 255, .7f)));
    glassButton(im, 280, 11, 32, 28, 7, .16f); fillSD(im, 288, 17, 304, 33, [](float px, float py) { return sdRR(px, py, 296, 25, 7, 7, 2); }, solid(rgbf(240, 240, 250, .9f)));
    for (int p = 0; p < 3; p++) { float dx = 291 + p * 5.f, dy = 20 + p * 4.f; fillSD(im, dx - 2, dy - 2, dx + 2, dy + 2, [=](float a, float b) { return sdCircle(a, b, dx, dy, 1.1f); }, solid(hex(0x303a60))); }
    // 形態按鈕：在名稱區與中央群組之間置中，柔和無邊框
    float fx = (312 + 641) / 2.f, fy = 25; SDF fs = [=](float px, float py) { return sdCircle(px, py, fx, fy, 17); };
    glowSD(im, fx - 17, fy - 17, fx + 17, fy + 17, fs, hex(0x96c8ff, .75f), 8.f, .75f);
    fillSD(im, fx - 18, fy - 18, fx + 18, fy + 18, fs, radGrad(fx - 5, fy - 6, 26, { {0, rgbf(210, 230, 255, .75f)}, {.65f, rgbf(96, 140, 235, .7f)}, {1, rgbf(60, 90, 200, .7f)} }));
    drawIcon(im, "form:Instant", fx, fy, 20, hex(0xffffff), 1.8f);
    // 中央群組：上一步 重做 五顆小珠
    glassButton(im, 641, 10, 28, 30, 8, .16f); drawSvg(im, "<path d=\"M9 14 4 9l5-5M4 9h8a5 5 0 0 1 0 10h-3\"/>", 655, 25, 16, hex(0xffffff), 2.f);
    glassButton(im, 671, 10, 28, 30, 8, .16f); drawSvg(im, "<path d=\"M15 14l5-5-5-5M20 9h-8a5 5 0 0 0 0 10h3\"/>", 685, 25, 16, hex(0xffffff), 2.f);
    for (int i = 0; i < 5; i++) {
        float bx = 716 + i * 18.f, by = 25; bool on = i == 0; float r = on ? 6.6f : 4.7f; float op = on ? 1.f : .45f;
        if (on) glowSD(im, bx - 7, by - 7, bx + 7, by + 7, [=](float a, float b) { return sdCircle(a, b, bx, by, r); }, hex(0xbfe0ff, .8f), 5.f, .8f);
        fillSD(im, bx - 8, by - 8, bx + 8, by + 8, [=](float a, float b) { return sdCircle(a, b, bx, by, r); }, [=](float a, float b) { Col c = radGrad(bx - r * .3f, by - r * .4f, r * 1.4f, { {0, hex(0xffffff)}, {.55f, hex(0xa9d4ff)}, {1, hex(0x4f86d6)} })(a, b); c.a = op; return c; });
    }
    glassButton(im, 1066, 10, 46, 30, 8, .16f); fillSD(im, 1076, 22, 1102, 28, [](float px, float py) { return sdRR(px, py, 1089, 25, 13, 3, 3); }, solid(rgbf(255, 255, 255, .8f)));
    glassButton(im, 1118, 10, 28, 30, 8, .16f); drawSvg(im, "<circle cx=\"12\" cy=\"12\" r=\"3.2\"/><path d=\"M12 3v3M12 18v3M3 12h3M18 12h3M5.6 5.6l2.1 2.1M16.3 16.3l2.1 2.1M18.4 5.6l-2.1 2.1M7.7 16.3l-2.1 2.1\"/>", 1132, 25, 18, hex(0xffffff), 2.f);
}
static void drawRightPanel(Img& im) {
    int x0 = 1160, y0 = 0, x1 = im.W, y1 = im.H; std::vector<float> blur, blur2; boxBlur(im, x0, y0, x1, y1, 5, blur); { Img tmp(x1 - x0, y1 - y0); tmp.d = blur; boxBlur(tmp, 0, 0, tmp.W, tmp.H, 5, blur2); blur = blur2; } int w = x1 - x0;
    for (int y = 0; y < y1 - y0; y++) for (int x = 0; x < w; x++) {   // 白霧：模糊後的背景＋半透明白，左緣漸隱
        float m = clamp01(x / (w * .3f)); float* p = &im.d[((size_t)(y + y0) * im.W + x0 + x) * 3]; const float* b = &blur[((size_t)y * w + x) * 3];
        float fog = (.3f + (.12f * x / w)) * m; for (int k = 0; k < 3; k++) { float v = p[k] + (b[k] - p[k]) * m; float white = k == 0 ? .86f : k == 1 ? .91f : 1.f; p[k] = v + (white - v) * fog; }
    }
    // 能力點徽記（70%）
    float cx = 1330, cy = 45; SDF sd = [=](float px, float py) { return sdCircle(px, py, cx, cy, 33.5f); };
    glowSD(im, cx - 34, cy - 34, cx + 34, cy + 34, sd, hex(0xffd678, .55f), 7.f, .5f);
    fillSD(im, cx - 36, cy - 36, cx + 36, cy + 36, sd, radGrad(cx - 10, cy - 14, 50, { {0, hex(0x3a5aa8)}, {.72f, hex(0x0f1d4d)}, {1, hex(0x0a1438)} }));
    fillSD(im, cx - 36, cy - 36, cx + 36, cy + 36, [=](float px, float py) { return ringOf(sd(px, py), 3.f); }, linGrad(cx - 33, cy - 33, cx + 33, cy + 33, GOLD));
    { Poly ring; for (int k = 0; k <= 64; k++) { float t = k / 64.f * 6.283f; ring.push_back({ cx + 38.5f * std::cos(t), cy + 38.5f * std::sin(t) }); } strokePolys(im, dashPolys({ ring }, 3, 3), 1.1f, hex(0xffe9a8, .6f)); }
    drawDigits(im, "33", cx - textWidth("33", 22) / 2, cy - 18, 22, hex(0xfff1c4)); fillSD(im, cx - 14, cy + 9, cx + 14, cy + 15, [=](float a, float b) { return sdRR(a, b, cx, cy + 12, 11, 2.5f, 2.5f); }, solid(hex(0xe8d29a, .85f)));
    fillSD(im, cx - 40, 86, cx + 40, 96, [=](float a, float b) { return sdRR(a, b, cx, 91, 34, 3.5f, 3.5f); }, solid(rgbf(220, 235, 255, .8f)));
    // MP 消耗：圖示（消耗最多的 MP）＋ 標籤 ＋ 數字欄
    float my = 122; goldCircle(im, 1194, my, 15, 2.f, .4f); drawIcon(im, "mana:mo_fa", 1194, my, 20, hex(0xf9e7b0), 1.7f);
    fillSD(im, 1216, my - 5, 1290, my + 5, [=](float a, float b) { return sdRR(a, b, 1253, my, 33, 4, 4); }, solid(rgbf(255, 255, 255, .85f)));
    SDF inp = [=](float px, float py) { return sdRR(px, py, 1441, my, 41, 13, 6); }; fillSD(im, 1398, my - 14, 1484, my + 14, inp, solid(rgbf(255, 255, 255, .14f))); fillSD(im, 1398, my - 14, 1484, my + 14, [=](float px, float py) { return ringOf(inp(px, py), 1.f); }, solid(rgbf(255, 255, 255, .35f)));
    drawDigits(im, "20", 1480 - 12 - textWidth("20", 12), my - 6, 12, hex(0xffffff));
    // 狀態：綠勾
    float sy = 158; drawSvg(im, "<circle cx=\"12\" cy=\"12\" r=\"9\"/><path d=\"M8 12.5l3 3 5-6\"/>", 1190, sy, 22, hex(0x6ff0a0), 2.2f); fillSD(im, 1210, sy - 4, 1270, sy + 4, [=](float a, float b) { return sdRR(a, b, 1240, sy, 28, 3.5f, 3.5f); }, solid(rgbf(255, 255, 255, .8f)));
    // 技能整構摘要：標題＋JSON 鈕＋文字行（以灰條代替）
    float hy = 198; fillSD(im, 1178, hy - 5, 1260, hy + 5, [=](float a, float b) { return sdRR(a, b, 1219, hy, 40, 3.5f, 3.5f); }, solid(rgbf(205, 220, 255, .9f)));
    glassButton(im, 1452, hy - 15, 30, 30, 15, .18f); drawSvg(im, "<path d=\"M8 4H5v16h3M16 4h3v16h-3M10 9l4 6M14 9l-4 6\"/>", 1467, hy, 18, hex(0xffffff), 1.8f);
    float widths[13] = { 120, 190, 100, 160, 140, 120, 80, 170, 150, 90, 110, 70, 60 }; float indents[13] = { 0, 14, 14, 28, 14, 28, 14, 28, 0, 14, 14, 28, 0 };
    for (int i = 0; i < 13; i++) { float ly = 226 + i * 19.f, lx = 1180 + indents[i]; fillSD(im, lx, ly - 4, lx + widths[i], ly + 4, [=](float a, float b) { return sdRR(a, b, lx + widths[i] / 2, ly, widths[i] / 2, 3.2f, 3.2f); }, solid(rgbf(255, 255, 255, i == 0 || i == 8 ? .9f : .6f))); }
    // 儲存鈕
    SDF sv = [](float px, float py) { return sdRR(px, py, 1330, 870, 152, 17, 17); }; fillSD(im, 1178, 853, 1482, 887, sv, linGrad(0, 853, 0, 887, { {0, hex(0xf6efe0)}, {1, hex(0xe3d8c0)} })); fillSD(im, 1280, 866, 1380, 874, [](float a, float b) { return sdRR(a, b, 1330, 870, 50, 4, 4); }, solid(rgbf(70, 70, 90, .7f)));
}
static void drawTrash(Img& im) {
    float x = 1085, y = 823; SDF sd = [=](float px, float py) { return sdRR(px, py, x + 32, y + 32, 32, 32, 12); };
    fillSD(im, x - 1, y - 1, x + 65, y + 65, sd, solid(hex(0x241a1a))); Poly p = { {x + 12, y + 1}, {x + 52, y + 1}, {x + 63, y + 12}, {x + 63, y + 52}, {x + 52, y + 63}, {x + 12, y + 63}, {x + 1, y + 52}, {x + 1, y + 12}, {x + 12, y + 1} };
    strokePolys(im, dashPolys({ p }, 5, 4), 2.f, hex(0x7a4040)); drawSvg(im, "<path d=\"M5 7h14M9 7V4h6v3M7 7l1 13h8l1-13M10 11v6M14 11v6\"/>", x + 32, y + 32, 28, hex(0xcc7777), 1.8f);
}
static void drawFloatingDemo(Img& im, float x, float y) {   // 懸空刻印：沒放進圖騰，虛線框，不會生效
    Action a; a.icon = "act_summon"; a.opt = "minion"; a.mods = { {"orange_push", 1} }; Item it = actionBlockOf(a); float pad = 8, w = it.w + pad * 2, h = it.h + pad * 2;
    SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, 14); };
    glowSD(im, x, y, x + w, y + h, sd, rgbf(150, 190, 255, .5f), 8.f, .35f); fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, solid(rgbf(16, 30, 72, .45f)));
    Poly p = { {x + 14, y}, {x + w - 14, y}, {x + w, y + 14}, {x + w, y + h - 14}, {x + w - 14, y + h}, {x + 14, y + h}, {x, y + h - 14}, {x, y + 14}, {x + 14, y} }; strokePolys(im, dashPolys({ p }, 4, 3), 1.3f, hex(0xffebaa, .55f));
    it.draw(im, x + pad, y + pad);
}

// ───────────────────────────── 範例圖（與原型預設範例相同） ─────────────────────────────
static std::map<int, Node> buildSample() {
    std::map<int, Node> N; Node n;
    n = Node(); n.id = 1; n.kind = "Energy"; n.mana = "mo_fa"; n.ports["Out"] = 3; n.ports["Gate"] = 2; N[1] = n;
    n = Node(); n.id = 2; n.kind = "Require"; n.expr = cmpE(attrOfE(selfEnt(), "血量"), ">", cst(100)); N[2] = n;
    n = Node(); n.id = 3; n.kind = "If"; n.trigger = "tr:RisingEdge"; n.expr = cmpE(attrOfE(nearestEnt(0, 10), "血量"), "<", cst(50)); n.ports["Then"] = 4; n.ports["Else"] = 5; n.ports["After"] = 6; N[3] = n;
    n = Node(); n.id = 4; n.kind = "Execute"; n.actions = { { "act_technique", "sword", { {"white_dmg", 3} } } }; N[4] = n;
    n = Node(); n.id = 5; n.kind = "Execute"; n.actions = { { "act_area", "fan", { {"attach_element:火", 2} } } }; N[5] = n;
    n = Node(); n.id = 6; n.kind = "Execute"; n.actions = { { "act_dash", "", {} } }; N[6] = n;
    for (auto& kv : N) measureNode(kv.second);
    std::vector<int> seen; LayoutResult lr; placeNode(N, seen, N[1], 83, 56, lr); return N;
}

// ───────────────────────────── 自我檢查（規則與排版，與原型的測試案例相同） ─────────────────────────────
static int selfTest() {
    int fail = 0; auto check = [&](bool ok, const char* what) { printf("  [%s] %s\n", ok ? "通過" : "失敗", what); if (!ok) fail++; };
    auto pr = [](const EP& e, char slot) { std::vector<std::string> v; typeProblems(e.get(), slot, v); return v.size(); };
    EP me = selfEnt(), ne = nearestEnt(0, 10), n5 = cst(5);
    printf("型別規則：\n");
    { auto e = binE("－", ne, me); check(typeOf(e.get()) == 'v' && pr(e, 'v') == 0, "最近敵人－自己 → 座標，放座標槽沒問題"); check(pr(e, 'n') == 1, "同一個放數值槽 → 警告"); }
    { auto e = binE("×", coordE(n5, n5, n5), n5); check(typeOf(e.get()) == 'v' && pr(e, 'v') == 0, "座標×數值 → 座標"); }
    { auto e = binE("×", ne, me); check(typeOf(e.get()) == 'x' && pr(e, 'v') == 1, "座標×座標 → 不合理，警告"); }
    { auto e = cmpE(distE(me, ne), ">", n5); check(typeOf(e.get()) == 'b' && pr(e, 'b') == 0, "距離 > 5 放條件槽沒問題"); }
    { auto e = cmpE(ne, "<", me); check(pr(e, 'b') == 1, "座標用 < 比較 → 警告"); }
    { auto e = cmpE(ne, "=", me); check(pr(e, 'b') == 0, "座標 = 座標 沒問題"); }
    { auto e = nearE("敵人", 5); check(typeOf(e.get()) == 'n' && pr(e, 'b') == 0, "附近敵人數量可直接當條件（數值→條件）"); }
    check(pr(ne, 'v') == 0, "實體放座標槽沒問題（實體→座標）"); check(pr(ne, 'n') == 1, "實體放數值槽 → 警告");
    { auto e = attrOfE(nearestEnt(0, 10), "位置"); check(typeOf(e.get()) == 'v' && pr(e, 'v') == 0 && pr(e, 'n') == 1, "實體的「位置」屬性 → 座標"); }
    printf("排版：\n");
    auto N = buildSample(); bool straight = true; for (auto& kv : N) for (auto& pr2 : kv.second.ports) if (isMain(pr2.first)) straight = straight && std::fabs(kv.second.x - N[pr2.second].x) < .01f;
    check(straight, "主流程連線上下左對齊（連線是一條直線）");
    check(N[4].x > N[3].x + N[3].w && N[5].x == N[4].x, "細節分支在右側，且同欄");
    check(N[5].y > N[4].y + N[4].h, "兩個分支由上到下不重疊");
    check(N[6].y > N[5].y + N[5].h - 1 && N[6].x == N[3].x, "「之後」接在下方，與父節點同欄");
    printf(fail ? "自我檢查：%d 項失敗\n" : "自我檢查：全部通過\n", fail); return fail;
}

int main(int argc, char** argv) {
    for (auto& kv : ICON_DATA) iconTable()[kv.first] = kv.second;
    iconTable()["plus"] = "<path d=\"M12 5v14M5 12h14\"/>";
    if (argc > 1 && std::string(argv[1]) == "--selftest") return selfTest() ? 1 : 0;
    const char* out = argc > 1 ? argv[1] : "skill_editor_proto.png";
    int fail = selfTest();
    Img im(1500, 900); drawBackground(im);
    drawLeftPanel(im);
    auto N = buildSample(); float ox = 292, oy = 20;
    drawLinks(im, N, ox, oy); for (auto& kv : N) drawNode(im, kv.second, ox, oy, N);
    drawFloatingDemo(im, 600, 640);
    drawRightPanel(im); drawTrash(im); drawTopBar(im);
    if (!writePng(im, out)) { fprintf(stderr, "寫不出檔案：%s\n", out); return 2; }
    printf("已輸出 %s（1500x900）\n", out); return fail ? 1 : 0;
}
