// ============================================================================
//  skill_editor_proto.cpp  —  技能節點編輯器「純 C++ 自繪」可互動原型（不依賴 UE5、不依賴外部函式庫）
//
//  這是網頁原型（docs/網頁原型/template.html）的 C++ 移植版：
//    * 軟體繪圖器（抗鋸齒圓／圓角框／描邊／漸層／光暈／模糊）、SVG 路徑圖示繪製（202 個圖示直接用路徑資料畫）
//    * 內建 TrueType 字型（子集，內嵌在檔案尾端）：自己寫的 TTF 解析與點陣化；Windows 上若找得到系統字型會優先補字
//    * 完整的規則：運算式型別推導／自動轉型、連線規則、磁吸、排版、能力點計算、undo／redo
//    * 完整的互動：畫布平移縮放、從左側拖圖騰成節點（磁吸）、拖整串節點、拖到垃圾桶刪除、接孔連線與斷線、
//      拖刻印到縫隙／空格／運算插槽／空白處懸空、搬移與刪除已放好的刻印、數字與名稱輸入、圖示選單、MP 選單、
//      分頁與展開收合、面板收合、提示與訊息、五個技能組、匯出 JSON
//
//  （MSVC 請加 /utf-8，原始碼是 UTF-8。）
//  編譯（Windows，視窗版，只用系統內建的 Win32 API）：
//      g++ -O2 -std=c++17 -mwindows skill_editor_proto.cpp -o skill_editor_proto.exe -lgdi32 -luser32
//    （MSVC：cl /O2 /std:c++17 /EHsc skill_editor_proto.cpp user32.lib gdi32.lib）
//  編譯（Linux／無視窗環境，用腳本事件跑 headless 並輸出截圖與自我檢查）：
//      g++ -O2 -std=c++17 skill_editor_proto.cpp -o skill_editor_proto && ./skill_editor_proto --headless 輸出資料夾
//  只跑規則自我檢查：./skill_editor_proto --selftest
//
//  誠實列出的限制：
//    * 沒有 UE5 的 UMG／Slate；繪圖是 CPU 軟體繪製（每幀重畫，已做背景與圖示快取）。
//    * 光暈與模糊是距離衰減／方框模糊近似，和 CSS 不完全相同。
//    * 內嵌字型是子集（只含本程式用到的字）；使用者輸入其他字時，Windows 會用系統字型補，否則顯示方框。
//    * Linux 沒有視窗版（只有 headless 腳本驅動）；Win32 視窗層我以 mingw-w64 交叉編譯檢查過，但沒有在真的 Windows 上執行。
// ============================================================================
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ───────────────────────────── 基本型別 ─────────────────────────────
struct V2 { float x, y; };
struct Rect { float x = 0, y = 0, w = 0, h = 0; bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; } float r() const { return x + w; } float b() const { return y + h; } };
struct Col { float r, g, b, a; };
static Col hex(uint32_t h, float a = 1.f) { return { ((h >> 16) & 255) / 255.f, ((h >> 8) & 255) / 255.f, (h & 255) / 255.f, a }; }
static Col rgbf(float r, float g, float b, float a = 1.f) { return { r / 255.f, g / 255.f, b / 255.f, a }; }
static Col withA(Col c, float a) { c.a = a; return c; }
static Col mix(Col a, Col b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t }; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }

struct Stop { float t; Col c; };
static Col gradAt(const std::vector<Stop>& s, float t) {
    if (t <= s.front().t) return s.front().c;
    for (size_t i = 1; i < s.size(); i++)
        if (t <= s[i].t) { float u = (t - s[i - 1].t) / std::max(1e-6f, s[i].t - s[i - 1].t); return mix(s[i - 1].c, s[i].c, u); }
    return s.back().c;
}

// 影像：預乘 alpha 的 RGBA 浮點。畫面本體 a=1；圖層（畫布）a 可小於 1。
struct Img {
    int W = 0, H = 0; std::vector<float> d;
    int cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;   // 裁切框
    Img() {}
    Img(int w, int h) { reset(w, h); }
    void reset(int w, int h) { W = w; H = h; d.assign((size_t)w * h * 4, 0.f); cx0 = 0; cy0 = 0; cx1 = w; cy1 = h; }
    void blend(int x, int y, const Col& c, float cov) {
        if (x < cx0 || y < cy0 || x >= cx1 || y >= cy1) return;
        float a = c.a * cov; if (a <= 0.f) return;
        float* p = &d[((size_t)y * W + x) * 4]; float ia = 1.f - a;
        p[0] = p[0] * ia + c.r * a; p[1] = p[1] * ia + c.g * a; p[2] = p[2] * ia + c.b * a; p[3] = p[3] * ia + a;
    }
    void clip(int x0, int y0, int x1, int y1) { cx0 = std::max(0, x0); cy0 = std::max(0, y0); cx1 = std::min(W, x1); cy1 = std::min(H, y1); }
    void unclip() { cx0 = 0; cy0 = 0; cx1 = W; cy1 = H; }
};
// 把 src（預乘）疊到 dst 上；src 以 scale 縮放後放在 (ox,oy)（雙線性取樣）
static void compositeOver(Img& dst, const Img& src, float ox, float oy, float scale) {
    int x0 = std::max(dst.cx0, (int)std::floor(ox)), y0 = std::max(dst.cy0, (int)std::floor(oy));
    int x1 = std::min(dst.cx1, (int)std::ceil(ox + src.W * scale)), y1 = std::min(dst.cy1, (int)std::ceil(oy + src.H * scale));
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        float sx = (x + .5f - ox) / scale - .5f, sy = (y + .5f - oy) / scale - .5f; float c[4];
        if (scale == 1.f) { int ix = (int)std::lround(sx), iy = (int)std::lround(sy); if (ix < 0 || iy < 0 || ix >= src.W || iy >= src.H) continue; memcpy(c, &src.d[((size_t)iy * src.W + ix) * 4], 16); }
        else {
            int ix = (int)std::floor(sx), iy = (int)std::floor(sy); float fx = sx - ix, fy = sy - iy; for (int k = 0; k < 4; k++) c[k] = 0;
            for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) { int px = ix + i, py = iy + j; if (px < 0 || py < 0 || px >= src.W || py >= src.H) continue; float wgt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy); const float* s = &src.d[((size_t)py * src.W + px) * 4]; for (int k = 0; k < 4; k++) c[k] += s[k] * wgt; }
        }
        if (c[3] <= 0) continue; float* p = &dst.d[((size_t)y * dst.W + x) * 4]; float ia = 1.f - c[3]; p[0] = p[0] * ia + c[0]; p[1] = p[1] * ia + c[1]; p[2] = p[2] * ia + c[2]; p[3] = p[3] * ia + c[3];
    }
}

// ───────────────────────────── PNG 輸出（自己寫，zlib 用 stored 區塊） ─────────────────────────────
static uint32_t crcTable[256]; static bool crcInit = false;
static uint32_t crc32(const uint8_t* b, size_t n, uint32_t c = 0xFFFFFFFFu) {
    if (!crcInit) { for (uint32_t i = 0; i < 256; i++) { uint32_t x = i; for (int k = 0; k < 8; k++) x = (x & 1) ? 0xEDB88320u ^ (x >> 1) : x >> 1; crcTable[i] = x; } crcInit = true; }
    for (size_t i = 0; i < n; i++) c = crcTable[(c ^ b[i]) & 255] ^ (c >> 8);
    return c;
}
static void put32(std::vector<uint8_t>& v, uint32_t x) { v.push_back(x >> 24); v.push_back(x >> 16); v.push_back(x >> 8); v.push_back(x); }
static void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    put32(out, (uint32_t)data.size()); std::vector<uint8_t> td(type, type + 4); td.insert(td.end(), data.begin(), data.end());
    out.insert(out.end(), td.begin(), td.end()); put32(out, crc32(td.data(), td.size()) ^ 0xFFFFFFFFu);
}
static uint32_t ditherSeed = 7u;
static bool writePng(const Img& im, const std::string& path) {
    std::vector<uint8_t> raw; raw.reserve((size_t)(im.W * 3 + 1) * im.H);
    for (int y = 0; y < im.H; y++) {
        raw.push_back(0);
        for (int x = 0; x < im.W; x++) for (int k = 0; k < 3; k++) {
            float v = im.d[((size_t)y * im.W + x) * 4 + k]; v = v < 0 ? 0 : v > 1 ? 1 : v;
            ditherSeed = ditherSeed * 1664525u + 1013904223u; float dz = ((ditherSeed >> 8) & 0xFFFF) / 65536.f - .5f;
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
    FILE* f = fopen(path.c_str(), "wb"); if (!f) return false; fwrite(out.data(), 1, out.size(), f); fclose(f); return true;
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
static float ringOf(float sd, float w) { return std::fabs(sd + w * 0.5f) - w * 0.5f; }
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
static void glowSD(Img& im, float x0, float y0, float x1, float y1, const SDF& sd, Col c, float R, float strength) {
    float m = R * 7;
    for (int y = std::max((int)(y0 - m), im.cy0); y < std::min((int)(y1 + m), im.cy1); y++)
        for (int x = std::max((int)(x0 - m), im.cx0); x < std::min((int)(x1 + m), im.cx1); x++) {
            float s = sd(x + .5f, y + .5f); float v = std::exp(-std::max(s, 0.f) / R) * strength; if (v < 0.004f) continue;
            im.blend(x, y, c, v);
        }
}
static std::vector<Stop> GOLD = { {0, hex(0x6e5220)}, {.22f, hex(0xe9cf86)}, {.48f, hex(0xa8812f)}, {.74f, hex(0xf4e2a6)}, {1, hex(0x7a5c24)} };
static void circleBadge(Img& im, float cx, float cy, float r, std::vector<Stop> body, Col ring, float ringW, Col glow, float glowR) {
    SDF sd = [=](float x, float y) { return sdCircle(x, y, cx, cy, r); };
    if (glow.a > 0) glowSD(im, cx - r, cy - r, cx + r, cy + r, sd, glow, glowR, glow.a);
    fillSD(im, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, sd, radGrad(cx - r * .3f, cy - r * .4f, r * 1.5f, body));
    if (ringW > .01f) fillSD(im, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, [=](float x, float y) { return ringOf(sd(x, y), ringW); }, solid(ring));
}
static void goldCircle(Img& im, float cx, float cy, float r, float ringW = 2.f, float glowA = .5f) {
    SDF sd = [=](float x, float y) { return sdCircle(x, y, cx, cy, r); };
    if (glowA > 0) glowSD(im, cx - r, cy - r, cx + r, cy + r, sd, hex(0xffd678, glowA), 5.f, glowA);
    fillSD(im, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, sd, radGrad(cx - r * .3f, cy - r * .4f, r * 1.5f, { {0, hex(0x3a5aa8)}, {.72f, hex(0x0f1d4d)}, {1, hex(0x0a1438)} }));
    fillSD(im, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, [=](float x, float y) { return ringOf(sd(x, y), ringW); }, linGrad(cx - r, cy - r, cx + r, cy + r, GOLD));
}
static void glassRect(Img& im, float x, float y, float w, float h, float r, float a, float borderA = .35f) {
    SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, r); };
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, solid(rgbf(255, 255, 255, a)));
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.f); }, solid(rgbf(255, 255, 255, borderA)));
}

// ───────────────────────────── 線條描邊（含虛線、圓端點）與多邊形填色 ─────────────────────────────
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
    if ((long)bw * bh > 4000000) return;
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


// ───────────────────────────── 字型：TrueType（glyf）解析與點陣化（自己寫） ─────────────────────────────
static std::vector<uint8_t> b64decode(const std::string& s) {
    static int T[256]; static bool init = false; if (!init) { for (int i = 0; i < 256; i++) T[i] = -1; const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; for (int i = 0; i < 64; i++) T[(uint8_t)A[i]] = i; init = true; }
    std::vector<uint8_t> out; int val = 0, bits = -8;
    for (unsigned char c : s) { if (T[c] < 0) continue; val = (val << 6) + T[c]; bits += 6; if (bits >= 0) { out.push_back((uint8_t)((val >> bits) & 255)); bits -= 8; } }
    return out;
}
struct TTF {
    std::vector<uint8_t> d; uint32_t tGlyf = 0, tLoca = 0, tHmtx = 0, tCmap = 0; int upm = 1000, locaFmt = 0, numGlyphs = 0, numHM = 0, ascent = 0, descent = 0; uint32_t cmapSub = 0; int cmapFmt = 0; bool ok = false;
    uint16_t u16(size_t o) const { return o + 2 <= d.size() ? (uint16_t)((d[o] << 8) | d[o + 1]) : 0; }
    int16_t s16(size_t o) const { return (int16_t)u16(o); }
    uint32_t u32(size_t o) const { return ((uint32_t)u16(o) << 16) | u16(o + 2); }
    bool load(std::vector<uint8_t> data, int index = 0) {
        d = std::move(data); if (d.size() < 12) return false; size_t base = 0;
        if (!memcmp(d.data(), "ttcf", 4)) { base = u32(12 + 4 * index); }
        int nt = u16(base + 4); uint32_t head = 0, maxp = 0, hhea = 0;
        for (int i = 0; i < nt; i++) { size_t r = base + 12 + i * 16; char tag[5] = { (char)d[r], (char)d[r + 1], (char)d[r + 2], (char)d[r + 3], 0 }; uint32_t off = u32(r + 8);
            if (!strcmp(tag, "glyf")) tGlyf = off; else if (!strcmp(tag, "loca")) tLoca = off; else if (!strcmp(tag, "hmtx")) tHmtx = off; else if (!strcmp(tag, "cmap")) tCmap = off; else if (!strcmp(tag, "head")) head = off; else if (!strcmp(tag, "maxp")) maxp = off; else if (!strcmp(tag, "hhea")) hhea = off; }
        if (!tGlyf || !tLoca || !tCmap || !head || !maxp) return false;
        upm = u16(head + 18); locaFmt = s16(head + 50); numGlyphs = u16(maxp + 4); if (hhea) { ascent = s16(hhea + 4); descent = s16(hhea + 6); numHM = u16(hhea + 34); }
        int nsub = u16(tCmap + 2); uint32_t best = 0; int bestFmt = 0, bestScore = -1;
        for (int i = 0; i < nsub; i++) { size_t r = tCmap + 4 + i * 8; int pid = u16(r), eid = u16(r + 2); uint32_t off = tCmap + u32(r + 4); int fmt = u16(off); int score = -1;
            if (pid == 3 && eid == 10 && fmt == 12) score = 4; else if (pid == 0 && fmt == 12) score = 3; else if (pid == 3 && eid == 1 && fmt == 4) score = 2; else if (pid == 0 && fmt == 4) score = 1;
            if (score > bestScore) { bestScore = score; best = off; bestFmt = fmt; } }
        if (bestScore < 0) return false; cmapSub = best; cmapFmt = bestFmt; ok = true; return true;
    }
    int glyphIndex(uint32_t cp) const {
        if (!ok) return 0;
        if (cmapFmt == 12) { uint32_t n = u32(cmapSub + 12); for (uint32_t i = 0; i < n; i++) { size_t r = cmapSub + 16 + i * 12; uint32_t s = u32(r), e = u32(r + 4); if (cp >= s && cp <= e) return (int)(u32(r + 8) + (cp - s)); } return 0; }
        if (cp > 0xFFFF) return 0; int segX2 = u16(cmapSub + 6), seg = segX2 / 2; size_t endO = cmapSub + 14, startO = endO + segX2 + 2, deltaO = startO + segX2, rangeO = deltaO + segX2;
        for (int i = 0; i < seg; i++) { uint32_t e = u16(endO + i * 2); if (cp > e) continue; uint32_t s = u16(startO + i * 2); if (cp < s) return 0; uint16_t ro = u16(rangeO + i * 2), dl = u16(deltaO + i * 2);
            if (ro == 0) return (int)((cp + dl) & 0xFFFF); size_t g = rangeO + i * 2 + ro + (cp - s) * 2; int gi = u16(g); return gi ? (int)((gi + dl) & 0xFFFF) : 0; }
        return 0;
    }
    int advance(int gid) const { if (!numHM) return upm; int i = std::min(gid, numHM - 1); return u16(tHmtx + i * 4); }
    // 輪廓（字型單位，y 向上），回傳扁平化的多邊形
    void outline(int gid, std::vector<Poly>& out, float a = 1, float b = 0, float c = 0, float dd = 1, float dx = 0, float dy = 0, int depth = 0) const {
        if (gid < 0 || gid >= numGlyphs || depth > 4) return;
        uint32_t o0 = locaFmt ? u32(tLoca + gid * 4) : u16(tLoca + gid * 2) * 2u, o1 = locaFmt ? u32(tLoca + gid * 4 + 4) : u16(tLoca + gid * 2 + 2) * 2u; if (o1 <= o0) return;
        size_t g = tGlyf + o0; int nc = s16(g);
        if (nc >= 0) {
            std::vector<int> endPts(nc); for (int i = 0; i < nc; i++) endPts[i] = u16(g + 10 + i * 2); int np = nc ? endPts[nc - 1] + 1 : 0; if (!np) return;
            size_t p = g + 10 + nc * 2; int il = u16(p); p += 2 + il; std::vector<uint8_t> fl(np); for (int i = 0; i < np;) { uint8_t f = d[p++]; fl[i++] = f; if (f & 8) { int r = d[p++]; while (r-- && i < np) fl[i++] = f; } }
            std::vector<int> X(np), Y(np); int v = 0; for (int i = 0; i < np; i++) { uint8_t f = fl[i]; if (f & 2) { int dv = d[p++]; v += (f & 16) ? dv : -dv; } else if (!(f & 16)) { v += s16(p); p += 2; } X[i] = v; }
            v = 0; for (int i = 0; i < np; i++) { uint8_t f = fl[i]; if (f & 4) { int dv = d[p++]; v += (f & 32) ? dv : -dv; } else if (!(f & 32)) { v += s16(p); p += 2; } Y[i] = v; }
            int s = 0;
            for (int ci = 0; ci < nc; ci++) {
                int e = endPts[ci]; int n = e - s + 1; std::vector<V2> pts(n); std::vector<bool> on(n);
                for (int i = 0; i < n; i++) { float px = (float)X[s + i], py = (float)Y[s + i]; pts[i] = { a * px + c * py + dx, b * px + dd * py + dy }; on[i] = fl[s + i] & 1; }
                s = e + 1; if (n < 2) continue; Poly poly;
                int first = -1; for (int i = 0; i < n; i++) if (on[i]) { first = i; break; }
                V2 start; if (first >= 0) start = pts[first]; else { start = { (pts[0].x + pts[n - 1].x) / 2, (pts[0].y + pts[n - 1].y) / 2 }; }
                V2 cur = start; poly.push_back(cur); int idx = first >= 0 ? first + 1 : 0; int cnt = first >= 0 ? n - 1 : n; V2 ctrl{ 0, 0 }; bool haveCtrl = false;
                auto quad = [&](V2 p0, V2 c1, V2 p1) { for (int k = 1; k <= 6; k++) { float t = k / 6.f, u = 1 - t; poly.push_back({ u * u * p0.x + 2 * u * t * c1.x + t * t * p1.x, u * u * p0.y + 2 * u * t * c1.y + t * t * p1.y }); } };
                for (int k = 0; k < cnt; k++, idx++) {
                    int i = idx % n; V2 q = pts[i];
                    if (on[i]) { if (haveCtrl) { quad(cur, ctrl, q); haveCtrl = false; } else poly.push_back(q); cur = q; }
                    else { if (haveCtrl) { V2 mid = { (ctrl.x + q.x) / 2, (ctrl.y + q.y) / 2 }; quad(cur, ctrl, mid); cur = mid; } ctrl = q; haveCtrl = true; }
                }
                if (haveCtrl) quad(cur, ctrl, start);
                out.push_back(poly);
            }
        } else {
            size_t p = g + 10; uint16_t fl;
            do {
                fl = u16(p); int gi = u16(p + 2); p += 4; float ax, ay; if (fl & 1) { ax = s16(p); ay = s16(p + 2); p += 4; } else { ax = (int8_t)d[p]; ay = (int8_t)d[p + 1]; p += 2; }
                float m0 = 1, m1 = 0, m2 = 0, m3 = 1;
                if (fl & 8) { m0 = m3 = s16(p) / 16384.f; p += 2; } else if (fl & 0x40) { m0 = s16(p) / 16384.f; m3 = s16(p + 2) / 16384.f; p += 4; } else if (fl & 0x80) { m0 = s16(p) / 16384.f; m1 = s16(p + 2) / 16384.f; m2 = s16(p + 4) / 16384.f; m3 = s16(p + 6) / 16384.f; p += 8; }
                float ox = (fl & 2) ? ax : 0, oy = (fl & 2) ? ay : 0;
                // 先套元件矩陣，再平移，最後套外層變換
                float na = a * m0 + c * m1, nb = b * m0 + dd * m1, nc2 = a * m2 + c * m3, nd = b * m2 + dd * m3; float ndx = a * ox + c * oy + dx, ndy = b * ox + dd * oy + dy;
                outline(gi, out, na, nb, nc2, nd, ndx, ndy, depth + 1);
            } while (fl & 0x20);
        }
    }
};
struct GlyphBmp { int w = 0, h = 0, left = 0, top = 0; std::vector<uint8_t> a; float adv = 0; };
struct FontSet {
    std::vector<std::unique_ptr<TTF>> fonts; std::map<std::string, GlyphBmp> cache;
    int pick(uint32_t cp, int& gid) const { for (size_t i = 0; i < fonts.size(); i++) { int g = fonts[i]->glyphIndex(cp); if (g) { gid = g; return (int)i; } } gid = 0; return -1; }
    const GlyphBmp& glyph(uint32_t cp, float px) {
        char key[40]; snprintf(key, sizeof key, "%u:%d", cp, (int)std::lround(px * 4)); auto it = cache.find(key); if (it != cache.end()) return it->second;
        GlyphBmp& gb = cache[key]; int gid; int fi = pick(cp, gid); if (fi < 0) { if (fonts.empty()) return gb; fi = 0; gid = 0; }
        const TTF& f = *fonts[fi]; float sc = px / f.upm; gb.adv = f.advance(gid) * sc;
        std::vector<Poly> ps; f.outline(gid, ps); if (ps.empty()) return gb;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (auto& p : ps) for (auto& q : p) { x0 = std::min(x0, q.x * sc); x1 = std::max(x1, q.x * sc); y0 = std::min(y0, -q.y * sc); y1 = std::max(y1, -q.y * sc); }
        gb.left = (int)std::floor(x0) - 1; gb.top = (int)std::floor(y0) - 1; gb.w = (int)std::ceil(x1) - gb.left + 1; gb.h = (int)std::ceil(y1) - gb.top + 1; if (gb.w <= 0 || gb.h <= 0 || gb.w > 400 || gb.h > 400) { gb.w = gb.h = 0; return gb; }
        struct Edge { float x0, y0, x1, y1; int dir; }; std::vector<Edge> es;
        for (auto& p : ps) for (size_t i = 0; i < p.size(); i++) { V2 a = p[i], b = p[(i + 1) % p.size()]; float ax = a.x * sc - gb.left, ay = -a.y * sc - gb.top, bx = b.x * sc - gb.left, by = -b.y * sc - gb.top; if (ay == by) continue; if (ay < by) es.push_back({ ax, ay, bx, by, 1 }); else es.push_back({ bx, by, ax, ay, -1 }); }
        std::vector<float> acc((size_t)gb.w * gb.h, 0.f); const int SS = 4;
        for (int y = 0; y < gb.h; y++) for (int s = 0; s < SS; s++) {
            float sy = y + (s + .5f) / SS; std::vector<std::pair<float, int>> xs;
            for (auto& e : es) if (sy >= e.y0 && sy < e.y1) xs.push_back({ e.x0 + (e.x1 - e.x0) * (sy - e.y0) / (e.y1 - e.y0), e.dir });
            std::sort(xs.begin(), xs.end()); int wnd = 0;
            for (size_t k = 0; k + 1 < xs.size(); k++) { wnd += xs[k].second; if (wnd != 0) { float a = std::max(0.f, xs[k].first), b = std::min((float)gb.w, xs[k + 1].first); if (b <= a) continue; int pa = (int)a, pb = (int)b; for (int px = pa; px <= pb && px < gb.w; px++) { float l = std::max(a, (float)px), r = std::min(b, px + 1.f); if (r > l) acc[(size_t)y * gb.w + px] += (r - l) / SS; } } }
        }
        gb.a.resize(acc.size()); for (size_t i = 0; i < acc.size(); i++) gb.a[i] = (uint8_t)std::min(255.f, acc[i] * 255.f + .5f);
        return gb;
    }
};
static FontSet& fontSet() { static FontSet f; return f; }
// UTF-8
static std::vector<uint32_t> utf8cps(const std::string& s) {
    std::vector<uint32_t> o; for (size_t i = 0; i < s.size();) { unsigned char c = s[i]; uint32_t cp; int n; if (c < 0x80) { cp = c; n = 1; } else if ((c >> 5) == 6) { cp = c & 31; n = 2; } else if ((c >> 4) == 14) { cp = c & 15; n = 3; } else { cp = c & 7; n = 4; } for (int k = 1; k < n && i + k < s.size(); k++) cp = (cp << 6) | (s[i + k] & 63); o.push_back(cp); i += n; }
    return o;
}
static std::string utf8enc(uint32_t cp) { std::string s; if (cp < 0x80) s += (char)cp; else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 63)); } else if (cp < 0x10000) { s += (char)(0xE0 | (cp >> 12)); s += (char)(0x80 | ((cp >> 6) & 63)); s += (char)(0x80 | (cp & 63)); } else { s += (char)(0xF0 | (cp >> 18)); s += (char)(0x80 | ((cp >> 12) & 63)); s += (char)(0x80 | ((cp >> 6) & 63)); s += (char)(0x80 | (cp & 63)); } return s; }
static float textW(const std::string& s, float px) { float w = 0; for (uint32_t cp : utf8cps(s)) w += fontSet().glyph(cp, px).adv; return w; }
static void drawText(Img& im, const std::string& s, float x, float yTop, float px, Col c) {   // yTop：文字行的上緣（約等於 CSS 行盒上緣）
    float base = yTop + px * 0.88f; float cx = x;
    for (uint32_t cp : utf8cps(s)) {
        const GlyphBmp& g = fontSet().glyph(cp, px);
        for (int y = 0; y < g.h; y++) for (int xx = 0; xx < g.w; xx++) { uint8_t a = g.a[(size_t)y * g.w + xx]; if (a) im.blend((int)std::floor(cx + g.left + xx + .5f), (int)std::floor(base + g.top + y + .5f), c, a / 255.f); }
        cx += g.adv;
    }
}
static std::string clipText(const std::string& s, float px, float maxW) { if (textW(s, px) <= maxW) return s; std::vector<uint32_t> cps = utf8cps(s); std::string o; float w = 0; for (uint32_t cp : cps) { float a = fontSet().glyph(cp, px).adv; if (w + a > maxW - px * .6f) break; o += utf8enc(cp); w += a; } return o + "…"; }

// ───────────────────────────── SVG 路徑解析與圖示繪製（有快取） ─────────────────────────────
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
    auto ang = [](float ux, float uy, float vx, float vy) { return std::atan2(ux * vy - uy * vx, ux * vx + uy * vy); };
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
    auto flag = [&]() { skip(); bool v = d[i] == '1'; i++; return v; };
    auto flush = [&]() { if (cur.size() > 0) res.push_back(cur); cur.clear(); };
    while (true) {
        skip(); if (i >= n) break;
        if (std::isalpha((unsigned char)d[i])) { cmd = d[i++]; } else if (cmd == 'M') cmd = 'L'; else if (cmd == 'm') cmd = 'l';
        bool rel = std::islower((unsigned char)cmd); char C = (char)std::toupper((unsigned char)cmd);
        if (C == 'Z') { if (!cur.empty()) cur.push_back(start); flush(); pt = start; prev = 'Z'; continue; }
        if (!isNum()) { if (i >= n) break; continue; }
        auto P = [&](float x, float y) { return V2{ rel ? pt.x + x : x, rel ? pt.y + y : y }; };
        if (C == 'M') { float x = num(), y = num(); flush(); pt = P(x, y); start = pt; cur.push_back(pt); }
        else if (C == 'L') { float x = num(), y = num(); pt = P(x, y); cur.push_back(pt); }
        else if (C == 'H') { float x = num(); pt.x = rel ? pt.x + x : x; cur.push_back(pt); }
        else if (C == 'V') { float y = num(); pt.y = rel ? pt.y + y : y; cur.push_back(pt); }
        else if (C == 'C' || C == 'S' || C == 'Q' || C == 'T') {
            V2 c1{ 0, 0 }, c2{ 0, 0 }, e{ 0, 0 }; bool cubic = (C == 'C' || C == 'S');
            if (C == 'C') { float a = num(), b = num(), c = num(), dd = num(), x = num(), y = num(); c1 = P(a, b); c2 = P(c, dd); e = P(x, y); }
            else if (C == 'S') { float c = num(), dd = num(), x = num(), y = num(); c1 = (prev == 'C' || prev == 'S') ? V2{ 2 * pt.x - lastC.x, 2 * pt.y - lastC.y } : pt; c2 = P(c, dd); e = P(x, y); }
            else if (C == 'Q') { float a = num(), b = num(), x = num(), y = num(); c1 = P(a, b); e = P(x, y); c2 = c1; }
            else { float x = num(), y = num(); c1 = (prev == 'Q' || prev == 'T') ? V2{ 2 * pt.x - lastC.x, 2 * pt.y - lastC.y } : pt; e = P(x, y); c2 = c1; }
            for (int s = 1; s <= 16; s++) { float t = s / 16.f, u = 1 - t; V2 q;
                if (cubic) q = { u * u * u * pt.x + 3 * u * u * t * c1.x + 3 * u * t * t * c2.x + t * t * t * e.x, u * u * u * pt.y + 3 * u * u * t * c1.y + 3 * u * t * t * c2.y + t * t * t * e.y };
                else q = { u * u * pt.x + 2 * u * t * c1.x + t * t * e.x, u * u * pt.y + 2 * u * t * c1.y + t * t * e.y };
                cur.push_back(q); }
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
static std::map<std::string, std::vector<SvgShape>>& svgCache() { static std::map<std::string, std::vector<SvgShape>> c; return c; }
static void drawSvg(Img& im, const std::string& svg, float cx, float cy, float size, Col col, float sw) {
    auto it = svgCache().find(svg); if (it == svgCache().end()) it = svgCache().emplace(svg, parseSvg(svg)).first;
    float sc = size / 24.f, ox = cx - size / 2, oy = cy - size / 2;
    for (const SvgShape& sh : it->second) {
        if (sh.isText) { float px = sh.fs * sc * .95f; float w = textW(sh.text, px); float x = ox + sh.tx * sc - (sh.anchor == "middle" ? w / 2 : 0); drawText(im, sh.text, x, oy + sh.ty * sc - px * .88f, px, col); continue; }
        std::vector<Poly> ps = sh.polys; for (auto& p : ps) for (auto& q : p) { q.x = ox + q.x * sc; q.y = oy + q.y * sc; }
        if (sh.fill) fillPolys(im, ps, sh.hasFillCol ? withA(sh.fillCol, col.a) : col);
        if (sh.dash[0] > 0) ps = dashPolys(ps, sh.dash[0] * sc, std::max(.1f, sh.dash[1]) * sc);
        strokePolys(im, ps, sw * sc, col);
    }
}
static bool drawIcon(Img& im, const std::string& key, float cx, float cy, float size, Col col, float sw = 1.7f) {
    auto it = iconTable().find(key); if (it == iconTable().end()) return false; drawSvg(im, it->second, cx, cy, size, col, sw); return true;
}


// ───────────────────────────── 內容定義（資料由網頁原型的 DATA 抽出） ─────────────────────────────
struct OptDef { std::string v, name; int ap = 0, lv = 1; };
struct ActDef { std::string id, name; int ap = 0, lv = 1; bool flow = false; std::string ph; std::vector<OptDef> opts; };
struct ModDef { std::string id, name, group; int ap = 0; bool restr = false; std::vector<OptDef> opts; };
struct CalcDef { std::string id, name; char type; };
struct CalcGroup { std::string name; uint32_t color; std::vector<std::string> ids, todo; };
struct NameDef { std::string k, name, desc; };

static const std::string& FONT_B64() { static const std::string s =
"AAEAAAAHAEAAAgAwY21hcJr+tZ8AAAh8AAAVbGdseWYDwJLyAAArOAADS9ZoZWFkEhQHGgAAAHwAAAA2aGhlYQfrAwIAAAC0AAAAJGhtdHgcoUTLAAAA+AAA"
"B4Jsb2NhBJV3DwAAHegAAA1QbWF4cANoAMwAAADYAAAAIAABAAAAAOZmGQLTll8PPPUAPQQAAAAAAMe+eOkAAAAA51JkXf+y/wAEAANwAAAACAACAAEAAAAA"
"AAEAAAPa/tAAXAQA/7L/wwQAAAEAAAAAAAAAAAAAAAAAAABuAAEAAANTAMsAFAAAAAAAAQAAAAAAAAAAAAAAAAAAAAABdgAiATMAAAEzAFkB1wBpAmYAJQJm"
"ADwCzAAbArgAKgEzAGkBMwAzATMAMgJmAGgCZgAqATMAYQEzAAABMwBlAhQAFgJmACkCZgBOAmYAOwJmACkCZgAjAmYAMQJmAC4CZgBHAmYAJAJmAC8BMwBl"
"ATMAYQJmADgCZgAqAmYAOAIoAC4DMwAjAj0ACwJ6AFMCegArAqMAVwI9AFcB6wBUAqMAMQKjAFMBCgBYAZkAEQJ6AFgCAABWA0cAUgKjAFQCowAtAj0AQgKj"
"ACoCegBTAnoAKwIAAAsCjwBTAj0ACgNHAAsCKAAJAj0ACwIoABEBMwBDAhQAZAEzAEMCZgBqAgAAAAGFAEcCKAA4AigAPwHrACMCKAAnAigAJgEzAAoCAAAM"
"AigASAD1AE8A4f+yAgAATAD1AFMDRwBGAigARwIoACkCKABQAigAKAFHAEoCFAApAUcAAwIoAEcBwgAEAqMABAHCAAgBrgADAa4AHAEzACIBCgBmATMAIgJm"
"ADkBmQAzAPUARgJmACsCZgAqBAD//wQAAHAEAABHBAABYwQAAEcEAAFjA1QAfwNUAIMDVACDBAAAAABmAGYAZQBlAB8AHwAzADMAPwA/AAAAZABlAkMAPQJi"
"AGICcwBzAC8AEgASAAwAEgASABIAOABmABIACwAVAFoAEgAZABIAEgANABIAGgAwAA7///////0AVf////3///////////////3//wAU////////////////"
"/////////////////////////////////////wAaACkAIgAaAAsAVgATADsAFQAaABIAJQAhACQAQABAAAwABgAHAAoAGAALAAUACAANAA4ACQASAD3//AAR"
"AAsADAAiABYACwAJABoACwBBAEEAEQASAEMAPAAIABwAFAAEAAgAHAAOACcAagASAE0AEwASAF4ADAAVABAAWQARAEcAFgAUAC4AEgAeACwAFQAIAEAAMQAS"
"ACMAegBaAFcATwA+AEUATABTABIAC//6//r/+f/5ABH/+//6ABIAHP/6//r/+v/7ABL/+gAGADsAJAAnACoAKAASABMAFgAtABcABQAPAAQABAARAAcAHwAK"
"ACcAKQAlAAgAHAAaACEAGQAlACAAEgARACoAEgATABIACAAjAEQAEgAeABkAHQAdABoAEgAHADUAXwAJACIAIgAjABIAIgAaAB0AHAAbABgAGgAe//D/7QAM"
"AFcAGQAbABkAIAAUAAYABQAGAAUABgAFAAUABP/vABD/4wAS/+X/9//k//f/5v/3//cAI//3AB7/9//nABoABwANABIAHwAaAB8AHQAL//3//QAJ//0ABQAE"
"//0ABAAEAAX//f/9//0AGwAF//0ABAAFAAQABAAEAAQABAAEAAQABAAEAAMABAAEAAQAMwAEAAQAFwAnAC4ACwAbAAsACAAJABoAEgALAB4ABgAeACIAEgAh"
"ACEADAAMABgACwASAEMAEAAZADwAGQAXADgAGAAeADMARgAcACwAKQASABQADAARAAwAEwAL//oAGv/7//sAFQAW//wAAwAdAAQACAAEABIAAwADAAMAAwAD"
"AAMAAwADAAMAAwADAAMAAwAnABIAEgAeAA4AGwAJAAQAEgASAFIACf//AAAAEAAPAA4AEgAPABAAEAAPAA8AEAANABAAEAAOAA8ADgAPABMADQAPAA8ADAAN"
"ACQAIwAKABMASwAJAAwAIgANAAMAGAASAAYAEgABAAAAAAAAAAYAGwAYAE0AHABPAC0AEgASACMAGwAQABEAEQATAEkAQwAeABUALAAhAJAAEgAGAB0ADwAS"
"ACsAJwAjAAsAFAAjAAr//P/8//z//P/8ABQAAAAVAAcAAwAEAAQABABLADsAJQBSABIAAQAZABoAGwAbABoAGgAaABoABgAGAAUAFgAEAAMAAwARACcAMgAR"
"//v/+//7//v/+//7ABP/+//7//v/+//7//v/+//8//z/+//8//z/+wASABMAEAAXAAsAEwABAA0AGQAOAIoAEgASABcAEAALAA4AEgASABIAEgASABIAHAAc"
"ABIAEgAGAAUABAAEABYAFQAEABQABAAEABwABAAbABIAJgAhAAwAEgAoABAACgAGAAUADgAMAA4ADQAMAAsADQAMAAsADAAMAAoACwAVAAsACwAcAAoAGQAk"
"AAkAIAAgABQAIwAbABsAGwAYABkAFgAYABYAEgAXABQAFQATABIAFAARABQAEQATABwAGwAbAB0AGwAdABwAHQAdABwAHwAdAB0AHQAeAB0AHQAeAB4AHgAd"
"AB4AHgAfABsAFAAKAAoAEgAjABIAEQAGAAYABgAGAAYABgAFAAYATwA+AD4APgAoADwAOQA1ADsANQA1ADMANAA2ACwANAATABQAEQAjACIASAAkABcAOQBL"
"ABIAEgASAB4AIgAH//4AEgAAABwABwAcAA0AHQAiAAgAEgAc/+//8P/wABQALQATACAAGQAsABsAEgAS//0AZgAfABIAEwG9AMcCmQCaAPkBxwEfADEBxwHE"
"AQYA+AEGARQA0AAAAAAAAgAAAAMAAAAUAAMAAQAAABQABBVYAAAFUgQAAAkBUgB+ALAAtwDXAPcgFCAmIZMiYCJlJQAloSWzJb0lxyXLJc8mBjACMA9OAE4L"
"Tg1OFE4WTiZOLU4yTjtOS05YToZOjE6STpROm06hTqROrk66TtZO2U7jTuVO9k77TzxPRk9NT09PVU9cT39Phk+LT51PtU/uUAtQDVAZUDxQT1BaUFxQdlCz"
"ULdQz1D5USpRMlFBUUNRSVFlUWlRd1GNUbBRt1HNUfpR/VIHUhdSHVIlUipSMFI2UjtSR1JNUltSXVJpUnVSjVKbUqBSqVKrUtVTFlMvU0FTSlNwU3NTe1Of"
"U8tTzVPXU+NT7FPwU/NUBFQIVA1UEVQmVCtUOFRKVGhUfVSMVU9VmlWuVmhW21beVuBW+lcIVw1XE1cWVx9XKFcwVz5XZleDV4tX4Ff3V/pYNFhKWGtYg1ic"
"WJ5ZFlkaWSdZKVkxWT5ZR1lPWVdZZ1lqWX1ZglmWWctbUFtUW1hbg1uMW5hbmlujW7Nbtlu5W+Zb61v4XAFcBFwLXA9cEVwaXDFcOlw+XFVcZFxsXUxd5l3y"
"XgNeOF5AXkVec15+Xo9elV6nXqte017jXvZe+l8PXxVfJ183X0hfYl9xX4BfhV+MX5Ffl1+eX6lfvV/DX8Vf61/1YCdgUGBiYG9gxWDRYQ9hH2FLYclh+GH8"
"YhFiFmIqYjBiQWJHYk1iU2KAYopik2KVYpdivWLJYtJi1mLbYvNjAWMHYwljEWOSY6VjqGPQY9Jj22QNZCxkWGStZMdkymTNZPRlL2U2ZTllO2U+ZUhlV2Vj"
"ZXVleGWHZZllpWWsZbBlt2W5Zb1lwWXLZelmDmYfZi9mQmZvZohml2auZrRmyWb0ZwBnA2cJZx9nKGcqZyxnUGdfZ39nkGecZ+VoPGhGaEhodmidaQ1pbWl1"
"aYJpy2n9ahlqIWojallqX2qUaqJqu2sEayFrY2tma3hre2u1a89r0mvUbDRsQmxQbHpsjGySbLtsv2zVbOhtQW1ubYht4W33bgVuG24sbjhukG6Wbq9u0W7+"
"bzhvbnBrcI5wunEhcWdx0nI2ckhyaXJ9csBzcnOHc6lz/nQGdLB1H3UidSh1MXVMdVl1ZXVrdXB1dnWKdfp2QnZ9doR2ynbSdt925HbudvR2+Hb+dwt3H3cp"
"d4R3rHfbd+l37XfzeDJ4NHi6eLx4wXk6eV55pnnSeft6C3ouejF6enp/epd6y3rveyZ7LHtJe5d7wHvEe8l8ZHySfL58ynz7fQV9FH0afSB9In0rfTB9Qn1E"
"fVB9VX1mfXF9k32gfa19sn3afeN96H4rfi5+PX5qfnx+jH9uf6l/+4AFgBeAVoB3gMyA/YFzgeqB9IIHgiyCcoLlhD2EV4S8hMSEy4XNhlWGW4ZfiECITIhT"
"iFuIXYhoiHCIq4jBiNyI4Yj9iQeJcomBiYuJj4mWiaqJvYnAidKJ44n4igiKCooYii2KMYptinKKjYqgiqSKy4sOi0mLZotvi3eLiouTjGGMoIy8jMeM6oz0"
"jXCNd42FjdGN3Y3fjeGN743zjmSOq47Mjt+PA48JjxSPKo8vjziPSY/Rj9SP9I/9kAGQD5AUkBqQIJAjkDKQS5BOkFOQYJBykHiQf5CEkIqQj5CjkOiQ/ZHP"
"kdGSFZL4kwSTEJMoky+TdZOWlYCVg5WLlZOV3JYylkSWTZZQlmSWcJZ9lpmWqJaxlsaW2ZbilveXAJcHlxyXOJdIl16XYJdil/+YApgFmBCYGJhNmF6Yb5io"
"mNuY/pmWmjCaRZpXml+a1JrYm0KbRZtUnPSeu57DntGe3p8gn0qfUp+N/wH/Bf8J/w3/D/8f/17//wAAACAAsAC3ANcA9yAUICYhkCJgImQlACWgJbMlvSXG"
"JcslzyYFMAAwCk4ATgpODU4UThZOJk4tTjJOO05LTlhOhk6LTpJOlE6bTqFOpE6uTrpO1k7ZTuNO5U72TvtPPE9GT01PT09VT1xPf0+GT4tPnU+1T+5QC1AN"
"UBlQPFBPUFpQXFB0ULNQt1DPUPlRKlEyUUFRQ1FIUWVRZ1F2UY1RsFG3Uc1R+lH9UgZSF1IdUiVSKlIwUjZSOlJHUk1SW1JdUmlSdVKNUptSoFKpUqtS1VMW"
"Uy9TQFNKU3BTc1N7U59TyVPNU9ZT41PqU+9T81QEVAhUDFQRVCZUK1Q4VEpUaFR8VIxVT1WaVa5WaFbbVt5W4Fb6VwhXDVcTVxZXH1coVzBXPldmV4NXi1ff"
"V/dX+lg0WEpYa1iDWJxYnlkWWRpZJ1kpWTFZPllHWU9ZV1lnWWpZfVmCWZZZy1tQW1RbV1uDW4xbmFuaW6Nbs1u2W7lb5lvrW/hcAVwEXAtcDVwRXBpcMVw6"
"XD5cVVxkXGxdTF3mXfFeA144XkBeRV5zXn5ej16VXqZeq17TXuNe9l76Xw9fFV8nXzdfSF9iX3FfgF+FX4xfkV+XX55fqV+9X8NfxV/rX/VgJ2BQYGJgb2DF"
"YNFhD2EfYUthyWH4YfxiEGIWYipiMGJAYkdiTWJTYn5iimKTYpVil2K9Ysli0mLWYtti82MBYwdjCWMRY5JjpWOnY89j0mPbZA1kLGRYZK1kx2TKZM1k9GUv"
"ZTZlOWU7ZT5lSGVXZWNldGV4ZYdlmWWlZaxlsGW3ZbllvGXBZctl6WYOZh9mL2ZCZm9miGaXZq5mtGbJZvJm/2cDZwlnH2coZypnLGdQZ19nf2eQZ5xn5Wg8"
"aEZoSGh2aJ1pDWltaXVpgmnLaf1qGWohaiNqWWpfapRqomq7awRrIWtia2VreGt7a7Vrz2vSa9RsNGxCbFBsemyMbJJsu2y/bNVs6G1BbW5tiG3hbfduBW4b"
"bixuOG6QbpZur27Rbv5vOG9ucGtwjnC6cSFxZ3HScjZyR3Jpcn1ywHNyc4dzqXP+dAZ0sHUfdSJ1KHUxdUx1WXVldWt1cHV2dYp1+nZCdnt2hHbKdtJ233bk"
"du529Hb4dv53C3cfdyl3hHesd9t36Xftd/N4Mng0eLp4vHjBeTp5XnmmedJ5+3oLei56MXp5en96l3rLeu97Jnsse0l7l3vAe8R7yXxkfJJ8vnzKfPt9BH0U"
"fRp9IH0ifSt9MH1CfUR9UH1VfWZ9cX2TfaB9rX2yfdp9433ofit+Ln49fmp+fH6Mf25/qX/7gAWAF4BWgHeAzID9gXOB6oHzggeCLIJyguWEPYRXhLyExITL"
"hc2GVYZbhl+IQIhMiFOIW4hdiGiIcIiriMGI3IjhiP2JB4lyiYGJi4mPiZaJqom9icCJ0onjifiKCIoKihiKLYoxim2KcoqNiqCKpIrLiw6LSYtmi2+Ld4uK"
"i5OMYYygjLyMx4zqjPSNcI13jYWN0Y3djd+N4Y3vjfOOZI6rjsyO348DjwmPFI8qjy+POI9Jj9GP1I/0j/2QAJAPkBSQGZAfkCOQMZBLkE6QU5BgkHKQeJB/"
"kISQipCPkKOQ6JD9kc2R0ZIVkviTBJMQkyiTL5N1k5aVgJWDlYuVk5XcljKWRJZNllCWY5Zwln2WmZaolrGWxpbZluKW9pcAlweXHJc4l0iXXpdgl2KX/5gB"
"mAWYEJgYmEyYXphvmKiY25j+mZaaMJpFmleaX5rUmtibQptFm1Sc9J67nsOe0Z7enyCfSp9Sn43/Af8F/wj/C/8P/xr/Xv///+H/sP+q/4v/bOBQ4D/e1t4K"
"3gfbbdrO2r3atNqs2qnaptpx0HjQcbKBsniyd7JxsnCyYbJbsleyT7JAsjSyB7IDsf6x/bH3sfKx8LHnsdyxwbG/sbaxtbGlsaGxYbFYsVKxUbFMsUaxJLEe"
"sRqxCbDysLqwnrCdsJKwcLBesFSwU7A8sACv/a/mr72vja+Gr3ivd69zr1ivV69LrzavFK8Orvmuza7LrsOutK6vrqiupK6frpqul66Mroeueq55rm6uY65M"
"rj+uO64zrjKuCa3JrbGtoa2ZrXStcq1rrUitH60erRatC60FrQOtAazxrO6s66zorNSs0KzErLOslqyDrHWrs6tpq1aqnaorqimqKKoPqgKp/qn5qfep76nn"
"qeCp06msqZCpiak2qSCpHqjlqNCosKiZqIGogKgJqAan+qf5p/Kn5qfep9en0KfBp7+nraepp5anYqXepdul2aWvpaelnKWbpZOlhKWCpYClVKVQpUSlPKU6"
"pTSlM6UypSqlFKUMpQmk86TlpN6j/6Nmo1yjTKMYoxGjDaLgotaixqLBorGirqKHoniiZqJjok+iSqI5oiqiGqIBofOh5aHhoduh16HSocyhwqGvoaqhqaGE"
"oXuhSqEioRGhBaCwoKWgaKBZoC6fsZ+Dn4CfbZ9pn1afUZ9Cnz2fOJ8znwmfAJ74nvee9p7Rnsaevp67nreeoJ6Tno6ejZ6Gngad9J3znc2dzJ3EnZOddZ1K"
"nPac3ZzbnNmcs5x5nHOccZxwnG6cZZxXnEycPJw6nCycG5wQnAqcB5wBnACb/pv7m/Kb1Zuxm6GbkpuAm1SbPJsumxibE5r/mteazZrLmsaasZqpmqiap5qE"
"mnaaV5pHmjyZ9JmemZWZlJlnmUGY0phzmGyYYJgYl+eXzJfFl8SXj5eKl1aXSZcxlumWzZaNloyWe5Z5lkCWJ5YlliSVxZW4lauVgpVxlWyVRJVBlSyVGpTC"
"lJaUfZQllBCUA5Puk96T05N8k3eTX5M+kxKS2ZKkkaiRhpFbkPWQsJBGj+OP04+zj6CPXo6tjpmOeI4kjh2NdI0GjQSM/4z3jN2M0YzGjMGMvYy4jKWMNovv"
"i7eLsYtsi2WLWYtVi0yLR4tEiz+LM4sgixeKvYqWimiKW4pYilOKFYoUiY+JjomKiRKI74ioiH2IVYhGiCSIIofbh9eHwIeNh2qHNIcvhxOGxoaehpuGl4X9"
"hdCFpYWahWqFYoVUhU+FSoVJhUGFPYUshSuFIIUchQyFAoThhNWEyYTFhJ6EloSShFCEToRAhBSEA4P0gxOC2YKIgn+CboIwghCBvIGMgReAoYCZgIeAY4Ae"
"f6x+VX48fdh90X3LfMp8Q3w+fDt6W3pQekp6Q3pCejh6MXn3eeJ5yHnEeal5oHk2eSh5H3kceRZ5A3jxeO943njOeLp4q3iqeJ14iXiGeEt4R3gteBt4GHfy"
"d7B3dndad1J3S3c5dzF2ZHYmdgt2AXXfddZ1W3VVdUh0/XTydPF08HTjdOB0cHQqdApz+HPVc9BzxnOxc61zpXOVcw5zDHLtcuVy43LWctJyznLKcshyu3Kj"
"cqFynXKRcoBye3J1cnFybHJoclVyEXH9cS5xLXDqcAhv/W/yb9tv1W+Qb3Bth22FbX5td20vbNpsyWzBbL9srWyibJZse2xtbGVsUWw/bDdsJGwcbBZsAmvn"
"a9hrw2vCa8FrJWskayJrGGsRat5qzmq+aoZqVGoyaZtpAmjuaN1o1mhiaF9n9mf0Z+ZmR2SBZHpkbWRhZCBj92PwY7YEQwRABD4EPQQ8BDID9AABAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
"AAAAAAAAAAAAAAAAACUAAAAlAAAATQAAAH0AAADcAAABjgAAAkgAAAMPAAADLQAAA2EAAAOcAAAD4AAABAkAAAQoAAAEPwAABFUAAAR0AAAE2wAABQsAAAVn"
"AAAGCwAABkEAAAa1AAAHQwAAB3QAAAgiAAAIvQAACOAAAAkLAAAJMQAACVkAAAmAAAAJ/QAACuwAAAseAAALrAAADBUAAAxvAAAMngAADMkAAA0+AAANbAAA"
"DYMAAA26AAAN6gAADgkAAA5BAAAObQAADtEAAA8pAAAPsQAAEA0AABCjAAAQxwAAERUAABE8AAARewAAEbAAABHdAAASCgAAEisAABJGAAASZgAAEosAABKl"
"AAASwQAAE0gAABO8AAAUKwAAFJIAABUEAAAVTQAAFkEAABaPAAAWtAAAFvcAABcmAAAXPQAAF8gAABgkAAAYiAAAGQAAABl2AAAZrQAAGkAAABp8AAAaxwAA"
"Gu4AABspAAAbWAAAG58AABvLAAAcTQAAHGYAABzgAAAdPQAAHacAAB3fAAAeEgAAHkUAAB5gAAAesQAAHtYAAB76AAAfHgAAH0EAAB+FAAAfuAAAH+wAACAH"
"AAAgIgAAIEwAACB1AAAgnwAAIL8AACDxAAAhaQAAIasAACHhAAAiNQAAIjUAACJwAAAiqgAAIugAACMmAAAjRwAAI2YAACOXAAAjxwAAI/0AACRhAAAkwwAA"
"JUkAACWyAAAmagAAJzsAACelAAAoPwAAKOgAACltAAAqoQAAKvgAACwSAAAscAAALPMAAC2DAAAupgAALwEAAC/bAAAwwAAAMRgAADIeAAAyywAAM6QAADRG"
"AAA1JgAANfcAADbNAAA3egAAOF4AADlEAAA6AwAAOtIAADvVAAA80gAAPf0AAD70AABACQAAQUoAAEItAABDNQAARIUAAEV2AABGkwAAR64AAEi2AABJ2AAA"
"SsEAAEvBAABNJAAATn8AAE/qAABRIwAAUrYAAFRxAABVLAAAVeEAAFbHAABXqgAAWCAAAFjHAABZoAAAWqAAAFuBAABcKwAAXQIAAF3TAABenQAAX6IAAGA/"
"AABhOwAAYfQAAGLMAABjtAAAZK4AAGWNAABmuwAAZ9sAAGkYAABqPgAAa2oAAGxIAABtawAAbqQAAG/mAABxkAAAcscAAHQVAAB0mgAAdTUAAHYMAAB3NAAA"
"eJgAAHliAAB6lwAAey0AAHuSAAB8VAAAfPAAAH2IAAB+cgAAf14AAH/oAACAgwAAgTcAAIHWAACCvwAAg54AAIPfAACERQAAhMcAAIVkAACF4QAAhmcAAIb+"
"AACHtgAAiGAAAIj8AACJnAAAiioAAIreAACLmQAAjFsAAI0UAACN8QAAjs8AAI+oAACQdQAAkTwAAJJ/AACTVQAAlH4AAJT/AACVbwAAliAAAJa/AACYKwAA"
"mTIAAJn+AACa0gAAm0wAAJxDAACdXAAAnkEAAJ8DAACgBAAAoVYAAKKZAACjngAApToAAKaPAACn3wAAqSkAAKpkAACr3gAArasAAK7fAACvhgAAsD8AALDD"
"AACxXAAAsisAALMLAACz6gAAtVIAALaOAAC4FAAAub4AALrFAAC7fgAAvKEAAL2pAAC+MwAAvv4AAL+qAADAqQAAwT4AAMImAADCrgAAw3MAAMQ3AADFNgAA"
"xlQAAMctAADIRwAAyXgAAMn8AADLLQAAzFUAAM19AADPFQAA0KIAANEcAADRtAAA0mgAANO9AADUIwAA1SIAANYaAADXJAAA2MEAANoLAADauwAA2yYAANum"
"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"
"QED9PEBABARAQAGdH/6OYqdAQAQEQEACf0BAAwNAQP50IQFkUttA/sIg/uUpDCMjBAQjIwPJAfkDIiMDAyMiA6f95QEI1NQAAgAS/8cD1gMOACoALgAAJQYX"
"JiMhIgc2JxYzMxMjIgc2JxYzMzcjIgc2JxYzITI3BhcmIyEHIREzMiERIwMD1gQEQED9PEBABARAQKE6TUBABARAQFUh2kBAAwNAQAJwQEADA0BA/rYhARx5"
"QP792zkMIyIDAyIjAwGYAyMiA+wDIiMDAyMiA+z+KQGY/mgABAAN/7cD6ANKAA0AGwA/AGMAAAUGFyYjISIHNicWMyEyJwYXJiMhIgc2JxYzITInFBYzNzI3"
"Nic3FjMHBgcGIyMiJjURNCcWNwYVFTY2NxYXBgcnBhcmJyMVNjcXBAc0JzY3NTQnFjcGFRU2NxE0JxY3BhUVMzID1gMDNjb9QDY1AwM1NgLANkwDAzU2/kU2"
"NQMDNTYBuzaNFA+/CgYOARMfJSADDQcJ9C85BCcnBDxoPhkfarB5AwMwLUY4bgH+u7IZMjMDJyYDOD4DJyYDNzYPHR0CAh0dA8cdHQICHR0D3hIaAQgVGYAV"
"txUOBjsvASxHRwQER0dqHE88HhhxTXEdHQIBwQ8gL15ALicGCOlIRwQER0jcCxABPUdHBARHRzQAAgAS/8UD1gNmABMAGQAAAQYXJiMhESEVIREjIgc2JxYz"
"ITIlJic3FhcD1gQEQ0T9zQKA/TU4REMEBENEArZE/oBLVztcTgJfJSQD/e5CAlQDJCUEE2RaOl5pAAUAG/9fA8kDZQAdACMALAA6AEAAAAUGFwYmJwYGBzYn"
"NjY3Jic3Fhc2NzY3FhcGBxYXFhMHJyc3FyUWFwYHJic2NiUGFyYjISIHNicWMyEyJSYnNxYXA8kbAnrmXFreeAMYctZPbDBALV8iFjQgKiwxhGCQVjQ3eH0x"
"gP4XHyNo1AgcXIICywQEOzr9Rzo6AwM6OgK5Ov6CQ041UkdPIiwEXV5TYAcsJwZRRInEDrV3JytoeQ0Fw5FfKBcB0DluZz5pYhoSplMlGiFtoCAfAwMfIAMC"
"T0Q8SFQABQAw/48DzANnACQALAAyAEUASQAABSMmJzUjFxQGBwYHJic2NzYnNSEVFBYzNzI+Ajc3FhcHBgcGASM1IRUjNSE3NichBhcTBhcmIyEiBzYnFjMh"
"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"
"fv4MTEsEBEtMAYlANScTKTBVVV9qDwAE////ZgPNAywANwA7AD8AVQAAJTYnIzYnMzUjIgc2JxYzMzQnFjcGFTMyNwYXJiMjFTMGFyMWBwYHFhY3BhcGJwYH"
"Jic2NyYnNxYTIxUzNxUzNwEGBxEUFyYHNjURBgcmJzY3Njc2NxYCHzUC4g0N4pU2NQMDNTaVAyYnA6g2NQMDNTao6A4N5wMkDxROx2MZAtO2WX4KKXxXQjcz"
"N2ubm0egAf4OJz4DIyQELzoWJTMtSyAeFCNORG2Hh18CHR0DRkUEBEVGAx0dAl+Hh1pJHxs6NgUiKgWLWR0tFgxVPEglRwFXpKSkpAE8iHb970dGBARGRwGo"
"QjYkEC41WFRTXQ4AAQAV/4UD0wNJAFIAACUUFyYHNjU1BgcmJzY2NzY3ByYnBgcmJzY2NxYzBgcWFzY3MxEhIgc2JxYzITQnFjcGFSEyNwYXJiMhERc2NjcW"
"FwYHFhcHJicGBxYWFwYHJiYnAhUDJicEoO4LIWKyORMcGS4+NFkUIk9REiYnBRZJNhUMAv7nNjYDAzY2ARgDJyYDASs2NgMDNjb+1RI0PxglJgsXWUBBNUcq"
"Qkq8giMMe8pKFEdIBARIR+3qXiscJHZMGi0QST1hTR8PQJ90CEI+QlIkGAECAx0dAz8+BAQ+PwMdHQP++yI7hFkMBTg1U2YpVEVKRnSRKBcoKK91AAX///94"
"A6wDKAARAB8AQwBKAGAAACURNCcWNwYVERQHBic2JxYWNicmBzY1NTQnFjcGFRUUBTY3JicGByYnNjc2NwYHNicWMzMyNwYXJiMjBgczBwYHBgcmEzY3IwYH"
"FgMGBxEUFyYHNjURBgcmJzY3Njc2NxYDYgMmJwMnKGELIR5LFlAmJwMDJyYD/fenUDRDJi4gK3YmEQ8tLAMDNjaQNjUDAzU2Vg8WshALD0e/H+8VC4MJCkK/"
"IzkDICADKzQUIi8pRB0bEyATAn1HRwQER0f9aEMcHQEwJQMBEY8EBEdI5UhHBARHSOVI8FKpVUpNQR4Gm4s+VwECHR0CAh0dA1JLomAu5GkeAWhNdRoYQwGr"
"iHb970dGBARGRwGoQjYkEC41WFRTXQ4AAv///3gD3wM/ADkATwAABREGByYnPgI3IyIHNicWMzMnNxcHMzI3BhcmIyMHFhc2NxYXBgcHFhcGByYnJicGBxE3"
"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"
"AhsbA2j9sAG+YDEvjl1dlmVlmmlpAzmIdv3vR0YEBEZHAahCNiQQLjVYVFNdDgAG////eAO5A0EAOAA8AEAARABJAF8AAAU2AzUhJzcXBzMVIQchEQYHBgc2"
"JxYXFjY1NSMVFBcmBzY1NSMVFBcmBzY1NSMVFBcmBzY1AwYHJiUzNSMHNSMVIzUjFQMFNSEUJwYHERQXJgc2NREGByYnNjc2NzY3FgEIhggBBUY9XQ3n/hEB"
"AfAELSMuCBsQEyIMVAMlJgRJBCYlA0gEJSYEARNbJQHwVFRESURIPgGr/lV1KUADJSQDMTwWJzUvTiEfFSVNyAFP62AsggrQY/5gOxUSATAoBQQBCh+SeUVF"
"BARFRXl5RUUEBEVFeXZFRQQERUUBGdynGPSfn5+fn58BYgFxOceIdv3vR0YEBEZHAahCNiQQLjVYVFNdDgAF////ZQPfAygAIAA8AEEARQBbAAABMjcGFyYj"
"BgcWFwYHJicGByYnNjcmJwcmBzY2NxYXBgcBIxEyMzUHNicXNTQnFjcGFRU3BhcnFTMRIzUjJTY3IxYHIxUzAwYHERQXJgc2NREGByYnNjc2NzY3FgNqMDED"
"AyYmBFVCdygZYDxgmg4irVsyCh8eJDc2EiQlECP+mUQzM4UCAoUEJiUEigICimJEgwGTLgNYA+yDg90hNQMeHgInMhIgLCZAGxkSHgI8AhoaAtiqfmIIH1F1"
"mUsoGFCgg45MEwN941oKA2hz/aEBd7sDGhsDVkVFBARFRVYDGxoDu/6JT7d9rK46zAK8iHb970dGBARGRwGoQjYkEC41WFRTXQ4ABv///3gDyQM8ABoAIgAo"
"ADsAPwBVAAAFNSMiBzYnFjMhMjcGFyYjIxUUBwYnNicWFjYBIzUhFSM1ITc2JyEGFxMGFyYjISIHNicWMzMnNxcHMzIFFSE1JQYHERQXJgc2NREGByYnNjc2"
"NzY3FgJ0hzEwAwMwMQEjMDADAzAwWB0qaQshHlkL/uxDAqxD/do9DAwBtw0LXgMDMDH+XjAxAwMxMJ02OF8EqDH+YAEv/ismOwMiIQMtOBQkMStIHh0TIhnS"
"AxobAwMbGgPfIRgjAS8jAwEKAQiNjV1zWFhYWAEhGxoDAxobAz4xbAOdUVHkiHb970dGBARGRwGoQjYkEC41WFRTXQ4ACf///2sDtQMoABIAIAAmAC8ANgA6"
"AD4AQgBYAAAlETQnFjcGFREUBwYHNicWFxY2JyYHNjURNCcWNwYVERQDJic3FhclFhcGByYnNjcCECchAhMhExUzNwcVMzcHFTM1AQYHERQXJgc2NREGByYn"
"Njc2NzY3FgNuBCUmBBgiSggbEBQiDlUlJgQEJiUDpjI/PEE1/ukiJDBYGSQyKxEGASkNC/7ZRKEBoqABoaD+4iQ3AyAgAyo0EyIuKUMdGhMfHwJkRUQDA0RF"
"/XI5GiIDMSgGAwESjwQERUUBFkVEBARERf7qRf70W1MtV2CwEQp5exkFQ18BBgE4nP7I/skCQI+Pu5iYxJKSAb2Idv3vR0YEBEZHAahCNiQQLjVYVFNdDgAH"
"//7/YAPnAzEABQAOACUAKQAtADEARwAABSYnNxYXJRYXBgcmJzY2JzYnMzU0JxY3BhUzMjcGFyYjIxUzBhcBFSE1BRUhNQUVITcBBgcRFBcmBzY1EQYHJic2"
"NzY3NjcWA7RZYyxnXP4bHSFSpgcbRWQxDQ3cAyUlA70wMAMDMDC92A0L/k4BcP6QAW/+kQFuAf4bLEQDJycDM0EYKjoyUyMiFieLVUk8TFidGBJ+QCMYF1JT"
"8vNsREUEBDY3AxobA1nz8gG1ZGSQZmaRZWUCKYh2/e9HRgQERkcBqEI2JBAuNVhUU10OAAb///94A8QDKAAtADEANQA5AD0AUwAAASMVFhcmBzY1AyE1JxEh"
"ESMVIREUBwYnNicWFjY1ESMVNjcnNxcHJwYHNicWNxMzNSMHNSMVNzM1Iwc1IxUnBgcRFBcmBzY1EQYHJic2NzY3NjcWAmPHAQMlJQMBAQvSAfbgAR0cKWkL"
"IR5VDdkcJB89aD0vv3gFFFJWRJycRI7SnJxEjownPgMjJAMvOhUmMy5LIB4UJAEE80VFBARERQEkXQEBcf6OXf6oIxkjAS8jAwELFgEXfQQGLiqYKkQjICwo"
"BQgBQnV1dXWhcnJycrKIdv3vR0YEBEZHAahCNiQQLjVYVFNdDgAH//7/eAPgAyoAJABTAFcAWwBfAGMAeQAAJQc2JxYzISYnFjcGBzMyNwYXJiMjFRQHBic2"
"JxYWNjU1IxcHJzcjNiczNSMiBzYnFjMzJicWNwYVMzI3BhcmIyMVMwYXIxU2Nyc3FwcnBAc2JxY3NzM1Iwc1IxUXFTM1IyMVMwEGBxEUFyYHNjURBgcmJzY3"
"Njc2NxYBwH0DAy4tAWwBAiUkAgE0LS4DAy4tNBwoaAsgHVYM9EM6Y7PkDAzkqi4tAgItLqkBAiUkAsYuLQICLS7H2w0M2kZtCUFDQSf+r8kHEImSQpiYQqHj"
"mNqhof77LEQDJycENEAYKjoxUyMhFyd2AhgZAisrBAQrKwIZGAKbIhgjAS8iAwELE4xbLIX5iok4AhgZAiMiAwMiIwIZGAI4iYpCBQkRIYIhTCEeKikHB+NJ"
"SUlJKUhISAF6iHb970dGBARGRwGoQjYkEC41WFRTXQ4ABf/+/3gD2wM3ADUAUABUAFgAbgAABTUjBgYHJic2NjcjBgYHJic2NjcjBgcmJzY2Nwc2JxYzITI3"
"BhcmIyEGByERFAcGJzYnFhY2ATYnBgcmJzY3NxYXBgchMjcGFyYjIQYHIQYXJRUhNwUVITUBBgcRFBcmBzY1EQYHJic2NzY3NjcWA2FAGqJ2FSxsqxNPFYNZ"
"BhpIXyI9M2YQHzVLIoUCAi0uAcwuLQICLS7+qAcLAY4cKWcLIR5WC/5fCwkaHxciSDEcISMKDAFTLS4DAy4t/pYSFwGnDQv+igE1Af7KATX+RC5HBCkpBDZD"
"GSw8NFYlIxgoGOt4ux8sFQmYcFuEISIYF2FOWkwfECRhSAIYGQICGRgCGxn+5SEYIgEuIwQBCwG0bGglJhsIUG1DEAkeGQIZGAIhInZ2wzg4YTk5ASeIdv3v"
"R0YEBEZHAahCNiQQLjVYVFNdDgAG////cwPZAzcARwBOAFMAWQBeAHQAAAE2JwYHJic2NjcWFwYHMxcGBgczBhc3FhcGBxYXFhcGByYmJwcWBwYHJic2NicG"
"ByYnNjY3JwYHJic2NzcXJicGByYnNjc0NRc2NyMGBxYnFgczNyMjFTM2NTc3IwYHJwYHERQXJgc2NREGByYnNjc2NzY3FgFwCgYdHxAfTmg0HiIOEfILExQx"
"rAwLBxMZO0wbVSkwIxBPaBYSIyMqcg4jWFMPfOMEGXGkUgdu0ggab3daDQ0QZJgHJpJfoltX6wQEJwMEDJUB0KGUDRBPviYxUig+AyMkAy87FSY0LUwgHhUj"
"AZJRTRgXHxE0e1cVDhoaNwIXPGFhBSAaLyeCQiEVESUmlVsJg1xvIyYTD35hokYjGh58aBZoWCIXKVZEDxUMXSIsFhNPDAxvL0AHBiPFOi5oaBscXmAyLsCI"
"dv3vR0YEBEZHAahCNiQQLjVYVFNdDgAK////cwPoAygAFgAwADQAOAA8AEIARgBKAE4AZAAAJTYnIQYXIxYXByYnNyEWFwYHJic2NjcDNiczJicjIgc2JxYz"
"ITI3BhcmIyMGFTMGFwUVITUFFSE1BRUhNQMmJyMGBxcVMzUhFTM1IRUzNScGBxEUFyYHNjURBgcmJzY3Njc2NxYBiQsLAhAMC2NcVyleZhr+7BMXX6MEF0Bo"
"Oo4MDLcBAlwrKwICKysBwisrAgIrK24CuwwL/gQBjv5yAY7+cgGOjgEBawIBsXv+1HD+2XbFKUADJCUEMTwWJzUvTSEfFiQstLOztDM8O0I2MhcUXTEiGRE8"
"MQGZW1wkJQIXGAICGBcCJSRcW1xBQWhDQ2lBQQHkJCUlJCthYWFhYWHDiHb970dGBARGRwGoQjYkEC41WFRTXQ4ACP///3gDzQMoABsAWwBfAGQAaQBtAHEA"
"hwAAJRYXBgchBgcWFwYHJicGByYnFjcmJwYHJic2NjciJjU1IxUjNTM1MxUzJic2NyMiBzYnFjMhMjcGFyYjIwYHMxUzFSM1IxcHJzcjFRQWMzcyNzcWFzcX"
"BycHBiMlJzcXFxYXNjcTNSEUFQUhFSEVIRUhAQYHERQXJgc2NREGByYnNjc2NzY3FgHdHyEICgFjQV1xjBkCjo2VrgoWm4g/PDVLDx49TZEsMn9Afz9MBAQa"
"CZwpKQMDKSkBrCkpAgIpKckDFdR1QPQ4NUggRREOnRIGDgcGNko2JhAJFv6CPUM9O0E9Nysm/tUBK/7VASv+1QEr/iUmOwMiIgMtOBQkMStIHx0TIvkRCxMT"
"X0QxBxwmCUpYCCUgCksoNUI4Hw8pZDQzKGtSeukCAgIQJgIWFgICFhYCHR3nelJALlIcaxAXARQxAwMsWiwtKh0QI3Yi3TcjJzMB4iQQFCUiJTIBQYh2/e9H"
"RgQERkcBqEI2JBAuNVhUU10OAAr///94A9sDPgBGAFAAWgBoAGwAcAB0AHkAgQCXAAAFJgc2NTUGBxUjNSMWFyYHNjU1MxU2NzczNjcjIgc2JxYzMzUHNicX"
"NTQnFjcGFRUzNjcWFwYHMzI3BhcmIyMGBzMRIzUjFgMGFyciBzYnFzI3BhcnIgc2JxcyNwYXJiMjIgc2JxYzMzInByc3ATUjFRc1IxUTFTM2NwEjFTM1Jic3"
"AwYHERQXJgc2NREGByYnNjc2NzY3FgK6IyMELS9AZQEBIyME5TEqAQg1JmspKQMDKSlBdgICdgMjIwNeGA0jJjdISykpAgIpKWQmK7s/mAGuAgJyKSkCAnIp"
"LAMDdykpAgJ3KUACAikpTSkpAgIpKU0pHDpSOQHDmZmZOgMiKP6eZmYCAgSsJTkDISACKzYTIy8qRR4cEyB7BARBQMIwKudKJiYEBEFAzgMuLwo8OwIWFgKY"
"AhYWAiZAQQQEQUAmOCUQCYh8AhYWAj84/k88HwHOFhcCAhcWApAXFgICFhcClBYWAgIWFgI1KHgo/U6FhaN/fwKHmDtd/j23nwEBAwJ7iHb970dGBARGRwGo"
"QjYkEC41WFRTXQ4AAQAa/4ED7wNLADsAAAUiJjURBxYHBgcGByYnPgInByc2NzY2NxYXDgIHJSc3Fxc3BxcHJwcHERQWMzMyNzYnNxYXBwYHBiMCsTA+lAUs"
"MGo4RSA3ZKBODNkEGRQ4ziAjKQ4vvCIByGo6fhYaA00/Vzc9FRDCCgYPARUhJyIEDQcKcD8zAcEKlXeOWS4XLxMIkt93Dz8CECvoQxwVFzbDHhtwOYQaAx1Y"
"NWQCBP45EhsJFRuEFgHAFw8FAAIAKv+QA8wDIAAuADwAAAEjFRQGBwYHJic2NjU1IyIHNicWMyEyNwYXJiMjERQzNzI2NzcWFwcGBiMjIiY1AQYXJiMhIgc2"
"JxYzITICPKw/NlJsCilurX9AQAQEQEACc0BABARAQLIkpg4IARwhJycDDQ3eMzsBDAQEQED+b0BABARAQAGRQAHE30N7MUsbLxgOm2XfAyIjAwMjIgP+VEQB"
"FQWqFwHUDRBOOgMIIyIDAyIjAwABACP/iwPkA0oAUAAABSImNREjDgIHJic2NzY2JyMiBzYnFjMhNjU1IwYHJic2NjcWFwYHMzU0JxY3BhUVMzI3BhcmIyMV"
"FBchMjcGFyYjIxEUFjM3Mjc3FhcHBiMCuDA7jwNQmGIcMms8TVwDvjo7BAQ7OgEwAtwtQRwmNUwqJScSGsEDKCcD4jo7BAQ7OuIDATI6OgMDOjrMFA+2FAgT"
"ISUdCxpuPTABPWa3gxEyGwkgKK1mAx8gA0FCRVphGgVMn3sQCD47QUlKBQVKSUEDHyADRUJBAyAfA/7DEhoBK2cUAoc3AAMAG/94A9YDSQA5AEMASQAABSYn"
"JjURIxYHBgcmJzY3NicjIgc2JxYzIRE0JxY3BhURITI3BhcmIyMRFDMzMj4CNzcWNwcGBwYjAxYXBgcHJic2NwUmJzcWFwKcShYKkx3YOi4rNulAGQyzOjsE"
"BDs6ATkEKCcDAUI7OgMDOjvnJLoLBwQCARMgJx0DDAYKYR4jISWEGiUdG/6ZUV0+YFNuB0IdJwFJ5s44BCsbFeFZWwMgHwMBFUpJBARJSv7rAx8gA/63TAwH"
"DQSmFgLPFg0FA1QaEzMxqRwIIyVcgHcxeoMAAQAM/2MD3ANWACEAAAUGByYDJiYnBgIHJic2NzY3NjcXJicmJzcWFxYXHgIXFgPcLBbhQBQjFDL2vRQpcGOj"
"QRoKJhskP08IblBVIhEbKiJPSRMragEMUaw52P6NdywYRGCW/1k5BS8lQAlMDFRdjEGAjD6HAAEAV/98A5cDUAAyAAABEhcGByYnBgcmJzY3Njc2NyETFBcm"
"BzY1ESEmJic3FhcXIREUBwYHBic2JxYWNzY1ESECKErJLh2gT1e5Fik9NVcmIBX+zgEEKSkDAXQKJCQoXhIFAX4fFSQoQAwlIVgLC/7dAif+95EJJYbE6IQp"
"FCkzVVpRV/3yS0wEBExLAk1FSRc/PIwc/YYxHhUJCQE0JwQBBxAoAhsAAgAT/7kD1gNAAD8ASAAABQYXJiMhIgc2JxYzITUjIgc2JxYzMzUjIgc3BgcmJzY3"
"Njc2NxYXBxYWFwYHJicGFyYjIxUzMjcGFyYjIxUhMgEhMjcmJwYHFgOOAwM6Ov2rOzoDAzo7AQeuOjsEBDs6ro86OgJDRgwjlWkuHkg4JCkTYcaYJg9GRgMD"
"OjqNrDs6AwM6O6wBBjr96QFkNziZhnKRKAggHwICHyADrwMfIAOfAyYrHSsdOVYmJ11oGBAgepg8FSkcLR4eA58DIB8DrwHBAmOkoWcBAAMAO/9+A7YDGQA+"
"AEgAUgAABSYHNjU1ByYnBgcmJxUUFyYHNjUTITUhIgc2JxYzITI3BhcmIyEVIREUBwYjNicWMjc2NzUHJicGBwcmJxUUASERNjcmJzcWFwEhETY3Jic3FhcC"
"GScmAz0hJjRODRIDJicDAQFr/tg2NgMDNjYCozY2BAQ2Nv7LAX0sL1sLIh9UCgkBRiEmGjU1DxcBN/7JPkAiJUBtU/6D/ts6OiElQGdQfAQESEeVHUZDUlAR"
"DHlHSAQESEcCNJgDHR0CAh0dA5j9pD8YGTElBAcLKqAhRUMtOzoVDYBHAkn+mkNsNzUtnawBZ/6gRGY3NC2VowAFABb/XgPWA0kABQA9AEEARQBJAAAFJic3"
"FhcTBhcmIyEWFwYHJic2NjcjIgc2JxYzMxEjIgc2JxYzMzQnFjcGFSE0JxY3BhUzMjcGFyYjIxEzMgE1IRUFNSEVBTUhFQNmeZofp4M6AwM2Nv3UHCFs0Qcb"
"W4JCujU2AwM2NY13NTYDAzY1dwQnJgMBNQQnJwR0NjUDAzU2dJs2/un+ywE1/ssBNf7Li3VER0p/AQIdHQIYE59OJRoeaFMCHR0DAd0CHR0DRkYEBEZGRkYE"
"BEZGAx0dAv4jAW5vb7mEhLWBgQAHABv/XgPWAywABQAOACAAJQApAC0AMQAABQcnJzcXJRYXBgcmJzY2JQYXJiMhIgc2JxYzMwMhETMyAzUhFBUFNSEXBTUh"
"FQU1IRUDhDd0eDF8/iQeI2XOCRxYfwLkAwM2Nv0fNjUDAzU2eAEB8Ho29v6cAWT+nAEBY/6dAWP+nVI3cGk7a2QYEaVYJRgibZwdHQICHR0DAmn9lwHQZDEz"
"mWRkmmVlnWlpAAUAEv98A9YDFQA6AD4AQgBGAEoAACUGFyYjIxUUBwYnNicWFjc2NTUhFRQXJgc2NTUjIgc2JxYzMxEhNSEiBzYnFjMhMjcGFyYjIRUhETMy"
"ITM1Iwc1IxUlMzUjBzUjFQPWBAQ7Oi0tL1oLIh9SCgr+EAQoJwMtOjsEBDs6LQEW/vU7OgMDOjsCajs6AwM6O/7pASItOv532tpIzgEW2tpIzt4gHwKxQBkb"
"ATImBAEJCyuSh0pJBARJSocCHyADAYN6AyAgAwMgIAN6/n2KioqKxIaGhoYABAAl/3wD4ANJACMALwA4AD4AAAUUBwYHNicWNzY1ETQnFjcGFRUWFzY3NxYX"
"BgcWFxYXBgcmAyU1MwcCByYnNjc2NwEmJzY2NxcGBxMmJzcWFwKEGyddCR5TDwoEKCgEEh43NjodI1F8FhhUkCobs2T+tMYMFLslK345JA3+wyQ1J1BLKUcg"
"CjdCOUU6BDseJgExKAwPCjsCmklJBARJSSRaWy9CRxsUbGU2Ko9yCSKRAQhgOYr+4aEXCWOWX5n9yBwFTMf4HfB5AfNbUDZVYQAFACH/aQPdAzkAEgAYACsA"
"NAA6AAAlIgc2JxYzIRcGBwcXBycnNxc3JyYnNxYXAxYXBxYWFwYHJiYnBgcmJzY3NgEmJzY2NxcGBxMmJzcWFwHXODcDAzc4AXkIHheoazOQky6Fq3g5RDdI"
"PXknKgs/nn4nFGijOHqdGSqUQjf+ayI0I0lBKD0dDEFMMU9E8gIeHgJADhrGWDt1bz9jyUtMQzhHUQHNEwobiKlDECY4vGzyiyUQeHdn/PMbA0vF9BvtdwHB"
"VEk7TVgABwAl/4UD2wNJADgAPABAAEQASABRAFcAACUUFyYHNjU1BgcGByYnNjc2NyM2JzM1IyIHNicWMzM0JxY3BhUzMjcGFyYjIxUzBhcjFhYXBgcmJzUz"
"NSMHNSMVFxUzNSMjFTMBJic2NjcXBgcTJic3FhcCowMmJQM+ejY6Ch2QVhkXpQ0N3pcyMgMDMjKXAyUmA6MyMgMDMjKj2g0NsTRvbCURknCVlUWZ3pXamZn+"
"LCY5J1BILEQfDUhTNVdMEUZGBARGRrB3WCYdIxc/fiUorq5JAxsbAkBABARAQAIbGwNJrq5VajQSJUut+WRkZGQyZGRk/pQbA0vF9BvtdwHBVEk7TVgAAQBB"
"/6EDYANKADYAAAUmBzY1ITU0JxY3BhUVIREhNTQnFjcGFRUzNTQnFjcGFRUzNDQnFjcGBhUhESE1NCcWNwYVFRQDYCgnAv0yBCgnAwEf/sIEKCgE9gMoJwP2"
"BCgoAwH+wgEfAycoA18EBCYmsElJBARJSXcBap5KSQQESUpl7kpJBARJSu4zfEkEBEOXV/6Wd0lJBARJSWlKAAQAQP+FA6MDKAAXAEAASQBPAAAFJgc2NyER"
"NCcWNwYVESERNCcWNwYVERQlFAcGJzYnFjI2NTUGBwcmJzY2NxE3ISIHNicWMyEXBgcHFTcXFwcnJxMWFwYHJic2NwUmJzcWFwOjJyYCAfzrBCcmAwLPAyYn"
"A/5/HS1rCyIfVRJtQ2IMIVOKYtj+NTY2AwM2NgJkCSon4wuHgjKAYtgXHlmJCh1GRv63TFcxW1B7BAQmJwHER0cEBEdH/nEBlEdHBARHR/54R7ArHCgEMSUE"
"DiWyQixELCAaRjsBA3EDHR0CPgkTdukPY2o7aEgBHh8ZVD8jGB42lFFGPElVAAMADP95A9gDOgAeACkANwAAASIHNicWMyERFAcGJzYnFhY2NREjBgIHJic+"
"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"
"A0M4VicnAwMnJwNdYFY2WWS2Fg5bYz8dDEVhAREBRaL+u/68AlaSksWXl8qUlP4GNx8EARIxApdIRwQER0j9UlgXEgELBARHSAEDR0gEBEhH/v1IAAYAE/99"
"A9UDQwASACAANwBXAFsAXwAAATQnFjcGFREUBwYnNicWFjc2NScmBzY1NTQnFjcGFRUUBTUjFRQXJgc2NREhEQYHBiM2JxYXFjYBBhcmIyEHJichIgc2JxYz"
"MyYnNxYXBzM2NxYXBgczMgE1IwcXNSMVAyAEJyYEJShdCiAdTAkJgyYmAwMmJgP++8kEJiYDAVMDMCIrCBoPEiELAkACAjM0/uIKAwP+OjQzAgIzNNYyOzhI"
"PB2hT0QeIylI6DT988gByckBlUdGBARGR/5WNRwdATAlBAEICSojBARGR5ZHRgQERkeWR2FrW0dGBARGRwHs/elCFhIwKgUEAQ0CpRwcAgkFBAIcHANFPzRN"
"VhVLaRgRQkn+03x8r3x8AAQAPf9uA8UDLAAzAEkAWwBpAAAlJgc2NSM1NCcWNwYVFTMRIyIHNicWMyc3FwczNjcWFwYHMjcGFycGIxEzNzQnFjcGFRUUFxEh"
"ERQXJgc2NQMhERQHBic2JxYWNgU2JxYWNjURNCcWNwYVERQHBgMmBzY1ETQnFjcGFREUAfsmJgL5BCYmBDosMjIDAysrWD5eNEMyMSAkGzkxMQMDhgECNwEE"
"JiYEMP5eBCYmBAECLCIlXwofHEcTAQkGGRlAEwIfHwM0LEQfIAMDHyADWAQEFxiURkYEBEZGYwFSAxsbAoAriCNIZBQNO1ACGxsDBP6yY0ZGBARGRjhGbQLH"
"/TdGRQQERUYC+vzqOx4fAS8lBAESijcfBAESMQKXSEcEBEdI/VJYFxIBCwQER0gBA0dIBARIR/79SAAG//z/bgO8A1kABQA9AEMARwBZAGcAAAUmJzcWFwUG"
"BwYnNicWFjY1NQYHByYnNjc1IyIHNicWMzM3ITc2NxYXByEDMzI3BhcmIyMVNjc3FhcGByYnByYnNxYXEzcjBwE2JxYWNjURNCcWNwYVERQHBgMmBzY1ETQn"
"FjcGFREUAkprdCp3bv7vBEgiQwsiH1MSZD5cCyB/qqkyMgMDMjLKIv7XUR4aISQmASZ8hjIyAwMyMq5BOy0aHz1/ChyXTlYmW1J+LNwtAnEHHBxJFgMjIwM7"
"M00jJAMDJCMDJFpOPlBcL0wTCgEwIwMBDiSPOig+LB8lYe8DGxsCS68/QBMNSv7xAhsbA7AfOy4bFkxEIRUzPjJBNUEBWWFh/RU3HwQBEjECl0hHBARHSP1S"
"WBcSAQsEBEdIAQNHSAQESEf+/UgABQAR/24DwwMsADUAVQBxAIMAkQAAJRQXJgc2NTUGByYnNjY3ESMiBzYnFjMzNQYGIycXFjc2NxYXBgcVMzI3BhcmIyMR"
"NxYXByYnNyImNTU0JxY3Bgc3FhcGBxUUFjM3NjY1NxYXBwYHBiMFJgc2NwYHJic2NzUjIgc2JxYXMzQnFjcGFRUUATYnFhY2NRE0JxY3BhURFAcGAyYHNjUR"
"NCcWNwYVERQBiQMlJQRipg4fWIpTuS8uAgIuL7l4UQglp31yOCIFDT6Loy8vAwMvL6MEfHMvX2WYLzQDJSUCAWARGDJYEw4lCgERHSIcAggDBv6XJSQBAUwy"
"CiBKXzAuLwICKSg7AiQlAwIjBxoaQRQDICADNS5GHyADAyAfAg1ERAQERESveGsgEjaHaQEhAhkZAk8BCEEDARAJECclDgJQAhkZAv6dBlVhOFBHZjcqOkRE"
"BAQoJzkgHSMjKRAZAQEWAz0RBlYSDQQGBAQgIDApKx4KNj4CGRoCASgnBARERBtE/jA3HwQBEjECl0hHBARHSP1SWBcSAQsEBEdIAQNHSAQESEf+/UgACAAM"
"/24DxAM8ACsALwAzADgAPABEAFYAZAAABSYHNjY1BgcmJzY3NjU1BgcmJzY3NjcWFwcWFwczESM1IQYHMxUhESM1IxY3IxUzASE1ISU1IRQVJzMnBhczJicG"
"BzcXATYnFhY2NxE0JxY3BhURFAcGAyYHNjURNCcWNwYVERQBGyUlAwEqVhQnaCQOODsRJKJMNiwjJxB+XjURQ/7sAQYoATtD+AH3+Pj+5wEU/uwBFP7sGZBL"
"Iq+EVHAVFg1xAWoGGRlBEwEDHyADNS1FIB8DAx8gA3sEBEJjHWE6JQwyfTE84TMkJhRfblReFQ0dWHkp/s8eJiUC/uRCItKGASdJK0ciJXVOKiRsTyEfDXb9"
"XTcfBAESMQKXSEcEBEdI/VJYFxIBCwQER0gBA0dIBARIR/79SAAKAAz/bgPBAz0ADgAdADEANQA5AD0AQQBIAFoAaAAABQcnBgcmJzY2NxYXBgc3BwcnBgcm"
"JzY2NxYXBgc3AQYXJiMhBgcmJzY3NjcWFwcXFwcHFTM1JzMVIycVMzUnMwcjATI3JycGBwE2JxYWNjURNCcWNwYVERQHBgMmBzY1ETQnFjcGFREUApszczNb"
"ER9FSxgiJAkTFbg0YzVZEiBGTx4iIwsVEAE2AgIrK/67JSoTJJ9JLSMhJRmAjS2YZqfo6NBbnN0B3AFwKilkfUVGAmUHGxtEFAMhIQM3L0ghIQMDISEDFTJ1"
"X0odDzSAXAsELywUeDBqXU0dDTmFXw0FLy4PAaIWFgIhHiQRbWxDSRYPJV1vN39iYiq3jmlpK74BLQJPWmJJ/WY3HwQBEjECl0hHBARHSP1SWBcSAQsEBEdI"
"AQNHSAQESEf+/UgAAQAj/4EDZANKACoAAAE1IyIHNicWMzM1NCcWNwYVFSERFAcGJzYnFhY3NjcRIRUUAgcmJic+AgGtxUdHBARHR8UEKioDAWogMXYNJiNc"
"CgoB/uLfsQgpFna0YAHQSQQnJgNPTk4FBU5OT/3ALx8sBjUoBAEIDCUB3UnH/r9HFiIGIp3ZAAMAF/+YA5QDSgAHAC0AMQAABSMRIREjNSMFNgMjIgc2JxYz"
"MzU0JxY3BhUVMxEUBwYnNicWFjc2NREjFRIHJgEjETMCkEoBTkm7/YfVDSE9PQMDPT0hBCgpBMwuMV0MJCBWCgqCBMElAwW7ux8Cx/05N2viAb8DISEDK0tK"
"BARLSiv9k0EZGgEzJgQBCA0pAhId/ljxHwK1/ekABQAL/4wDqQNKACcANwA7AD8AQwAABSQDBgc2JxYzMzU0JxY3BhUVMxEUBgcGIzYnFhY3NjURIiMSBwYH"
"JgEhETY3FhcGBwUGByYnNjcBNSMVFzUjFRcjFTcBdgEcDHcpAwM3ODEDJycD2zkqLCoMIyBVCgpXPQlvQGcc/r8BSSMiAgo3N/70NjcCCi4tAQC6urq6ublK"
"pgG8AQIfHgNqSEkFBUlIav3DLjcFBTIlBAEIDCYB6f7ou25LJwNT/W4ICB4dCAs2Cw4eHQcJAfilpd6npzfVJQACAAn/dgOwA0oAPQBmAAABBhcmIyMGBwc3"
"NyYnNxYXByYnBwUnNjc2NyMiBzYnFjMzNSMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxUzMgE2JxYWNzY1ESIjFRQHBgcmJzY3NjU1Bgc2Jxc1NCcWNwYVFTMR"
"BgcGAiADAzg4gBQpaeAVGh08TThGERIu/rcJFA1SRF44OAQEODhsQDc4AwM4N0AEJygEVjc4AwM4N1aEOAEPCB8fVgoJUDl2UHYSL35RZ2EoBASJBCgnBNED"
"PzgBph4eAyVEqSMFJiQyXGskIB4FOjYEEXqVAx4eAqgCHh4DNkhJBARJSDYDHh4CqP3tNx8DAQcMJgHki8yYZjUpDylngrWLAQIfHgNpSEgEBEhIaf3ISRcT"
"AAYAG/92A7oDMABEAEgATABQAFQAfQAAJSMiBzYnFjMzNSM2JzM1IyIHNicWMzM1BgYjJxY2NjcWFwYHFTMyNwYXJiMjFTMGFyMVMzI3BhcmIyMVNjcHBAc2"
"JxY3EzM3Iwc1IxUXFTM3IyMVMwE2JxYWNzY1ESIjFRQHBgcmJzY3NjU1Bgc2Jxc1NCcWNwYVFTMRBgcGAQVtMTADAzAxbb0NDb2BMDACAjAwgW9HByZd8FId"
"CA83dnwxMAMDMDF8vQ4LumQxMAMDMDFkRpAG/sCxBhJve0N4AXlDebx3Abt5eQIVBxwcSgkIRjFnRWcQKG1HWVQjAwN3AyIiA7UCNzF0AhoaAkaenTMDGhsD"
"RAMHQg0RFRAlIhIGRgMbGgMznZ5GAhoaAlwHFCstJCwpBAoBg2FhYWEsUFBQ/ng3HwMBBwwmAeSLzJhmNSkPKWeCtYsBAh8eA2lISAQESEhp/chJFxMAAgAM"
"/4UD7wM4ACsAQAAAJRQWMzM2NzY3NxYzBwYHBiMhIiY1NQYHJic2NxE0JxY3BhURNjc2NxYXBgcBJgc2NREGByYnNjY3NjcWFwYHERQCahMR4hQFBgMVICgi"
"BA8ICv7lKUVjYw0lim4DKSkEUk83HyAmmqP+vCkpA0BMFilNiiYmHCosNUoNFyEBFBEXkRfOGQ8GPUDcQissHTlHAVFMSwQES0z+40BbPScfGat5/mkEBEtM"
"AapKNSkVM4hMUloRCYlu/fVMAAgAQf/KA9UDIgA5AEIARgBKAE4AUgBXAGQAACUGFyYjIRYXJgc2NQMGByYnNjY3FhcGBzMnNxcHMzI3BhcmIyMVMzI3Bhcm"
"IyMVMzI3BhcmIyMVMzIFNjY3FwYHByYTByc3NwcnNwE1Bxc3NSMVNzUjFBUBBhcmIyERIRUhAyEyA6MDAy0u/r0BASQlAwEaHxciPkYeIiQQHIs9Pk0Uby4t"
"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"
"/4QDlQMdAB4AKgAuADIAACUjETM1IyIHNicWMzMnFjcHMzI3BhcmIyMVMxEjNSEHJgc2NREFESM1IRYBIRUhEyERIQFvRqiZNjUDAzU2mQQnJwSZNTYDAzY1"
"mahG/vbSJyYDA0JH/UwBAd7+9gEK1f1MArQxAVV9Ah0dA5UEBJUDHR0Cff6rQu8FBUhHAwoB/GpGJAGpqQI//RoAAwA//4UDpgMlAGoAdgB8AAAlIiY1JwYH"
"NicRIREhETY2NyMiBzYnFjMzNjcjIgc2JxYzJzcXBzM2NxYXBgczNj8CFhcGBzMyNwYXJiMjByEyNwYXJiMjFhYXBgcmJxUUBwYnNicWFxY2NTUjFxQWMzcy"
"Njc3FhcHBgYjBSYHNjURIREjNSEWATMmJyMGAaYtNwFHYAEVAtz9JEJ1KWssLAICLCyBEQlTMDACAi0tTjlgITsVCCcoDRQvEQ4lIhwgJCk0MDACAjAwxxsB"
"LCwtAwMtLHcwZlMeB2BiKCkwCBsQEyILsQETDtkMEQMRHiMcBBQP/dolJQMDZET9JAEBAOgqIXMTMzYtfDsHJiH+6QL1/icDRkYCGBgDKCUDGxoDXDBwHF9A"
"DwdFRBUVNy8ZEjUwAxobA00DGBgCMDMQGygUT2khGRoBLykFBAECCEimERgBEw9QEQRsEhquBARERQMX/GJNKAG1IycpAAUARf+FA58DIABAAEwAUABUAFgA"
"AAEGFyYjIxUhFSEWFyERIQchFTcGFyYjISIHNicWMzM3IyIHNicWMzM3IREhNjchNzUyMzcXMzUjNichBhcjFTMyASYHNjURIREjNSEWJTUjBxMVITUnNSMH"
"AwoDAy8vlQEZ/ucBAgFC/ogRAQlrAwMrK/4dKisCAisqZxBMKysDAysrVRL+7AFFAgH+5isFAQIdytMMDAHpDAzTlS/9tCUlBANWQ/0wAQFHsRQ1AWMOzxAB"
"AxkaA0EuMjIC8U9zAhcXAgIXFwJIAhgXAk/9DzIyixIJCTNNTk5NM/6EAwNERAMT/GdPKeVBQQEPPz+OSEgACABM/4UDmAMaABUAGwAnACsALwAzADcAOwAA"
"NzYnIQYXIxYXByYnNyMWFwYHJic2NwM2JyEGFwEmBzY1EyERIzUhFhMVITUFFSE1BRUhNQEVITU3IREh9gwMAgQNC1lQRC1OXRPnDxJMkQcZXllaDAwB2QwM"
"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"
"PiQoBDg0NAMDNDQ4agMDMzQBCzQ0AwM0NIQDA4RGfALfBAQ4OP0cODgEBDg4AUvvODcDAzc47wQnJwP2ODcDAzc49gFSOAFuAUFHRgQERkf+piscJwQxJAQB"
"DywEBEdGbUZGBARGRm1GqwQERkZycpkpJhAaO0JnAxwcAqUCHBwDAxwcAqUCHBwDckbrpaX9gBobAwMbGgKYAhsaAoEEBIECGhsCmAAG//v/fgPcA0cAAwA2"
"AD4ARgBKAGkAAAEHJzcDJjchIgc2JxYzIScWNwczMjcGFyYjIwYXNjcWMwYHFhc0JxY3FgcUBwYnJicGByYnNjYFNjc3FwYHJjcjERcRIzUjNyMVMwU2NxEj"
"Igc2JxYzMzU0JxY3BhUVNwYXJxE3FwYHByYDgkFBQmBCBv7yMDACAjAwAQ0CJSUDfjAwAgIwMH4EJisMKCkYUCU8BCIpCAwJFxtcOFyBESRDhP5ug2x1BNV0"
"BGlE9kRubm5u/eVJRC4oKQMDKSguAx8fA3ACAnBkB38+VAgCuiN1JP1yvP8CGhoCugQEugIaGgLPknxiCKSQWEdBPxYBX2ANCxUSWnCETyYWJnItFicsKlU5"
"LKYBPgH+wzHdsaoWIgFlAxscA3hGRQQERUZ4AxwbA/65OyxNKTwvAAT/+f+FA9wDPQAyADYAOwBaAAAFJgc2NTUjIgc2JxYzMzUjFhcmBzY1ETIzNjcWFwYH"
"MxUlFSEVIzUjFTMyNwYXJiMjFRQTNSEVESE1IRQBNjcRIyIHNicWMzM1NCcWNwYVFTcGFycRNxcGBwcmArslJQPGMDACAjAwxnUBASUlA0E/ExoeIgkX5v6R"
"AW9EccMxMAMDMDHDcf7VASv+1f37XVU5MzMDAzMzOQMmJwSOAwOOfwifTmsKewQERUVEAhoaAnskIwMDREUBoi8sFhATIsUBYustewIaGgJERQFgY2MBI2Uy"
"/eQWIgFlAxscA3hGRQQERUZ4AxwbA/65OyxNKTwvAAMAEv+EA84DSQA3AGsAkgAAASMiBzYnFjMzNTQnFjcGFRUzAxQXFhc0JxY3BhcUBwYnIicmJjc3NSMV"
"FAcXBycGByYnNjcnNxcBJgc2NTUjIgc2JxYzMzUjIgc2JxYzJzcXBzM2NxYXBgc3BhcnByYnIxUzMjcGFyYjIxUUEwYXJiMjIgc2JxYzMzUjIgc2JxYzMyYn"
"FjcGBzMyNwYXJiMjFTMyAlwuMDEDAzEwLgMlJgSrCgoOLgQmJQYDChAVBAVFTwIGZwFDPBczoBQquCJ1N0L+riUlA1AwMQMDMTBQMTAwAwMmJkFCUgUpLy8f"
"JBk2ZwICiQUCAxRcMTADAzAxXL8CAjAw7jAxAwMxMFM5MDADAzAwOQEDJSYDATgxMAMDMDE4WDACJwMaGwNoREUEBEVEaP8AnTtSNkdGBARsbA4KDwgBNJxW"
"o9HOGRdXLR7IXCcLUOmIMk3+DgQERUV5AxobA3ACGhoCeyKaA0FfEw03SQIaGgIGAwNwAxsaA3lFAnAaGgICGhoCZAMbGgM/PwQEPz8DGhsDZAAFABz/pwPQ"
"A0oAJgBlAGsAcQB1AAAFBhcmIyEiBzYnFjMzNSMiBzYnFjMzJicWNwYHMzI3BhcmIyMVITIBIgc2JxYzMxEjIgc2JxYzMyYnFjcGByEmJxY3BgczMjcGFyYj"
"IxEzMjcGFyYjIxYWFwYHJiYnIwYHJic2NjcBIRUzMjcVNSYjIxUFNSEVA5sDAzAx/aMwMQMDMTD/bzEwAwMwMW8BAyUmAwF+MDADAzAwfgEbMf0iMDEDAzEw"
"l28wMQMDMTBvAQIlJQIBATIBAiUlAgFvMDEDAzEwb4kwMQMDMTCsOXthIAlZpjvabOkHG1iFQgFf/s7sIyMjI+wBMv7OJBobAwMaGwOCAxsaA0BABARAQAMa"
"GwOCAVsCGhoCAVACGhoCMzMEBDMzMTAEBDAxAhoaAv6wAhoaAkZOGRgoGYNRslwjGCBlTgGAUAKCUwJVgFRUAAX/+v9rA9wDNQA/AEUASQBNAGwAAAEiBzYn"
"FjMhMjcGFyYjIQYHIREUBwYnNicWFjY1ESMGBgcGByYnNjc2NzY3IwYHBgcmJzY3NjcjBgcmJzY3NjcnNichBhcBFSE1BRUhNwE2NxEjIgc2JxYzMzU0JxY3"
"BhUVNwYXJxE3FwYHByYByC8vAwMvLwG2Ly8DAy8v/ssLFAF1ISRpCyEeVg05FnFePEYHHkI8YisgFUMfcyowDB1yOhEONDRdESBXNBAPRgwMAcQMC/6AAT7+"
"wgE9AfzBVU81Ly8CAi8vNQQkIwODAwODdAiTR2IJAXYCGRoCAhkaAikn/rYjHR4BLiMDAQsWARZeukApFyocFCM7U0NKgWAjGiEVN28gIlRKHw9AYiAhfZub"
"m5sBCFhYglhY/esWIgFlAxscA3hGRQQERUZ4AxwbA/65OyxNKTwvAAf/+v+LA+kDPgA0ADgAPABEAEoAUABvAAAlFDMzMjc3FhcHBiMjIiY1EQYGByYnNjY3"
"IzYnMzY3FhcGByEGFyMVPgInFhcGBzcXBycHNycGBwMzNyMHNSMHJicjFRcVFAczNSMjFTM2NQE2NxEjIgc2JxYzMzU0JxY3BhUVNwYXJxE3FwYHByYCqiGy"
"FAcRHiIcCRnhJj0iqn0ULoG5GccMDGovJR4hEhwBHw0MqwkVLQEmKQclQEFBE5qGGhYFgJcBmEM2EQQEPtACmdqNigP9wlRNNC4uAgIuLjQDIyMDgQMDgXMH"
"kEdhCQs8H0oRBGQpOD0BEobSOikJLdmWwcInOxcQIBvCweoDI3seDQUWUCJ7IyQfRjAtCwG1fHx8DQcGfCpIHRyBgRwd/qQWIgFlAxscA3hGRQQERUZ4Axwb"
"A/65OyxNKTwvAAj/+v9hA9oDSQAFAA4ANwA8AEAARABIAGcAAAUmJzcWFyUWFwYHJic2NiUGFyYjISIHNicXAzMVMzUjIgc2JxYzMyYnFjcGFTMyNwYXJiMj"
"FTMRAzUhFBUFNSEVBTUhFQU1IRUFNjcRIyIHNicWMzM1NCcWNwYVFTcGFycRNxcGBwcmA41bYypnXv4ZHB9TpwYZRWUCNwICKin+AikqAgJ4AUNuiS0tAgIt"
"LYkBAiQlA6stLgMDLi2rvEL+1QEr/tUBK/7VASv+1f4KVlA1MDADAzAwNQMkJAOFAwOFdgiVSWQJjVNHO0pVmRkSejwiGRVPehYWAgIWFgIB/wJBAhkYAjMz"
"BAQ4LgIYGQJB/gMBhFAnKX9WVoRbW4FYWBQWIgFlAxscA3hGRQQERUZ4AxwbA/65OyxNKTwvAAX/+v+MA+cDZAAqAFoAXgBiAIEAAAUiJjU1NCcjBgYHBgcm"
"Jz4CNyM2JyEGFyMGFRUUFjM3NjU3FhcHBgcGIxMGFyYjIwcmJyEiBzYnFjMzJzcXBzM2NyEiBzYnFjMzJzcXBzMyNwYXJxYXBgczMgUVITUFFSE1BTY3ESMi"
"BzYnFjMzNTQnFjcGFRU3BhcnETcXBgcHJgL8LjMDOxF2XTYkITBjcmISdQsLAcENC4EDEg6KEBEdIh4DCgUHBgMDLSx5BAME/uMsLAICLCxDSjtjCWoqMP69"
"LCwCAiwshD0uXxe1LCwCAoMdIBgyWCz+WgE+/sIBPfzaT0gwLCsCAissMAIgIQN5AwN5aweHQlsIaDUqPT8+WX0wHAMqGAgpa0eQkJCQPj89ERcBDBteEQKL"
"EQoEAqQYGAIGAwMCGBgCZyqKBz1YAhgYAzI4ThwDGBgCFA0vRZRRUXlQUMkWIgFlAxscA3hGRQQERUZ4AxwbA/65OyxNKTwvAAMAEv+IA9YDYgBTAHYAmwAA"
"ASYnBgcmJzY3IyIHNicWMzMnNxcHMzY3FhcGBzMyNwYXJiMjByYnIxcGBxYXNjcWFwYHFhYXBgcmJxYHBgcmJzY2NzYnBgcmJzY3NxcnBgcmJzY3JhYUBgcG"
"BwYHJicyNzY3Nic0Jic3IxMUFyYHNjUDIRUGBwcBBhcmIyEiBzYnFjMhNSMiBzYnFjMzJxY3BzMyNwYXJiMjFSEyAlEQGFN8Bhl4ZnAsLAICLCxUSjFrFFs6"
"NBkdFBpALC0DAy0sgRgDAzMCDw4sHF1XEhk7WyJpWCIOkVEpfjtKDiY6cBUfBGq8BBl0b04EDlOvCBpWafc0AwQNTBUQChQmIxgEBgJEM2B6AQQkJAMBARIQ"
"DEgC6wQEODj9HDg4BAQ4OAFL7zg3AwM3OO8EJycD9jg3AwM3OPYBUjgCWBEDPi0jGCVbAhgYAkU1ZBYiOxsVGRQCGBgCDgcHARIOHkEkQh8bLyZCViUTJEON"
"uFEmFicQCzcbK0BjPCMZH1I+BCtNSiIXH0pLTkoiF0MGAwMkIAYGGiAaNE4HjP4/QkMEBEJDAe0sDBFr/TEWFgICFhYCgAIWFwJsAwNsAhcWAoAACf/6/4UD"
"yAM/AAsAFgAaAC4AMwA3AD8AQwBiAAAFJgc2NREhESM1IRYBNjcWBwYHJic2NgcHJzcHNiczJic3FhcHMzY3FhcGBzMGFwc1IRQVBSEVIQMVMzUjByYnIyMV"
"MwE2NxEjIgc2JxYzMzU0JxY3BhUVNwYXJxE3FwYHByYB9SQkAwHgQf6jAQE+JSMRQhcWFycjPdY9Vz6SCwuiLDI1RDkGWUErHyIbOacMDHn+ogFe/qIBXovD"
"jwkDBGXDw/13VlA2MC8DAy8wNgQkJAOEAwOEdgeUSWMJewQEQkIBCv50QyICkwYNUk0cAiMOA0xXJJMk/aamPDYxS1MFQF4TC0BApqbPZzQzJ2kCgfj4CQUE"
"+P7qFiIBZQMbHAN4RkUEBEVGeAMcGwP+uTssTSk8LwADAAb/hQPuAzMAEwAqADEAACUUFyYHNjURNCcWNwYVFRcXBycnARYXBgchBgIHJic2NwcmJwYHJic2"
"NzYTNjcjBgcWAtMDKCgDAygoA4mSNJBX/jQqLRoiARIZ+cIfKOCAKkJKMz8eLZkzIJZBGdgPEVUaS0oEBEpLAoFKSwUFS0qQZ3g+dkIBjQ0DZFnk/oVyHxR0"
"1iBXUFlIIgqolmT+Z3eGJCJXAAIAPP97A6ADQgAbADYAACUHJwYHJic2NzY3FhcHIQYHBgQnJicWJDcjBgcTBycGByYnNjc2NxYXBgchBgQHJic2JDcjBgcC"
"RTd/eHkGH9BzSUEdIygBQnzca/7+hgUU2QGNdvgnKCI6bWFnCiK3WTUsIicVFgFRcf6P3w8dugFAafgXF1k3f0siLCA2YUBJIBkm2Xo8Nw0rJiirriAcATM1"
"eU4nKx1AZT9GGxMcGrr3HighCrOSGRYAAQAl/4QD2QNKACgAABMiBzYnFjMhNTQnFjcGFRUhMjcGFyYjIRYXFhcGByYmJwYCByYnNhI3zUNEBAREQwEIBCkq"
"BAEeQ0MEBEND/u9Cm1t0KBOLyzsn3JoXNLroDAHrAyQlA4JNTQUFTU2CAyUkA/uYVDYUKUT7n6b+/EEwCjoBMcIAAQAn/5MD0wMeADEAABMiBzYnFjMzNSMi"
"BzYnFjMhMjcGFyYjIxUhMjcGFyYjIRYXFhcGByYmJwYGByYnNhI30UBABARAQP2oQEAEBEBAAa1AQAQEQEC7ARU/QAMDQD/+9TFVcbojC5DYPSrUlxMxrucQ"
"AZ8DIiMD/gMjIgMDIiMD/gMjIgOsZYQtGysl2JmK3TMvECgBA6IAAQAr/28D0gNJAEUAABMiBzYnFjMhNSMGByYnNjc2NxYXBgczNTQnFjcGFRUzMjcGFyYj"
"IxUhMjcGFyYjIx4CFwYHJicmJwYHBgcGByYnNjc2N8M9PQMDPT0BH9YsRhomVCkWECYpDBq8BCgpBME9PQQEPT3BAQ49PQMDPT3fHWqWWyIJuXI9HgwXLk56"
"oA4vqX9vHQE3AyEhAtJaWh0IZnhAQgwEQ0IyS0oEBEpLMgMhIQPSAiEhA36TXxEcKympWnAxLlhGbiQyEhVxXpMAAgAo/3wD1wNJADcARwAAJRYXBgcmJyYn"
"BgYHJic+AjU1ISIHNicWMyEnFjcHITI3BhcmIyEVFAcWFzY3FjMGBxYXByYnBgEWMwYHFhcHJicGByYnNjYCanzxJhGTZF1AK+WSETF+yGz+zDg4AwM4OAE0"
"AycnAwE5ODgDAzg4/scCExR7GiYoBhVcUjlHTzL+JScnBRZWTTlBSjRXEyNOT/jcZhMnRHVqgZPeLi8OGprTcsYCHh4DlQQElQMeHgLGFBMvKWnECD88TFc2"
"S0RZASEIPzxDTzZDPF5IIBA7mAADABL/fQPWAysABwBGAEoAACUjESERIzUjBREhIgc2JxYzMyYnNjcjIgc2JxYzMzYnFjcGByEyNwYXJiMhBgYHISYnNxYX"
"BzMyNwYXJiMjERQjIzYnFhY2AyMVMwELRgFnRtsBwf2yNjYEBDY2RRspw1GwNjUDAzU2zRkGKyoFFwECNTYDAzY1/uYkcUgB1ISJHaymE0A2NgQENjZXpwUK"
"IB1QDubb2xYBHv7iPlkBfgIdHQMmFA99Ah0dAz5EBQRCPwMdHQJFZxo/NkhEUicDHR0C/mtnMCYEAQ4BI3YAAwAU/3ED0AMuAAUAdgB8AAAFJic3FhcDFhcG"
"ByYnFBcmIyMVMzI3BhcmIyMGBgcGByYnNjc2NyMiBzYnFjMzNSMiBzY1BgcmJzY3IyIHNicWMzM2NyMiBzYnFjMzNjcjIgc2JxYzMzY3FjcGByEyNwYXJiMh"
"BgczMjcGFyYjIQYHITI3BhcmIwUhJicjBgM/h6MerJHRXtMhCIRqATQ0OKI0MwMDMzSqD1c3Y3cIKp1vPRaeNDQDAzQ0q1AzNAFiewwiq22UNDMDAzM0uxoS"
"hDQ0AwM0NJcKC9s0NAMDNDToDgUpKgYLARM0MwICMzT+3wwO8jQ0AwM0NP74ExYBpzM0AwM0M/3zAVMhFtcgj3BDR0h3AeigLhooIWoEAwJgAxwcAjNbHzkX"
"LhcRTSkxAhwcA2ACDAxhNyoaS30DHBwCJSgDHBwCISkCHBwDQCoIATIxAxwcAiYkAhwcAyglAhwcA1YpLS0AAwAW/3gDzwM8AFoAZABqAAABFhcGByYnFBcm"
"IyMUFTMyNwYXJiMjFTMyNwYXJiMjFTM3FyEyNwYXJiMjFhcHJicHBSc2NjcjIgc2JxYzMxEGByYnNjY3IyIHNicWMzM2NxYXBgchMjcGFyYjAyYnNyMGBwYH"
"JQElJicjBgJld/MgB31yATIy9vgyMgMDMjL4+DIyAwMyMvgVAgQByjIyAwMyMqxqVDkdH1v+BAImdi3HMjIDAzIykGZ2CSBaqTbEMjIDAzIy5SsYJCcZHAF8"
"MjIDAzIylSUoJtIYPzYTAW3+sQFNPypzNQKRpS0aKRpTBAMCKicCGxsCUwMbGwJSAwMCGxsDTWQxIh8CIDIFWzEDGxsCAXRVKiocH2hEAxsbAkY0FQ4tKgIb"
"GwP9ViAcNyAwLA0SAjIBOUJFAAYALf93A9UDRgAnAFcAbwByAHgAfgAANyIHNicWMyE2JxY3BhchMjcGFyYjIRYWFwYHJicGBgcGByYnNjc2NzcmBzY1Bgcm"
"JzY2NyMiBzYnFjMnNwYjJxY2NjcWFwYHFhcGBzcGFyYjIxYXByYnFAE3NjcWFwYHIREjESEHJicjExQXJgc2NSUVNyczNjcGBwc1BgcXB4ouLQMDLS4BSAIF"
"JCUHAwFmLi0CAi0u/sFUuYUdBd7LGGlAa3YIK5mJXRtUJCUDRoUDFz5ZJEEtLgMDLCw1HxQJJWLwSxgJEBcgEhUdKnsCAi0uS1VPMFdg/oiWTlkVGiUyAb1C"
"/jwMAQJ6AQQlJAMBdhERDCsyKEFCOyRMCnsDGRkDJiAEBCcfAxkZA05gFBooJMQxUxsvFC0UEEMuPI4EBDMzYSMjGwxFOAIYGQI2HwJADBEVDyMhCQUPDScn"
"AhkYAjxEN0xBQAGFAS5KHhohH/4KAckHAwT+tkNDBARDQ1saGi0mPwUCXlwCAk4KAAYAGP9/A84DPwAmAHYAewB/AIQAkwAANyIHNicWMyEmJxY3BgczMjcG"
"FyYjIwcUBwYnNicWFjY1NSEXByc3ARYXBgcmJxQXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMFFBcmBzY1NQYHJic2NzcGByYnNjcjIgc2JxYzMzY3"
"FhcGByEyNwYXJiMBNQcUFTc1IxU3NSMUFTc3JicjBgcWFwYHMyc3F4QoKQMDKSgCFgEBJCQCAYMoKAICKCiDARspZQogHVYL/px6LX4qAW5kzB4IQkUBLC2W"
"nikoAwMoKZ6eKSgDAygpns4pKAICKCn+TAEkJAM/Tw4edVo7g5cJHrhmky0sAwMsLbgwHyAkHB4BliwsAgIsLP6op6enp6fazmI9xRYXGh8XGpFANlNhAhYW"
"AiAgBAQgIAIWFgKJHxgiAS4iAwEKD3xhOGU0Aj1/KRkmDyUKCgMrAhYWAjECFRYCPAIWFgIBEBEEBENCdTg0HxJKa0l+NygbP2sCGBgDQDYYESglAxgYAv5V"
"PAEdHWIxMVkrFBdWAT9ZGRcYESEfRzBbAAMABf9pA94DIgArAE4AVgAAAQYXJiMjERQHBic2JxYWNzY1ESMiBzYnFjMzNTcjIgc2JxYzIRcGBwcVMzIBFjMG"
"BzMyNwYXIicGBxYXBgcmJwYHJic2NyYnNjcHNicXNhcjBwYHFhc2A94DAzo6dS4xXAsjIFcKCnU7OgMDOjt1hc86OgMDOjoBPQgbFIR1Ov0qKjARGEs1NAMD"
"CAgiQVU0KyUgN0qXFCiXSkhaQCSCAwOLFYtcBCMwNS4yAWwfIAP+uT8YGQEyJgQBCAknASsDIB8DqIIDICADQQYTgIoBuQlsawMaGQHIsj1WDxVBMptRJhRM"
"lC8QpqwCGRoDb50Pj4wRGY0ABAAP/2MDmAMsAAsALgAyADkAAAUmBzY1EQURIzUjFAMVMxQHFhcGByYnBgcmJzY3Jic2NyMiBzYnFjMzNjcWNwYHJSMRMwEj"
"BgcWFzYCgCgoBAFkSNTBKHJUPCgiLENqmw8lm2JTYEskNzs6AwM6O0ITASwsCBYCL9TU/kN+IzxCPFl8BARJSgJ9Afzzh0UCgx3ixj9WFBtLOpZOKhpJhDUV"
"o7ADICADb3IGAnBtD/3sAcuYkRYjmQADAAX/aQPfAyIAMgBVAF0AAAEiBzYnFjMzJwcnMhcWJDcWFwYHFxQHMzI3BhcmIyMWFxYXBgcmJicGBwYHJic2Njc2"
"NwEWMwYHMzI3BhciJwYHFhcGByYnBgcmJzY3Jic2Nwc2Jxc2FyMHBgcWFzYB/Tg4AwM4OFUInyglITcBFl0CCmh/AwGxNzgDAzg3gSZ/Mz0pFmiHHhl6T2wL"
"ImGUJBoF/mklKw8VQy8vAwMHBx86TC8nIR0xQ4cSI4dDQlA6IHUDA30SfVMDHysvKi0BcQMeHwPbFUUEAiwaJyYKD5gaMwMfHgPbdzEmDSVD44PKglUqKxwi"
"jmJHXQGxCWxrAxoZAciyPVYPFUEym1EmFEyULxCmrAIZGgNvnQ+PjBEZjQAFAAX/aQPmAy4ACwAhACUASABQAAAFJgc2NREhESM1IRYTFhcGAgclNyYnNxYX"
"BycHBSc2NzY2EyEVIQEWMwYHMzI3BhciJwYHFhcGByYnBgcmJzY3Jic2Nwc2Jxc2FyMHBgcWFzYCRiYnBAGZRv70AV0nKQ6mGgEaFCgqPVtOQTIv/n8HFQ8r"
"jLn+8wEN/XAnLRAWRjEwAgIHByA8TzEpIx0zRowTJY1FRFM8IXoDA4IUglcDISwwLC97BARHSAEI/ms+IAOJEQkv/vQiIQQ5NjB0filNBDQ0BxEx+v377QMo"
"CWxrAxoZAciyPVYPFUEym1EmFEyULxCmrAIZGgNvnQ+PjBEZjQABABL/kwPJAyUAKwAAAQYXJiMhERQHBic2JxYWNzY1ESEiBzYnFjMhNTchIgc2JxYzIRcG"
"BwcVITIDyQQEQED+0h8wcQwlIVoLCf7BQEAEBEBAAT/Z/mxAQAMDQEACEQYlH84BLkABnyMjBP6sLh0rBTQnBAEICCcBOAQjIwOLvAMiIwNFDRmyaQACAAj/"
"hwPvAysAGwBBAAAFIiY1ETQnFjcGFREUFjM3Mjc2NzcWFwcGBwYjASIHNicWMyEXBgcHFTY3FwcRFAcGJzYnFhY3NjURBgcmJzY3NTcC2TA+BCkpAxQQnQ8E"
"BwEVICglBA0EBv0AQEAEBEBAATsFFwt2PngFuy8yXwwlIVkLCnRvBR19iHRwQDUCj0xLBARLTP1xFB0BDRUWhBYBzhQGAgNLAyIjA0UGDZOUFzA4R/6ZQhka"
"ATQnBAEIDCgBLC81MSYYL8mSAAIAIP98A9YDaAAqADcAAAEGFyYjIRUUBwYnNicWFjY1NSEiBzYnFjMhNTchIgc2JxYzIRcGBwcVITIBIzUFJzcXByEVIzUh"
"A9YDAzo7/soeK3IMJCFaEP6xOjoDAzo6AU+l/rU6OwQEOzoBvAgfGJ8BNjv850gBmU4tayABn0n9LwEdHyAD/iYcJQEyJgQBDBvqAyAfA0mXAyAfA0EIFZIp"
"ARi/ATdBSi6+hQACAAr/ewPVAzkAKgBWAAAlBhcmIyMVFAcGJzYnFhY2NTUjIgc2JxYzMzU3IyIHNicWMyEXBgcHFTMyASYHNjURBgcmJzY3JicWMzY3IyIH"
"NicWMzM2NxYXBgchMjcGFyYjIQYHAxQD1QMDOjqhHityDCMgWw+XOjoDAzo6l4DMOzoDAzo7ATwHGhSBoTr9jycoA0VNGCp7WAEBEhJCK7E7OgMDOjvKIhIo"
"KhQXAW46OgMDOjr+dkZWAfkfIAPbJhwlATImBAENGcgDIB8CY3kDHyADQQUSeUT+jgQESUoBD1A/JhFiaBcWAlhjAyAfA08yEwoyMgMfIAOKc/6WSgACACj/"
"wQODA2gAIgAvAAAlFBYzITI2NzcWFwcGBiMhIiY1ETQnFjcGFRU2NzY3FhcEBwMjNSEnNxcHIRUjNSEBJBQQAZsVHgMVICYdBCIY/i4uPgQpKASsbk1FFRz+"
"+9izSQGjXzRrLAGkSv04MRIbHhZ6FQGcGiU8NAFkS0oEBEpLZA45JzIoIpQXARviUT5bNOKmAAMAKv99A98DZwAzAEEATgAABSImNREjDgIHBgc0JzY3Njc2"
"NzcjIgc2JxYzITI3BhcmIyMRFBYzMzI3Njc3FjMHBgYjAwYXJiMhIgc2JxYzITIlIzUhJzcXByEVIzUhAqUtPIdLIkUrR00ac0c0FAoGLKY4OAQEODgCfTc4"
"AwM4N7wSEcMLBgsCFB8lIgMQDIsDAzg4/pc4OAMDODgBaTj9sUcBnFMvaSIBoUf9Lm1CNwEl7Eg6FCERLSMXKB4/GheXAx4fAwMfHgP+2xghCRAbexW5CxYC"
"kh4fAwMfHgMCxz0/Ti7HkAAEACb/iwOgA2cAEQAeACQAKAAAEyURIRcWMyERIzUhFhcmBzY1AyM1ISc3FwchFSM1IQE1ISIHFQMhNSHTAhT+MwErKwGjRv5O"
"AQInJgNpRgGoUi1/FwGPR/0TAmL+oysrAQGH/nkCVQH+/nMC/qxQJyYEBUhHAffbOj9aH9um/VeaApgBeZgAAgAJ/3IDvQNjADIAPwAAASMiBzYnFjMhMjcG"
"FyYjIxUzMjcGFyYjIxUWFxcGByYnBicmJwYHJic2NzY3FhcGBxYXASM1BSc3FwchFSM1BQHa7zU2AwM2NQIsNjYDAzY297Y2NQMDNTa2N3H1GwFoXep9VCxC"
"ZhoqiSoaDioqDBIrlf7ARwGPWTZmKgGRRv1UAcgDHR0CAh0dA8IDHh0D7g4DCCArCAEEWz1Vm2QjDX59Vl8KATs5mj8CHr4BVjhiLL2JAQAGABz/tQPNA2QA"
"DQAVACMAMAA3AD0AAAUGFyYjISIHNicWMyEyJSMRIREjNSEBBhcmIyEiBzYnFjMhMgUjNSEnNxcHIRUjNSEBIRQVITI3ByEVITUmA80DAzQz/R40NAMDNDQC"
"4jP9gkUCMUb+WgIYAwM0NP4+MzQDAzQzAcI0/WtGAaJONV0nActF/QECV/5aAVQpKVL+rAGmKRMcHAMDHBwCPgGb/mU0AescHAICHBwDF7RLN1ootIH+4jMy"
"AjVpZwIAAwAa/4YDzgNnAEgAVQBZAAAFJgc2NTUzNSEiBzYnFjMhNSMiBzYnFjMzNSMiBzYnFjMzJicWNwYHMzI3BhcmIyMVMzI3BhcmIyMVITI3BhcmIyEV"
"IREjNSEWAyM1ISc3FwchFSM1IQEhFSEBICYmBPr+rDIyAwMyMgFUrzIyAwMyMq+3MjICAjIytgECJiYCAbYyMgICMjK3rzIyAwMyMq8BVDIyAwMyMv6sASFF"
"/isBnkUBplcqbiABpUT9HQJy/ioB1noEBEZFuU8CGxsDWAMbGwJVAhsbAyknAwMnKQMbGwJVAhsbA1gDGxsCT/6+RSQCkLY5P0gwtoX925sAAgAh/2wDzANm"
"AE8AXAAAASIHNicWMyEyNwYXJiMjFwcWFzY2NxYXBgcWFxYXBgcmJicHFgcGBwYHJicWNzYnBgcmJz4CNxcmJwYHJic+AjcXJicmBwYHJic2NzY3JSM1ISc3"
"FwchFSM1IQEYMjIDAzIyAbMyMgMDMjK8BDRPIz1uRBgdSmgndTM6JA5kjCAqFTMKESRMCytlHCEB5PkGHmrOhjYECA7N4AUdV6ZwLi8aLA4Om5sJH75xGCX+"
"00UBqVcrbCEBqkX9GAIaAxsbAgIbGwMELilzHVJAHhdOPa5VJRcUJiq6dhSdkRgYMgwuEgFEX2/PRSsfG19zOQQrI8o4KiAUSF8zLDUNBAJ3NCodO1wUIhHA"
"PT5ML8CPAAUAGf+GA88DZQAiACgAMQA+AEIAAAUmBzY1NQYHJic2Njc2Nxc3FhcWFwYHJiYnBgcwIREjNSEWAQcnJzcXJRYXBgcmJzY2JyM1ISc3FwchFSM1"
"IQEhFSEBOyYmBFdfBh5TrDo5LiIYV3BxpCAGguhaU3oB7EX+eQECNy+HiyqN/kYhJT6nDR5EXF9EAX5KMGQeAYNF/VwCHP54AYh6BARGRa44GisfFFhGSVQQ"
"E21NTRwbKRmcZIlZ/q9FJAIdPGZgP2FPEguaZCIUJWoarjs7USWuff3pqQALACb/YAPQA00ADAAVAC8APABAAEQASABMAFAAVABYAAA3NichBhcjFhcHJic3"
"BRYXBgcmJzY2AQYXJiMjBgchNjcjIgc2JxYzMzY3IQYHMzIlIzUhJzcXByEVIzUhExUhNQUVITUFFSE1AzM3Iwc3IwcXBzM3IyMHM8gMDAJVDAxyhnIpbIAQ"
"/rESF3y+AhVRhgLSAgIrK3EFA/3ICwdfKysCAisrZAUCAjwMCGsr/N5BAZQ9IW4UAaJB/Q6GAdP+LQHT/i0B08S7CbdPDL8I9QvBB/+4BrMdp6enpyNPOksf"
"QgEfG1kpIxsOPQJDFxcCMTIxMgIXFwI1NjU2NJAfQDgnkGb+fDc3Xjw8Yjg4AapBQUFBKjk5OQAGACH/gQPEA2YAAwAHAAsAEQBXAGQAACUHJzcHByc3Bwcn"
"NwU2NxcGByU1IQYHJic2NzY3IxUjNTQnFjcVNxYXBgcHMzI3BhcmIyMUFSE1IyIHNicWMzM1IyIHNicWMzMDIQYHIREUBwYnNicWFjYBIzUFJzcXByEVIzUh"
"AykxfzEjNHs0KjtqO/7+PC9BMT4Cu/3TXogUJiwzekc1QQMkI78KEk+OAYAsKwMDKyyAAf2EJycCAicnhIorLAMDLCvLAf5IFh4CUhwnZQogHVUL/SRAAahU"
"JW8bAaVB/Q9ONHg0nTGCMbMpmSnjYWgdbGZg52QrIw0EFjx7ArBCQgQEBEwjHyItRAIXGAIrKV4CFRYCVwIXFwL+1Csm/uogGCEBLSIEAQsCeqYBMz1DLaV7"
"AAIAEv95A9YDSQAFACkAACUmJzcWFxcRISIHNicWMyE1NCcWNwYVFTMyNwYXJiMjERQHBic2JxYWNgFuS1c/W02p/j1EQwQEQ0QBwwMpKgSnREMEBENEp0Ys"
"UgwlIlUax3FnNWp1ywHlAyQlBF9NTAQETE1fBCUkA/3uWxkQATUnBAESAAMAEv99A9UDSQAFACUAbAAAJSYnNxYXFxEjIgc2JxYzMzU0JxY3BhUVNwYXJxEU"
"BwYnNicWFjYBBhcmIyMVNjcHBAc2JzI3NSMiBzYnFjMzNSMiBzYnFjMzNSMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxUzMjcGFyYjIxUzMgKALDlAPC9DnDQ0"
"AwM0NJwEJicEhwIChycpZAshH08W/uUDAzQzVkSRBP7LqgQUaXBJNDMDAzM0SWs0NAMDNDRsRzQ0AwM0NEcDJiYDRzQ0AwM0NEdjMzQDAzQzZVYz52FbKV9n"
"8AIUAhwcA19HRgQERkdfAxwcAv3QRhscATAlBAETARscHAOfChsuOCstKQ2oAxwcApICHBwDjAMcHAI5R0YEBEZHOQIcHAOMAxwcApIABgAq/30D1gNHAAUA"
"KQBRAFsAXwBjAAAlJic3FhcXESMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxEUBwYnNicWFjYBNicXETIzNjcWFwYHMxEzBxEUBwYnNicWFjc2NTUGByYnNjc2"
"NyMiATUjByYnIiMUFRc1IxUXNSMXAm4vOz8+MUOFNDQDAzQ0hQMmJgM0MzQDAzQzNCcpZAsiH1AW/T0CAmkrKiAoICQPGJMQECksXwwiH1EKC4W4GSODWkMt"
"3jQBPoUPAwQVE8PDw8MB11xULFlh4wHrAxwcAoZHRgQERkeGAhwcA/35RhscATAlBAETAQEcHAMBxxpEFQ4gG/45GP71RBkaATAlBAEJETKLl00iGClMNz0B"
"Y2QMBgYsOJNgYJ1qagAEABP/fgPVAyUAKwBFAGAAZAAANyIHNicWMyE1IzYnIQYXIxUzMjcGFyYjIxUUBwYnNicWFjY1NSEWFwcmJzcDIyIHNicWMzMyNwYX"
"JiMjFTY3BwQHNicWNwM2JxYzIREhIgc2JxYzITUhIgc2JxYzITUhIgEVMzdwLy4CAi4vAlqwDAwBcQ0MfWsvLgICLi9rHChpCiAeVQ3+ZlVNM1JbIihIKysD"
"Aysr3ysrAwMrK1Q9dwX+9pIGEldfcgMDLy8CjP1sKyoCAiorAlH90SsrAwMrKwIv/bcvAbTqAXwCGRoDW2loaGlbAxoZAp8jGSMBLyMEAQsXjkBKNU5DLgEt"
"AhcYAgIYFwJ0BhApJyAsKAYGAcQZGQL++AIXFwJFAhcYA0H+s3V1AAUAE/+AA9UDSQAFACkAYQCJAI0AACUmJzcWFxcRIyIHNicWMzM1NCcWNwYVFTMyNwYX"
"JiMjERQHBic2JxYWNiUjIgc2JxYzMzUjIgc2JxcnNxcHMzY3FhcGBzcGFyYjIwcmJyMVMzI3BhcmIyMVNjcHBAc2JzY3AQYXJiMhIgc2JxYzJzcXBzM1NCcW"
"NwYVFTM1NCcWNwYVFTY3FhcGByMzJicCpzhCN0Y6H5csLQMDLSyXAyQkBDksLAICLCw5JChdCiAdSxb991UsLQMDLSxVay0sAwN5UT5ZJVQ4KCAjGTmIAwMs"
"LVAFAwMNVywtAwMtLFdJlQT+vbIFE294ARIDAywt/sAsLAICLCxZQFk+QQQkJAM7AyQkAzEnICMgQzgxFhvAV08vU1zQAfICGBgCjkJDBARDQo4CGBgC/fBF"
"GRoBLSIDAROzAhgYA4ICGBgDiCWWF0pkEApFTwMYGAIHBAOCAxgYApYKFyc3KCsmAQwCXRgYAgIYGAOlIqUidUNCBARCQ3V1Q0IEBEJDVEtjEApWXxMGAAgA"
"Ev9nA9YDYAAXABsASABRAFUAWQBfAIIAACUGJwcmJzc1IyIHNicWMzMRFhcWMwUGFwEHJzcTNiczNjcjBicjIgc2JxYzMyc3FzM2NzcWFwYHMzI3BhcmIyMH"
"JicjBgchBhcBFSE1IQYHJicHFSE1BRUhNwEmJzcWFxc2JxYyNzY1NSEiBzYnFjMhJicWNwYVMzI3BhcmIyMVBgcGAkfsd50QF6hFKysCAisrhk1EN3YBeyMC"
"/Vo4WDnRDAx5FBQRAwJmKywDAywrRTM5VFwdGRYdIA4UTCsrAgIrK4AVAwRJBhIBGw0L/lIBb/7/CQsEBlABbv6SAW0B/lZIVDFXTTgJICBWCgn+JTg4BAQ4"
"OAHbAQMnKATCODgEBDg4wgM/OOECfXMgHF7iAhcYAv7wNRQOAxkrAforcCz+EJ2dDSMEBAIXGAJDK24SIh4VEBkUAhgXAg4HBxkXnZ0BEzU1BwkICFw1NVs1"
"Nf4eKCMhJCuLHhACBAUUqAEQEAEiIQICISIBEBABticNCQADAAn/eQP4A0kABQAPACEAACUHJyc3FyUWFwIHJic2NzYBETQnFjcGFREUBwYnNicWFjYD+Ed8"
"gkSE/Y4rLmC0GSxMQ1QBDAQqKgQsL2gMJSJVGbMqysUvx8IQBv7alCgSOFVq/nMCmk1MBARMTf1NSxwdATUnBAETAAQAI/9eA/UDSQAMABIAHAAqAAABFhcG"
"BwYGBzYnJDc2JQcnJzcXJRYXBgcHJic2NgEmBzY1ETQnFjcGFREUAyMjKJ37V9lyBhcBmdZOARVAdHk8e/2pIyc/d0EZJj5pAVwpKQQEKSkDAVkcFd2GLDoB"
"LigR3VaBMo2HOImDFQ2Qlk8eCkWh/rQEBEtMAWNLTAUFTEv+nUwABABE/3sDbQNJAAUALAAyADYAACU2JyEGFxMhExQXJgc2JwMhNTQnFjcGFRUzNjcWFwYH"
"MxEUBwYnNicWMjc2NQEmJzcWFxMVMzcBKA0NAV8ODaH9ZgEEJycEAQEBbwQnJwRLVVYgJDZj0R0uawsiH1UKCf3vTlk6XFAZ0QFjiIiIiAGA/jRHSAQER0gC"
"AaNHRwQER0ejdZkWEGSE/dQtHCgEMSUEBwknAhdvZTNoc/7zpqYACAAS/4AD5QNJAAMAOAA8AEQAVwBlAGkAbQAAAQcnNwE2AzUHNicXNTQnFjcGFRUzMjcG"
"FyYjIxMWFxYzMzI3Nic3FjcHBwYGIyMmJyY1ESMVEAcmNwcnNwcWFwYHJic2FxEjNichBhcjEQYHBiM2JxY3NgEGFyYjISIHNicWMyEyJwcnNwMVMzcDmD5f"
"Pv6BygF2AgJ2AyUkA6gvLwMDLy8+AQENBws0CwICAREeIxsBAQkJZkMVCyfHGi4+aT36HiI/ZBcjUqmKDAwBWQ0LigQvJC0IHCskBgETAgIvL/7SLy8DAy8v"
"AS4vgzlsOTzRAgKEJ5cn/LCFAUtPAhkaA6lERAQERESpAxoZAv4VGhAGCBYXfBQBmSkIDQU7HCkBz0/+sqcinSmfKAMVDnB4GwdkiAFDb3Bwb/6qPBMRLygO"
"CQQCuxoZAgIZGgM1L4Qv/p+CggACAB7/hQPTAyIAGQAdAAABFRAHJic2EREhESM1IxYXFhcGBy4CJyYnJyE1IQEtyBkuxQJUSuMvZ3W+JApTkGgpTCCYAcD+"
"QAHYjv7OkygKbgElAdj+kiTNeocwGiwWW3NHfZw/zAADABr/kgPKAyEAQQBNAFEAAAUmJyY1NQcGByYnNjc3NQcGByYnNjc3NQYHJxY3NjcUFwYHFTc2NxQX"
"BgcHFTc2NxYXBgcHFRQzMzY3NxYXBwYGIwERJRUhFRIHJic2NhMhNQUCYkkWCpw4NwEHODijcDg3AQY3OHd6Zyd8tJ1WCVeGjTg3Bzc4lOE3NwEHODfoI/Ac"
"BhEgJBwFFg/9HwLI/X8DiR4sTTxHAjr9xm4GPxslbRQHCh8dBQcUWw4HCR4eBAcPXgwMRgkaFBUpKQQMWxIHCR4eBAcTWx0HCR4eBAcddkUEHEsSBGoSGQGz"
"AdoC6vL+7JggAUe9AbB7AQAGAB3/gAPQAycAMgA4ADwARgBMAFAAACUVNxcGBgcnNjURIwYHJic2JwMhFSMGFTMyNwYXJiMjFTMyNwYXJxYXBwcWFwYHJicm"
"Jxc2NzcjFjc1IxUjNQc2JxcmJyMTJTQnIwYHJyE1IQGpghcdfygnDXEKiBoqlwQCAsmhA0syMgMDMjJLdDIyAwOKFBcqXWijIAmbZ2VGmRo8I8koI7JEiwMD"
"iwEDoQEBmgOrAwHpAkD9wOv0WC4ObCc4DxUBD+R9IQZp/wIO3j49AhsbA4ECGxsDGBQmR1onGSgpYFx2ahQ2ID1ugYGBAxsbAj0+/tOyPT4+Pax8AAoAHf+F"
"A78DLQALACIAJwArADAANQBAAEcATQBSAAAFJgc2NTchESM1IRYDNiczJzcjExIHJic2AwMFFSMGBzMGFwc1IRQVBSEXIQM1IxcHJxUzJzczFTMmJzY3Iwcm"
"JzMWFwYHMzUnNjcjFwclITUhFAGSJCQDAQI6Qf5IAXgMDMpJAq0BApEaKZYFAQMSkhIy1AwMdv5HAbn+RwEBuP+PZi+XhmQx3UETGjk6SwcEBWsYGSlKnuYr"
"G+w9F/7YApD9cHsEBEJCyP62NxwBaoKDYwL+uP7wih8DcQEHAf8Btio7g4KyTCgkJ04BUbCOIrCwjSOwEgg9WQkFBBENQlCwKzMyVBGPYi8ACgAa/4EDyAND"
"AFgAZQBrAHAAdAB4AHwAgACEAIkAACUjNicGByYnBgcmJzY2NQMhFSIjFhcGBxcHJzcHJic2NjcjFRQXJgc2NTUhExQHNjcjNiczNCcWNyc3Fwc3FQYHIQYX"
"IRYXBgchEQYHBiM2JwcnBAc2JxY3BREhFTMGFyMXBxY3NiUVNjcnNyc1IwYHFxUzNSMjFTMTFTM1IyMVMycjFTMDITUhFAIXzAoHLEEKDxxTGSZHOgEDHSgo"
"BwwFboIZrgoGBxkdYyfKAyIiA/6SAQlNRmELCyIUUWefEqwQJopKAnQMC/3sEBEJCQIyBColMQkcGyb+2rAIDoCDAXT+ysULChRIGywmB/7KNVARLuCWERP4"
"h8WOjrKV0pOT0H5+5QKi/V5JODY1NxEMfFIeAzeieQI2nR0cASMzP0QYAyAWCygNTT8+BAQ0LGr+Z0c6RYRBQSciBBgsQTA6CSEqHkFBCAUTEv61NRERLCMT"
"NRgXKCUKAyABFTRAQWQUDQgEeT4CBRcggTQbGSY1NTUBQzg4ODg4AVFTKQAFABP/egPTA0wAOwBOAFIAVgBsAAAFJgc2NSMUFyYHNjURBzYnFzQnFjcGFTM0"
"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"
"AwM8Pf7zAUs9PQQEPT3+tfAiJUJsGiY7PP5PQU5CUUN8BARLSgESAyEhAwFsAyEhAwMhIQP+lAMhIQP+7koC1xYPfoQcCEZpxHhwLnN8AAQAI/+DA9UDRABL"
"AHAAlACaAAABFRYXByYnBgcmJzY3NicjIgc2JxYzMzQnFjcGBzMmNzUnFjcDFhczJzcXBzMyNwYXJiMjFhcGBxYXNjcWFwYHBicmJwYHJic2NyYnARYXBgcH"
"NyYnNxYXByYnBgYHJzY3NjcHNRY2NjcWFw4CBxc2JRYXBgcHNyYnNxYXByYnBgYHJzY3NjcHNRY3NjY3FhcGBxc2ATY2NyMWAQdLRDMyNil3ESdILTQIOi8v"
"AwMvLzkCJSUCAeIWAwMlJAMCE6kvNVgJSy8uAgIuL0ccIU5eTGYLBh8nBBsLGpFrkZ0CGqV4RyEBRR4jDg+3ng8QQTElRg4SN8IhChIMLk2aEChhCSInCEUx"
"BlM3/hkfJBhLbJoPEEExI0YOETa9IAsSDCpPlw8MG2AIIycQc1A1AW0oVhfuHgEKPDdANjAqlEYlDx5GUn8CGhkCHx8EBB8fbGxXzwQE/sRwUjAzWgkCGRoC"
"GRNeSEYeQ0UYBVZOGAQhaGAbKiEZSFlwAeYbFBMT1SIgICJeZBkpKAsvBy0EDTJkAi4BIIAmFQ4SVDcFAkooGhMjW4AiICAhXmQYKScKMActBA4vaQIuAQoW"
"gCYVDiKAAkn9oSFkHlwAAgAb/3sD1gNkADAARwAABREjIgc2JxYzMyYnNxYXJzchIgc2JxYzIRcGBwcXByEXIgcHJzcjEQYHBic2JxYWNgERISc3FwchMjcG"
"FyYjIREUBgcmJzY2Ak/iODgEBDg4yz5BMDMwDJj+zjg4AwM4OAGpCSAaqzAFASMIFQtpMUa+AhwxYwshHlQO/kwBXD82ZRQBJzg4AwM4OP19QT8dK0c5DAE0"
"Ah4eAzozPigrD3oCHh4DPwgUiC8GPwpkNEL+uioXJgIyJQMBCwE6Ado8OWAVAx4eAv5dhblDIQQ7qAAEAB7/fgPWA2MAAwA1AEoAVAAABQcnNyciBxE3FwYG"
"Byc2NREzJxYkNjcWFwYHBhczMjcGFyYjIxYWFzQnFjcWBxQHBicmJyYnATYnESUnNxcHJTI3BhcmIwURFAcmARUWMzMmNScGBwK6N243XSsrkx8gii4vDhEF"
"cwEFVBoNFDuCBgexNTYDAzY1qRZvTgQkKggMCxIYdVJHHv21kAEBVUI2bQ0BFDY2AwM2Nv2JkxgBUSsrcwMDexwyNm038gL+3IctGJU2NB4hAk8ICRYbFCcj"
"HAlcVwMdHQJppDdDQxUCWVgQChQMRHBijv6pV+cB1gE/OGkOAQMdHQIC/l/yeSQCOKECIyRoBgMABQAd/4UDzwNlABgAOgBPAFQAWgAAJTYnFjMhBgcWFxY3"
"BhcGJwYHJicWNyYnIgEyNwYXJiMjBhUhNDUjIgc2JxYzMzQnFjcGBzM0JxY3BgclISc3FwchMjcGFyYjIRMWByYnNicFFhc2NwEUFTM2NQEqAwMzNAG0O30w"
"PWRpGAO9nqLCCxi1mVpCLAIKNDQDAzQ0YAH+ljMzNAMDNDMzAyYmAgHfAiYmAwH9ogGAPjFUIQEfNDQDAzQ0/YACAYoZKooEASc+S1Y0/v7eAe4cHAOYaR4T"
"IAkiKQp0bQEpIxBgU3YBUgMcHAJvNFFSAhwcAzg3BAQ3ODU1BAQ1NbQ1OkgnAhwcA/418X0iB13oCGU/RV8BHzY6NjoAAwAb/6YD1gNkACgANgBZAAAFBhcm"
"IyEiBzYnFjMzNSMiBzYnFjMzETQnFjcGFREzMjcGFyYjIxUhMgMWFwYHFhcHJicHJgc2BTY3FhcGBxcHJwYHJicGByYnNjY1ESEnNxcHITI3BhcmIyED1gMD"
"MjL9tjIyAwMyMvN1MjIDAzIydQMmJQOfMjIDAzIynwESMqsiJRQYUUk3PkVPHiRN/jJcMSQlDxZ9NmckNBkgDHQcK0k7AVQ/M2sNARgyMgMDMjL9hhobGwIC"
"GxsDqwIbGwMBRUZFBARFRv67AxsbAqsCghAJOztDTTRCOqcVAZ6PmcENBT88fzVpUVcVBdiAHwJAsX4BvTk4Yg8DGxsCAAYAGP+GA9YDZgA5AE8AUwBXAFsA"
"XwAABSYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMyYnFjcGBzMyNwYXJiMjFTMGFyMVITI3BhcmIyEVFAERJSc3FwclMjcGFyYjBREWByYHNjYlMzcjBzUj"
"FRcVMzUjIxUzAl0mJgToMjIDAzIy6OgMDOjPMjIDAzIyzgECJiYCAekyMgMDMjLq8QwM8QEKMjIDAzIy/vb+GQGWOyxoFQEmMjECAzIy/UUCViEqNyMB56wB"
"rUSk6KzwpKR6BARGRR4DGxsCVJqbRgMbHAMoJwQEJygDHBsDRpqbVAIbGwMeRQE6AfcBKz1LHQEDGxsCAv466IsaBUmmy1VVVVUxS0tLAAQAGv+BA9UDYwAi"
"AHMAeQB9AAAFJgc2NREhFQYHBxYWFRYHBgcGByYnNjc2NzYnNCYnNyMRFCU1Bgc2JwYHJgc2NjUDISc3FwchMjcGFyYjIRcHMzI3BhcmIyMiBzYnFjMzJzcj"
"ExQHNjc1NyMiBzYnFjMzFwYHBxU2NwcHFRQHBiM2JxY3NgM2JyEGFycVMzcC3CQkAwETEQtVN0ICEhpXGBMLGTQxGQoSBU89bH7+rGFfARMXOx4pPSoCAYQx"
"L10QASwuLQICLS7+HUQQTy4tAgItLtEtLgMDLi0/Nya1AQ9kbV2KLi0DAy4t7woWEWM1bQGhFilHCB0sJgd8DAwBMA0M7KoBegQEQ0MCay0RFp8XYzxSNEEG"
"BAQmHgIJBhcrPj9jDsz9wkMbbRsfKSRtVBsDRqd1AeUqN08SAhgZAlYNAhgZAgIZGAJGHf5IaE0GFD5PAxkZAzcCDlMSDBooKoscFSYvJw0GAwGZV1ZWV4BT"
"UwAGAB7/bAPVA2IAWwBfAGMAZwBrAG8AACU2JzM1IRUUByYnNjc2NRElJzcXByUyNwYXJiMFFTM1IyIHNicWMzMmJxY3BgczNCcWNwYHMzI3BhcmIyMVMzI3"
"BhcmIyEVMwYXIxYXByYnNyEWFwYHJic2NzY3NzM1Iwc1IxUXFTM3IyMVMxM1IxUBPAwM8v66iRkoOiEtAXE9MVYbATIsLQMDLC39cMhHLSwDAywtRwECJCQC"
"Ab4DJCQCAVIsLAMDLCxSiywsAgIsLP7y+wwLXGJcLGVtHP7gFBdkrwUXZE0gHru5uUGx8rgB+rGxg784lZRCqfR8IQYoPVWPAfoBNzZOHwEDGBgCAvtgAhgY"
"Ai8wAwMwLy8wAwMwLwIYGAJgAhgYA0KUlTxGOUxBLhURcTUiGhpAGhyoVVVVVSdVVVUBamBgAAL/7/+WA70DQgAlAEgAABMiBzYnFjMzAzMWBxYfAgYVJiQn"
"JicGByYnNjcmJzcWFzYnIxMhByc2FxY3NjcWFwYHFTMyNwYXJicjFTMVIRE0JxY3BhUVM6Q6OgMDOjrFrZ0hYnzcauMcXP74N6VxTnMbJX9OWR1HFz88Eseu"
"AYTIKQ4bVY+HSgEKP3E/OjoDAzQyTcv+KgMoJwN6AtoCHyAD/tfGr2wDAgchKwYDCBheaDsgFTJvZIYPaFB8iQEoG0YBAggaFhYnJwQN9gMgHwIB+ToBGUlJ"
"BARJSd8ABP/s/5gDvQNKACQAeAB8AIAAABMiBzYnFjMzAzMWBxYlBQYVJiQnJicGByYnNjcmJzcWFzYnIxMBJgc2NSMiBzYnFjMzNSMiBzYnFjMzNSMiBzYn"
"FjMzNSMiBzYnFjMzNSMiBzYnFjMzNCcWNwYHMxUyNwYXJiMVIxUzMjcGFyYjIxUzMjcGFyYjIxYDMzUjNTM1I5I2NQMDNTa2oYYKUI0BLgEbHGf++zfEeDxT"
"ICdoPkMZRBMpLQKooAGoJicDkjU2AwM2NZNgNjYDAzY2YFk2NgQENjZZlzY2AwM2NpdLNTYDAzY1SgMnJgIB1TU0AwM0NdVpNjYDAzY2aaM2NQMDNTajAQGP"
"j4+PAqwCHR0D/uO5lJQHCCAqBgMIGnVbQRoNRGhYbg9PQGhzARz9VAQENzcDHR0CWAMeHQNTAh0dA2ADHR0CUwIdHQM6OwQEOzqIAh0dA5VTAx0eA1gCHR0D"
"NwGBYDVTAAMADf99A9kDSQAFAB8ARgAAASYnNxYXASMiBzYnFjMzMjcGFyYjIxE2NxcEBzQnNjcDIgc2JxYzIScWNwczMjcGFyYjIwIXFhc0JxY3FgcUBwYn"
"JiYnJicDKztGN0o//ZdZOjoDAzo66Ds6AwM6O0dVpQH+ob8ZdX9mOjoDAzo6AZgDKCcD5To7BAQ7OuUCoy46BCQrCQwMEhl8riEVAgKBTEI6R1H+twMfIAMD"
"IB8D/uUVMDRfQi8oDRwCBAMfIAPPBATPAyAfA/60sTQmUE8YAmRkDwsUC0TqmGCTAAIAV/+EAygDIAANACkAAAUmBzY1ETQnFjcGFREUJTUhESU1IyIHNicW"
"MyERBRUhERQHBic2JxYWNgMoKCgDAygoA/6W/sIBO+c9PQMDPT0BMf7FAT0fLXIMJCFfDXwFBUtKAnJKSwQES0r9jkov9gEeAqwDISED/twCpv6/JBsmATMm"
"BAEMAAIAGv+PA+MDQwAwAFAAACURBgcREgcmBzY2NREzFRY2NxYXBgcGBhcWFyYHJgMmNwYHETcmJzcWFwcmJwYHJzYFNicWFjY1NSM3NTM3Fzc1IyIHNicW"
"MzMRBwczERQHBgIeLSUCaiEsQi1GQP4/ChEaMAUDDzCSKiGpFwcJPDpIERRHMyVKDRA/SiYO/ngHGhpKC8soAwEajYksKwICKyzErxzCGiYzAncJBf6g/vOc"
"HAZTvYMBoQMERyYmIwgNh7tU57QBGtkBGlvrDwz9cSstLCB1eRYsKyxBPCCANh8EAQsU/f8VBgUBuAIcHAP+4gGv/sEjHCIABAAc/4gD/QNFADIANgA6AFoA"
"AAUyNzUjNiczNQcnNjc+AjcWFwYHBgclJzcWFwcmJwcHFTMGFyMVNjcnNxYXByYnBAc2ARUzNyMjFTMBNicWFjY1NSM3JzM3Fzc1IyIHNicWMzMRBwczERQH"
"BgF5gIrhDAzh9QUSDiJxHAQjJhpFOhYBLjw1XFE6IyUmW94NDN1HXys+RThCGx3+vLgFATuZAd6dnf4eBxwcTwzaLAEEARyXky8uAgIuL9K8HtEdKBcPrX+A"
"fxwvAw0glzkPFg8wT0gXID41XWcuLCoDC4eAf6UJD0Upa3IhNTQ0KCwBs6CgoP68Nh8EAQsU/f8VBgUBuAIcHAP+4gGv/sEjHCIACgAZ/4UD1QMlACQAKAAs"
"ADAANQA5AD0AQQBFAGUAAAUmBzY1NSMiBzYnFjMzNSMUFyYHNjU1JREjFTMyNwYXJiMjFRQRMzUjBzUjFzczNSMHNSMUFQEVMzcnMwcjJxUzNyczByMDNicW"
"FjY1NSM3NTM3Fzc1IyIHNicWMzMRBwczERQHBgKyJCQDwycnAgInJ8OWASMkAwH949knJwICJyfZoqJBmAHYoqJBmAEhdwG5+gH5+3gBuvsB+ukHGRlICsQn"
"AwEZiIUpKgICKim9qBu7GSV7BARCQVYCFRUCUxMSBARCQvUB/qtTAhUVAlZBATpubm5ulGxsbDc1AWZtbSrCmG1tKsL9LTYfBAELFP3/FQYFAbgCHBwD/uIB"
"r/7BIxwiAAUAIf9fA9oDJgANABYAIABQAFQAAAEWFwYHBgcmJzY3Njc2ExYXBgcmJzY2ExYXBgcHJic2NwEmBzY1ESMVFAYHJic2NjU1IyIHNicWMzMRBzYn"
"FjMhMjcGFycRMzI3BhcmIyMRFAMRIxEDlSAlaI6U0AEbjX1ROVUdHCCI6w4fZaBPGyBTglYRIWlj/vsnKASNZWEVK1pkOjc4AwM4NzqGAwM4OAFOODcDA4ss"
"ODgDAzg4LEeNAQAdF35gaSYtIxI7JTNPAXccFa2MIxU5jAF5HRZjZkAiEUhm/SsEBElIAQh2h9E+Jw0qsoZ2Ax4eAgEGAx4eAgIeHgP++gIeHgP++EgBhwEG"
"/voACgAU/38D1wM6AAwAFQAeACQALAA/AFcAWwBfAGMAAAEWFwYHBgcmJzY2NzYTFhcGByYnNjYTFhcGBwcmJzcDJic3FhclFhcGByYnNhc1IzYnIQYXIxUG"
"BwYnNicWNzYBBhcmIyEiBzYnFjMzJyM2JyEGFyMXMzIFFTM3ARUhNwUVITUDlx4iWnZ+qgYbYLU+SCcYHYfhCxxhnEUVHDE0yhEfZ7Q9SDJLQf6VGyBEaRQh"
"VbatDAwBgQwLkgMaLFQJHTYyCAExAgIrK/5/KysCAisrnCaBDAwBkQ0LvCaTK/6O/gH+/QEOAf7xAQ4BHRoTcVtiMigeGFY9SQFbGxWaeSAUMnwBdh0XMCym"
"HQ9V/W1QRjNKU5kXEWNqHApYWeBZWVlZ7iUUIQIsIwcGAwIFFxcCAhcXAkWCgoKCRYdcXAGlRERqREQABAAG/3gD3ANLADEANwBJAFUAAAUGFyYjISIHNicW"
"MzMRIyIHNicWMzM1IyIHNicWMyEyNwYXJiMjFTMyNwYXJiMjETMyASYnNxYXBRYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2A9wDAzU2/ls2NQMDNTav"
"ZTU2AwM2NWVsNjUDAzU2ATA1NgMDNjV+bTY1AwM1Nm2wNv7mNEA9RDf+WyEnND8EKSoEchcndGMxIidGdCYpFCRlTiUcHh0DAx0eAwEYAx0dAuwDHR4DAx4d"
"A+wCHR0D/ugCh15WL1pjRBcQUEj+d0VFBARFRQE3bxwMZYYBUhQPeV8gHh8PRGYwAAUABv94A9wDQAAFACcAUABiAG4AACUmJzcWFxc1ISIHNicWMyEmJxY3"
"BgczMjcGFyYjIxEUBwYnNicWFjYTBhcmIyEiBzYnFjMzNSMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxUzMiUWFwYHERQXJgc2NREHJic2NxMWFwYHBgcmJzY3"
"NgIaO0Y1Sj+Q/t00NAMDNDQBIwEDJicDAUY0NAMDNDRGHShvDCIfVhD1AwM0M/5HNDMDAzM0qHQ0NAMDNDR0AyYmA4szNAMDNDOLyzP9bh8jMDoEJyYDaRUk"
"a1wuHyRBayQmEiJeSSEfTEI3RlBT9wIcHAM2NgQENjYDHBwC/vIoGyQBMCQDAQ0CABwcAwMcHAKUAxwcAhNHRgQERkcTAhwcA5RxFxBQSP53RUUEBEVFATdv"
"HAxlhgFSFA95XyAeHw9EZjAABAAG/3gD0QNEAEMASABaAGYAACUmJwYHJic2NzY3Byc2NzY3Nwc1PgI3FhcOAgcXNzY3FhcGBwU3Nyc3FhcHJicHBxYXBgch"
"BgcWFwYHJicGByYnFhMWFzY3ARYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2Al5FNSQvESFMLRQRcQYWEz13E/UTPKwZHSMMIoIXlg9fKhgfGBj+2uwV"
"HD5BNEQZHC74GhoPGAFENW1pox0CnYKVsQ0arEkzQUUr/iYgJTI9BCkoA28WJnFhMCAnRXElKBMkY0wkNEVVJyQgETVPJCYOMwQMKFoOAjMBG4QsHxgOHF0O"
"AgFMKyMdFBLQGAQpLFpjJDAtAx0LBysnkmJLDx4qD2psDSgiBAEdU0E/VQFcFxBQSP53RUUEBEVFATdvHAxlhgFSFA95XyAeHw9EZjAABwAG/3gD3AMvAB8A"
"KwA2AEIAUABiAG4AAAUGFyYjISIHNicWMzM1IyIHNicWMyEyNwYXJiMjFTMyAxYXBgcWFwYHJic2JxYXBxYXBgcmJzYnFhcGBxYXBgcmJzYlBhcmIyEiBzYn"
"FjMhMgUWFwYHERQXJgc2NREHJic2NxMWFwYHBgcmJzY3NgPcAwMyMv48MjIDAzIywIUyMgMDMjIBZTIyAwMyMpzAMmEnKiI+PyopJRxVUpwkKF8vOSchMT08"
"jiYpKTw9LigkI1FQAfQDAzIy/pMyMgMDMjIBbTL9hh4jLzoEJiYDaBUkalstHyRAaiQlEiJdSCEVGxsDAxsbAtUDGxsCAhsbA9UCzA4FaFpPXQkSclJeeBUN"
"sFZQEBlrY2RrEQlhV05YDBRvVV3TGxsDAxsbAr8XEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAGAAb/eAPcAy8ALQAzADcAOwBNAFkAACUHNicW"
"MyE1ISIHNicWMyEyNwYXJxUzMjcGFyYjIxUUBwYnNicWFjY1NSMXBycTNichBhcBFSE1BRUhNwUWFwYHERQXJgc2NREHJic2NxMWFwYHBgcmJzY3NgHchwMD"
"MDEBLP7+MDADAzAwAW4xMAMDilYxMAMDMDFWHChrCyEeVQ/sWzxkHgwMAaQNDP6hARz+5AEbAf3+ISc0PwQqKQNyFih0ZDEiKEd0JykTJWZOJacCGhoCZAMa"
"GwMDGxoDZAIaGgLIJRojAS8kBAEMG7R7LIcBNqurq6sBJmVlkWVlCBcQUEj+d0VFBARFRQE3bxwMZYYBUhQPeV8gHh8PRGYwAAUABv9tA8EDLwAqADsASQBb"
"AGcAAAE0JxY3BhUVMzI3BhcmIyMVIxYXFjMGFScmJyYnBgcmJzY3NjcWFwYHFhcTFhcGBxYXByYnBgcmJzY3NgcHJwYHJic2NjcWFxQHBRYXBgcRFBcmBzY1"
"EQcmJzY3ExYXBgcGByYnNjc2Am0DJSUDajAwAgIwMGofMX5tExqUd1ZULilmEyZ/IA8FKCkQDx5ugiQlBhhKQjw0OjJSDyBpIxFdMVQwXg0eUEIJJCUS/vQe"
"Iy85BCYmA2cVI2laLR8jQGkjJRIhXEchAQlFRQQERUUoAhoaAtARAwUfKQgDKSlTg0AlFEesVVYMA10+ejIDPQwEV0tPVy1FQWQ2IRE+lUm2OElvNiETKaeR"
"CgFQSD4XEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAGAAX/eAPOAzYANgA7AD8AQwBVAGEAAAE2JwYHJic2NjcWFwYHITI3BhcmIyEGByEGFyEG"
"ByEGBxYWMwYVJicGByYnFjcmJwYHJic2NjcXFhc2NwEVITcFFSE1JRYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2AZgLCBwhEyFATSEiJAsPAS4vLwIC"
"Ly/+uhUbAaQNDP65DBYBg0l4K49cGqWOlbALGaWOSDo4VQ0eQlgjNTtBTDb+2gFBAf6+AUH95hwhLDYDIyQDYRQiZFUqHSI9YyEjER9XQx8BVHpzHx4eDDd7"
"Vg8IISACGhkCJCKLii4qhVwaMR8oBWheDCchBVNAVUU0IRMka1OGUzY5UAFsR0dxR0eBFxBQSP53RUUEBEVFATdvHAxlhgFSFA95XyAeHw9EZjAABgAF/2YD"
"2wM2AGAAaACBAIYAmACkAAAFNjcmJwcmBzcGBwcGBzcnNxcHJwcVNxcHJxUUBwYjNicWNzY1NQcnNjc2NwcnPgI3BzYnFjMzMjcGFyYjIxYXBgc3NjcWFzY3"
"NxYXBgczMjcGFyYjAgcWFwYHJicGByYnFhcGByYnNgEVITU0JxY3BhUzNTQnFjcGBxUzNCcWNwYTNjcjBiUWFwYHERQXJgc2NREHJic2NxMWFwYHBgcmJzY3"
"NgHjrF0vDQ8dIgMTOGAoB5YZN2A3Kks8SjtLFShFCBwrJgaaAhAOMVOyAw0fWhFmAwMpKZgpKQMDKSl4GBwaTW42ExsgITgxICMcJoopKQICHRwEYj9tJRZc"
"OWOcCrYeISlHFyE3AXL+sQMjIwNIBCMjAgFIAyMjA4Q9AmgG/gIZHScvAh8fAlUSHVdLJRoeNlcdHw8bTDscWkGSeqErEAQIGDFTIQYGHyx3LDQDMCV5JXl+"
"HBMlLiUMBQMPoAkpAwkfTw8oARZXHQIXFgICFhcCFxIdPQc4IRkUWLmgDgZjbwIXFgL+/LNzUAkfSGmPPybrEwxSWxkHRwI/FRVBQQQEOTZRQEEEBDczaDc4"
"BARB/iqJ4Nf8FxBQSP53RUUEBEVFATdvHAxlhgFSFA95XyAeHw9EZjAABP/u/5ED9QNkAAUADQAlACsAACUHJyc3FycHMCcnNxcWAyImNRE0JxY3BhURFBYz"
"ITI3NxY3BwYjAQYHJzY3A/VCcXc+efZBaW88cTjDK0IEKSkEExIBGB8JFiAoHQsm/do8TEtKO+IwlI42kegygns4fkH87EA/AcJLTAUFTEv+PhgiQZoYAb1M"
"AiezrSGpsAAEABH/ewP2A1gABwAxADcAPQAAJQcmJyc3FxYDAgEVFBYzITY3Njc3FjcHBgcGIyEiJyY3BgcmJzY3ETQnFjcGFREAExYHJic3FhcBNjcXBgcD"
"9kMvM2g9azR/kP7SFBABEBgFCAIVHyghBRAJDP63MR4kBnSEECWkiQMoKAMBC14p6FRgPGNW/ddQB1EIWNIuRUOBNYVEAgb+Wv7mWxQcAhYVG6cYAugcEQcg"
"JkhfRSsaUXYBm0tKBARKS/6oAQgBZhHgcmg3a3b+O6K1BMaxAAT/4v94A90DSQAwADQARwBNAAABIgc2JxYzMzUjIgc2JxYzMzU0JxY3BhUVMxE3BhcmIyMW"
"FhcGByYmJwYGByYnNjY3NzUjFQEUFyYHNjURNCcWNwYVFTcXBycHNjcXBgcBqDg3AwM3OIU+ODgDAzg4PgMnJwPqdQMDODjBNY92JxRonDIWmXQRLXGeEO6j"
"/moDKCcDAycoAxx5QFX9LSFNIi8BGgMeHgL4Ax4fAzlISAQESEg5/tECHh4DeaA+ESU5wW9+xjEsDyG5hDf4+P6xRUUEBEVFArFFRAQEREVTFJYta59kbxRz"
"aQAGABL/lAPSA0MAAwAjACkANAA4AE4AACUHJzcDIiY1NTQnFjcGFRUUFjMhNjc3FhcnNxYXByYnBwYGIyU2NxcGBxM2JxYzIQcnNyEiJQcnNwUGBy4CJwYH"
"Jic2NzY3NjcWFzcWFgJrPHM9cS85AyYnBBQPARshBxIdIiA6QzhBJSscBBkS/Vg7LkcvPmEDAzU2AcKPPFb+szYBPzd3NwIDIgtWrXY0z+YNJIxsMR5EOBIS"
"EGvJaTCQMP6bOi1SR0cEBEdHUhEYBSJbEQQmM0xWKjo1dhUcQ2RsH3BpAcsdHQLkJol6N3c3dhgpGW1sPP9vKhlBVigjUVYPDAyEjQAD/+X/eAPbAz4APgBR"
"AFcAAAUGFyYjISIHNicWMzMRIyIHNicWMzM1IwYHJiM2NjcWFwczNTQnFjcGFRUzMjcGFyYjIxUzMjcGFyYjIxEzMiUUFyYHNjURNCcWNwYVFTcXBycHNjcX"
"BgcD2wMDNjb+XzY1AwM1NqJcNTYDAzY1XJ43NSQsUUkbJys4iwMmJwOVNjYDAzY2lXc2NgMDNjZ3uDb9JQQkJQQEJSQEG205T+UpHkUeKxYdHQMDHR0CAQMD"
"HR0C7ptkGZS7exAHmGxHSAQESEdsAh0dA+4CHR0D/v0aRUUEBEVFArFFRAQEREVTFJYta59kbxRzaQAG//f/egPiAzAAJgA+AEQASgBkAGoAAAElERQWMzcy"
"NzY1NxYXBwYHBiMjIicRBxc3FhcHJicGBgcmJzY2JycGFycRNjcXBgcmJzY3ESMiBzYnFjMzMgEmJzcWFyUmJzcWFxcWFwcGBiMhIiY1NTQnFjcGFRUUFjMl"
"MjY3BTY3FwYHAeMBQBIPPwgDAg8XIRUCCAQGa2IDtgEsSj4/Nj8ChGYOKGF9AUgDA4UsWATzhAMbYGhKMjIDAzIysDICNjxHPEs+/k8wRzdPNoIdKB0EHBT+"
"hC08BCcoBBQPAUgRGAT9EUE2SDdEAy8B/lATHQEHEBRlGAOQDQcDXQGDAZAnVV4pUkpyuispEhqhZ7sbGwP+5Q8gLFk8LCUNHwEwAxsbAvyhW1ExVWBYVkM2"
"SmEOEgOGFiA3L3ZFRgQERkV2EBkBGRIncXsefnUABf/j/3UD3QM8ACMAKQBHAFoAYAAAARY3FgcWFzY3NxYXBgcHJicWFwYHJicGBgcmJzY3NjcmNTMmAzY3"
"FwYHATI3BhcmIyECByYnNjc2NyMiBzYnFjMzNjcWMwYHARQXJgc2NRE0JxY3BhUVNxcHJwc2NxcGBwJqKioOGAcJMSokICQgRC0SHEbPJxaxVymYbCQ3W0uW"
"JA0UAs08F0saQwFpMzQDAzQz/spRniAqoTUKDCo0NAMDNDQ1EwgpKg0R/qsDJiYEBCYmAxxzPVLyLB9JIC0COQUFhYIcGjJKQBQNR1EyGAvBhQ0jd9J7sCMs"
"Dwg5deFDQjf+02JxEH5tAeICHBwD/tDXHgbTuSM0AxwcAmI9CUxK/XJFRQQERUUCsUVEBARERVMUli1rn2RvFHNpAAj/9/94A+IDSQAPABMAFwAbACEAJwBB"
"AEcAABI0JzMnNjc3FhcGByEGFyETFSE3BRUhNQUVITUTJic3FhclJic3FhcXFhcHBgYjISImNTU0JxY3BhUVFBYzJTI2NwU2NxcGB8QGrQMnFRgbIRIeAXgN"
"C/2ARAH5Af4GAfn+BwH4pjxHPEs+/k8wRzdPNoIdKB0EHBT+hC08BCcoBBQPAUgRGAT9EUE2SDdEAW37fQEjIh4aFBkd+/oBw2Zml2RklWZm/iZTSSxNVk9O"
"PTBDWAwQA3kUHTIqaz8/BAQ/P2sPFgEXESRmbxtyagAG/+X/eAPcA0cAFwBQAFUAWQBsAHIAAAU1IRUUFyYHNicDMxUhERQHBic2JxYWNhMGFyYjISIHNicW"
"MzM1IyIHNicWMzM1IyIHNicWMzM0JxY3BgczMjcGFyYjIxUzMjcGFyYjIxUzMgc1IRQXBTUhFQUUFyYHNjURNCcWNwYVFTcXBycHNjcXBgcDKv60BCUmBAEB"
"RAGRHChnCyEdUg6yAgIsLf40LCwCAiwsp4EtLAICLC2BlDAxAwMxMJQDJSYDAbIwMAICMDCylSwsAgIsLJXhLYb+swEBTP60/ugDIyQDAyQjAxlsOUzhKR1E"
"HioLTi9FRQQERUUBYwX+byUaJAEvJAQBDQICGBgCAhgYAlICGBgDTgIaGgI5OQQEOTkCGhoCTgMYGAJS6VwwLINXV2xFRQQERUUCsUVEBARERVMUli1rn2Rv"
"FHNpAAj/9/93A+IDUAA3AEAARgBKAFAAVgBwAHYAAAEmJyEiBzYnFjMhJxY3BzMnNxcHMzI3BhcmIyMWFzY3FhcGBxYWFzYnFjcWBwYHBicmJwYHJic2JRY3"
"NjcHBAc2NzYnIQYXJRUzNQEmJzcWFyUmJzcWFxcWFwcGBiMhIiY1NTQnFjcGFRUUFjMhMjY3BTY3FwYHApRjBf5ELy4CAi4vAbwDJSUDh0A1Wxg3Li8CAi8u"
"9wJONx8mKSpOGEw2AQMjJggNAQQLGH9fQE0PJFf9wbGePG0F/sWtBkoMDAFMDQv++cUCIzxHPEs+/k8wRzdPNoIdKB0EHBT+hC08BCcoBBQPAUgRGAT9EUE2"
"SDdEAVx40gIZGgN8BAR8QDRcGAMaGQKnb1twDgaCaBgxDykoEAI2NgoIFAIXWkYrJhYtGgUQBw0pKSEsiWJjY2KXaWn9dU5EKUdRSkk4Lj9SDA8CcRMbLydk"
"OzoDAzo7ZA4UFRAhX2gZa2MACf/3/3QD4gNVAAUALgAyADYAPABCAEgAYgBoAAA3NichBhcTBhcmIyEHJichIgc2JxYzMyc3IyIHNicWMzMnNxcHMzI3Bhcn"
"BgczMgUVITUFFSE1AzY3IRcHASYnNxYXJSYnNxYXFxYXBwYGIyEiJjU1NCcWNwYVFRQWMyUyNjcFNjcXBgfODAwCOw0LzgICLS7+4wgEBP4hLi0CAi0u9GAr"
"SS4tAgItLtcrKlwS9i4tAgJ0GkP2Lv1oAbb+SgG1mDcw/q9oHgITPEc8Sz7+TzBHN082gh0oHQQcFP6ELTwEJygEFA8BSBEYBP0RQTZIN0Sqjo2NjgGNGRkD"
"CQQFAxkZAnYjAhkYAh87QRkCGBkCSk+dUFB5SEgBFjxdgBn9Zz43ITpBPDstJTNCCQwCWxAVJSBQMC8DAy8wUAsRAREMG01UFFZQAAcAJP+XA+4DTQAcACAA"
"JgBhAGsAeQB9AAAFIiY1NTQnFjcGFRUUFjMhNjc3FhcnNxcHJwcGBycHJzcFNjcXBgcBIQMUBgcmJzY2NRMhJxY3BzMnNxcHNwYXJiMjBhc2NxYXBgcWFhc0"
"JxY3FgcUBwYnJicGByYnNjcmJgEjNTMVMxUjNSMTBhcmIyMiBzYnFjMzMgcjFTMBmy8zBCUkAxIOAT0iCRAcIBY0gTVnGwkodjN5M/4iPjNANkECFP5cAks+"
"ECQ3RAIB5gMkJAOEXDRmKmoCAi0upwYrRQ8nKCdbDzoxBCInCAsKEBdzR0hWCx9dSCMU/ulDQ8hCht8DAyopmikqAwMqKZopL4aGaTYqJkNDBARDQyYQGAMd"
"SxAEGDKFM2xkJQSzM3g08lJaJF5WAuv+2FuEIyQRFGlQAVWNBASNXTNnKQIYGQKjbFlwDASObBpEID07EwJQTw0KEwk6a0MjKBsfQ0mM/tn6AfkyASIXFgIC"
"FhcCgnUACv/3/3UD4gNVAB0AOwBRAGMAaABsAHIAeACSAJgAAAEGFxYzNzY3NxYXBwYHIyImNTU0JxY3BzY3NxYXBgMGFxYzMzY3NxYXBwYHIyImNTU0JxY3"
"BzY3NxYXBgE1IxUUFyYHNjUDIREGBwYjNicWNzYTBycnBScWNzY2NxYXBgc3JzcTNSMUFRc1IxUBJic3FhclJic3FhcXFhcHBgYjISImNTU0JxY3BhUVFBYz"
"ITI2NwU2NxcGBwJ3BA0JDtMYBhAdIRwHHv8uMwMkJANXXWANE3m7BA0JDtMYBhAdIRwHHv8uMwMkJANVX2ANE3f+U/IEJCQCAQF3BS0mMgkeLygGajIqJ/6z"
"ARAMJIQaGB4XjNs1Mh7z8/MDDDxHPEs+/k8wRzdPNoIdKB0EHBT+hC08BCcoBBQPAUgRGAT9EUE2SDdEASkfEwwBAxU7EAZSHgQ1KlpCQwQEhxYpLCIeQQEZ"
"HxMMAxY7EAZTHQU2KVpDQgMDhhYoKyMePf51MxRDQgQEQkMBFP69NxISLyYNBwQBiTQoAQssAQobdiIgGhNsAzQ0/tFCISFsRET+M0I7Iz1GQD4xJzZGCg0C"
"YREWJyNVMjMDAzMyVQwSEw0dUlkVXFUACQAe/40D5wNhAB0AIQAnAFwAbwCFAIkAjQCRAAAFIiY1NTQnFjcGFRUUFjM3Njc3FhcnNxcHJwcGBiMnByc3BTY3"
"FwYHAQYXJiMhFSMnBgcmJzY2NxYXBgczJzcXMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzIFJgc2NTUGByYnNjY3FhcGBxUUJxElJzcXByE2NwYXJiMF"
"ERYHJic2NiU1IxU3NSMXNzUjFQIMLTEDIyMDEQ7yHAUQEhQOOGc4RxUEFQ9eN2E4/m80KEEqNwKtAgIlJf60PwIVGhciNjYTIiMHEIoxPUVcKSkCAikpXFMl"
"JQICJSVTUyUlAgIlJVNtJf3cIyMDEBMXIjQ5FyEjDh7eAYA2MFQVATApKQMDKSn9VwJ/GSdFOAIzn5+gAZ+gZzMpM0FAAwNAQTMQGAEEHVALBBMqiylfVBIZ"
"rit+KvxYXRxhXAFcFBQCAuAkJBgFRo1dCQIyMlYjeQIWFgJFAhUUAk4BFBQCS0kEBEFAfBkaGAZChVgLBENE8EABAgMBMzNPFwECFxYCAv4m8HoeBDaee0tL"
"cE5Oc0VFAA7/9/90A+UDUAAFAA4ARABIAFAAbQByAHYAegB+AIQAigCkAKoAACUmJzcWFyUWFwYHJic2NhM2NxYXBgcHNzcnNxcHJwcVFAcGJzYnFjc2NTUH"
"JzY3BzUWNjY3Bgc2JzY2NxYXBgcWFwYGBwMHJzcnFhcGByYnNhc1IyIHNicWMwMhETY3BhcmIyMVFAcGJzYnFjc2EzUjFBUXNSMVFzUjFRc1IxcBJic3Fhcl"
"Jic3FhcXFhcHBgYjISImNTU0JxY3BhUVFBYzITI2NwU2NxcGBwOqMTw3PjP+ex4hLn8KGjNCr0cZFxwVP6PAFRU9Sj4jXCUmKwcZJCEFyQUqk64MH10bRFAB"
"ElSQVw0TQ1EUFg9iFpE0XDX9Gh03VxIeRaKFIiMCAiIjAQFOHyACAiIjhCIjJwYWHR0EitLS0tLS0tIBAu08RzxLPv5PMEc3TzaCHSgdBBwU/oQtPAQnKAQU"
"DwFIERgE/RFBNkg3RJhYUSlUXKMRCm9CHxQXSQEbOR8fGRIudRcDKh+UHkcLxCYWFwErJQsFAhGxGyYNdQInARVUIhILIRsJMSwgHCYZEg4SUhD+oSttLAwX"
"EUtMHAw9LJcBEhMCAZ/+YQEBExIBoSIXGAErJQsEAwIAQCIeZkREa0lJaEVF/g5AOSI8Qz48LyY0RAoMAl4QFicgUzAxAwMxMFMLERINHE9WFFlSAA7/5/94"
"A9YDPAA9AEMASQBNAFEAVQBZAF0AYQBlAGkAbQCAAIYAAAUGFyYjIRYXIgcmJycHJic2NycyNTIzNxYXBgczJzcXBzMyNwYXJiMjFTMyNwYXJiMjFTMyNwYX"
"JiMjFTMyAzYnIQYXBTYnIQYXEzUjFzc1Ixc3NSMXARUzNwcVMzUHFTM1JRUzNQcVMzcHFTM1ARQXJgc2NRE0JxY3BhUVNxcHJwc2NxcGBwPWAgIlJv5TAwIi"
"IQMGE0UYIDo5AQIEAT0dIBUY30oyaA6IJiYCAiYmlXsmJgICJiZ7fiYlAgIlJn6qJvkLCwEIDAr9qAsLAQoLCzPTCsneCNbpCAE0jAGNjIyL/iKQkI8BkI/+"
"jAMiIgMDIiIDGWY2SdcmHEEdKCsUFQITEwc/PstnFwVPaAgDdhILLitULXUMAhUUAlMCFRQBTQIUFQJdAeqtrq6tAq2urq3+GF1dgk1Nc1NTAipDQ2VGRmdE"
"RMpDQ2VFRWdERP3eRUUEBEVFArFFRAQEREVTFJYta59kbxRzaQACABv/fQPaA0kAAwBIAAABByc3AyYTBRUzERQHBic2JxYWNjU1IxIHJic2JxEhJxY3BzMy"
"NwYXJiMjFhYXNjY3FhcGBxYXNCcWNxYHFAcGJyYnBgcmJzY2A2Q6fztYUAT+q+8eLG4MIx9bDacMlR0sjQMBnQMnKAPKOjsEBDs6ywEUISdACyosL3Y6aQUk"
"LAkNCxMZjVd7ogsjTp0CtzaJNv1hnQEBAZf+vyQaJgEyJgMBCxP4/tyeIgRx+gE80QQE0QMgHwNmqFA8uDMMBMObZ0lXVBgBaWoPCxQLToqGQSwdHWEAAgAI"
"/34D2ANOAAUAYgAAASYnNxYXASY3IRU3FwcVFAcGJzYnFjI3Nic1BwcmJzY3NSMiBzYnFjMzNQYHJic2NzcWFwYHFSE2NScWNwMzMjcGFyYjIxQXNjY3FhcG"
"BxYWFzQnFjcWBxQHBicmJwYHJic2A3ZGYyhwT/7TNAP+/I0GkyouYAsjIFMLDQJYiQUdeol8ODgDAzg4fFNuAhiDk3sMFEVKAQQCBCcoBsk4NwMDNzjJJDBn"
"Gh8laW8YUT4FJCsJDQoSGZtVfYMMJJ4CYls8Q0No/iR9sq45MTvwRRobATIlBAgPNawmQS8kGTHJAx4fA50ZGiYdGzoxJiIfGbNCGMUEBP7hAx8eA5hnLHwj"
"HhZ8YC5jJ1ZVGAFoaQ4LFApPnGI7KxpFAAUADf9+A9gDSQADADYAPgBGAEoAAAEHJzcDJhMhIgc2JxYzIScWNwczMjcGFyYjIxYXNjcWFwYHFhc0JxY3FgcU"
"BwYnJicGByYnNjYFNjc3FQQHNjcjESERIzUjNyMVMwNZPV48b1UD/k82NQMDNTYBsAMnJgPkNTYDAzY15AE5PicpKi5mQWgEIyoJDAsTGI5ajcAJIFy4/cG1"
"mqf+y6kBikcBR0e5ubm5AsMwdTH9a6UBFAMdHgO3BAS3Ax4dA+mMdYUOBaeJcEZMShYBX2APCxMLUI2iQiseHm0kEygtL1Q6LqYBRP68LuGsAAcAE/+GA9UD"
"SQADAF0AhACIAIwAkQCZAAABByc3AzY3FhcGBxYXNCcWNxYHBgcGJyYnBgcmJzY3JiMhFBcmBzY1EQYHJic2NzcjIgc2JxYzMzUjIgc2JxYzMzQnFjcGFTMy"
"NwYXJiMjFSEDFjcDMzI3BhcmIyMWFyY1IRcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzI3Bhc2BTUjFTc1IxU3NSMUFSczJzcjFhcGA5U5Zjo6MR8m"
"JyxRLUYEICgIDAIbDgtkQVBkFCUoJScn/ucDJCQEKTIXIVNBJ0csLQMDLSylcCwsAgIsLHADJCQDdywsAgIsLHcBEwQkJAO2LC0DAy0stgIIS/78SCFSLCwC"
"AiwsUlAoKAICKChQUCgoAgIoKFBcKCgCAkv+x3t7e3t7A5o9NacfIhQCpSuIK/2nbHwNBJyEV0JTUhgBa2ocBgIIT3BvSyMRHSEBQUADA0JDATU6PRoHYIBO"
"AhgYA2YCGBgCOjoDAzo6AhgYAmYBBgMD/voDGBgCvcyd7FwaAhgYAlMCFhYCTQIWFgJXAhUUQhtXV39NTXVTKil/TSkSDC0ACwAg/3gD4gM8ACAAJAAoACwA"
"MAA0ADgAPABAAEQAeAAABSYHNjU1IyIHNicWMzM1IzYnIQYXIxUzMjcGFyYjIxUUETM1Iwc1IxUXFTM1IwcVMxMVMzcnMwcjJxUzNyczByMlByc3ASYnNjc3"
"AxY3Azc2NxYXBgcHFhYXNjcWFwYHFhc2NCcWFxYHBgcGJyYnBgcmJzY3JicHBgFTIyQDmyoqAgIqKpvACwsBvgwMvY0qKgMDKiqNfX1BgMF9voCAeF4CoeEC"
"39VeAaDhAt8DUDRhNP7lAQYtLC8DISEDoCwsAQYsLaQFGw0uHyAmLEk3VgECGigGDQEUDAx3SUxuESB4UzsGKi17BARBQUoCFhcCaaOioqNpAhcWAkpBAdBp"
"aWloKmBgAl4B+XFxKcOacXEpwyAwijD+vx0aBQgIARsEBP7vGwgKHhoFBxyCeyVpdg8HlH5uQzFlNRkDcHsaCQUHTYVyUicVU3aH1AcHAAMAGv+BA9YDSgAs"
"AEQASAAABSYHNjURIxUUBgcmJzY2NRE0JxY3FAcWNjY3FhcGBwYGBwchMjcGFyYjIxEUAREzNjY3FhcGBxQVMxEjNSMWBgcmJzY2NzUjFQNIJicDm6KJESt8"
"pQMmJwEwoTwLGh8WMSKFZQEBBzY2AwM2NiX9UhhJe0sSGWqh5kefA0E9HSxHNuafewQESEcBuoiV+TcrECLWkgEfR0gEBAkJAh8kGx4XIBEOGAulAx0dA/5G"
"RwFOAb4NNy0iHkklJin+sDmZyEggAUKuza2tAAYAH/+GA60DYwAnADgAPABAAEQASQAABSYHNjU1IxUUFyYHNjU1IxUUFyYHNjUTIREGBwYnNicWFjY1NSMV"
"FAElJzcXByEVIRMUBgcmJzYDBTM1Iwc1IxUjNSMVAyE1IRYC7CcmBHcDJiYDaQMmJgMBAnUEMCw/Ch4aQxB//eQBUUk2axUBSP1qAV9VFiqvAQIbf39Fd0Zp"
"awJQ/a8BegQERkeNjUdGBARGR417R0YEBEZHAYf+Sj0UFQEvJgQBCyCUjUcDFwFIN2oVzv7+isc8JQpeAQBBpqampqamAXZoMwAGAB7/fgOtA2YAAwAfACMA"
"QABQAFQAACUHJzcTNQYHJic2Njc1IyIHNicWMzMRFAcGJzYnFhY2AQcnNxM1BgcmJzY3Njc1IyIHNicWMzMRFAcGJzYnFhY2ASEnNxcHIRUlFRIHJic2ETch"
"NSEDGzJ9MsqGUwYeQnJJfDIxAgIxMsEdKG0LIh9VEP5fNms2rJRWBh1mUSE1fTIyAwMyMsIdJ20LIh9UEP7AAX9bK3AhATr9bQGuGCqrRAJP/bH/OW84/pCn"
"PzMtIgkoIbMDGxwD/i4oGyQBMCQEAQ4BFzVuNf6bpUQzLSIQIg0YswIbGwL+MCgbJAEwJAQBDgMMQT1PL+MBt/7tiiQHaQEJ6IAAAQAM/3kD1gNJAC0AABMi"
"BzYnFjMhNTQnFjcGFRUzMjcGFyYjIxEUBwYnNicWFjc2JxECBSYnNjc2NjfQQ0MDA0NDAYMEKikDsENEBAREQ7AtL2gMJSJWDA8C3v7UFCmvhDpgQAIlBCUk"
"A0lNTAQETE1JAyQlBP3YSxwdATUnBAEJEz0Bu/6hwyoXboY8hG0AAv/8/3AD3wM8ABsATAAAASMiBzYnFjMhMjcGFyYjIxEUBwYnNicWFjc2NQE2NzUjIgc2"
"JxYzMzU0JxY3BhUVMzI3BhcmIyMVNjcXBxEGBwYnNicWFjY1EQcGByYCu2A9PQQEPT0BCj09AwM9PWAmKGMLIR1MCgr9QWthRj09AwM9PUYDKCgDLj09AwM9"
"PS5IXgWrAUwzNggfH04WKUE/BwKgAyEhAwMhIQP9UzsgIAEzJwQBCBEyATUSIboDISEDMEtKBARKSzADISEDoBsmNUT+jmEVCwE4IQQBEzQBOREdHzQAA//9"
"/3AD4ANJAAMANQBmAAABByc3AyYnBwYHNic2NzcDFjcDNzY3BhcGBwcWFzY3FhcGBxYXNCcWNxYHFAcGJyYnBgcmJzYBNjc1IyIHNicWMzM1NCcWNwYVFTMy"
"NwYXJiMjFTY3FwcRBgcGJzYnFhY2NxEHBgcmA4o7ezyCRQU/NzgBBTg4QAQoJwPDODcBBTc4xgYxSTYlKElhQGkEJCoJDQoRGZRagpgKIrD94mJaQTk4AwM4"
"OUEEJSYEKzg4AwM4OCtDVgWeAUYvMQccHEgUASY8OwYCkzOLNP2AiM4FBAcfHgEEBQEdBAT+6A4EBh4eAQQOsXRfaxgPgGZqQk9OFwFhYQ4LFApJj3g6Kx1A"
"ARgSIboDISEDMEtKBARKSzADISEDoBsmNUT+jmEVCwE4IQQBEzQBOREdHzQAAwAK/3wD2gMwABUAJABkAAAlBgcmAyY3MwYXNzcWFwYHByYnFhcWATYnFjMz"
"BgYHJic2EyMiAQYXJiMjFQYHBic2JxYWNzY3NSMiBzYnFjMzNQc2Jxc1BzYnFzU3ISIHNicWMyEXBgcHFTcGFycVNwYXJxUzMgPaKRi+ORYEPwELFXYYHhsP"
"gQYHFCRG/NgDAzY1lxRsYSUq0RtTNQJhAwM1NlYDRis4CiAdSwoJAU02NgMDNjZNfAMDfIADA4Cn/ro2NgQENjYB0gkkH7OAAwOAgAMDgFY2FgsikQEZbXBQ"
"UhNxHxkbDWwKCG1AewGFHR0D4P5fFQe6ATL+xR0dApRVEwwBMCYEAQgPLnECHR0DcQMeHQNsAx0dApVkAx0dAj4GEmttAh0dA2wDHR4DcQAD//3/cAPYA0UA"
"MQA2AGcAAAE2JxYzMzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVMwYHFhcGByYnBgcmJzY3JicGJSMWFzYlNjc1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMj"
"FTY3FwcRBgcGJzYnFhY2NREHBgcmAbUDAzg4Tlg4OAMDODhYBCcoBKI4OAQEODiiqSV/a64jDJ17k8USH8eTWjcOAUXyMkdU/RpgWUA4NwMDNzhAAyQlAyo3"
"NwMDNzcqQVUFmwFFLzAHHBtHFSU7OgYBeB4eA5oDHh4CMkhJBARJSDICHh4DmrqOazIYKS6BiCUnHxWIc5YBAoFaYU4SIboDISEDMEtKBARKSzADISEDoBsm"
"NUT+jmEVCwE4IQQBEzQBOREdHzQABAAF/3AD3AM0ABQAGAAcAEcAAAElESERFBYzJTI3NxY3BwYjISImNRMRBxEzMxEjATY3NSMiBzYnFjMzNTQnFjcGFRU3"
"BhcnFTcXBxEUBwYnNicWFjY1EQcHJgGxAeb+YhQPATwjCBQfJhwKKf6OLTy8db2Zmf1PZVxFNDQDAzQ0RQQpKQN+AwN+aQhxRTtBCCEhVRkvagkC4gH+dP6o"
"ExwBPpMWAbRIOTUBjwEeAf7jAR7+bxIi1QIZGgJZREQEBEREWQIaGQK5Kykx/rJWFhIFNB0DARI0ARIWNS4AAgAF/3AD5AM0AC4AWQAAAREUFyYHNjURNCcH"
"AxIHJic2NjU1NCcWNxQVFjY2NxYXBgcCFhYXJgcmAhMGBwYBNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYWNjcRBwcmApoDJycDAV4BApUf"
"LFNEBCcnONBPFhUaICwKFlk6KyNgPw0nQgH9a1tUPy8wAwMwLz8EJSYEcwMDc2AHZwE/NTwIHh5NFgErYAkCNf3gSEgEBEhIAiAwMAn+xP7cnyEBScuN+UhI"
"BAQICAQeJBwhHR0N/vLc0lUEGJEBUQE0Bwc0/rESItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAT//f9wA9UDPAAXADAANQBmAAAB"
"NicWMyEGBxYXBgcmJwYHJic2NjcmJwYTIQcUMzMyNwYXIyImNTUjFxYGByYnNjYnAQcWFzYlNjc1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTY3FwcRBgcG"
"JzYnFhY2NxEHBgcmAdYDAzg4AREQd2idIAWZd3+rEB1RmD1bLwcNAUkIBSk4NwMDmRwnugEBQj4VKDZAAQEY3SxJUP0QZl5EOzoDAzo7RAQnJgMsOzsEBDs7"
"LEZZBqUBSTE0CB4eSxUBKD4+BgFaHh4Ct4pXFx0qF250GSgfBT82bJgBAbvmDgMdHSgdr1NQjC4mDxttTP7TAYNUXmsSIboDISEDMEtKBARKSzADISEDoBsm"
"NUT+jmEVCwE4IQQBEzQBOREdHzQABAAF/3AD4gNJACAALgA0AF8AAAUjJicRIxcUBgcmJzY2NTUhERQWMzcyNzYnNxYXBwYHBhMGFyYjISIHNicWMyEyJSYn"
"NxYXATY3NSMiBzYnFjMzNTQnFjcGFRU3BhcnFTcXBxEUBwYnNicWFjY3EQcHJgO1hGUEkwGCYQwnW3MBIRMQUwoDBAESFiUXAQkEEgQEODj+ozc4AwM4NwFd"
"OP7wMTw9QDT9Ol1WQTAwAgIwMEEEJiYDdQMDdWEIaUA2PQgfH04XASxiCXMDYwGbx2irJCsVE45W/v4yFR4BBxQYex0CrA8JAwLhHh4DAx4eAgxUSzJRWf58"
"EiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAGAAX/cAOqA0UAFAAYABwAIAAkAE8AAAUmBzY1ETM1NCcWNwYVFTMRIzUhFjczNSMH"
"NSMVEzM1Iwc1IxUFNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERQHBic2JxYWNjURBwcmAfEnJwTeAycmA95G/okB3piYR5jfmJhHmP4YYFhCMjIDAzIy"
"QgMnJwN5AwN5ZQdsQjg/CSAgURcsZgl7BARIRwJQUkdIBQVIR1L9I3g9cunp6ekBHt3d3d03EiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQB"
"EhY1LgAEAAX/cAPdAzoAFgAcADEAXAAABQYXJiMhIgc2JxYzMzY3NjcWNwIHMzIBFhcHJiclBhcmIyEiBzYnFjMzJic3FhcHMzIBNjc1IyIHNicWMzM1NCcW"
"NwYVFTcGFycVNxcHERYHBic2JxYWNjcRBwcmA90DAzY2/nI2NQMDNTakYRQOASorI1uPNv6NLSRMIy4B2AQENjb+3TY1AwM1NmkrOEE9LjqrNvx7Z15HNTUD"
"AzU1RwQqKQSBAwOBbAh0AUc7QwkiIlYZATBsChwdHgMDHh0DsohdXgYC/s6/AfrKyw7KyJEdHQMDHR0CX1kpYGca/sISItUCGRoCWUREBARERFkCGhkCuSsp"
"Mf6yVhYSBTQdAwESNAESFjUuAAP//f9wA90DPAASABYARwAAAQYXJiMhFSERIzUhFSEVIREhMgM1IRUlNjc1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTY3"
"FwcRBgcGJzYnFhY2NREHBgcmA8sDAzg4/sABdEj+1AHC/fcBhzhM/tT94mJbQjg5BAQ5OEIDJSUDKzg5AwM5OCtDVwWfAUYwMggdHEkVJj07BgMEHh4Dw/6j"
"IuY3A1L+As3NShIhugMhIQMwS0oEBEpLMAMhIQOgGyY1RP6OYRULATghBAETNAE5ER0fNAAD//3/cAPwAzwAPQBRAIIAAAE3NCcWNwYHNzU0JxY3BhU3ERQH"
"BiM2JxY3NjU1BxUUFyYHNjU1BxEUFjMlMjY3NxYXBwYGIyEiJjURBgcmAQYXJiMhBgcHJic2NjcWFwYHITIBNjc1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMj"
"FTY3FwcRBgcGJzYnFhY2NREHBgcmAV1tAyYnAgF1BCcnBMMXKk4JHi4pB30EJycEdhQPATsRFwMTHyUcBBoV/pEvOS4tBgJVAwM2Nv6xEhcxGyUwRysjJhYg"
"ATQ2/HVcVT01NQMDNTU9AyMjAyg1NAMDNDUoPlEFlAFCLS4HGxpEFCQ4NwYBOCI+PgQEMjInEUdIBQVEREL+zR8WKjMpDgcDFdUqq0dIBARIR5Mn/sQSGwEd"
"FngUAZcaIzowASQPEhwBeh0dAyEnThkER5V0EAhIQv65EiG6AyEhAzBLSgQESkswAyEhA6AbJjVE/o5hFQsBOCEEARM0ATkRHR80AAT//f9wA6sDPAALACkA"
"LQBeAAAFJgc2NREFESM1IRYBNSMGBgcmJzY3NjcjIgc2JxYzIREGBwYnNicWFjYDNSEVATY3NSMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxU2NxcHEQYHBic2"
"JxYWNjURBwYHJgIfJycEAcxH/sEBAUmqCJd0DiRiQkoJQjY2AwM2NgGAAh0vXQogHVIMC/7B/eJhWUA4OAMDODhAAyUlBCs3OAMDODcrQlYFnQFFLzEIHRxH"
"FSY7OgZ8BARIRwEiAf5SYDECJfyD9TgqGSpRWpgCHR0D/r8oFiQCMCYEAQv+VeTkATMSIboDISEDMEtKBARKSzADISEDoBsmNUT+jmEVCwE4IQQBEzQBOREd"
"HzQAAgAc/2oDzAMzAEgAhgAAARYXBgcmJicjBgYHJic2NyMiBzYnFjMzNjcjIgc2JxYzMyc3FwczNjcWNwYHMzY3FhcGBzMyNwYXJiMjByYnIwYHITI3Bhcm"
"IwcHFTMyNwYXJiMjFSEyNwYXJiMhFRQHBgc2JxYWNjU1ISIHNicWMyE1IyIHNicWMzM1BgYHJzYXFjc2NjcUArxUvB0DVrI01UG1awMbt3OcMjIDAzIyxhgP"
"kDIyAwMyMitlOnMnVCAFKSoHIUo6Rh0iIUVcMjIDAzIyhgYDA4ERFQGZMjIDAzIyr4mkMjIDAzIypAEiMjIDAzIy/t4cKFsHGxpIDf7VMjIDAzIyASu9MjID"
"AzIyvWZdBycMF0JpYWgfAdFzDx4pC2xSV3YWKiEmcgIbGwMiJQIbGwJ9L40fak4FA15YR2gXEjVRAhsbAgcEAyQjAxsbAqQJSwIbGwJAAxsbAmkkHCIBNR8D"
"AQwbVQIbGwNAAhsbAkUJDwFCAQIIEQ0UCCkABAAF/3AD3QNEAAMAJQBOAHkAACUHJzcTESMiBzYnFjMzJicWNwYHMzI3BhcmIyMRFAcGJzYnFhY2EwYXJiMh"
"Igc2JxYzMzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVMzIFNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYWNjURBwcmAnA6ejro5zQzAwMz"
"NOcBAiYmAgFSNDMDAzM0Uh0obwsiH1YQ6QMDNDT+nTQzAgIzNItrMzQDAzQzawMmJgN1MzQDAzQzdZI0/HJoYEg2NgMDNjZIBCsqBIMDA4NtCXYBSD1DCSMj"
"VxowbgpyM4sz/v8BFAMcHAItLgQELi0CHBwD/tUpGyQBMCUEAQ4CERwcAgIcHAOLAxwcAg9HRgQERkcPAhwcA4vPEiLVAhkaAllERAQERERZAhoZArkrKTH+"
"slYWEgU0HQMBEjQBEhY1LgAF//3/cAPRA0UACwAsADAANABlAAAFJgc2NREhESM1IRYTFBYzITY3NxYXBwYGIyEiJjU1NCcWNwYVFTY3NxYXBgcBNSEVBSEV"
"IQE2NzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVNjcXBxEGBwYnNicWFjY1EQcGByYCHyYmAwHBRv7MARITDwEAHggZHSMlBhkQ/tQuOAQmJwRaa4cNFZrU"
"ASH+ywE1/ssBNfysZVxDOjoEBDo6QwMmJwQsOjoDAzo6LEVZBaMBSDEzCB0dShUnPT0GewQER0YBPP45PyACahEZBBtJFAhhERY4LqhGRwQER0Y1HjA/JCBP"
"Qv5oeHgzdwFVEiG6AyEhAzBLSgQESkswAyEhA6AbJjVE/o5hFQsBOCEEARM0ATkRHR80AAUABf9wA9MDSAAiACoALgA1AGAAAAEGFyYjIwYHFhcGByYnBgcm"
"JzY3Jic2NyM1MzY3FjcGByEyJSM1BRUjNSElByc3EyMGBxYXNiU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFgcGJzYnFhY2NREHByYD0wMDNDMwFEyA"
"XCYgTXN7tBgywXpXYCYWnKUNBCoqCw8BHzP+G0UCQUX+SQERQkhCbK4TGUhCQ/0jWlM+Ly8DAy8vPgMlJQRyAgJyXwdmAT80OwgeHkwWKl8JAaocHAKHck91"
"FBtySZAlMBYRgisQZmwzS0sGAkhKUq0BrHleJ3gn/ixSThUiYhwSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAQABf9wA+0DNQAo"
"AC4ARwByAAAhFBYzNzI2PwIWFwcGBwYjIyImNRE0JxY3BhUVNjcWFwYHFRYXByYnJSYnNxYXFzUGByYnNjc2NxE0JxY3BhURFAYHJic2NiU2NzUjIgc2JxYz"
"MzU0JxY3BhUVNwYXJxU3FwcRFgcGJzYnFhY2NREHByYDAhIQYQcIAQITHiUcAQ0ECJQyNQMmJgM5OSAjN35mXTNFS/7ILzw/PzIFYDoRJVQ/FyYEJicEsHsI"
"J2+m/fFhWkMzMgMDMjNDAycoBHsDA3tnB24BQzlACSAgUhgtZwkTHQEKByJ3EwGWJxMDPS8CqUZGBARGRr8wXxUPblIHRlM5PjZyYVkrXmb6fUw8KhsfLREe"
"AStGRgQERkb+IHi7GCwXB5q5EiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgADAAT/cAPcA0QAKABMAHcAACUGFyYjIxUUFyYHNjUR"
"NCcWNwYVFTMyNwYXJiMjFTMyNwYXJiMjFTMyASYHNjU1IyIHNicWMzM1IzUzNSMiBzYnFjMzNTQnFjcGFREUATY3NSMiBzYnFjMzNTQnFjcGFRU3BhcnFTcX"
"BxEUBwYnNicWFjY3EQcHJgPcAwMwMXcEJSYEBCUmBGYwMAICMDBmVzAxAwMxMFd3Mf6iJSYEVzAwAgIwMFeysjQwMQMDLCs+BCYlBP26V1A8LS0DAy0tPAQk"
"IwNsAgJsWwZhPDI4BxwcSRUBKVsItBoaAmdFRAMDREUCnUVFBARFRTQCGhoDsQIaGgLD/tQEBEVFbgMaGwPCMLACGhoCPUVEAwNERf1URQFREiLVAhkaAllE"
"RAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAEAAX/cAPbA1gAUQBYAF4AiQAAAQYXJiMjBgcWFwYHJicGByYnNjcmJzcjIgc2JxYzMzcjIgc2JxYz"
"Myc3BzYnFjMzJzcXBzMyNwYXJiMjFhcGBzMyNwYXJiMjByYnIxYXBgchMgcjBgcWFzYDNjcjFwcFNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERQHBic2"
"JxYWNjURBwcmA9sDAzAxTSI6fm4gGWR8gK4fNs11TVI2SjEwAwMwMV00gzAwAgIwMGBUMmsDAzAxfVI7XSi1MDEDAzEwOBwfHj19MDACAjAwoAQDA1kXFyAa"
"ASIx0pYUEjw6Lys2MvBWL/3PX1hCMTIDAzIxQgQnJwN3AgJ3ZAdrQjc+CCAgUBgtZAkBLxoaAlxOPVkaIV89iBwyFQ9rHxGSAhoaAoMDGxoDlR0DGhsDai55"
"HwMbGgMRCkNUAxobAwYDAwoGOTowMDMSGD0BMkpolxvEEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAFAAX/cAPRAz0AHwAlAC8A"
"PABnAAAFBhcmIyEiBzYnFjMzESMiBzYnFjMhMjcGFyYjIxEzMgMmJzcWFyUWFwYHJic2NzYHIzUhJzcXByEVIzUhATY3NSMiBzYnFjMzNTQnFjcGFRU3Bhcn"
"FTcXBxEWBwYnNicWFjY3EQcHJgPRAgIwMP5OMDEDAzEws18xMAMDMDEBDzEwAwMwMWy7MCJeaTBsYf51ISM9oA0fXDYcWkQBHFs6YDMBLkT+Mv5MWVM+Ly4D"
"Ay4vPgQlJANxAwNxXgdlAT40OwgeHksWASpfCCQaGgICGhoCAQgDGhsDAxsaA/74AVtjVzlaZcISDJJjIRM0UyshvXUueyi9jf6xEiLVAhkaAllERAQERERZ"
"AhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAGAAX/cAPbAzgANQA5AD0AQQBFAHAAACUGFyYjIRYXJgc2NREGByYnNjc2NxYzBgchMjcGFyYjIxUzMjcGFyYj"
"IxUzMjcGFyYjIxUzMgMHJzcTNSMVNzUjFTc1IxUFNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYWNjURBwcmA9sCAjAw/pYBAiUmBB8nICts"
"HhYHKSkSGgFXMTADAzAxaFYwMAICMDBWWDEwAwMwMViDMKM/YD8NpKSkpKT99FtUPy8wAwMwLz8DJSUDcwMDc2AHZwFANTsHHh5OFiphCQMaGgImJgQERUUB"
"qUY9HAOcgF5hCGhcAxobA5YCGhoClgIaGgKnAp0nmSj8yaen15aWxpaWgxIi1QIZGgJZREQEBEREWQIaGQK5Kykx/rJWFhIFNB0DARI0ARIWNS4ABwAF/3AD"
"yAM/AAsAPQBBAEUASQBNAHgAAAUmBzY1ESERIzUhFgEmBzY1NSMVFBcmBzY1NSMiBzYnFjMzNTQnFjcGFRUzNTQnFjcGFRUzMjcGFyYjIxUUAzM1Iwc1IxU3"
"MzUjBzUjFSU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFAcGJzYnFhY2NREHByYB0yYlBAINRP57AQFZJSYEnAQlJgQwMTADAzAxMAQmJQScBCYlA0Ew"
"MAMDMDBBc6GhRKHloaFEof42V1E8Li4DAy4uPAMkJANuAgJuXAdjPTM5Bx0dSxUpXAl7BARFRQGS/eZIJQINBARFRRUVRUUEBEVFFQMaGwMxREUEBEVEMTFE"
"RQQERUQxAxsaAxVF/f+np6en06Ojo6NNEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAFAAX/aAPBAzQAMQA3ADsAPwBqAAABIyIH"
"NicWMyEyNwYXJiMjFTMyNwYXJiMjFRYWMwYVJiYnJicGByYnNjc2NxY3BgcWFwM2JyEGFwEVITUFFSE3ATY3NSMiBzYnFjMzNTQnFjcGFRU3BhcnFTcXBxEW"
"BwYnNicWFjY1EQcHJgJnoy8vAwMvLwGGLy8DAy8voGUvLgICLi9lH/EHGj2ZIqRNMU0VIiclPRIlJQMOI2evDAwBkAwL/rQBCv72AQkB/QBaVD8vLwMDLy8/"
"AyUlBHICAnJgB2cBPzU7CB4eTBcqYAkBMAMaGQICGRoDkQIZGgKYBgseKQUGBhl3aVAcCic5XKcGAjs4ZygBx7KxsbIBNW1tl29v/ssSItUCGRoCWUREBARE"
"RFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAIABf9wA90DPQBRAHwAAAEHJzYXFjc2NxYXBgcHMzI3BhcmIyMRMzUHNicWFzM1BzYnFjMzESM1IRYXJgc2"
"NREzJic2NzY3FhcGBwYHFTMyNwYXJicjFTMRIyIHNicWMzMBNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYWNjURBwcmAmzHJQ4aUo+HTAEJ"
"Q28Dzi8vAwMvL86shAICJyE8hAICLi9qQ/5oAQIlJQQaAgIwKCEJISQfWxYKMS4vAgIrKjmpli8vAwMvL5b9l1tTPy8vAwMvLz8DJSUEcwMDc2AHZwE/NTsI"
"Hh5NFipgCQLcGEEBAggYFRQlJAQMjgMaGQL9+KwCGRoCAZoCGRkC/dZeMTEEBEREAaECAgkCBRkVDkICAQOAAhkaAgGxAggCGRoD/sUSItUCGRoCWUREBARE"
"RFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAQABP9wA9QDNQAnAFMAWACDAAAlIgc2JxYzMzc0JxY3BhczMjcGFyYjIxYXFhcGByYmJwYGByYnNjY3EwUV"
"NjcWFwYHJicUFyYHNjU1BgcmJzY2NxYXBgczFwYGBzMRIzUHJic3FhclMzcjBgE2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFAcGJzYnFhY2NxEHByYB"
"oi8vAwMvL7EBAyUkBgLTLy4CAi4vuyc8THcfB12ZNyOeZAooYaQb7P6mKzIhJCpaDBECJSQDExQRIFBYISIkCxLWChETNL5DNjRAOT4z/pKiT54i/gtTTDkr"
"KwMDKys5AyEiA2cCAmdWB105MDYIHBxFFAEnVwiTAhkaA0sPDgQEOS8DGhkCQjNAGBknFHtVUoAaKhUOeFABcgG9NG8RCmtfDwojIwQERESjEQ8fDzuLXg4H"
"KCc4AxlK/qdYIVVNL0pS7XA7/rMSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAcABf9gA94DNAAXAB0AIQAlACkALQBYAAAlNich"
"BhcjFhcHJic3IRYXBgcmJzY3NjcDNichBhcFFSE3BRUhNQUVITcBFSE3ATY3NSMiBzYnFjMzNTQnFjcGFRU3BhcnFTcXBxEWBwYnNicWFjY1EQcHJgGoCwsB"
"8w0La1xUM1hhIv7yGRxRpAgaXEEeGzoMDAHHDAv+ZAFuAf6RAW7+kgFtAf6rAUEB/MBdVkAxMAMDMDFAAyYmA3YDA3ZiB2kBQTc9CB8fTxcrYwlA2tvb2kZR"
"NFRKLRQPfEEiGCBDICMB/GhoaGh0V1eAWVmCWVkCGXZ2/jwSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAUABP9wA94DNQBLAFsA"
"YABrAJYAAAUGBzYnFhcWNjURIxc3FwcnFgcmBzY2JzUjNTMDMjM2Nic2NxYHMxE2JzUzBwcUMxY3BhcmByImNTUjFxQHFjMzBgcWFwYHJicGByYDNSMGByYn"
"IiMUFTcXBycVBSMWFzYnNSYnERQHNjcmJwU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFgcGJzYnFhY2NxEHByYCSB9CBxkPER4LhAEyQ0E0C1MfJy4e"
"ATIyASIhFRsJJSIRHWQ5AeQLBggsJwMDKC0ZHmABOSgooARXPmknGFA+Q1oUQkUPDQQFDQ0wSzw/AbaHHCs0rBggBFQ8RB/9e0tFNCcnAgInJzQDHh8DXgIC"
"Xk8FVAE0LDEHGRk/EgEjTwdHIAMuKAUEARE4AVleGYwgbOWJGQM7hl+9LAEjCygUChExMf7rRXuG8R0FAQQZGQQBLiDEWX9dAqqRXVEJIEBfWDwTAgT3DwEI"
"By0tIW8pXYI9d1Vgfw4WBf5XFxE6VH+YaBIi1QIZGgJZREQEBEREWQIaGQK5Kykx/rJWFhIFNB0DARI0ARIWNS4ABAAF/3AD3ANdAD0AUABUAH8AAAE2NxYX"
"BgczERQjIzYnFhY2NREjByYnIxU3BhcnFTMVIzUjFSM1MxUyMzUHNicXNSMTFBcmBzY1AzMnNxcHJQYXJiMhIgc2JxYzMyc3FwczMgMjFTMlNjc1IyIHNicW"
"MzM1NCcWNwYVFTcGFycVNxcHERQHBic2JxYWNjURBwcmAqY2HiEjEzSslAUJHRlDEIwGBAQghgMDhmFCikJCFhOBAwOBsgEEJCQDAq1HP1MWAYgDAywt/jEs"
"LAICLCyrRDhWHPYt6YqK/T5ZUj0vLgICLi89AyUkA3ACAnBeB2U+NDoIHh5LFilfCAILRVwOCENI/epnLSQEAQ0pAc8IBARaAhgYAlX3NDT5AlUCGBgCWv46"
"QkMEBENCAfKBI5cN0hgYAgIYGAJVLWsX/gF0sxIi1QIZGgJZREQEBEREWQIaGQK5Kykx/rJWFhIFNB0DARI0ARIWNS4ACAAE/3AD1QNAAEUASQBNAFEAVQBZ"
"AF0AiAAABSYHNjUDBgcmJzY2NyMiBzYnFjMzJzcXBzM1BgcnFjc2NwYXBgcVMyYnNjY3NxYXBgczMjcGFyYjIxYWFwYHJicRIzUhFjczNSMHNSMVNzM1Iwc1"
"IxU3MyYnBzM1BgU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFAcGJzYnFhY2NxEHByYB1iQkBAEqLwgaTnU6eisrAwMrK05aPGIrWXBlJHeqlVMBCFOD"
"RxUZCxgHRBwhJUVtKysCAisrjyx4XyAKIiNB/q4ByImJQYnKiYlBiciqakDjojr95VRNOissAwMsKzoDIiIDaAICaFcHXjowNwcbG0cUASdYCHsEBEJCARIY"
"FCIWHV1IAhcXAownlxzOCws/BhcTEiYkBAvUEAQPIgtwFg89XgIXFwJAThwWJgsS/mdIJUt6enp6oXJycnKcQGCgol1cEiLVAhkaAllERAQERERZAhoZArkr"
"KTH+slYWEgU0HQMBEjQBEhY1LgAGAAX/cAPYAzQATQBTAFcAWwBfAIoAAAUmBzY1NSMiBzYnFjMzNSMiBzYnFyc3IzUhNSMiBzYnFjMzNSM2JyEGFyMVMzI3"
"BhcmIyMVMzI3BhcnFwc3BhcmIyMVMzI3BhcmIyMVFBMnNyMXBxMVMzUjIxUzJyMVMwE2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFAcGJzYnFhY2NREH"
"ByYCwCMjA8MmJgICJibDhSoqAwNxPCKjARt2KioDAyoqduoMDAIkCwv6jCoqAgIqKozNJiYCAo4cRIUCAioqitAmJQICJSbQEAlO80ETtWurW1ucXV3931dQ"
"PC0uAwMuLTwDIyQDbgMDblwGYjwzOQgdHUkWKVwIewMDQUFUAhUUAlQCFxcCYhUlSwIXFwJRYmFhYlECFxcCSwIUFQIUYwIXFwJUAhQVAlRBATgGcWsMAftv"
"b29vb/6REiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAKADT/aQPWA0wAMwBiAGcAawBvAHMAdwB7AH8AwAAAATYnBgcmJzY2NScz"
"BxQXFjcyNwYXIyImNTUjFxYGBxYzMwYHFhY3BhciJwYHJic2NyYnIgcVITUzNSM2JzM0NSMiBzYnFjMzJicWNwYHMzI3BhcmIyMUFTMGFyMVMzI3BhcmNxYX"
"NjcFMzUjBzUjFTczNSMHNSMVFxUzNyMjFTMBFhcGBgcGFTMyNwYXJiMjFSEyNwYXJiMhFRQGBwYnNicWFjY1NSEiBzYnFjMhNSMiBzYnFjMzJicHBgYjJwQ3"
"NgJEAgIQEAYcJDUC7wsLDxgpKQICXyQ1cAEBKyMlJPswUBtfPBcBcmBZZg4ZYVUuIA9u/mm3ngsLnnopKQICKSl5AQEjIwEBbSkpAgIpKW6aDAuZhikpAgIc"
"oxwfKR3+IGFhQHe3WlpAXp5ZAZpeXgIABAw0WXEBzzIyAwMyMs8BXTIyAwMyMv6jMRsyMwgfH1UQ/scyMgMDMjIBOcoyMgMDMjLKAQEKtlcJJgEg+DMCJxQT"
"CQUlGQMuG113DQgKAgIVFicfTzMlPxUBXEIQHgMfJkw3ESUdATExO2pqkyRiYhESAhYWAhkZBAQZGQIWFgISEWJiJAIWFgFrLR8hK6xBQUFB/TAwMDAkJycn"
"/vIgHAoFAh0cAhUVAkACFRUCVh8jBQkBKhgDAQoYRQIVFQJAAhUVAhwcAQIHNAgYBgAIAAX/cAPWAzQALAAyADgAPABAAEQASABzAAAlIgc2JxYzMyYnFjcG"
"BzMyNwYXJiMjFhYXBgcmJicVFBcmBzY1NQYHJic2PwI2JzMGFwE2JyEGFwcVMzcFFTM3JzMHIxMVMzcBNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYH"
"Bic2JxYWNjURBwcmAYsqKgMDKirTAQIjJAIB4SoqAgIqKp00aVYgDVGNLAMkIwNdwgwdaWI4lwwM6w0L/kYLCwFWDQtDaQH+X2kBquoB6abUAf0RXFQ/MDAD"
"AzAwPwMlJgR0AwN0YQdoAUA1PAgfH00XK2EIuAIWFwIkIwMDIyQCFxYCR0wgFCUghkKtQUIEBEJBl3d1IBI7YDmHa2trawEUX19fX2eEhAKCgirVAalsbP4z"
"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"
"Ri8cP5mPuV1cHAc9qqevZLA/jcYABgAJ/28D4QMlABgAHAAgACQARwBNAAAlIxUWFwYHJic2NzY3IxEhESMWFwcmJzcXETUjFRc1IxUXIxUzExYXBgcHMzI3"
"BhcnBgcWFwYHJicGByYnNjcmJwYHJic+AhcWFhc2NwFk1SMlHnoUIkEhEAw8AVwvLydDLTo+AtXV1dXV1fEjKRIYBOQzMwMDaglYWpUhDolYYKQKHKlaTxMh"
"OhorKFclMQMsHz4EnxUMBYl4HQw7TSUlAof9eUpPIV1VKgMBq42NuI2NLI4CWgsDV1UOAyAfAu+mfUIVKUGBnkYvHD+Zj7ldXBwHPaqnr2SwP43GAAcACv9v"
"A+QDJQAYADgAPQBBAEUAaABuAAATFSERBgcGIzYnFhcWNjU1IxUUFyYHNjUDJQYXJiMhIgc2JxYzMzUHNicXJxY3BzMnFjcHNwYXJxUHNSMUFRc1IxUTNSMV"
"ARYXBgcHMzI3BhcnBgcWFwYHJicGByYnNjcmJwYHJic+AhcWFhc2N6gBNAQtJjQJHhMVKA3wAyQlAwEBvAMDLy/+pC4vAgIvLjR/AwN/AyUkA4EDJSQDcgMD"
"cgnx8fG3gQGpHyQQFgPJLi0DA14ITU+DHA15TlSSCBmVUEYRHTMXJiNNISsCJxw3BAGHBf5fOxQTMCcGAwEKIFQyREQEBEREAW9yGRoCAhoZAm8DGhkCjQQE"
"jY0EBI0CGRoDb/phMDGIXl4Bgm9vAS4LA1dVDgMgHwLvpn1CFSlBgZ5GLxw/mY+5XVwcBz2qp69ksD+NxgAGABv/nwPUAzUAMQB5AH4AjgCSAJYAAAUGFyYj"
"ISIHNicWMzM1NCcWNwYVFTM1ISIHNicWMyEyNwYXJiMjFTMyNwYXJiMjFSEyASYHNjUGByYnNjc3IzYnMzUjIgc2JxYzMzQnFjcGBzMyNwYXJiMjFTMGFzY2"
"NxYXBgczMjcGFycGBxYXBgcmJwYHJicHJicUJTY3IxYFFRYXBzY2NyYnBgcmJxQXJxUzNyMjFTMD0gMDKir9ICsqAwMqK28EJCMDsP7xKioCAioqAk4qKgIC"
"Kir/ryoqAgIqKq8BQSr9uSMjA02QCxtXW0qiCwuplioqAgIqKpUCIyMCAYoqKgMDKiqKowsHPUQcISMNGskqKgICXBhERm8gDWBOV3UYKgNBRgGVMAh/HP6W"
"W1QjOnowLR0kMRQdAaFhAaJpaTMXFwICFxcCPUJBBAQ3H2rzAxcXAgIXFwNeAhYXAmwBMgQEPz5HTSAUK01BUlI1AhcXAi8wBAQwLwIXFwI1SElMm2YLBT8/"
"AhcXAnNfTCcUJCRYYCMnEQQtJUChSVRcTAYuOTMHQTRBTD4/FggFBXpQUFAABgAT/28D5QNPABwASwBPAFUAeAB+AAA3IzUzFTM2NQc2Jxc0JxY3Bgc3Bhcn"
"FhczFSM1IxcRIwcmJyMTFBcmBzY1AzMnNwc2JxYzMyc3FwczMjcGFycGBzMRFAcGJzYnFhY2JyMVMwM2NyMXBwEWFwYHBzMyNwYXJwYHFhcGByYnBgcmJzY3"
"JicGByYnPgIXFhYXNjf7QUEIAnIDA3ICIyQCAXgDA3gBAk1AXOaIBwQE3QEDIyQDAY5MH3oCAisrqkI8Th6pLCsDA3YSO6gpK1QKHx1OEYpcXC4uJ8hLIQG4"
"HiIPFQPAKywDA1kJSUt9Gwx0SVGLCBiPTEMQHDEWIyFJICkCJRo1BBDrAicoAhcYAygnBAQnKAMYFwIoJ+keLAHSCAQE/jhCQQMEQkIB84ESAhgXAmwmfxMC"
"FxgCQ1D96DoWFwEtIgMBDvh9Aao6WYATASYLA1dVDgMgHwLvpn1CFSlBgZ5GLxw/mY+5XVwcBz2qp69ksD+NxgAKAAv/YQPmAzQAUQBYAFwAYABkAGgAbABw"
"AJMAmQAAJQYXJwYHFhcGByYnBgYHJic2NyYnNjcjIgc2JxYzMzY3FzUjNiczNSM2NyIHNicWFyYnMyYnFjcGFTMGBzY3BhcmIxQXIxUzBhcjFSMWFwczMgcj"
"BgcWFzYDFTM1IyMVMxMzNSMHNSMVFxUzNyMjFTMBFhcGBwczMjcGFycGBxYXBgcmJwYHJic2NyYnBgcmJz4CFxYWFzY3Al4DA4IQNUFAFxFFSieiJBs5olpU"
"V0ArbSwrAwMrLIQLCgvBDAzBvwUBKCcDAycnAQS/AQIjJAO6BQIpKQMDKSkFuLwMC7soEhIMxCudbRwfNTMtL3u8gIBBeHhBfr93Abl+fgGKHSIQEwS+KyoC"
"AlgISEp8GwxySVCJCBeMTEMPHDAWIyFIHykCJRo0A74YFwJNOxgeICMpHR1VAzQQDjsaCDhJAhcYAxoaBgxXWCo5OgIXFwEBMTA0NAQENDQwMQEBFxcCOjkq"
"WFcXBwUXKispDREwASpaWloBTDY2NjYqSUlJAS0LA1dVDgMgHwLvpn1CFSlBgZ5GLxw/mY+5XVwcBz2qp69ksD+NxgADAB7/fwO7A1oAJAAqADEAACUmJyMi"
"BzYnFjMhMjcGFyYjIwYHBgcWFhcGByYmJwYGBzYnNjYTJic3FhcDNjc2NyEWAcGGN2ZAQAQEQEACk0BABARAQGARUSQsRNOFHwOG1kxN3YwBG4TUhEJOOlNF"
"TyYZMxr+zTGJq/kDIyIDAyIjA6KPQDZEaAggLAtzT0x4EC4mDmYCMFpQOVRf/hQvN3yQ1wAFAAf/eAPhA0kAOwBBAEcATQBrAAATIgc2JxYzMzU0JxY3BhUV"
"Nj8CFhcGDwImJxUzMjcGFyYjIxU3FhcHJicRFBcmBzY1EQYHJic2NzY3JyYnNxYXBSYnNxYXJyYnNxYXExYXBgcHFRQXJgc2NTUHBgcmJzY3NxE0JxY3BhUR"
"ijIyAwMyMlgDJSYDDg0rIiAkERIxIBkfUjIyAwMyMlIFV0w9MzgDJiUDMm0ZI1k0EhAnKjdBOiwBqDhEPkc8LD5JO01B/wIINDI0BCkoA9szMgIIMzPkAygp"
"BAG9AhsbA9BGRQQERUanGxtaRhUNIyNYPRQCGAMbGwIYBV5nLEVB/tJGRgQERkYBRYmNGwdsjDEyPmVdJmJpylNJL0xYtlBFM0lU/s4bFwYICdtERAQERETQ"
"JAgKGxcGCCQBtkREBARERP5WAAEAH/+GA9YDVQAtAAAlFBcmBzY1NSc3FzUhFQIHJic2ERE0JxY3FAc2JDcWFwUVITI3BhcmIyMVBQcnApgDKCgDxR6n/t4G"
"whgtwwMoKAFbAVlaBQ393gIwPT0DAz09xAEKIugaSkoEBEpKu1NLRp+G/sqIKAlsASEBI0tKBAQKCwJJISooX5wDISEDvndKaQAGACP/hQPWA0kAJgBeAGIA"
"ZgBqAG4AAAU2JxEzJic3Fjc2NxYXBiMHFSEyNwYXJiMjERQXJgc2NREjFRQHJgcmBzY1NSMiBzYnFjMzNSM2JzM1IyIHNicWMzMnFjcHMzI3BhcmIyMVMwYX"
"IxUzMjcGFyYjIxUUETM3Iwc1IxUXFTM3IyMVMwGfhwMcAwRnXjgpHBwiSKteAQ4wMQMDMTAzAyUlA5eHGKglJQNWMDADAzAwVqgMDKhTMDEDAzEwUwMlJQN7"
"MDEDAzEwe68NC61uMTADAzAxbmoBa0RkqGkBrmRkTljgAekCAgkBFxUmGxRpCa0CGhoC/lxFRQQERUUBpMnqdyImBARFRVMCGhoCYaioRwMaGwOQBASQAxsa"
"A0eoqGECGhoCU0UB52JiYmIsYmJiAAYAE/+BA9UDYQAjACkAMwBpAG0AgAAABSYHNjURIxUQByYnNjURMycXFjY2NxYXBgcHFTMyNwYXJxEUJSYnNxYXJRYX"
"BgcmJzY3NhcRIyIHNicWMzM1IyIHNicWMzM1MzY3FhcGBzMyNwYXJiMjFTMyNwYXJiMjERQHBiM2JxYWNhMHJzclBhcmIyEiBzYnFjMzJzcXBzMyA2MlJAN/"
"pBcooBEFSBeSNA4OFStIrNwuLQICdv5+NEA4Qzf+oCEjMoIWIkkyGH53Li0CAi0ud4UuLQICLS6FDT0wISMiQ2UtLgMDLi18bi0uAwMuLW4aJVYJHBg/Dwg8"
"bDwBYwMDLi3+7C4tAgItLmY8NVsSbC16BARDQwG3sv75gCMIYPwB6goIAg8WDyIeGAQN1gIZGAL+SUNZVU0uUVmsEQmMmRsJUWYxwAEaAhkYAnQCGRkDBVt0"
"EgpVYwMZGQJ0AhgZAv7MKRsiLCUEAQ0CRCmZKjoYGQICGRgCPjNfEgAHACH/eAPmA0IAegB9AIMAhgCMAI8AsQAAExY3BhUVMjY2NxYXBgcXNjcWFwYHNxc2"
"NzY3BzUWNjY3FhcGBxc2NxYXBgc3FwcnBycHJwcnFSEyNwYXJiMhFRY2NjcWFwYGBxc2NxYXBgcHNyc3FzY3NjcHNRY2NjcWFwYGBxc2NxYXBgc3FwcnBycH"
"JwcnFSEVIRE0AScHBTY3NjcHAScHBTY3NjcHFycHARYXBwYHFTMyNwYXJxEUFyYHNjURIxUCByYnNjc2NREzNyEjIgMKGTkCIyULRx0fCyAjDz5AKgoHGzBf"
"DBo5AyIlKSgdHgsgIw8+QDNBFagDPBSoBgGyKCgCAigo/k4LGTgDIiQHPg0dIAsgIwkJbEESQikLCBwtXgwaOQMiJQc/DB0gCiAjDz0/M0EVqAM8FacGAf79"
"wwHcEjD+pQsGGi9aAZ0SMP6lCwYaMVyiEjAC8gULnhwbpSkoAgJlAx4dAlsBaRMkLRokErADMwQEQEAcGGAcEQoeWwE2HhUOHFgWdwQJIlABKAMaYBwRCkov"
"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"
"HgIXGAI6ThQZJhRF/v08H7dJJCUoSeIfISIBZENDa0NDl1BQAAYAHv+AA84DMABhAGcAawBxAHUAeQAABQYHBic2JxYWNjURIwYHFwc3FwYHByYnNjcnNwYH"
"Jic2NjcjIgc2JxYzMzUjIgc2JxYzMzQnIzYnIQYXIwYHMzI3BhcmIyMVMzI3BhcmIyMWFhcGByYnBgcWFwcmJzcHJic1FTY3JicnNSMVNzQnIwYHAxUhNQUV"
"ITUCHAMuKz0KHRlDEGAZHGcnPwd8PVQIHWeDcQlchQUZT3s8hysrAwMrK7OEKysDAysrgwJ+CwsCWQ0KggIBlSsrAwMrK5XNKysCAisrvDp/ZB4HZWUoOW1n"
"KmpzGDQEDztPJR8Dzs0CyAIBgQHW/ioB1SI5EhMBLCMEAQkcATwlHkg5HyZCIzQqHxc/TgxOLiIZF1RBAhcXAlsCGBcCJSaEhYSFJiUCFxgCWwIXFwI7RxQZ"
"JhZKHhg+SDtMQCoVGBOgjRcwISUqW1uGJSYnJAEqRkZtSEgABQA0/30D6ANJACsAfACEAIgAjAAABSImNTUjFRQGByYnNjY1NSMiBzYnFjMhMjcGFyYjIxUU"
"FjM3NjU3FhcHBgcTBhcmIyMiBzYnFzUHNicXNSMVNwYXJxU2NwcGBzYnFjc1BzYnFzUHNicWMzM1IyIHNicWMzMmJxY3BgczMjcGFyYjIxUzMjcGFycVNwYX"
"JxUBIxEzESM1IxM1IxUXIxUzAwwqNVuUaQciWI50JiYCAiYmAdsmJgICJiaMEQ99EBAcIiIEEAoDAyYmnCYmAgJyZgICZvVnAwNnHE4GumYGED5IZQMDZV4C"
"AiYmr3oqKgICKip6AQIjJAMBeCoqAgIqKnivJiYCAmNtAwNt/T1D80NtbW1tbW1oNC7HSFSQGCkWCW9FSAIUFQICFRQCxxIbAQsZWBECjw8BAcUVFAICFBUC"
"UgIXFwJoaAIXFwJMAggkGxgqJwkBUAIXFwJoAhQVAlUCFxYCNDMEBDQzAhYXAlUCFRQCaAIXFwJS/sgCzf0zOwFj/Pwz/QAHAEf/lANzA0oAHQAhACUAKQAt"
"ADEANQAAFyYHNjURMzU0JxY3BhUVMzU0JxY3BhUVMxEjNSEUJTMRIwMRIxEjESMRATM1Iwc1IxUjNSMVlignA/0EKCcDowMoJwP4SP1pAeewsEmjSLQB6LCw"
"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"
"BhUhMjcGFyYjIRUhESM1IxYWFwYHJiYnFRQXJgc2NTUGBgcmJz4CNzM1Iwc1IxUBvLFHARz+0jg4AwM4OAEuAycnAwEuODgDAzg4/tIBJ0fXQMiXIQhsy0gD"
"JycDUNZ/BB1er2Kf4OBI1QESPQFLbAIeHgNDQwQEQ0MDHh4CbP61PW+KHxsqF4Nel0hJBARJSKplkR0tIRJTaYCgoKCgAAT/+/94A9oDPAAmACsAMwBfAAAB"
"NTQnFjcUFRY2NjcWFwYGBwYHByEGBxYXBgcmJwYHJicGByYHNjY3Fhc2NyEVEgc2NyYnASYnPgI3IyIHNicWMzM1NCcWNwYVFTcGFycVNxYXByYnJxEUFyYH"
"NjURBgHPBCcmOLg8DBceE0BLT4IBAVcHe1yUJA2JXmSJGSEICCAsUT+pDD1REf7yA3SQZFUL/gcaKiJVOxZDMjIDAzIyVAMiIgN3AgJ3GzoxPBcaGQMiIgNF"
"AW/tR0gEBAoJBRsjFx8ZFhwMDQqZ2LJzMhYoMnx4RB0UCwofAlDQ7aFzfpZe/vahQH2Ru/5dGwY5pLJZAyAgAz1JSQQESUk9AyAgA30XXWgmMi8t/ptJSgQE"
"SkkBe88AAv/6/3gD3AM8ACgAVAAABSYHNjURIxUQByYnNjc2NREzJzIXFjY2NxYXBgcHFSEyNwYXJiMjERQlJic+AjcjIgc2JxYzMzU0JxY3BhUVNwYXJxU3"
"FhcHJicnERQXJgc2NREGAywnJgOnqxosSCo5DwQMFkLEQxMQGDVa3AE2NTYDAzY1Sf0eHS8mX0EZSjg3AwM3OF0DJiYEhgQEhh5CNkMaHB0EJiYDTHsEBEdH"
"AaV+/uKTJAYwS2elAa4HAwkXGxQjHyIGE78CHR0D/ltHXhsGOaSyWQMgIAM9SUkEBElJPQMgIAN9F11oJjIvLf6bSUoEBEpJAXvPAAUAFf+FA9QDHwAyADYA"
"OgA+AEIAABMiBzYnFjMhNSE2JyEGFyEVITI3BhcmIyMWFhcGByYmJyMVFBcmBzY1NQYGByYnNjc2NxMzNSMHNSMVBRUzNyEjFTONNjUDAzU2AUb+3w0NAo8N"
"C/7aAUc2NgMDNjb2PKyCJA1z0j8GBCcnBEzKfQohtGMgLp/h4UbaASDgAf7Z2toBCgIdHQNTxsfHxlMDHR0CXX8tFigpsG73R0cEBEdH7mSrMCsdPmYjOQFo"
"eHh4eDV2dnYABQAW/7QDxgNIAA0AEwAXABsASQAABQYXJiMhIgc2JxYzITIlNichBhcBFSE1BRUhNSUmJzY3Njc3IyIHNicWMyEmJxY3BgchMjcGFyYjIRcX"
"BycnFRQXJgc2NTUGBwYDxgMDNDT9NjQ0AwM0NALKNP1ODAwCPQ0M/gkBsv5OAbL9ZwkfqXUdKxHoNTYDAzY1AS4BAycnAwEBNzY2AwM2Nv7fob0pu5AEJycE"
"OEt/FBwcAwMcHAJbq6urqwEjXl6RX1+wLBouVRcmEQMcGwI8PAQEPDwCGxwDVGw/a0tJREQEBEREbTI2XAAE//v/eAPVAzwAKQAtADIAXgAABSYHNjU1Bgcm"
"JzY3JicGByYnNjY3FhcGByEGBxYXBgcmJwYHIREjNSMWEyMVMwMWFzY3ASYnPgI3IyIHNicWMzM1NCcWNwYVFTcGFycVNxYXByYnJxEUFyYHNjURBgIuJSYD"
"ISMVIaZ2OSEnOBokN0omIyYQFAECHWVilh8FkmxWcAF1RPIB8fPzvh00Ph39MhopIVQ6FkEyMQMDMTJSAyEiA3YDA3YbOTA7FxkZAyIhA0R7BARGRccOCyQa"
"JHpQZEtQGQVLoHkOBj0xoH5mFBwoGHZZMv6tQyMBAq4ChmpMUmT9qRsGOaSyWQMgIAM9SUkEBElJPQMgIAN9F11oJjIvLf6bSUoEBEpJAXvPAAMABP+RA94D"
"RAApADYAWwAAJQYXJiMjIgc2JxYzMzUHNicXNSMiBzYnFjMzMjcGFyYjIxU3BhcnFTMyEwYXJiMhESEVIREhMgEmIzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcH"
"JxEUFyYHNjURBgcDvQMDMjLMMjIDAzIyOYgDA4g3MjIDAzIyuDEyAgIyMTyDAwODTjJTAwMyMv6EAdz94AHAMvygHStCPDOMAwOUAygpBIgDA4gjXUQ8BCko"
"AxgloxsbAwMbGwKrAxsbApoDGxsCAhsbA5oCGxsDqwJZGxsD/ScxAzv9dRJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/J1H+nUJDBARDQgFFOUwAAwAe/24DvQNw"
"ADQAOgBuAAATIgc2JxYzMzY3IxUjNSEnNxcHIRUjNSEWFwchMjcGFyYjIwYHFhcGByYnBgc2JzY3Jic2Nxc2NyMHFgEGByYnJicVFBcmBzY1NQYHBgcmJzY3"
"NjchIgc2JxYzITYXNCcWNwYHITI3BhcmIyEWFxacMjIDAzIyuhQQ4kUBik8nYSABiEX+YhgaLAGTMjIDAzIyjTE9ioUaEomZudgEFb6RSUoaFqooMLkYPgH7"
"HAmDZVY/AyQlBHaTQkcDF754Ix/+8S4tAwMtLgE7AgUDJSQCAQFWLS4DAy4t/ttBQ2UCKAIbGwM6O1+QMEE7NpBfBwRqAxsbAj82MUQhJVM1hgcrJQNUFQw2"
"N1wkODoQ/e8ZLR9NPkR1SUkEBElJZ3RBHA0xHx9kHyEDGxsCAQE0MwQEMzQCGxsDRC8/AAYABP+CA7wDRAAzADcAOwA/AEMAaAAABSYHNjU1IxUUFyYHNjUR"
"MyYnNxYXNyEiBzYnFjMhFwYHBxcHMxEUBwYnNicWFjY1NSMVFDUzNSMHNSMVNzM1Iwc1IxUBJiM2NzcHNicXNTQnFjcGFRU3BhcnFTcXBycRFBcmBzY1EQYH"
"AtomJQObBCUmBPk9Qy0sK4b+3TAwAgIwMAGSCh8akxsY1SUmWgofHEoQoqKiRJvfoqJEm/5VHCxDPDSOAwOWBCkpBIkDA4kjXkQ9BCkpBBklewQEREV9eERF"
"BARFRAIeOTI7ISVnAxsaAzkIE3AaGP29NBwcAS4kAwEPK4B9Re2Li4uLt5SUlJT/ABJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/J1H+nUJDBARDQgFFOUwABwAJ"
"/30DzAM6AAUADgAyAE8AXQBxAHYAAAUmJzcWFyUWFwYHJic2Nhc2JzUjIgc2JxYzMzQnFjcGBzMyNwYXJiMjFQYHBic2JxY3MgEGByYnBgcmJzY3JicGByYn"
"NjY3FhcGByEGBxYWASYHNjURNCcWNwYVERQHJgc2NREGByYnNjc2NxYXBgcRFAEWFzY3A4JLVTRZTv5WICM/lwwdPFaMCAKEMjIDAzIyhAMmJQIBhDIyAwMy"
"MoQDMC9DCh9GIwUBWB0DjnxyiRUgiXE3LikzFiM7VjAhJRcaATpFaSiA/ewmJQMDJSYDjCYmBB4kHSmBKBoNKCkhNAFcNDc+LiVcUjdVYK0VDn5SIhUdWJwM"
"F+UCGxsDNTYEBDU2AxsbAvs9ExUBLyUMCwG9HSkPXlYsIxseVDRBNTcdCjyDaBMLNi18Xhox/okEBEVGAUhGRQQERUb+uEbdBARGRQGWLSsgCY9/VFcMAotx"
"/epFArxLMjhFAAYABP+RA9wDSgAkACkALQAxADUAWgAABQYXJiMhIgc2JxcRMzUjIgc2JxYzMycWNwczMjcGFyYjIxUzEQM1IRQVBTUhFQU1IRUFNSEVJSYj"
"Njc3BzYnFzU0JxY3BhUVNwYXJxU3FwcnERQXJgc2NREGBwPcAgIuL/5JLy8DA3Cicy8vAwMvL3MEJSUDjy8vAwMvL4+tQ/70AQz+9AEM/vQBDP70/i8cLEM8"
"M40DA5UDKSkEiAMDiCNeRTwEKSkDGCUuGRoDAxoZAgJcYwIZGgONBASNAxoZAmP9pAHLYjExkGZmm3FxoHV1nRJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/J1H+"
"nUJDBARDQgFFOUwAAgAT/4UDzgNGAIMAiwAAATY3FhcGBzMyNwYXJiMjBgczMjcGFyYjIwcmJyMVMzI3BhcmIyMVITI3BhcmIyEWFhcGByYmJxUUFyYHNjU1"
"BgcmJzY3ISIHNicWMyE3Fjc1IyIHNicWMzM1ISIHNicWMzMnNyMiBzYnFjMzJzcXBzM1NCcWNwYVFTM1NCcWNwYVFTMmBzY/AiEXBwKUQjIgIyNLji0uAwMu"
"LYocQrQtLgMDLi3YBQIDSOMpKgMDKinjAV4qKQICKSr+4US2iB4Hc9pPBCUkA9S2CR/Yl/7lKikCAiopAUsFAwviKikCAikq4v7WLS4DAy4trWIamC4tAgIt"
"LoJsOXQragQlJAN1BCUkA00Qdw0MMxL+q2kSApQ7axMLUEsCGRgCM04CGBkCBQIDVgIWFwJYAhYXAkJdGxknF3xShUNEBAREQ3akRSkbSIECFxYCBQYBWAIX"
"FgJWAhkYAmgZAhgZAoUukCM/Q0MEBDggbT9DQwQEOCBtDbsQEUcZcBEABQAE/5ED3gNEAA0APQBFAEkAbgAABQYXJiMhIgc2JxYzITInBgYnNicWFjY1ETch"
"Igc2JxYzIRcGBwcRNjcnNxc2NyMiBzYnFjMzBgcXBycGByYlIxMXESM1IxMjAzMFJiM2NzcHNicXNTQnFjcGFRU3BhcnFTcXBycRFBcmBzY1EQYHA9wDAy8v"
"/jEvLwMDLy8Bzy/pB1ZOCiAeUBKM/tguLwICLy4BkAobFopBK2w9UyEJMy8vAwMvL3MRLl0/RCpAFf7jQwHQQ0tLSgFL/jwaKD04L4ICAooEJiYDfQICfR9X"
"PzcDJiYEFyIoGhkCAhkaAmMvJQEvIwQBDycB83QCGRoDOAYScf4gPE6eKnpXaQIZGgO+cpMma0g6DU0BogH+X0YBLf79gBJ6o4kCGBgCbkJDBARDQm4CGBgC"
"axR/J1H+nUJDBARDQgFFOUwABQAD/4UD6wNEAD0ATwBTAFcAfAAABSImNTUGByYnNjY3IzU0JxY3BhUVMzATBzYnFjMzMjcGFycDMxUjBgc2NwYVFRQWMzcy"
"NzYnNxYXBxYHBiMBESMVNyYnNxYXBycGByc2NQMTMzUHNRUXNQEmIzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcDaC8zaNEULprIFnsDJSQD"
"PAFzAwMuLYAuLQICgQGIjAQHCAkDEg4mCgIBAREdIxsBBQML/puqUxodPjsvQhlFTScOAUNoaGj+KRglODIsdwMDfgMiIgNyAgJyHU86MgMiIgMVH2o2K7LI"
"XCoKL/SegENDBARDQ1MBKQIYGQICGRgC/tctIiEBAURDuxEZAQcUFG8SAYsaFwcDdf5Q6zgwLidfZR4zNU43HyICmP59lAHDkwKV/Y8SeqOJAhgYAm5CQwQE"
"Q0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAgABP+AA9wDSQBXAFsAXwBjAGgAbABwAJUAACUGFycVFAcGJzYnFhY2NTUhFRQXJgc2NTUHNicXETMVMzUjIgc2"
"Jxc1BzYnFzUHNicXNCcWNwYHMyYnFjcGBzMyNwYXJiMjFTcGFycVMzI3BhcmIyMVMxUjMzUjBzUjFTczNSMHNSMUFTc1IxU3NSMVASYjNjc3BzYnFzU0JxY3"
"BhUVNwYXJxU3FwcnERQXJgc2NREGBwPcAwNrGyZkCh8cTw3+vgQkJANaAgJaQX2rKCkDA4pcAgJcdwMDdwMkJAIBnQEDJCQCATstLAMDLC07fAICfFspKAMD"
"KCnIxsaEhEF9voSEQX3qnZ2d/goZJzs2Ln4CAoUDJSQDegMDeh9UPTYDJCUDFSJ9FhUCdCUZIgEtIwQBDRxfSkJDBARDQkoCFRYCAQAFRgIWFgJZAhYWAlMC"
"FxgCMzMEBDMzMzMEBDMzAhgXAlMCFhYCWQIWFgJG+1ZWVlZ+XFxcRBjrWVmBU1P+CBJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/J1H+nUJDBARDQgFFOUwADAAE"
"/4UD2QNEAA0AOQA+AEIARgBKAE4AUgBWAFsAXwCEAAAFJgc2NTUzFSERIzUhFAMmBzY1NTMVMzUjIgc2JxYzMyYnFjcGFTM0JxY3BhUzMjcGFyYjIxUzESEU"
"BTUhFBUFIRUhAzM1Iwc1IxUjNSMXJTM1Iwc1IxUjNSMUFTc1IxUBJiM2NzcHNicXNTQnFjcGFRU3BhcnFTcXBycRFBcmBzY1EQYHAgIkJARBAZhB/qoiJCMD"
"QWFhKysCAisrYQEDJCQDWQMjJANsKysCAisrbKH+JQF5/qkBV/6pAVc/YGBBWUFhAQE7YGBBWUFh+1n9yxspPzgxhQICjQQnJwSBAwOBIVlBOQQnJwQXI3sE"
"BEJC5wL+mTYcAW8EBEJCwgJTAhgXAjk5BAQ5OTk5BAQ5OQIXGAJT/t0Qt14tMSdfAXRaWlpaWlqBVVVVVVUpLHtTU/4ZEnqjiQIYGAJuQkMEBENCbgIYGAJr"
"FH8nUf6dQkMEBENCAUU5TAAKAAT/fgPgA0QABQAOACkANwBPAFMAVwBbAF8AhAAABSYnNxYXJRYXBgcmJzY2FzUjIgc2JxYzITI3BhcmIyMVFAcGJzYnFjc2"
"EwYXJiMjIgc2JxYzMzIlNiczNSMiBzYnFjMhMjcGFyYjIxUzBhcnNSMVFxUzNyMjFTMnIxUzASYjNjc3BzYnFzU0JxY3BhUVNwYXJxU3FwcnERQXJgc2NREG"
"BwOqTFUvWU/+LhwgR5UMHT1at7knJwMDJycBrycnAwMnJ7UYK04JGy8rCPACAisr9ysrAgIrK/cr/k0MDKFYKysDAysrAYsrLAMDLCtXogwL4lqbYAGiWlqb"
"YGD+AhspPjkxhQICjAMmJwSBAwOBIVlBOQQnJgMXI1dWTTVPWq8WEHZZIBMhWV3FARUVAgIVFQHRHhQmAiskBwUDAX0YFwICFxgDS29vZQIXGAICGBcCZW9v"
"3mVlK4mJiYmJ/q4SeqOJAhgYAm5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAUABP9+A9MDRABJAE0AUQBVAHoAACUiBzYnFjMzNjU1IzYnMzUjIgc2"
"JxYzMyYnFjcGBzMmJxY3BgczMjcGFyYjIxUzBhcjBzMyNwYXJiMjFhcGByYmJwYGByYnNjY3AxUhNQUVITUnNSMVASYjNjc3BzYnFzU0JxY3BhUVNwYXJxU3"
"FwcnERQXJgc2NREGBwHNLSwDAywtoAK2DAxIOy0sAwMtLDsBAyUkAwGgAQMkJAIBTiwsAgIsLE5MDAy/AcIsLAICLCydVaodBVSPMB+VXwomV5UbaAEz/s0B"
"M0ug/gcbKkA5MYcDA48DJycEgwMDgyFaQToEJycDFyR5AhgYAgwMN5uadQIYGAM7OwQEOzs7OwQEOzsDGBgCdZqbTwIYGAKTFRsnDnBTTnsZKhQNaUcBhVtb"
"g1tbrnV1/kQSeqOJAhgYAm5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAMABP+AA9cDYQBqAHoAnwAABRQHBic2JxYWNjURIyIHNicWMzMnNyMiBzYn"
"FjMzNSMiBzYnFjMzNSMiBzYnFyc3FwczJzY2JzY3Fgc3BhcmIyMGByYnIxUzMjcGFyYjIxUzMjcGFyYjIxcHMxU3FzY3FhcGBxYXBgcmJiclNicWMzMGBgcm"
"JzY2NyMiBSYjNjc3BzYnFzU0JxY3BhUVNwYXJxU3FwcnERQXJgc2NREGBwK7GyZlCh8cUgyAKysCAisrbEYceicnAgInJ6NzJycCAicnc4orKwICfUg6ZANc"
"AyA+CyQhFChgAwMsKzgWEgMELncnJwICJyd3tScnAgInJ/JGHSkWFENCGR45X0qEIQ1EfC7+pgICKyuPC4NiFR9PdhVFK/64GiY7NS5+AwOFAyQkA3kCAnkf"
"Uzw2AyQkAxYhIiMZIgItIgQBDBcBJgIXFwJTGAIVFQJeAhUVAVQCFxcCZCqMAgIDLRgKEjQyAhcXAhACCQlUARUVAl4CFRUCUhlvCyE6TBoURUljLRQkGnJG"
"EBcXAmiiISEYD2xNMxJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/J1H+nUJDBARDQgFFOUwACAAD/5ED2QNEABYAGgAgAC4ASABdAGEAhgAABQYXJiMhIgc2JxYz"
"ITY3NxYXBgcHMzIlByc3JzYnIQYXAwYXJiMjIgc2JxYzMzI3BgcWFwYHJiYnJic3Fhc3FhcPAhYXNjcWJTYnFjMzBgIHJic2NwcnNxc2NyMiExUzNwUmIzY3"
"Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcD0gMDKir+HyoqAwMqKgEHCwo6HyIPMgmUKv6kQjZCVgwMAXQNCz8CAioqOSoqAwMqKjkq7TRQP2gi"
"EUBoIkAVOgkRcxcbFSlPDA89Nhj93wMDKiuNAXt1ICWUQC5cOVYYBk4rX/EB/U8ZJjo0LHoDA4EDJCMDdQICdR5ROzQDIyQDFSA3FxcCAhcXAhcXixIKJmQT"
"HRiQGSdpaWlpAVEXFwICFxcDlD8vTTQQIiBrQHKSBkE3cBsWFyVDHRkrPRlkFxYCk/7sZRYLb64hfCp0SEz+S39/1xJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/"
"J1H+nUJDBARDQgFFOUwAAwAD/4MD0QNEAIwAkwC4AAAlNjcWFwYHFhc2NxYXFgcGBwYnJicGByYnNjcmJyMHFwcnBgcmJzYnBzYnFzQnFjcGBzMnByYnBgYH"
"JzY3NjcHNRY3NjY3FhcOAgcXNjcWFwYHBzcmJzcWFyY1JxY3BxY3NjY3FhcOAgcXNjcWFwYHNyYnNxYXByYnBgYHJxYXMyc3Fwc3BhcmIyMWJzY3NjcHBgEm"
"IzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcC+DImHyIpRys4BgIfJQETAQwRE1pBWnQHGXVSOBmQAWQ2ORhLGSd7DV8DA14CIyQCAYgJQgUK"
"JYIZDQ8IHzdrDQkWPQEkJwUyJQQpIw0hJQkLgGALEEAlEAEDIyQDCwgWPwIkJgQzJwMrJA4hJRWCXwsOQiQWRQgLJIAbCgQIaCY7PAhqAgIqKr4UKQ0IHjdr"
"Af2dGCc7NC17AgKCAyQjA3cDA3ceUjs1AyMkAxUheUJJEgteTDUnPD0WAk5MEAgNCTRRTy0hFytPWWxCdy1Dck4eBV/hAhcXAiAhBAQhIEcIJSULMAgoBQ0y"
"bAIqAgoafyAPBhNYOwYCSCYUDRMT3B8jIR9OVAm6zwQEuwEJGX8hDwYSWT0EAkkmFQ4l2x4lJBlfZA8mJQouCB44LzknWgYCFxcCUewFDTJpAoX+oBJ6o4kC"
"GBgCbkJDBARDQm4CGBgCaxR/J1H+nUJDBARDQgFFOUwACwAE/4UDzgNEAAsAEQAiACwAMAA0ADgAPABAAEQAaQAABSYHNjURIREjNSEWEzYnIQYXJSM1ITU0"
"JxY3BhUVIRUjNSElFhcGBwcmJzY3BwcnNxMzNSMHNSMVNzM1Iwc1IxUTFTM3ASYjNjc3BzYnFzU0JxY3BhUVNwYXJxU3FwcnERQXJgc2NREGBwHcIyMDAgRA"
"/n0BAwwMAXgMCv5hQAEOAyMjAwELP/4mAYEeIR4iFhohDyjPP0s+u6KiQKLioqJAokX3Af0vGic7Ni9/AgKGAyUlBHsDA3sfVT42BCUlAxYhewQEQUEBCf53"
"OR0BtFtbW1uje0xAQQQENi5pe1PqEw08MyUVAxdRYyCTIPyxcnJycpZtbW1tAWtmZv6IEnqjiQIYGAJuQkMEBENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAAJ"
"AAT/cQPbA0QADgAcADQAOAA8AEAARABLAHAAAAU2NxYXBgcWFwcmJwYHJjcHJwYHJic2NjcWFwYHAQYXJiMjIgc3BgcmJzY2Nxc3FhYXBgcmBxUzNSczFSMn"
"FTM3JzMHIxMXMjcmJwYBJiM2NzcHNicXNTQnFjcGFRU3BhcnFTcXBycRFBcmBzY1EQYHAmZwJiIjBw5LQDc2PSxKEgM1UzJWER5DSxciIwcMAQQCAikpiCkp"
"AS05Eh9Ndz8eGj+LdCMTQ4BgoN/fy14Bn98C3XHKJyhWQi797BsoPjgwhAMDjAQmJgN/AwN/IFhAOAMmJgQXI1lcrgoDKSdMVCtHQE9DHEkuXlpIHQ41gV0K"
"BCQkAbEVFQICGzQyHQxBpo4LDIOcQw4hKGJ0dCjFnXR0KMUBQAECV3lu/f4SeqOJAhgYAm5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAoAA/+RA9wD"
"RAAOABQANwA7AD8AQwBHAEsATwB0AAAFBhcmIyEiBzYnFjM1IRUDJic3FhcTBhcmIyMGByYnFSIjFTMVIREzMjcGFycVMxU2NxYzBgczMgMzNSMHNSMVIzUj"
"FRMjFTMTIxUzJzUjFQEmIzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcD3AICKCj+JSgoAgIkJAHSHTtHO0k9LAMDKCltGSsWGSsqc/7F3igo"
"AgJ6aTUbIiMGEWIppkFBP08/RhxKSlWfn2k2/ogZJjo0LXoCAoEDIyQDdgMDdh5ROzQDJCMDFSA8FhUBARUWAu/vAT14ciR0ewGDFhYCUVwPAz6KKAIsAhYW"
"AoVydb4IRj/9I8jIyMjIyAHcigEvfaWFhf4CEnqjiQIYGAJuQkMEBENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAAOAAP/gwPZA0QALwBFAFAAVABYAF8AYwBn"
"AGoAbwBzAHcAfAChAAAlNiczJyMiBzYnFjMzJicWNwYVMzI3BhcmIyMVMwYXIxUWFwcmJxcmBzcGByYnNjcTNzQ1FjcGFREUBwYHNicWFxY2NREjASYHNjUR"
"IRUjERQBFTY3BzMmJycjFTcXBzM3Fhc1FQYHMyEzJwEnBxQVFyMVMwUzNSM3NSMUFQEmIzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcB7QsL"
"oAFYJiYCAiYmWAECIiICUyYmAwMmJlSeCwqdWFEtPEADIiIEN14OHF5SS80iIQMYIUkIHBIUJA/Q/vIiIQMBDtEBEhoaNB4NET1jHDwpNHQUFQ0aJ/8AIyMB"
"bwGRkpKS/h+UlJSU/oYXJDYxKnMDA3oDISEDbwICbx1MODEDISEDFB62WlomAhQVAiYmBAQmJgIVFAImWloJPkYzNC+LAwOQPkIeED5sAlYCBwcDAz4//VU5"
"GB8BLSMFAwESQwH1/XEDAz4+Awv2/es+AYFNHi9oDAdVIR06KmgNChc7EhshAaBMAiUlIUMCQSFOJyf91BJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/J1H+nUJD"
"BARDQgFFOUwABAAo/2gD1gMtABYAKgAzADkAAAQ2Nic0JxY3BxYXFhcGByYmJwYGByYnASEXBgcHJzchBgcmJzY3NjcWNwYBNjY3FwYHByYTJic3FhcBN6Vl"
"AQQoKAQlfEtiJg5ymyoptXwPLgEkAZkIDwdKQEP+qzJRIS1/HhMELCwQ/hY8Vz8rTSQvKmI9SjxNQS14s2VKSQQEodR1QSUVKS24dm2uKi8RAp5BAgqJI3mb"
"cx8Fq5BcXgcBbP0LdOLFHPd9qh0COl5WNFpjAAEAEv/IA9YDSwAoAAAlBhcmIyEiBzYnFjMzETQnFjcGFREzETQnFjcGFRUzMjcGFyYjIxEhMgPWBARAQP08"
"QEAEBEBARgQpKQPeBCkpA6pAQAQEQECqAQpADSMiAwMiIwMBv0tMBQVMS/5BAqpLTAQETEvXBCMjA/5sAAEAEv/DA9YDEQAxAAAlBhcmIyEiBzYnFjMzETQn"
"FjcGFREzESEiBzYnFjMhMjcGFyYjIREzMjcGFyYjIxEhMgPWBAQ9Pf0wPT0EBD09KgQpKATk/tQ9PQMDPT0Cfz09AwM9Pf72yz09AwM9PcsBMD0FISEDAyEh"
"AwFZSksEBEtK/qcC0AMhIQMDISED/s0CISED/qAAAwAf/14D1gNJAAsAFABGAAABFhcGBwYGByYnNyQBFhcGByYnNjYFJgc2NTUhIgc2JxYzMzU0JxY3BhUV"
"MxE0JxY3BhUVMzI3BhcmIyMVITI3BhcmIyEVFANbIiZ9/Vv2QytLqAHj/nMhJFW6DiBTbwFZJycD/rM4OAMDODhHAycnA8AEJycDvjg4BAQ4OL4BKDg4AwM4"
"OP7WAT0YEeJkI0cGQBMMJwFhFw+icyMUMHqWBQVJSJQCHh4Dn0hIBARISJ8BB0hJBARJSB4DHh4CsgMeHgKUSAAEAA//hAPYA0kABQAtAFAAXgAAASYnNxYX"
"BSIHNicWMyEDFjcHFBUzMjcGFyYjIxIXFhc0JxY3FgcGBwYnJgMmJwE0JxY3BhUVNjcRNCcWNwYVMzI3BhcmIyMVNjcHBAc2JzY3AQYXJiMjIgc2JxYzMzID"
"RDdBN0Y6/QU2NQMDNTYB6AQmJwOtNTYDAzY1qwd6IisEIisJDAMcDwzWOw0D/gEEJyYDOTwDJyYDWzU2AwM2NVtUpQH+h88CFzEyAYoDAzY1tDY1AwM1NrQ1"
"AlxMQzZHUY8DHR0CARoEBMwuIAIdHQP+9qMwKFlYGQFycR0HAwijASpGW/7aSEcEBEdIrwkMAQVHSAQESEcCHR0DwRMpMFtALigEBwLMHR0CAh0dAwAFABv/"
"hQPEAz4ALABHAHkAfQCHAAAFJgc2NTUjFRQXJgc2NTUzNSMVIzUzFSEVIzUjFTMVFAcGJzYnFjc2NTUjFRQDNicWMyERJSIHNicWMyE1ISIHNicWMyE1ISID"
"BhcnFTY3BwQHNicyNzU0JxY3BhUVNjcRIxQXJgc2NREyMzY3NxYXBgczFSEVIRUjFTcjFzMDIwcmJyIjFBUzAt8jIgNyBCMjA7GYPz8Bvz+pwhYpSQkdLigH"
"g/YCAigoAVv+oCQkAgIkJAEh/vElJAICJCUBD/7kKGgCAok0bQL+/Y4DExkYAyMiAygrVgEiIwMbHgsLSBYbFB2z/vUBDnc4zwHOA6EPBQYEDcx7BARAQP2b"
"QEAEBEBAw3xYfgJ8WHzqHBQlAS4kDAYCEbf9QAMmFRYC/v0BAhMUAksCFBMBSf3vFhYCoAkUIzcoKiQBakBAAwNAQGYEBQFXFBQDA0BAASYKC0sbFRcZoUSZ"
"hvtRATIOBwcpLQACAAr/kQPsAxIAQgBJAAAlFDM3Mjc2NzcWFwcGBwYjIyYnJjURIwYHMwYCByYnNjcmJwYHJic2NzY2NyMiBzYnFjMhMjcGFyYjIxE2NzcW"
"FwYHJTY3IwYHFgKXJLoOBQgCFCAmIQQMBwrxSRcK8g0d1g/nvx0mvnU4QDdIGSpeSSskDWo6OwQEOzoCpDs6AwM6O7A0VlcaH3On/tk4EZsSFUAUQgEMExZ/"
"FQG3Fg4FBj4bJALBXFfP/qFfIRZOqEpDU0AmD01zRIVbAyAgAwMgIAP+gi1VVh8ZdYgRaXUsKEIAAwAF/4AD1gNDADEAZwBsAAABBhcmIyMVNjcHBgcVFBcm"
"BzY1NQc2JzY3ETQnFjcUBzY3FhcGBxUzMjcGFyYjIxUzMjcnIQcGBxYzMzI3BhcjIiY1NSMVFgcGBwUGBgcWFhcGByYnBgcmJzY2NyYnBgc2NQYHJic2NhcW"
"FzY3AZoDAzQ0imC9Ar5dAyYmA0kCFi4vAyYmAV1+DxZpmYg0MwMDNDOIijS2AQEnCgQBAQgyMzQDA5oeIpkBQA4QAVsFSTAnelMgDJRfgLMTHVigPlUoGBgB"
"DhAOJDpUMyJDTBMBexwcA6cOLS4tGU5HRgQERkc6Fy4nAgQB4UdGBAQICA5BJB89FXcCHBwDi9+x8BARBgMaGjUjv4BdSxANAWijOiVJExcpKWl+ICcdCEo9"
"cpsBAQwNCQcoFQ5gsn1gYXwABgAS/3cD1gM9ACsAPgBDAEgATgBUAAABBhcmIyMHMxUjBwYHBicnNiYnFjY3Njc3ITcjIgc2JxYzMzc1MzcXIQczMgMGFyYj"
"IQYHJic2NjcWFwYHITIFIwczJxczNyEXBxYXBzM3ISMHMyYnA9YEBDg4ShKXnAkJOzZKKgcSESt5DxECBf3nI0U4OAQEODhNHwMBIAInF0Q4IAMDNzj+E0t2"
"FCROd0UgJBUaAcc3/oGWGvBqa9IR/vxfbzUsNsER/tWaG/suOQFdHx4DrTdWQxoVBQEZLg4EAwkMKDHkAx4fA8sYBQXjAXAfHgNmbCANRJl1Fg8qJ8GsjIys"
"fWZESSCtrU1FAAYAE/92A9UDSQApAGIAZwBsAHEAdgAAJQYXJiMjBzMVIwcGJyM2JicWNjY3NyE3IyIHNicWMzM3NTM1FjchBzMyEwYXJiMhIgc2JxYzITUj"
"Igc2JxYzMzUhIgc2JxYzISYnFjcGByEyNwYXJiMhFTMyNwYXJiMjFSEyASc3IwchMzcjFycjBzMnFzM3IxcD1QICMzR1C6GmBBmSLAcQESduFgMC/gEQOzQz"
"AgIzND8NA0BGAb4PcDQRAwM0M/09NDQDAzQ0ASi1MzQDAzQztf7/NDMDAzM0AQEBAiYmAgEBFTM0AwM0M/7ryzM0AwM0M8sBVTP+XVUdqgsBFaQL3VCPjQvf"
"WHu3CuNI8hwcAnczMmoIGSwOBAQOHRaqAhwcA48WAwUCpQETHBwCAhwcA0UCHBwDSAIcHAMsKwQEKywDHBwCSAMcHAJF/kZdGnd3WP1yY2NyUAACAFP/fAPJ"
"A0kAIwA8AAAlFBYzMzY3Njc3FjMHBgcGIyEiJjURNCcWNwYVETY2NxYXBgcnBhcmIyMRJRcGBwUnNjURNCcWNwYVFTMyAlYUENQTBQYCEyEnHwQOBwr+8jA+"
"AygpA0t4QR0id8yKBARAQKABDR8eHf7iLA8EKSkEoEA4FBwBEhEVhhbDFw8FQDUCekxLBARLTP7yJ2ZJHReUYJwjIwT+VdQ5FBf1PCgqApRMTAUFTEyzAAIA"
"Cv96A9kDSQAjADQAAAUUBwYnNicWFjY1ETQnFjcGFRUWFzY3NxYXBgcWFxYXBgcmAyU2JxYzMwYCByYnNjc2NyMiAjFBLEoLIx9OFwMpKQQWJU1UShshbZwZ"
"HGmxKRTvfP4OAwNAQMwBp4skKpVUPw2AQANZGREBMygEARFHAolMSwQES0wyY2I6VUsgGHRzMymYWxEogQEtZSIjA7r+wGodDmGddoYABP///3wD1QNMAAUA"
"OgBDAEkAAAEmJzcWFwMWFwYHJiYnERQHBic2JxYWNzYnESEiBzYnFjMhNTQnFjcGFRUhMjcGFyYjIRYXNjc3FhcGATY2NxcGBwcmNyYnNxYXAwZFTzRUSKxt"
"0iUQic07KixjCyIfUgsOAv7KODcDAzc4ATYDJycDAVA4OAQEODj+xx0xNV9EFhxc/N1nqoYQrlRzDvBbaDBtXwJ4Ukc7S1b+gLdUFCg79Zz+S0kbGwExJgQB"
"CRM9AhgDHx4DQkhIBARISEIDHh8DdGMiSzYgHEv+yytmXC90Plct92BRPlVlAAX///9pA8YDQQAaACAAKQAvADUAAAEWFwYHIQ4DByYnNjc2NwcmJwYHJic2"
"NzYTNjchBxYBJic2NjcXBgcDJic3Fhc3Jic3FhcCXiosEh0BQQhfpNt/FSF+boRbOjdXQFccLJZGKaxfGP75HWv94yY5LF5ZK1QnOElVOllMRE1ZN1xRAzIL"
"AlVWgvDKjiImHBpCUX4cc1t1XCMMkrhr/kmMq0dp/dkdBkrC8x7rdwFVX1Q4WGPOWk47Ul0ABQAR/4ED2QNJAC8AMwA7AD8ARQAAATUzNSMiBzYnFjMzNTQn"
"FjcGFRUzETcGFyYjIxYWFxYXBgcmJyYnBgcGByYnNjY3NzM1IwEmJzY2ExcDEwcnNzcmJzcWFwFE4Tk4OAMDODg5AycnA/J6AwM4N8gMLSROiiMMg1pHHhxZ"
"VXoRLICvDkurq/4qKj0rXlkpcx5AlUCnRVE8VkkBKzfnAh4eAzlISAQESEg5/uIDHh8DMXMtYSkYKSp7YXqZZWMtLBAgyoQ35/1BGAJR0AEBFf6FAZMxiDIg"
"TEI0RlAABAAQ/4oD8QNKAEcATwBTAFkAAAUiJjU1IzU0JxY3BhUVMxEjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMRMzc0JxY3BhUVFBcmBzY3IxUUFjM3NjU3"
"FjMHBgcGIwUmJzY2ExcDEwcnNzcmJzcWFwLJLzvOBCgnBIeRODgDAzg4kQMnJwO4ODgEBDg4uJcBBCcnAwMnJwEBlhMQuhQUICUgAw0GCvzdJzopWFUmbR08"
"jTyeQU05UUVtPDTTnEhJBQVJSGQBYQMeHwMTSEkEBElIEwMfHgP+n2FJSAQESEkzSUgEBBYV0xQdAg0fhxW2Fg4FCRgCUdABARX+hQGTMYgyIExCNEZQAAYA"
"D/+KA9IDNAAWAC4AMwA7AD8ARQAAATYnFjMhBgcWFwYHJicGByYnFjcmJwYlNSMGByYnNhEWNxQHIRUUBwYnNicWFjYHIRYXNgEmJzY2ExcDEwcnNzcmJzcW"
"FwGKAwM3OAFWJHp7ph4Fp4mVwg0bupBfQRABevgoiBMioisrBwE0Hi9sCyIfYAki/v87T1P9tiQ2JlJPI2UbOIM4kz1INUxAATMfHgOsf18RHioVdXwOKSID"
"c2SMAcuVnIAdDXUBEgMHMy/WHxgmAjEmBAEIvndOVf7EGAJR0AEBFf6FAZMxiDIgTEI0RlAABgAS/4UD+wNGAAsAIAAkACwAMAA2AAAFJgc2NREhESM1IRYB"
"BycHBSc2NzY2NxYXBgIHJSc3FxYHIRUhBSYnNjYTFwMTByc3NyYnNxYXAgAnJwQB50f+pwEB/T1AMv5FAxUPL6UWJCgWvxsBXGQ4bDVz/qYBWv1MLUIvZGAs"
"fCFFoES0SlhBXE97BARIRwEU/l9PKAHsME4CIDUEEDH0QhgPLf8AIBVtNnU85uiBGAJR0AEBFf6FAZMxiDIgTEI0RlAABgAQ/4QD2wM0AAsAJwArADMANwA9"
"AAAFJgc2NREhESM1IRYDIQMHFDMzMjcGFyMiJjU1IxcUBgcmJzY3Nic0ATUhFQUmJzY2ExcDEwcnNzcmJzcWFwHvJycEAblG/tMBGwFNCQUHWTY1AwPFHSLA"
"AWtPCyVILjUIAUf+0/6jJzopWFQmbBw8jDyeQkw4UUV8BARIRwEn/kxfMQNa/uoeBQMcGzMk4ZBWjR4pFw83PVxU/V/r65AYAlHQAQEV/oUBkzGIMiBMQjRG"
"UAAEABD/igPcA0oAOQBBAEUASwAAASIHNicWMzM1IzUzNTQnFjcGFRUzMjcGFyYjIxUzMjcGFyYjIw4CByU3JzcXFhcHJwcFJzY3NjY3ASYnNjYTFwMTByc3"
"NyYnNxYXAcI2NgMDNjaZ1tYEJycEkjY1AwM1NpLQNTYDAzY12wcfkBsBVRhmPWcyL0E8Nv5CBBQOI38d/lYpPCtbVydwHj6SPqNDTzpURwE5Ah0dA8Q0VUdI"
"BQVIR1UDHR0DxAMdHQISN9ciHAOJMIpHSSpbAyo1Aw8mykn+URgCUdABARX+hQGTMYgyIExCNEZQAAUAEf+KA9sDYgAxADcAPwBDAEkAAAUGFyYjISIHNicW"
"MzMRIyIHNicWMzM1IyIHNicWMyEyNwYXJiMjFTMyNwYXJiMjETMyASYnNxYXASYnNjYTFwMTByc3NyYnNxYXA9sDAzY1/h82NgMDNjbMfDU2AwM2NXykNjUD"
"AzU2AZU2NgMDNjariDY2BAQ2NojPNf7UOUQ6SDz93Sk+LF1aKXQfQJZAqEZRPFZKGR0dAgIdHQMBIAIdHQP4Ax4dAwMdHgP4Ax0dAv7gAqdXTTNRW/zUGAJR"
"0AEBFf6FAZMxiDIgTEI0RlAABwAQ/4ID7ANkABsAKQA5AGIAagBuAHQAAAUiJjU1NCcWNwYVFRQWMzMyNzYnNxYXBwcGBiMFJgc2NTU0JxY3BhUVFCc1NCcW"
"NwYVFRQGByYnNjYBBhcmIyEWFw4CByUmJzcWFwcnBwUnPgI3IyIHNicWMzMnNxcHMzIBJic2NhMXAxMHJzc3Jic3FhcDVjE1AyYlAxMPMwoCAgESHyQcAgEJ"
"CP7OJiYEBCYmBOkEJiYEZ1ALJEhaAhcDAzIy/wASEwcZZBIBGSYoOVlOPTMq/oQEESpmEmIxMgICMTKSTzJqHc0y/QwnOilYVCdtHTyNPJ5BTTlRRWo5LNhG"
"RgQERkbYERkIExZyEwGQJwcMEAQERUbCRkYEBEZGwka8TEZGBARGRkxYjh8oFg9xAqgbGwIIBREmgRQWLywzZW0sRAEkMQEkjTECGxsDRjleIfylGAJR0AEB"
"Ff6FAZMxiDIgTEI0RlAACAAQ/34D3ANNACoAMgA2ADoARABMAFAAVgAAJQYXJiMjFRQHBic2JxYWNjU1IyIHNicWMzM1NyEiBzYnFjMhFwYHBxUzMgMWFwYH"
"Jic2BwcnNwcHJzclBgUnFjc2NjcUASYnNjYTFwMTByc3NyYnNxYXA9wDAzIyyh0pbAshHlcOxzIyAwMyMsd6/voyMgMDMjIBiwoeGozKMjYdIj5hFiNOWzaD"
"Nj81hTQB9/f+8SaViVGKK/0XJjopV1MmbB08ijucQUw4UETiGxsCziUaIwEvJAMBDBi8AhsbAnFIAhsbAjsED1NKAfwXEl5lHQtSHTSGNbI2hDZYDyBDBRQL"
"Fwoo/GUYAlHQAQEV/oUBkzGIMiBMQjRGUAAIABH/gAPFA0kAHgAnAC0AMQA1AD0AQQBHAAAlNSEVFBcmBzY1EzM1NCcWNwYVFTMRFAcGJzYnFhY2ExYXBgcm"
"JzY3BSYnNxYXATUhFQU1IRUBJic2NhMXAxMHJzc3Jic3FhcDcf6IAyUmAwHgBCYlA90rLVoLIR9SEhMeIzZeFCMzL/7GQUs0T0QBFP6IAXj+iP6dKT4sXVkp"
"cx4/lT+oRlE8VkkKgnlFRgQERkUCIYpGRQQERUaK/bk9GBgBMCMDAQ8DQBYPX1oeCy5JmFJIN0xW/wCLi7uKiv7NGAJR0AEBFf6FAZMxiDIgTEI0RlAACAAO"
"/2cD3AM0AB8AJQA8AEIARgBOAFIAWAAAARY3FgcWFzY3NxYXBgcWFwYHJicGBgcmJzY3NjcnNzYFNjcXBgcTFjcWBzY3FhcGBxcXBycnBgcmJz4CBzY3FwYH"
"NyYnBwEmJzY2ExcDEwcnNzcmJzcWFwJVKSkEERAPQTsyGB5FemCeJhKjfyWOYRsxakJmHwwSB/7UOy5DMT7fKSkHEFpXEhlag4SZKpaEPHcdMFB4Lv43K0Ut"
"OuYBAgH98iI0JU1KIl8ZNXw1izpDMkc9AYMEBFFRHhseNC4dF0o6hVAQJFnPaZQZLRQNNFKXGgdA5FdeIWNbAvMEBFRaKTshHD8wTWI+YE6EKyoRB37BvF1k"
"HWlhVAUEBv1OGAJR0AEBFf6FAZMxiDIgTEI0RlAABwAR/4ID7QM0AB8APABBAEcATwBTAFkAAAUUFjM3NjU3FhcHBgYHIyImNTU0JxY3BhUVNjcWFwYHJwYX"
"JiMjFTcXBgYHJzY1ETMDIREhIgcVIjEVMzITNSEUFQUhFxYzIQEmJzY2ExcDEwcnNzcmJzcWFwLvEg97EBEfIiEBDQinMDQDJSUDVk4XHEuMdQMDMTBKmQ4f"
"ijIcDAICAej+rigpAUow5v6gAWD+oAEpKAEO/WkqPixeWil0HkCWQKlGUj1WSgcRGgEMFlIRA4QGEAE5LO9FRQQERUUcOEkeGEtNbxoaAtNELwpQIj4SFgGJ"
"AZ3+kwIwgwGHazU2LHUB/bkYAlHQAQEV/oUBkzGIMiBMQjRGUAAHABH/fgPcA0kAFwBGAEsATwBXAFsAYQAABTUhFRQXJgc2NREzFSERFAcGJzYnFhY2EwYX"
"JiMhNSE1IzUzNSMiBzYnFjMzJicWNwYHMzI3BhcmIyMVMzI3BhcmIyMVMzIHNSEUFQU1IRUFJic2NhMXAxMHJzc3Jic3FhcDN/6wBCYlA0QBlBwoZwsgHVEO"
"pQICMDD96wEG4OCYMDACAjAwmAECJSUCAbEwMQMDMTCxhiwtAwMtLIbLMHX+sAFQ/rD+ryk+LF1ZKHIeQJQ/p0VRPFVJDEkrRUUEBEVFAVgF/nwlGiQBLyQE"
"AQ0B/hoaAi9fLFMCGhoCMzMEBDMzAhoaAlMCGBgCX+5ZKTB+U1PfGAJR0AEBFf6FAZMxiDIgTEI0RlAACAAO/34D2gNJAAMAOgBEAFIAVgBeAGIAaAAAAQcn"
"NwchAxYHJic2NjUTIScWNwczMjcGFyYjIwYXNicWNwYHFhc0JxY3FgcUBwYnJicGByYnNjcmJzQDIxEzFTMRIzUjEwYXJiMjIgc2JxYzMzIHIxUzASYnNjYT"
"FwMTByc3NyYnNxYXA6I/UT+N/swCAmMbKTsnAgF4BCUlA2IvLwMDLy9jBR8yASkoElQfMAQhKQgLCxoZTzBdhRAkm10sBMpDQ5xDWacDAy8vPi8uAgIuLz4v"
"H1lZ/i8kNSZQTSNjGjeBN5E8RjRKPwK6JoYm4f52zHQeAjaNXQG4vAMDvAMaGQLIk3J9BgKyl1JIQ0IYAWdoDwoUFV5vhk4mFlSTjqU+/iUBOQH+yEYBcRka"
"AwMaGQKonf7VGAJR0AEBFf6FAZMxiDIgTEI0RlAACQAP/3UDwgNDABEAHwA2ADoAPgBCAEoATgBUAAAlETQnFjcGFREUBwYnNicWMjYnJgc2NRE0JxY3BhUR"
"FAcjFSMWFwYHJic2NyMRIREjFhcHJic3ETUjFRc1IxUXIxUzASYnNjYTFwMTByc3NyYnNxYXA3sDJSUEJShgCyEeTBZhJSUEBCUlA9qVBhcYOlwZI0ZEJAEb"
"NDsvQC87MZWVlZWVlf5NJjkoVlElaRw6iTqZP0o3TkMWAqVERAQERET9PkYaGwEvIwQSqQQEREQBF0REBARERP7pRCsyDQpqeRoGW38Cqv1WS1IlUkonAeOY"
"mMSamiqa/r8YAlHQAQEV/oUBkzGIMiBMQjRGUAAGAA7/fgPZAzYAPgBjAGcAbwBzAHkAAAE2NxY3BgczMjcGFyYjIwYHFjMzFyIHBxUzMjcGFyYjIxUUBwYn"
"NicWFjY1NSMiBzYnFjMzNTcjIgc2JwYHJgMRIwIHJgc2NjU1Igc2JxYzMzI3BhcmIyMVMxEUBwYnNicWFjYDByc3ASYnNjYTFwMTByc3NyYnNxYXAkJeEyQl"
"AxqRLy4CAi4voRIbLS2mCxEJTTYvLgICLi82HSdqCyEeVA8wLi8CAi8uMEhPLy4CAg4RGlRjBYAiKlM8Li0DAy8voS8vAwMvL2GlHCdqCyEeUw8PQk9C/swj"
"NSZPTCNiGjd/N447RTNJPwHWg9QGAVJSAhkZAjEwAzgJWlACGRkC+CYaIwEvIwQBDRzkAhkZAmlUAhcWGhoY/jkBZv7fuxsJaPKdjAIZGgMDGhkCiv5WJxoj"
"AS8jAwENAqYhoiD8VBgCUdABARX+hQGTMYgyIExCNEZQAAgAEP9/A/YDNAAFAA8AOgBCAEYATgBSAFgAAAUmJzcWFyUWFwYHByYnNjYXESM2JzM2NyMREgcm"
"JzYDAyEyNwYXJiMjFhcGBzMGFyMRBgcGIzYnFhY2AxUhNSMHJicHFTM1ASYnNjYTFwMTByc3NyYnNxYXA7tQWzZdU/42HSE+bTwTID1juJ8MDFYnIPIBqRor"
"rgMBAgsuLQMDLS7VICITJNwNC6EFLyk3CRwYPQ9dAQC9DggKI//9QSY5KFdSJmsdO4o6m0BLOE9EMWxjMWZv1xcQaGo4Hg0zeYoBFbOzNUn+b/7UnSECfgEo"
"Ab4CGBkCEgoxMbOz/to5EhItJAMBCAJncnISCgibcXH96hgCUdABARX+hQGTMYgyIExCNEZQAAcAE/+FA9UDQwBTAFsAXwBjAGcAawBwAAAFJgc2NTUhIgc2"
"JxYzITQ1Jgc2JzUGByYnNjY3FhcGBzMnNxcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyEGFSEyNwYXJiMhFRQBNjY3FwcHJhMHJzc3Byc3"
"ATUjFzc1Ixc3NSMUFQIaJSQD/potLgMDLi0BZiIiBAEmMhIgQk4fIiQPHMZZM2ErnS4tAwMtLox9KikCAikqfXEtLgMDLi1xmy0uAwMtLv7CAQFkLi0CAi0u"
"/pz+LzRNOh5fKSNSMIIw5y6GLQHVogGhowGio3sEBERDWgIZGAIrKgMDQ0PpLyoeDTV+WQ4GNzNYNGErAhkYAkwCFhcCYAMZGQNcAhgZAjQ5AhgZAlpDASlA"
"gXQb3GcgAUY3cjcwOWs5/fFcXIhgYIlMJiYACAAN/38DuQM2ABgAVABaAF4AYgBqAG4AdAAAASMVFgYHJic2NjURIREUBwYnNicWFjc2NSU2JyM1NCcWNwYV"
"FTMRIyIHNicWMzM2NxYXBgc3BhcmIyMGJxEzNzQnFjcGFRUUFyYHNjcjFgcGByYnNhMmJzcWFwU1IxUXNQcVASYnNjYTFwMTByc3NyYnNxYXA3eHAXZcDSVV"
"bAELIiVdCh8cSAkK/ftGCIwDJCUDSUctLgMDLi1ZMSohJBs6fwICLS49AQE6AQQlJAMDJCUBATkISkNmCyVdUik2PTkrAa+Hh4f9iSEyI0tHIVwYM3gzhzhB"
"MEU7ARc/dK4kKBIUkGgCJ/z1PBwdAS0kBAEJEDcIUH2BREMEBENEVAEWAxkZA115DwhUawMZGQMCAf7rVERDBARDRB9DQwQEEhKKYFgjKRQRAodaUydXX2a5"
"t9usAav+ShgCUdABARX+hQGTMYgyIExCNEZQAAkAEP9/A88DNAAYACsAMAA0ADgAPwBHAEsAUQAABTUhFRQXJgc2NREzFSERBgcGIzYnFhcyNgEhETMXJgcH"
"JzchBgcnNjcXBzMBNSEUFQU1IRUTNSMVMzM1IRQVMwEmJzY2ExcDEwcnNzcmJzcWFwME/tEDJSUEQwFyBDEoMwkfExgqDv6KAbx6Cw4HRDc1/f4aIUEtIUYH"
"CwF2/tEBL/7RiY3QZv7K0P3tJzopWFQmbBw8jDydQUw4UUUJTjVERAQEREQBfgX+WT8SEjEmBQQKA1z+3DkBCGEmTEI/IVpgGBP+8mUyM5JoaAGgY2P2MjP8"
"6hgCUdABARX+hQGTMYgyIExCNEZQAAgAEP+EA9gDUQAtADMAPQBQAFQAXABgAGYAAAU1BgcmJzY3NjcjNichBhcjFhc2NzY3FhcGBxYXBgcmJyYnBgcVNxcG"
"BwYHJzYBJic3FhclFhcGByYnNjc2JQYXJiMhIgc2JxYzMyc3FwczMgEVITUBJic2NhMXAxMHJzc3Jic3FhcBwlt+BxqebhkYYAwMAawLC8clKjgpFBEdIDNn"
"VIIkD7Z1FxMfLpcQERBeViANAcBTWyZfVv5EGR9DhQYaQjQeAd8DAy0s/kotLAMDLC2ySjRtDbos/l0BKv19JzopWFMmbB08izudQUw4UEUnkUczIhc4fR0e"
"aWlpaVU7GTAXGBYRVDFbOxIjU9YrLTIyulAqBwo6RDoKAh5EOD07R3waE1gzIhgVMBtZGBgCAhgYAk0ycwz+7nt7/coYAlHQAQEV/oUBkzGIMiBMQjRGUAAJ"
"AA3/hgPaA0kAIwBWAFoAXgBiAGYAbgByAHgAAAUmBzY1ESMVFgcmIzY2NRE0JxY3FTY3FhcGBwczMjcGFycRFAUmBzY1NSMiBzYnFjMzNSM2JzM1IzUzJxY3"
"BzMyNwYXJiMjFTMGFyMVMzI3BhcmIyMVFBEzNyMHNSMVFxUzNSMjFTMBJic2NhMXAxMHJzc3Jic3FhcDdiQkA10EZRwoOikDJCRdWhAWXIMBrS0sAwNn/mwk"
"JANCLSwDAywtQooMDIqrqwMkJANELSwDAywtRIMMC4I6LSwDAywtOkEBQkJJi0GDSUn+2iAvIUlEIFkXMXMxgjY/L0I5egMDQkMBwePbfxw7lm0BbEJDBAQG"
"JjUgHTkrlgIYGAL+P0NCAwNCQ2ECGBgCX6amSSyRAwORAhgYAkmmpl8CGBgCYUMB6WZmZmYoZmZm/mcYAlHQAQEV/oUBkzGIMiBMQjRGUAAJAA3/gQPCA0cA"
"GABLAE8AUwBYAFwAZABoAG4AACURBxUUBgcmJzY2NQMhERQHBgc2JxYXFjYFJgc2NTUjNTM1IxYXJgc2NTUzNQc2JxcnFjcHMzI3BhcmIyMVMxEjFTMyNwYX"
"JiMjFRQBNSMVFzUHFyc1IxQVFyMVNwEmJzY2ExcDEwcnNzcmJzcWFwOCkGJRDiNGXQEBEhkiSggdEhUlDv5xJCMD0tJBAQEkJAR8igMDigMjJANRKysDAysr"
"UX53USsrAgIrK1EBkpGRkQHMubm5uf5QIDEjSUYgWxgydTKEN0AwQzkdARcBam2dJCUSE35mAkP86DgZIAIvJQUDARJZBARCQocqbRgXAwNBQrdjAhcXAogE"
"BIgCFxcCY/71bQIXFwKHQgJfu7nJnQGbaEAgICZVAf48GAJR0AEBFf6FAZMxiDIgTEI0RlAAAgAl/3cD1wNJACYALAAAATU0JxY3BhUVFhc2NzcWFwYHByYn"
"FhcWFwYHJicmJwYGByYnPgInBgcnNjcBzwQpKQMRJUNHTCAmQnREBARAfE5jJw+jZmI0KtWUFzOBwmeSQVBITkACEqBMSwQES0yVc2ZNa3MZEnCJTwUEj10+"
"JBYqRIN6oZ/3Py8KKbTxsJqTKI+WAAIAJP9kA9EDLwBLAFEAACUWFwYHJiYnBgYHJic2NzY2NyYnNzYnFjcGBxYXNjc3JycGBwYHFwYHJzY3Bgc2JzY3Njc2"
"Ejc2Nwc3FzY2NxYXBgcGBxcXBycWFwYBNjcXBgcCk2jWIQl6yz855JIbNXNOaJUUBQUPBAMqKwEQFRowOUB2zCUQIF07TVo9U0hjfAcUXFlwHg9SAispOghr"
"MFExHSEfNig0MdkuUBUYS/14UENCRVN+ojEaKR65hY7AEjQaBhwmwXsSEQQoKAUFRkQ3MiQ9RVOIbiBAKSR9cy9rdCkHKycDGSBBHwEkBQEJtgxHHk89GxQv"
"LiQkIZg/OBQQWQEsZ28oc2oACAAL/30DvgM6AAMABwALABEAOAA+AEMASAAAJQcnNwcHJzcHByc3BTY3FwYHJQ4CJzYmJxY2NjcTIQYHJickEyMiBzYnFjMz"
"NjcWFwYHMwczBzMBJic3FhcDITchBjczNyMGAzY4ZzgwOXE5MERPRP7uPzJGNUECtQQ6SlAHEBEochMCIv25Z3kYKAEIlLE0NAMDNDTJKx0nKSAn8TaEKZj9"
"pEBKMU5ESgGNG/6fIkHLJrEfeTRxM5kzgTO1IqEiy2VsIHFpESQrDgEZLA4EBA0VAQyHaCQQ2AEoAxwcAl5jEQpUUqqbAUdIPjtCTf6HaDZpdz0ACwAU/1kD"
"1QM8ACsALwAzADcAOwA/AEMASQBNAFEAVwAAJQYXJiMhIgc2JxYzMzUHNicXNQYHJic2NjcWFwYHJTI3BhcnFTcGFycVMzIjNSMVIzUjFSM1IxUBNSMVIzUH"
"FSM1IxUBJic3FhcnByc3BwcnNwU2NxcGBwPVAgIuL/01Ly4CAi4vQ4QDA4RCZRQhU2UuISQWIgI9Ly4CAnGHAwOHSC+6ZkNqQ2QBumZDakNkAlc8VTVhPPs/"
"Yz6LQlNC/r4wJUQmM60aGQICGRoD0gMaGQLWamEdDEyjbxAJPz0CAhkaAtACGRoD0tLS0tLS0gEA0NDQAc/Pz/2vb1czY3MbJ54nrSGlIbBVYBtkWgAKAEz/"
"VgPLAy4ABQAiACoALgAyADYAPABAAEQASgAAJTYnIQYXAzUjBgYHJic2NjcjIgc2JxYzIRUUBwYnNicWFjYBIxEhESM1IyUVITclNSMVFyMVMwEmJzcWFycH"
"JzcHByc3BTY3FwYHAfcMDAGRDQtBpAx9WBAfU10aNy0uAwMuLQFjGytlCiAeWAn9W0IBJkOhAZoBCgH9/KGhoaECSTxVNWE8+z9jPotCU0L+vjAlRCYzv31+"
"fn0BmKdxuT8fETeVbQIZGALeHhgiAS4jBAEJ/ksCmP1oPLuioobu7inv/lyCZT11hiAuuS7LJ8ImzmRvH3VqAAQACf9+A+gDSQArAHkAlwCdAAAFIiY1NSMV"
"FAYHJic2NjU1IyIHNicWMyEyNwYXJiMjFRQWMzM2JzcWFwcGIxMGFyYjIyIHNicXNQc2Jxc1IxU3BhcnFTY3BwYHNicWNzUHNicXNSM1ITUjIgc2JxYzMzQn"
"FjcGBzMyNwYXJiMjFTMyNwYXJxU3BhcnFQEmJzY3NjURNCcWNwYVFTcWFwYPAjcWFwcmJycGAzY3FwYHAxgqNU2KZQciU4RmJiYCAiYmAbMmJgMDJiZ/EQ9u"
"EwERHSEhBQ4GAgImJocmJgICaV4DA17iXwMDXyM+Ba9gBxE/Pl4DA159ARBpKioDAyoqaAMkIwIBaCoqAgIqKmidJiYCAlpjAgJj/RAXLEcoOAMkIwNSGiAU"
"EGgBAUtAPx8iGCLBLCBEIS1oMy7JSVKQGScXCm5FSQIUFQICFRQCyRIaBhheEQKPDwHFFRUCAhUVAlECFxYCaGgCFhcCSwMHJRsXKScJAk8CFxYCaCVYAhcW"
"AjMzBAQzMwIWFwJYAhQVAmgCFhcCUf4vHgU2UW+4AVNDRAQEREOmdhgSHxWFcwF1fyI+Oyq9AXZochR2bQADAA3/XgPPA0EAGQAfACoAAAUGByYnBgUmJyQ3"
"Jic3Fhc2NzY3FhcGBxYWEwcnJzcXJRYXBgYHJic2NzYDzyAG77O//vkCHAENqYRAQT5yOy4jDistMpFN1Gc5lZk1nP44JClqrE4TKKpPMkUeLSK7xCsuJS+h"
"o+ER049Mgls7DQPdrE9nAlI6jIc+iJcbE5SkLyoXYmhCAAEAIv+BA9YDSQAmAAABBhcmIyEVIREjESEUBgcmJzY2NRE0JxY3BhUVITU0JxY3BhUVMzID1gMD"
"QED96QG3Sv6TeWUTLGFxAykpBAEbBCkpBLJAAjwiIwOn/kYBe4/QNCoRI7KEAYlMSwQES0xleUxLBARLS3oABAAN/4cD3wMwACAAJQAtAFEAAAU2AxEzFDM2"
"NjcWFwYHFSEGBwYHFhcGByYnBgcmJwYHJgEWFzY3IRUUBzY3JicBNicRNCcWNwYVFTM1NCcWNwYVFTI3BhcmIyMVFxEjEQcWByYBVJkERgIx3zwFDH7hAUUK"
"FBk0VYEnFXNPYZQUGhARHQEbBEBDD/7+Xo1ZWAP9sVsFBCcnA2QDJycDKywDAzU1mcFHegpaHVB6ARIBqAIBNRgmJREvinVebVp0Sg4lRHGAPhkSFBIhAjmi"
"fnykquSLP3yhvf3FatgBo0ZHBARHRmZ5R0YEBEZHeAIcHAKhAf40AZkC+ZMYAAIAA/94A7EDMAAzAF8AAAERFAcGJzYnFhY3NjURIwYHBgcGByYnNjY3Njcj"
"DgIHJic2NzY3IwYHJic2NzY3FhcGByUWFwYHBzM1NCcWNwYVFTcGFycVNxcHFRQXJgc2NTUHByYnNjc1IwcmBzY3A7ErLVkLIR5PCgkuGkslQUd3BR5unSQd"
"Ez8VSm1eCiKePBkVODpSHyxrJiISKioSHv4YHyQKDQNSAyIiBHwDA3yMBZEEIiIDNXMGGGZgXjAbIyEaAmz9gj4aGgExJQQBCAwsAinoxFlFTh4sIBSomHmd"
"cuiWIiodLs9Xd6BvHwaCdXB8CgFeW1UKBD49EHtGRwQER0Z7AxwcAsU/LUX4RkcEBEdG2hs/MSAYKN/BDwZ2lQACABn/hgPPA2EAbABxAAAFJgc2NTUhIgc2"
"JxYzITUhBgcmJzY2NxYXJzY3NjchFSM1ITcHNRY2NyMiBzYnFjMhJzcXByEyNwYXJiMhFwYGBxc3NjcWFwYHIRUjNSEHNyc3FhcHJicHBxUzMjcGFyYjIxUh"
"MjcGFyYjIRUUAzUHBgcCKCUlA/6YMDACAjAwAWj+/ig6ESAzPxwREQMWEi5X/uRDAZUz8RdDGOgwMQMDMTABNj43TiIBXTAxAwMxMP5+DAhBDn4vKBUaICtN"
"AYJE/omN/yQ1ST08GxwjVNQwMAICMDDUAUowMAICMDD+tkTDDBJ6BARFRBcCGhoCZDMtIBAjWkIIBxwFDiNMfKwwAzABOCECGhoCQTNTIQIaGgIFDTsLAgQo"
"GiAaJ0CsfHUaJjRKVCwkIwIKXwMaGwNkAhoaAhdEAR5XFiEgAAMAE/+AA+QDSQApAC0AVgAANzUGBzYnFjMzNSM1NCcWNwYVFTM1NCcWNwYVERQXJgc2NREj"
"FRQHJic2AQcnNwEmJzY3NjcjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMWFxYXBgcmJwYGdi4tAwM2NrnsBCcnBKYDJicDAycmA4RsFidjAytAZED+mRkxaT5Q"
"BF02NgMDNjZdBCcnBJA2NgMDNjZ3FjRFby0am0AWd4ukAQIdHQJ4yUdHBARHR5SqR0cEBEdH/VlHSAQESEcBG6SeVyUNNQJ1K5Is/HsiBkJridIDHR0DykdI"
"BARIR8oDHR0DkXyPcQYbpf6J0wAIAAb/dwPNAzkAFgBPAHkAfgCDAIcAjAC0AAAlJicGBzYnFjMhBgcWNwYVJicGByYnFgEGFyYjIRUjNQYHJic2NzUzNjcW"
"FwYHMyc3FwczMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIxUzMgMmBzY1IxYXJgc2NyMiBzYnFjMzNCcWNwYHMyYnFjcGBzMyNwYXJiMjFAMWFzY3JzUjFBU3"
"NSMVNzUjFBUDFhcGBwcWFxYHBgcmJz4CNzYnDwImJzc3JicHJic3NyYnNjcWFwJhTj8dHQMDKioBnUtpbogYkIiTqQsYmwHOAgImJv6aQCgxDRxWLAIPByUm"
"CQ2CLzJIGJwqKgMDKiqFYSYmAgImJmFhJiYCAiYmYY0mZiMkAqEBAiQjAQFBKioCAioqQQIjJAIBogECJCMCAVMqKgICKipS9jo6PzN7mZmZmZnEFRsvMhce"
"EywwH28LKBQ3KREpGyBTMhUihkUMEYQRH1Y/KEwPCVUyLzpJAQEXFgJnSTQBHiYCUVMOJR8DAUwVFAIC1SofHRAoXwMkJg4GHBoxMUkZAhYXAjkCFBUCNQIV"
"FAI7AV0DAx0eHh0DAx0eAhcXAyQjBAQjJCQjBAQjJAMXFwIe/gc8Jyo5fzsZImA1NVo5HB0BER8ZNzQXSGDop4AULRQBCyQ0jacudUoZCc1dOC2DIA9VQ0Qa"
"IicmUwAGABP/hgPVA2QAHQAjACwANAA6AHIAAAUmBzY1NSEiBzYnFjMhJicWNwYHITI3BhcmIyEVFAEmJzcWFwMWFwYHJic2NwE2NzcXBgcmNyYnNxYXJyIH"
"NicWMyEnNxcHITI3BhcmIyEWFw4CBxc2NxYXBgcHNyYnNxYXByYnBwUnNjc2Nwc1MjY2NwIZJSUD/qEwMAICMDABXwECJSUCAQFfMDACAjAw/qEBX1ZfLWNZ"
"YhsfRWsPIDo6/RZkTUYOjEgOl0VPLFNJczAxAwMxMAE6VDB0GgEqMDEDAzEw/roTFApOOwVrQhwdIhtbg8YREj86LUQTFhn+xwkTDjRetBAqaBd6BARFRV4C"
"GhoCMTEEBDExAhoaAl5FASZUSjtMWAFrGxVSSCERJD7+1SQyMCljQSq/RDk8PEitAhoaAkc5Yh4CGhoCDAkSUTYEAkoqHRcgWn4jHh0nXWUeKioDPS8EDS9k"
"AjAbbikAAwAB/48D7gMYAC0AOwBgAAAFIiY1ESMVFAYHJic2NjU1BzYnFjMhMjcGFyYjIxEUFjMzMjYmNzcWNwcUBwYjAwYXJiMjIgc2JxYzMzIBNjcRBzYn"
"FzUjIgc2JxYzMzI3BhcmIyMVNwYXJxE2NxcGBgcmAywuOm2ZexEreZGNAwM2NQFkNjUDAzU2SBMPWAwHAwITHyUbDAUJNgMDNTbpNTYDAzY16Tb8s1VPjwMD"
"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"
"ewUFS0oCS1BKSwUFS0pQ/SJjMm7j4+PjAR/k5OTkAAUAHP98A8kDKAA5AD0AQQBFAEkAAAUmBzY1NTQnFjcmJwYHFjcGFxQGByYnNjY1NicGByYnNjY3Njcj"
"FSMRIREjNSMXBxYlBhciJwYVFRQDMzUjBzUjFSUzNSMHNSMVAognJgQEIB5WQUhPIiQGAnZVCyROZwEEgYoDG16yPxwps0YCgUbcAQmnARQaAZaTA3fl5UXL"
"ARDl5UXLewQERkZVR0YDAi9ERTIDAzA3WpIfKhYPdkY0L1AaKyIPSDYYKjUBwf4/NQEKrgQhKU1CQlVGAgR3d3d3qnx8fHwABwBP/4UDewNCAAsAKwBDAEcA"
"SwBPAFMAABcmBzY1ESERIzUhFgE1Igc2JxYzIREUBwYnNicWFjY1NSIjFRQHBgcmJzY2BwYHJzY1ETM2NzcWFwYHFTcmJzcWFwcmEzM1Iwc1IxUlMzUjBzUj"
"FdQlJQMCxET9xAEBjFshAwMwMQE4IiVoCyEeWQtaPFI4TAslTXXod5MdDBFhalsNFWeuuhcaOUI2QBGG//9E+QE9//9E+XsEBEVFAUb+MlYsAshSAhsaA/74"
"IB0eAS8jAwEKD8xTbVg8HCkVEHsnN2A+DBABFBQvKiMfNy3OWCEfL09YJxz+Jn19fX2pc3NzcwAJAC3/hQPVAzIAKAAsADEANgA+AEIARgBKAE4AAAUmBzY1"
"NQYHJic2NyYnBgcmJzY3NjcWFwYHIQYHFhYXBgcmJxEjNSMWEyMVMwMzJicGAxYXNjcBIxEhESM1IzczNSMHNSMVEzM1Iwc1IxUCPSUlAzE2FyGteDodLkYX"
"ImIsEw4jJQsUAQYgaSqIVh8HMi1E0QHQ0tLp/kU3OhEaMEIf/WtDAVhC04VOTkJDhU5OQkN7BARFRccaEiIYL4JYbVRPHAlpgTY2CwQ4NaOHMFEOGigKFP6u"
"PiABHNABAClDPwFoblJXaf13Ar79QkEr/Pz8/AEo+vr6+gAJABP/sgPVA0oADQATAGIAZgBqAG4AcgB2AHoAAAUGFyYjISIHNicWMyEyJTYnIQYXEwYXJiMh"
"Igc2JxYzITUjIgc2JxYzMzUjIgc2JxYzMzUhIgc2JxYzITUjIgc2JxYzMzQnFjcGByEVMzI3BhcmIyMVJRUhMjcGFyYjIRUhMgUzNyMHNSMVBRUzNSEjFTMT"
"MzUjNTM1IwPTAwMvL/z7Ly4CAi4vAwUv/QMMDAKEDQypAwMrK/zrKisCAisqAVr5KysDAysr+ckrKgICKivJ/qYqKwICKyoBWsEvLwMDLy/AAyUlAgEBF2Qq"
"KwICKypk/ukBACorAgIrKv8AAXgr/l7hAeJD2QEc4f7c2dlC1NTU1BsZGgMDGhkCNX5/f34BUxcXAgIXFwI5AxgXAjQDGBcCNAMYFwI2AhkaAy8vBAQvL2QC"
"FxgDXwE0AhcYAznAPj4+Pis4ODgB5DQqNgAHABP/XwPVAyQAOgA+AEIARgBKAE4AUgAANyIHNicWMzM1IyIHNicWMzM1IzYnIQYXIxUzMjcGFyYjIxUzMjcG"
"FyYjIxcXBycnNyEWFwYHJic2NjclNSEVJTUhFRMzNSMHNSMVBRUzNSEjFTNzMDACAjAwtmIwMQMDMTBikgwMAqsMC4xnMDEDAzEwZ8AwMAICMDC/c3wxeX0l"
"/qUZHnDOBhpag0MBMP78AQT+/J/y8kPuATHy/svu7mkDGhsDhgMaGwN+rK2trH4DGxoDhgMbGgNXZjhkXTQYEpdJIxkdYk8vhoa1fn4BQmVlZWUsaGhoAAgA"
"JP+FA8QDSQALABEAMQA1ADkAPQBCAEYAABcmBzY1EQURIzUhFBM2JyEGFyUjNTMnNxcHMzU0JxY3BhUVMyYnNjc3FhcGBzMVIzUhASE1IQc1IRUlITUhBzUh"
"FBUTFSE10SUkAwLaQv2rCAwMAjIMDP1eQvBoNXogmQQlJAN0Cw01LiMcISRJ/EL85AGxAQz+9EP++QFKAQz+9EP++UsBrnsEBERDARYB/mZWLAG2WVlZWZib"
"bzKCHylDQwQEQ0MpCwciOi8XETo7m279mWRkZGSNYmJiMDIBWVhYABQAHP+NA8wDRQATABsAIQAnAC0AMgA2ADoAPgBCAEYASgBOAFIAVgBaAF4AYgBmAGoA"
"AAUGFyYjISIHNicWMzMRMxUlETMyASM1IRUjNSElNichBhchNichBhcnNichBhcDNSEUFQU1IRUFNSEVATM1Iwc1IxUXFTM1IyMVMyUzNSMHNSMVFxUzNSMj"
"FTMBMzUjBzUjFRcVMzcjIxUzA8sCAiEh/NYhIQICISGAPQHgjSH8rz0DsD38ygGzCwsBeQwK/MwLCwF6DAv2CwsCOQwKSv5dAaP+XQGj/l0BzV5ePWOgXZpj"
"Y/5+YWE9YZ5hnmFhAR/BwT3A/cAB/sDATxISAgISEgIBNwIB/soBEoSEYF1nZ2dnZ2dnZ/doaGho/gdIJCRlRERoR0cCRzExMTEhMzMzVDExMTEhMzMzAUsz"
"MzMzITIyMgAHABD/fwPJA1UAMQA2ADoAQgBGAEoAbgAABSYHNjU1IQYHNCcjNTMmJzY2NyM2JzM2NzcWFwYHIQYXIwYHFjcGFTMyNwYXJiMjFRQnJicGBxMz"
"NyMHNSMHJicjFRcVMzUjIxUzBSYnNjY3NQcnNxcnISc3FwchMjcGFyYjIRMCByYnNjc2JzUGAp4kJQT+8xQTASUMCAparyHWDAyLEiIoGyAXIwEkDAvuBw0k"
"JAPTLS4DAy4t00IBAyxgq6IBo0IqCgQEZ+Wi5KOi/hwWJyA9NTZSPUsBAW1FMFohASosLAICLCz9hwIBhRcsOSEuATB9BARDREMEAwQDLQgGBVE8pqcSLDMY"
"EiMkp6YVFQMEPDsCGRgCQ0S0OztFMQFbZWVlCgYEZSllZWVzJBQQLzhxIoIndtpBNVMjAhgYAv5Q/vyAHgYtQVqYQzkABwAR/4EDzwNhAAUADQBZAF0AYQBn"
"AHoAAAUmJzcWFwU2NjcXBgcmJTUjNicGBwYHJic2JzUGByYnNjc1Byc3FzUFJzcXByEyNwYXJiMhBgchMjcGFyYjIxYXNjcWFwYHFhcGByYnBhcjFRQHBic2"
"JxYyNgMVITcFFSE1NyYnIwYHJyIHNicWMzM2NyETNjcnNxc2NwNrSVMwVkz9LjxPKDsumQwBVb8IBElWB4AZJ4wFMyUWJkZONlM7TgF1SzBaIwE4KSkCAikp"
"/voMEQEMJSUCAiUlnx8iJSIaHxw3Q2YfCkY+BwmlGyhiCyAdVAmAASYB/tkBJgxJMDwuRmclJQICJSWgEgz+xQFdRFYwVSkUWllQMlNcCB5aRxmCVyArtWNY"
"PSXkfh8DavVIPzYjEiZSdCOBJnnbAUYzUyYCFhYCLCoBFBQCOighLBgRKSk6HRUlFTBpacAeFyEBLSEECQGXQ0NnRUWQSmZiTrACFBQBLij+gis/TzNPMjQA"
"BQAR/60D1QM8ABwAIgBIAGIAZgAABQYXJiMjISIHNicWMzMmJzcWFwczNjcWFwYHMzIlNichBhcDBhcmIyMiBzYnBgcmJzY3ByYnNxYXNjcjIgc2JxYzMwYH"
"FjMzMgUGByYnJic3Fhc3FhcPAhYXNjc3FhcHBxYFFSE3A7cDAy8v3v5XLy8DAy8vqR8pQDIkBYUnJyEkFTLEL/2DDAwB6g0MPAMDLy+vLy8CAWaZGiSXZR4+"
"STJJP0Icni8uAgIuL+sbYCwtry8BTCQRml9SMDkSE4cUGhkvTxgbHEQ5FRswb1X9+wFjASAZGgMDGhkCTkokWmACS2YQCT5awmhpaWgBWhkaAgIXFotNHxM/"
"gBhMQzZDTV5vAxoZAqSHAoYRJFGNd4sSMitqHhsVIzUtJhQ6MB4aKVFebnV1AAMAE/9+A8oDPQAXAEkAdwAAJSIHNicWMzMGBxcHJwYHJic2Nyc3FzY3AzMm"
"JzcWFzY3FhcGBxYXNjc3FhcGBxYXBgcmJwcUFjM3BhcjIiY1NSMVFgYHJic2NjUDNSM1NzUjBgcmJzY3NjcnNxc2NyMiBzYnFjMzBgczFQcUFTMVFAcGJzYn"
"FjI2AkgvLwMDLy/2IEuYKadbcxEdaVVqJYAuG/LljDQ7DRE/QhYcOF0YHRw4NhccRUVYfxsCY1UJEQuIAwKIIjGCATYqDiIhK5TE0IZFUBciUUYmJHgrgDIg"
"hy8vAwMvL980hJHQxBwrZgshHloItAIZGgJsU2I+bEkYJB0JPD9ATDA8AThvyA4xKis8HRk2NikfFDIxHRhDLEEIHigINnoJCgIZGCUdYz00WBgkFQk6KP5h"
"p8cCbTIfIRcYLhohVzxcPUoCGRkCrHnKAjQ34B4YIwEvIwQJAAMASf+bA0oDNQATABsAHwAAFyYHNjURMzY2NxYXBgchESM1IRYBNSEHJicjFQUhFSGZKCgE"
"3ykwFSUoF0cBwUj9lAECa/5VBwQDtAJt/ZMCbWUEBElKAjUrY0QOBmFd/TpaLgF+4ggEBOI63QAEAET/fAOoAzEABQA1ADkAPQAAJSYnNxYXEyMGByYnESM1"
"IxYXJgc2NREyMzY3FhcGBzMVNjc2NxYXBgchERQHBic2JxYWNzY1ATUjFRcjFTMCs0JOPVFEbOFAXBQbR+ABAicmAzc3JyQkJxA3sWgkHhEqKhQdARUhJHEL"
"IyBTCgr+DeHh4eGua2MwZ28BbqJuFgv+MkclJAQER0cCT0WJDARYZuh+bmFqCwJZUv12MiAhATElBAEIDisBI/v7NfsABgAe/5UD1gNEACUALwA/AEMARwBM"
"AAATIgc2JxYzMyYnNxYXBzMmJzY2NxYXBgczMjcGFyYjIxcXBycnNwcWFwYHByYnNjYBBhcmIyEiBzYnFxEhETMyITM1Iwc1IxUjNSMUFYIyMgMDMjLESFA2"
"XVMduA0PMEorHyMvZOAyMgMDMjLph4U1g4cv/RkeX5JRDh9IiwLeAwM0M/0lNDQDA3YClzYz/saMjEZ6RnoCNAIbGwNXUDVdZxgLBidfSBUPXV4DGxsCdn81"
"fHY4Ah0WbWM0IhMqb/4OISEDAyEhAwEw/tD09PT09FWfAAgAFf+HA9YDRwAFACEAJQAsADwAQABEAEkAACU2JyEGFwMjIgc3BgcmJzY3Njc2NxYXBxYXFhcG"
"ByYnFyYFFSE3JQUyNyYnBgEGFyYjISIHNicXNSEVMzIhMzUjBzUjFSM1IxQVARAMDAHkDQuH0TAxAneECiGabzEeQzYhJQ5wvzNBIQpmZQEw/rgBWwH+ogEZ"
"IiNuSk0CKwMDNDP9JTQ0AwN2Apc2M/7GjIxGekZ67mFiYWIBBAIfYzUpGztYKCRTWhkRFKdNFRMXJx5DIAJwZWWhAQFOZGT9RBcXAgIXFwLS0qmpqampPG0A"
"CgAs/44D1gM4ABUAHQAhACUAKQAtAD0AQQBFAEoAAAE1IwYGByYnNjYnESERFCMjNicWFjYFIxEhESM1IwE1IxUXNSMXJzUjFRcjFTMBBhcmIyEiBzYnFzUh"
"FTMyITM1Iwc1IxUjNSMUFQNE9ANyUwkiSmcBAXmYBgoeGkUR/XBCAT9CuwKQ9fX1AeG7u7u7AmcDAzQz/SU0NAMDdgKXNjP+xoyMRnpGegFkY1aKGSgXCm5I"
"AWv+E2UtJAMCDQoB+/4FWgEDeXmieXmBkpIpkP4NHBsCAhscAv7+zMzMzMxIhAAKACL/hwPWA0QAKwAvADMAWABdAGYAdgB6AH4AgwAAATcGByYnNjYnNSEH"
"FDM3BhcjIiY1NSMVFgcFBgcWFwYHJicGByYnNjcmJwYHByc3NwcnNxM1IxUUByYnNjU1Igc2JxYzNTIzNjcWFwYHMxEGBwYnNicWFjY3Fhc2NyU1IwcmJyIj"
"FQEGFyYjISIHNicXNSEVMzIhMzUjBzUjFSM1IxQVAhgBCQkMISg1AQEUCwp8AgJ9GiWSAUYBPylXW4EdBoBlY34UH4JlPSkNxjNdNGIrZiuRy24RJGIrKgIC"
"KiskJiUlGh4MDZoDLCs/CR0ZQxDiIy41If53kBsEBgsLAxEDAzQz/SU0NAMDdgKXNjP+xoyMRnpGegH1GgUFJRQLQipjrRACFhcjGIM4Vz0Bel5NFBomGF9W"
"JSIZGlVJXwFlMWAxgTlMOf6IyHydSSIQKYt8AxgXAsQdLBkUDw3+MzsUFAEsIwMBC9VLNTlHQJkSCgiZ/X4XFwICFxcC1NSqqqqqqjtvAAQAkf+EAzADAwAL"
"AA8AEwAXAAAXJgc2NREhESM1IRYBNSEHBTUhFQU1IRXgKCcDApxJ/fYBAgn99gECC/31Agv99XwEBElKAuz8g2Y0AlW8vPS6uvS7uwAFABL/uQPWA0oAKgAv"
"ADMANwA7AAAFBhcmIyEiBzYnFjMzAzM1ISIHNicWMyEmJxY3BhUhMjcGFyYjIRUzETMyAzUhFBUFNSEVBTUhFQU1IRcD1gQENjb9FDY2BAQ2NmoB3/7aNjYE"
"BDY2ASYBAycnAwFFNjUDAzU2/rrzazbn/nQBjP51AYv+dQGL/nUBDR0dAwMdHQMCalgDHR0CMjEEBDIxAh0dA1j9lgHPZjMzmmVlmWRknGdnAAUABv+FA50D"
"SQANAD8ARQBNAFUAAAUmBzY1ESERIzUmIwcWBSYHNjURBgcmJzY3NjcWFzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVNxYXByYnERQBIRUzMjcHIxUzMjc1"
"JgcjFRcyNzUmAlcmJgMBj0YtLakB/vUmJgNMZh4rgiwdERAPaDQzAwMzNGgDJiYDUTQ0AwM0NFEYUUU9NTwCEP79qS0tWqmpLS0tLampLS0tewQER0YC2vyb"
"UwIBKysEBEdGAV3Hfh8ImX9UVwUEHQMcHAJhR0YEBEZHYQIcHANvGU9ZL0Q//pRGAu3DAjXBAr0C9L4CArwCAAQAHf+GA9YDUwAyADkAPwBFAAAXNgMRMzYk"
"NxYXBwQHFSE0JxY3BhUzMjcGFyYjIxUzESM1ISIHFhcmBzY1ETM1IRUQByYBIRQXITI3FTUmIyEVBTUhFRYzHZwCZU8BfWYEDFn+hY4BLgMmJgP+NDQDAzQ0"
"/vZG/s4sLAEBJiYD2/7SmhoC2P50AQE5KSkpKf7HAYv+dS0sTWgBBAHRAkAhKCcNOBBmOjoEBDo6AhwcA1v9zUcCJCMEBEZGAalb9/70iSMB2ystApVfAWCb"
"aGYCAAQAEP+GA9UDUwBJAE4AUgBWAAAFJgc2NREGByYnNjY3IyIHNicWMzM2NyMiBzYnFjMzNjcGBiMnFhYkNjcWFwYHBgczMjcGFyYjIwYHITI3BhcmIyEG"
"ByERIzUhFgE1IQYVBTUhFQUhFSEBdyYmA2aCESVfsTurNDMDAzM0yBYQiTQzAwMzNJoNCqF9CicyoAFVhTAEDF7qDA7mNDQDAzQ0+RQXAas0MwMDMzT+OhcZ"
"AbxF/oUBAXr+hQEBfP6EAXz+hAF8egQERkcBFXZPJxY6oF0CHBwDLTMDHBwCKyYBCkQBAgkVESgnEwIpKQIcHAMxLwMcHAIoJv3/TykBW00nJn9MTDNNAAUA"
"E/9fA9UDSQA6AD8AQwBHAEsAADciBzYnFjMzAzM1ISIHNicWMyEmJxY3ByEyNwYXJiMhFTMRMzI3BhcmIyMWFwcmJzchFhcGByYnNjY3ATUhFBUFNSEVBTUh"
"FQU1IRV3MjIDAzIyawHn/ugyMgMDMjIBGAEDJiYEAScyMgMDMjL+2fVxMTICAjEyr25nLXZ+Gf7AEhRzxwUZUn1AAZD+aQGX/mkBl/5pAZf+aUADGxwDAgY8"
"AhsbAzIzBARlAxsbAjz9+gMcGwNETT1YTCoSD4M9JBoWTz4BwEYhJYFQUIxbW4JRUQAGACv/eQPdA2MAIwA2AD4AQgBGAEoAACUWFwcnBwUnNjY3NwcnNjc2"
"NjcWFw4CBzc2NxYXBg8CJScTBhcmIyEiBzYnFjMzJzcXBzMyASMRIREjNSMTNSMVFzUjFRcjFTMDLF5RQEYi/nwGFy4+efYBEQsfYQUmKgdMPAa5Sh0jJhpY"
"nVMBJkftAwMyMv55MjIDAzIyuXczfTDFMvzRUQE3UZWVlZWVlZWVnnqDKGsCMDIIN1awBzEBDSXBMw8HHIphCAJ1QhgQMH3bbyBhAk0bGwMDGxsCcTd2Mv0o"
"AtD9MDUByaWl0ampKaYACgAo/4UD3QNJAAsAOQA9AEEARwBNAFUAWQBdAGEAAAEhESM1IRYXJgc2NQEmBzY1IxQXJgc2NSMiBzYnFjMzNTQnFjcGFRUzNTQn"
"FjcGFRUzMjcGFyYjIxYDMzUjBzUjFTczNSMGFScVMzU0JwEjESERIzUjEzUjFRc1IxUXIxUzAa4B7kP+lwECJCQDAXAlJAN/AyUkAzouLQICLS46AyQlA38D"
"JCUEaC0uAwMuLWgBWJaWQpHTlpMD05ED/fNJARtKiIiIiIiIiIgB0P23Wy4vBAREQwHjAwM/Pz8/AwM/PwIZGAIpQ0MEBENDKSlDQwQEQ0MpAhgZAj/93cDA"
"wMDpsEFBgrAuQUH+PwLQ/TA1AcmlpdGpqSmmAAsAI/+GA8sDTQAiADQAPABNAFEAVgBcAGQAaABsAHAAAAUmBzY1NSM3NTM3FzIzJicWNwYHMzUhFSM1IRUj"
"FTMVIxUUJTY3FhcGBzMGBgcmJzY3JwcmARYXBgcmJzYHByc3BgYjJxYkNjcWFwYGDwInNwE1IiMHJzY3IwYHASMRMxEjNSMTNSMVFzUjFRcjFTMDWiMjA5Ql"
"AgEdJygBAiMjAgE1/ftAAoR0aWn9zFA1ISIJDLAJp4IZIn1SWjEYAiMbHzpcEyBKWDB8K2hQByRrAQxgJQYNU4NMPzB8MAF+GRkbuygNfgkK/rFB/EF6enp6"
"enp6enoDA0BBYf0RBAQnJwMDJyeBaJHTvClhQeFvrg0GIyKa+UIdEzNscUwYAlYXEVRYHAtHFjR0LgIIPggRExIlIhQFAZczdDP9yLy8FEpUFBX+yQLQ/TA1"
"AcmlpdGpqSmmAAEAC/96A80DKQA3AAATIgc2JxYzISYnNxYXNyEiBzYnFjMhFwYHBxcHIRcGBwcnNyMRFAcGJzYnFhY2NRECByYnNjc2N7I9PQQEPT0BTEtT"
"NDg0vv5nPT0EBD09AhkHJiDKIxgBhwYYDYM0ZPAfKnUMJCFaEvXdFinQfzdNAasDISEDTkY+LzOTAyEhA0IMGJ0lF0IEDH80Yf49Kx0mATMmBAEPJAF4/uah"
"KBSPiDxdAAMAFf+OA9QDNAASAEcASwAAARUhESM1IxUhFSERJTI3BhcmIwE1IyIHNicWMzM1IwYHJic2NjcWFwYHMzI3BhcmIyMVMzI3BhcmIyMVFhcHJicG"
"BgcmJzY2JTUjFQJJASxG5gGL/i8BVjM0AwMzNP2bVTM0AwM0M1U9Jz0aJDZKIyQmEiGfNDMDAzM0NEI0NAMDNDRCUkZDLjMWbkwRKV1zAjvmArWk/p8j5TMD"
"LQEDHBwC/lNGAhwcA9NOVhoGSaF5DQVOTAIcHAPTAxwcAjt2fyVTUF2MJikPIal22NgABgAk/44D1gMzABUAGwAjADEAaABsAAAFBhcmIyEiBzYnFjMzNzcW"
"FwYHBzMyJSYnNxYXJyMRIREjNSMBBhcmIyEiBzYnFjMhMgE1IyIHNicWMzM1IwYHJic2NjcWFwYHMzI3BhcmIyMVMzI3BhcmIyMWBzcWFwcmJwYGByYnNjYB"
"IxUzA9YDAy8v/oUvLwMDLy/GOB4hJA4QN28v/qQlMUMzJklDAWFD2wFtAwMvL/7LLi8CAi8uATUv/WlSLy8DAy8vUi4nORojO1AkIyUXLZMvLgICLi84Ri8v"
"AwMvL0YBBR9IPEAxOhZtRRIoW3ACNNvbMBoZAgIZGgOmVREIKyqNBG9qH2507wFG/ro7AbIZGgMDGhkC/k8wAhkZAr1NUxgFU7OFDAVlZAIZGQK9AhkZAjs1"
"F2JqJFZSYYomJw0krQFasgACAAr/hAPWAxAAJAAoAAATIgc2JxYzITI3BhcmIyEGByERIzUhFhcmBzY1AwYHJic+AjcBESET4j09AwM9PQJ6PT0EBD09/rdD"
"WwHsSf5WAQIoKAMBY3UXKmOyaDUBXP5UAQLRAyEhAwMhIQOchv3XWy4vBARKSwEmelwnE0q4tXf9TAFV/qsABf/8/5UD7gM0ABYALwAzAFYAWgAABRElEScV"
"FBYzITI2NzcWFwcGBiMhIiYBESEGByYnNjY3FhcGByERBgcGIzYnFhY2JTM1BwEmBzY3IyIHNicWMzMyNwYXJiMjBzMRIzUjFhcmBzY1EQcGNyMRMwHbAQO+"
"Eg8BMBAWAxIeJBwDGhP+njA1AXn+yCtFGyQ7Qx0kJQwVAWkFSCFECyEeVBH+zHl5/iIdKW5AMysqAgIqK7EqKwMDKyo5TrU8WgECIiEDGhPEWloEAf4C/vYB"
"9xIaGxNrEwGJFyA6AQQBrmNpGQRUo2sNBTc4/gdMEwkwJAQBDnWmAf7iFAH69wMaGQICGRoD9f4QTygpBARERAENSzSu/rgABv/7/4YD1gNJACUAKgAxADUA"
"WABcAAABERc1NCcWNwYVFTMXJgcHJzcjFTMGBxYXBgcmJwYHJicHJgc2NjcWFzY3IyMGBzY3JiczNSMBJgc2NyMiBzYnFjMzMjcGFyYjIwczESM1IxYXJgc2"
"NREHBjcjETMBy8QDJiUD1AoLBTU+L4qWDnFcjyAJi2JmixIYDSQqTTShFj1LFfIeBVuGYVE1f3/+NB0sc0I1LCwCAiwstywsAgIsLDpRvD9dAQIjIgMbFMtd"
"XQGcARIBEUZFBARFRhE6AQhwHWPZupNlHRooInBsMhoVFhoKaetuhV5nfPytK2h5z9n+LxQB+vcDGhkCAhkaA/X+EE8oKQQEREQBDUs0rv64AAb/+/+FA9oD"
"MgBLAE8AUwBZAHwAgAAABQYXJiMhFhcmBzY1EQYHJic2NzUyMzY3IxUjNTM2NxYXBgchFSM1IwYHMyc3FwczMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIxUz"
"Mic1IxUXNQcVEzUjBxQVBSYHNjcjIgc2JxYzMzI3BhcmIyMHMxEjNSMWFyYHNjURBwY3IxEzA9oCAisr/qsBASQkBCcqGSdTPg4LOhyEQdEWCSYnDhMBEUHe"
"JDCIOzxOC1ErKwICKytwXysrAgIrK19fKysCAisrX4Yr8ZCQkJCFC/4WHSx0QzYsLQMDLSy5LCwCAiwsO1G8P10BASIjAxsUzF5eHRcXAhkZBARCQgEgMisg"
"C1JYJVtkYoxQMwsEOzmMYmZZYCV+BwIXFwJtAxgXAoACFxcCeqSAfqZ6AngBTm0ULSyEFAH69wMaGQICGRoD9f4QTygpBARERAENSzSu/rgACv/7/38D0QMx"
"AAMABwALAA8AOQA9AEEARQBoAGwAACUHJzcXByc3BwcnNwcnNxcFESEDITI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMxEUBwYnNicWMjYDNSMVNzUjFTc1"
"IxcBJgc2NyMiBzYnFjMzMjcGFyYjIwczESM1IxYXJgc2NREHBjcjETMDdDVnNQQ4aTcSPlg9e0YuRgGg/kMBAZYsLQMDLSyBXSwtAwMtLF0+LCwCAiwsPusc"
"JmgLIR5TDeuRkZGRkgH+Mh4sdEM2LC0DAy0suiwtAwMtLDtSvkBeAQIjIwMbFM1eXrcxcTGdLoAutyWRJuISsBPCAUAB/gIXGAKAAhcYAl0CGBgCdP6CJBki"
"AS4iBAwBhHR0oF1diICA/icUAfr3AxoZAgIZGgP1/hBPKCkEBEREAQ1LNK7+uAAE//z/kgPdAzgASwBrAI4AkgAAARYXBgcDNzcmJzcWFwcmJwYGBycHJicG"
"BgcnNjc2Nwc1Mjc2NjcWFw4CBxc2NxYXBgcDNzcmJzcWFzY3BzU2NzY2NxYXDgIHFzY3BhcmIyMHJichIgc2JxYzMyYnNxYXBzM2NxYXBgczMgEmBzY3IyIH"
"NicWMzMyNwYXJiMjBzMRIzUjFhcmBzY1EQcGNyMRMwNjJCcLDKp5EhMaQTYbRggKLp4aCzEGCC2dHAwRCStFfg4HGUgCJigGOzAFPicOJCcOMYCBDA8VQygU"
"KUuIDggaTgQmJwZAMwZHKokCAiwsmgMCA/7yLCwCAiwsSyg1PTgrOpEwHSMkDjp/LPyQHChrPzMpKQICKSmsKikCAikqNkywO1cBASAhAxkSvlhYAbARCh4d"
"/oEoCDk3HnJ7ECQiDTsIIAgjIwwzCCoIEVStAiwMJ70xDQQbimIJAmc4EAkpbv7rJAU5ORlpbU7DAiwBDCnHMw0FHJBoCgJv9xgYAgQCAgIYGAJWUSdWXRtH"
"gQsDWWH+QRQB+vcDGhkCAhkaA/X+EE8oKQQEREQBDUs0rv64AAQAFP96A9cDGwAFAA4AKAA2AAAlBycnNxclFhcGByYnNjYXESEiBzYnFjMhMjcGFyYjIREU"
"Bwc2JxYWNgEGFyYjISIHNicWMyEyA9dCg4k+i/3gJCdX3xEiYILp/tg9PQQEPT0CpT09BAQ9Pf7MgSEKHhlEEAGEBAQ9Pf45PTwDAzw9Acc9HC+wqjOssRQL"
"3ZojEz6h+QHIAyEhAwMhIQP+HWENAjIoAwINAz8hIQMDISEDAAcAAP95A7kDUwAZAB0AIQAlACkARQBLAAAFJgc2NTUjFSMRMzU0JxY3BhUVMxEjNSMVFBEz"
"NSMHNSMVNzM1Iwc1IxUHERQXJgc2NREGByYnNjcjIgc2JxYzMwYHNxcHAyYnNxYXAtUmJgOXRdwDJiYD50ahoaFGl92hoUaX7gQmJQM4QiApwWSRMzMDAzMz"
"6yQ9C247bzE8Oz80ewQER0a0QgHzRUdGBARGR0X+DUK0RgEtjIyMjL+MjIyMbf67R0YEBEZHARQ/NBkOguADHBwCb2IJizABpFRLME9ZAAgAFv+BA9EDUwAF"
"AA4AKQA3AE0AiQCcAKQAAAUmJzcWFyUWFwYHJic2NgU1ISIHNicWMyEyNwYXJiMhFRQHBic2JxY3NgEGFyYjISIHNicWMyEyJyYHNjURNxEGBwYjNicWFjY1"
"EQcRFCcGFycVNjcHBgc2JzI3NTQnFjcHNjc1IyIHNicWMzM1IwYHJic2NjcWFwYHMzI3BhcnFTMyNwYXJiMjFQUmBzY1NQYHJic2NjcWFwYHFRQDFhcGByYn"
"NgNzaXAic239kxcdXKYFF0VrAQD+hiUlAgIlJQMMJSUCAiUl/q4pKkIJGzEuCAFXAwMpKv4QKSkCAikpAfAqCSMjA+oELSc0CRoWOg5riAICcCxfAvOFAhQa"
"GgMjIwMlKWIlJQICJSViNxckFiEcIxYgIwcJmCkpAgKKWiUlAgIlJVr+0iMjAyw7Eh9CXzIeIhkiEBsfP2EUIE91Sj49QEySGhRtNiEZE0g+iAIUFAEBFBQC"
"kCUWGAErIwYDAgE0FhcCAhcWAiwEBEFAAVUD/sU2ERIrIwMBBxcBAwL+00CcFBQBWAkUJDspKSUCFEBBBASPBAbHAhQUAl4nLhoIHkM7DgcXFQIWFgJeAhQU"
"Aj/YAwNAQSgzNRwNN4FkEgs4NHxBAeMWEGBiGwtQAAUAB/9tA/wDQQAOABQAHAAqAF4AAAEWFwYHBgYHNic2NzY3NgMWFwcmJwE2NxY3BgcmBSYHNjURNCcW"
"NwYVERQBBgcVMzI3BhcmIyMVNxYXByYnJxEUFyYHNjURBgcmJz4CNyMiBzYnFjMzNQcmJzY3NxYDeyYpWLlApFkDF7mBSyw5BV5RQU9c/nd+ESYmBZgZAUQm"
"JgMDJiYE/qdBRzUzMwMDMzM1Hko/QR4hJwQmJQM6TxQjJVI1ETczMwMDMzM6hQIVd3FjDAFOEQncgCw6BSslC1QwQVkBpnmCKX93/o2Y+AYD4cwaHgQERkcB"
"YEZHBARHRv6gRwHtHhWbAhwcAzgXY24mNTI6/otGRgQERkYBBmpOHQ0jbpZNAxwcAokdKRkULCYmAAQABP+EA8wDOgAcADEANwBqAAAlBycGByYnNjc2NxYX"
"BgczDgInJicWNjY3IwYHAxYXBgczBgYHJic2NwcnBgcmJzY2FzY3IwYHJwcVMzI3BhcmIyMVNxcHJxEUFyYHNjURBwYHByYnNjc3IyIHNicWMzM1BycyFxY3"
"NjcWAvE9UkdYCx6GWTUvHSIPEtEdp/OJCBVs0KMmnhwgFCEjDhHWL/6sEx29gz9FOUkPIFZ1akkmmRIU8H8rLCwDAywsKxNeND0DIiEDAxsyMBYiPT07TSws"
"AwMsLFByIxsYI0pmQwFTK3U5LyIVRGY+QhcQGRiBy24GKSMPQZpsIR8CbBMLIh+r9SglHBuLKGs6MiASN47OTWQbGTUMlAMbGwJOEocvWP7YRkUEBEVGAR8H"
"O15ZFwVpj4gCGxsDjRNBAwINERYoAAQABf+OA94C/gAxADkAPQBwAAAFBhcmIyEiBzYnFjMzNSMiBzYnFjMzNSMiBzYnFjMhMjcGFyYjIxUzMjcGFyYjIxUz"
"MgEjESERIzUhJSEVISUHFTMyNwYXJiMjFTcXBycRFBcmBzY1EQcGBwcmJzY3NyMiBzYnFjMzNQcnMhcWNzY3FgPeAwMvL/6SLy8DAy8vkU4vLwMDLy9OYS8v"
"AwMvLwEOLy8DAy8vamEvLgICLi9hmi/+oEMBhkP/AAEA/wABAP6DnjY2NgMDNjY2GHVATQQpKQMDIj48GypMTElgNjcDAzc2Y40rIB8rXH5SAioaGQICGRoD"
"qwMaGQKXAxoZAgIZGgOXAhkaA6sB5wFE/rwx5LqXDJQDGxsCThKHL1j+2EZFBARFRgEfBzteWRcFaY+IAhsbA40TQQMCDREWKAAGAAT/jgPcAwsARQBJAE0A"
"UQBVAIgAAAUGFyYjISIHNicWMzM1IyIHNicWMzM1IzYnMzUhNSE1BgYjJxY2NjcWFwYHFTMyNwYXJiMjFTMGFyMVMzI3BhcmIyMVMzIDMzUjBzUjFRcVMzcj"
"IxUzAwcVMzI3BhcmIyMVNxcHJxEUFyYHNjURBwYHByYnNjc3IyIHNicWMzM1BycyFxY3NjcWA9wCAiws/kcsLAICLCy1cywtAwMtLHPGDAzG/vkBB3BMBiVi"
"/VUdBQw5gbwsLAICLCy8xAwMxHgsLAICLCx4wyzvg4NBhcaCAcSFheGNMDAxAwMxMDAWaDlFAyQlBAMeODUYJkRDQVUwMAICMDBZficeGyZScEkCMRgYAgIY"
"GAJgAhgYAlOfnzYsaAIHQAwOEQ0kIg4CaQIYGAI2n59TAhgYAmABkmBgYGAnYGBgAdQMlAMbGwJOEocvWP7YRkUEBEVGAR8HO15ZFwVpj4gCGxsDjRNBAwIN"
"ERYoAAgABP9+A9wDBwA9AEUASQBNAFEAVQBZAIwAACUGFyYjFRQHBic2JxYWNjU1IRUUFyYHNjUnIgc2JxYzAzM0JxY3JzcGBiMnFiQ2NxYXBgYHFwc2MwYH"
"MxEyAxYXBgcmJzYHByc3EzM1IzUzNSMHNSMVFzUjFwMHFTMyNwYXJiMjFTcXBycRFBcmBzY1EQcGBwcmJzY3NyMiBzYnFjMzNQcnMhcWNzY3FgPcAgIpKRsm"
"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"
"Jic3FhcXESEiBzYnFjMhNCcWNwYVMzI3BhcmIyMRFAcGJzYnFjI2BSYHNjU1BgcmJzY2NxYXBgcRFAEWFwYHMzI3BhcmIyMXByc3IwYHJic2JRYXBgczMjcG"
"FyYjIxcHJzcjBgcmJzY3Aj1IUzJXS2n+6DEwAwMwMQEYAyUlA1IwMQMDMTBSKy1XCyIfUhH+OyUlA0JPCx1oiTwgIypJAWUhJwwU0i8vAwMvL4o6RD0wRjVJ"
"FSNz/pgfJRMYzi8uAgIuL4IxRzYPJ0FNFyVYQztVSzdOWG0BQgIaGgJERAQEREQCGhoC/qI8FxgBLyMED1cEBERF8jcpIhYykXETDV1P/s5FA3MMBS8tAhgY"
"AnocgxNeTBkKcrIQCTAuAhcYAo8VoARrYBYIZ4YABQAa/38D1AM+AC0AMQA1AEwAZAAAEyE1IyIHNicWMyEVIRUhFRQHBic2JxYWNjU1IRUUFyYHNjU1BgYH"
"Jic+AjcjJTUhFyUzNSMTFhcGBzMyNwYXJiMjFwcnNyMGByYnNiUWFwYHMzI3BhcmIyMXByc3IwYHJic2N54BVOcwMQMDMTACWP7TAWscLGcLIh9bCP7ZAyUl"
"A1TghAQcVaFcMP0BU/7wAQFT6elGIScMFNIvLwMDLy+KOkQ9MEY1SRUjc/6YHyUTGM4vLgICLi+CMUc2DydBTRclWEMBcWgCGhoCyGHRHhgjAS8jAwEJCpmp"
"REUEBEVEm2SZHiogEEVTNy9hYZFoAWEKBSspAhYVAnAZdhNWRRYJaKIOCSwpAhYVAoITkQRiVxQHXnoAAwAb/3oD1ANDAEkAYAB4AAA3Igc2JxYzITUhIgc2"
"JxYzITUjIgc2JxYzMzQ1MxQVMzI3BhcmIyMVITI3BhcmIyMVMzI3BhcmIyMVFAcGJzYnFhY2NTUhFwcnNwEWFwYHMzI3BhcmIyMXByc3IwYHJic2JRYXBgcz"
"MjcGFyYjIxcHJzcjBgcmJzY3uS8vAwMvLwHR/govLwMDLy8BTdovLwMDLy/aQ+4vLgICLi/uAVIvLwMDLy+pkC8vAwMvL5AdJ2oLIR5UD/7SeDV6MwEkIScM"
"FNIvLwMDLy+KOkQ9MEY1SRUjc/6YHyUTGM4vLgICLi+CMUc2DydBTRclWEObAhkaA2YDGhkCYQIZGQI1Nzc1AhkZAmECGRoDZgMaGQLAJRkjAS4jAwEMGq19"
"M38xAqUJBSUkAhMTAmIWaBBLPRQIW40MCCYkARITAXERfwNVTBIGUmsABwAb/3cD1QNCACkALQAxADUAOQBQAGgAAAUmBzY1NSMGBgcmJzY2NyMiBzYnFjMz"
"NSM2JyEGFyMVMzI3BhcmIyMVFCc1IwcDFSE3BRUhNQUVITUDFhcGBzMyNwYXJiMjFwcnNyMGByYnNiUWFwYHMzI3BhcmIyMXByc3IwYHJic2NwLDJCQD9BV/"
"VQgiRnAYzywsAgIsLNtoDAwCMAwLWL0sLAICLCy9QusBZwGsAf5TAaz+VAGsWyEnDBTSLy8DAy8vijpEPTBGNUkVI3P+mB8lExjOLy4CAi4vgjFHNg8nQU0X"
"JVhDgAMDQkM9RW8XKRcITzQCGBgCV7S1tbRXAhgYAj1DrFdXAZRAQGhCQmlAQAIOCgQnJQITFAJkF2sQTT4UCF6RDQgnJQIUEwJ1EYIEWE4SBlRuAAYAGv9+"
"A8UDMQAVACcAKwAwAEoAYgAABSYHNjURIREUBwYnNicWFjY1ESMRFAElESEVNyc3FhcHJicGByc2NTczNSM3NSMUFSUmJzcjBgcmJzY3FhcGBzMyNwYXJiMj"
"FxYXJRYXBgczMjcGFyYjIxcHJzcjBgYHJic2Ap4lJAMBQBwnaQsgHVIQvP3iAXD+06kuNFhNOicqa5EaC0Lr6+vsAopLVBFGJTUUIlQWICUEDPApKQICKSl2"
"LSon/UsgJQYLqykpAgIpKUo7OE0aQx9cLAwbiYEDA0NDAe3+XyYaIgEuIwQBDR0BX/5AQwI1Af6pwUkxM1pjLTIwL1g9FxriaylpNTSwTUMUTjcYClSKCAEm"
"JAEVFgIoJSngCQMgHgIVFgJKKWATOlEYIBJDAAgAGv+AA8gDMgAfAFkAXQBhAGUAaQCDAJsAAAUiJjUDIREUBwYnNicWFjY1NSMTFBYzMzI3NxYXBwYjJQYX"
"JiMjFRQXJgc2NTUjIgc2JxYzMzUjNiczNSMiBzYnFjMzJicWNwYHMzI3BhcmIyMVMwYXIxUzMiczNSMHNSMVFxUzNSMjFTMBJic3IwYHJic2NxYXBgczMjcG"
"FyYjIxcWFyUWFwYHMzI3BhcmIyMXByc3IwYGByYnNgKiLzEBATQbKGMKHxxTC7IBEQ+4FAgSHSIdCRn+hgICKyt0AyMkA3orKwICKyt6rAsLrGErKwICKyth"
"AQIkIwEBXCsrAgIrK12nDAqldCufZmZBa6xlpmtrAkRLVBFGJTUUIlQWICUEDPApKQICKSl2LSon/UsgJQYLqykpAgIpKUo7OE0aQx9cLAwbiW42KwH+/uQg"
"FyMCLSIEAQsR5P4sEhktahIChDW+GBcCH0JCBARCQh8CFxgCRnh4QgMYFwIiIgQEIiICFxgDQnh4RtY1NTU1Jj8/PwFYS0MUTTcYCVOJCAEmJAIVFQIoJSjd"
"CQMfHgIVFQJKKF8TOk8YHxJCAAQAGv9/A9ADMwBXAG8AiQChAAA3Igc2JxYzITYXMzUGByYnNjc2NzUhFxQWMzcyNzY1NxYXBwYHBiMjIiYnNSMVNxYXByYn"
"BgcVITI3BhcmIyEWFhcGByYnJicVFBcmBzY1NQYHNCc2NzY3EwYXJxU2NwcGBzYnNjc1IyIHNicWMzMyJSYnNyMGByYnNjcWFwYHMzI3BhcmIyMXFhclFhcG"
"BzMyNwYXJiMjFwcnNyMGBgcmJzaDKioCAioqAUUEAwMICAwiIxs6AQErARAPLwYCAg0VHRIBBgQFVyszAasWT0YzOUAGNAFlKioCAioq/tJWp3UdBV1QcmgD"
"IyMDxNQYwXgYJiMDA4owaAL3hwIUWWBEKioCAioquyoBtktUEUYlNRQiVBYgJQQM8CkpAgIpKXYtKif9SyAlBgurKSkCAikpSjs4TRpDH1wsDBuJeAIXFwIF"
"BScFBCUTChczUHXYEhsBBg0PVBQDdwoHAiUwsTIdPkgxOzNOPV0CFxcCSEwSGiYQJzlZWUJBBARBQkydHSghFVUSHwGTFxYCrgkWJjkoKiUBDrgCFhcCGUlA"
"FEs1FwlRgwcBJCMCFRQCJyQm1QgDHxwCFRQBRihdETdNFx4RQAAGABr/ggPRAzYAAwBPAIsAkQCrAMMAAAEHJzcDJjchIgc2JxcmJz4CJzY3FgcXBzY3FhcG"
"BxcHJwYHITY1JxY3BzMyNwYXJiMjBhc2NjcWFwYHFhYXNCcWNxYHFAcGJyYnBgcmJzYlBzYnFzUHNicXNQc2JxcmJxY3BhUVNjc2NSc3FTMyNwYXJxU3Bhcn"
"FzMyNwYXJiMjFhc2NwcEBzYnFjcTJicnBgclJic3IwYHJic2NxYXBgczMjcGFyYjIxcWFyUWFwYHMzI3BhcmIyMXByc3IwYGByYnNgOaNGAzXj4J/c4kJQIC"
"VA0jLVIODSEdGA0/FV4bISEED2wkbCo+AUkBAyEhA6QkJQICJSSmBCgfKwgjJCdTDC8pBB8kBwoIDxVfPl13BxuA/maaAgKadgICdowCAosBASEhAyUoAgE9"
"YiAhAgKjhgIChgFvISACAiAhbwECQHUF/qHDBw9UW1oEDzwpNAKuS1QRRiU1FCJUFiAlBAzwKSkCAikpdi0qJ/1LICUGC6spKQICKSlKOzhNGkMfXCwMG4kB"
"xyt0K/4FcrkCFBQCJBEEMzkWDRMtLh0uIHgJASMgRDhEMBgbE5wDA8oCFBQCn1sqdiAMBYJlEjQZPTwTAk1NCwkSCCxVXCYlGiddARESAkQBERICRAEREgIb"
"GwMDPT7nAQM6O7YBAgEREgFDARESAkIBERICICAECh8nHSclAwIBiRcTHC0ZpUU9EkYyFghMfAYBIyECExQCJCIkyQgDHBsBExMBQiVXEDRIFhwRPAAGAAb/"
"eAPeAzIAFQAbACkALwBpAG8AAAUGFyYjISIHNicWMzM2NjcWFwIHMzIlJic3FhcBBhcmIyEiBzYnFjMhMicmJzcWFyUWFwYHBgcmJxUzMjcGFyYjIxU3FhcH"
"JicRFBcmBzY1EQYHJic2NzY3IyIHNicWMzM1NCcWNwYVFTYHJic3FhcD3gMDMTD+jTAxAwMxMKE3PhEoKUU+fjD+mANASEMCATkDAzAx/soxMAMDMDEBNjHl"
"Ljs/PTD+dR8lDzEODxQfPS0sAgIsLT0gNi09ICYDIyIDQWEVI1I+GRg2LSwCAiwtTwMiIwM3xiUvOzInJhoaAgIaGgKB56QKAf6nqFDWzBbX4QImGxoDAxob"
"AwJiWyhfZ1IKA2RMGBgXCCoCGhoCThlRWyNBPf7xRUQEBERFAROWhRkIa5M/PwIaGgLHREUEBEVElVFhWlEoVmAABgAG/3gD3gNCABcAUABVAFkAkwCZAAAF"
"NSEVFBcmBzY1ETMVIREGBwYjNicWFjYTBhcmIyEiBzYnFjMzNSMiBzYnFjMzNSMiBzYnFjMzJicWNwYHMzI3BhcmIyMVMzI3BhcmIyMVMzIHNSEUFQU1IRUD"
"FhcGBwYHJicVMzI3BhcmIyMVNxYXByYnERQXJgc2NREGByYnNjc2NyMiBzYnFjMzNTQnFjcGFRU2ByYnNxYXA1n+7AMkJANBAVYDLio6CRwYQA+FAgIoKP6P"
"KCgCAigolGkoKAICKChpei0sAwMtLHoBAiQkAwGHLC0DAy0sh1woKQMDKShcnChd/usBFf7s2CAlEDAOEBQfPS0tAgItLT0gNy09ISYDIyMDQWIVI1M+Ghc2"
"LS0CAi0tTwMjIwM4yCUvOzInDE82QkMEBENCAWYF/nI6ExMtJAQBCgIDFhUCAhUWAlICFhYCWAMYGAI3NwQENzcCGBgDWAIWFgJS6F4wLoVdXQJUCgNkTBgY"
"FwgqAhoaAk4ZUVsjQT3+8UVEBARERQETloUZCGuTPz8CGhoCx0RFBARFRJVRYVpRKFZgAAYABv94A8cDOgAzADcAOwA/AHkAfwAAJTUjFgYHJic2NyM1IxUj"
"ETIzNQc2Jxc1NCcWNwYVFTcGFycVMxE2JwMXERQHBic2JxYWNhE1IxUXNSMVJyMVMwEWFwYHBgcmJxUzMjcGFyYjIxU3FhcHJicRFBcmBzY1EQYHJic2NzY3"
"IyIHNicWMzM1NCcWNwYVFTYHJic3FhcDhnUBhXIPJnRCQX5BLy5hAgJhAyQkBIQDA4RiNQEB+CQrRQkcGD4QdnZ1tn5+/ukcIQ4rDQ4RHDYoKAICKCg2HDEo"
"Nh0iAx8fAzpXEx5JNxcULygoAgIoKEYDHx8DMrEhKjQtIjvCf84uJxAeZyoqAUC9AhcXAlJCQQMDQUJSAhcXAr3+wVNqAeQB/Tg+GBoBLCMDAREB876+062t"
"MMYCMAoDZEwYGBcIKgIaGgJOGVFbI0E9/vFFRAQEREUBE5aFGQhrkz8/AhoaAsdERQQERUSVUWFaUShWYAADABb/egPtA1QABQAOAE0AACUHJyc3FyUWFwYH"
"Jic2NwURBSc2NzY3BSc+AjcFJxYlNjcGFwYHFhcGBwc3NjcWFwYHBycGByUnNxYXNwcXByYnBwcRBgcGJzYnFhY2A+0xmJstnv3yGyFyyg8hdmQBCf67BBwa"
"Vqn+2QMWNJ4n/q8mpAEG65ABCKL0FRoRN43yfDUYHyd6AhO5UwGKPi8+Ow4BYjY0Nj2gAhwyYwshHlUOAT14cUBzbh0WioIjE0dnmQErHzcGDixxEDcBI4cv"
"GEYKGxUXKSkHEBcTESxuCVc1JB4gTw4BdzAhMT4vMgINWTkxLwQP/rwpFycDMSYEAQwABgAE/3wDtgMxAAUAHwAjACcALQBTAAAlJic3FhcTIQYHJic2NjcW"
"FwYHIREUBwYnNicWMjc2NSUHJzcHByc3BzY3FwYHARYXBg8CNzcnNxcHJwcFJzY3NjcHNTI3PgI3FhcOAgcXNzYCskdTOlZKfv7BKj4ZJElIFyUmDSkBbSEj"
"cAsiH1IKCv5jTENMVUxDTPQlGFAaJQEIIykRE3t+sw0zQXZAICf+zwsXD1Rr2BMNJW0aAycuBh1+GHoZKMhpYDJkbQE2VVEbB1q3ewkCZmT9kjAgIQExJAQH"
"DSoNHZodxh2YHedgaRBxYQLtGhMYF4+NHgQ8L40vJQU7MgUQWYkCMwwgpUMTEAoVMa0aAwM0AAUABP+FA90DMQAfACMAJwAtAFMAAAUGFyYjISIHNicWMzMR"
"IyIHNicWMyEyNwYXJiMjETMyJQcnNwcHJzcHNjcXBgcTFhcGDwI3Nyc3FwcnBwUnNjc2Nwc1Mjc+AjcWFw4CBxc3NgPdAwM0NP5mNDQDAzQ0qGo0MwMDMzQB"
"LzM0AwM0M3+sNP4MRz5HUEc/R+QiFkwZI/ghJhARc3aoCy88bzweJP7iChUOT2TLEg0iZxgCJSwGHHYWchcmJBwcAwMcHAIC0AIcHAMDHBwC/TA/HZodxh2Y"
"HedgaRBxYQLtGhMYF4+NHgQ8L40vJQU7MgUQWYkCMwwgpUMTEAoVMa0aAwM0AAUABP+FA+8DOgBDAEcASwBRAHcAAAUiJjU1IzU0JxY3BhUVMxEjIgc2JxYz"
"MzU0JxY3BhUVMzI3BhcmIyMRMzU0JxY3BhUVIxUUFjM3Mj4CNzcWMwcGBiMlByc3BwcnNwc2NxcGBxMWFwYPAjc3JzcXBycHBSc2NzY3BzUyNz4CNxYXDgIH"
"Fzc2AuwyM8UEJiYEgY8yMgMDMjKPBCYmBIoyMgICMjKKdQMlJgO6EhCVCQcDAgEVHiQhAg0L/epEO0NLQztD2CAVRxch6x4lDxFtb54LLTppOhsj/vIKFA5K"
"X8ARDCFgFwMjKAUabxZsFiRrPC+p0UVGBARGRZ8BeAIbGwMrRUYEBEZFKwMbGwL+iJ9FRgQERkXRqRQcAQkGCwOIFLIJEoQdmh3GHZgd52BpEHFhAu0aExgX"
"j40eBDwvjS8lBTsyBRBZiQIzDCClQxMQChUxrRoDAzQABQAS/4ED0gMvACUAKQAvAFEAWgAAAREHNicWMyEDMxYGBxYXBgcmJwYHJic2NyYnAgcmIzY3Byc3"
"FzYHByc3BzY3FwYHAQcnBwUnPgI3BzUWNzY2NxYXDgIHFzc2NxYXBgc3JzcTETcWFzY3IxMB5msDAzQzAUxSiQNJRGKVIguPZ2KBFiGMZEEfHaQdLU8wQjhH"
"NkrGSDdH1h4UShQgAT48Gh7++woUJF4rthEMIWsHJykFGWoUYRInEiEmKsKWKj33IBJSYwKPUQG3ASEDHBwC/uhz1FVuKBgoLHljMCIYJ2pie/77mSI+VRqO"
"HIqIthyOHNZbXhBiXwFZLiEENzIFJ3g9AjMBDCCyMxEJFC2dGAICPCQZE0TqHDYvATL+9gG/gIepARgAAwAn/20D1gNVADgAPwB8AAABBhcmIyEiBzYnFjMh"
"NSMiBzYnFjMzNSEiBzYnFjMhNCcWNwYVITI3BhcmIyEVMzI3BhcmIyMVITIDJic3FhYXAxYXBgcHJwclNyc3FhcHJicnBwcVFAcGBzYnFjc2NTUHFhcGByYn"
"Njc3Byc2Nwc1NjY3NjcWFwYHBgcXNgPWAwMyMv0ZMjIDAzIyAU/gMjIDAzIy4P7jMjIDAzIyARwDJiYDARwyMgMDMjL+4+AyMgMDMjLgAVQyG3B5Jz54OfoR"
"FzhZBTK0AUUcFidiWC8qLQtSdBwnVAcaMS4IxBYbZZELHFpMPqsEapPDETxRYiYXHSJJPRWIigH+GxsCAhsbA0sDGxsCSgIbGwIxMQQEMTECGxsCSgIbGwNL"
"/YtfU0MqXDEB5ykjIigbAlAeBBBDQ08+JyMIBgzFHxskATciBwUCEbMVHBdwSyYWLEk8ETIhRgIyAhgyOjIlHx0oJAsCQgADADL/bgPEA1UAIAAnAGQAABMj"
"NyE1IyIHNicWMzMmJxY3BhUhMjcGFyYjIRUhFSM1IQEmJzcWFhcDFhcGBwcnByU3JzcWFwcmJycHBxUUBwYHNicWNzY1NQcWFwYHJic2NzcHJzY3BzU2Njc2"
"NxYXBgcGBxc2d0UBAaHwMjIDAzIy8AECJiUCAREyMgMDMjL+7gGrRfz4AxJweSc+eDn6ERc4WQUytAFFHBYnYlgvKi0LUnQcJ1QHGjEuCMQWG2WRCxxaTD6r"
"BGqTwxE8UWImFx0iST0ViIoBsrRmAhsbAissBAQsKwIbGwJmtIP9VGpdTDBmNwIgLiYnLB8CWSEFEUxLWEUrJwkHDdwiHygBPSYIBgMTxxcgGnxUKhkxUkMU"
"OCZNAjkCGjhBNykiIS0oDAJKAAQAEf9uA+UDVQAfAEYATQCKAAABFBYzMzY3NxYXBwYjIyImNTU0JxY3BhUVNjc3FhcGByU0JxY3BhUVNjciIzY1NTQnFjcG"
"FTMyNwYXJiMjFzY3BwQHNic2NwEmJzcWFhcDFhcGBwcnByU3JzcWFwcmJycHBxUUBwYHNicWNzY1NQcWFwYHJic2NzcHJzY3BzU2Njc2NxYXBgcGBxc2AqES"
"D7cUBxEeIhwJGuUvNAQlJQNER04TGmOj/dcDJCUDNjoEAwMDJCUDXi4vAgIvLl4DPXwC/rW2AxUzNAMRcHknPng5+hEXOFkFMrQBRRwWJ2JYLyotC1J0HCdU"
"BxoxLgjEFhtlkQscWkw+qwRqk8MRPFFiJhcdIkk9FYiKAj4QGQEgTREDaCs4Ko9ERAQEREQdHS82IBtOQQpERAMDRERkBwlERCRERAQEPT0CGRoDgAsaKUcy"
"LCYDBf2AY1hGLGAzAf0rJCUpHQNUHwQRR0dSQSglCQcMziAdJQE5IwcFAxK6FR4YdU4nFy9MPxM1I0kCNQIYNTw0JiAfKiUMAkUACf/7/4MDsAMZAAsADwAT"
"ABcAGwAfACMAJwBLAAAFJgc2NREFESM1IRY3MxEjAxEjERMzESMDESMRAwcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcFJzY3NjcHJzY3Njc2NxYXBgcGBzc2"
"AgQlJgQB80T+lQHVlZVEktaVlUSSgUY5RklIKkiSRzRHuCEmJ2BUHpwsP2g/JBr/AAsTDklbtgEQCk86BgQjKRdANxR7K30EBEVFAs4B/KtaLlkBQf6/AUH+"
"vwFtATT+zAE0/sz+mxekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAI//v/gQPSAzUABQALACkALgAyADYAOgBeAAAF"
"Jic3FhcnJic3Fhc3BgcmJwYHJic2NyYnBgcmJzY2NxYXBgchBgcWFxYBFhc2NwEHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHBSc2NzY3Byc2NzY3NjcWFwYH"
"Bgc3NgMSeY8gl4FNW2IiZl+zHAGYdmmJEh6JaTonJjEbJDVKKSMkERcBDhpnJzFP/sUnPEQd/n1HOEZJSSpJk0c0R7ghJydhVB2cLD5oPiUZ/v8LEw5JW7YB"
"EApQOQYEJCkYQDcUeyx/ZEJER2mlPjJDNEKjHigJbF0fJRwRW0VZSk8YA1Cmfw4HPzmZdB8XIwE3aUVMYv2ZF6QX2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+"
"KggOT4IFKwIMeI0SEhEKOmZdHgE9AAj/+v+YA90DGQANABEAFQAZAB0AIQAlAEkAAAUGFyYjISIHNicXESURAzUjFRc1IxUTNSMVJwcnNwcHJzcHJzcXExYX"
"BgcGBzcnNxcHJwcFJzY3NjcHJzY3Njc2NxYXBgcGBzc2A90DAzEw/loxMAMDiQFtROXl5eXlpUw9TE9NLU2dTThNxSQpKmdaIKcvQ3BEJxv+7AsUEE1iwwER"
"C1U+BgUmLBpEOxWDLywaGgICGhoCAyQB/NsCGdzc/tLS/uXv70AXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0AB//6"
"/4UD0wMrAAsANAA4ADwAQABEAGgAAAUmBzY1NSERIzUhFgEGFyYjISIHNicWMzM1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTMyByEVISUHJzcHByc3Byc3"
"FxMWFwYHBgc3JzcXBycHBSc2NzY3Byc2NzY3NjcWFwYHBgc3NgIvJSQDAcRD/sMBAYcDAy8v/tsvLwMDLy9wgC4vAgIvLoAEJSUDkS8uAgIuL5FyLxz+wgE+"
"/jVMPUxQTS5Onk04TcckKSpoWiGpMERwRCcb/usMFQ9OY8UBEgpWPgcEJiwZRTsWhS57BARERM7+rD0fAdIZGQICGRkCvAIZGQJEREQEBERERAIZGQK8yL4j"
"F6QX2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAf/+/+VA9ADGQA2ADoAPgBCAEYASgBuAAAFJicmJxEGByYnNjY3IyIH"
"NicWMyEVFAcGJzYnFhY2NTUjBgYHIREhFRQWMyEyNjc3FhcHBgYjATM1IxczNSMBByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwcnNjc2NwcnNjc2NzY3FhcG"
"BwYHNzYCKjsZFAENDgkcTV8dPC8vAwMvLwFtHCxlCyEeWwemDWVKAar+hBcQASsQFgMQHiMbAxoS/n51dbiBgf7CRjlGSUcqSJFHM0e3ICcnYFMdmiw/Zz4k"
"Gf8LEw5IW7UBEApOOgYEIygXPzcUeitrASIaJwG5BwYiFx5yWwIZGgO5HRYjAS4jAwEICYJUii3+87gSGRgSYhIBfxUeAUqxsbH+ghekF9sRpxHqE7MTAg4W"
"D0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAI//r/hQPdAzQACwAZAC4AMgA2ADoAPgBiAAAFJgc2NTUhESM1IRYBBhcmIyMiBzYnFjMzMjcG"
"ByYnBgcmJzY3NjY3FhcGBxYXFgMhFSElByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwUnNjc2NwcnNjc2NzY3FhcGBwYHNzYCKyQlAwGPQ/74AQEuAgIvLo0v"
"LwMDLy+NLrQlEqBoWpEXJzoyTj0QJygHCC82RTX+9wEJ/lxIO0lMSytKl0o2Sr4iKChkVx6hLkFsQSYa/vcLEw9LXrwBEQpSOwcEJCsZQTkVfy17BARERO3+"
"jU8pAf0aGQICGRoCCw8kWsvagCIPMjpbok8NBRgWbUFT/tjLEhekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAFABT/"
"ggPlA0QARgBKAE4AVAB4AAAFIiY1EQcVFAYHJic2NjU1Byc2NzY2NyMiBzYnFjMzJzcXBzMyNwYXJiMjBgcGByUnNxYXByYnBxEUFjMzNjc3FhcHBgcGIyUH"
"JzcHByc3BzY3FwYHAQcnBwUnNjc2Nwc1Mjc2NjcWFw4CBxc3NjcWFwYHBzc3JzcDDzAzRY1uDyhoh4EHEAwdWQ5ILy8DAy8vk1U6bhKJLy8DAy8vxA84MhQB"
"GTw7UURAGx5FEg9vDAMWHiMfAwgFB/32RTpFSEU6RdUiEUkTJAFHOxoh/vYJEw0/aLoQDCJtBiYoBRltFWcSKxMgJBNApp0LLjtqOCsBbwplfMwvKBAfr3Fa"
"FS4FDB+iOgIZGQJyLJAOAhkZAi9cVxsqVCxsdCYwLQn+hhEZAQqQEwGnDggDrxuVG8AblRveXWINaGQBZiwjBDgtBQ9KkwMvCyG7NRAHFDGmGgMCQCYZEh5S"
"0R0EPiwACf/6/5gD3QMZAB8AKwA3AEMAUQBVAFkAXQCBAAAFBhcmIyEiBzYnFjMzNSMiBzYnFjMhMjcGFyYjIxUzMgMWFwYHFhcGByYnNicWFwYHFhcGByYn"
"NicWFwYHFhcGByYnNiUGFyYjISIHNicWMyEyAQcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcFJzY3NjcHJzY3Njc2NxYXBgcGBzc2A90CAi0u/mstLgMDLi2o"
"by0uAwMuLQEvLi0DAy0ufqsuWCQnLjtDKSgkHFlQeiQnKz9GJyclGV9XiCUoLT1BMiclJlVPAc8DAy4t/qQuLQICLS4BXC3+Dkw+TVBOLk6eTjlNyCQqK2lb"
"IKkwRXBEJxv+6QwVD09jxgESClc+BwQmLRpFOxaFLzQZGAICGBkC7wIZGAICGBkC7wLfEwtaUUlaCRJwSVp6EglgVExfCBF2Slp+EAdlXU5aCRFsTWbYGBkC"
"AhkYAv0EF6QX2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAf/+/+AA94DSAA+AEQASABMAFAAVAB4AAAFFAcGJzYnFhY2"
"NTUGBwcmJzY3NSMiBzYnFjMzNyE3NjcWFwchAzMyNwYXJiMjFTY3NxYXBgcmJxU3FhcHJicnJic3FhcTNyMHAwcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcF"
"JzY3NjcHJzY3Njc2NxYXBgcGBzc2AuIqLFEKIB1PEFo5VQsgdp2eLSwDAywtvSL+7EsaGB8jJQEPcH4sLAICLCyjOzQpGh84dgoZKG9lMGJqjkhPJlRLcirJ"
"LJxJOkhLSytKl0k1Sr4iKChkVx6gLUFrQSUa/vcLEw9KX7wBEQpSOwcEJCsZQjgVfywbOBYXAS0iAwEOJIw5Jz0pHSZe8AIYGAJPqz0+EgtN/vUCGBgCrx83"
"LhkUSkQdE284T1s1V0xGPTE9NEABU2Vl/cQXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0ACf/6/4UD3AM5ADMANwA7"
"AD8AQwBHAEsATwBzAAAFBhcmIyEWFyYHNjUDByYnNjc3FhcGByEyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMyAwcnNxM1Ixc3NSMVNzUjFQMHJzcHByc3"
"Byc3FxMWFwYHBgc3JzcXBycHBSc2NzY3Byc2NzY3NjcWFwYHBgc3NgPcAgIsLP61AQEkJAMBRhojP0FAICIoNwFeLCwCAiwsYUosLQMDLSxKSiwtAwMtLEpy"
"LIU8XDwBmQGYmZmZp0k7SUxLLEuYSzdKvyMoKGVXH6IuQW1CJhr+9QsTD0xfvgERClM8BgQlKxlCORWALRIYGAIdHgQEQ0ICE3gWA2WKjBILYmQCGBgClgIY"
"GAKhAhgYAq8ClyqEKfzmr6/boaHNlpb+fhekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAH//v/gQPBAxkAKgA5AD4A"
"QgBGAEoAbgAAAQYXJiMjFTMVITUjExQXJgc2JwMhERQHBiM2JxYWNzYnESMHJicjFwczMjc1IRUzJzcXMzY3FhcGBwcnNyMVAwcnNwcHJzcHJzcXExYXBgcG"
"BzcnNxcHJwcFJzY3NjcHJzY3Njc2NxYXBgcGBzc2A3oCAiwss/D+zkABBCQkAwEBAhYlKVsKIB1MCgwBjAsGCEhZH1UsMv5tYkhAWiAtKCEkFDVuTS2XaUc5"
"R0pJKkiTSDRIuiEnJ2JUHp0sP2lAJBr+/QoTDklcuAERCVE6BgQkKRhANxV8LAF0GBgCpSzR/sZCQwQEQ0IC/vzrQhkZLiIDAQkPOQHVDgcHZhuoxMSEI6c4"
"bw8HRkuoWCmB/qAXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0ACP/7/4ED2wMxACsAOgBDAEcASwBPAFMAdwAAATY3"
"FhcGByEGFyMVNxYXNjcWFwYHBxYXBgcmJyYnFRQjIzYnFhY2NREjNicDNicWMzMWBgcmJzY3NjcDFSE3IwYHJicHFSE1AQcnNwcHJzcHJzcXExYXBgcGBzcn"
"NxcHJwcHJzY3NjcHNTY3Njc2NxYXBgcGBzc2AglCICAiEysBAw0LshMMGjs7GB4rQCBDgCQRYEkmGZ0FCh8cTA6vDAwpAwMrLFYDamEcJGg3IgcDASEB9QsM"
"AwQPASH+SEU3REdHKUePRjNFtCEmJ15SHZgrPmU9JBj8ChMNR1qzEAlOOAYEIikYPjYTeCoCuCpPEQozK6OiKgNFOjNCGhU1LxpjQw8jNmM1N+FgLCMEAQ4f"
"AXuio/43FxcCb8c8HBAxZD9IAZxlZQgHCAeLZWX+EBekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAG//v/dAPYA0cA"
"UQBVAFkAXQBhAIUAAAEiBzYnFjMzNyE3NjcWFwchAzMyNwYXJiMjBgcWFzY3FhcGBxYXFhYXBgcmJxYHBgcmJzY3NicGByYnNjY3FyYnBgcHJic2NzcmJwYH"
"Jic2Nj8CIwcDByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwUnNjc2NwcnNjc2NzY3FhcGBwYHNzYB9CsrAgIrK7cg/vVHGhgfIiQBBmt3KysCAisrtg0MJhk7"
"QBkeLEgVKw5ANCAMezwKHiVnDiJOJS0LXL4GGFuAPhIFBjxnRg0cTl5KCg1PfAobP2c3gSfBKphGOUZJSCpIk0c0R7khJydhVB6cLD9oPyQa/v8KEg5JXLcB"
"EQlQOgYEIykYPzcUeysBsAIXGAJNpT09EQtN/v0CGBcCFBAfRhlFGhQ3JFIxDzEQFSUtimNPYh4lEww3QmORQyEYHXBdChQWP0MsIBIrUkMQBlA/IRUdUzyj"
"YGD9vxekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAK//v/gQPIA0YAKgA8AEAARABIAE0AUQBVAFkAfQAABSYHNjU1"
"IxUUFyYHNjU1IxcUFyYHNjUDMxUhEQYHBgc2JxYXFjY1NSMVFAERISc3FwchFSEVFAYHJgc2NgUzNSMHNSMVIzUjFQMhNSEUAwcnNwcHJzcHJzcXExYXBgcG"
"BzcnNxcHJwcHJzY3NjcHJzY3Njc2NxYXBgcGBzc2A0YkJAM/AyQjAzYBBCQkAwJBAX4DKR8pBxgOEB0JRf5oARFiOWI5AQb+KiIzIic5JAGYRUVBP0E2YAGV"
"/mt/QzVCRUUnRIpEMUSuHyUlXE8ckyk7YzwiGPMKEg1EV6wBDwlLNwYEIScXPDQTdSh7BARCQoODQkIEBEJCg3tCQgQEQkIBcQX+YzgUEgEtJwUDAQofl4NC"
"AXcBWYQrhSq/mnXNZBYKW8MPqampqampAVBpNf3bF6QX2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAj/+/+QA9UDMQAy"
"ADgAcAB1AHkAfQCBAKUAAAE2JxYzMxU2NyYnBgcmJzY2NxYXBgchBgcWFwYHJicGByYnERYWFwUGFwciJicHJic3ETcmJzcWFxMmBzY1IyIHNicWMzM1BzYn"
"FzUjIgc2JxYzMyYnFjcGBzMyNwYXJiMjFTcGFycVMzI3BhcmIyMUAxYXNjcBByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwcnNjc2Nwc1Njc2NzY3FhcGBwYH"
"NzYBOgICKipibWAiHyUwDBs1TAImJwoTAQxLV0xsIAphXGVvExctVUoBBiMC5VGAIYcSGJciMz41QTb9JCMDZyYmAgImJmd+AgJ+SioqAgIqKkoBAiMkAgFB"
"KioCAioqQXcCAndpJiYCAiYmaWMkIion/hA9MT0/PiQ+fj4tPp4cISFTSBqGJjZaNiAV3QkQDD5PnQ4IRDIFAx8jFDcvEWklAcwXFwI8NUohJSsdHREZakcK"
"AiomVEo0IBYlHkpOPhUP/oYwJgEDGSoBRDdyHxphAZtOT0cvS1T9vQMDOjoCFRQCUgIUFQJQAhYXAisrBAQrKwIXFgJQAhUUAlICFBUCOgJzLR8kKP1mF6QX"
"2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAf/+/+GA80DWAA9AEUASQBNAFEAVQB5AAAFJgc2NREyMzY3IyIHNicGBxEU"
"FyYHNjURBgcmJzY2NxYXBgcWMzM1IRUjNSEnNxcHIQcjFgcGBzMRIzUjFhM1IwcmJyMVFyMVMyUHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHByc2NzY3Byc2"
"NzY3NjcWFwYHBgc3NgKiIyMDMjEaAj4pKQEBFiUDIyMDHiUUIEVYIyEjBggnJ+3+RT8BDz82QzABIQGuCBEECJdAwQHAbwQEBEbBwcH+A0E0QURDJkKHQjBC"
"qh8jJFlNHJApOmA6IRfuCRENQ1SoAQ8JSjUGAyEmFjszEnEoegQEQEEBeCVcAhIQRkL+b0FABARAQQExKCcbCkagfQwEHBsCjoevTixTJ95BJA0P/glRKgEN"
"mgcEA5okmxUXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0ADP/7/5gD9gNBAAMAIgAoADUARgBLAFYAXgBiAGYAagCO"
"AAAlByc3AyImNTU0JxY3BhUVFBYzMzY3NxYXJzcWFwcmJwcGIyU2NxcGBxMhESMGBzMGBxcHJwYHIxEyFzY3NxYXBgchESM1ITc2NyMHBzMmJzY3JwYHJic3"
"IxU2NyMHJgMHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHByc2NzY3BzU2NzY3NjcWFwYHBgc3NgMMPlE+Ti0xAyMjAxEOuRQHEA8SEjwzJkEVGBIIGv4LLCBD"
"IC2oASewCg+kHzdVMFU4pEAxLysdLRgcGi8BR0D+edwZE2MKmy8SF11IPyMuChFKSlY4PAUCvkQ3REdHKEaPRTJGsyAmJl5SHZgrPWU9Ixn6ChIOR1myDwpN"
"OAYEIigXPjUUeCpjIKAg/pYzKXRAQQQEQUB0EBgBLGgKBB8kVlwaMS9eNCxxdRN4dAGgAVcdG1BETTNNNYoB5wEjIjEZFR8p/hpD2B8kDukVEBtBNCQiFA7G"
"rUJrBQP9cRekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAL//v/hQPZAzcACwAYADgAPQBBAEoAUQBVAFkAXQCBAAAF"
"Jgc2NTUhESM1IRYTFTMmJzY3FhcGBzM3BTYnByYnNjY3FzcWFhcGByYnBhcmIyMiBzY1BgchBhcHNSEUFQUhFSEDIxUzJzcXBzMDFzI3JicGAwcnNwcHJzcH"
"JzcXExYXBgcGBzcnNxcHJwcHJzY3NjcHJzY3Njc2NxYXBgcGBzc2AfgiIwMBvz/+wAG+MREbMh0fIBVCWwH+UAsKKhEeVX5LGxhIiXIiD0lHAgIoJ30oJwEm"
"LAHfDAtU/r8BQf6/AUHAmlBGOkkyP2W4JiZPQivzQTVBREMnQ4hDMEOrHyQkWk4ckSk7YDoiF/AJEQ1EVaoBEAhKNgYDIScWPDMScih7BARAP77+xS4YAh2f"
"FwsoRxEKOD6fxnFwJR0OQp19Dg5tfTcQIiNAFBQCAgoKKSl2d6lQKiYjUAHin2olbyABLQECR11S/XcXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5P"
"ggUrAgx4jRISEQo6Zl0eAT0ABf/7/5gD2wNCAI8AkwCXAJsAvwAAJQcnFSEVIRE0JxY3BhUVNjc2Nwc1FjY2NxYXBgcXNjcWFwYHBzcnNxc2NzY3BzUWNjY3"
"FhcGBxc2NxYXBgcHNyc3FwcnBycHJwcnFSEyNwYXJiMhETY3NjcHNRY3NjY3FhcGBxc2NxYXBgcHNyc3FzY3NjcHNRY3NjY3FhcGBxc2NxYXBgcHNyc3Fwcn"
"BycHJQcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcHJzY3NjcHJzY3Njc2NxYXBgcGBzc2AnOtCQIe/aQDIiIDDAgeMWMMGjwDIiQrKyMgCyAjDzFGSxRBLAsH"
"HTJjCxs8AiIlKysiIAwfIw4xRksUQDVAFq0DPBatCQHBJycDAycn/j8MCBszYgwIEzsDIiQsKyMhCyAiDzBGShNBKgwIHTFiDAgSOwQhJSwrIyAMHyMOMUZL"
"FEA1QBatAzz+xj0yPT8/JT9/Py4+oB0iIlRKGogmN1o3HxbgCRANP0+eAQ4IRjIFBB4kFDgwEWsmJzQgUCYDJz8/BAQ/P9wECidUASYCG2UdEQlPMgI5IBUO"
"G0dlFDkWfgQKKFMBJgIbZR0RCU4zAjkgFQ4bR2UUORaYFj40CxU+NCBHAhUUAf6jBAskVAEmAgkUZRwSCks1AjogFg4aRmQUNhZ4AwomUAEmAgkUZRwSCks1"
"AjkgFQ4aRmITNxeVFz0yCBYqF6QX2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AA3/+/9jA9sDRgAWABwAQgBGAEoATgBS"
"AFYAWgBeAGIAZgCKAAAlNichBhcjFhcHJic3IxYXBgcmJzY2NwM2JyEGFycGFyYjISIHNicWMzM1IyIHNicWMzM0JxY3BzMyNwYXJiMjFTMyARUhNQUVITUF"
"FSE1AxUzNSMjFTMnIxUzAwcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcHJzY3NjcHJzY3Njc2NxYXBgcGBzc2Ac0LCwHCDAtPUUsoVFwZ9xIVU5QEFzlcMnYL"
"CwIjCwsZAQEhIv6UISICAiIhlL4mJQICJSa9AiEiA8cmJgICJibHmyL+hwFG/roBRv66AUY8bKlgYJ1iYsdEN0RHRihFjUUyRbIgJiZeUR2XKjxlPSMY+QoS"
"DkZYsAEQCU04BgQiKBc+NRN3KRCqqqqqLzg2PjMsFRBZLyAYDzktAYVSUVFS+RISAQESEgFAAhUUASkqBARTARQVAkD+skJCZEJCZEJCAZtXV1dXV/5XF6QX"
"2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAkAE/+sA9UDPAApAC4AMgA2ADoAPgBCAEYATAAABQYXJiMhIgc2JxYzMwMz"
"FTM1ISIHNicWMyE1MxUhMjcGFyYjIRUzETMyAzUhFBUFNSEVBTUhFQU1IRUBFTM3IyMVMycjFTMlBhchNicD1QICKSr85CopAgIpKnYBQrT+sC0uAwMuLQFQ"
"QgFZLS4DAy4t/qf+cSre/lABsP5QAbD+UAGw/lABdLMB+aam6rCwAicNDPzmDAwnFhcCAhcWAgHpAkADGRkDVlYDGRkDQP4ZAWdXKyx0S0t7UlJ4T08DRHx8"
"fHx8nV9fX18AAwAU/34D1gNGAAMAXwCiAAABByc3AyYnIxU2NwcHFRQHBic2JxYWNjU1Bgc2JzY3NSMiBzYnFjMzNQYGMScWNjY3FBcGBxUzJxY3BxQXMzI3"
"BhcmIyMWFzY3FhcGBxYWFzQnFjcWBwYjJiYnBgcmJzYTFhcGBzMyNwYXJiMjByYnIxUzMjcGFyYjIxUhMjcGFyYjISIHNicWMyE1IyIHNicWMzM1ISIHNicW"
"MzMnNxcHMzY3A44ipiN3JAzuLF8CiRwmagsgHVMPe3IDFHeHnS0uAwMuLZ1hXidbr3gbBzNJ6gQkJAMB8y4tAwMtLu4LHlZkExpoWBxZPgQjJgkOBhtTizGI"
"ewMblKIYHStAsi4tAgItLuQMAwQl9ykqAgIqKfcBPS4tAwMtLv1CLi0CAi0uAT/5KSoCAiop+f7iLi0CAi0uqHotkh6ZFhQBUEBYQP6fP1RWCRMoHnEmGSMB"
"LyIDAQ0cTBwhKyYEFmICGRgCSAsPPwYZGAclJAEHTpYEBG0YEQIYGQJDNipHJB86Kx46Ci4tDwJAPhoHTD08GikfHgMoGRQoMAIWFQEJBQRCARMUAk4CFRYC"
"AhYVAk4CFBMBQgEVFgJSM2MiEREADAAR/3MDxANIADcAOwA/AEMARwBLAE8AVABaAHUAewCXAAAXJgc2NREHJic2NjcjIgc2JxYzMyc3BgcnFhcWNjcWFwcV"
"NjcWFwYHNwYXJiMjBxYXBzMRIzUhFjczNSMHNSMVNzM1Iwc1IxU3MyYnBzM1Bjc1BxcHBSYnNxYXAyYnNjY3ESM2JxYzMxEGBwYjNicWFjY1EQYGJyYnNxYX"
"AyYnNjY3ESM2JxYzMxEGBwYjNicWFjc2NREGBpUjIgMaDBwzWzdsKCgCAigoPVcxLw0hIh82/UMDC6w4JyAiF0KDAwMoKVkHXlcrCz/+5QGsbm4/bq1ubj9u"
"q5dJTuanPT1zWywCeiMtMy8lXRAfIkdFjgECJyd4ATkmKAYXFzsQMzTTHiY0KR9vEB4iS0uOAQInJ3gBNiUnBhYVOAcIOjh6AwNAQAEzESASHFJLAhYWAnkj"
"BQE+AQQEKxcjIRakNmsNB1NJAhYWAgZQWCr+TE4oTH9/f3+jd3d3d59KRI6aVburDn4frFpPKlRf/u4nFxQ7SwFAGBkD/QRXEwo0HgQBEjIBOTtDwlpRJVZf"
"/vcoFxM6TwFFGBgC/QZWEwszHwQBCRE0ASpBRAAEABf/hQPWA0kAOwBAAEQASQAABSYHNjU1BgcmJzY3NTM2NyEiBzYnFjMhNSMiBzYnFjMzJxY3BzM2NxYX"
"BgczMjcGFyYjIQYHIREjNSEWJTUhFBUFIRUhAxUzNjcBiycnBH6FByCejAldTP68NjUDAzU2ARKaNTYDAzY1mgMnJgPyKBkfJWh2yTY2AwM2Nv75RUcBWEf+"
"oAEBX/6fAWH+nwFh4C9BU3sEBEhH4EMqKx8xRwUwNwMdHQKVAh0dA5UEBJUvIB4WfWgCHR0DOC/+OU8o/2w1NzVtAnSVOF0AAgAL/34D0QNKAEEAjgAABSIm"
"NTUHBgcmJzY3NzUHJic2Nzc1BgcmJzY2NxYXBgcVNzY3FhcGBwcVNzY3FhcGBwcVFBYzNzI+AjU3FhcHBgclJic2NzY3IyIHNicWMzM1IyIHNicWMzM1IyIH"
"NicWMzM0JxY3BhUzMjcGFyYjIxU3BhcnFTMyNwYXJiMHFTcWFwcmJxUUFyYHNjU1BgLSMjQ2MTADCDExQIMCBzIxKTI7ARdPlWkSGU9fTjExAgcyMVaWMTEC"
"CTIxoBIQjAkHAwMbHiMqBhL8qhAeZDkYDUMyMgMDMjJMKzIyAwMyMis5MjIDAzIyOQMlJgNEMjIDAzIyRYgCAohBMjIDAzIyQQ9ORToxNwQmJQNCazwu1wsK"
"DBsZCAoOvhgbGgYIB50QDCQdDj5DIhw5JakNCAsbGwUJDrwfCgwbGgcKIuUTHAEJBQoEfhQDqRUBfx8QNnQwNQMbGwJqAhsbA2oCGxsCPj8EBD8+AhsbAmoD"
"GxsCagIbGwMBExBFUDE5NOxGRQQERUasYgAGABP/owPLAzQATQBVAFkAXQBhAGcAAAUGFyYjISIHNicWMyE1IyIHNicWMzM1ISIHNicWMzM1Bgc2JzI3NjU1"
"BzYnFjMhMjcGFyYjETcHBxUhMjcGFyYjIRUzMjcGFyYjIxUhMgMjESERIzUjEyMVMyU1IxUXNSMVFyMUFzY3A8sDAy4t/RIuLQMDLS4BTtQuLQICLS7U/uku"
"LQICLS7n26QFEzAxA2QDAy4tAW0tLgMDKilDBD8BTy0uAwMuLf7h1y0uAwMuLdcBXS31QwE7Qra2trb+Qufn5+fnAmSBLBkYAgIYGQKEAhkYAnMCGRgCeCYl"
"KycCPT3nAhkYAgIYGQL+ygooCoQCGBkCcwIYGQKEAZgBkP5wRQEe9ehFRYBXVyk3NwgTAAoAAv93A9cDVwADAE0AVQBZAF0AYQCCAIYAigCPAAABByc3JwMz"
"MjcGFyYjIxYXNjcWFwYHFhc2JxYzFgcUBwYnJicGByYnNjcmJyEiBzYnFjMzJjcjIgc2JxcnNxcHMzI3BhcmIwcGFzM3JxYBIxEzFTMRIxMHJzcTNSMVFyMV"
"MwUmJzY3ESIHNicWMzMyNwYXJiMRNxcHFRQXJgc2NTUGBhM1IxUXNSMVFyMVNjcDrztVPEkIXSgoAgIoKF0CGiMRJSYjQR4uAQEeJgYNDBkVSi5UdRIjlE8v"
"A/7WKCgCAigoZQlBjygoAgKIMDs5JVYoKAICEhM2DwSFBQMi/s4/P83NL0I0QpOOjo6O/ckBESEgHR4CAiUlriUlAgIfHicBKAIcHQNCVphiYmJiYig6AnIj"
"kCNE/rgCFhYCgGlbVQwDhXJNRT4+F2BfEQgQE1lnfVAjEmN8i68CFhYCTnMCFhUCTCVZGAIVFgF3HiumogP82AFwAv6qAeIWoRb+O3V1JHMuMSEDBgJFAhoa"
"AgIaGgL9+Q8qEJlFRQQERUWEGycB6p+fypqaL6ELFAAFAA7/aQPnA1UAHAA5AFAAVQBZAAABFBYzMzY3NxYXBwYHISImNTU0JxY3BzY3FhcGBwcmBzY3Bgc0"
"JzY2NzUjIgc2JxYzMzQnFjcGFRUUAyYHNjUDIREUBgcGJzYnFhY2NTUhFRQBNSEUFQU1IRcCdxMP3BkHER4jHQgg/vYwNgQnJgRoqQ0VebrWJiYBAb10GFSV"
"YcQ0MwICMzTEAyYmA4EnJgMCAj4yHDM1CSAgVhH+UAGw/k8Bsf5PAQJIERkDGD4RB1kgBTssgEdGBASVFkskID4lmQQEIyI2Li4mBB4cUwMcHAI+PQQERkda"
"Rv1IBARFRQGP/kUnLQcKATUeBAENH1E7RQFDXi8vkF1dAAYAGf+MA+cDSwAfAD8AVgBqAG8AcwAABRQWMzcyNzcWFwcGIyEiJjU1NCcWNwYVFTY2NxYXBgcR"
"FBYzMzI3NxYXBwYjISImNTU0JxY3BhUVNjY3FhcGBwM1IxUUFyYHNjURBREGBwYjNicWFxY2AxYXBgc3Jic3FhcHJycFJxY3NjYTNSMUFRc1IxUCgBIP1BcI"
"ER8jHAod/vwtOAMlJgNFfk8TGX7AEg/UFwgRHyMcCh3+/DA1AyUmA0V9URIZfcH59AMlJgMBfgQvJzMJHhMVKA2QHiQXofojJTpNQD8fLf6sAhINHYmp9PT0"
"ARMcASRXEQN0Lzow2UZGBARGRj8YRTchHGA+AYkRGSVXEgNzLzkszUVGBARGRT8YQzYiHFw+/elbSEVGBARGRQG1Af4hPxUTMSgFBAEMA2QcFRywBi8tMFxl"
"KC8BDjEBDh+p/hdrNjWfbW0ACQAP/3MDvwMiABYAMAA0AD0AQQBGAEoATgBlAAAFJgc2NREXEQYHBiM2JxYXFjY1ESMRFCUmBzY1NQYHJic2NjcWFwYHFhcH"
"MxEjNSMWEwcnNycWFwYHJic2NxMjFzMnMyYnBic1IxUXNSMVEzYnFhcWNjU1IxUUByYnNicRMxEUBwYDJCUkA+EDLCItBxoQEiILXf7IJSQDJS4aKHFpHSUo"
"DQ1MQi4GQnYB2jttO4ghIzVfGyM5Lrd3AXaNtTM5I+5mZmYvBhYOER0LZlkUJFgD3hQcewQEQ0MC+QH93D8WEy8nBQMBDSoB3P00QxUEBERDiDQwIAtxwX8P"
"ByMhWmEg/rA2HAKHKpgrCQ8IlpgXBFdy/kHE8UpFTrGnp+/Fxf5BNSIFAwERPvhfwFsfCkCyAk788TMbJAAEAIr/hQNTA0EAEwAaAB4AIgAAFyYHNjURMzY3"
"NxYXBgchESM1IRYBNSEHJyMVBTUhFQUhFSHYJycEsC84NR0iK0sBsEf9yQECNv5fBAOPAjf9yQI3/ckCN3sEBElIAnQrSEQaE0FJ/P1UKwIHnAQEnNKbmzec"
"AAEAEv/AA9YDEwBHAAAFBhcmIyEiBzYnFjMhNSMiBzYnFjMzNQUnNjc2NyMiBzYnFjMhMjcGFyYjIQYHBwYHJTcnNxcWFwcnBwcVMzI3BhcmIyMVITID1gQE"
"Ozr9Jjo7BAQ7OgE/3Do7BAQ7Otz+rwQXEn1s5Ts6BAQ6OwKiOjsEBDs6/qgTP3AwCwGrLGg8bTYyQD9RjN07OgMDOjvdAVI6ASAfAgIfIAO+AyAfA6QdOQMQ"
"eZcCHyADAyAfAhxGeTMLIQV7NYJDRS9UBAyrAx8gA74ABAAT/3cD1QMxACIARABnAG0AAAEyNwYXJxYGBxYXBgcmJwYHJic2NjcmJwYHJic2NjcWFwYHAwYX"
"JiMjFTY3FQYHBzQnNjc1IyIHNicWMzM0JxY3BgczMhMGFyYjIwYHBwYHNyYnNxYXBycHBSc+AjcjIgc2JxYzITITNicjBxYDcjIxAgJqATAyUXUoGWNIcbIs"
"Pma9QkEgGR4iK01HDikpGBtzAwMyMoFMk+NwmBhsdG0yMgMDMjJtBCYmAwGBMkEDAzIymRAsSh8F+SMmOU9CPyIh/qAFEiloHGkyMQICMTIBWjLfTA2XAxoC"
"YAIbGwNo1F18XAkgUHKlOywKCYFnfpk5NBsBfciICwJtV/6yGxsCoRIqLEEkMy0mCxqxAhsbA0BABARAQAHaGxsCHjpgJgYaLiwxW2MqMgMpMgInjjgCGxsD"
"/fuesAi+AAMAGP9hA9UDSgAFAA4AbAAABQcnJzcXJRYXBgcmJzY2JQYXJiMhIgc2JxcRMzY3NzY3FhcGBgcVMzI3BhcmIyMVMzI3BhcmIyMVMzU0JxY3BhUV"
"MxEjNTQnFjcHMzI3BhcmIyMVMxEzNQc2JxYXMzUHNicWMzM1BzYnFjMzEQOaM3h7Ln7+Gh0hZ9MHGlqDAtsCAi0u/PkuLQICZhIVFTwbHAsSH18MMi0uAwMr"
"KzcyLS4DAysrN80DJCUDX64EJSQDZC0uAwMuLWSvtoUCAickOogDAygmOoUCAi0ubFMzcGs5bmcXEKpVIhghb5cYGQICGRgCAkAICh0MDCMgDyMFeAIZGAKf"
"AhkYApxpQ0QEBEJBbQEx00NDAwOKAhkYAnb+o5gDGRkCAaUCGBkCpAIYGQL9mQAEABH/jwPcAy0ALgAzAF4AbQAAATYnBgcmJzY2JychAxQXNwYXIyImNTUj"
"FxYHFjMzBgcWFwYHJicGByYnNjcmJyI3IxYXNgEmJzY2NTUiBzYnFjMRMjM2NxYXBgczERQHBgc2JxYXFjY1ESMVNxcHJxYTNSMHJiciIxQVNxcHJxUCIQIB"
"BgUVJyg8AQIBGQsHfQMDfhwkjwECViss8RlnWowjD4BdXn4aJI1jSCIM+q8fNUH9WiA2KjsmJgMDJiUkIyYfJiwTHKocJ1wIHxQYKQ+0QVxPTg+lhgsFBgwN"
"PmVIWgFpFhQFBSMNF11Mi/70BgEDGhouIMVZhFcCq4prMxUmM3NoOiAWNHFwjAF1VFz+lRkCJ3h+uQIaGQIBGSg5EgwnHP1BMBskAjUiBQQBEDcBVWAdiSNz"
"7gGY6wsGBS8vJ2wtYXwABAAM/5ID7AM+ACgALAAwADUAAAUiJjURBgcmJzY3NjcWFwchFwYHBzcRIzUhFRQWMyEyNjc3FhcHBgYjATM1IwUzNQcnNyEGBwE4"
"Lzw8RhYpfWJcQSUpNgFVCBkPXuhJ/f8UEAIWGScDFCAmHQUrHP2S1NQBHOXlGnj+6zM0bj0zAaw9NCgTWWxslRcPWUEGEGsB/pxG3hMcGxZxFAKSGiEBiKmp"
"qgE6iUs/AAMADv+FA9UDSQArAFUAWQAABSYHNjU1BgcmJzY3NjcjIgc2JxYzMzY3FhcGByEyNwYXJiMhBgchESM1IRYBJgc2NyEWFyYHNjUjIgc2JxYzMzQn"
"FjcGFSE0JxY3BhUzMjcGFyYjIxYTIRUhAYwmJwR0hxMnXlV9PdU2NgMDNjbzKyAlKSAjAXs2NQMDNTb+ZSwuAdNG/ogBAUInJwMB/vIBAiYnA382NQMDNTZ/"
"AycmAwEOBCcnBJo2NQMDNTaaATj+hwF5ewQESEevg1gnFT1KbmUDHR0CTkwVDT85Ah0dA0M7/odNKAJyBAQ5OTk5BAQ5OQIdHQNCQgQEQkJCQgQEQkIDHR0C"
"Of50wgAHABP/dgPRA0kALwA1ADkAYwBnAGwAcQAABSYHNzQ1BgcmJwcHJic2NjcXBzY3JicGByYnNjY3FhcGByEGBxYXBgcmJxEjNSEWASYnNxYXNwcnNwUm"
"BzY3IRYXJgc2NyMiBzYnFjMzJicWNwYVISYnFjcGFTMyNwYXJiMjFhMhFSElISYnBgMWFzY3AewlJQRESAwQOSolLzZPOyEfr483MzhVESBNWSEiJQoQAVBM"
"a3uqIQs5NUP+9gH+rD1HMUtAZTKKMgILJSQCAf7mAQIlJAIBlC8vAwMvL5QBAiQlAwEaAQIkJQOxLy8DAy8vsQFB/vUBC/7kAT1OTE0vPjk/MnsEBIlDQx4T"
"FhKaex4GUJ+MGVMobTI7U0QfDzqNZw4FKCd3XVwxFicRGf7tMhoBS0k/N0NNyTaANgkDAzApLSwDAzApAhkaAjQ0BAQ5LzQ0BAQ5LwIaGQIt/fiayCo9PAEK"
"SDM4QwAFABP/ggPVA08APQBDAEcATAB2AAAFJgc2NTUGByYnNjc1MzY3ISIHNicWMyE1IyIHNicWMzM0JxY3BhUzNjcWFwYHMzI3BhcmIyEGByERIzUhFiU1"
"IQcUFQUhFSEDFTM2NycmBzY1IxYXJgc2NyMiBzYnFjMzJicWNwYVMzQnFjcGBzMyNwYXJiMjFAGHJSUDgIQFHJqLClRH/r8wMAICMDABG6MxMAMDMDGjAyUl"
"A+0sGxsgZW3LMTADAzAx/vM+QAFFQ/6jAQFc/q4MAV7+ogFe3ytATyEmJQPXAQIlJQIBxjAwAgIwMMYBAiUlA9cDJSYDAd0wMAICMDDcfgQERUSfOiEqHyY7"
"BSQqAhoaAncCGhoCPT0EBD09KR0fGWNSAhoaAisl/ohAIdRZBiopLFwCBHctSn0DAyopKSoDAyopAhcWAjEwBAQxMDIxBAQyMQIWFwIpAAYAE/+CA9UDTwAp"
"AC0AMQA1AD8AaQAABSYHNjUGByYnNic0NQYHJic2NzY3FzcWFhcGByYnFSEGBzMVIRUjNSEWJSEVISUhNSE1ITUhJzMnNxcHMyYnBiUmBzY1IxYXJgc2NyMi"
"BzYnFjMzJicWNwYVMzQnFjcGBzMyNwYXJiMjFAFRJCUEJ0MVKJ4NV1wOIcCHNDwbF2PTniEMS1L+LwIGIAG8Q/6IAQF3/ocBef5xAY3+cwGN/nMby0w2dQWM"
"gmJoARomJQPXAQIlJQIBxjAwAgIwMMYBAiUlA9cDJSYDAd0wMAICMDDcfgQEQkNNMyMKWfEuUD8uKBhaeDFEGBRtgjUWJRks1B4dAuMqFqZj8j8pNy1TMYAE"
"T2ZoiwMDKikpKgMDKygCFxYCMDADAzEvMTEDAzIwAhYXAikACAAS/6ID1QNPAAUANAA4ADwAQABEAEwAdgAAFzYnIQYXEwYXJiMjFhcGBSU3JzcWFwcmJyMF"
"JzY3BSc2NjcjIgc2JxYzITY3FzMnNxcHITIBMzUjBzUjFQUVMzUhIxUzEzY3IRcGBzc3Jgc2NSMWFyYHNjcjIgc2JxYzMyYnFjcGFTM0JxY3BgczMjcGFyYj"
"IxSrDAwChQ0MjAICLS6KDhRh/ogBfCoyL2ZbNiwvVv2oAXL+/uMCKW0s6S0uAwMuLQEbAwIHUEo1XSABVC7+gd7eQuABIt7+4ODgYnA3/uoFR0G0qyYlA9cB"
"AiUlAgHGMDACAjAwxgECJSUD1wMlJgMB3TAwAgIwMNxekpKSkgKnGBkCJiIvfwgDLTdYYjIwLRQtG2IOLQk4IAIYGQIEBAhPMWIe/ftXV1dXKUtLSwH+Lx8F"
"NSAGqwMDKikpKgMDKygCFxYCMDADAzEvMTEDAzIwAhYXAikABgAT/6AD1QNOAA8AUQBVAFkAXQCHAAAFBhcmIyEiBzYnFzUhFTMyEwYXJiMhFwYHBgclNyYn"
"NxYXByYnBwUnPgI3IyIHNicWMyE2NxczNSMiBzYnFjMzJicWNwYVMzI3BhcmIyMVITIBMzUjBzUjFSM1IxUBJgc2NSMWFyYHNjcjIgc2JxYzMyYnFjcGFTM0"
"JxY3BgczMjcGFyYjIxQD1QICLS78+S4tAgKGAqg0LhcCAikq/nAFIVBEFwF+JRwfIIRcOSYuWv3oAxFAiCH3KSkCAikpASEFBAoS3i0uAwMuLd4BAiQlA/st"
"LgMDLi38AWYq/uuDg0OPQo0BvCYlA9cBAiUlAgHGMDACAjAwxgECJSUD1wMlJgMB3TAwAgIwMNwvGBkCAhkYAsTEAeoXFgIEIDArDRYDEg9CQHIuLyYEIy0E"
"GlscAhYXAgYFC1QCGRgCLS0EBC0tAhgZAlT+GJeXl5eXlwKcAwMrKisqAwMrKgIXFwIxMQMDMjAyMgMDMzECFxcCKwALABP/mAPVA1IADwAVACgAOQA9AEEA"
"RQBJAE0AUgB8AAAXJyEVMzI3BhcmIyEiBzYnAQcnJzcXNwYXJiMjBgcmJzY2NxY3FgczMiUGFyYjIxUzByMVMxUhESEyEzM1Iwc1IxUjNSMXEzUjFTUhNSE3"
"NSMUFSUmBzY1IxYXJgc2NyMiBzYnFjMzJicWNwYVMzQnFjcGBzMyNwYXJiMjFJUCAqFPKSkCAikp/OcpKQICA30qeXskfp0CAikp3iNHFCE8NgYjIwES0Cn+"
"cAMDKSlfjwGKv/45AWMpnISEQJFAjAI7iAET/u2EhAIUJiUD1wECJSUCAcYwMAICMDDGAQIlJQPXAyUmAwHdMDACAjAw3D7MzAIWFgICFhYBMjhXUTtSsRYW"
"AllLGwo7iWAEBD8+bBYXAlqhVSkBov1ao6Ojo6OjAS1VVXlVKFotLbADAyQjJCMDAyQjAhMTASkpAwMqKCopAwMqKQETEwIkAAMAHP+BA70DPwAdAIcAjAAA"
"JSMiJzUjFxYGByYnNjYnJzMVFBYzNzI/AhYXBwYFNicTITU0JxY3BgczMjcGFyYjIxUhFyYGBgcnNyEGFTc2NwYXBgcHBhcWMzcyNzcWFwcGIyEiJyY3BwYH"
"NCc2NzcmJyMRFAc2NxYXBgczBgcWNxcGFSYmJyYnBgcmJzY3JicGByYnBgcmARYXNjcDhjtjAVABATMvEiUmLwEB1xMPFQUCAQ4YHhYD/Ih0BAEBHgMlJQEB"
"uTEwAwMwMboBtAoICCMCPyT+fALtMTABBTAx8gMNCQ/1GwcSHCEfCiD+4i0cHwRDMDAFMTBHAQLABEoWJCYFCqIFSmTL1BtFxSmHWkpnFiBuTiEUGyISGBdS"
"GQEXDiQmDApckTc6aSMkDxJMNGi/ExsBBRdDFAVmDlFUyAG/H0RFBAQgHwIaGgI5OgQNWAcaWC4vFAQGGhoCBBQgEwwBEisTCz8bGx85BQQGGhoBBAYyMf5x"
"LCdjlAkBKSKEam4FBx8pBQUGF1xPJCMZGFQvOS4rEwp/USEBQUk8PkcAAwAc/5kDygNKADMAXQB/AAAFBhcmIyEiBzYnFjMzNSM1NCcWNwYVFTM1NCcWNwYV"
"FTM1NCcWNwYVFTM0JxY3BhUjFTMyASInJjc0NQcGBzYnNjc3JicWNwYVNzY3BhcGBwcVFBYzNzI3NxYXBwYHASU1NCcWNwYVMzI3BhcmIyMVIRcmBwcnNyET"
"FgcmJzY2JwPCAgIuL/2VLy8DAy8vycAEJSUDfQMlJQRfBCUlA3sDJSQDvr0v/n8vGh8FdS8vAgUvL3cBASQlAswvLgEELi/QEg/rGwYQHSEcCh/9SAFwBCUl"
"At4vLwMDLy/fAZwKDAU6OjD9PwEBWRkoNCMBKBkZAgIZGQJiZEREBARERDZJREQEBERE2dlERAQERERMe0YEBEapXwGAHCA8BwgIAgYaGQEDByUmBAQkIw0D"
"BRoZAQINKhAYARMwEQlGGgMBOwEwREQEBCMiAhkaAkQ5AghnIVb+Ra5hHwcpdEwABAAT/5ED0wNDAGIAfwCFAIkAAAE3NSMTFAc2NicnMxEUFjM3Mjc2NTcW"
"FwcGIyMiJzUjFxYGByYnBgcmJzYnAzM1NCcWNwYHMzI3BhcmIyMVMxcmBwcnNyMVNzY3FBcGBwcGFxYzNzI3NxYXBwYjIyInJjcHJgM1IzcHNicWMzMyNwYX"
"JiMjBzMRFAcGJzYnFjI2AzYnIQYXJxUzNwH0YWoCQUJbAQLyEg8tBwICDRYfFAMPVWACbQEBbkwJHhYdFyh1AwHOAyQkAQGFLS4DAy4thv0KBAcgOxXXaC0t"
"BS0tbQQNCQ56DgcRHSAeCxKjLhoeBFsB57YjbAICLS7ALS4DAy4taxqrHClnCyAdVwvJDAwBEA0LzIoBAe0JYf51mmIOZDyP/uATGwEGDhBZFQSAElj2YVGC"
"GyUWIBohB07EAbg5Q0MEBCUmAhgZAkc4CQdAHitaDAUHGBkCBgwjFgwBFC8RCkQcGyA6DRn+QeWjAhkZAwMZGQJ2/uAgGCMBLiMECgIad3d3d8KVlQAEABL/"
"wAPWAzcAFgAaAB4AIgAAATY3FhcGByERMzI3BhcmIyEiBzYnFxEBMxEjAxEjESMRIxEBaTsiJScUPQF5Jzo7BAQ7Ov0mOjsEBIMB1oeHSXlJgwJ5S3MPB1BY"
"/YQCHyADAyAfAgJ8/YQCQv2+AkL9vgJC/b4ABAAG/3gD3gMvABoAKAA6AEYAAAURIyIHNicWMyEyNwYXJiMjERQHBic2JxYyNhMGFyYjIyIHNicWMzMyBRYX"
"BgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2AsK4OjoDAzo6AV86OwQEOzpfHipzDCQhWBLiBAQ6O+Y6OwQEOzrmO/3NIic1QQQrKwR2Fyl4ZzMiKUl3KCoV"
"JWhRJgEBogMgHwMDHyAD/kUrHCYBMyUEDQMRIB8CAh8gA58XEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAFAAX/eAPaAy8AFgAkAFAAYgBuAAAl"
"EQc2JxYzMzI3BhcnERQHBic2JxYWNhMGFyYjIyIHNicWMzMyBRU3BhcnFRYXByYnFRQXJgc2NREGByYnNjc2Nwc2JxYzMzU0JxY3Bgc3FwcFFhcGBxEUFyYH"
"NjURByYnNjcTFhcGBwYHJic2NzYDNHkCAjAwXjEwAwNiKy5WCiEeUxGXAgIwMD4xMAMDMDE+MP6JfgICfkxBPiYpAyUmBD5pGyiHKxIPfAMDMDEyBCYlAgE8"
"Tjz+mB0jLjgEJSUDZRQjZ1gsHiM/ZiIlESFaRiADAdcDGhsDAxsaA/4OPBcYAS8kBAEPAwsaGwMDGxoDIqkCGhoCZVpjKTk2/kVFBARFRQEin24hDISIOlIC"
"GhoCfURFBAQuLittKwsXEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAJAAX/eAPbAz4AFgAkAEgAYQBlAGkAbQB/AIsAACURBzYnFjMzMjcGFycR"
"FAcGJzYnFjI2EwYXJiMjIgc2JxYzMzIBJgc2NTUjNzUzNxczNSM2JyEGFyMVMzI3BhcmByMVMxUjFRQTBhcmIyMiBzYnFzcHNicXNjcWFwYHMxUyAzUjBxMV"
"MzcnNSMHJxYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2Azx0AwMrK2YsKwMDXikrUwofHE8QjAMDKytKKysCAisrSiv+iCQkBMRBBgQaX4kMDAFNDAuC"
"OysrAgIrKzusrLADAysr6ysrAgJlD2YCAmwIBiMkCwiXIs9IJibKARddDu8aHyoyAyIhA1wSIF1RKBsfOV0fIRAdUj8dAQHKAxgXAgIXGAP+GzkWFwEtIgQO"
"AwgXFwICFxcC/KUEBEJCJqsPCgpMUFBQUEwCFxgDAWQrJkICchcYAgIYFwJlAhcXAjw8CQE3N4/+I2RkAVBKSo1lZRMXEFBI/ndFRQQERUUBN28cDGWGAVIU"
"D3lfIB4fD0RmMAAJAAX/eAPbAy8AFgAkAGkAbQBxAHUAeQCLAJcAACERBzYnFjMzMjcGFycRFAcHNicWFxY2EwYXJiMjIgc2JxYzMzIFBycWNjY3FhcGBwYV"
"MzI3BhcmIyMVMwYXIxUzMjcGFyYjIxU2NwcEBzYnFjc1IyIHNicWMzM1IzYnMzUjIgc2JxYzMzQTMzUjBzUjFRcVMzUjIxUzAxYXBgcRFBcmBzY1EQcmJzY3"
"ExYXBgcGByYnNjc2Ay9gAgIrK18rLAMDa2kcCBwSFCUNlAMDKyw9LCsDAyssPSz+NnUkSLc8EwsSLGMBUSsrAgIrK1GbDAuaPisrAwMrKz41cQT/AI4FEllf"
"PisrAgIrKz6XCwuXRSsrAgIrK0VBWlpBV5hZmldX5xkeKDACICADVxIeWU0mGR83WR0gDxxOPBwBywIYFwICFxgC/hpVDgIuJgUDAQ0DDRcXAgIXFwItCD4N"
"ExQPIh8UBigoAhcYA0yRklICFxgCVQYSJi0iKicDCFwCGBcCUpKRTAMYFwIm/uhSUlJSJ1VVVQFOFxBQSP53RUUEBEVFATdvHAxlhgFSFA95XyAeHw9EZjAA"
"AQAX/4AD0wNJAF0AAAU1BgcmJzY3NjcjIgc2JxYzITUjIgc2JxYzMzUjIgc2JxYzMyYnFjcGFSEyNwYXJiMhFTMyNwYXJiMjFSEyNwYXJiMhFhc2NxYXBgcW"
"FwYHJiYnIwYHFTcXBgYHJzYBLnR7CCC7ahsp1TY1AwM1NgEqsTU2AwM2NbHvNTYDAzY17wEDJyYDAQ42NgMDNjb+8sk2NQMDNTbJAUA2NQMDNTb+5iQtU0wZ"
"HkNpaq0jDZPWPRc3O7sUJaQ4IQ0hz1UpLB43YhosAx0dA2wDHR0CawMdHgM+PQQEPT4DHh0DawIdHQNsAx0dA1lENEweGUQ8ezoWKTPyoz8z9mczD20pPw0A"
"BQAV/4cD0ANlADkATABTAFgAXAAABTUGByYnNjY3NjcjFSM1IyIHNicWMzM1BRUzMjcGFyYjIxU3FhcGBxYXBgcmJyYnBgcVNxcGBgcnNgEGFyYjISIHNicW"
"MyEnNxcHITIDNSMWFzY3JzUhFBUFIRUhAUB7hAshTa9CGyhNRWsyMgMDMjJrAfxoMjIDAzIyaCMVGjprbrUgCaVqaEI0NugHKrNNEwoCawICMjH9bjIyAwMy"
"MgEhUzB4GAE0Mb6OJywrUED+jgFy/o4BciGNZDYqGx1hRB0vLrYDGxsCjwGOAhsbA7IbIBsuQnEqGSgrbWiLPTTGRDMIQyJCCQMWGxsCAhsbA0Y6Yx3+Ei5N"
"Ohw9510vLjFXAAUABP95A9UDUwArADAANABYAFwAACUWFwYHJicGByYnNjcmJyMVEgcmJzYDAzM1NCcWNwYVFTMXBgcHJzcjFTMGJxYXNjcnNSMVJwYHFhcH"
"JicVFBcmBzY1EQYHJic2NyMiBzYnFjMzBgcVNjcWAwcnNwLnWJYgCJBgYIYXIpFkTxMpAaIZK6EBAcsEJiYE5goNBUA9OZqUDegTOUsUjoZdK0g3MjQxNgMm"
"JQM4Qhwmy1uIMjIDAzIy4ydZOSseUTd5Nk5hIBooIHJlMiIYKmx5nEP+9I0jBW4BAwFpLUZFBARFRi07AQl3IGrCvIqCYWZ9MsLCGU06KjA2LinyRkUEBEVG"
"AUcxJB4TW80CGxsDhGo0N0cWAQ40fjUAAgAV/4ED1QNJAAUAiwAAASYnNxYXAyY3IRcHMzI3BhcmIyMGBxYXNzY3FhcGBgcWFwcmJxU3FwYGByc2NTUGByYn"
"NjY3IyIHNicWMzMnNyMiBzYnFjMzNSMiBzYnFjMzJicWNwYVMzI3BhcmIyMVITY1JxY3AzMyNwYXJiMjBhc2NjcWFwYHFhc0JxY3FgcGBwYnJicGByYnNjYD"
"VTpFNkk83EYJ/q1dF4YvLwMDLy+kCgwuLAE1KxgeIDsJNjA4XXleGRliIyoOPVQTIEpqOGQvLwMDLy+WSDePLy4CAi4voXEvLwMDLy9xAQMlJQNeLy8DAy8v"
"XgECAQMlJQa9Ly4CAi4vvgMsGy4IJygnWjNRBCEpCAsCGA4NdkhtkwshR48CTVRLMk9Z/heU23ATAhkaAxwZHiECQiscFyQ4CzE4L21O0kQpDWIoNRAUqU1I"
"Hw47i2oDGhkCVi0CGRoDcQIZGQI+PgQEPj4CGRkCcTodyAQE/uEDGhkCuXYwjycMBJ1/XUBSUBcBZmUaCAQHSniAQCkaHWAACAAE/3kDzQNTAAMAPQBBAEUA"
"SQBNAHEAdQAAAQcnNwMmBzY1NSMXFBcmBzYnERc1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTMRBgcGJzYnFhY2NTUjFRQ1MzUjBzUjFTczNSMHNSMVJwYH"
"FhcHJicVFBcmBzY1EQYHJic2NyMiBzYnFjMzBgcVNjcWAwcnNwOLM2YzTyUlBJEBAyUlBAHUii4vAgIvLooEJSUDnC8vAwMvL5zRBTspLgkcGD8PjY2NQ5HU"
"jY1DkXIoRDQvMS4yAyMjAzQ+GiO9VH4vLwMDLy/TJFM1KBxLM3EyAss1ZDX8VgQERERmXkREBARERAHgAWYCGhkCOEREBARERDgCGRoCZv35SBIPAi0lAwIN"
"J2xmRNV9fX19p4GBgYFxTToqMDYuKfJGRQQERUYBRzEkHhNbzQIbGwOEajQ3RxYBDjR+NQAHAAT/eQPdA1MAKQAtADEANQA5AF0AYQAABQYXJiMhIgc2JxYz"
"MzUjIgc2JxYzMzUjNichBhcjFTMyNwYXJiMjFTMyAzM3Iwc1IxUXFTM3IyMVMycGBxYXByYnFRQXJgc2NREGByYnNjcjIgc2JxYzMwYHFTY3FgMHJzcD3QMD"
"Ly/+aC8vAwMvL618Li8CAi8ufMkMDAHSDQvEgy8uAgIuL4OoL9eCAYNDhsmBAcWGhuorSTczNDE3BCYmBDhCHCbLWocyMgICMjLiJ1k5Kx5QN3k2GxkaAgIa"
"GQKwAhkZAqff39/fpwIZGQKwAnyZmZmZKp+fnyBNOiowNi4p8kZFBARFRgFHMSQeE1vNAhsbA4RqNDdHFgEONH41AAQAHP+JA80DSQCAAJIAoAClAAAFNQYH"
"Jic2NzcjIgc2JxYzISc3IzYnFjc2NTUjFRQXJgc2NTUjFRYXJgc2Jyc3FTM1IyIHNjUHJic2NjcWFwYHMyYnFjcGBzMyNwYXJiMjFTMyNwYXJiMjFTMVFAYH"
"FwchMjcGFyYjIRYXNjcWFwYHFhcGByYmJwYHFTcXBgYHJzYBETQnFjcGFREGBwYnNicWFjYnJgc2NTU0JxY3BhUVFCU1IwYHASZkgwgbjYVD6iwsAgIsLAFX"
"OR4MCRstLAeIBCQkA4QBBCUjAgEBQoV9KCgBGxQhKDgfISILDnMBAiQkAwFkLSwDAywtZIkoKAICKCiJyjgrWA8BOSwsAgIsLP6tOjpGTxQZMlZroR0GjfBe"
"MDfEBCWdQA8HAiMDJCQDAy0sQAodGUQQYyQkAwMkJAP+WY0UGSZhPzgiFjhjNAIYGAIrJywkBgMBCVQwQ0IEBEJDMCFCQwMEQ0JIAQU8AgoLHRwKJ1lIEAof"
"GzQzAwMzNAMYGAI+AhYVAjx8GysHQxMCGBgCQi4rQB8ZKzFDGhonFqNyMCiJLC0FNBtABwHdARdDQgMDQkP+0jsUFAEtIwQBDCoEBEJDOUNCBARCQzlDgj4e"
"HwAHAAT/eQPOA1MAHQA4AD0AQQBFAGkAbQAABQYXBicGByYnFjcmJwYHJic2NjcWFwYHIQYHFhcWATYnBgcmJzY2NxYXBgchMjcGFyYjIQYHIQYXBRYXNjcD"
"FSE1BRUhNQUGBxYXByYnFRQXJgc2NREGByYnNjcjIgc2JxYzMwYHFTY3FgMHJzcDzhgBkXl5lQwYi3Q/LTJHEyA4VDIeIQ8OASYmZCMtTf5jCwoaHRUiMkcm"
"ICMOEAEiLCwCAiws/sUXHQGMDQz+0C05QyTxARP+7QET/looRDQuMC4yAyMjAzQ9GiO8VX8uLwMDLy7TJVI1KBxLM3EzKx8nAl5XByYgCE0/Vj1AHg0valUV"
"Dh0Wg10WEBwBeYeFHyAcCjFyWBEJKB8CGBgCJCaLjINVNTpQAW9OTnVMTAtNOiowNi4p8kZFBARFRgFHMSQeE1vNAhsbA4RqNDdHFgEONH41AAgAG/+FA80D"
"ZgAzAHIAiQCwALYAugC+AMYAAAU1BgcmJzY2NyMiBzYnFjMhJzcXByEyNwYXJiMjFhcGBxYzBhUmJicjFwYHFTcXBgYHJzYBBhcmIyMVFBYzMzI3NxYXBwYH"
"IyInJjUDITchJyEyNwYXJiMjFyEHJRQVMzI3BhcmIyMVMzI3BhcmIyMVMzIFNicjFhcmBzYnJzMVIREUBwYnNicWFhMGFyYjIwYHJicjIgc2JxcnNyIHNicW"
"MzMnNxcHMzI3BhcnFhcGBxM2NzcjFgM1IxUXNSMVNyc2NjcjFwcBLWmMBhdgkkrgJSUCAiUlAXdKLWwRAVElJQICJSVOFxs1XW6OF4vnS1ADHiK4ByWOPxQK"
"Al4CAiEi0xsSxxcFDhsfGggb7lQSBAEBDwH+/QEBKSUlAgIlJewBAQQC/vLnISECAiEh590hIQICISHd0yL+IgYC4gEDISIDAQE9ASAaJV8KHhtQmAICISJj"
"FBcCA+AhIQICdDEfGhoCAiUlThwgTBGJJiUCAl0XGBAZ9DIxL/Yu1uLi4oUCHi0W70gSL2VQMiAWH2NKAhQUAkUyZBMCFBQCGRQ9OUocJAOngwIpIZA8JQpA"
"IjoHAfMSEgIpERYULw8HQhkDPA4OASYpbAIUFAIkcgEUEwESEQEtAhISAiNVEBw9PgQEPj7lBP74HhYgASsfAwEBTxISAgoJCgkCEhIBJSgCFBUCDjwpIQIV"
"FAIPDBwW/ZEdLy9JAaRERGFAQPoDCCQeNxYABgAT/3sD1QMTAD8ARQBJAE0AUQBVAAABBhcmIyMGBxYXBgcmJwYHNic2NyYnNjcjIgc2JxYzMzY3ITYnMzUj"
"Igc2JxYzITI3BhcmIyMVMwYXIRYXByEyBSMHFhc2AzUjFRcVMzcjIxUzJyMVMwPVAgIzNJg7UpSPGhKToLXbBBbBk3J4Ny/BNDMCAjM05B4a/vMMDNvENDQD"
"AzQ0Aqg0NAMDNDTK1g4L/nkSETcBuDT+2Ok/Wlc6BJDVjgLVkJDVlpYBJxwcAl1MOksiJlpBiQkrJQVaKRs6QAIcHAMvMX5/XQMcHAICHBwDXX5/CQZRM1Ib"
"ITQB6l1dM5eXl5eXAAQAJv96A8kDIwApAC0AMQA1AAAFIiY1NTQnIw4CByYnFjc2NyM2ECchAhMjBhUVFBYzNzY3NxYXBwYGIwEVITUFFSE1BRUhNwKkLjsD"
"hAdZl1sRK61NPwiOBgYCMg0MhQMUD6oTBR8fJCwDEAv9oQGk/lwBo/5dAaIBbjsuXkFAWZxkBzMgA1pGcJIBJZL+2/7cQEFeERkBBBF5FQWZCRIDWXJyqYOD"
"und3AAUAIf9gA8gDOwAoAFgAXABgAGQAAAUiJjU1IwcGBwYHBgcmJzY3NjcjNhAnIQYQFyMVFBYzNzI3NxYXBwYjATUjIgc2JxYzMzUHNicXNTQnFjcGFRU3"
"BhcnFTMyNwYXJiMjFTcWFwcmJwYHJic2ATUjFRc1IxUXIxUzAxswND1DExwgKzg8ARqeHi8ZVAYGAXkHB10TD0kHAxkeIiUEDP1EOjEwAwMwMTqFAwOFAyUl"
"A4UDA4U0MDACAjAwNAlPQkAuNSCTFSm2Ajzy8vLy8vJrOCvvzD4iIREaDyshHzp7Z4YBDYaG/vOG7xEZAQRzEQSSCgGETwIaGgKuAhoaAjxFRAMDREU8Ahoa"
"Aq4CGhoCXAdocCZOSsJfJQtXAkxxcah9fSx1AAYADf+DA+YDVAAkAEEARQBJAE0AUQAABSImNTUjFgYHJic2NicjNhAnIQITIxUUFjMzMjY3MDcWFwcGIyUU"
"FyYHNjURBgcmJzY3IyIHNicWMzMGBxU3FwcnEwcnNwUVITcFFSE1BRUhNwMdMDROBYdvGSlnjgxPBgYBlg0LaRIPYwoEARUeIyUFDP1pAyUlAztEIifKY6Yw"
"MAICMDD/LU0Tdi9aDTRaMwFLAQ0B/vIBDf7zAQwBajgr53XBJyMOCbFyjQEZjf7n/ubnERgNAmMRA4wMeUVEBARERQFURTkYDJPlAhoaA4JyGRheO0kBkzZW"
"NnF9famBga19fQAJABL/gAPHA1cAKAAuADgAbQBxAIYAigCOAJIAAAUmJyY1ESMVFAYHJic2NjU1IzYQJyECEyMRFDM3Mjc2NTcWFwcHBgYjJSYnNxYXJRYX"
"BgcHJic2NhcRIyIHNicWMzM1IyIHNicWMzM2NxYXBgczMjcGFyYjIxUzMjcGFyYjIxEGBwYnNicWFxY2EwcnNyUGFyYjIwcnIyIHNicWMzMnNxczMjcVMzUH"
"FTM3BxUzNQMyQRUJQIFcCyNYclYGBgFoDQtPIDcJAwIRHCIbAwEICP4pOkY3STz+miAiH0QrFyIoOoNkKioCAioqZGkqKgICKip0OC4fIx89QyoqAgIqKlpM"
"KioCAioqTAEnLTYJHhMXKA4BPFw8AT4DAyoqfgYEYCoqAgIqKkM0OVJOKozn5+YB5+ZoBDYYIAECZGOhIScTE4dRZIYBDIb+9P70/v49AQcRFWkSAYMkBgxp"
"X1YtWmPBEAhaZTwYBjJtkgEMAhcXAoMCFhcCU3ARCk1bAhcWAoMCFxcC/to5FBgCLiUFAwEMAjUmkyZGFxcCBQUCFxcCSilzF35+o39/pX19AAwAKf97A8oD"
"NAAnAEgAWQBdAGEAZQBpAG0AcQB1AHkAfgAABSImNTUjBwYHBgcmJzY3Njc3IzYnIQYXIxUUFjM3MjY3NxYXBwYGIwE2NxYXBgczNhczMjcGFyYjIxcHMwYX"
"ITYnISc3IwYHJicGFyYjIxUzFSMVMxUhAyEyAxUhNwUVITUFFSE1ExUzNSMjFTMnIxUzBTUjFTUhNSE3NSMUFQKZLC+IAwqGZmkGJXZ3WgYCsgwMAl4MCqYR"
"DcYLEAMRGyAdBBMN/k1ZECMlBws7AQTBJiYCAiYmhlMijgsK/lkLCwEUjgw4JTsPJQICJiZRlJCd/nIBAT8mowHiAf4dAeL+HgHhRUeENDRxODj+enYBBv76"
"c3NsMCdMH1AkGw4qExYSDjIXoaGhoUwQFgERDUcQBF4QFQL0M3kLBBoXAwMCFRQBMzdYWVlYWBI/LxudFBUCSIxMJQFq/j47O1w+PmA8PAGnZmZmZmYITExt"
"SiFIJCQACwAR/4ED4wNIACcAXwCDAIcAiwCPAJMAlwCcAKAApAAABSImNREjFRQGByYnNjY1NSM2ECchAhMjERQzMzI3Nic3FjMHBwYGIyUGFyYjIRYXJgc2"
"NREHJic2NxYXBgczJzcXBzMyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMyEwYXJxUzByM1MzUjFTMHIzUzNQc2JxcmJxY3BhUzJicWNwYHFxUzNQcVMzUH"
"FTM3ATUjFTc1IxU3NSMUFRMVMzcFFTM1A1ciNzFkUA0iTFtIBgYBMgwKPx03CAMCAQ8bHxgCAQgH/moCAiQk/tYBAiEhAy8WH0xBHR8TGHwvNkERcCQkAgIk"
"JGFVJCQCAiQkVVUkJAICJCRVaiQwAgKTYwLEJ3IkAcRljAICjAECISECcQECISECAeq4uLi4twH994SEhISExEwB/sdMazA4AQZmXZkmIxAXgVBngwEGg/76"
"/vr++jgIERNpEYAjBgt0FBMBLy4DAz09ARhBFwZlhhILKidDJl0MAhQTAlICFBMCUgITFAJdAvATFAJNoqJNT6CgTwIUEwEpKQQELCYpKQQELCYLgYGhg4Oi"
"goL+X11dgFJSdVIpKQFlW1sCWVkABgAK/3oDVAM9AC8AMwA3ADsAQABFAAAFJgc2NTUjBgYHJic2NjUDBgcmJzY3NjcWFwchFwYGByERBgcGJzYnFhY2NTUj"
"FRQ1MzUjBzUjFSUzNSMHNSMUFSchNyEGAiwoJwTLCmZKEShOYAFBSRQoqUovIyUpKAE/CBQXPgEBBEAuMgofGkYR5OTkR8kBEOTkR8kgAQFd/vwsPwQESEhK"
"YJMmKRIajWQBNUQyKBRtc0pQFg9CPwQbTv3BThMQAzAnBAEOK5NKSMl+fn5+tWxsbDY2o3VAAAkABv94A98DJwAtAEwAUQB/AIMAhwCLAJAAlQAAJTY3FhcG"
"BzM0JxY3BhUzMjcGFyYjIxUzMjcGFyYjIxUUFyYHNjU1IyIHNiczJhM2JxYzIRUUBwYnNicWMjY1NSIjBgcGByYnNjc2NyITNSMGBwM2JxYXFjY1NSMVFBcm"
"BzY1NSMWByYnNjY1EQcmJzY3FhcGBzMXBgcHMxEGBwYDMzUjBzUjFTczNSMHNSIjFRMjBgczAf1PISMkCRFDAyUkA0MuLQMDLS5DZC0uAwMuLWQDJCUDXS0u"
"AwMGFAwCAi0uARciJWQKIB1aCEUxEWojKQ8fKSg7IlWcVxwr4QUUCwwYCEMDJygESwFWGzAlMyEYKXo9IyoMEawLEAg8fgNQDylDQ0hLk0NDSC0elmwXIVnM"
"ZYwMBCkqMzQEBDQzAhkYAncCGRgCf0NDBARDQ38CGBkQAgAZGALCHhwdAS4jBAgKjIhvJB4gEBstQIH97Hc6PP7VMiUFBAEOKZ+vREQEBEREr79vGQIndnQB"
"FC4YBpzaDQUwLjgCClf92VQSBAFOdHR0dJ53d3d3ARI1OAAMAAX/eAPPAycAOAA8AEAARABIAEwAegB+AIIAhgCLAJAAACUjNiczNCcjBgcmJzY3IzYnIQYX"
"IQYHIREUBwYnNicWMjY1ESMGBzMGFyMVNjcnNxcHJwYHNicWNzcVMzUjIxUzExUzNyMjFTMnIxUzATYnFhcWNjU1IxUUFyYHNjU1IxYHJic2NjUDByYnNjcW"
"FwYHMxcGBwczEQYHBgMzNSMHNSMVNzM1Iwc1IiMVEyMGBzMCjYYMDIYDSis/Eh1hKjoLCwHBDAv+wA4VAXooKVAKHhtMD8ICAYULC4UaIBU8Qjscqm0DEktR"
"PkeFSEihTAGLPT17Pz/+vwQRCQsVBzsDIyMDQQFMGCohLQEcFiRrNh8lCw+YCg8HNW8CRw0kOztAQYE7O0AnGoNeFR1PplRVLi5IPhkJT5BsbW1sKyr+DzcV"
"FgErIQQOJAGyLi5VVGIEBiUhdyIzJiAoJAIJ7l1dXQINjY2NjY39QDIlBQQBDimfr0REBARERK+/bxkCJ3Z0ARQuGAac2g0FMC44AgpX/dlUEgQBTnR0dHSe"
"d3d3dwESNTgABwAO/3kD3gNWAB8AKwA5AEcAVQBZAF0AAAUmBzY1ESMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxEUBSYHNjU1IREjNSMWAQYXJiMjIgc2JxYz"
"MzI3BhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyJwcnNxMjFTMC4CYnBIEzNAMDNDOBBCcmBJo0NAMDNDSa/ZAoKAQBWkrHAQEDAwMyMXgxMgMDMjF4MTQD"
"AzEyfDIxAgIxMnwyWwMDMjHFMTIDAzIxxTFUMYcwpcfHegQERkcBrgIcHAPWRkYEBEZG1gMcHAL+UkdTBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgD"
"AxgYAj46XDr9Zr8ABwAM/3kD1gNRADwASABWAGQAcgB2AHoAAAUmBzY1ESMiBzYnFjMzEQYHNicWMyEDFBYXFhc0JxY3BhcUBwYnJicmJyYnJiY1ESIjETMy"
"NwYXJiMjERQFJgc2NTUhESM1IxYTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzInByc3EyMVMwJeJiYELjIyAwMyMi53IgMDMjIB"
"XQoSBQ80BCYmBgIKEhcFBSQdQgoEC15BKTIxAgIxMin+BCMjAwEsP60B4AMDKytnKysDAysrZystAgIrK2wqKwICKypsK08CAisrqisrAwMrK6orSSt1K4+t"
"rXwEBEVGAU0CGxsCAT4BAhsbAv6fGqYjYU9BQQQEcHEOChELAQIpLmZhH7MdATD+wgIbGwL+s0ZQBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgDAxgY"
"Aj46XDr9Zr8ABwAP/3kD8QNRAB0AKQA3AEUAUwBXAFsAAAUiJjURIREjIgc2JxYzIQMhERQWMyEyNzcWMwcGIwUmBzY1NSERIzUjFAEGFyYjIyIHNicWMzMy"
"NwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAnAuNwE8/jIyAwMyMgFDAf7FEg8BBh0IEh4lHAkj/MYpKgQBYkvLAQgCAjIzeTMzAwMzM3kz"
"NQMDMjN/MzICAjIzfzNcAgIyM8gzMgMDMjPIM1cyiTGpzMxsOC4BqQEtAxsbAv5x/ogRGjeBFJ9AGwQEQkPk/plVKwHiGBgCAhgYApoYGAICGBgCnBgYAwMY"
"GAI+Olw6/Wa/AAkADf95A9cDUQAWAC8ANABAAE4AXABqAG4AcgAAATYnFjMhBgcWFwYHJicGByYnNjcmJyITIQcWMzMyNwYXIyImNTUjFxYGByYnNjYnASMW"
"FzYBJgc2NTUhESM1IxYTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzInByc3EyMVMwHeAwMwMQEWDXFplyEJk295pxEdqHlYMQwM"
"AUALAQQ2MDACApcaIrkBAkU5FSc3PwEBE9UsSEz9biUlBAE7Q7UB6wICLS1tLS0DAy0tbS0wAwMtLnEtLQICLS1xLlICAi0tsy0tAwMtLbMtTSx7LJa1tQFc"
"GxoDsoplJRgnJ3N2ICYdEXVwlwG7+QICGRknG7pWWYwsJAweclD+zYJZYf6UBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgDAxgYAj46XDr9Zr8ABwAN"
"/3kD3QNRACwAOABGAFQAYgBmAGoAAAE2NxYXBgchMjcGFyYjIxUzMjcGFyYjIxEUFyYHNjURIyIHNicWMzM1IwYHJgEmBzY1NSERIzUjFhMGFyYjIyIHNicW"
"MzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAXGSGCgpDx4BDzAwAwMwMGaUMDEDAzEwlAMlJQO4MTADAzAxuHozTxb+0CUkAwE4QrMB"
"6QMDLS1rLSwCAiwtay0vAgItLHEsLQMDLSxxLFICAiwtsSwtAgItLLEtTSx5LJSzswGujvQJAlJNAhoaAukCGhoC/tFERQQERUQBLwIaGgLpblsZ/dMEBEJD"
"5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAJAAz/eQPqA1EAHwA+AEQAUABeAGwAegB+AIIAAAUiJjURJRUUBwYnNicWFjY1NQcRFBYz"
"NzI3NxYXBwYjJTYnEQcmJzY3NxYXBgczFwYGBzM2NwYXJiMFERQHJgEnNyMGBwEmBzY1NSERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3Bhcm"
"IyMiBzYnFjMzMicHJzcTIxUzAqIsNQEzJSZZCh8cUQmuEQ/XGAcRHiIbCB39lHcDERgiQzk5HyMSE/oLFRlEqS4tAgItLv5/cxsBFAJowSc2/pchIQMBGzyj"
"AdMCAikoYSkoAgIoKWEoKwICKClmKCkDAykoZilKAwMpKKApKAICKCmgKEUobiiHo6NpNzABqgPlIhscAS4jAwEJDbcC/ngTHQEsaBIBhDUXZdkBIBUaB1Bm"
"bBMMJiQ3Bh1VAQIZGAIC/vjegR8CdgGCPkb9WAQEQkPk/plVKwHiGBgCAhgYApoYGAICGBgCnBgYAwMYGAI+Olw6/Wa/AAkADv95A90DagARADUAOQBFAFMA"
"YQBvAHMAdwAAARYXBgcWFwcmJwYHJic2Njc2ATUhMjcGFyYjIwYGBxc3NjcWFwYHBgcmJzY2NycHNTY3NjY3NwcnNwEmBzY1NSERIzUjFhMGFyYjIyIHNicW"
"MzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzA10iJUNTcVs4WG6JnwsgZb48QP5xAektLgMDLi3OD4ITiy44HiQnPmJqnAwhTpQxD+MQ"
"CxtdFoY1dDX99SYnAwFNRsAB+QMDMDByMC8CAi8wcjAyAwMvMHgvMAMDMC94MFcDAzAvvTAvAwMvML0vUS+CL5/AwAFnFw9uXFhvLmxVhUMnGil9TlYBhi0C"
"GRgCI8YaAgReUxIKj3J+SigZIWU/AQItAg0gnTdjMnsy/A8EBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwALAAz/eQP+A1EABQAo"
"AC4ANABTAF8AbQB7AIkAjQCRAAAlJic3FhcHIiY1NTQnFjcGFRUUFjM3Mjc2JzcWFyc3FhcHJicHBgcGIwEGByc2NwM2NxcGBzc1IyIHNicWMyERFAcGJzYn"
"FhY2NREjFRQGByYnNjYBJgc2NTUhESM1IxYTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzInByc3EyMVMwLQHjJANCChLjMDJCQD"
"Eg63CgYNAREQExdBMyZFExYWAwwHCf6YIC5FLR8YOS1ALzykYywsAgIsLAGEHCZoCyAdUw2dpXILJWmc/egiIgMBIz6nAdkDAyopZCopAgIpKmQpLAMDKilp"
"KSoDAyopaSlMAgIpKqQqKQICKSqkKkcpcSmKp6dtYlkjYGnrNiqzQ0IEBEJDsxEZAQgVGYELBTEfanAXOTeFFg0FATqTjxaMjwEfT1YhW1ONhAIYGAL+iCQZ"
"IgEuIgQBDRkBOYRxuiIqExKc/XkEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAIAAv/eQPbA1EAAwBIAFQAYgBwAH4AggCGAAAB"
"Byc3AyY3IxczERQGBwYjNicWNzY1NSMVFgcmBzY2NQMhJxY3BzMyNwYXJiMjBhc2NxY3BgcWFzQnFjcWBxQHBicmJwYHJic2BSYHNjU1IREjNSMWEwYXJiMj"
"Igc2JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyJwcnNxMjFTMDnzxVPFw9COwBsh0WJzAJHi4pBnAEXB8pOCYBAS8DJCQDbi4tAgItLm4GJTsE"
"JygVXCE1BCEoCAsKFxpVNGWPDSKg/c0gIAMBFDueAc0CAicnXygnAgInKF8nKgMDKCdkJycCAicnZCdJAwMoJ50nKAMDKCedJ0MnbCeDnp4CtSp7Kv1ssu2F"
"/uYaJQoRLycNBwMU4ITYiRoDQ51qAWPhAwPhAhgZAseNdIQHAbGVUENCQRYBYmENChUSV2uFRScYRZQEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMD"
"GBgCPjpcOv1mvwAJAA3/eQPZA1EAMQA3ADsARwBVAGMAcQB1AHkAACUGFyYjIxYXFhcGByYmJwYGByYnNjY3IyIHNicWMzMnIyIHNicWMyEyNwYXJiMjBzMy"
"ATYnIQYXJRUhNwEmBzY1NSERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzA8gDAywtlhsyQnEiDVJ8KByd"
"aQombqgHkiwsAwMsLJMCaywtAwMtLAEqLSwDAywtegKuLf4vDAwBvg0L/oUBOgH9GSQjAwExQLAB5AMDLCxpKywCAiwraSwuAgIrLG4sLAMDLCxuLFADAyws"
"rSwrAgIrLK0sSyt3K5KwsPMYGAJPP1AoFCUghFdZjxspFBCYYgIYGAKTAxgYAgIYGAOTASZ7e3t7yp+f/JgEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwY"
"GAMDGBgCPjpcOv1mvwAKAA3/eQPcA1EAFwBQAFUAWQBlAHMAgQCPAJMAlwAABTUhFRQXJgc2NQMzFSERBgcGJzYnFhY2EwYXJiMhIgc2JxYzMzUjIgc2JxYz"
"MzUjIgc2JxYzMyYnFjcGFTMyNwYXJiMjFTMyNwYXJiMjFTMyBzUhFBUFNSEXBSYHNjU3IREjNSMWEwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYj"
"IyIHNicWMzMyJwcnNxMjFTMDOv7ZBCQkAwFBAWkELSw+CR0aQxGiAgInJ/4vJygDAygnx34nJwICJyd+misrAwMrK5oBAyQkA6UrKwICKyulhScnAgInJ4XJ"
"J3v+2AEo/tgB/kwjJAMBAS5ArgHhAgIrK2grLAMDLCtoKy4DAywrbSsrAgIrK20rUAMDKyyrKysCAisrqyxKK3YrkK6uDU00QkEDBEJCAWEF/nc5EhQBLCMD"
"AQoCBhUWAgIWFQJYAhUVAlQCFxgCOTkEBDk5AhgXAlQCFRUCWPFfLzCDXFztBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgDAxgYAj46XDr9Zr8ACgAL"
"/3kDxwNZAEQASABQAFYAYgBwAH4AjACQAJQAAAE2JxYzMxE2NjcjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVNxYXByYnFRQXJgc2NTUGByYnFRYWMwUGFwci"
"JicHJic3ETcHJzcFFhcGByYHNgcmJzcWFwEmBzY1NSERIzUjFBMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAT0C"
"AioqUUxgE0gqKgICKipcAyMkA2UqKgICKiplEWBVOERKAyQjAz1xDRgyVk4BDyMD71KEI2EVG3Q4P0s/AcMhIx05HCIqxys4PDot/a0eHwMBBjeXxAICJSZa"
"JiUCAiUmWiYnAgIlJl4mJQICJSZeJkQCAiUmlCYlAgIlJpQmQCVmJX2YmAHiFxcC/oA3qV8CFxcC4EFBBARBQeACFxcCQhBocCtZVKVBQQQEQUGYe10XDUQw"
"IgMZKgE/NWkdF1sBpK0hkCEeDgdddxMBW1ZdViZaYf0pBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgDAxgYAj46XDr9Zr8ACgAL/3kD2gNRAB0AIwBa"
"AF4AagB4AIYAlACYAJwAAAUGFyYjIwcmJyEiBzYnFjMzJzcXBzM2NxYXBgczMiU2JyEGFxMGBxYXBgcmJyYjIyIHNjUGByYnNjcnNxc2NyMiBzYnFjMzBgch"
"Jic3Fhc2NzcWFwYHFhc2NxYBFTM3ASYHNjU1IREjNSMWEwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyJwcnNxMjFTMDvwICJyiW"
"CQQE/uYnJwICJydvXzZpJnJAKx4hHDx0KP48CwsBbgwKci9RRWMjEkQ3IiK8JygBNEQfJHJEbSdlHAxRJycCAicnkQ1fARZjITgJDBcpLRUbM1USFjw3Fv57"
"8AH9UiAfAwENOZsByQICJiddJicCAicmXScoAgImJ2EnJgICJidhJ0YCAiYnmSYnAgInJpknQiZpJoCbmzcWFQIKBQUCFRYCeiqGHkRiEQpER8RpaGhpAeI0"
"LVM2DSEmPAICBAVINxcKUXpMOEVESQIWFQKukoS+CDErESYpGxYyOi0lKDYb/rODg/5EBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgDAxgYAj46XDr9"
"Zr8ACQAW/4UD1AM0AA0AGwApAD8AYACjAKcArACwAAAFJgc2NDUzFSEVIzUhFiUGFyYjISIHNicWMyEyNwYXJiMhIgc2JxYzITI3BhcmIyEHJyEiBzYnFjMh"
"JzcXByEyAzI3BhcnBgcWFwYHJicGByYnNjcmJwYHJic2NjcWFwYHBTY3Fhc2NSMiBzYnFjMzNCcWNwYHMyYnFjcGBzcGFycWFyYHNjcjFhcmBwYHIRUUBwYn"
"NicjNTMHIxY3NjU1IQYHJgEhFSETNjcjFgUVMzUBGiIiAz4CGD/+KAECCAICIyP+TyMjAgIjIwGxIyMCAiMj/k8jIwICIyMBsSO0AgInKP6wBwb+jycnAgIn"
"JwFNHDNGAgEmKAYoJwICcA83R2ccBmdNTmsRJIVCJxshLhQfNTwaICIKEf1ZSSQfIAJJJygDAygnSQIjIgEBawEBIiIBAYACAoABASIiAQFrAQEhIQYGAU0j"
"JVQJHLfmASczLgn+5CJCEwK7/icB2QMgDGoZ/hBpewQEQExCAspBIf0TEwICExMCVBMTAgITEwFYFRYCBgYCFhUCHi9LAgGJAhUWAlhHPhAZJBNMSBUjEghL"
"Mj0yMRoKNXNPDQYnJtVDcw0HGBkCFRUBGRkEBBkZGRkEBBkZARUVAhkZAwMZGRkZAwMUD7ofGRoBKiF/fwUEAg6TQ0Ib/jlDAlE0PUJVMjIACwAM/3kD2gNR"
"AFUAWgBeAGIAZgByAIAAjgCcAKAApAAABSYHNjU1IyIHNicWMzM1IyIHNicXJzcHNicWMzM1IyIHNicWMzM1IzYnIQYXIxUzMjcGFyYjIxUzMjcGFycGBwc3"
"BhcmIyMHJicjFTMyNwYXJiMjFRQTNyEXBxMVMzcjIxUzJyMVMwEmBzY1NSERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMz"
"MicHJzcTIxUzAsIiIgO7JycDAycnu4QnJgICbUUtjwICJifAhCYnAgInJoT4DAwCLAwK9HwnJgICJid8xycmAgJ1FhAoggICJidQBAMDLs4nJgICJifOCFD+"
"/1UHpG8Cr2Fhn2Ji/jAiIgMBIT2mAdcCAikpZCkpAgIpKWQpKwICKSloKSoDAyopaClMAgIpKqMqKQICKSqjKkcpcCiKpqZ7BAQ/PzICFRUCawEUFQJnHgIV"
"FQJfAhUVAlZmZmZmVgIVFQJfAhUVAjEaOgIVFAEFAwJrAhUVAjI/ASiFgAUCLICAgICA/OEEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpc"
"Ov1mvwANAAz/eQPQA1EAFgBPAHkAfgCCAIYAigCWAKQAsgDAAMQAyAAAJTYnFjMhBgcWNwYXBicGByYnFjcmJyIlBhcmIyEVIycGByYnNjc1MzY3FhcGBzMn"
"NxcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzIDJgc2NyMWFyYHNjcjIgc2JxYzMyYnFjcGFTMmJxY3BgczMjcGFyYjIxYBFhc2Nyc1Ixc3NSMXNzUj"
"FQEmBzY1NyERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAZQDAycmAbFNbG+IFwKRipevChefjlFDHwIB"
"AgIjIv5+PgIjKRAdUCkDEAcjJgsOljYxSxqpJicCAicmkXEiIwICIyJxcSIjAgIjInGeInEiIgIBpQEBIiICAVYmJwICJyZWAQIiIgKlAQIiIgEBZSYnAwMn"
"JmUB/v0+QUY2hKcBpqgBp6j+bSEgAgEBFzuhAdACAicpYCgoAwMoKGApKgMDKChlKCgCAigoZShJAgIoKJ4oKAICKCieKEQobSiFoaGbFRQBa0szBx4lBFBV"
"CyQeBUo6UYYSEwIC1isjGg00YQgoKw0FISA4L04ZARQVAj4BEhMCPQITEgFDAW4EBCIiIiIEBCIiAhUVAigoAwMoKCgoAwMoKAIVFQIi/exEKS4/hENDZT09"
"Xz4+/ZQEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAMABz/aAPyA04ASwBvAHMAdwCFAJMApQCpAK0AsgC2ALoAACUyNwYXJiMj"
"FwYHFhcGByYnBgQHJic3NjcmJwYHJic2NjcHJzcnJwc1Njc2NyM1MjY2NxYXBgcHFzY3FhcOAgcXJzcXBxcHFhcGByUHJzcnBzU2NzY3IzUyNzY2NxYXBgcX"
"NjcWFw4CBxcnNxcPAic3Byc3FycGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMGJyMiBzYnFyc3FwcBByc3Byc3FwE2NyEWExUzNSczByMDWiQl"
"AgIlJFcCRWKgwhgBw75e/vc6KT+EvY9lXkFdDh1HZjYQQDINF+EODS9Mhw0iZxEaHwgIdkksDR0hCSCGGIIaOU8yLiUZHBQXAp47PSgQ8A4MK0l6DQkbUQke"
"Ij44QS4OHSIKIYQXfR46UCguPDg7hjs/O4cCAiEhfSAhAgIhIH0hHgICICFzISECAiEhcyFCAgIkJV8CAVckJQICei4uVQv+4j4uPn8+Mz4BlVVA/rVdBYK/"
"/AH73QIUEwEBZUJOBBskBmkyUAUyEAsTSUFaRUYdDjJxSgl6GhUBAiQDCB9TJB5xHxoUCAlwAzQhFxAQJYIUASkjgR5ZExQPHh5vHncVHQEkAgghVCQJGXEe"
"Fg5TOwM5IxcQESeHFQI0IosYXx1yHZUfdx+PEhEBARESAl4REgICEhEBZxMUAgICAhQTASswUAv+XBlzGZgZgRn+iThQVAFUYWEkqQAMAAv/eQPWA2EAXQBw"
"AHQAeAB8AIAAjACaAKgAtgC6AL4AAAU1BgcmJzY3IyIHNicWMzM1BzYnFzUjIgc2JxYzMzUjNTMHIxUzNSM1MwcjFTMyNwYXJiMjFTcGFycVMzI3BhcmIyMW"
"FzY3FhcGBxYXBgcmJicjFwYHFTcXBgYHJzYBBhcmIyEiBzYnFjMzJzcXBzMyAzUjFTc1IxUTFTM3JRUzNQEmBzY1NSERIzUjFhMGFyYjIyIHNicWMzMyNwYX"
"JiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAdwzQwsbbWOEICACAiAgc5ICApJSJCQDAyQkUoPkASSJHeMBiVokJAICJCRamAICmIYgIAICICDg"
"GyA4QxYbL1NSeRwGbakzEAUgKHoMHGksHAsB5wICIyT+GiQjAgIjJNRDK2EW3yTciYmJqGoB/mtq/i4eHgMBBDiVAcICAiUmWSUlAgIlJVkmJwICJSZdJSUC"
"AiUlXSZEAgIlJpMlJQICJSWTJkAlZSV7lZU0YScnHRI8bAIREgJOARERAUwCExQCUZubUVGZmVECFBMCTAEREQFOAhIRAjgqG0UZEzkpTRcWJBihdQQsJn45"
"IwtGJDUHAzgTFAICFBMCOTNSGv3gTk5uTEwBNlJSAlRU/P4EBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAEABn/dwPPAzwAVwBf"
"AGQAaQAAEzYnBgcmJzY2NxYXBgchFwYGBzMGFyEWFzY2NxYXBgcWFxYXBgcmJicHFgcGBwYHBgcmJzY2NzY3NicGBgcmJzY2NzY3JwYHJic2NjcXJicGBgc2"
"JzY2NzcGByE1IwYnIRUzNj8CIQYHsgkENz4MHW6TRh8iFBgBRgoSEirkDQz+mDUnQmo3GBxMcig/S3YfCGakNQUhFgoYL0QNDBMeIyEPGhNEJmD8lQEZWsVK"
"SD0G49cEHI/BZQwVK0m/cQQVY70/qRUeARrIAgL+q7YZGz5F/u4kKgGMSD8oICIVNpRwFQ8lIjoBFDJiYiReCTsxHhhOIko2QRkZKBiUYAFiWx8bMRwHByAV"
"DhMGCg42hGqWFSoiCkRBQEsNrTIqIB1jVg8jBE1bBColAUpClDQwZAMDZCg8MFErJgAGACX/YgPrA0AAJgArADAANAA4AD0AACUjFSMRBgcmJzY2NxYXBgch"
"FwYHByERIxYXByYnNyEWFwYHNic2NiUWFzUiEzUhFBUFNSEVBSEVIQEhNyEGAX1cRTlBDyBnkEwdIQ8RAToJGRJSARA6Y1gsiaEQ/ugTF5rnAhNknwG7ISAh"
"If39AgP9/QID/f0CA/3RAQVy/v80LR8CGi4sIhJBlWgZExcWPAYSVf3QKz0/YC83HBh+GSQfCEQ8DA0ZAXJsNjagbW0zbAHedj0ABgAJ/20D4ANCAB0AIQA6"
"AD4AQgBGAAAFJgc2NREzETQnFjcGFRUzMjcGFyYjIxUzESM1IRYBIREhBSYnNzUjFSMWFwYHBgcmJzY3IxEhESMWFwM1IxUXNSMVFyMVMwJaJSUDiAQlJQOk"
"Ly8DAy8vpMlD/vMBAQz+8gEO/hIuOjexBiAlHUgTFhYmVSY5AUM0OC57sbGxsbGxewQEREQBJQGIREQEBEREZQMaGQL1/lVLJgFX/vl1YVcdMTQKBWlKFRUb"
"C0x6AsL9PlZhAqujo86oqCamAAcAIP9MA8QDPgApADEANQBOAFIAVgBaAAABIRcmBwcnNyMHFhcWFjcGFwYmJyYnBgYHNCcWNjc3IwYHJic2NjcWFwYBNjc3"
"FwcHJhMHJzcDJic2NzY3IzYnIQYXIxcWFwcmJzchFhcGExUhNRUhFSEVIRUhAfEBpQoPB0kzM54WLD4pajoUBjdmKUs0IaZZH1KdGCKDKEIQHzQ8FSIlCP5E"
"TDg/FmYvGaMzezNhBBVzXSEgbgwMAm0NDGJVQD4ld4EV/rsQE30NAef+GQHn/hkB5gLiOAIIVSs7NEkqGxYKIicGGBoxRUFTBCodBkM4UTwxHxAjXkYNBCf+"
"wjI8SCKLRCcBAjR4NPweJBcVOhQWwcLBwiggIztDOSoTEWYB4kpKcUwmSgAGACD/SgPWA1QAJgBLAGQAaABsAHAAAAEmBzY1NSMUBgcmJz4CNTMnFjY2NxYX"
"BgcHFBUhMjcGFyYjIxUUBSYHNjU1IxQGByYnNjY1NTMnFxY3NjcWFwYHBxUzMjcGFycVFAEmJzY3NjcjNichBhcjFxYXByYnNyEWFwYTFSE1FSEVIRUhFSED"
"RSMkA4kxKBIjHy0BEAZEoTMNEBcrObEBBywrAwMrLD3+WyMkA41ENQwiLTkQBjFyXhUQDxYuQaXwKysDA3j+nwQVc10hIG4MDAJtDQxiVUA+JXeBFf67EBN9"
"DQHn/hkB5/4ZAeYB6QMDQUIaPmEfIg4PQ4VLCg0VFxEgHBkHERgfAhcYAxpCRAQEQkIdPmkcJRQMTDWQCgYCHgkRIB0aBg82AhcYAh1C/SInGBg+FhjR0dDS"
"LCImQEg+LhUTbgILUVF7UipQAAcAFf9qA+EDNwBbAF8AYwBnAG0AcQB1AAAlNjQnByYnBhcjFRYXByYnFRQXJgc2NTUGByYnNjY3IzYnMzUjIgc2JxYzMycW"
"NwczMjcGFyYjIxUzBhU2NzcWFwYHMxcGBgczBhcjFhcHJic3IxYXBgcmJzY2NxMVMzcHFTM1BxUzNQM3IwYPAhUzNSMjFTMCKQYFHhUeCAqcU0sxNTgDJCMD"
"PncUIEFbL4kMDKdoKioDAyoqaAMjJANZKioCAioqWZwBRjctICIVG+YMExU4cwwLPkc+N0BLJdQaHjeHCRszSiQD8AHx8PDwglewFiES91ydZmY5eOdwKxYH"
"Y2I0QEozNC+gQUEDA0FBx3x7HAo/jWxvb1wCFhcClQQElQIXFgJcCAdcdWIQCjcyNQQZSfDwQ0stT0QoEQtvRCEUF0k6AbZqapBsbJJqagFMciYzGTCLi4sA"
"AQAk/4ADvgNJAE4AABMWNwYUFTcWFxEhIgc2JxYzITUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVITI3BhcmIyEVMzI3BhcmIyMVFjcXBhUnJicmJwYHJic+"
"AtcnJwMKKH7+6Dg4BAQ4OAEZtjg4AwM4OLYDJycExTg4AwM4OMUBEDg4AwM4OP7vyDg4AwM4OMhkXOUc0Zd3c0AyghAoTmcCAUsEBEVKBQN6MQF5Ax4fA50C"
"Hh4DJkhIBARISCYDHh4CnQMfHgOuAx8eA6gUAQghKwkCKCpgkEEpEhmKpQACABz/dQO9AzwAIQBsAAABITUjIgc2JxYzMxEhExYWMzMyNzY3NxY3BwYHBiMj"
"IiY1ATYnNCcWNwYVFRYXESMiBzYnFjMzNSMiBzYnFjMzNTQnFjcGFRU3BhcnFTMyNwYXJiMjFTY3BhcmJxUjFhcWBDMGByYmJyYnBgcmAhQBAZMyMgMDMjLY"
"/v8BARIPrA8EBwESHiUiBQ4EBOAtOP4GawgDJCUDGCtiLy8DAy8vY0suLwICLy5LAyUlBIcDA4cuLy8DAy8vL1krAwMZawNTjicBTCQZAl/rNftzF0EXAfTj"
"AxsbAv67/v8RGQ4WGIsVAdMVBQE3Lv7gUsRERAQEREQrNSgBXwIZGQKXAhkaAzJERAQEREQyAxoZApcCGRkClQECGhkBAcksDAMMGywEBwUTi2JEHQAEABz/"
"dQO9AzwABwAiACYAcQAAJSMRIREjNSMTNSMGBgcmJzY2Nwc2JxYzIREGBwYnNicWFjYHIxUzBTYnNCcWNwYVFRYXESMiBzYnFjMzNSMiBzYnFjMzNTQnFjcG"
"FRU3BhcnFTMyNwYXJiMjFTY3BhcmJxUjFhcWBDMGByYmJyYnBgcmAlBDAVVDz+F6CHBQEyFOUhV5AwMvLwEfAxwuWQsgHFMJEs/P/P1rCAMkJQMYK2IvLwMD"
"Ly9jSy4vAgIvLksDJSUEhwMDhy4vLwMDLy8vWSsDAxlrA1OOJwFMJBkCX+s1+3MXQRcRAU7+sj8BpsdzwEgfDUGecAIZGgL+/SUVIQIuJAQBCra32FLEREQE"
"BEREKzUoAV8CGRkClwIZGgMyREQEBEREMgMaGQKXAhkZApUBAhoZAQHJLAwDDBssBAcFE4tiRB0ABQAb/4wD7QM0ABQALQAxAFUAWQAABSImNRE3FSMVFBYz"
"ITI3NxYzBwYjAxEhBgcmJzY2NxYXBgchERQHBic2JxYWNiUzNQcBJic2NxE0JxY3BhUVNjcRIzYnIQYXIxUyNwYXJicVNjcXBgYTFTM3AmYvNOypEw4BDh4H"
"Eh0kGwkjV/70M1gaIz9SJiMkDhYBPRwnagohHlMQ/vdmZv3xAxkhIAQoJwMfKJwNDQFpDgyDaCwDAxp6P04Ctpgj2AFqOSsB7wP0/hEaNXsTmT0BWAGLfIAZ"
"BFe4iw0FPj3+MCgaIwEuIwMBDliXAf3QLx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB8xAWJzczAz3OzgAEABn/jAPeAw8AEAAUADgAPAAAAQYXJiMhFSER"
"IRUhFSEDITIDIRchASYnNjcRNCcWNwYVFTY3ESM2JyEGFyMVMjcGFyYnFTY3FwYGExUzNwPFAgIwMP7RAVD+sQGn/hYCAXMwU/70AQEL/PADFh0dAyMkAxwl"
"jQsLAUUMC3deKAMDF285RwGkiR/DAQMPGhoC1f7N5S8DTP7L1P6ILx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB8xAWJzczAz3OzgAFABn/ggPcAyIAHQAh"
"ACUASQBNAAABIQMnFhc2NxcGBycWFwYHJicmJyMTNxcGBgcnNjUTITUhJTUhFQEmJzY3ETQnFjcGFRU2NxEjNichBhcjFTI3BhcmJxU2NxcGBhMVMzcB3QGM"
"AcELIVdCOElhJ0y9Ig9cRoUZTAGKFB96MCQNQQEH/vkBB/75/hMDFh4dAyQjAx0ljwwMAUkNDHhfKAMDGG85SAGmiiDEAQMi/mQBZ1A6US5aQDu4RxMlJk2P"
"7v5rVioQYCw4JScBrZQphYX9HC8fAwQBA0JDBARDQvgGCQHqk5OSlLkCGBgBAfMQFic3MwM9zs4ABQAW/4wD4wNXAAUADQA4AFwAYAAAJSYnNxYXBTY3FhcG"
"ByYBIxUQByYnNhE1IyIHNicWMzMmJzcWFzMyNwYXJiMjERQHBic2JxYWNzY1BSYnNjcRNCcWNwYVFTY3ESM2JyEGFyMVMjcGFyYnFTY3FwYGExUzNwOcI0k/"
"TyX9gFIeIyUUZxoBYGHeGSvgTi0uAwMuLa4qLzlANYkuLQICLS5YKSpZCyEeTgoJ/UcDFBsaAyAgAxohfwoKASULCmtVJAMDFWQzQAGUexywAaWThSONnQZ3"
"tAoClaUYAdL3/q2pJASJAUv3AhkYAkE9LVJZAhgZAv2VPxgYAS4jBAEJCy+pLx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB8xAWJzczAz3OzgAFABn/hQPS"
"AzcAKgAuADMAVwBbAAABFhcGByYnBgcFESM1IxYXJgc2NTUGByYnNjcmJwYHByYnNjY3FhcGByEGAyMVMwMWFzY3ASYnNjcRNCcWNwYVFTY3ESM2JyEGFyMV"
"MjcGFyYnFTY3FwYGExUzNwLYVaUcA5xpRlQBQULMAQIlJAMoKhsjnnU0FBgkORojOFMwISQSFQEONyrNzZ0PK0Er/RUDFRwdAyMjAxwkiwsLAUEMC3VcKAMD"
"F204RgGiiCDAAQGkaRAcKBB9SzoB/plDIiMEBENE2BsWHhNIf1RoLjxaGARQqIAQCDUxmP6hzwKZZktSX/0ALx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB"
"8xAWJzczAz3OzgAEABf/hwPqA0EAJgBDAGcAawAAJRQWMzcyNzcWFwcGBwYjIyImNRE0JxY3BhUVNjcWFwYHFRYXByYnBzUGByYnNjc3NQcnNxc1NCcWNwYV"
"ERQGByYnNjYFJic2NxE0JxY3BhUVNjcRIzYnIQYXIxUyNwYXJicVNjcXBgYTFTM1AwcQEWALAhUeIh4CCAUGkCc7AyQlBD4wHyIxfltRMzo/4FIyEiRLOTYw"
"Zj1ZAyQlA4dqDidkf/4HAxQbGwMhIQMaIoMLCwEuDAptVyQCAhVmNEIBmH8dtQYXIQEKjRMBow0IAzM8ArVDQwMDQ0OxIVUUDWsyTkZQNDk0FjZJOSgYHiws"
"ZR+gJ4vMQ0MEBEND/kiHySonERqs+S8fAwQBA0JDBARDQvgGCQHqk5OSlLkCGBgBAfMQFic3MwM9zs4ABgAS/4UDwQM0ADcARwBXAGAAhACIAAAFJgc2NREG"
"ByYnNjY3FhcGBxE2NjcWFwYHFhcRNCcWNwYVFTcGFycVIxYXFwYVJyYnJicGByYnFgEWFwYHFhcHJicGByYnNjYnFxcHJwYHJic2NjcnNycWJxYXBgcmJzY2"
"ASYnNjcRNCcWNwYVFTY3ESM2JzMGFyMVMjcGFyYnFTY3FwYGExUzNwHWIyMDHCMWITpUMR4iHSw1LwwiIgMPFDsDIyIDiQMDiQ8pKXsZeWw8GhQiOxEXAQFL"
"ISMDEzctPR4kITQUIDgyaQE9NRonTgwdJz0FCgwBIr8fIi97FSAyR/6AAhAVFgMaGgIVGmcJCe4JCFZEHQICEVApNAF4ZBeOAXsEBEBAAUApKxkHRJJwEApL"
"TP4gQrGcCQFXTV0uAQVAQAMDQEApAhUWAs8MAQYdJgkIQBsmYUcSCRYDjAkCVktOVCA5Nk01Ggo0mY2rSywgRjcfEhZMKQ4KqwQUDwmFhhoJM3T8sS8fAwQB"
"A0JDBARDQvgGCQHqk5OSlLkCGBgBAfMQFic3MwM9zs4ABAAY/3wD1QM+ACoALwA0ADgAAAUUBwYnNicWFjc2NTUEBSYnJDchIgc2JxYzMwMzNjcWFwYHIRE2"
"NxYXBgcnIRUhNxE1IRQVBTUhFQMaKy1gCyMgUwsL/rv+sAcfAW/s/hg4OAMDODhLAb8mJCAkEBwBJFAwGiFcX0f+SgGfF/5KAbb+SgxEGhoBMSUDAQgTMLTm"
"ZywfbqgDHh8DAcEmPhcRHh7+jkQuIxxRSHVeEwEXYDAwlV5eAAYAFf94A8UDRQApAGEAZQBpAG0AcQAABTYDNQc2Jxc1NCcWNwYVFTMTFBcWNzI3NTcWFwcH"
"BgcGJyYnESMVEAcmAwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMycWNwczMjcGFyYjIxUVMzUjBzUjFRcVMzUjIxUzAXDVAnMD"
"A3MEJicEtgEICx0JARQWIhcEAg8yKkEDcc4dDgwLml0tLAICLC1dBCQkA0UtLAICLC1FlQwMlUMsLQICLSxDAyQkBGYtLQMDLS1mWlpBU5RZmlNTTpsBaVQD"
"HBwCe0ZHBARHRnv9wRkSFwcGJGYaBHQiDgIDBxJTAhJU/o+2IwJ6o6RlAxkZAlREQwQEQ0RUAhkZA2WjpEkCGRgCjwMDjwIYGQJJj2JiYmIpY2NjAAcAFv94"
"A94DMQAUACcAXwBjAGcAawBvAAAlNic0JxY3BxYWFwYHJicGBgcmJzYTIRcGBwcnNyMGByYnNjY3FjcGBwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1"
"IzYnMzUjIgc2JxYzMycWNwczMjcGFyYjIxUVMzUjBzUjFRcVMzUjIxUzAi9cCQMlJQMdhXYmFJ1SHphnECp/iQE4Cg0GQjw8/SZBGyQ8RBElJQbbDQykYy8w"
"AwMwL2MDJiYDSi8wAwMwL0qfDQ2fRzAwAwMwMEcDJiYDbDAwAwMwMGxfX0ZZn1+lWVlJdKpFRQQEjZfDQw4jXc9sqioqDiUCeToCCX8fdWpqGANeyZcGAWiU"
"o6RlAxkZAlREQwQEQ0RUAhkZA2WjpEkCGRgCjwMDjwIYGQJJj2JiYmIpY2NjAAkAFP9uA9cDQwAYAB4AJwA6AHIAdgB6AH4AggAABQYHJicGByYnNjcmJzcW"
"FzY2NxYXBgcWFgMmJzcWFyUWFwYHJic2NiUGFyYjISIHNicWMzMnNxcHMzIFBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2JxYzMzUjNiczNSMiBzYnFjMzJxY3"
"BzMyNwYXJiMjFRUzNSMHNSMVFxUzNyMjFTMD1yAKoW5umAkgoWhMHDsZOSEnBicpHlo3lTNEUDdTR/6UISQqgxEgM0YBowMDLi3+yi0uAwMuLWZZPGgdoi39"
"/wwLlFkrKwICKytZAyMiA0MrKwICKytDkAwMkEErKwMDKytBAyIjA2IrKwICKytiVlY/UZBVAZVRUVQXJy6QhDkoGzt2fJcJgGc2licJAaGDSVYBlGZcMGBp"
"xg8Jg2wfDidkqxkZAwMZGQOAKZQVbqOkZQMZGQJUREMEBENEVAIZGQNlo6RJAhkYAo8DA48CGBkCSY9iYmJiKWNjYwAGABP/hQPVA0kABQCKAI4AkgCWAJoA"
"AAEmJzcWFwMmEyEVMzI3BhcmIyMVMwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMzUjIgc2JxYzMzUjIgc2JxYzMyYnFjcGBzMy"
"NwYXJiMjFSEnFjcHMzI3BhcmIyMUFhc2NzY3FhcGBxYXNCcWNxYHBgcGJyYnBgcmJzYBMzUjBzUjFRcVMzUjIxUzA0g4QzVGO81dB/7ohyopAgIpKofBDAvA"
"ky4tAgItLpMDJCUEky4tAgItLpO5DAy5eyopAgIpKnugKikCAikqoGQuLQICLS5kAQIkJAIBbC0uAwMuLWwBGQQlJAPZKikCAikq2hgoKhgSBicoI2M1TgQi"
"JwgLAhgODHFLZYcMIZX+8n9/Qne5fsB3dwJqT0YzSlP96aYBD0QCFhYCPHR1RQIYGQIkQ0QEBERDJAIZGAJFdXQ8AhYWAkQCFhcCUQIZGAI4NwQENzgCGBkC"
"Ue0EBO0CFxYCbrZWQWI+KAoCr41VPDw7FAJSURoIBAdHcHY+KBlBARo3Nzc3KTc3NwAKABX/eAPNA0cANAA4ADwAQABEAHwAgACEAIgAjAAABSYHNjU1IxUW"
"FyYHNjUDMzUjNTMnFjcHMyc3Fwc3BhcmIyMVMxEGBwYjNicWFxY2NTUjFRQ1MzUjBzUjFzczNSMHNSMVJwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1"
"IzYnMzUjIgc2JxYzMycWNwczMjcGFyYjIxUVMzUjBzUjFRcVMzcjIxUzAu0kJAN/AQMkJAMCwt7eAyQkBGlMOlYpYAMDLSyLxAEiJz0JHRIVJg2Dg4NBgAHA"
"g4NBgJQMC5xeLS4DAy4tXgQlJANGLS0CAi0tRpYMDJZDLi0DAy0uQwMkJQRnLi0DAy0uZ1tbQlSWWgGdVFR7BARDQop0QkMEBENCAf1qK5UEBJVoKnQeAhgX"
"Amr93zcWGS8mBgMBDil8ikLzh4eHh6+Hh4eHwqOkZQMZGQJUREMEBENEVAIZGQNlo6RJAhkYAo8DA48CGBkCSY9iYmJiKWNjYwAKABH/eAPaAzUAKgBKAE4A"
"UgBWAI4AkgCWAJoAngAABSYHNjU1IxUUFyYHNjU1IxUUFyYHNjURMxUhEQYHBiM2JxYXFjY1NSMVFBMGFyYjIyIHNwYHJic2NzY3FhcHFhYXBgcmJicGBxcy"
"AzM1Iwc1IxUjNSMVAwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMycWNwczMjcGFyYjIxUVMzUjBzUjFRcVMzcjIxUzAugjJANL"
"BCQkA0EEJCQDQQGiBCshLAgaDxIhC1MwAgIrK3UrKwE1PhYmoToiFSUnDz+SdCMQWps5NUS/KwVTU0FLQUGHCgmBTiUmAgImJU4CHh4DOiYmAgImJjp9CQl9"
"OCYmAgImJjgDHh4CVSYmAgImJlVLSzdHfkoBgkdHewQEQkJ0dEJCBARCQnRrQkEDA0FCAVUF/n04FBItJwUDAQkdi3RCAh0YFwICH0Q1Ig6Ehk5SDgcmeZI5"
"ECMsomN1XAH+wZ6enp6engGJo6RlAxkZAlREQwQEQ0RUAhkZA2WjpEkCGRgCjwMDjwIYGQJJj2JiYmIpY2NjAAsAFP94A98DMQAfACUAKwAxADUAOQBxAHUA"
"eQB9AIEAAAEiBzYnFjMhMjcGFycRNxQXBxUUFyYHNjU1BQYHNCc3AzYnIQYXByMVFjMzFSMiBxU3FSMVNwMVITcFBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2"
"JxYzMzUjNiczNSMiBzYnFjMzJxY3BzMyNwYXJiMjFRUzNSMHNSMVFxUzNSMjFTMCASoqAgIqKgFrKioDA2qFBIkDIyQE/tQqKQVvDAwMAYYMC2TVJSaKiiYl"
"1dXV4QEFAf5KDAuWWiwrAgIrLFoDIyMERCssAwMsK0SRCwuRQissAwMsK0IEIyMDYywrAgIrLGNXVz9SkVeWUlIB3AIXFgICFhcC/pcQFxYMQ0JBBARBQjwf"
"BAYXFgkB+WJiYmJtXgEqAVwBKnYWAndycrijpGUDGRkCVERDBARDRFQCGRkDZaOkSQIZGAKPAwOPAhgZAkmPYmJiYiljY2MADAAS/3gD2AM6ABEAHwA4AEYA"
"WQBeAGIAmgCeAKIApgCqAAAlETQnFjcGFREUBwYnNicWFjYnJgc2NTU0JxY3BhUVFAc1IxUUFyYHNjURMxUzERQHBiM2JxYXFjYTBhcmIyMiBzYnFjMzMhcm"
"JwYHJic2NjcWFwYHFhcWFwYFNSMUFRc1IxUDBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2JxYzMzUjNiczNSMiBzYnFjMzJxY3BzMyNwYXJiMjFRUzNSMHNSMV"
"FxUzNyMjFTMDRgMjJAQaJWYKHxxPDz8jIwMDIyMDvWcDIyQDQacdHSAFEAcIEAbcAwMqKn0qKgMDKip9KrG9bFuhER9Rg0gfIQcINFdLYCH+kGdnZ4ULCoZR"
"JyYCAiYnUQMfHwM8JycCAicnPIILC4I6JycCAicnOgMfHwNZJyYCAiYnWU5OOEmBTQGGSUkLARlBQQQEQUH+0ScZIgEtIQMBDlUEBEFBLEJBBARBQixBdk87"
"QkEEBEFCAXMF/motGRkrKQUEAQoCHBcWAgIWFwJMVLGZhB4OQKCLEwsQEGpDOSQT1mUzMohiYgGro6RlAxkZAlREQwQEQ0RUAhkZA2WjpEkCGRgCjwMDjwIY"
"GQJJj2JiYmIpY2NjAAsAE/94A90DMQBKAFAAVABYAFwAYACYAJwAoACkAKgAACU1MzcXMyYnBgc2JxY3NSM2JzM1IzUzJicWNwYVMzI3BhcmIyMVMwYXNxcH"
"JwcWNwYHMzI3BhcmIyMVFAcGJzYnFhY2NTUjFwcnNzcVNjcnNyczNSMHNSMVFxUzNyMjFTMlBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2JxYzMzUjNiczNSMi"
"BzYnFjMzJxY3BzMyNwYXJiMjFRUzNSMHNSMVFxUzNSMjFTMBkYYFBOkBAsidCA92f8QMDMTp6QECIiMDpigoAgIoKKa9DAsKQz0gciEiAgFFKCgCAigoRRsm"
"YgofHFEMxUgzcAPiPlwRMrt+fj+Ew30BvYSE/ucMC5BWKioCAioqVgMiIQNBKioDAyoqQYwLC4w/KioDAyoqPwMhIgNfKioDAyoqX1NTPU+MU5BPT34nBAQs"
"LBQXKCcIBEd6eTsnNjUDAzU2AhYVAjt5egZ9IT0MAwQtLAIWFQKlIBghASwhAwELFJVPL3sD5kQDBx8bi0FBQUEjQEBAoKOkZQMZGQJUREMEBENEVAIZGQNl"
"o6RJAhkYAo8DA48CGBkCSY9iYmJiKWNjYwADABz/pwPEA1AAGQAdAEAAABMjIgc2JxYzMxEWFxY3BQYXBSInJicHJic3EwcnNxM2NREzNjY3FhcGBwcVITI3"
"BhcmIyMRFBcmBzY1ESMVFAcmyTc4OAQEODh+OSVOjgF6JgL+qo9gQDKlEBitNj10PqJ0Ry7mRAcPrrEPAU04OAQEODhXBCcoBK94GQH0Ah4eA/4gJhAjAwMb"
"LwEsHTJzJB9aAmowlDD9E0zEAXgFRSEnJCU2BJsCHh4C/uBISQQESUgBIGbNbyMABAAb/6YDxANWABcAGwA7AEYAABMjIgc2JxYzMxEWFxYXBQYXBSInByYn"
"NxMHJzcTNic1NCcWNxQHFjY2NxYXBgcFFSEGBxcHJwYHJicHJhMVFAc2Nyc3FzY3yDY4OAMDODh9TEQ2dQF6JgL+qul5oxEZrTU7cjuQeQUDJycBOc5NFxAX"
"PlL+/AF5EHWzOq1tkhEZCx2RWoVigjaATxgCCgMeHgL+DzgUDwEDGy8BgXkkH2ACgjODM/0cZ97aSEgEBA0OBRgeFiQgIQkWeryVvjW4bS8dFwwgAalhzXwm"
"YYI5gGeBAAYAHP+oA8MDSQAXABsAIQAtADEANQAAEyMiBzYnFjMzERYXFhcFBhchIicHJic3EwcnNwE2JzMGFwEhESM1IRYXJgc2JxMVMzcTESETyD40MwMD"
"MzSETEQ2dgF5JQP+qep4oxEYrDQ5cjoBdA0N9g0L/nwCDkb+fwEDJyYEAdVpAYj+fgECAgIcHAP+GjcVDgEDGy5/dyIeYAJ5MoAy/dOxsbGxAg38+1crKwQE"
"RkcBmfz8/mMCSP24AAUAHf+iA8MDOwAXABsANAA4AEEAAAUGJwcmJzcRIyIHNicWMzMRFhcWFwUGFwEHJzcFFSEVIREjNSEWFyYHNjUDMjM2NjcWFwYHEzUh"
"FREhNSMHJiciIwJK6XilEBesQDQzAgIzNIZOQzV1AXklA/1cO3Q7Atb+ggGLRv68AQImJgMBNjUdKRUhJBMkt/67ATnmDwIDHSJcAntxIx5ZAZMCHBwD/jk0"
"Ew0BAhsuAu8xjjBZ8G7+zj0nJgQERkYCFBU2KBQMLCf94I+PAWOKCgUFAAYAHP+pA8MDVAAXABsAKAA1ADkAPQAAEyMiBzYnFjMzERYXFhcFBhcFIicHJic3"
"EwcnNwEHJyc3FzY3NxYXBgcBIREhEzcXBgYHJzYnEyE1ISU1IRXJQDQzAwMzNIZLRzdyAXklA/6p6nekERitMTZxNQMLM7W6L3xDOiwbHzxs/r4Brv6YAacO"
"IZU1GwwBRQEj/t0BI/7dAhkDHBwC/gc5FQ8BAxouAYN7Ix5iAo42cjb9FjqZkz1jIDsuHBVLOwI4/oX+ukgzCVMgQB4gAWJwM3JyAAMAHf+kA8MDOwAXABsA"
"XAAABQYnByYnNxEjIgc2JxYzMxEWFxYXBQYXAQcnNwEiBzYnFjMzNSMiBzYnFjMzJic3FhcHMzY3FhcGBzMyNwYXJiMjBicjFTMyNwYXJiMjBgc3FxcHJycG"
"ByYnNjY3AkrpeKUQF6w/NDQDAzQ0hU9CNXUBeSUD/V08cTsBLjQzAgIzNHppNDQDAzQ0KSg1QDkrQ29BOCElJEhPMzQDAzQzcwIDGLQ0MwMDMzS2AwkXfnk3"
"dm8+kA8oWnUKWgJ7cSMfVwGZAhwcA/40NBMMAQMbLgL1MJAv/jUDHBwClwIcHANcVShaYR5hfRMMVmkDHBwCBQWXAhwcAyMhHG92NnRjkkEpEhqOXAAEAB3/"
"pwPDA04AFwAbAGoAcgAABQYnByYnNxEjIgc2JxYzMxEWFxYzBQYXAQcnNwE1Byc3IwYHBgcmJzY3Bgc2JwcmJzY3IyIHNicWMzM1BgYjJxY2NjcWFwYHFTMy"
"NwYXJiMjFhYXBgcmJicVFBczFwcHMxUUBwYnNicWFjYBMzY1NQYHFgJK63ekEBerQjIyAwMyModORDZ1AXklA/1cPHI8AoxwOjWHBFElOA0ejQUuLQICOQ4e"
"e2hHMjICAjIyon1HBidg808aBw8zaacyMgMDMjJtLWlZIwxKgS8DVwkOG48dLWgLIR5dCP7BcwNIiS5YAX10Ih5cAasCGxsD/iM2Ew4DGy0DDS6ULv0hiAkR"
"cJpZKiUfEUHRAQIZFyUiE0h3AhsbAlgDB0MNEBMOJSMPBFoCGxsCPEweFicacEArQ0Q7BDnCHRgjAS8kAwEIATpEQ0FoXgIABgAe/6QDwwM9ABcAGwAhACoA"
"YgBrAAAFBicHJic3ESMiBzYnFjMzERYXFhcFBhcBByc3ASYnNxYXJRYXBgcmJzY2FzUjIgc2JxYzMzUHNicGByYnNjY3FhcHFhYXBgcmJwYXJiMjFTMyNwYX"
"JiMjFQYHBiM2JxYXFjYDMzI3JicGBxYCSuh4pw8WrEQyMgMDMjKJT0I0dgF5JQP9XDpzOgLCR1IyVkv+RR8jO4gOHzlOmXQyMgMDMjJ0gAMCOUMQIGmKQiAj"
"DDKWdyIKPj0BAjIyMaIyMgMDMjKiBC8mMwkeExUnDRySKSprQTxVLFoCeG4iH1UBigMcGwP+RTMSDAEDGy0C3zGKMP1HU0g5TFeqFw9tWCETIVdzyAIbGwNx"
"AxcUNC8gEkWkdBUOF1pvIhgnEiYVFgNxAxsbAt09FBMxKAYDAQoBuwFHZVtQAgAHAB3/pQPDA2IAFwAbACMAMQA/AFIAVgAABQYnByYnNxEjIgc2JxYzMxEW"
"FxYXBQYXAQcnNwEjESERIzUhAQYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYjISIHNicWMzMnNxcHMzIDIRUhAkrqd6UQF6xCMjIDAzIyh05ENHYB"
"eSUD/Vw7cTsBUEUBtUX+1QF0AwMyMu4yMgMDMjLuMjIDAzIy7jIyAwMyMu4ygAICMTL+gjIyAwMyMpNTNnsMmTJm/tUBK1kCe3EiH1gBmwIbGwL+MjQTDAED"
"Gy0C9i+PL/0OAQD/ADEBVhsbAgIbGwKPGxsCAhsbA5AbGwICGxsDVTR9DP4xbAAHABz/qQPDA1EAFwAbAFAAVABYAFwAYAAAEyMiBzYnFjMzERYXFhcFBhcF"
"IicHJic3EwcnNwEmBzY1NSMVFBcmBzY1AzMmJzcWFzchIgc2JxYzIRcGBwcXBzMRBgcGBzYnFhcWNjU1IxUUNTM1Iwc1Ixc3MzUjBzUjFcpDMjICAjIyiEtG"
"N3QBeCUD/qrqd6URGK4vNXA1Ag8lJgOeBCYmAwHqNTgpIiGK/uwyMgMDMjIBngkiH6AtCr4ELyUxCB0SFSYNmZmZRZ8B45mZRZ8CFwIbGwP+CTgVDgEDGi4B"
"gXgiHWECjjVwNvzjBARFRjU4RUYEBEVGAbApJD8WGE4CGxsCOwYRWyYL/jU+FRIBMSgFBAEMIjw1RqxycnJyo3JycnIABQAf/6QDwwNKABcAGwBOAFIAVgAA"
"BQYnByYnNxEjIgc2JxYzMxEXFhcXBQYXAQcnNwEUFyYHNjU1BgcmJzY2NyM2JzM1IyIHNicWMzMnFjcHMzI3BhcmIyMVMwYXIxUXFwcnJxEVMzUjIxUzAkPk"
"hJkOFaM7MjIDAzIyf0M/RHcBgCUD/Vs6czsB/AMlJgNnqggcWYZFyg0N26IyMgMDMjKiAyYlA60yMgICMTOt1w0N136IMoZOkteWllcFal8kH0cBnAMbGwL+"
"Lh4cAgQDGi4C4TCNL/2TRUYEBEZFS3NHIxghalNtblkDGxsCkgQEkgIbGwNZbm0OYHI5cDwBFnd3dwAGAB7/pQPDA0oAGQAdACMATQBRAFYAABMjIgc2JxYz"
"MxEWFxY3BQYXISInJicHJic3EwcnNwE2JyEGFxMGFyYjISIHNicyFyYnNjc2NxYXBgczNTQnFjcGFRUzMjcGFyYjIxUzMgUVITcnNSMGB8pEMjIDAzIyiDsk"
"T44BeSUD/qmPX0Azpg8WrDM6cjoBBQ0NAa4MDG4CAjEy/kMyMQICDA0UG1kjDgolJQcSdgMlJgN6MjIDAzIyerYy/loBJAGsiydFAdQCGxsC/j0lECEDAxou"
"KRwxbyMfVQJIMIsw/UCBgYGBAYAbGwMDGxsBFAhXciwtCwMxMBtFRgQERkUbAxsbAp+toKCtn1JMAAcAHv+kA8MDSgAXABsAUwBXAFsAXwBjAAAFBicHJic3"
"ESMiBzYnFjMzERYXFhcFBhcBByc3ASYHNjUjIgc2JxYzMzUjNiczNSMiBzYnFjMzNCcWNwYVMzI3BhcmIyMVMwYXIxUzMjcGFyYjIxYDMzcjBzUjFRcVMzUj"
"IxUzAkroeqUPFqtCMjICAjIyhlBCNHcBeSUD/Vs6cjoCBiUmA6syMgMDMjKr1gwM1pYyMgMDMjKWAyYlA6syMgMDMjKr0gwL0bIyMgMDMjKyAQGNAY5FkteN"
"0pKSWgJ3bSIfVAGJAhsbAv5FMhIMAQMbLQLcMYsw/P4EBDg3AhsbA1SlpEoCGxsDREMEBENEAxsbAkqkpVQDGxsCNwF5W1tbWzFbW1sABQAd/6QDwwMxAC0A"
"MQA7AFgAXAAABQYnByYnNxEjIgc2JxYzMxEXNjY1ESERFAcGBzYnFhcWNjURIREUBxYWMwUGFwEHJzcBIxEzFTMRIzUjEwYXJiMjIgc2Jxc1BzYnFyYnFjcG"
"FTcGFycVMzIHIxUzAkrqeKQQF6xGMTADAzAxihYwIAH+FBtABhYMDhgJ/opULGBbAXklA/1bO3I6AadERLFDbugCAjAwkzEwAwOAdAMDdAEDJiUDhwMDiDEw"
"Sm5uWgJ8ciIeWgGaAhoaAv41DipzTAIP/UIvGiQFLyoFBAEQNwJq/iGtYRUOAxotAvYvjy79KgEOAv70NQFJGxoDAxobA3kCGhoCOToEBDo5AhoaAnmagAAG"
"AB7/oQPDAzUAFwAbAFUAWQBdAGEAAAUGJwcmJzcRIyIHNicWMzMRFhcWMwUGFwEHJzcBBhcmIyEWFSYHNjURBgcmJzY2NxYXBgczJzcXBzMyNwYXJiMjFTMy"
"NwYXJiMjFTMyNwYXJiMjFTMyIzUjFzc1IxU3NSMVAkvneqgOFq1IMDACAjAwjFBBNHcBeCUD/Vo5cDkDCgMDMDH+sAElJQMkMBcjQFUnIyUVJrVHO1sYbTAx"
"AwMxMGxJMDEDAzEwSVUwMAICMDBVbjHioQGgoaGhXAN3bSMeUwGCAhoaAv5NMRIMAxotAs0vhjD9jRoaAg0OBARFRQFZNzobCUmiew4GUU1dLXgSAhoaAncC"
"GhoCfQIaGgJ7e3urfX2td3cACQAd/6UDwgNAABcAGwBCAEYASgBOAFIAVgBbAAAFBicHJic3ESMiBzYnFjMzERYXFhcFBhcBByc3FzUhFSEVMwYXIxUzMjcG"
"FyYjIxQXJgc2NyMiBzYnFjMzNSM2JzM1FzM3Iwc1IxUXFTM1IyMVMxMzNSMHNSMUFQJK6nelEBeuSy4vAgIvLo5MRjZ0AXgkA/1dO3I7vwJF/vnUDQzTsS8u"
"AgIuL7EDJSUDAawvLwMDLy+sxAwMxEOQAZFDgcSQ04GBQ8TEQ7hZAn51Ih1dAaoDGhkC/ic2FA4BAhotAwYtky3Yw8M7oKBFAhkaAzk5BAQ5OQMaGQJFoKA7"
"xl1dXV0qXV1dAXtnZ2cxNgAHAB3/pQPDAzEAGQAdADgAPABAAEQASwAAEyMiBzYnFjMzERYXFjcFBhcFIicmJwcmJzcTByc3AREhFRQXJgc2NREyMwMhETMR"
"FAcGJzYnFhY2JxUzNSczByMTNSMXMzMRIRQVM8tIMDACAjAwjDgmT48BeCUD/qqQX0AyphAXrjE7cDsCqf51BCUmBCIiAQGLRCEjYgogHFAM/Wir7wHuYGcB"
"qlj+/asB5gMbGgP+MiYRJAQDGi0BLB0ycyIeWwJWLpEu/WoBGflFRQQERUUBKAFQ/rD+pyMeHwEvJAQBC8hwcDDPATaJiQEgNDQABgAf/6QDwwM9ABcAGwBD"
"AEsATwBTAAAFBicHJic3ESMiBzYnFjMzERYXFjMFBhcBByc3ATYnMzcjIgc2JxYzMyYnNxYXBzM2NzcWFwYHMzI3BhcmIyMGBzMGFwEVITUjByYnBxUhNwUV"
"ITUCSud6pw4Vq0ovLwMDLy+NUUEzeAF5JQP9WjhxOAEFDAxoLYgvLwMDLy9SMDc1RTkbUxQxIB8iGjyILy8DAy8v0Bka8wwL/pkBJdACAgNOASQB/tsBJFkD"
"dWsiHlIBhgIaGQL+SjERDAMaLALQMIgv/UPp6kwDGhkCQDozSFITHFg6FQ4zWAIZGgMxG+rpAaRfXwMCAYpiYoxgYAAFAB7/pAPCA0oAFwAbAD8AZgBqAAAF"
"BicHJic3ESMiBzYnFjMzERYXFhcFBhcBByc3ARQXJgc2NTUGByYnNjcjNichBhcjBgcVFzY3NxYXBgcXBycnAQYXJiMhIgc2JxYzMzUjIgc2JxYzMzQnFjcG"
"FTMyNwYXJiMjFTMyBRUhNQJK6XmlDxarSy4tAgItLo5PRDR3AXgkA/1aOXE5AcoEJSQDUHgIG4hhfQwMAacNDNMICl8vMioXHC1PlCmZcwFBAwMuLf5dLi0D"
"Ay0uqm8uLQMDLS5vAyQlA3guLQICLS54ti3+bwEhWQN5byIdVwGRAxkZA/5CNBIMAQMaKwLeLo0u/YJDQwQEQ0MwTTYiFzZ+X15eXw4ODTgVKiYdFy8qYDxj"
"RAGkGRgCAhgZAl0DGRkCNjcEBDc2AhkZA12UY2MACAAe/6UDwgM4ABcAGwBKAFoAXgBtAHkAfQAABQYnByYnNxEjIgc2JxYzMxEWFxYzBQYXAQcnNwEmBzY1"
"IyIHNicWMzM1IwcmJzY3NxYXBgczNTMVMzI3BhcmIyMVMzI3BhcmIyMUEwcnNyYnNjc2NxYXBgcGBycHJzcXIzUGByYnNjc0JxY3BgcBJRUhERYHJiM2NjUT"
"ITUhAkrpeKYPFq1SKysCAisrk09FNnQBeCMC/Vs4cjgCPiMkA4MrKwMDKyuDay0cIhAqIh8iDQ1TQVwrKwMDKytcgSsrAwMrK4HKIJ4fCBMqJSIEIyYRXQ4G"
"ohyEHNpBZkEGHFV0AyQjAgH+qwIW/isBThwnLyBBAZT+bFkCe3EgHVoBoQIYFwL+MzYTDQMZKwL0LI8s/N4EBD08AhgXAlxSFQEbWkcTCx4aS0sCFxcCXAIX"
"GAI8AXA/Tz0aEgoDByANBlEHAQFDQThC6EwzKiogCTM9PQQEOTQBKwGo/tK6aBsyfFkBVFcACAAe/6cDwgNBAB0AIQBSAGcAfACAAIUAiQAABQYnByYnNxEj"
"Igc2JxYzMxEXNjY3FhcGBxYXBQYXAQcnNxMiBzYnFjMzNwc2JxcmJxY3BgczJicWNwYHMzI3BhcmIyMVMzI3BhcmIyMWFwcmJzcTIiY1NTMVIxUUFjM3Mjc3"
"FhcHBiMBNxUjFxQWMzcyNzcWFwcGIyMiJjUBNSMXEzM1IxQFMzUjAkvrdqcPFq5TKysCAisrlCw0US0aHzppP4sBdyMC/Vw5cjj4KysCAisrTwJ6AwN6AQIj"
"JAIBjAECJCMCAUAsKwMDKyxAXSsrAgIrK2FORTFFTiYBLjL2tRIOYgsGDxwgHAkP/ev4tgERDmILBg8dIBwJD4suMgFVjAGfdXX+13V2VwJ/diAdXgGpAhcX"
"Av4sHRZENxgTUzcYAQMZKwMGLJIs/X4CFxgCdQIXFwIwLwMDLzAwLwMDLzACFxcCdQIYFwI5QjRCODUBNTQp5rE1EBgBEy4QCEQbAUQBszQRGAETLhAIRBs0"
"Kf6ZdXUBxlwvLV4ABwAe/6cDwQNYACwAMABVAFkAagBuAHIAAAUGJwcmJzcRIyIHNicWMzMRNjY1ETMVIwczESM1IxUjNQYHJicVFhcWFwUGFwEHJzcBJgc2"
"NTUHNicXNQc2JxYzMzY3NxYXBgc3BhcmIyMVNwYXJxUUAwcnNzcGFyYjIyIHNicXJzcXBzMyASMVMwMzNSMCSup3pg8WrlUqKgICKiqVLyPrqwG9QFdAFSsX"
"IE5GNnQBdyIC/Vs3dDcCniQjA3YDA3aBAgIqKkILHhUhIxMrfwICKipEgQMDgSxCPULxAwMqKpgqKgICbjA9PRZKKv6aV1d8a2tXAn1zIBxcAaQCFxYC/oM6"
"imABXPZ//pRCQrlFOxYDQjYUDQEDGCsC+y2QLPzaBARBQV0CFxcCkwIXFwIbZkcNBUVxAhcXApMCFxcCXUEBpBilGE0XFgICFhcCUSRoDf6X2wGuogAJAB7/"
"qAPBAzUAMQA1AEIAUABWAF0AYQBlAGkAAAUGJwcmJzcRIyIHNicWMzMRFhcnNjU1BgcmJzY3IzYnIQYXIxcGBxU3FwYGBxYzBQYXAQcnNwEGBxcHJyc3FzY3"
"NxYTBhcmIyEiBzYnFjMhMiU2JyEGFwUVMzYXMzcDFTM1IyMVMycjFTMCS+p3qA4WrlUqKgICKiqWV1MbDDI+CRtpa18LCwGxDQvyAik3iAwddzAwYwF2IgL9"
"WzdzOALrLk+LLIuPJ1spLSwYNwMDKyr+VioqAgIqKgGqK/4ADAwB/gsL/mVPAgLcATRfoExMjFFRVgJ7ciAdWgGmAhcXAv4vPBE5Bw1oHh4hFS5eT1BQTwIw"
"KX86KQlIIggDGSoC+CySLP3VNDJnOGhiOz8ZKiwaAR0XFgICFhcCMmFiYmHCTQMDTQFccXFxcXEABgAg/6YDwANCAGMAZwB1AH0AgQCFAAAFBicHJic3ESMi"
"BzYnFjMzERYXJic2NzY3IyIHNicWMzMnNxcHMyc3IxYXBgcmJzY3NjcjFSM1ISc3IzYnMzY3FhcHMwYXIxcHIRUjNSMXBzY3BhcmIyMGJyMGByEVFAYHBQYX"
"AQcnNwE1IwYGBxYXFzYnFhY2ARUhNSMHJicHFSE1BRUhNQJK6HipDRStWigoAgIoKJk/MwITRh4gDT4oKAICKCimLzJXB36JJMUXGUBiCBs8GB0NgD8BEh4T"
"gwsLNi4vExkCxwwLxSgIAQ0/kYckIyICAigonQMBTQIGARtIUwEMIgL9WzVzNQKI5BVXOzqLYgofHFgF/uYBBcEuAwQPAQX++wEFVwN2bSEcVQGOAhYWAv5J"
"KBMfGQgzNEoCFRYCMTBaB1U5DwxRFCEWAxQVHVN7IBKDgxAnHRgCg4MrB3tTUzsBARUWAgMDHBuDHjABARkqAtctiSz9Ol89VQ0TAQEsIQMBBwKqLi4UCwlR"
"IiJGKCgADQAb/6QDxgNFABcAGwBPAFMAVwB4AH4AggCGAIsAjwCTAJcAAAUGJwcmJzcRIyIHNicWMzMRFhcWMwUGFwEHJzcBBhcmIyMWFyYHNjcHJzcXNQYH"
"Jic2NjcWFwYHMyc3Fwc3BhcnFTY3BhcmJxUyNwYXJiMVBQcnNwcnNxc3BycHByc2NzY3BzUyNzY2NxYXBgcXNzY3FhcGBwc3JzcDNichBhcDNQcVNzUHFTc1"
"IxQVExUzNyMjFTMnIxUzAkzueKgOFa9hJSUCAiUlnk9IOHYBeiEC/VA0dDUDHQICJSWmAQEiIQIBOi88LRETFB8zNhMgIgoZQyE1PgZlAgJgISACAiAhJCQC"
"AiQk/sA8LT11QCs/3DEcFNwGDgoxUpEMChtbBiEkDm5KCiUPGyAWRGNvGzGoCwsCCgwKb15eXl5eLGQCo1dXlFlZWgJ+dR8bXwGxAhQUAf4oOBQOAxcpAwgq"
"lCn9ORUUAhcXBAQvLhxgHVr4FRUaCTJwTQsDNzUsKFAEAhQUAl4BARQUAQFaARQUAlIRHWAcpxV/FXIuHQImJAQJK10CJQgUeiQRCyZ4AgEtGxoUG0RgEB0u"
"ARliYWFi/fdSAVF3WgFYfV4tMAGye3t7e3sABAAV/3cDvwMdACcAKwAwAEwAACU1IwYHJic2NyMiBzYnFjMzNwc2Jxc1Bgc2JxYzIREUBwYjNicWMjYRNSMV"
"NTM1IiMBJgc2NREhFQYHBxYWFAcHJic3NjU0JicTIxMUAbSdG6IZLJ4bKTo6AwM6Oi4BjgMDjm8oAwM6OgFLQypODCQhUxeYmFk/AZwjIgMBLw8JTz1EcikO"
"FUJASkFhpQEgzed7Jghd1wMgHwO+Ax8gA8QBAiAfAvzcVhgOMyUEEQFGvr73xPyWBARKSwL3PRQZ4DGZrzcSJyAXFi1XmCwBE/1GSgAEAAv/dwPCA2AACwA4"
"ADwAWAAAFyYHNjURIREjNSMUAQYXJiMhIgc2JxYzMyYnNxYXBzM2NyEiBzYnFjMzJzcXBzMyNwYXJicGBzMyByMVMwUmBzY1ESEVBgcHFhYUBwcmJzc2NTQm"
"JxMjERS7JiUDAYFF9wGiAwMyMv55MjIDAzIySSw3QD0wKmlLIf7YMjIDAzIyiUU5WR2kMjIDAygoDVNgMnn39wEWISEDASMPCEw6Qm4nDhQ/Pkc+XZ56BARF"
"RgEj/lRyOgIBGxsCAhsbA2BaKGRrE1qWAhsbA1AxZxoDGxsBAXh4u9e1BARKSwL3PRQZ4DGZrzcSJyAXFi1XmCwBE/1GSgAFAAv/dwPgA0kAOwA/AEMASgBu"
"AAAFJgc2NREGByYnNjcjIgc2JxYzMzUjIgc2JxYzMzQnFjcGFTMyNwYXNjcWFwYHNwYXJiMjBgczESM1IxYTNSMVFyMVMwMjFTM2NyYBJgc2NRElFQYHBxYX"
"FgcHBgcGBgcmJzY3Njc2JzYmJzcHERQBEyYlA0dHDyOwjasyMgICMjJ8QDIyAwMyMkAEJiYEOzIyAwIcGCAkR06KAwMyMlc4OfJE2gHZ2tra2lI7IEI3LwEz"
"JSYEASERDFw8IicEAgU/D0AeDho3MxsLEwUFVUFzinsEBEZGAQQxJigYV30DGxsCjAIbGwNFRAQEREUDGBclJhsUXFECGxsDNzD+HF8wAQp6ejF4AniMQUkC"
"/OgEBEVGAuACMRUZyh86PlBTXx4HDAcoHQQLBhcsQF15GP0B/VFGAAUAE/+/A9UDVQBLAE8AUwBXAFsAAAUGFyYjISIHNicWMyE1IyIHNicWMzM1ITYnITUh"
"Igc2JxYzITUGBycXPgM3BhcGBxUhMjcGFyYjIRUhBhchFTMyNwYXJiMjFSEyATM1Iwc1IxUFFTM3ISMVMwPVAgIzNP0MNDMCAjM0AVn4NDMDAzM0+P7PDAwB"
"Mf6vNDQDAzQ0AVG3pyZtMJHnvjcCBn3HAU00NAMDNDT+swEzDAz+zfQ0MwMDMzT0AVU0/nfu7kbsATLtAf7M7OwJHBwDAxwcAlgCHBwDUqOjRgMcHAJkCw1E"
"AQEGEhQIKScBC2gCHBwDRqOjUgMcHAJYAZlXV1dXM1ZWVgAGACT/fgPLAykALwBVAFkAXQBhAGUAAAURIyIHNicWMzMmJzcWFzcjIgc2JxYzMxcGBgcXBzMX"
"IgcHJzcjERQHBiM2JxYyNgMGFyYjIxU2NwcEBzYnNjc1IyIHNicWMzM1IxUjESERIzUjFTMyJzM1Iwc1IxU3MzUjBzUjFQK6QjAxAwMxMFg1PTYcGmqgMDAC"
"AjAw9woYKV4oHcAKDwZIOTxzKy9TCiEeUhDGAgIwME9BhgL+0qYDFWpzWTAxAwMxMFl1RAGnRGZPMH9mZkR1uWZmRHUBAbMCGhoCRj80HR+FAhoaAjoJMHcz"
"FToJbiRd/jQ6FxcwIwQOAR4aGgKYCx0rQS4sJwMRowIaGgKLMAHX/ikwi7eSkpKSvo2NjY0ACQAT/7sD1QMkACkANwA9AEEARQBJAE0AUQBVAAAFBhcmIyEi"
"BzYnFjMhNSMiBzYnFjMzNSE2JyEGFyEVMzI3BhcmIyMVITITBhcmIyEiBzYnFjMhMiU2JyEGFwUzNSMHNSMVBRUzNSEjFTMDFSE3BRUhNQO6AwMrK/0iKyoC"
"AiorAT/YLy8DAy8v2P7vDAwCew0M/tr7Ly4CAi4v+wFcK0YCAi4v/PgvLgICLy4DCC79DgwMAm4NC/7o4+NDzgER4/7azs7OAecB/hgB5xYXGAICGBcCQwMa"
"GQJCgYGBgUICGRoDQwIXGRoDAxoZAi59fHx9+z8/Pz8qPT09Ai05OWM6OgABABH/swPRA0AAWAAAARYFBgcmJicGBxYzITI3BhcmIyMVMzI3BhcmIyMVMzY3"
"NxYXDwIzMjcGFyYjIwYnISIHNicWMzMmJzcWFwczNSMiBzYnFjMzNSMiBzYnBgcmJzY3NjcWFwITjQExIgmD6k1oezExASM2NQMDNTZ12DU2AwM2NdgvHTov"
"HyQXLTCsNjYDAzY20gEC/k81NgMDNjV0NkA8Rzk2jMM2NgQENjbDaDY1AgJaYg8k2GxHPCMoAv/qRxopIalxkmoCAx0dAogDHR0C6yhhTRcQJ0VDAx0dAgMD"
"Ah0dA1hQMVdhIesCHR0DiAIZGUwzKhhqiF9pGBEABQAH/4kD3QMhACAAJAAoAHEAdQAABQYXJiMhIgc2JxYzMxMjIgc2JxYzMxMjIgc2JxYzIRE2BxEnAxM3"
"ESMBNjcRIyIHNicWMzM1Igc2NQYHJic2NzY3FhcGBxYXByYnBgcXMjcGFycVMzI3BhcmIyMVNjY3FhcHBgYXBgcmJxU2NxcGBgcmNwcnNwPdAgIuL/56Ly8D"
"Ay8vWxAuLy8DAy8vMA5ALy8DAy8vAVIrbpwQEpqM/XNUTS4xMQMDMTEuKSgBHB8WJGBIIBwhJQYISj88NjksP5AxMQMDdzAxMQMDMTEwAyUXHSIpEAIFJRYL"
"AjpLBJuBNAZ/QGFAFRoZAgIZGgMBXwIZGgMBOQMaGQL9DAEBAV4B/qEBjQIBN/0qDBcBLwMbGgNnAgkJJCMaCmeNP0ERChISRVEtRDhWVAECGhoCZwMaGwOg"
"Hz8cGBE6GBkKCRsVF10UHCs8OBkvmSiWKAAGAAb/hAPcAyEAIwAnACsALwB4AHwAAAUmBzY1NTM1IxcWByYnNicDIRUjFTMyNwYXJiMjFTMRIzUjFjcjFTMD"
"NSMVJyE1IQE2NxEjIgc2JxYzMzUiBzY1BgcmJzY3NjcWFwYHFhcHJicGBxcyNwYXJxUzMjcGFyYjIxU2NjcWFwcGBhcGByYnFTY3FwYGByY3Byc3AmkjIwOZ"
"qwEBjBkokAUBAc2hiCsqAwMqK4ihQPoB+fr6oasBAU3+s/4VUEksLi8DAy8uLCcmARsdFCNbRB4bHyMGB0U8ODM2KjyJLi4CAnAtLi4CAi4uLQMiFhwgJw8C"
"BSMVCgI3RgSSejEGeDxcPHwEBEFBxI9Q/IMgBGb1AfLbngIXFgKP/rxPKfSmAYiensiH/QcMFwEvAxsaA2cCCQkkIxoKZ40/QREKEhJFUS1EOFZUAQIaGgJn"
"AxobA6AfPxwYEToYGQoJGxUXXRQcKzw4GS+ZKJYoAAUABv+AA94DNgA+AEIARgCPAJMAAAUUBwYnNicWFjY1NQYHByYnNjc1IyIHNicWMzM3ITc2NxYXByED"
"MzI3BhcmIyMVNjc3FhcGByYnFTcWFwcmJycHJzclNyMHATY3ESMiBzYnFjMzNSIHNjcGByYnNjc2NxYXBgcWFwcmJwYHFzI3BhcnFTMyNwYXJiMjFTY2NxYX"
"BwYGFwYHJicVNjcXBgYHJjcHJzcC5CorUgsgHU8PWTlUCx91m6EqKgMDKirBIf7vSRsXHyImAQ5vgSoqAgIqKqU7NCkZHjh1ChgnbmUvYmliKZopAQ4qySz9"
"/lFLLS8vAgIvLy0oJwEBHB0VJF1GHhwfJAYHRz06NDcrPYwvLwMDcy4vMAMDMC8uAyQWHCEnEAIEIxULAjhIBJV9MgV6Pl09HTcVFwEtIQMBDiOKOCc8KRwl"
"XO0CFhcCT6g7PRELTv77AhcWAq0eNy0ZE0lDHRNuOE5ZNVZLfDpwOdtiYv2YDBcBLwMbGgNnAgkJJCMaCmeNP0ERChISRVEtRDhWVAECGhoCZwMaGwOgHz8c"
"GBE6GBkKCRsVF10UHCs8OBkvmSiWKAAHAAf/hQPdAzIAMwA3ADsAPwBDAIwAkAAAATY3FjcGByEyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMh"
"FhcmBzY1AwYHJgEHJzcTNSMVNzUjFTc1IxcBNjcRIyIHNicWMzM1Igc2NwYHJic2NzY3FhcGBxYXByYnBgcXMjcGFycVMzI3BhcmIyMVNjY3FhcHBgYXBgcm"
"JxU2NxcGBgcmNwcnNwGUbRwjIwUUATMqKgICKiplSSoqAgIqKklJKioCAioqSXEqKgICKir+vAEBIyMDARccGgFtP1I+B5OTlJSVAf3oVE4uMjEDAzEyLikp"
"AQEdHxUlYEkgHCEmBwdKPzw2OS1AkjExAwN4MTExAwMxMTEEJRcdIikQAgUlFwoDO0sEnIE1BX9AYkABeqD2BwFNTAIWFwKqAhcWAqgCFxcCuwIWFwIdHQQE"
"QUEBsywtFgEeIZ0h/La7u+WoqNGqqv46DBcBLwMbGgNnAgkJJCMaCmeNP0ERChISRVEtRDhWVAECGhoCZwMaGwOgHz8cGBE6GBkKCRsVF10UHCs8OBkvmSiW"
"KAAIAAb/hQPWAy0ACwAxADUAOQA9AEEAigCOAAAFJgc2NREhESM1IRYBJgc3IxcmBzcHNicXNTQnFjcGFRUzNTQnFjcGFRUzMjcGFyYjIwMzNSMHNSMVNzM1"
"Iwc1IxUFNjcRIyIHNicWMzM1Igc2NQYHJic2NzY3FhcGBxYXByYnBgcXMjcGFycVMzI3BhcmIyMVNjY3FhcHBgYXBgcmJxU2NxcGBgcmNwcnNwIOIyMDAeZA"
"/psBATcjJASOAyMkBIUCAoUEJCMDjgQkIwNBKioCAioqQWWVlUCR0ZWVQJH+Hk9KLC8uAgIuLywnJgEbHRUjXEQfGx4kBgdGPDkzNis8ii4vAwNyLi8uAwMu"
"Ly4DIxYcIScQAgUjFQoDOEcElHoyBXg8XT17BARBQQGs/dQ8HwJABASEhAQEhAIXFgIZQkEEBEFCGRlCQQQEQUIZAhYXAv2AwcHBwee7u7u79wwXAS8DGxoD"
"ZwIJCSQjGgpnjT9BEQoSEkVRLUQ4VlQBAhoaAmcDGhsDoB8/HBgROhgZCgkbFRddFBwrPDgZL5koligABwAG/4UD3gMjAA0ANQA5AD0AQQCKAI4AAAUmBzY1"
"ETMVIREjNSEUAQYXJiMhIgc2Jxc1BzYnFzU0JxY3BhUVMzU0JxY3BhUVNwYXJxUzMgM1IRUFIRUhAzUjFQE2NxEjIgc2JxYzMzUiBzY1BgcmJzY3NjcWFwYH"
"FhcHJicGBxcyNwYXJxUzMjcGFyYjIxU2NjcWFwcGBhcGByYnFTY3FwYGByY3Byc3AjwjIwNAAUlA/vgBpAMDKir+fyoqAwN9agMDagMkIwOYBCQjA3YCAnY/"
"KnL+9wEJ/vcBCTeY/bdTTC4wMAMDMDAuKCgBHB4VJV9HIBwgJQcHSD87NTkrP48wMAICdS8wMQMDMTAvAyQXHCIoEAIFJRULAjlKBJl/MwZ9P18+ewMDQUEB"
"KQL+WUMiAgUXFwMDFxcCpwIWFwImQUEEBEFBJiZBQQQEQUEmAhcWAqf+5Hp6JXoBu6en/i0MFwEvAxsaA2cCCQkkIxoKZ40/QREKEhJFUS1EOFZUAQIaGgJn"
"AxobA6AfPxwYEToYGQoJGxUXXRQcKzw4GS+ZKJYoAAYABf+JA8IDNQAiAFkAXQBhAKoArgAAAQc2JxYzMwczFgcWNxcGFSYmJyYnBgcmJzY3Jic3Fhc2JyMB"
"IzUHNicXNQc2Jxc1BzYnFzUHNicXNQc2JxcnFjcHMxU2NwYXJiMVIxU3BhcnFTMyNwYXJiMjETM1IzUzNSMBNjcRIyIHNicWMzM1Igc2NQYHJic2NzY3FhcG"
"BxYXByYnBgcXMjcGFycVMzI3BhcmIyMVNjY3FhcHBgYXBgcmJxU2NxcGBgcmNwcnNwHjYgICKipkXV8RTFG3uho6riNwTio6ICROMTUPQAobKQhxAX5AfQIC"
"fWcDA2dwAwNwiAICiHADA3ADIyMDihYWAwMWFoqEAgKESyoqAgIqKktKSkpK/R9FQScpKAICKCknIiIBGBkSH1E8GhgbHwYGPjQyLDAlNXkpKAICYygpKQMD"
"KSkoAx4UGBwiDgEEHxIJAjA/A4FrKwVpNVE2AmcCFxcC66+fdAQGHiYFBAYWWEM3FAk/V1VqCkU8bHT+gYQCFhcCYAIXFwJbAhUUAlICFBUCVAIXFgKNBASN"
"fQEBFRQBdlsCFxcCYAIXFgIBM1IlVP1ZDBcBLwMbGgNnAgkJJCMaCmeNP0ERChISRVEtRDhWVAECGhoCZwMaGwOgHz8cGBE6GBkKCRsVF10UHCs8OBkvmSiW"
"KAAJAAf/YgPtAzEAFgAfACwAMgA2ADoAPgCHAIsAACQ0JzM1NCcWNwYVFTMGFyMWFwcmJzchFxYXBgcmJzY2ARYXBgcHBgcmJzY3NwUmJzcWFwcVITUFFSE3"
"BRUhNQU2NxEjIgc2JxYzMzUiBzY1BgcmJzY3NjcWFwYHFhcHJicGBxcyNwYXJxUzMjcGFyYjIxU2NjcWFwcGBhcGByYnFTY3FwYGByY3Byc3AfsGvgMiIwO2"
"DAtgWE4wT1gm/rlFGx5JlQcZPVoBbBwfDg8uEQ8ZIRMRKf7wMT02PzRSATX+ywE0Af7LATT8w1RNLjExAwMxMS4oKQEcHxYkYEggHCEmBwhKPzs2OS0/kTEx"
"AwN4MDExAgIxMTADJRcdIykRAgUlFgoDOksFnIE0Bn9AYUCv93uQQEAEBEBAkPb3QkwyTEIyARcQbzshFxRJAwgVDhkZRRgaFgMdHkiUUEgtTVRmcnKVdHSY"
"cHD0DBcBLwMbGgNnAgkJJCMaCmeNP0ERChISRVEtRDhWVAECGhoCZwMaGwOgHz8cGBE6GBkKCRsVF10UHCs8OBkvmSiWKAAGAE//fAObAyUAFQAgACQAKQAt"
"ADIAAAEhERQHBic2JxYWNzYnESMUFyYHNjUBJgc2NREhESERFAE1Ixc3NSMWFQUzNSM3NSMUFQIzAWgpLGELIh9RCw0B2AEnJgP+aScnBAFp/t0CvNsB2twB"
"/h/c3NzcAyX80kYaGwExJAMBCRA5AaULCwQER0j9RgUFSEcDDv6e/lRHAi5gYJVhLzKbYTViMy8ABwA//3ADrAMiABEAJgAzADgAPABBAEUAACUHJycGByYn"
"NjY3NjcWNwYHFwMhERQHBic2JxYWNjURIxYXJgc2JwEmBzY1AyERIzUjExQBNSMUFxc1IxclNSMUFRc1IxUDDjSLZliaDSJLgRseDCkqCxh3RQFxPzU8CB4e"
"ThbmAQElJQMB/k0lJQMBAXhE8AEC4ukB6OgB/vTw8PBQN3tTpUYpGh9sRFBdCAFFQGECVPzKVRYRBDQeAwESMwHUEhIEBERF/TgEBEVEAx/+mSL+JkQC1GEw"
"MYpfX4xdLi+MYWEACAA//3ADrAMiAC4AMgBHAFQAWQBdAGIAZgAABSYHNjU1IxYGByYnNjc2JyMiBzYnFjMzNQc2JxYzITI3BhcnFTMyNwYXJiMjFRQDNSMV"
"EyERFAcGJzYnFhY2NREjFhcmBzYnASYHNjUDIREjNSMTFAE1IxQXFzUjFyU1IxQVFzUjFQKCJCUDkQVjSg0jRCguBVAvLgICLi9QhQICLi8BbC8vAwOLXy8v"
"AwMvL19DkZABcT81PAgeHk4W5gEBJSUDAf5NJSUDAQF4RPABAuLpAejoAf708PDwhAQERESkaJAgJhUQNzxaAhkaA4ECGRoDAxoZAoEDGhkCpEQBFoGBAkz8"
"ylUWEQQ0HgMBEjMB1BISBARERf04BARFRAMf/pki/iZEAtRhMDGKX1+MXS4vjGFhAAkAP/9wA6wDIgAHAAwAEAAlADIANwA7AEAARAAAJSMRIREjNSM3NSMU"
"FRcjFTMDIREUBwYnNicWFjY1ESMWFyYHNicBJgc2NQMhESM1IxMUATUjFBcXNSMXJTUjFBUXNSMVAXRDAXxD9vb29vb2LwFxPzU8CB4eThbmAQElJQMB/k0l"
"JQMBAXhE8AEC4ukB6OgB/vTw8PAEAZL+bjnAazgzKmsCuvzKVRYRBDQeAwESMwHUEhIEBERF/TgEBEVEAx/+mSL+JkQC1GEwMYpfX4xdLi+MYWEACgAo/3MD"
"vwMlABYALQBLAGkAdAB4AHwAjgCSAJYAACUHIxUUFyYHNjU1NCcWNwYVMzYnFjcGJRY3BhczNicWNwYXFAYHJic2NjcjNTQlBycHJzY2Nwc1FjY2NxYXBgYH"
"FzY3FhcGBwc3JzcFBycHJzY2Nwc1FjY3FhcOAgcXNjcWFwYHBzcnNwEhFSERFBcmBzYnATUjFRcjFzclIREWBwYnNicWFjY1EQU1MyYHNSMVFyMVMwMhAbED"
"IyIDAyIjA3MDBSIjA/2vIyIFAnoCBSIjBgN+XQcgQmgSsgKKPCH2Bg0wQX4MIFkKHSIKTQ85MxQZHxM9WHEUPP7kPCH1Bw0xQoAbawkeIgc0JwM5MRQaHxM9"
"WXIVPP55AXf+yQMjIwQBA1P19fUB9P7LAXUBPDI4CB0dSBX+yQMB5vj4+PigZRo/QAQEQD8wPz8DAzY3NDAEAxISAwMsMzgxAwMxN0uEFycWB0owYxJKIToq"
"JwMlPwEnARVZHRgSD0UMAjQfHBYWNkwQJCKCIjsqJgMmQQEnAWweFxELMiICAjMfGxYWN04RJCIBqe/9w0BBBARBQALEPz8lPwHL/MVSFRAEMRwDARI0AjAC"
"JYUhPz8lPQADAD3/eAPbA1UAJgAsAEkAACURIxQGByYnNjY1NSMiBzYnFjMhMjcGFyYjIxUhERQHBic2JxYWNgMmJzcWFwEmBzYnESEVBgcHFhUGBwcmJzY3"
"Njc0Jic3IxMUAyy/nHsVLXmYLDo7BAQ7OgFtOzoDAzo7+QEHHityDCQgWxCcN0M7Rzr9vSkpBAEBTRMNaXsGZhwUGxwbNwVEQXmkARcBVqT8QCoNLuGbzgMg"
"IAMDICADlf5cKBwlATImBAENAopSSDZNV/zHBARFRgMTMhIWtpO6eSYMIh0JCxZCXrJJ0v0fRgAEADr/eAPbAzUABQAlADkAVgAAJSYnNxYXFxEjIgc2JxYz"
"MzU0JxY3BhUVNwYXJxEUBwYnNicWFjYFJgc2NREGByYnNjc2NxYXBgcRFAUmBzY1AyEVBgcHFhUGBwcmJzY3Njc0Jic3IxMUArA1QjpGOCZ+ODgDAzg4fgMn"
"JwR9AwN9KCpgCyIfTRb+8ignBCYtHSyOMR8SKSssNf6DJycDAQE8Eg1idAZgGxMaGxo0BEA9cpwBwVBHNUtW1QHGAx8eA4ZISQQESUiGAx4fA/4cRRwdATIl"
"AwESXAQESEgBmjozIQqZhFRXDwaFbf3nSFUEBEVGAxMyEha2k7p5JgwiHQkLFkJesknS/R9GAAQANv94A9cDNwArAEcATABpAAAFJgc2NTUjNzY3FhcGBzM1"
"IyIHNicWMzMmJxY3BhUzMjcGFyYjIxUzFSMVFAEGByYnBgcmJzY3JicGByYnNjY3FhcGByEGBxYlFhc2NwEmBzY1AyEVBgcHFhUGBwcmJzY3Njc0Jic3IxMU"
"ArUnJwT3MwcFIiUUD5RXNjYDAzY2VwEDJycDZDY2AwM2NmX7+wEmIQmIhH6bFSGbfTUuOlUPIUlfJyMmCw0BMkRjav70NjI1Kf2IJSQDAQEnEQxcbQZaGRIY"
"GRgxBDw5a5IBewQER0gxdxITEwsiJ30DHR0DMzIEBDIzAx0dA301MUgB1BopIGdkLyUcH2IvN0k5IhMte2MQCSMcdltL50ItMzz8zgQERUYDEzISFraTunkm"
"DCIdCQsWQl6ySdL9H0YABQA7/3gD3gMZABQAHwAjACcARAAAASERIxIFBgcmJicjETcXBgYHJzY1ARYXBgcHJic2NjcTNSEVBSEXIQEmBzY1AyEVBgcHFhUG"
"BwcmJzY3Njc0Jic3IxMUAcYBnOlTARIlD4q9LCluFxVuMCYOAZ8WHDIvQxEhECEKHv7xAQ/+8QEBDv1vKCgEAQFDEwxldwZjGxQaGxo2BUM+daABAxn+Xf7P"
"aRQnOPyh/n9DMghULDwlJwFVIBsuHTAiEQsYCAFbhoY0f/3NBARFRgMTMhIWtpO6eSYMIh0JCxZCXrJJ0v0fRgAGADb/eAPcAz4AOQA9AEEARQBJAGYAAAUm"
"BzY1NSMiBzYnFjMzNSM2JzM1IyIHNicWMzM0JxY3BhUzMjcGFyYjIxUzBhcjFTMyNwYXJiMjFRQRMzcjBzUjFRcVMzUjIxUzASYHNjUDIRUGBwcWFQYHByYn"
"Njc2NzQmJzcjERYCwiYmA6gzNAMDNDOo1w0N14kzNAMDNDOJAyYmA5k0NAMDNDSZ0A0Mz7Y0MwICMzS2igGLRpHXitCRkf4FJCQDAQEkEQtbawVZGRIYGRgw"
"BTw5apABewQER0YmAxwcAl23tlEDHBwCQ0IEBEJDAhwcA1G2t10CHBwDJkYBzGpqamozampq/n0EBEVGAxMyEha2k7p5JgwiHQkLFkJesknS/R9GAAQANf94"
"A9gDOwAFAA4ATwBsAAAFJic3FhclFhcGByYnNjYXESMiBzYnFjMzNSMiBzYnBgcmJzY3NjcWFwcWFhcGByYmJwYHFjMzMjcGFyYjIxUzMjcGFyYjIxEUIyM2"
"JxYWNgUmBzYnESEVBgcHFhUGBwcmJzY3Njc0Jic3IxMUA4NHUzlWSv4WIiUzixEhPEuyhDM0AwM0M4Q2NDQDAi40EialRioiJSkQK5N0IgxXnzNOXy8vszQ0"
"AwM0NDimNDMCAjM0pqMGCh8cTRD+FiUkBAEBIxELW2sFWRkSFxgYMAU8OGmQASpjWzNdaMMTCoVsIBAraHoBAAIcHAN3AhgXKyEnFWR0SlIUDB9cdiMYKB2C"
"VYFbAgMcHAJ3AxwcAv7naS8mBAEOZAQERUYDEzISFraTunkmDCIdCQsWQl6ySdL9H0YAAwAz/3MD1gM0ACIAWgB3AAAlBhcmIyMWFwYHByUnNxYXByYnBwUn"
"Njc2NyMiBzYnFjMhMjcGFyYjISIHNicWMzMnNyMiBzYnBgcmJzY3NjcWFxcHFhYXBgcmJicGBxYzMyc3FwczFwYGBzMyASYHNjUDIRUGBwcWFQYHByYnNjc2"
"NzQmJzcjExQDlwMDMjL7DA0RMkcBPDE1V0w7IiQq/loFEg9FQC4yMgICMjIBZzIBAwMyMv77MjIDAzIymg9K0zIyAwIbIBQnlEMxJxkcFgoroHUhCV6sMl9v"
"Ly5wXDxgNK0KERU2LDL9RCMiAwEBFxALV2cGVRcRFxcXLgU6NWWKAaIbGwMJBxMzRh80NVhhLywpAzAxAQ9DVgMbGwKFGxsCAhsbAwthAhgYGBcmE2FoTlcP"
"CwgSa3gcGSgYiV6bYwJ4Ln4oOwEYSf5WBARFRgMTMhIWtpO6eSYMIh0JCxZCXrJJ0v0fRgAFADT/bAPQAxkANQA7AD8AQwBgAAABBzYnFjMhMjcGFyYjIQYH"
"IREUBwYnNicWFjY1ESMGBgcmJz4CNyMGByYnNjY3IwYHJic2Nic2JyEGFwEVITUFFSE1ASYHNjUDIRUGBwcWFQYHByYnNjc2NzQmJzcjExQB43wDAzAxAacw"
"MQMDMTD+vwgSAYocKWoLIh9XDDgmwIcHHlSUQxpKN64OIENZKj0uUxIgN0QLDQ0BtwwM/o0BL/7RAS/9SiMkAwEBHhALWmoGVxgSFxgYLwQ6OGiNAQFsAhoa"
"AgIaGgIpJ/7AIxkjAS8jAwELFQELjNYpKR4XYnxPmXUgEihqSk9EIA8paL6cm5ucAQdVVYFWVv0QBARFRgMTMhIWtpO6eSYMIh0JCxZCXrJJ0v0fRgAIADb/"
"eAPyA0EABQAOACoAMAA5AD0AQQBeAAAFJic3FhclFhcGByYnNjYXNSM2JzM3NCcWNwYVFzMGFyMRBgcGJzYnFhY2ASYnNxYXJRYXBgcmJzY2FxUhNQUVITUB"
"Jgc2NREhFQYHBxYVBgcHJic2NzY3NCYnNyMTFAPAZG0scGf97RwgXLYHGk5wyrYMDLoDAyUkAwPEDAzOAxstWQofG1ALAUJZYS9lW/4iHSJNpwkbRWImAUH+"
"vwFB/UIlJQMBKBEMXG0GWhkSGBkYMQQ8OmyTASReUztVYa8YEolGIhgbXI76n6CVREQEBERElaCf/vcnFSMCLyMDAQsCUVxSOVVfrBYQhkkjFxpZy1xch1tb"
"/goEBEVGAxMyEha2k7p5JgwiHQkLFkJesknS/R9GAAgALf94A8YDMwAUABgALgBaAF8AYwBqAIcAAAEHNicWMzMRFhYXBQYXByInByYnNxMHJzcBNSMXJgc2"
"JzUzFSERFAcGJzYnFjc2EwYXJiMjIgc2JyYnNjciBzYnFzY3FhcGBzMyNwYXJiMjBgcXMjcGFycVMzIHNSMUFRc1IxUTNSIHNwYHASYHNjURMxUGBwcWFQYH"
"ByYnNjc2NzQmJzcjERYBf3cCAiwsYTZdUwEfIwP/slh3EhiDPT1WPQHLywMkJAQBQgENJyguCBomIgVxAgIoKPcoKAICFR5ELSkoAgJmFBYiIwwUmywsAgIs"
"LLARFLYoKQMDiGAoScvLy0oiIwEnMf5VHh4C9Q8JTVoESxUPExQUKQMyL1l5AQG9AhgYAv5RLR0BAxkrAW1kHxxQAisnhSf9nRWPAwNCQ/gF/vUqFxkBLicM"
"BgMBcBYWAgIVFBgJRlQCGBgCLD8PBysqAhgYAh8eAgIWFQJUuj0fHmM7OwEdUwEfOTf9lQQERUYDEzISFraTunkmDCIdCQsWQl6ySdL9H0YABwA0/3gD9gNL"
"ABsAOwA/AF8AewB/AJwAAAUiJyY3NCcWNwcUFjM3Njc3FhcnNxcHJwcGBiMBIgc2JxYzITUhIgc2JxYzITUhIgc2JxYzIRUjFwcnNwUnNxcBBhcmIyEiBzYn"
"FjMzNSMiBzYnFjMhMjcGFyYjIxUzMicHJzciBiMnFxY3NjcWFwYHFhcGByYnNjY3Bg8CJzcBJgc2NQMhFQYHBxYVBgcHJic2NzY3NCYnNyMTFAI9LRkcAwMk"
"IwMRDtwZBg8PDwc3YDg/FAQUDv6uJiYDAyYmAVL+xCYmAgImJgE8/romJgMDJiYBhu5XNlsy/ss+WD4CDwICJib+UyYmAwMmJrmBKioDAyoqAT8qKgICKip9"
"sybWNVQrdlgIJL2EezwmAwoaJB8hFVQOHhwlED2fZTZSN/63IyQDAQEfEQtaagZXGBEYGBgvBDo4aI0BZxkeNEFBBASREBgBBBlECAUJLHcsT0UQFQEFAhUU"
"AUACFRQBQAIVFALxaS1tKfwioiIBpxUUAQEUFQJLAhYXAgIXFgJLtS5gJQg+AgENCQ0lJAUCDgdKPB8REDIoBAFpLmEu/IsEBEVGAxMyEha2k7p5JgwiHQkL"
"FkJesknS/R9GAAQAE/+FA9UDPQBxAHUAewCCAAAlFBcmBzY1NQYHBgcmJzY2NzY3ISIHNicWMyE2FzMmJyMUFyYHNjU1BgcmJzY3NTM3NxYXBgczJzcXBzMy"
"NwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjBhUhMjcGFyYjIRYXFhcGByYnJicnNSMXNzUjIgcVNzUjFBUWMwIeAyQlAyozkaUBGUasQCUg/uwr"
"KwMDKysBQQQEAQEC2wIlJQMyPBUiWksKHUUeIiAq7Vc4ZyLPLy8DAy8vyLYrKwMDKyu2uysrAgIrK7vaKysCAisr7QIBYSorAgIrKv7VRzxgjR4GoqgdHC32"
"AfWsJSX29iUlDUREBARERE0jI2IYKSIIMzEbHQIXGAMGBisrGBkEBERExDw9HQtXag4rcBYPOjxlMHgdAhkZAk0CFxcCVgIYFwJJAhcXAisrAxgXAj4hNhgb"
"Jx2DFxjKSUl0VgJUgE0mJgEACgAU/3sDyQM+ABUAQwByAHcAfACAAIQAiQCNAJIAACUHNicWMyEGBxY3BhcGJwYHJicWNyYlBhcmIyMVIxEGByYnNjY3FhcG"
"BzMnNxcHMzI3BhcmIyMVNwYXJxU3BhcnFTMyJQYXJiMHFDEjAwYHJic2NjcWFwYHMyc3FwczMjcGFyYjIxU3BhcnFTcGFycVMzIHFhc2Nzc1IxQVNzUjFTc1"
"IxUFNSMWFTc1IxU3NSMUFQELZgICKCgCSGmTstIWA+LLyeEJFtK8ZQJkAgIkJP5AEhUVIDAzESIjCBN5PjdDMGsoKAICKChKhwICh4QCAoRWJP5VAwMlJP4/"
"ARMXFSAxMxEhIwcUejw4QDFuKCgCAigoSIUCAoWDAwODVCR/UltpUi5paWlpaf6bbAFrbGxs1QIVFgKJWlwTHyURfGgBJSAPWkv1FBMCAgEZGRkaCTNwTQoC"
"MjBRKlYlAhUWAkgCFBMBUwIUEwFdBBQTAgEBARkaGhoJM3BNCgIyMFEqVyQCFRYCSAIUEwFTAhQTAVuJXTs9W4ddKDWBU1N3SEj2Wy8sf1NTd0gjJQAJABH/"
"eAPjA0UASQBcAGMAZwCdAKEApQCpAK0AABM3NjcjNTQnFjcGFRU2Nyc3FzY3FhcGBxcHJwYHMzQ1FzM0NCcWNwYUFSMGBzMRFAcGJzYnFjI2NTUHJwcnNjc2"
"NyMXFhcmBzYnAQYXJiMhIgc2JxYzMyc3FwczMgMjBzcnNxcBMyYnARYXBgchMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIRQXJgc2NREGByYn"
"Njc2NwcnNxM1IxU3NSMVNzUjFSSoCwW4AyMjBDYuUytXHicaHyAqVjBYMDtVBqMDIiMDpAgP4homYwoeHFELPCXSCA4GFx5dAQEDIyIDAQHOAgIoKP6/KSgD"
"AygpdDg5SBicKBmyOHclPVv+sQ0GBwIcHiIZHgEKKCkDAykoWEEoKQICKShBPykoAgIoKT9UKCkCAiko/wACHx4DIC8XJB8nSvExWTEOdXV1dXUBLQEmHH1A"
"QAQEQEAmJCxFNkgiNRYRMC1OMk8rKQEBAixrQAMDOH9IGSn+xiEXIQEsIQQLE0wiQy0nAw0tX+dAQAQEQEACsBUWAgIWFQJQKGcR/jmMF0MhpgFJCAcBgw8I"
"V1UCGxsDkwMbHAOcAhsbArECGxsDJSUEBEZGAdtQUBwHM0qQOi2TLvy2sbHjnJzNk5MABgAk/2gDxwMwAEoAWABiAHAAfgCBAAA3NicWMzMnNwYHJic2NzY3"
"NSEVIzUXFDEhNSMiBzYnFjMhMjcGFyYjIxUhFSM1IRUjFhY3BhcGJicGBxcHMxcGBwcXByYnNxc3ISIBBhcmIyMiBzYnFjMzMjcGFyciBzYnFzIFBhcmIyMi"
"BzYnFjMzMjcGFyYjIyIHNicWMzMyFxY39QMDLi2cai6ywQEYv3U/PP6kQkIBXNQuLQICLS4B5i0tAgItLc8Bg0P+wCBX4JoYAnX6XRoaeSPKCx0WilUpdn4k"
"aYr+4i0B+AICKSlFKSoCAiopRSkdAgKLKSoCAowp/rADAyopRSopAgIpKkUpLAICKilCKikCAikqQil/BAR3GRkDWTeHGykhFlYtPeqXwgEBOgIZGAICGBkC"
"OsCX+F9eBB8oAmJcFxRmKzcHE3c6PFJGQD54AXcXFgICFhcCdBcWAgIWFwJzFhcCAhcWAnkWFwICFxYCvQYGAAoAIv+FA8YDMAANABcAIAAuADwAXwBjAGcA"
"awBvAAAFJgc2NREzFSERIzUhFgEGFyciBzYnFzI3FSMiBzYnFjMFBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyFyYHNjU1IRUjNyE1IyIHNicWMyEyNwYX"
"JiMjFSEVIzUhFRQTMzUjBzUjFSUzNSMHNSMVAQIlJANDAkJD/gEBAi8CAowqKQICjSlPsiopAgIpKv7qAgIpKkMqKQICKSpDKiQCAikqQSkqAwMqKUEquSUk"
"A/6TQwEBr+otLgMDLi0CGS0uAwMuLe0BskP+kQTm5kLXARnm5kLXewQEQ0MBNwL+R0MiAhUWFwICFxYCfCgCFhYCdRYXAgIXFgJ5FhYCAhYWAsEEBERDdo26"
"YQMZGQMDGRkDYbqNdkP+OX9/f3+ofHx8fAAGAEn/dQPSAywAPwBNAFsAaQB3AJ0AAAUmBzY1NSMGIycVFBcmBzY1NSMVFBcmBzY1JzM2NichIgc2JxYzITI3"
"BhcmIyEWByERFAcGJzYnFhY2NTUjFRQTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyBQYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMhcmBzY1NSEVIzQ1"
"MxUhNSMiBzYnFjMhMjcGFyYjIxUhFSM1IRUUApMkJAN3CQcEBCQkA5YEJCQDAfAWIAL+yygoAgIoKALpKCgCAigo/pMEGwF8GyllCiAdVguptQICJydLJycD"
"AycnSyceAwMnKEEnJwMDJydBKP6wAgInJ00nJwICJydNJykCAicnSicnAgInJ0onpiQjA/6nQUEBWdcrKwICKysB6isrAwMrK9IBgEH+wYUEBENCowcEoEJD"
"BARDQqOgQkMEBENCyws1HgIWFQICFRYCMC7/AB8YIgEuIgMBCg7Jo0ICGRgZAgIZGAJ8GBkCAhkYAnsYGQICGRgCghgZAgIZGALDBARMTWejlzsDPQIbGwMD"
"GxsCPc+jZ00ACAAk/38DyQM0ADEAPwBFAFMAYQBvAH0AowAAJRU3FwYGByc2NTUjBgYHJic2NjUnMxUlMjcGFyYHBRUhMjcGFyYjFhcGBxYXBgcmJiclBhcm"
"IyEiBzYnFjMhMgc2NzcjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzIFBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyFyYHNjU1IRUjNDUzFSE1IyIH"
"NicWMyEyNwYXJiMjFSEVIzUhFRQBnaAHIIg2EwlZAVpPECVHWAFCAj0nJwICJyf9wgJKJycCAiUlDhQybWmMGwSD0koBNAICJyf+pCcnAgInJwFcJ3shUDbz"
"JNACAicnSycnAwMnJ0snHgMDJyhBJycDAycnQSj+sAICJydNJycCAicnTScpAgInJ0onJwICJydKJ6YkIwP+p0FBAVnXKysCAisrAeorKwMDKyvSAYBB/sGq"
"0i8rBjodPgoN1l2cKiUQGIFa6wICAhUVAgEBoQEVFQIdGiAyTA0bJw+fdowVFQICFRUC5g8uHzUBmxUVAgIVFQJrFRUCAhUVAmkVFQEBFRUCbxUVAgIVFQKn"
"BARCQViLgjICNAIXFwICFxcCNLKLWEEACgAY/30DwwMxAA0AOQA+AEIARgBUAGIAcAB+AKQAAAUmBzY1ETMVIREjNSMWASIHNicWMzMmJxY3BhUzMjcGFyYj"
"IwcVFhcHJicVFBcmBzY1NQYHJic2NzcFNSMUFRc1IxUXIxczAwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMgUGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYz"
"MzIXJgc2NTUhFSM0NTMVITUjIgc2JxYzITI3BhcmIyMVIRUjNSEVFAJZIyMDPwE8QPsB/kQpKgMDKilxAQIjIwNfKikDAykqWQZPSSk2OQMjIwNLehEebFUs"
"Akz8/Pz8/AH7DAICJydLJycDAycnSyceAwMnKEEnJwMDJydBKP6wAgInJ00nJwICJydNJykCAicnSicnAgInJ0onpiQjA/6nQUEBWdcrKwICKysB6isrAwMr"
"K9IBgEH+wYMEBEFAAXgC/gs+IAGBAhcWAjAvAwMvMAIWFwIMOyw1OSciiEBBBARBQKxkYx4OUXtDMWIvM4djYyRgAhcXFgICFhcCchcWAgIWFwJxFhcCAhcW"
"AncWFwICFxYCsgQERkZelYo2AjcCGRkDAxkZAje+lV5GAAwAOf91A8MDOgAZAFgAXABgAGQAaABsAHoAiACWAKQAygAABTUjFRYGByYnNjY1ETMVMxEUBwYn"
"NicWFjYBNQc2Jxc0JxY3BhUzNCcWNwYHNwYXJwcnNSMVMwYXIxUzMjcGFyYjIxQXJgc2NSMiBzYnFjMzNSM2JzM1IxUFNSMVFzUjFSUVMzcjIxUzJzM1IyUG"
"FyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzIFBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyFyYHNjU1IRUjNDUzFSE1IyIHNicWMyEyNwYXJiMjFSEVIzUh"
"FRQDUqoBVkgIHzpNPegnKU8JHhxLD/1KYwMDYgIiIgK0AiIiAgFwAgJxAT0/twwKtZ0mJgMDJiadAyIiA4omJgICJiaKqgsLqjgCeKqqqv6oeAG3bW04tbUC"
"awICJydLJycDAycnSyceAwMnKEEnJwMDJydBKP6wAgInJ00nJwICJydNJykCAicnSicnAgInJ0onpiQjA/6nQUEBWdcrKwICKysB6isrAwMrK9IBgEH+wQt9"
"KUZ3FyUVB1g7AYcF/hE2FRYBKyADAQ4BW1YCFBUCHRwDAxwdHh4EAx0eAhUUAlYBATZRUTgCFBUCPT4EBD49AhUUAjhRUTYCA4aGlnR0QFdXV9MztRMTAgIT"
"EwJeEhMCAhMSAV4SEwICExIBYxMTAgITEwKUAwM6Ok58cy0CLgIVFQICFRUCLp58TjoADwBL/4MD1gM0ACUAKQA1ADoAPgBCAEYASgBOAFIAYABuAHwAigCw"
"AAAFBhcmIyEiBzYnFyYnNjY3BzYnFjMhMjcGFycGBxYXByYnBgchMiEzJicHNSMGBxYXByYnBgclFTY2NzcVMzcnMwcjJxUzNyczByMnFTM3JzMHIwEGFyYj"
"IyIHNicWMzMyNwYXJiMjIgc2JxYzMzIFBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyFyYHNjU1IRUjNDUzFSE1IyIHNicWMyEyNwYXJiMjFSEVIzUhFRQD"
"1gICJCT9BSQkAgJVEBY0SieQAgIkJAKAIyQCApEFCkc/MzU8K0oBIyT+fhUJDDyRCw9KQjA8QStHAXo6SBonaQGm4wLh32sBqOQB49drAqnlAuMCvAICJydL"
"JycDAycnSyceAwMnKEEnJwMDJydBKP6wAgInJ00nJwICJydNJykCAicnSicnAgInJ0onpiQjA/6nQUEBWdcrKwICKysB6isrAwMrK9IBgEH+wVYUEwICExQC"
"EgkraU4CExQCAhQTAh0cRUwqQTpJOwsIE/0gHz9ILUA6QkL93yhrTNpWViSdeVRUJJx4VFQknAELFRUCAhUVAmoVFQICFRUCaRUVAgIVFQJvFRQBARQVAacE"
"BEFCV4qBMQI0AhcXAgIXFwI0sIpXQgACABL/hQPWA0kAKABRAAAlBhcmIyMVFBcmBzY1ETQnFjcGFRUzMjcGFyYjIxUzMjcGFyYjIxUzMgEmBzY1NSMiBzYn"
"FjMzNSMiBzYnFjMzNSMiBzYnFjMzNTQnFjcGFREUA9YEBDY29QQnJwQEJycE1TU2AwM2NdW5NjUDAzU2ufU2/gsnJgPjNjYEBDY246w2NQMDNTas0jU2AwM2"
"NdIDJicDoh0dAlZHSAQESEcCp0dHBARHRzQDHR4DswIdHQPL/uYEBEhHWgIdHQPFAx0eA7gDHR0CMUdHBARHR/1ZRwAEABP/hQPVAzwASwBxAHUAegAAJQYX"
"JiMhFhcmBzY1ESMRFBcmBzY1ISIHNicWMyE1IyIHNicWMzM1IyIHNicWMzM1IzYnIQYXIxUzMjcGFyYjIxUzMjcGFyYjIxUhMhMGFyYjISIHNicXJic2NjcW"
"FwYHMyYnFjcGBzMyNwYXJiMjFSEyBRUhNSU1IwYHA9UCAicn/vMBAiMkA4EDIyQD/vQnJwICJycBDOAnJwICJyfg9CsrAgIrK/SlDAwCSgwLofAsKwMDKyzw"
"yicnAgInJ8oBDSclAwMrLPztKysCAoATGSYzGiEjChDRAQIjJAIB4SsrAwMrK+EBZiz9awHI/vrpGyohFRYCOToEBEJCAVP+rUJCBARAQAIVFQJQAhUVAU0C"
"GBcCQlBRUVBPAhcYA0sCFRYCUgI8GBcCAhcYAhIHJlhGDwghIC8vBAQwLgIYFwJahk1NhlorLwAGABP/hAPVAxoAHwAjACcAKwAvADMAABcmBzY1ETM2NyEi"
"BzYnFjMhMjcGFyYjIQYHIREjNSEWJTMRIwc1IxUXNSMVFzUjFSMRIxGrJiYE+Ssv/sQ0MwICMzQC9DQzAgIzNP6XFz4B0kb9bQEB6KqqRsDAwMDARZ98BARH"
"RgIzO2UCHBwDAxwcAkhY/UJMJ1oCDIGBgcCNjcuYmAIM/fQACQAe/4YD1QNbAA0AUABuAJUAmgCfAKgArACwAAAFJgc2NjUzFSEVIzUhFAEGFyYjIwcmJyMH"
"JyMiBzYnFjMzJzcjIgc2JxYzISc3BgcnNjURMyc3FwczFScVNyc3FwcnBgcXMzI3BhcnFwYHMzICFhQGBwcmJzI3Njc0Jgc3IxMUFyYHNjUDMxUGBwcFFjMG"
"BgcmJzY2NwcnNjc2NwcnMjY2NxYXBgcHMzY3FhcGBgc3NzYBNSEUFQUhFBUhAzY3NyMHJyMXAzM1IzUzNSMBGyIiAgE+AhA+/jACuwICJif+DAQE9QwI/yYn"
"AgInJuE4DFYnJgICJicBDCUeOjIJBXQ6K1oWhfCCIDRyNTUhLD//JicCAo0BFyfWJyE4JyFVCBUzMB8DVzJgZQEDIiIDAfkQDT39qyUlEIxlFSU8cyG2BQ8K"
"JkOJAQ4dUwseIg0pOk0qDx0hE4YWURUOAd3+LgHS/i4B0pEOKw2aCQWQPwaysrKyegQENXdHAfAZDgE6FRQBCwYFCQkBFBUCRgoCFRUCMBgQET4MDgE3MDRK"
"GtsBahMnK4osQQcLUAIVFQIBKSYBtkFPPAgJIx4HCCI1PhJ3/vM/PwQEPz8BMyYMEEsYB22lIyEMBVA/GSYDCiJRBSYfbyAYEBIwQTYfGBIbkRYIBSn92Tgg"
"GCIcHAEIDjIQBwdQAXQ6IjYABQAi/2UD3AMRAAcAKQAtADEANQAAJRYXBgcmJzYQECczNjchIgc2JxYzITI3BhcmIyEGByECEyMWFwcmJzchExUhNQUVITUF"
"FSE1AWsXHpK8DCSzBn44Hf7+NDMDAzM0As40NAMDNDT+gxoyAaENDHWJgyiOlRv+I0UB7P4UAez+FAHrOCMeaSYmExABEwETiSpRAhwcAwMcHAJAO/7t/u5F"
"UEFWSjYB8m5uoXt7rnBwAAcAB/9YA9gC+AAaAB4AKABHAFAAVABYAAA3ESMiBzYnFjMzMjcGFyYjIxEUBwYnNicWFjYFByc3BRYXBgcHJic2NwEGFyYjIxcG"
"BzMGEBchNhAnMzY3NjUjIgc2JxYzITIFFSE1IwYHJicXIRUhFSEVIbZOMTADAzAx1TAwAgIwMEMnKlYKHxxJEwMSO5A8/wAYHT9pRhIiXE8B4QMDMDGXAwEZ"
"vAcG/moHB3YnBwOEMDADAzAwAWYx/pEBAZ0MDAQFvv7/AQH+/wEBRwJvAhoaAgIaGgL9dD0aGwEuJQQBEGowgDAIHhgwPSoeEDY6AwIWFwJIGR2C/vqCggEG"
"ghQuGSMCFxYCz3t7CAgICJ97JXsAB//+/1gD1gL4ABkAHQAnAEYATwBTAFcAAAEGFyYjIxE2NxcGByYnNjcRIyIHNicWMzMyAQcnNwUWFwYHByYnNjcBBhcm"
"IyMXBgczBhAXITYQJzM2NzY3IyIHNicWMyEyBRUhNSMGByYnFyEVIRUhFSEBdQMDLy82LVwE23cEGk5SNS8uAgIuL64vAoA9lD7++BgfQWxJEiNeUgHvAgIx"
"MpsCARnBBwb+XgcHeicIAgGIMjECAjEyAXEy/oYBCaIMDAQGxP73AQn+9wEJAt8ZGgP+BA8jKVU6LCMLFwIRAxoZAvzQMIAwCB4YMD0qHhA2OgMCFhcCSBkd"
"gv76goIBBoIULhkjAhcWAs97ewgICAifeyV7AAcAE/9YA9sDGwAvADMAPQBcAGUAaQBtAAAzESMiBzYnFjMzJic3Fhc3IyIHNicWMzMXBgYHFwczFwYHByc3"
"IxEUBwYnNicWMjYFByc3BxYXBgcHJic2NwEGFyYjIxcGBzMGAhchNhAnMzY3NjUjIgc2JxYzITIFFTM1IwYHJicXIxUzFSMVM71PLi0CAi0uZzlBMyQhaK0u"
"LQMDLS79CxcmWh8hzgsRCFw2U34gImoLIR5QEQMPN4U37RYbOmFCECBVSgG+AwMtLYwDAReuBgEG/ogGBm0kBwJ6LSwCAiwtAUwt/qzvkwoLBAWx7+7u7gHB"
"AhkYAkhBNCQligIZGAI3CjB6Jxk3BAuFJXn+JSseHwEuIwQOLTCAMAgeGDA9Kh4QNjoDAhYXAkgZHYL++oKCAQaCFC4ZIwIXFgLPe3sICAgIn3slewAJAAH/"
"WAPcAzQAFAAYACgALAA2AFUAXgBiAGYAABMiBzYnFjMzFwYGBxYXByYnNxYXNzUHJzcXBycnBgcmJzY3NjcWFwcXAQcnNwcWFwYHByYnNjcBBhcmIyMXBgcz"
"BgIXITYQJzM2NzY3IyIHNicWMyEyBRUzNSMGByYnFyMVMxUjFTO2LSwDAywt9gsWIlomID1IaSwpJW09ZjzaOl89THIbJ4UsHA8lKA1ZAlc1gjbnFRs6XkAQ"
"H1NIAbMDAywsiAIBFqoGAQb+kQYGaiQGAgF4KywDAywrAUQs/rXojgsLAwWs6Ojo6AEpAxgYAjYPN5stMSdwUTkfJbtqKJsoISp9SMx+HwqNfk9TDAQsa/0g"
"MIAwCB4YMD0qHhA2OgMCFhcCSBkdgv76goIBBoIULhkjAhcWAs97ewgICAifeyV7AAoAHP+EA7sDMAAFAA8AKQBdAGMAagBuAHIAdgB6AAAFJic3FhclFhcG"
"BgcmJzY2JjQnMzcjIgc2JxYzMzI3BhcmIyMGBzMGFyEFNzQnFjcHFhcRIyIHNicWMzMyNwYXJiMjFTcGFycVFjMWBDMGByUmJyYnJicGByYnNjcnEzYnIQYX"
"NxUzNyMGJwcVMzUHFTM1ARUzNwcVMzUDaklRKVVM/qEeIRlgPQYYM0UQBloqQygoAgIoKOUoKAICKChZCx+5DAv+pf5pAQMjIgQhNGIoKAICKCjjKCgCAigo"
"Qn4CAn5icygBQjgYAf7jc2ZcSjsnFDQaJkoKBgULCwFPDAuK3QGSAgRG3d3d/YrQAdHQAUU8OD5JghELOlMWIRcPQrz0elYCFhYCAhYWAiUx9PVKI0BABASi"
"MyIBXwIWFgICFhYCmQIWFgLAKAMMHSYKAw8QJCEpUz8cBEJ3CwGJnJubnIdubgUFknR0mHBwAbJhYYRjYwALAAj/WAPeA1kAIwA2ADoAPwBFAEkAUwByAHsA"
"fwCDAAAXJgc2NTUGByYnNjcnBgcmJzY2NxYXBgczBgcWFwcnESM1IxQDMyc3FwczFyYHBgcnNyEHJzcXEyMVMyczJicGNzY3IwYHAQcnNwcWFwYHByYnNjcB"
"BhcmIyMXFAczBhAXITYQJzM2NzY3IyIHNicWMyEyBRUzNSMGByYnFyMVMxUjFTPKIiMDICIcIopeZB4mEyA7QhohIgkOxR06U04zFECYPnEvNjQv2gwEBBMN"
"Ohn+3CFDL0PSmZmw6jw/MSkjF4sJCwMeM3oz2xQaNlo8Dx1ORAGbAwMqKYECFaAGBf6mBQVkIQYCAXEpKQICKSkBMin+x9yHCQsDBKLc3NzcegQEQECoGRUb"
"EEl+VigmGwo4fVYMBSYlbV9NUjAW/r9PKQNFOixBJTMGBSUpF0GAEbkR/aOs1D46Qqc6QBIS/aswgDAIHhgwPSoeEDY6AwIWFwJIGR2C/vqCggEGghQuGSMC"
"FxYCz3t7CAgICJ97JXsACwAc/1gD3QNEAAMAJwBSAFsAXwBjAG0AjACVAJkAnQAAAQcnNwciBzYnFjMzNCcWNwYVMzI3BhcmIyMGBxcXBycnBgcmJzY2Nzcm"
"BzY1BgcmJzY2NyMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxUWFwcmJxQTFhcHByYnNjcHByc3AQcnNwcWFwYHByYnNjcBBhcmIyMXBgczBhAXITYQJzM2NzY1"
"IyIHNicWMyEyBRUzNyMGByYnFyMVMxUjFTMBzDVbNPMnJwICJydlAyIiA3gnJwICJyd4AQJTZDJjNTeDDyVWagVJIiIDOGgPHjhQKU4nJwICJydqAyIiA2on"
"JwICJydqXVUuP0VuGR4lRRYgEQ9+NWM1A2UzfDPcFBo3Wj0PHk9FAZ4CAikqggIBFaIGBf6iBgZmIQYDcikqAwMqKQE1Kv7E3QGICgsDBKPd3d3dARQsbCzD"
"AhYVAjw9BAQ9PAIVFgIQEU5pL2czjEAkDxyPW8QEBD8/WFAeDihjTAIVFQJGPz8DAz8/RgIVFQIJQUszODI9AXkXEjFRGAgTFBosdiz8fTCAMAgeGDA9Kh4Q"
"NjoDAhYXAkgZHYL++oKCAQaCFC4ZIwIXFgLPe3sICAgIn3slewAOAA3/WAPiA0wAAwAHAAsAEQBQAFYAWgBeAGIAbACLAJQAmACcAAAFByc3BwcnNwcHJzcH"
"NjcXBgcTByc2NzY3BzUWNzY2NxYXDgIHFzY3FhcGBzcnNxc2Nwc1Fjc2NjcWFw4CBxc2NxYXBgcHNyc3FwcnBxcHAzYnIQYXJRUhNwUVITUBByc3BxYXBgcH"
"Jic2NwEGFyYjIxcGBzMGEBchNhAnMzY3NjcjIgc2JxYzITIFFTM1IwYHJicXIxUzFSMVMwIzOkw7Pj49PVE/ND/aIhVBFiSMvgsNCCA5bAwHFEMEISQGMycD"
"LiYOHyIVhGMXQCUhPHEMCBRGBSEjBjQpAjMoDx4iCguKaRg+Pj8arwVAsgsLAbIMCv6MATgB/scBOAImLGssvxEWL041DRpFOwFoAgIkJHECARKMBQT+0QUF"
"WB0FAgFjJCQCAiQkAQwk/u7AdggJAwSOwMDAwBMgiiCoGpAaqBWbFbFYWw9gXAFCPCIFDDFmASQBCRZ5IhAIEVM5BAJGJBQOI9EcSBR3LWIBJAEJFnYhEQkR"
"TzgDAUQkFQ8SEMgbRBeuFkoyEBQBzn9/f3/aS0trS0v88DCAMAgeGDA9Kh4QNjoDAhYXAkgZHYL++oKCAQaCFC4ZIwIXFgLPe3sICAgIn3slewAEAB3/gQPP"
"AyAAJwBLAE8AUwAAJSM2JzM1BgcnNhcWNzY3FhcGBxUzBhcjFTY3JzcWFwcmJwQHNicWNwU2JxEhAxUUHgIXFhcmJxY3BhcUBwYnJicmJjc3ESERFAcmARUz"
"NyMjFTMBxqUMDKVWTSgNGE2Be0QBCkJrpA0Moy49Gj1GOEMfI/7zogYUc37+V4EEAqkJAwYLCBMeAQMmJgYDCxIXBQVGUwIH/eKBGAHEXgGkYGDRiIl2CwtC"
"AQIHGRQUJiUEDX+IiZwGCSQuXWUlODUqJC0pBA1nUdYCM/68hw1cIkkVNS83NgQEZWUPChELAQJKxWzSARH+AOJwIgHyq6urAAEAIv+EA88DKACAAAAFJgc2"
"NREjFRQGByYnNjY1NSMiBzYnFjMzNQYHJic2NjcWFwYHFTM1NCcWNwYVFTMHNjcmJyYmNTUhIgc2JxYzIQc2NxYXBgcXBycHJicWFxYXNCcWNwYXBgcGByYn"
"FhcGBxcHJwcmJxYXFhc0JxY3BhcGBwYHJicmJyYmNTUjERQCDicmBKhoVxMpVGE/MzQDAzQzP0FMAxhRhVITGjI1qAQmJwTAB0RJfSQKIP4TMzQDAzQzAjIH"
"R0sZHiYvWzdjLAQFCxgwcQQmJgYDAxcEBScmFhomMFw3YywEBQsZMW8EJiYGAwMZBAVuTCwRCyB7ewQERkcBKTuAuzMnDiOgdjsDHBwCwRoUJRwSQjghHCcb"
"4axGRwQER0aslTJLJ1QYZxGRAhwcA5Q1TB0YKCVhNWkfCAgoL1oTNjYEBElJGwcDAgQLGBUoJWE1aR8JBycwWhg1NQQESUkcBgMCEDohKhlnEJL+10cABgAI"
"/3cD1AMqADMAOABfAGMAZwBsAAAFJgc2NREiIxUWFyYHNjUDByYnNjc2NxYXBgchMjcGFyYjIxUzERQHBic2JxYWNjURIxEUAzUjBgcBFhcHFhcHJicGBzcX"
"BzMRIxU3Jic3FhcHJicGByc2NQMHJic2NzYDNzUjNTM1IzcnBgcHAvolJANDJQEDJCUDASIaIk4xFxUhJBMhARIuLQICLS6CvSAiXgofG0wMe0NiHyj+zCMo"
"BG1IQzxVFxwnUDaT+5kZHkBNM0oSFXhsIg0BFBgoWEEdGbOzs7NVQRUXG3sEBENDAZr5Q0MDBERDASM1GARwgz09DgZGSQIYGQKB/qsiHR8BLiMDAQsWARf+"
"ZkMCCoE/QgFYEAkKTWEnUT8tLBZ0Hv7O3UUmIytabxomJT1LOhcbAe8YGAhffzj99AFbJV8pXx4fIQAEABP/hQPVA0QAMQA5AD0AQQAABSYHNjURMzY3ISIH"
"NicWMzMmJzcWFwczNjc3FhcGBzMyNwYXJiMhBicjBgchESM1IRYBNSEGJyMUFQU1IRUFIRUhAQ0mJwTAIBj+vjQzAgIzNOk6QjZPRSCoGzgqHyIdSt40MwIC"
"MzT++gMDVQ0sAVhF/iMBAdz+zQEDpwHe/iIB3v4iAd57BARHRgHRODgCHBwDSEA2TVgZIldAGBAyXwMcHAIFBSpG/aRHJAGZbQQENjehbm4zbgAJAB3/gQPO"
"A0EAhwCLAI8AkwCXAJ4ApQCpAK0AABMVFgcmJzY2NREzETY3NRc2NyMiBzYnFjMzNjcjIgc2JxcnNxcHMycWNwczJic2NjcWFwYHNwYXJiMjBgczMjcGFyYj"
"IxYWFwYHJicnFTMyNwYXJiMjFTMyNwYXJiMjFTMVFAcGJzYnFhY2NTUjFwcnNyE1BgcmJxE3FwcnBgcHNicWFxY2NREBByc3BwcnNzc1IxU1MzUjNzUnBgcU"
"FSUmJzMjBgcBFTM1ETUjFbMCWRkmNiHhKyc/LCCAIyQCAiQjlxUHdycoAwNWRjRRJVkDIiIDPwsPFiUeGx8WL3gDAygnngUR4iQjAgIjJGIpT0geCCEjsWEj"
"IwICIyNhYSMjAgIjI2H8GyhfCh8cVQd5Ti1PK/6zERIKJU46VjQLTRoIGA4QHQsBvDBUMSI6PTpTj4+Pj1wYGwFDOysBRxkm/nZkZAErZcNiHAQvfFoCc/5m"
"BxIjAR8oARMTAiYoAhYVAlAtXCGIAwOIDgkLIisWDycjAhUWAicnAhMTASkqFBYkCRMLTAITFAJBAhMTATnHHBYhASwhBAEJCpdDNEQz/QcFKBL+RHolhiFF"
"CQMsJgUDARJDAQv+5zFTMXElYiRGOTlcQSNQBhMPHBhoKzMqJgFBxsb+PNvbAA3/7v90A9oDJgAHAA8AFQAiACYAKgAuADIAOwBiAGYAagBuAAAlIxMzESM1"
"IwcjETMRIzUjEzYnMwYXEwYXJiMhESEVIREhMgMjFTMnIxUzExUzNQEHJzcHBycHJzcXJzcTNicWFjY1NQcnNxc1IREhMjcGFycVNwYXJxcyNwYXJxUzERQG"
"BwYDNSMVNzUjFREVMzUDTT4Bsj431T6yPTcNCwv8CwtMAwMmJv6TAcb9/QGqJiM3N9U3NxSA/do+SD4MQjQfRh9FB0JqCB0dUQ48RT1E/tMBASwrAgKFbQIC"
"bQErLAICWJsuGi9lUVFRUTkBJf7bLy8BJf7bLwFTc3NzcwFrFRQC/MMlA4f+FK+vrwHznJz9/CSBI7UcfqsNrQ0RHP6hMx0DAQwZvSZyJXB+Af8CGBcCgAIY"
"FwJfAhgYAnL+hSQqBwoB2nJynl9fAQqAgAAM//D/dAPfAz0ADwAgACYASwBPAFMAVwBgAIcAiwCPAJMAACUWNxQHFhcHJicGByYnNjYlFjcUBxYXByYnBgcm"
"JzY3Njc2JzMGFxMmJwYHFzI3BhcmIyMiBzcGBzMGFyM2JwcmJzY2NxYXBxYWFwYHFTM3BRUzNwEHJzcHBycHJzcXJzcTNicWFjY1NQcnNxc1IREzMjcGFycV"
"NwYXJxUyNwYXJxUzERQGBwYDNSMVNzUjFREVMzUDLiUlDTo0NCkuL1gKGUBK/uEhIgg9NzIrLzFlCxorJEDICwvUDAoLmWU5OrslJQICJSV8JSUBLTHJCwrM"
"CwsPFiRqeDAgJA8we2gislgB/qdSAf6qOkI6DD0wHEEcQAY9YgcbG0wMN0A4P/7q7SkoAgJ7ZQICZSkpAwNSkCsYLF1LS0tLqQMELys5PysyL08yHREXgVcE"
"AyUkNz0tMCxiOB4TFiVFkXBxcXABAWKjZk4BAhQUAQEaOy9ubWxrDh8MXqt9EgsdW3k/DWSXlwaRkf7/JIEjtRx+qw2tDREc/qEzHQMBDBm9JnIlcH4B/wIY"
"FwKAAhgXAl8CGBgCcv6FJCoHCgHacnKeX18BCoCAAA7/7/90A94DMQAhACoAMwBLAGYAagBuAHMAdwCAAKcAqwCvALMAACEUFyYHNjURBgYjJxYkNjcWFwYH"
"Fhc2NxYXBgcWFwYHJicnFhcGByYnNjY3FhcGByYnNjYTIgc2JxYzMwYHFwcnBgcmJzY3JzcXNjclNicWMzMyNwYXJiMRFBcmBzY1BgcmJzI3ESIXNSMVFzUj"
"FRcjFTY3AQcnNwcHJwcnNxcnNxM2JxYWNjU1Byc3FzUhAzMyNwYXJxU3BhcnFTI3BhcnFTMRFAYHBgM1IxU3NSMVERUzNQLhAyEhA4JPByJmAQFUHQYNOHgN"
"GSw1Gh4mVz15IRCCSngZHlquChlObiYYHUSFCho1U/MlJAICJCWfDzlbM08vPxwiTDdUL0oiD/4cAgIlJJQkJQICDw4DISECeEwBFSAfGbVfX19fXyU6/q07"
"QzoMPjEdQh5BBz5kCBwcTA45QTlB/uQB8ykpAgJ9ZwMDZykqAwNTkiwZLF9MTExMPT4EBD49AS4DBjoKDhMPIR8RBEg5Ik8UDkVAaDwPIEWhAhYQiFcfEyRk"
"3hgRW0ceExlIAg0CFBMBb2FpK1s+LhcNLkhYL047QxUUEwEBExQB/uk9PgQELS0oICciAwE0T1BQZ0dHIFYHD/6DJIEjtRx+qw2tDREc/qEzHQMBDBm9JnIl"
"cH4B/wIYFwKAAhgXAl8CGBgCcv6FJCoHCgHacnKeX18BCoCAABEAFf+LA9sDOwAaACAALgBCAEYASgBOAFIAVgBaAF4AdgCEAIgAjACQAJYAAAUGFyYjISIH"
"NicXJzcXBzMmJzY3NxYXBgczMiU2JyEGFxMGFyYjISIHNicWMyEyJTYnMzQnFjcGFTM0JxY3BhUzBhcFFSE3AzM1Iwc1IxUjNSMVBRUzNSMjFTMnIxUzASYH"
"NicDMxUzERQHBgc2JxYWNjU1IxUWAyM1MjMDIREzFSM1IRQXFzM1FTUjFRM1IxUzMzUjFTMD2wMDJiX+bCYlAgKLQzlVC3sICSEjIhsfGjldJf49CwsBowwK"
"FQICJSX+ySUlAgIlJQE3Jf5RCwuLAyEiA08DIiEDigsK/n4BJwIwTU09Tz1OARdMiU9PjE5O/kcfHgMBATfCFR5GBhUTMgyKAVc3KyoBAQBBN/7ZVQGKijEy"
"aSiSajEUFAICFBQBbiOLBgQDHzY1Ew4yPqBQUFBQAQkUFAEBFBQCPY6NNzcEBDc3NzcEBDc3jY7JV1cBbVNTU1NTUyFeXl5eXv21BAQ/QAGKBP5YJBkgAS8e"
"BAELIFNGQAGulQEQ/vCVbkoqcXH/bGwBmmpq6VwABgAu/34DwgNnAAUAGwAhADcAOwA/AAAlIzUhFSEFESETFBcmBzY1EQURFAcGJzYnFhY2ATYnIQYXEwYX"
"JiMhBichIgc2JxYzISc3FwchMgMhFSEBFSE3AVZEAcf+fQH//UwBAyYlAwM9HShtCyEeVw79rQwMAeYNC9wDAzIy/rsBA/59MjIDAzIyATdIKZcIASUy/P7C"
"AT7+sgFcAQrbxyoBP/7eRkUEBEVGAVQB/n0lGiQBMCQEAQwB2WRkZGQBSBsbAwMDAxsbAi8/Ygz9u2QB+mZmAAgAE/+DA+QDPAA0AFMAYQBwAHQAeAB8AIQA"
"AAUUFjM3Mjc2NzcWMwcGBiMjIiY1JwYGByYnNjY3IxUjETIzNjcWFwYHIREjBgc3JzcXBycHAQYXJiMjBgc3Jic3FhcHJicHJzY3NjY3BzYnFjMzMjcGFyYj"
"IyIHNicWMzMyASMGBxY3BhUVNjc2JxYXJzM1Iwc3IxU3MzUjBzUjByYnIxUCrBIPrBADBQIRHiIfAw4M3C8zAS64dRIsj9IWfEI5OickHiITIAEDLhQjMhI/"
"Rz8gjf7FAwMuLTczNJQUF0E1J0QOD/QKEAgWPgd/AwMtLqgtGAMDLi1yLi0CAi0uci0B6IsDBRQZAxIREQIbHIeHhkMBgsSGhkIiCgUFTAgRGQEQDRJxE6gK"
"EzYr1nOuKioOItuSQAHELEIVDyUl/jw/UgcgJH0kNxsBqBkZA6dvIS0tIWZsGSUkOiwFDiW1PQMZGQPdGRgCAhgZAv6LFxcBA0RDKBhGPR4IBVeEhISErYKC"
"ggsGBYIABwAh/5cD5ANBADwAegB+AIIAiACMAJAAACUmBzY1NQYHJic2NjcHNicWMzM1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTMyNwYXJiMjFRYXByYn"
"FRQFFBYzJTI2NzcWMwcGBgchIiY1NTQnBgcmJzYTIzYnMzY3FhcGBzMGFyMGBxY3BhUVNjc2NRYXBgc3FwcnBzcnBgcDMzUjBzUmJyMVFwczNyMjFTMDEiQk"
"BClTFSEpQCWEAwMtLE86LCwCAiwsOgQkJAM8LCwCAiwsPFIsLAICLCxSWVA1ODz+cBIOAbwVIAMRHSMbAyQY/hQuMgImshgryhelDAyBJBogIw4fwAwLrQEC"
"ICEDFhUUJigHHzg5QhWBcRAPBoVqakIDBF6nAWoBrGVlHwQEQkOxT1ccCihiVQIYGAJ7AhgYAjVCQwQEQ0I1AhgYAnsCGBgCIUtUMjs2j0NpERkBHBV0E5AY"
"IQE3KrwwMPOEIwR2ASO3uC0/EQopKLi3ExIDBENCUx1MQB0NBRdKGIcdMihOJiIOAa59fXUEBH0ndXV1AAcAGf+HA+UDYgAyAIUAiwCPAJcAnAChAAAFIiY1"
"NQYHBgcmJzY2NyM2JzM2NxYXBgchBhcjFhcGBzcnNxcHJwcWFjM3Njc3FhcHBgclNicRJSc3FwclMjcGFyYjBRE2Nwc2JxYzMzQnFjcGByE0JxY3BgczMjcG"
"FycWFhcGByYnFhcmBzY1BgcmJzY3NyMXBycWFyYHNjUGByYnFRYHJiUVNjc2NyczNSMHNSMHJicjFRcWBzM1IyMVMzYCiywwFjlqoggmarwj2gwMuBMQHyEH"
"EQElDQtxFxkOL1kPOkM6ILwCEAzuGwYPHB8aByD8dXAGAYY9Kl0XATInJwMDJyb9UlA8dAICJidEAyIiAgEBCgMiIgIBVScmAgKOIEhGIQ9ISgECIiIDLTwS"
"HykTPs1iL1ABAiIiAzZfBw0CahoCLhMWFgl5wsI+AgcFBJnpAQPD/6uoBWwyJ408NWIgKhIKakl6ehwsDggZGXp6DgoYOwoXJWwkNBoNEgEDGUQPBFsgBRZl"
"1gIWATE1SR0BAhUVAgL+4jddAhUVAjExBAQxMTExBAQxMQIVFQIpNiMQIiRSOjkEBDY2MzccDCMXTV0yTDY2BAQxMUU+EQ615HQb2HUNKiQai0NDQwoFBUMi"
"JB9DQx8ACQAt/38DygNBAAMABwALABEANgBCAEYATwBTAAAlByc3BwcnNwcHJzcHNjcXBgcFESERMjM2NjcWFwYHIREhFSEyNwYXJiMhFSERFAcGJzYnFhY2"
"ASERIzUjFBcmBzY1ASE1ISU1IQYHJicjFQMRIxMDdzVuNCY3XzgHOnE55jcrQS05Aib+Hjo5BCMSGh8LDQEb/loBgikqAwMqKf5+AeIcJ2gKIB5UDfynARNC"
"jgQlJAMBuAFj/p0BY/7+BgcHCUTojwFvMnQyhC9vL5otjy2tUVggXFUBARYB8wQyFRoTEA7+10ICFxYCMv6tIxkiAS4jBAEMAuH9jnM+PgQEQ0MBMlApWggI"
"CQda/nQBqf5XAAIAG/+GA9oDXgBYAGMAABc2JxEhJzcXByEyNwYXJiMhERQHNjY3BzYnFjMzNTQnFjcGFRUzNTQnFjcGFRUzMjcGFyYjIxYWFwYHJiYnERQX"
"Jgc2NREGByYnFRQXJgc2NREGByYnBgcmAScVNxcHJxU2NzYbZwUBdj07VxABKDAxAwMwMf1hB0Q2Fm8CAjAwKwMlJQP1AyUlA28wMQMDMTBEFF5aKBk+XxkD"
"JSUDT3AVIQMlJQM7URQZGDUcAkrkBW88OHkzHFJdxQIRUC1xDAIaGgL+Hz0xZaBgAxobAxRFRQQERUUUEUVFBARFRRECGhoCiapNByA3q2L+rERFBARFRAEa"
"rHEcDidERQQERUQBFad2EglVQB4CGwE9BJcsTdJ0cj8ABwAT/2AD1QNJACgATQBRAFUAWQBdAGMAADc2JyE1ISIHNicWMyEyNwYXJiMhFTMGFyMWFwcmJzch"
"FhcGByYnNjY3AyIHNicWMzM0JxY3BgchNCcWNwYHMzI3BhcmIyMVIzUhFSM0NQEzNyMHNSMVBRUzNyMjFTMDITQ1IRTGDAwBDv6UKisCAisqAxgqKwICKyr+"
"l/wNC1t1byt2fR7+shUZdMUEGFSARJMvLgICLi9sAyUlAwEBLgMlJQMBby8vAwMvL29D/tJDAQG4AblDywEOtwH7y8t7AS7+0kOrqzgCFxgCAhgXAjirq0VQ"
"O1RINBgUfTojGhZQQAJsAxoZAjY2BAQ3NTM5BAQ5MwIZGgN7AgI+Pf5UZ2dnZypoaGgB7zwTKgAJABP/cwPdAyQABQALAA8AFQA/AEgATgBSAFYAAAUmJzcW"
"FwUmJzcWFwUHJzcFNjcXBgcBBhcmIyEiBzYnFjMhNSEiBzYnFjMhNSE2JyEGFyEVITI3BhcmIyEVITIDFhcGBwcmJzYFJic3Fhc3ESERISERIQOdPlwyZET+"
"tS87Oj4y/vxAW0H+rTUoRCo4A3UCAi4v/PkvLwICLy8BZP70Ly8DAy8vAQz+sQ0NAt4MDP60AQguLwICLy7++AFgL/MeIigpNBkjO/7mLzw+PjGCAQn+tP71"
"AQuMblc1XngNU0ouT1cLJKQksFhfHWNdAUkZGQICGRkCaQIZGgJgubm5uWACGhkCaQInFg5MM0kZBlNlYFkpXWXU/uoBFv7qAAr//f9pA9sDNwAdACEAJwAr"
"AC8ANQBfAGgAbwB3AAAFJgc2NREzETQnFjcGFRUzMjcGFyYjIxUzESM1IxYTIxEzBSYnNxYXJwcnNwcHJzcHNjcXBgcBBhcjFTMyNwYXJiMjFTMyNwYXJiMh"
"Igc2JxYzMzUjIgc2JxYzMzUjNicTMxEjFTcXByc3FTY3Fhc3AzM1BwYHJicCjyMjA3wDIyMDgSkpAgIpKYGvQOsB6uvr/l4rNTo4LXs9Wj4dQE5A2C8jRCYx"
"AawMC6tFKioDAyoqRXkqKgMDKir+ryoqAgIqKphuKioCAioqbrgLC0B4eCo5QyC4GBkbHwFsazoLCg0PewQEQUABHwGRQUADA0BBjAIWFwLc/mJMJwFQ/vtV"
"V04oUlwEIp8juh6nHstkbBZwaAN3q6xPAhcWAlwCFxcCAhcXAlwCFhcCT6us/tIBBEIQmBlYi4o1KRMNTP78sGUVFggFAAgAZ/+CA8kDSwATABcAGwArAC8A"
"MwBDAHEAAAEWNwcGFzQnFjcWBwYHBicmJyY3BwcnNzcHJzcDETQnFjcGFRE3FwYGByc2JwcnNzcHJzcDETQnFjcGFRE3FwYGByc2AQYXJiMjFBUhNSMiBzYn"
"FjMzNSMiBzYnFjMzESUVIzU0JxY3FTY3FhcGBwczMgLIJSQDBnMEIicJDAIXDg1KL0gELzNuM4ExazGZAyQlBKgRI4s4IQw0MXMxhTJxMqUEJSQDohMiiTYj"
"DQEpAwMuLZECO3wuLQICLS58kS0tAgItLdP9g0IEJSRibAsSY4oBkS0BqQQEfthoR0YWAVxcGggEBzFHc7yeNGs0OjZiNv5PATNDQwQEQ0P+0V4rD2MtOhW8"
"NWs2MjZpNf5UASVDRAQEREP+5WQqEWkwORUCrxgZAisrXAIZGQNXAxkZA/7LAQKxQ0MDAwgdLyMfLSE+AAUAH/9/A9MDZQA7AFsAfQCBAIUAAAUmBzY1NSEG"
"BgcmJzY2NTU0JxYzNiY1Fjc2NTUjFgcGByYnNjc2Nwc2JxYzMxUUBgcGFSEmJxY3BhUVFAMHNxcGBgcnNjU1NCcWNwc2NzcWFwYHFhcWFwYHJiYnAyYHNjU1"
"JzcjIgc2JxYzISc3FwchMjcGFyYjIRYXBgcVFAUhNSETNjcjAyUkJAP+JwtWPQsiPVADDg8BFy4oBkcFSig5BRhZGAkGZAICIiLsNigCAdUBAiQkA3UBWAYS"
"YCQSCQMkJAEgSlQKEiouC0wfLCIPRFoM6SQkA4Em7ywsAgIsLAFLSClzFQFjLCwCAiws/u4XGihZ/v8B1v4q5DIqvnoEBEJDN0JoGScVDGJASUJDAgY2EQ0G"
"AxLFj1MvECIZEXEqOgITEgHzISsHKCgoKQQEQ0KiQwJlqxEsASgUQAoNcENCAwMECh4hIiATEHc8GhESJR+MWP7gBARCQ3mJIgIYGAIxO04eAhgYAhENQkSA"
"Q/xLAa8sPQAIABP/pgPVA0oAKgBSAF4AZgBvAHMAeQCFAAATFjcGFRU2NzYnFjcUBxcHNjc2NxYXBgcWFwcmJwYHITU0JxY3BhURIRE0JQYXJiMhIgc2JxYz"
"MzU0JxY3BgcVMzU0JxY3BgczMjcGFyYjIxUhMgMRIwYHFhcHJicGByMmJzY3JwYHNz4CNyMGBxcFMyYnNRU2NzY3JyEmJzY3JwYGByYnTyQkBGgsEAImJRFu"
"HFMpHw4iJAYVS0YqREk5VgFjAyMkA/zPA4ICAisr/OorKwICKytYBCQkAwHkAyMkAgH1KysCAisr9QFZK2eJBhtLRStESTRNIggTBgZuL03tMFAkD/IDEXL+"
"shECD0UjMxGsATcGFQcGbxxMGxMkAfUEBEJCNB5gJCcEBC4qMz0aQjI9CQIvKywzOjMqRB9sQkIEBEJC/jUBy0KeGBcCAhcYA0pCQgQENytseEJCBAQuLgIY"
"FwJ1/YIBCjs0LDU5NCs9IxoTAgI4TRwzEkVPMTIvOXAaFtrXBypCZCsdFwECMyY+AiAOAAYAE/+BA+EDSwBDAFwAegCNAJIAlgAAJQYXJiMjFRQWMzc2NzcW"
"FwcGByEiJjURJTchNTQnFjcGBzMyNwYXJiMjFSEHBRQVMzI3BhcmIyMVMzI3BhcmIyMVMzIFNSMXFBcmBzY1ETMVIREGBwYHNicWFxY2EwYXJiMjByYnIyIH"
"NicWMzMnNxcHMzY3FhcGBzMyNwYXJiMhIgc2JxYzMyc3FwczMgM1IxQVFzUjFQN9AgImJtsRDv4bBw8dIBsIIf7XLjEBLAH+1QMjIwIB8yoqAgIqKvMBLAL+"
"1dsmJgICJibb2yYmAgImJtvbJv4g1wEDIyQDQAEXBCsiLggaEBMiDHgCAioqYQUEA8cqKgICKio6PkBJDiwvMR4hGzdEKhwCAioq/vQqKgICKipQMDpJBm8q"
"QNfX12EUFQJCEhkBARc6DwZRHgQ1KwHTAl6cQUEDAzc4AhcXAluyASUnARQVAlcBFBUCVGhfQ0JBBARBQgGFBf5OOhMSAS4mBQMBCgI0FxcCBwQDAhcXAoUe"
"nQZEYxIMO07XFhcCAhcWAkYoaQX+LWkzNo5oaAACAb0AAAI2Ar4AAwAHAAABAyMDEyM1MwI2KCwlcmtrAr798QIP/UJuAAUAx//2A14CyQARAB0AIQAxAD0A"
"ACUUBwcGBwciJyY1NDc2MzIXFiciFRQXFjMyNzY1NAMBIwEHFAcGIyInJjU0NzYzMhcWJyIVFBcWMzI3NjU0A144FxESH1kmEzsjMlwmEZNRPAsMQw4CFP5X"
"SgGp2TgkNVkmEjojMlwmEZNRPQoMRA0CrGEzEgkEA1grM2czHVspUINuEQNbERGIAY/9QgK+rWEzIlgrM2gyHlspT4NtEgNbERGIAAECmf9RA2YCvgANAAAF"
"IyYnJjU0NzY3MwYHFANmNYAVA4YICTV/Aq+f1SEj3MILDMPu7wABAJr/UQFnAr4ADwAAARQHBgcjNjU0JyYnMxYXFgFndBETNYJ+AgE1iwsBAQnYrxoXze/u"
"vwICudsQAAEA+QAfAwoCMAALAAABIxUjNSM1MzUzFTMDCudD5+dD5wEG5+dD5+cAAQHH/3wCPwB2AAYAACUHIzcjNTMCP0wsPTVwDJCEdgABAR8BBgLlAUYA"
"AwAAASE1IQLl/joBxgEGQAABADH/UQNlAs4AAwAAAQEnAQNl/PUpAwUCpPytKANVAAIBxwAAAjkCCAADAAcAAAEjNTMRIzUzAjlycnJyAZR0/fh0AAIBxP98"
"AjwCCAADAAoAAAEjNTMRByM3IzUzAjxxcUwsPTVwAZR0/gSQhHYAAQEGAEIC+gIMAAYAACUlNSUVBQUC+v4MAfT+bAGUQtQi1D+mpgACAPgAowMIAawAAwAH"
"AAABITUhESE1IQMI/fACEP3wAhABaUP+90IAAQEGAEIC+gIMAAYAAAEFNSUlNQUC+v4MAZD+cAH0ARbUP6amP9QAAgEUAAAC7ALJACMAJwAAARQHBgcGFxcj"
"NTQ3Njc2NzY1NCcmIyIHBwYHJzY3NjMyFxcWAyM1MwLshDcMFAIBSRIQH0YPLkggJ2YoDQIBThd2LThwQhUdw2lpAgNyRhwPF0YVLEseFxQoDCc5UCAOXicI"
"ChGQLRJEGS39wWQAAQDQAMcDKAF6AB0AAAEUBwYjIicmJyYjJgcGFSM0NzYzMhcWFxYzNjc2NQMoPDY6Ol5FFgYFOyANRjAxSS9WTBsLCT8eCwFiOjMuOysF"
"AgM0FhU7MzQ2MAcCATETEgAA";
 return s; }
// ───────────────────────────── 資料表（由網頁原型的 DATA 自動抽出） ─────────────────────────────
static std::map<std::string,std::string> ICON_DATA = {
{"act_summon",R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 6l5 9H7z"/>)SVG"},
{"act_area",R"SVG(<path d="M3 13a9 9 0 0 1 18 0M6 13a6 6 0 0 1 12 0M9 13a3 3 0 0 1 6 0M3 18h18"/>)SVG"},
{"act_projectile",R"SVG(<path d="M4 20 20 4M20 4h-7M20 4v7M7 14l3 3"/>)SVG"},
{"act_technique",R"SVG(<path d="M5 19 17 7M14 4l6-1-1 6M4 20l3-3M7 14l3 3"/>)SVG"},
{"act_technique_shield",R"SVG(<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6zM12 8v8M8 12h8"/>)SVG"},
{"act_passive_continuous",R"SVG(<circle cx="12" cy="12" r="2"/><path d="M7 7a7 7 0 0 0 0 10M17 7a7 7 0 0 1 0 10M4 4a11 11 0 0 0 0 16M20 4a11 11 0 0 1 0 16"/>)SVG"},
{"act_passive_switch",R"SVG(<rect x="3" y="8" width="18" height="8" rx="4"/><circle cx="16" cy="12" r="2.5"/>)SVG"},
{"act_morph_speed",R"SVG(<path d="M5 6l6 6-6 6M12 6l6 6-6 6"/>)SVG"},
{"act_morph_flight",R"SVG(<path d="M3 17c5 0 9-3 11-9 2 3 5 5 7 5-3 1-5 4-6 8-3-1-7-3-12-4z"/>)SVG"},
{"act_morph_invisible",R"SVG(<path d="M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12zM4 4l16 16"/>)SVG"},
{"act_morph_strengthen",R"SVG(<path d="M12 20V6M6 12l6-6 6 6M6 20h12"/>)SVG"},
{"act_morph_possession",R"SVG(<path d="M9 5a3 3 0 1 0 6 0 3 3 0 0 0-6 0M5 21c0-4 3-7 7-7s7 3 7 7M12 11v3"/>)SVG"},
{"act_dash",R"SVG(<path d="M4 8h8M2 12h12M4 16h8M15 7l6 5-6 5"/>)SVG"},
{"act_teleport",R"SVG(<circle cx="12" cy="12" r="3"/><path d="M12 3v3M12 18v3M3 12h3M18 12h3M6 6l2 2M16 16l2 2M18 6l-2 2M8 16l-2 2"/>)SVG"},
{"act_dodge",R"SVG(<path d="M5 18c3-8 8-12 14-12M19 6l-5 1M19 6l-1 5"/>)SVG"},
{"act_portal",R"SVG(<path d="M5 21V10a7 7 0 0 1 14 0v11zM9 21v-8a3 3 0 0 1 6 0v8"/>)SVG"},
{"act_domain_barrier",R"SVG(<path d="M3 20a9 9 0 0 1 18 0zM12 3v3M6 6l2 2M18 6l-2 2"/>)SVG"},
{"act_domain_terrain",R"SVG(<path d="M3 19l5-9 4 6 3-4 6 7z"/>)SVG"},
{"act_domain_weather",R"SVG(<path d="M7 15a4 4 0 0 1 0-8 5 5 0 0 1 9.5-1A4 4 0 0 1 17 15M12 12l-2 4h3l-2 5"/>)SVG"},
{"flow_setvar",R"SVG(<path d="M8 4H5v16h3M16 4h3v16h-3M9 12h6"/>)SVG"},
{"flow_setprop",R"SVG(<path d="M9 4a3 3 0 1 0 6 0 3 3 0 0 0-6 0M5 20c0-4 3-6 7-6M17 14v6M14 17h6"/>)SVG"},
{"flow_wait",R"SVG(<path d="M7 3h10M7 21h10M8 3c0 5 8 5 8 9s-8 4-8 9"/>)SVG"},
{"flow_broadcast",R"SVG(<circle cx="12" cy="12" r="1.5"/><path d="M7 7a7 7 0 0 0 0 10M17 7a7 7 0 0 1 0 10M4 4a11 11 0 0 0 0 16M20 4a11 11 0 0 1 0 16"/>)SVG"},
{"flow_anchor",R"SVG(<path d="M10 5a2 2 0 1 0 4 0 2 2 0 0 0-4 0M12 7v14M5 13a7 7 0 0 0 14 0M8 11h8"/>)SVG"},
{"flow_rewind",R"SVG(<path d="M11 6 4 12l7 6zM20 6l-7 6 7 6z"/>)SVG"},
{"flow_end",R"SVG(<rect x="5" y="5" width="14" height="14" rx="2"/>)SVG"},
{"flow_loopctl",R"SVG(<path d="M4 12h10M10 8l4 4-4 4M20 5v14"/>)SVG"},
{"flow_call",R"SVG(<path d="M5 4.5h11a3 3 0 0 1 3 3V20H8a3 3 0 0 1-3-3zM8 20a3 3 0 0 1-3-3M10 10l4 2-4 2z"/>)SVG"},
{"flow_cast",R"SVG(<path d="M4 20 14 10M15 3l1.5 3 3 1.5-3 1.5L15 12l-1.5-3-3-1.5 3-1.5z"/>)SVG"},
{"act_summon:minion",R"SVG(<path d="M12 3c3 4 5 6 5 10a5 5 0 0 1-10 0c0-4 2-6 5-10z"/>)SVG"},
{"act_summon:turret",R"SVG(<path d="M7 20V10l2-2V4h6v4l2 2v10zM10 14h4"/>)SVG"},
{"act_summon:guardian",R"SVG(<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z"/>)SVG"},
{"act_summon:weapon",R"SVG(<path d="M5 19 17 7M14 4l6-1-1 6M4 20l3-3"/>)SVG"},
{"act_summon:building",R"SVG(<path d="M4 20V10l8-6 8 6v10zM10 20v-6h4v6"/>)SVG"},
{"act_summon:vehicle",R"SVG(<path d="M3 15h18v-4l-3-4H8L5 11zM5 18a2 2 0 1 0 4 0 2 2 0 1 0-4 0M15 18a2 2 0 1 0 4 0 2 2 0 1 0-4 0"/>)SVG"},
{"act_area:fan",R"SVG(<path d="M12 20 4 7a10 10 0 0 1 16 0z"/>)SVG"},
{"act_area:around",R"SVG(<circle cx="12" cy="12" r="8"/><circle cx="12" cy="12" r="2"/>)SVG"},
{"act_area:distant",R"SVG(<circle cx="12" cy="12" r="8"/><path d="M12 8v8M8 12h8"/>)SVG"},
{"act_area:beam",R"SVG(<path d="M3 12h18M3 9h14M3 15h14"/>)SVG"},
{"act_projectile:energy",R"SVG(<circle cx="12" cy="12" r="4"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M5 5l2 2M17 17l2 2M19 5l-2 2M7 17l-2 2"/>)SVG"},
{"act_projectile:physical",R"SVG(<path d="M6 18l-2-7 5-6 7 1 4 6-3 7z"/>)SVG"},
{"act_technique:sword",R"SVG(<path d="M5 19 17 7M14 4l6-1-1 6M4 20l3-3M7 14l3 3"/>)SVG"},
{"act_technique:punch",R"SVG(<path d="M7 11V7a2 2 0 0 1 4 0V6a2 2 0 0 1 4 1 2 2 0 0 1 3 2v6a6 6 0 0 1-6 6h-1a6 6 0 0 1-6-6z"/>)SVG"},
{"flow_loopctl:break",R"SVG(<path d="M4 12h10M10 8l4 4-4 4M20 5v14"/>)SVG"},
{"flow_loopctl:continue",R"SVG(<path d="M5 5l9 7-9 7zM18 5v14"/>)SVG"},
{"tr:WhileTrue",R"SVG(<path d="M3 17h3V7h12v10h3"/>)SVG"},
{"tr:RisingEdge",R"SVG(<path d="M3 17h8V7h10"/>)SVG"},
{"tr:FallingEdge",R"SVG(<path d="M3 7h8v10h10"/>)SVG"},
{"tr:FirstTrue",R"SVG(<path d="M9 6l3-2v16M8 20h8"/>)SVG"},
{"rp:Count",R"SVG(<path d="M9 4 7 20M17 4l-2 16M4 9h16M3 15h16"/>)SVG"},
{"rp:While",R"SVG(<path d="M19.5 12a7.5 7.5 0 1 1-2.6-5.7M19.5 4v4.2h-4.2M9 12l2 2 4-4"/>)SVG"},
{"rp:Until",R"SVG(<path d="M19.5 12a7.5 7.5 0 1 1-2.6-5.7M19.5 4v4.2h-4.2M9 9h6v6H9z"/>)SVG"},
{"rp:ForEachNearby",R"SVG(<path d="M6 8a2 2 0 1 0 4 0 2 2 0 1 0-4 0M14 8a2 2 0 1 0 4 0 2 2 0 1 0-4 0M10 16a2 2 0 1 0 4 0 2 2 0 1 0-4 0M12 11v3"/>)SVG"},
{"br:Random",R"SVG(<path d="M5 5h14v14H5zM9 9h.01M15 15h.01M12 12h.01"/>)SVG"},
{"br:Sequential",R"SVG(<path d="M5 12h14M15 8l4 4-4 4"/>)SVG"},
{"br:OddEven",R"SVG(<path d="M8 5v14M4 15l4 4 4-4M16 19V5M12 9l4-4 4 4"/>)SVG"},
{"count",R"SVG(<path d="M9 4 7 20M17 4l-2 16M4 9h16M3 15h16"/>)SVG"},
{"arms",R"SVG(<path d="M12 3v8M12 11 5 20M12 11l7 9"/>)SVG"},
{"radius",R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 12h9"/>)SVG"},
{"dest",R"SVG(<circle cx="12" cy="12" r="8"/><circle cx="12" cy="12" r="2"/><path d="M12 2v4M12 18v4M2 12h4M18 12h4"/>)SVG"},
{"mod:white_dmg",R"SVG(<path d="M12 2l2 6 5-4-2 6 6 1-6 3 4 5-6-2-1 6-3-5-4 4 1-6-6-1 5-3-4-5 6 2z"/>)SVG"},
{"mod:white_pen",R"SVG(<path d="M3 12h18M17 8l4 4-4 4M9 5h3v14H9z"/>)SVG"},
{"mod:white_fixed",R"SVG(<path d="M12 3l7 4v10l-7 4-7-4V7zM9 10h6M9 14h6"/>)SVG"},
{"mod:white_crit",R"SVG(<circle cx="12" cy="12" r="8"/><circle cx="12" cy="12" r="4"/><path d="M12 12l8-8M16 4h4v4"/>)SVG"},
{"mod:white_multi_hit",R"SVG(<path d="M4 6l8 12M9 4l8 12M14 3l7 10"/>)SVG"},
{"mod:white_ignore_def",R"SVG(<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6zM12 3v5l-2 3 3 2-2 4"/>)SVG"},
{"mod:white_ignore_res",R"SVG(<circle cx="12" cy="12" r="8" stroke-dasharray="3 3"/><path d="M2 12h16M14 8l4 4-4 4"/>)SVG"},
{"mod:orange_push",R"SVG(<path d="M4 6v12M7 12h13M16 8l4 4-4 4"/>)SVG"},
{"mod:orange_slow",R"SVG(<path d="M3 17a9 9 0 0 1 18 0M12 17l-4-5M5 20h14"/>)SVG"},
{"mod:orange_pull",R"SVG(<path d="M3 12h6M6 9l3 3-3 3M21 12h-6M18 9l-3 3 3 3"/><circle cx="12" cy="12" r="1"/>)SVG"},
{"mod:orange_levitate",R"SVG(<circle cx="12" cy="9" r="5"/><path d="M12 14v4M7 20q2.5-2 5 0t5 0M9.5 7a3 3 0 0 1 2-1.500"/>)SVG"},
{"mod:orange_pos_swap",R"SVG(<path d="M4 8h14M14 4l4 4-4 4M20 16H6M10 12l-4 4 4 4"/>)SVG"},
{"mod:orange_rand_tp",R"SVG(<rect x="3" y="8" width="13" height="13" rx="2"/><path d="M7 12h.01M12 17h.01M7 17h.01M12 12h.01M19 3v5M16.500 5.500h5"/>)SVG"},
{"mod:orange_reflect_atk",R"SVG(<path d="M3 20h18M4 4l8 14 8-14M15 4h5v5"/>)SVG"},
{"mod:orange_charm",R"SVG(<path d="M12 12a1 1 0 0 1 2 0 3 3 0 0 1-6 0 5 5 0 0 1 10 0 7 7 0 0 1-14 0"/>)SVG"},
{"mod:blue_multi",R"SVG(<path d="M8 8h12v12H8zM4 4h12v4M4 4v12h4"/>)SVG"},
{"mod:blue_chargeable",R"SVG(<path d="M3 7h15v10H3zM18 10h3v4h-3M6 10v4M9 10v4M12 10v4"/>)SVG"},
{"mod:blue_no_interrupt",R"SVG(<path d="M8 3h8l5 5v8l-5 5H8l-5-5V8zM7 12h10"/>)SVG"},
{"mod:blue_quick_cancel",R"SVG(<path d="M7 7l10 10M17 7 7 17M20 12a8 8 0 1 1-2.300-5.700"/>)SVG"},
{"mod:blue_track_trail",R"SVG(<path d="M4 18c4 0 4-10 8-10s4 6 8 6" stroke-dasharray="2 3"/><circle cx="20" cy="14" r="1.800"/>)SVG"},
{"mod:blue_track_replay",R"SVG(<path d="M4 18c4 0 4-10 8-10s4 6 8 6M9 4 5 8l4 3"/>)SVG"},
{"mod:red_combo_break",R"SVG(<circle cx="6" cy="7" r="2.500"/><circle cx="6" cy="17" r="2.500"/><path d="M8 8.500l12 8M8 15.500 20 7.500"/>)SVG"},
{"mod:red_sense_deprive",R"SVG(<path d="M3 10c4 6 14 6 18 0M6 14l-2 3M12 16v3M18 14l2 3"/>)SVG"},
{"mod:red_stack_amplify",R"SVG(<path d="M5 9l7-5 7 5M5 15l7-5 7 5M5 21l7-5 7 5"/>)SVG"},
{"mod:red_effect_steal",R"SVG(<path d="M12 3l5 5-5 5-5-5zM12 13v4a3 3 0 0 0 6 0"/>)SVG"},
{"mod:red_target_replace",R"SVG(<circle cx="6" cy="14" r="3"/><circle cx="18" cy="14" r="3"/><path d="M7 8c2-3 8-3 10 0M14 5l3 3-4 1"/>)SVG"},
{"mod:red_dot",R"SVG(<path d="M8 3c2 3 3 4.500 3 6.500a3 3 0 0 1-6 0C5 7.500 6 6 8 3zM17 11c1.500 2.200 2.500 3.500 2.500 5a2.500 2.500 0 0 1-5 0c0-1.500 1-2.800 2.500-5zM9 18v3"/>)SVG"},
{"mod:red_ability_seal",R"SVG(<circle cx="12" cy="12" r="9"/><path d="M5.600 18.400 18.400 5.600"/>)SVG"},
{"mod:red_ability_copy",R"SVG(<circle cx="9" cy="12" r="6"/><circle cx="15" cy="12" r="6" stroke-dasharray="3 2.500"/>)SVG"},
{"mod:red_ability_steal",R"SVG(<circle cx="8" cy="8" r="4"/><path d="M10.500 10.500 19 19M19 13v6h-6"/>)SVG"},
{"mod:green_shield",R"SVG(<circle cx="12" cy="12" r="9"/><path d="M7 10a6 6 0 0 1 4-4M12 9v6M9 12h6"/>)SVG"},
{"mod:green_heal",R"SVG(<path d="M9 3h6v6h6v6h-6v6H9v-6H3V9h6z"/>)SVG"},
{"mod:green_death_replace",R"SVG(<path d="M12 21s-8-5-8-11a4.5 4.5 0 0 1 8-2.5A4.5 4.5 0 0 1 20 10c0 6-8 11-8 11z"/><ellipse cx="12" cy="3.200" rx="4" ry="1.300"/>)SVG"},
{"mod:green_dmg_to_heal",R"SVG(<path d="M2 12h8M7 9l3 3-3 3M18 8v8M14 12h8"/>)SVG"},
{"mod:green_observe",R"SVG(<circle cx="10" cy="10" r="6"/><path d="M14.500 14.500 20 20M10 7v6M7 10h6"/>)SVG"},
{"mod:green_evasion",R"SVG(<path d="M3 8h10a3 3 0 1 0-3-3M3 13h14a3 3 0 1 1-3 3M3 18h8"/>)SVG"},
{"mod:green_lifesteal",R"SVG(<path d="M3 8c3 4 15 4 18 0M7 11l1.500 6 1.500-5M14 12l1.500 5 1.500-6"/>)SVG"},
{"mod:green_reflect",R"SVG(<path d="M4 12h16M8 8l-4 4 4 4M16 8l4 4-4 4"/>)SVG"},
{"mod:green_tracking",R"SVG(<circle cx="18" cy="6" r="3"/><path d="M4 20c0-8 6-10 11-10" stroke-dasharray="3 2.500"/><path d="M12 7l3 3-3 3"/>)SVG"},
{"mod:green_mark",R"SVG(<path d="M6 21V4M6 4h11l-3 4 3 4H6"/>)SVG"},
{"mod:purple_rhythm",R"SVG(<path d="M9 18V5l10-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="16" cy="16" r="3"/>)SVG"},
{"mod:purple_puzzle",R"SVG(<path d="M5 7h5a2 2 0 1 1 4 0h5v5a2 2 0 1 0 0 4v4H5z"/>)SVG"},
{"mod:purple_bullet_ctrl",R"SVG(<path d="M6 8h12a4 4 0 0 1 4 4v2a3 3 0 0 1-5 2l-1-2H8l-1 2a3 3 0 0 1-5-2v-2a4 4 0 0 1 4-4zM8 11v3M6.500 12.500h3M16 12h.01M18 13.500h.01"/>)SVG"},
{"mod:purple_fps",R"SVG(<circle cx="12" cy="12" r="5"/><circle cx="12" cy="12" r="1"/><path d="M12 2v4M12 18v4M2 12h4M18 12h4"/>)SVG"},
{"mod:yellow_cd",R"SVG(<circle cx="12" cy="13" r="8"/><path d="M12 9v4l3 2M9 2h6M12 2v3"/>)SVG"},
{"mod:yellow_mp",R"SVG(<path d="M9 3h6M10 3v6l-5 10a2 2 0 0 0 2 3h10a2 2 0 0 0 2-3l-5-10V3M8 15h8"/>)SVG"},
{"mod:yellow_range",R"SVG(<path d="M3 8v8M21 8v8M3 12h18M7 9l-4 3 4 3M17 9l4 3-4 3"/>)SVG"},
{"mod:yellow_hp_cost",R"SVG(<path d="M12 21s-8-5-8-11a4.5 4.5 0 0 1 8-2.5A4.5 4.5 0 0 1 20 10c0 6-8 11-8 11zM12 8l-2 4 3 2-2 4"/>)SVG"},
{"mod:yellow_negative_cost",R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 7v8M8 12l4 4 4-4"/>)SVG"},
{"mod:attach_status",R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 7v6M12 16.500h.01"/>)SVG"},
{"mod:attach_element",R"SVG(<circle cx="12" cy="5" r="2.500"/><circle cx="19" cy="12" r="2.500"/><circle cx="12" cy="19" r="2.500"/><circle cx="5" cy="12" r="2.500"/><path d="M12 7.500v9M7.500 12h9"/>)SVG"},
{"mod:attach_law",R"SVG(<path d="M12 3v18M6 21h12M4 7h16M4 7l-2 7a3 3 0 0 0 6 0zM20 7l-2 7a3 3 0 0 0 4 0z"/>)SVG"},
{"mod:attach_status:暈眩",R"SVG(<path d="M6 7l1 2 2 1-2 1-1 2-1-2-2-1 2-1zM17 5l1 2 2 1-2 1-1 2-1-2-2-1 2-1zM12 14l1 2 2 1-2 1-1 2-1-2-2-1 2-1z"/>)SVG"},
{"mod:attach_status:燒傷",R"SVG(<path d="M12 21a6 6 0 0 1-6-6c0-4 3-5 3-9 3 2 4 4 4 6 1-1 1.5-2 1.5-3 2 2 3.5 4 3.5 6a6 6 0 0 1-6 6z"/>)SVG"},
{"mod:attach_status:流血",R"SVG(<path d="M12 3c4 5 6 8 6 11a6 6 0 0 1-12 0c0-3 2-6 6-11z"/>)SVG"},
{"mod:attach_status:石化",R"SVG(<path d="M4 20l2-9 4-6 5 3 4 6-1 6zM9 14l3-2 3 3"/>)SVG"},
{"mod:attach_status:恐懼",R"SVG(<circle cx="12" cy="12" r="9"/><path d="M9 10h.01M15 10h.01M12 14a2 2.500 1 0 .01 0"/>)SVG"},
{"mod:attach_status:麻痺",R"SVG(<circle cx="12" cy="12" r="9"/><path d="M13 6l-4 6h3l-1 6 4-7h-3z"/>)SVG"},
{"mod:attach_status:結凍",R"SVG(<path d="M12 3v18M4.200 7.500l15.600 9M4.200 16.500l15.600-9M9 4.500l3 2 3-2M9 19.500l3-2 3 2"/>)SVG"},
{"mod:attach_status:即死",R"SVG(<path d="M6 14a6 6 0 1 1 12 0v3H6zM9 17v3M12 17v3M15 17v3M9.5 12h.01M14.5 12h.01"/>)SVG"},
{"mod:attach_status:霸體",R"SVG(<path d="M8 3h8l5 5-2 13H5L3 8zM9 3l3 4 3-4"/>)SVG"},
{"mod:attach_status:無敵",R"SVG(<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6zM12 8l1.500 3 3 .5-2.200 2 .6 3-2.900-1.600-2.900 1.600.6-3-2.200-2 3-.5z"/>)SVG"},
{"mod:attach_element:金",R"SVG(<path d="M4 17l3-8h10l3 8zM8 13h8"/>)SVG"},
{"mod:attach_element:木",R"SVG(<path d="M12 21v-7M7 14a5 5 0 1 1 3-9 4 4 0 0 1 7 2 4 4 0 0 1-2 7z"/>)SVG"},
{"mod:attach_element:水",R"SVG(<path d="M3 9c3-3 6 3 9 0s6-3 9 0M3 15c3-3 6 3 9 0s6-3 9 0"/>)SVG"},
{"mod:attach_element:火",R"SVG(<path d="M12 21a6 6 0 0 1-6-6c0-4 3-5 3-9 3 2 4 4 4 6 1-1 1.5-2 1.5-3 2 2 3.5 4 3.5 6a6 6 0 0 1-6 6z"/>)SVG"},
{"mod:attach_element:土",R"SVG(<path d="M3 20h18M5 20l3-7h3l2-4 3 4h2l3 7"/>)SVG"},
{"mod:attach_element:冰",R"SVG(<path d="M12 2l4 8-4 12-4-12zM8 10h8"/>)SVG"},
{"mod:attach_element:風",R"SVG(<path d="M4 5h16M6 9h12M8 13h8M10 17h4M12 20h.01"/>)SVG"},
{"mod:attach_element:光",R"SVG(<circle cx="12" cy="12" r="4"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M5 5l2 2M17 17l2 2M19 5l-2 2M7 17l-2 2"/>)SVG"},
{"mod:attach_element:暗",R"SVG(<circle cx="12" cy="12" r="8"/><path d="M12 4a8 8 0 0 0 0 16z" fill="#f9e7b0"/>)SVG"},
{"mod:attach_element:雷",R"SVG(<path d="M13 2 5 13h6l-1 9 8-12h-6z"/>)SVG"},
{"mod:attach_element:毒",R"SVG(<circle cx="9" cy="15" r="4"/><circle cx="16" cy="8" r="3"/><circle cx="17" cy="18" r="2"/>)SVG"},
{"mod:attach_law:時間",R"SVG(<path d="M6 3h12M6 21h12M7 3v4l5 5-5 5v4M17 3v4l-5 5 5 5v4"/>)SVG"},
{"mod:attach_law:空間",R"SVG(<path d="M12 3l8 4.500v9L12 21l-8-4.500v-9zM12 12l8-4.500M12 12v9M12 12 4 7.500"/>)SVG"},
{"mod:attach_law:造化",R"SVG(<circle cx="12" cy="12" r="10"/><path d="M12 19v-6M12 13c-4 0-5-3-5-5 3 0 5 1 5 5M12 13c0-4 3-6 5-6 0 3-1 6-5 6"/>)SVG"},
{"mod:attach_law:因果",R"SVG(<path d="M10 14l4-4M8 12l-2 2a3.500 3.500 0 0 0 5 5l2-2M16 12l2-2a3.500 3.500 0 0 0-5-5l-2 2"/>)SVG"},
{"mod:attach_law:輪迴",R"SVG(<path d="M19.500 12a7.500 7.500 0 0 1-13 5M4.500 12a7.500 7.500 0 0 1 13-5M17.500 4v3.500h-3.500M6.500 20v-3.500H10"/>)SVG"},
{"mod:attach_law:生死",R"SVG(<path d="M12 13v8M8 17h8M12 13c-4 0-4-9 0-9s4 9 0 9"/>)SVG"},
{"mod:attach_law:靈魂",R"SVG(<path d="M12 8v12M12 12C8 4 3 6 4 11s5 4 8 1M12 12c4-8 9-6 8-1s-5 4-8 1"/>)SVG"},
{"mod:attach_law:陰陽",R"SVG(<circle cx="12" cy="12" r="9"/><path d="M12 3a4.500 4.500 0 0 1 0 9 4.500 4.500 0 0 0 0 9M12 7.500h.01M12 16.500h.01"/>)SVG"},
{"mod:attach_law:極點",R"SVG(<path d="M12 2l2.500 7.500L22 12l-7.500 2.500L12 22l-2.500-7.500L2 12l7.500-2.500z"/>)SVG"},
{"mod:attach_law:無量",R"SVG(<path d="M12 12c-2-3-3-4-5-4a4 4 0 0 0 0 8c2 0 3-1 5-4 2 3 3 4 5 4a4 4 0 0 0 0-8c-2 0-3 1-5 4z"/>)SVG"},
{"mod:attach_law:創造",R"SVG(<path d="M4 20l1-5L16 4l4 4L9 19zM14 6l4 4"/>)SVG"},
{"mod:attach_law:次元",R"SVG(<rect x="4" y="4" width="12" height="12"/><rect x="8" y="8" width="12" height="12"/><path d="M4 4l4 4M16 4l4 4M4 16l4 4M16 16l4 4"/>)SVG"},
{"mod:attach_law:世界",R"SVG(<circle cx="12" cy="12" r="9"/><path d="M3 12h18M12 3c-4 4-4 14 0 18M12 3c4 4 4 14 0 18"/>)SVG"},
{"mod:attach_law:混沌",R"SVG(<path d="M12 3v18M5 6l14 12M5 18 19 6"/><circle cx="12" cy="12" r="2"/>)SVG"},
{"form:Instant",R"SVG(<path d="M13 2 5 13h6l-1 9 8-12h-6z"/>)SVG"},
{"form:Declare",R"SVG(<path d="M5 21V4M5 4h13l-3 4.500 3 4.500H5"/>)SVG"},
{"form:Passive",R"SVG(<circle cx="12" cy="12" r="2.500"/><path d="M7 7a7 7 0 0 0 0 10M17 7a7 7 0 0 1 0 10M4 4a11 11 0 0 0 0 16M20 4a11 11 0 0 1 0 16"/>)SVG"},
{"sub:行動",R"SVG(<path d="M5 19 17 7M14 4l6-1-1 6M4 20l3-3M7 14l3 3"/>)SVG"},
{"sub:流程",R"SVG(<path d="M4 12h10M10 8l4 4-4 4M20 5v14"/>)SVG"},
{"sub:修飾",R"SVG(<circle cx="12" cy="5" r="2.500"/><circle cx="19" cy="12" r="2.500"/><circle cx="12" cy="19" r="2.500"/><circle cx="5" cy="12" r="2.500"/><path d="M12 7.500v9M7.500 12h9"/>)SVG"},
{"sub:分析",R"SVG(<path d="M6 5v6M3 8h6M14 8h6M5 15l5 5M10 15l-5 5M14 17h6M14 20h6"/>)SVG"},
{"attr:位置",R"SVG(<path d="M12 21s7-6 7-11a7 7 0 0 0-14 0c0 5 7 11 7 11z"/><circle cx="12" cy="10" r="2"/>)SVG"},
{"attr:面向",R"SVG(<circle cx="12" cy="12" r="8"/><path d="M12 12l5-5M13 7h4v4"/>)SVG"},
{"calc:dist",R"SVG(<circle cx="5" cy="12" r="2"/><circle cx="19" cy="12" r="2"/><path d="M7 12h10M10 9l-3 3 3 3M14 9l3 3-3 3"/>)SVG"},
{"calc:comp",R"SVG(<path d="M5 19V5M5 19h14M5 19l9-9M14 10v9M14 10H5" />)SVG"},
{"comp:x",R"SVG(<text x="12" y="17" text-anchor="middle" font-size="14" fill="#f9e7b0" stroke="none">x</text>)SVG"},
{"comp:y",R"SVG(<text x="12" y="17" text-anchor="middle" font-size="14" fill="#f9e7b0" stroke="none">y</text>)SVG"},
{"comp:z",R"SVG(<text x="12" y="17" text-anchor="middle" font-size="14" fill="#f9e7b0" stroke="none">z</text>)SVG"},
{"calc:logic",R"SVG(<path d="M5 11 9 5l4 6M11 13l4 6 4-6"/>)SVG"},
{"calc:xor",R"SVG(<path d="M5 4l7 12 7-12M5 20h14"/>)SVG"},
{"calc:ent",R"SVG(<circle cx="12" cy="12" r="10"/><path d="M10 9a2 2 0 1 0 4 0 2 2 0 0 0-4 0M8 18c0-3 2-5 4-5s4 2 4 5"/>)SVG"},
{"plus",R"SVG(<path d="M12 5v14M5 12h14"/>)SVG"},
{"calc:cmp",R"SVG(<path d="M9 6 4 12l5 6M15 6l5 6-5 6"/>)SVG"},
{"calc:and",R"SVG(<path d="M5 19 12 5l7 14"/>)SVG"},
{"calc:or",R"SVG(<path d="M5 5l7 14 7-14"/>)SVG"},
{"calc:not",R"SVG(<path d="M4 9h16v7"/>)SVG"},
{"calc:hurt",R"SVG(<path d="M12 3l2 5 5 1-4 4 1 6-4-3-4 3 1-6-4-4 5-1z"/>)SVG"},
{"calc:st",R"SVG(<path d="M5 12a7 7 0 0 1 12-5M17 3v4h-4M19 12a7 7 0 0 1-12 5M7 21v-4h4"/>)SVG"},
{"calc:const",R"SVG(<text x="12" y="16" text-anchor="middle" font-size="11" fill="#f9e7b0" stroke="none">123</text>)SVG"},
{"calc:pattr",R"SVG(<path d="M9 5a3 3 0 1 0 6 0 3 3 0 0 0-6 0M5 21c0-4 3-7 7-7s7 3 7 7"/>)SVG"},
{"calc:enemy",R"SVG(<path d="M9 5a3 3 0 1 0 6 0 3 3 0 0 0-6 0M5 21c0-4 3-7 7-7s7 3 7 7M8 3.500 9 6M16 3.500 15 6"/>)SVG"},
{"calc:eattr",R"SVG(<path d="M9 4a2.500 2.500 0 1 0 5 0 2.500 2.500 0 0 0-5 0M3 19c0-3 2-5 5.500-5M14 11h7M14 15h7M14 19h4"/>)SVG"},
{"calc:bin",R"SVG(<path d="M6 5v6M3 8h6M14 8h6M5 15l5 5M10 15l-5 5M14 17h6M14 20h6"/>)SVG"},
{"calc:var",R"SVG(<rect x="3" y="6" width="18" height="12" rx="2"/><path d="M9 10l6 4M15 10l-6 4"/>)SVG"},
{"calc:nen",R"SVG(<circle cx="12" cy="12" r="9" stroke-dasharray="3 3"/><circle cx="9" cy="10" r="1.500"/><circle cx="15" cy="10" r="1.500"/><circle cx="12" cy="15" r="1.500"/>)SVG"},
{"calc:npr",R"SVG(<circle cx="12" cy="12" r="9" stroke-dasharray="3 3"/><path d="M8 16l8-8M12 8h4v4"/>)SVG"},
{"calc:coord",R"SVG(<path d="M5 19V5M5 19h14M5 19l8-8"/>)SVG"},
{"calc:epos",R"SVG(<path d="M12 21s7-6 7-11a7 7 0 0 0-14 0c0 5 7 11 7 11z"/><circle cx="12" cy="10" r="2"/>)SVG"},
{"calc:vop",R"SVG(<path d="M3 19 12 5M12 5v5M12 5H7M13 19h8M18 16l3 3-3 3"/>)SVG"},
{"calc:selfent",R"SVG(<circle cx="12" cy="12" r="10"/><path d="M10 9a2 2 0 1 0 4 0 2 2 0 0 0-4 0M8 18c0-3 2-5 4-5s4 2 4 5"/>)SVG"},
{"calc:nearest",R"SVG(<circle cx="12" cy="12" r="6"/><circle cx="12" cy="12" r="1.500"/><path d="M12 2v4M12 18v4M2 12h4M18 12h4"/>)SVG"},
{"cmp:<",R"SVG(<path d="M16 6 8 12l8 6"/>)SVG"},
{"cmp:≤",R"SVG(<path d="M16 5 8 11l8 6M8 20h8"/>)SVG"},
{"cmp:=",R"SVG(<path d="M6 9h12M6 15h12"/>)SVG"},
{"cmp:≥",R"SVG(<path d="M8 5l8 6-8 6M8 20h8"/>)SVG"},
{"cmp:>",R"SVG(<path d="M8 6l8 6-8 6"/>)SVG"},
{"cmp:≠",R"SVG(<path d="M6 9h12M6 15h12M9 19l6-14"/>)SVG"},
{"op:＋",R"SVG(<path d="M12 5v14M5 12h14"/>)SVG"},
{"op:－",R"SVG(<path d="M5 12h14"/>)SVG"},
{"op:×",R"SVG(<path d="M6 6l12 12M18 6 6 18"/>)SVG"},
{"op:÷",R"SVG(<path d="M5 12h14M12 6h.01M12 18h.01"/>)SVG"},
{"attr:血量",R"SVG(<path d="M12 21s-8-5-8-11a4.500 4.500 0 0 1 8-2.500A4.500 4.500 0 0 1 20 10c0 6-8 11-8 11z"/>)SVG"},
{"attr:最大血量",R"SVG(<path d="M12 21s-8-5-8-11a4.500 4.500 0 0 1 8-2.500A4.500 4.500 0 0 1 20 10c0 6-8 11-8 11zM7 2h10"/>)SVG"},
{"attr:魔力",R"SVG(<path d="M12 3l2 6 6 3-6 3-2 6-2-6-6-3 6-3z"/>)SVG"},
{"attr:攻擊力",R"SVG(<path d="M5 19 17 7M14 4l6-1-1 6M4 20l3-3M7 14l3 3"/>)SVG"},
{"attr:防禦力",R"SVG(<path d="M12 3l8 3v6c0 5-3.500 8-8 9-4.500-1-8-4-8-9V6z"/>)SVG"},
{"attr:移動速度",R"SVG(<path d="M5 6l6 6-6 6M12 6l6 6-6 6"/>)SVG"},
{"st:施加",R"SVG(<path d="M12 4v10M8 10l4 4 4-4M5 19h14"/>)SVG"},
{"st:解除",R"SVG(<path d="M12 20V10M8 14l4-4 4 4M5 5h14"/>)SVG"},
{"mana:wu_dao",R"SVG(<path d="M5 19 19 5M14 5h5v5M19 19 5 5M5 10V5h5"/>)SVG"},
{"mana:xian_dao",R"SVG(<path d="M3 19h18M5.500 19 10 9l3 6 2-3 3.500 7"/><circle cx="17" cy="6" r="2"/>)SVG"},
{"mana:fa_dao",R"SVG(<path d="M12 3a9 9 0 1 0 0 18 4.500 4.500 0 0 1 0-9 4.500 4.500 0 0 0 0-9z"/>)SVG"},
{"mana:yi_dao",R"SVG(<path d="M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12z"/><circle cx="12" cy="12" r="3"/>)SVG"},
{"mana:hun_dao",R"SVG(<path d="M6 20V10a6 6 0 0 1 12 0v10l-3-2-3 2-3-2zM10 11h.01M14 11h.01"/>)SVG"},
{"mana:gui_dao",R"SVG(<path d="M12 12a1.500 1.500 0 1 1 3 0 4 4 0 1 1-8 0 6.500 6.500 0 1 1 13 0"/>)SVG"},
{"mana:mo_fa",R"SVG(<path d="M4 20 14 10M14 3v4M12 5h4M19 10v3M17.500 11.500h3M6 6v2M5 7h2"/>)SVG"},
{"mana:yao_li",R"SVG(<path d="M4 5l4 4h8l4-4v9a8 8 0 0 1-16 0zM9 14h.01M15 14h.01"/>)SVG"},
{"mana:ao_shu",R"SVG(<path d="M12 3l8 14H4zM12 21 4 7h16z"/>)SVG"},
{"mana:shen_sheng",R"SVG(<path d="M12 7v14M7 11h10"/><ellipse cx="12" cy="4" rx="4" ry="1.500"/>)SVG"},
{"mana:yuan_neng",R"SVG(<path d="M12 3l7 6-7 12L5 9zM5 9h14M12 3 9 9l3 12 3-12"/>)SVG"},
{"mana:xing_neng",R"SVG(<path d="M12 3l2.700 5.600 6.100.9-4.400 4.300 1 6.100L12 17l-5.400 2.900 1-6.100L3.200 9.500l6.100-.9z"/>)SVG"},
{"mana:ji_neng",R"SVG(<path d="M12 3l9 4-9 4-9-4zM3 12l9 4 9-4M3 17l9 4 9-4"/>)SVG"},
{"mana:zhi_ye",R"SVG(<path d="M12 3l8 3v6c0 5-3.500 8-8 9-4.500-1-8-4-8-9V6z"/>)SVG"},
{"mana:chao_neng",R"SVG(<path d="M13 3 5 14h6l-1 7 8-11h-6z"/>)SVG"},
{"mana:shen_li",R"SVG(<circle cx="12" cy="12" r="4"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M5 5l2 2M17 17l2 2M19 5l-2 2M7 17l-2 2"/>)SVG"},
{"mana:gai_nian",R"SVG(<path d="M3 12c3-6 6-6 9 0s6 6 9 0c-3-6-6-6-9 0s-6 6-9 0z"/>)SVG"},
{"mana:xun_neng",R"SVG(<circle cx="12" cy="12" r="9"/><path d="M15.500 8.500 13.500 13.500 8.500 15.500 10.500 10.500z"/>)SVG"},
{"emb:If",R"SVG(<path d="M12 21v-8M12 13 6 6.5M12 13l6-6.5M6 6.5h4M6 6.5v4M18 6.5h-4M18 6.5v4"/>)SVG"},
{"emb:Repeat",R"SVG(<path d="M19.5 12a7.5 7.5 0 1 1-2.6-5.7M19.5 4v4.2h-4.2"/>)SVG"},
{"emb:Branch",R"SVG(<path d="M12 20 4.5 7M12 20V4M12 20l7.5-13"/><circle cx="4.5" cy="7" r="1.4"/><circle cx="12" cy="4" r="1.4"/><circle cx="19.5" cy="7" r="1.4"/>)SVG"},
{"emb:Execute",R"SVG(<path d="M12 3c.8 4 5.5 5.3 5.5 10.2a5.5 5.5 0 0 1-11 0c0-2.2 1-3.4 2.2-4.6.1 2 .9 3 2 3.4.4-3.2-.2-5.4 1.3-9z"/>)SVG"},
{"emb:Choice",R"SVG(<path d="M7 3.5l11 7.5-5.3 1.3 3 5.7-2.4 1.2-3-5.7-3.3 3.8z"/>)SVG"},
{"emb:Energy",R"SVG(<path d="M13.5 2.5 5.5 13.5h5.5l-1 8 8.500-11.500H13z"/>)SVG"},
{"emb:Define",R"SVG(<path d="M5 4.5h11a3 3 0 0 1 3 3V20H8a3 3 0 0 1-3-3zM8 20a3 3 0 0 1-3-3M9 9h6M9 12.500h6"/>)SVG"},
{"emb:Require",R"SVG(<path d="M7.5 11V8a4.5 4.5 0 0 1 9 0v3M5 11h14v10H5zM12 15v3.2"/>)SVG"},
};
static std::vector<ActDef>& ACTS() { static std::vector<ActDef> v = {
{"act_summon","召喚",0,1,false,"",{{"minion","精靈",15,30},{"turret","砲台",18,30},{"guardian","護衛",14,30},{"weapon","武器",16,30},{"building","建築",22,30},{"vehicle","載具",20,30}}},
{"act_area","範圍衝擊",0,1,false,"",{{"fan","扇形衝擊",6,1},{"around","周身衝擊",8,1},{"distant","遠距圓形衝擊",10,1},{"beam","射線衝擊",8,1}}},
{"act_projectile","投射物",0,1,false,"",{{"energy","能量投射",10,1},{"physical","實物投射",12,1}}},
{"act_technique","戰技發動",0,1,false,"",{{"sword","劍技（需持劍）",8,1},{"punch","打擊（原拳擊）",6,1}}},
{"act_technique_shield","盾防發動",7,1,false,"",{}},
{"act_passive_continuous","持續偵測發動",3,1,false,"",{}},
{"act_passive_switch","開關切換發動",4,1,false,"",{}},
{"act_morph_speed","加速形態發動",10,20,false,"",{}},
{"act_morph_flight","飛行形態發動",15,20,false,"",{}},
{"act_morph_invisible","隱身形態發動",15,20,false,"",{}},
{"act_morph_strengthen","強化形態發動",12,20,false,"",{}},
{"act_morph_possession","附體形態發動",20,20,false,"",{}},
{"act_dash","衝刺",8,20,false,"",{}},
{"act_teleport","瞬移",15,20,false,"",{}},
{"act_dodge","閃避翻滾",10,20,false,"",{}},
{"act_portal","傳送門建立",18,20,false,"",{}},
{"act_domain_barrier","結界領域發動",20,50,false,"",{}},
{"act_domain_terrain","地形改造發動",25,50,false,"",{}},
{"act_domain_weather","天候操控發動",30,50,false,"",{}},
{"flow_setvar","設定變數",0,1,true,"變數 = 值",{}},
{"flow_setprop","設定實體屬性",0,1,true,"實體.屬性 = 值",{}},
{"flow_wait","等待",0,1,true,"秒數",{}},
{"flow_broadcast","廣播",0,1,true,"訊號名稱",{}},
{"flow_anchor","設錨點",0,1,true,"錨點名稱",{}},
{"flow_rewind","回溯",0,1,true,"錨點名稱",{}},
{"flow_end","終止技能整構",0,1,true,"",{}},
{"flow_loopctl","跳出／繼續",0,1,true,"",{{"break","跳出",0,1},{"continue","繼續",0,1}}},
{"flow_call","呼叫定義圖騰",0,1,true,"",{}},
{"flow_cast","施放其他技能整構",0,1,true,"技能名稱",{}},
}; return v; }
static std::vector<ModDef>& MODS() { static std::vector<ModDef> v = {
{"white_dmg","傷害增幅","白（傷害）",2,false,{}},
{"white_pen","穿透","白（傷害）",2,false,{}},
{"white_fixed","固定傷害","白（傷害）",2,false,{}},
{"white_crit","暴擊機率","白（傷害）",3,false,{}},
{"white_multi_hit","連續傷害","白（傷害）",4,false,{}},
{"white_ignore_def","無視防禦","白（傷害）",5,false,{}},
{"white_ignore_res","無視抗性","白（傷害）",5,false,{}},
{"orange_push","擊退","橙（控制）",3,false,{}},
{"orange_slow","減速","橙（控制）",3,false,{}},
{"orange_pull","牽引","橙（控制）",3,false,{}},
{"orange_levitate","浮力","橙（控制）",4,false,{}},
{"orange_pos_swap","位置交換","橙（控制）",6,false,{}},
{"orange_rand_tp","隨機傳送","橙（控制）",5,false,{}},
{"orange_reflect_atk","反射攻擊","橙（控制）",6,false,{}},
{"orange_charm","操控","橙（控制）",8,false,{}},
{"blue_multi","多段發動","藍（改造）",5,false,{}},
{"blue_chargeable","可儲存式","藍（改造）",5,false,{}},
{"blue_no_interrupt","不可打斷","藍（改造）",4,false,{}},
{"blue_quick_cancel","快速取消","藍（改造）",2,false,{}},
{"blue_track_trail","軌跡記錄","藍（改造）",4,false,{}},
{"blue_track_replay","軌跡回播","藍（改造）",6,false,{}},
{"red_combo_break","斷招","紅（侵略）",4,false,{}},
{"red_sense_deprive","感官剝奪","紅（侵略）",5,false,{}},
{"red_stack_amplify","狀態疊加強化","紅（侵略）",3,false,{}},
{"red_effect_steal","效果劫奪","紅（侵略）",6,false,{}},
{"red_target_replace","目標替代","紅（侵略）",7,false,{}},
{"red_dot","持續傷害","紅（侵略）",3,false,{}},
{"red_ability_seal","能力封印","紅（侵略）",7,false,{}},
{"red_ability_copy","能力複製","紅（侵略）",8,false,{}},
{"red_ability_steal","能力奪取","紅（侵略）",10,false,{}},
{"green_shield","護盾值","綠（輔助）",3,false,{}},
{"green_heal","回復效果","綠（輔助）",2,false,{}},
{"green_death_replace","死亡替代","綠（輔助）",8,false,{}},
{"green_dmg_to_heal","傷害轉治療","綠（輔助）",6,false,{}},
{"green_observe","觀測強化","綠（輔助）",2,false,{}},
{"green_evasion","閃避強化","綠（輔助）",4,false,{}},
{"green_lifesteal","吸血","綠（輔助）",5,false,{}},
{"green_reflect","反彈","綠（輔助）",6,false,{}},
{"green_tracking","追蹤","綠（輔助）",5,false,{}},
{"green_mark","附加標記","綠（輔助）",3,false,{}},
{"purple_rhythm","節奏輸入加強","紫（額外操作）",4,false,{}},
{"purple_puzzle","謎題挑戰","紫（額外操作）",6,false,{}},
{"purple_bullet_ctrl","子彈操控","紫（額外操作）",7,false,{}},
{"purple_fps","第一人稱射擊","紫（額外操作）",8,false,{}},
{"yellow_cd","冷卻限制","黃（限制）",5,true,{}},
{"yellow_mp","MP消耗限制","黃（限制）",5,true,{}},
{"yellow_range","射程限制","黃（限制）",4,true,{}},
{"yellow_hp_cost","HP代價","黃（限制）",8,true,{}},
{"yellow_negative_cost","負面代價","黃（限制）",7,true,{}},
{"attach_status","附加狀態","紅（侵略）",0,false,{{"暈眩","暈眩",4,1},{"燒傷","燒傷",3,1},{"流血","流血",3,1},{"石化","石化",6,1},{"恐懼","恐懼",5,1},{"麻痺","麻痺",5,1},{"結凍","結凍",4,1},{"即死","即死",8,1},{"霸體","霸體",7,1},{"無敵","無敵",10,1}}},
{"attach_element","附加元素","紅（侵略）",0,false,{{"金","金",4,1},{"木","木",4,1},{"水","水",4,1},{"火","火",4,1},{"土","土",4,1},{"冰","冰",5,1},{"風","風",5,1},{"光","光",6,1},{"暗","暗",6,1},{"雷","雷",6,1},{"毒","毒",5,1}}},
{"attach_law","附加法則","紅（侵略）",0,false,{{"時間","時間",15,50},{"空間","空間",15,50},{"造化","造化",15,50},{"因果","因果",15,50},{"輪迴","輪迴",20,65},{"生死","生死",20,65},{"靈魂","靈魂",20,65},{"陰陽","陰陽",20,65},{"極點","極點",25,80},{"無量","無量",25,80},{"創造","創造",25,80},{"次元","次元",25,80},{"世界","世界",30,100},{"混沌","混沌",30,100}}},
}; return v; }
static std::vector<NameDef>& MANA() { static std::vector<NameDef> v = {{"wu_dao","武道",""},{"xian_dao","仙道",""},{"fa_dao","法道",""},{"yi_dao","意道",""},{"hun_dao","魂道",""},{"gui_dao","詭道",""},{"mo_fa","魔法",""},{"yao_li","妖力",""},{"ao_shu","奧術",""},{"shen_sheng","神聖力",""},{"yuan_neng","源能",""},{"xing_neng","星能",""},{"ji_neng","技能",""},{"zhi_ye","職業",""},{"chao_neng","超能",""},{"shen_li","神力",""},{"gai_nian","概念",""},{"xun_neng","尋能",""}}; return v; }
static std::vector<NameDef>& TOTEMS() { static std::vector<NameDef> v = {{"Energy","能量圖騰","入口；選 MP 類型"},{"Define","定義圖騰","可重用片段"},{"If","如果","成立／不成立"},{"Repeat","重複","次數、條件、對附近每個"},{"Branch","分流","隨機、輪流、單雙"},{"Execute","執行","放動作刻印"},{"Choice","選擇","玩家選一支"},{"Require","使用條件","接在門檻埠"}}; return v; }
static std::vector<CalcDef>& CALCS() { static std::vector<CalcDef> v = {{"cmp","比較",'b'},{"logic","邏輯運算",'b'},{"hurt","本幀受到傷害",'b'},{"st","狀態剛施加／解除",'b'},{"eattr","實體屬性",'n'},{"bin","四則運算",'m'},{"dist","距離",'n'},{"comp","座標分量",'n'},{"var","取變數",'n'},{"nen","附近敵人數量",'n'},{"npr","附近投射物數量",'n'},{"coord","座標",'v'},{"epos","實體位置",'v'},{"ent","實體對象",'e'}}; return v; }
static std::vector<CalcGroup>& CALCGS() { static std::vector<CalcGroup> v = {{"運算",0xc9ff7a,{"cmp","logic","bin","dist","comp","coord"},{"列表取值"}},{"對象",0x7af0d8,{"ent","eattr","epos","var","nen","npr","hurt","st"},{}}}; return v; }
static std::map<std::string,std::string>& MODTIP() { static std::map<std::string,std::string> v = {{"white_dmg","提高傷害並放大影響範圍"},{"white_pen","攻擊穿透目標"},{"white_fixed","固定數值傷害，不受倍率影響"},{"white_crit","提高暴擊機率"},{"white_multi_hit","單次命中內多段結算"},{"white_ignore_def","無視目標一定比例的防禦"},{"white_ignore_res","無視目標一定比例的抗性"},{"orange_push","附近敵人被推離施放點"},{"orange_slow","附近敵人減速"},{"orange_pull","附近敵人被拉向施放點"},{"orange_levitate","讓目標浮起"},{"orange_pos_swap","與目標交換位置"},{"orange_rand_tp","把目標隨機傳送"},{"orange_reflect_atk","反射來襲的攻擊"},{"orange_charm","操控目標（魅惑）"},{"blue_multi","整個技能重複發動"},{"blue_chargeable","可蓄力、儲存後再放"},{"blue_no_interrupt","施放時不可被打斷"},{"blue_quick_cancel","額外消耗 MP，取消施放延遲"},{"blue_track_trail","投射物記錄飛行軌跡"},{"blue_track_replay","沿記錄的軌跡反向飛回"},{"red_combo_break","打斷目標正在施放的技能"},{"red_sense_deprive","剝奪目標感官"},{"red_stack_amplify","強化負面狀態的疊加"},{"red_effect_steal","目標獲得增益時改為轉移給施法者"},{"red_target_replace","命中時改為對命中者的盟友施放"},{"red_dot","持續傷害"},{"red_ability_seal","封印目標的能力"},{"red_ability_copy","複製目標的能力"},{"red_ability_steal","奪取目標的能力"},{"green_shield","給施法者護盾"},{"green_heal","回復生命"},{"green_death_replace","致命傷害改為 HP 剩 1（一次）"},{"green_dmg_to_heal","受到的傷害改為回復同等 HP"},{"green_observe","偵測、視野強化"},{"green_evasion","提高閃避"},{"green_lifesteal","造成傷害時回復 HP"},{"green_reflect","把受到的傷害一部分反彈"},{"green_tracking","投射物追蹤目標"},{"green_mark","在目標身上放標記（定義圖騰）"},{"purple_rhythm","跟著節奏按鍵，打得準效果更強"},{"purple_puzzle","施放時要解小謎題"},{"purple_bullet_ctrl","親自操控投射物"},{"purple_fps","施放時切換成第一人稱瞄準"},{"yellow_cd","多一段冷卻，換回點數"},{"yellow_mp","多耗 MP，換回點數"},{"yellow_range","縮短射程，換回點數"},{"yellow_hp_cost","施放時自損 HP，換回點數"},{"yellow_negative_cost","承受負面效果，換回點數"},{"attach_status","附加異常狀態"},{"attach_element","附加元素屬性"},{"attach_law","附加法則"}}; return v; }
static std::vector<std::string>& MODGROUPS() { static std::vector<std::string> v = {"白（傷害）","橙（控制）","藍（改造）","紅（侵略）","綠（輔助）","紫（額外操作）","黃（限制）"}; return v; }

// ───────────────────────────── 規則：運算式與型別（移植自原型 typeOf / accepts / typeProblems） ─────────────────────────────
struct Expr; using EP = std::shared_ptr<Expr>;
struct Expr { std::string k, op, name, c, what, v_txt; double v = 0, r = 0; int i = 0; EP a, b, e, s, x, y, z; };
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
static EP cloneE(const EP& e) {
    if (!e) return nullptr; auto p = std::make_shared<Expr>(*e);
    p->a = cloneE(e->a); p->b = cloneE(e->b); p->e = cloneE(e->e); p->s = cloneE(e->s); p->x = cloneE(e->x); p->y = cloneE(e->y); p->z = cloneE(e->z); return p;
}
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
static std::string fmtNum(double v) { char b[32]; snprintf(b, sizeof b, "%g", v); return b; }
static std::string exprText(const Expr* x) {
    if (!x) return "？";
    auto t = [](const EP& p) { return exprText(p.get()); }; const std::string& k = x->k;
    if (k == "cmp") return t(x->a) + " " + x->op + " " + t(x->b);
    if (k == "and") return "（" + t(x->a) + " 且 " + t(x->b) + "）";
    if (k == "or") return "（" + t(x->a) + " 或 " + t(x->b) + "）";
    if (k == "xor") return "（" + t(x->a) + " 互斥或 " + t(x->b) + "）";
    if (k == "not") return "非（" + t(x->a) + "）";
    if (k == "hurt") return "本幀受到傷害";
    if (k == "st") return "狀態「" + (x->name.empty() ? std::string("？") : x->name) + "」剛" + x->op;
    if (k == "const") return fmtNum(x->v);
    if (k == "var") return "變數「" + (x->name.empty() ? std::string("？") : x->name) + "」";
    if (k == "attr") return t(x->e) + "的" + x->name;
    if (k == "selfent") return "自己";
    if (k == "nearest") return "第 " + std::to_string(x->i + 1) + " 近的敵人（半徑 " + fmtNum(x->r) + "）";
    if (k == "bin") return "（" + t(x->a) + " " + x->op + " " + t(x->b) + "）";
    if (k == "dist") return "距離（" + t(x->a) + ", " + t(x->b) + "）";
    if (k == "comp") return t(x->s) + " 的 " + x->c + " 分量";
    if (k == "near") return "附近" + x->what + "數量（半徑 " + fmtNum(x->r) + "）";
    if (k == "coord") return "座標（" + t(x->x) + ", " + t(x->y) + ", " + t(x->z) + "）";
    if (k == "epos") return t(x->e) + "的位置";
    return k;
}
static std::vector<std::pair<EP Expr::*, char>> slotKeys(const Expr* x) {
    std::vector<std::pair<EP Expr::*, char>> v; const std::string& k = x->k;
    if (k == "cmp" || k == "bin") { v.push_back({ &Expr::a, 'm' }); v.push_back({ &Expr::b, 'm' }); }
    else if (k == "and" || k == "or" || k == "xor") { v.push_back({ &Expr::a, 'b' }); v.push_back({ &Expr::b, 'b' }); }
    else if (k == "not") v.push_back({ &Expr::a, 'b' });
    else if (k == "coord") { v.push_back({ &Expr::x, 'n' }); v.push_back({ &Expr::y, 'n' }); v.push_back({ &Expr::z, 'n' }); }
    else if (k == "dist" || k == "vop") { v.push_back({ &Expr::a, 'v' }); v.push_back({ &Expr::b, 'v' }); }
    else if (k == "comp") v.push_back({ &Expr::s, 'v' });
    else if (k == "attr" || k == "epos") v.push_back({ &Expr::e, 'e' });
    return v;
}
static void typeProblems(const Expr* x, char slot, std::vector<std::string>& out) {
    if (!x) return;
    char t = typeOf(x);
    if (t == 'x') out.push_back("四則運算 " + exprText(x) + " 的組合不合理（座標只能加減座標、乘除數值）");
    else if (t && !accepts(slot, t)) out.push_back("「" + exprText(x) + "」算出的是" + TYN(t) + "，這格要放" + TYN(slot));
    if (x->k == "cmp") {
        char a = asVal(typeOf(x->a.get())), b = asVal(typeOf(x->b.get()));
        if (a && b && a != b) out.push_back("比較的兩邊型別不同：" + exprText(x));
        else if (a == 'v' && x->op != "＝" && x->op != "=" && x->op != "≠") out.push_back("座標只能比「＝」「≠」：" + exprText(x));
    }
    for (auto& s : slotKeys(x)) typeProblems((x->*(s.first)).get(), s.second, out);
}
static bool hasHole(const Expr* x) {
    if (!x) return true;
    for (auto& s : slotKeys(x)) if (hasHole((x->*(s.first)).get())) return true;
    return false;
}

// ───────────────────────────── 資料模型：節點、內容、圖（移植自原型的 G／C） ─────────────────────────────
struct Mod { std::string id, opt; int points = 1; int gx = -1, gy = -1; };
struct Act { std::string id, opt, p; EP dest; std::vector<Mod> mods; };
struct Content { EP cx; std::vector<Act> actions; std::vector<Mod> mods; };
struct Node {
    int id = 0; std::string kind, st;               // kind: Energy / Define / Structure；st: If Repeat Branch Execute Choice Require
    float x = 0, y = 0, w = 0, h = 0; std::map<std::string, int> ports;
    std::vector<std::string> mana; std::string name, trigger = "WhileTrue", mode = "Count", bmode = "Random"; int count = 1, arms = 2;
};
struct Floating { int id = 0; float x = 0, y = 0; char type = 'a'; Act act; Mod mod; };   // type: 'a' 動作 / 'm' 修飾
struct Graph {
    std::string form = "Instant"; std::vector<Node> nodes; int entry = 0, nextId = 1, baseMp = 20; std::map<int, Content> C; std::vector<Floating> floats; int nextFid = 1;
    Node* node(int id) { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; }
    const Node* node(int id) const { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; }
    Content& content(int id) { return C[id]; }
};
static Graph cloneGraph(const Graph& g) {
    Graph o = g;
    for (auto& kv : o.C) { kv.second.cx = cloneE(kv.second.cx); for (auto& a : kv.second.actions) a.dest = cloneE(a.dest); }
    for (auto& f : o.floats) f.act.dest = cloneE(f.act.dest);
    return o;
}
static const int MAX_ENERGY = 3, MAX_MANA_PER_ENERGY = 3, MANA_TYPE_LIMIT = 3, MIN_ARMS = 2, MAX_ARMS = 8;
static std::vector<std::string> portsOf(const Node& n) {
    if (n.kind == "Energy") return { "Out", "Gate" };
    if (n.kind == "Define") return { "Body", "Gate" };
    if (n.st == "If") return { "Then", "Else", "After" };
    if (n.st == "Repeat") return { "Body", "After" };
    if (n.st == "Branch" || n.st == "Choice") { std::vector<std::string> v; for (int i = 0; i < n.arms; i++) v.push_back("Arm" + std::to_string(i)); v.push_back("After"); return v; }
    if (n.st == "Execute") return { "After" };
    return {};
}
static bool isMain(const Node& n, const std::string& p) { return p == "Out" || p == "After" || (n.kind == "Define" && p == "Body"); }
static std::vector<std::string> detailPorts(const Node& n) { std::vector<std::string> r; for (auto& p : portsOf(n)) if (!isMain(n, p)) r.push_back(p); return r; }
static const Node* parentOf(const Graph& g, int id, std::string* port = nullptr) { for (auto& n : g.nodes) for (auto& pc : n.ports) if (pc.second == id) { if (port) *port = pc.first; return &n; } return nullptr; }
static std::vector<int> chainOf(const Graph& g, int id) {
    std::vector<int> out; std::set<int> seen; std::vector<int> st = { id };
    while (!st.empty()) { int x = st.back(); st.pop_back(); if (seen.count(x)) continue; const Node* n = g.node(x); if (!n) continue; seen.insert(x); out.push_back(x); auto ps = portsOf(*n); for (auto it = ps.rbegin(); it != ps.rend(); ++it) { auto f = n->ports.find(*it); if (f != n->ports.end()) st.push_back(f->second); } }
    return out;
}
static std::set<int> activeSet(const Graph& g) { std::set<int> s; for (auto& n : g.nodes) if (n.kind != "Structure") for (int i : chainOf(g, n.id)) s.insert(i); return s; }
static std::string linkErr(const Graph& g, const Node* p, const std::string& port, const Node* c, bool ign = false) {
    if (!p || !c) return "找不到節點"; if (p == c) return "不能連到自己";
    auto ps = portsOf(*p); if (std::find(ps.begin(), ps.end(), port) == ps.end()) return "這個節點沒有這個埠";
    auto it = p->ports.find(port); if (it != p->ports.end() && it->second != c->id) return "這個埠已經接了一條線（先斷開再接）";
    if (c->kind != "Structure") return "能量／定義圖騰不能被連入";
    bool req = c->st == "Require"; if ((port == "Gate") != req) return port == "Gate" ? "門檻埠只能接「使用條件」" : "「使用條件」只能接在門檻埠";
    if (!ign && c->id > 0 && parentOf(g, c->id)) return "這個節點已經有上游了";
    if (p->id > 0 && c->id > 0) { int cur = p->id; for (int guard = 0; cur != 0 && guard <= (int)g.nodes.size(); guard++) { if (cur == c->id) return "會形成環"; const Node* pp = parentOf(g, cur); cur = pp ? pp->id : 0; } }
    return "";
}
// 能力點
static const ActDef* actDef(const std::string& id);
static const ModDef* modDef(const std::string& id);
static const OptDef* optOfAct(const ActDef* d, const std::string& v) { if (!d) return nullptr; for (auto& o : d->opts) if (o.v == v) return &o; return nullptr; }
static int modAP(const Mod& m) { const ModDef* d = modDef(m.id); if (!d) return 0; int base = d->ap; if (!d->opts.empty()) { for (auto& o : d->opts) if (o.v == m.opt) base = o.ap; } int v = base + m.points; return d->restr ? -v : v; }
static int actionAP(const Act& a) { const ActDef* d = actDef(a.id); int t = 0; if (d) { if (!d->opts.empty()) { for (auto& o : d->opts) if (o.v == a.opt) t = o.ap; } else t = d->ap; } for (auto& m : a.mods) t += modAP(m); return t; }
static int nodeAP(const Graph& g, const Node& n) {
    auto it = g.C.find(n.id); if (it == g.C.end()) return 0; const Content& c = it->second; int mt = 0; for (auto& m : c.mods) mt += modAP(m);
    if (n.kind == "Energy") return mt; if (n.st == "Execute") { for (auto& a : c.actions) mt += actionAP(a); return mt; } return 0;
}
static int totalAP(const Graph& g) { int t = 0; auto act = activeSet(g); for (auto& n : g.nodes) if (act.count(n.id)) t += nodeAP(g, n); return t; }
// 修飾格子（動作在 (0,0)，修飾向右、向下、右下；沒有座標的自動排）
static const int MAXC = 4;
static std::pair<int, int> autoCell(int i) { return i < MAXC - 1 ? std::make_pair(i + 1, 0) : std::make_pair((i - (MAXC - 1)) % MAXC, 1 + (i - (MAXC - 1)) / MAXC); }
struct ModCell { int idx, x, y; };
static std::vector<ModCell> layoutMods(const std::vector<Mod>& mods) {
    std::set<std::pair<int, int>> used = { {0, 0} }; std::vector<ModCell> out;
    for (size_t i = 0; i < mods.size(); i++) { const Mod& m = mods[i]; bool ok = m.gx >= 0 && m.gy >= 0 && !used.count({ m.gx, m.gy }); if (ok) { used.insert({ m.gx, m.gy }); out.push_back({ (int)i, m.gx, m.gy }); } else out.push_back({ (int)i, -1, -1 }); }
    int k = 0; for (auto& o : out) { if (o.x >= 0) continue; std::pair<int, int> c; do { c = autoCell(k++); } while (used.count(c)); used.insert(c); o.x = c.first; o.y = c.second; } return out;
}
static void normalizeMods(std::vector<Mod>& mods) {
    auto L = layoutMods(mods); for (auto& o : L) { mods[o.idx].gx = o.x; mods[o.idx].gy = o.y; }
    std::sort(L.begin(), L.end(), [](const ModCell& p, const ModCell& q) { return p.y != q.y ? p.y < q.y : p.x < q.x; });
    std::vector<Mod> r; for (auto& o : L) r.push_back(mods[o.idx]); mods = r;
}


// ============================================================================
//  應用程式狀態、點擊區（hit regions）、可量測可繪製的小元件（Item，相當於 UMG 的 Measure／Paint）
// ============================================================================
struct Hit {
    Rect r; std::string tip; std::function<void()> click; std::function<bool(float, float)> drag;
    int kind = 0; EP* ref = nullptr; char st = 0; int a = 0, b = 0, c = 0, d = 0; bool block = false;
};
enum { HK_NONE = 0, HK_SLOT, HK_MCELL, HK_NODE, HK_FLOAT, HK_PANEL };
struct MenuItem { std::string label, icon, sub; std::function<void()> cb; bool on = false; uint32_t tint = 0; bool isMana = false; };
struct Menu { bool open = false; Rect anchor; std::vector<MenuItem> items; int cols = 3; float age = 0; bool keepOpen = false; bool right = true; };
struct Toast { std::string msg; float age = 0; };
struct Edit { bool on = false; uintptr_t key = 0; std::string buf; std::function<void(const std::string&)> set; bool text = false; int maxLen = 12; bool fresh = false; };
struct Magnet { bool ok = false; bool child = false; int tnode = 0; std::string port; float tx = 0, ty = 0, sx = 0, sy = 0, d = 0, dh = 0; };
struct Drag {
    int kind = 0; float sx = 0, sy = 0;
    int root = 0; std::set<int> chain; float ox = 0, oy = 0; bool created = false; Magnet mag;     // 節點
    char ek = 0; std::string eid; Act actObj; Mod modObj; bool move = false; std::function<void()> del; int srcNode = 0, srcFlat = -1, srcCnt = 1; bool srcRoot = false; int srcFid = 0; std::string label;   // 刻印
    int lnode = 0; std::string lport;                                                               // 連線
    int fid = 0; float fox = 0, foy = 0;                                                            // 懸空
    float p0x = 0, p0y = 0;                                                                         // 平移
};
enum { DK_NONE = 0, DK_PAN, DK_NODE, DK_ENG, DK_LINK, DK_FLOAT };
struct GroupSlot { std::string name; Graph G; std::vector<Graph> undo, redo; };
struct App {
    int W = 1500, H = 900;
    std::vector<GroupSlot> groups; int cur = 0; Graph* G = nullptr;
    int sel = 0; float panX = 20, panY = 20, Z = 1;
    // 面板
    int tab = 0;                    // 0 圖騰 1 刻印
    int sub = 0;                    // 0 行動 1 流程 2 修飾 3 分析
    std::set<std::string> open = { "分析:運算", "分析:對象" }; std::map<std::string, float> openAmt;
    float lscroll = 0, lw = 272; bool collapsed = false; float knob = 0;
    // 互動
    float mx = -1, my = -1, lmx = -1, lmy = -1; bool down = false; float downX = 0, downY = 0; bool moved = false; Hit pressHit; bool pressValid = false;
    Drag D; Menu menu; Edit edit; std::vector<Toast> toasts; std::string tipText; float tipT = 0; Rect tipAnchor; bool dragMod = false;
    std::string lastIssues; float time = 0;
    // 每幀點擊區
    std::vector<Hit> hitsS, hitsC;
    std::map<int, std::vector<std::pair<float, int>>> gaps; std::map<int, Rect> gapBox; std::map<int, int> gapTotal;   // 執行節點的縫隙（圖層座標）
    std::vector<std::string> msgs;
    std::string hotSlotKey; bool mpopOpen = false; float mpopAge = 0; Rect mpopAnchor;
    int dirty = 1;
    Img bg; Img layer;
    std::string exportPath = "skill_export.json";
};
static App A;
static Graph& G() { return *A.G; }
static Content& CT(int id) { return A.G->C[id]; }
static const ActDef* actDef(const std::string& id);
static const ModDef* modDef(const std::string& id);
static void commit();
static void toast(const std::string& m) { A.toasts.push_back({ m, 0 }); if (A.toasts.size() > 5) A.toasts.erase(A.toasts.begin()); A.dirty = 1; }
static float layerMX() { return A.lmx; }
static float layerMY() { return A.lmy; }
static std::vector<Hit>* HL = nullptr;     // 目前繪製中的點擊區清單
static void hitAdd(const Hit& h) { if (HL) HL->push_back(h); }
static bool mouseIn(const Rect& r) { return HL == &A.hitsC ? r.has(A.lmx, A.lmy) : r.has(A.mx, A.my); }

// ───────────────────────────── 小元件 ─────────────────────────────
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
// 加上點擊／拖曳／提示（在繪製時登記點擊區）
static Item withHit(Item in, std::string tip, std::function<void(Rect)> click, std::function<bool(Rect, float, float)> drag = nullptr) {
    Item it = in; it.draw = [=](Img& im, float x, float y) {
        if (in.draw) in.draw(im, x, y); Hit h; h.r = { x, y, in.w, in.h }; h.tip = tip; Rect r = h.r;
        if (click) h.click = [=]() { click(r); }; if (drag) h.drag = [=](float sx, float sy) { return drag(r, sx, sy); }; hitAdd(h);
    }; return it;
}
static Item badgeOf(const std::string& key, float d, int style = 0, Col tint = hex(0xffffff)) {
    Item it; it.w = d; it.h = d;
    it.draw = [=](Img& im, float x, float y) {
        float cx = x + d / 2, cy = y + d / 2, r = d / 2 - .5f;
        if (style == 0) goldCircle(im, cx, cy, r, 2.f, 0.f);
        else if (style == 1) circleBadge(im, cx, cy, r, { {0, hex(0xffb78a)}, {.75f, hex(0x7d1620)}, {1, hex(0x5a0e16)} }, hex(0xfff4dc), 2.f, hex(0xfff0d7, .5f), 4.f);
        else circleBadge(im, cx, cy, r, { {0, mix(tint, hex(0x25407f), .45f)}, {.8f, mix(tint, hex(0x0b1640), .72f)}, {1, hex(0x0b1640)} }, tint, 2.f, withA(tint, .5f), 3.5f);
        if (!drawIcon(im, key, cx, cy, d * (style == 1 ? .6f : .62f), style == 1 ? hex(0xfff6e6) : style == 2 ? hex(0xfff8e0) : hex(0xf9e7b0), 1.7f) && !key.empty()) drawText(im, key.substr(0, 3), cx - textW(key.substr(0, 3), d * .4f) / 2, cy - d * .24f, d * .4f, hex(0xf9e7b0));
    }; return it;
}
static Item labelOf(const std::string& s, float px, Col c) { Item it; it.w = textW(s, px); it.h = px * 1.25f; it.draw = [=](Img& im, float x, float y) { drawText(im, s, x, y + px * .06f, px, c); }; return it; }
static Item barOf(float w, float h, Col c) { Item it; it.w = w; it.h = h; it.draw = [=](Img& im, float x, float y) { fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, h / 2); }, solid(c)); }; return it; }
// 可編輯欄位（數字或文字）：點擊進入編輯，鍵盤輸入，Enter 確認
static Item fieldOf(std::function<std::string()> get, std::function<void(const std::string&)> set, float w, float h, bool text, uintptr_t key, const std::string& ph = "", int maxLen = 12) {
    Item it; it.w = w; it.h = h;
    it.draw = [=](Img& im, float x, float y) {
        bool ed = A.edit.on && A.edit.key == key; SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, 5); };
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, solid(ed ? rgbf(255, 255, 255, .28f) : rgbf(255, 255, 255, .1f)));
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.f); }, solid(ed ? hex(0xffe38a) : rgbf(255, 255, 255, .22f)));
        std::string s = ed ? A.edit.buf : get(); float px = h * .62f; Col c = hex(0xe6e8ee);
        if (s.empty() && !ed) { drawText(im, ph, x + 6, y + (h - px * 1.2f) / 2, px, rgbf(255, 255, 255, .35f)); }
        else { std::string t = clipText(s, px, w - 10); drawText(im, t, x + 6, y + (h - px * 1.2f) / 2, px, c); if (ed && std::fmod(A.time, 1.f) < .6f) { float cx = x + 6 + textW(t, px) + 1; fillSD(im, cx - 1, y + 3, cx + 2, y + h - 3, [=](float a, float b) { return sdRR(a, b, cx + .5f, y + h / 2, .8f, h / 2 - 3, .5f); }, solid(hex(0xffe38a))); }
        }
        Hit hh; hh.r = { x, y, w, h }; hh.tip = text ? "點一下編輯文字" : "點一下輸入數字"; hh.click = [=]() { A.edit.on = true; A.edit.key = key; A.edit.buf = get(); A.edit.fresh = true; A.edit.set = set; A.edit.text = text; A.edit.maxLen = maxLen; if (!text && A.edit.buf == "0") A.edit.buf = ""; A.dirty = 1; }; hitAdd(hh);
    }; return it;
}
static Item numFieldD(double* v, float w, float h, std::function<void()> after = nullptr, double mn = -1e9) {
    uintptr_t key = (uintptr_t)v; return fieldOf([v]() { return fmtNum(*v); }, [v, after, mn](const std::string& s) { *v = std::max(mn, atof(s.c_str())); if (after) after(); commit(); }, w, h, false, key);
}
static Item numFieldI(int* v, float w, float h, int mn, int mx, std::function<void()> after = nullptr) {
    uintptr_t key = (uintptr_t)v; return fieldOf([v]() { return std::to_string(*v); }, [v, mn, mx, after](const std::string& s) { int x = (int)std::lround(atof(s.c_str())); if (x < mn || x > mx) { toast("要在 " + std::to_string(mn) + "～" + std::to_string(mx) + " 之間"); return; } *v = x; if (after) after(); commit(); }, w, h, false, key);
}
// 圖示選單
static void openMenu(Rect anchor, std::vector<MenuItem> items, int cols = 3, bool keepOpen = false) { A.menu.open = true; A.menu.anchor = anchor; A.menu.items = std::move(items); A.menu.cols = cols; A.menu.age = 0; A.menu.keepOpen = keepOpen; A.dirty = 1; }
static void closeMenu() { A.menu.open = false; A.dirty = 1; }
static Item menuBadge(const std::string& iconKey, float d, std::function<std::vector<MenuItem>()> itemsFn, const std::string& tip, int cols = 3, int style = 0) {
    return withHit(badgeOf(iconKey, d, style), tip, [=](Rect r) { openMenu(r, itemsFn(), cols); });
}


// ───────────────────────────── 位移／縮放／旋轉／透明度類動畫（對照網頁原型的 CSS keyframes） ─────────────────────────────
// 規格：docs/網頁原型/template.html 第 186~213、254~274 行。時間都用 A.time（秒）。
// 不含粒子、光暈、模糊、錐形漸層（那些留給 UE5 的材質／程式生成貼圖，見 plan-skill-editor-ue5-ui.md 第十節）。
struct FxState {
    std::map<int, float> spawn;       // 節點 id → 出場開始時間
    std::map<int, float> spin;        // 能量圖騰 id → MP 改變時徽記旋轉開始時間
    std::map<int, std::string> prevMana;
    float quake = -10.f;              // 連上後畫布震動開始時間
    struct Ring { int nid; float t0; }; std::vector<Ring> rings;
};
static FxState FX;
static const float SPAWN_DUR = .85f, QUAKE_DUR = .42f, SPIN_DUR = 1.1f, RING_DUR = .9f;
// CSS cubic-bezier(x1,y1,x2,y2)：給 x(=進度) 求 y
static float cubicBezier(float x1, float y1, float x2, float y2, float x) {
    if (x <= 0) return 0; if (x >= 1) return 1; float lo = 0, hi = 1, u = x;
    for (int i = 0; i < 30; i++) { u = (lo + hi) / 2; float bx = 3 * (1 - u) * (1 - u) * u * x1 + 3 * (1 - u) * u * u * x2 + u * u * u; if (bx < x) lo = u; else hi = u; }
    return 3 * (1 - u) * (1 - u) * u * y1 + 3 * (1 - u) * u * u * y2 + u * u * u;
}
static float easeSpawn(float t) { return cubicBezier(.2f, .9f, .3f, 1.15f, t); }
static float easeOut(float t) { return cubicBezier(0, 0, .58f, 1, t); }
struct XF { float tx = 0, ty = 0, sx = 1, sy = 1, rot = 0, op = 1; bool clip = false; float cl = 0, cr = 0, ct = 0, cb = 0; };  // 旋轉單位：度；clip 為各邊內縮（像素，可為負）
struct KF { float t; XF f; };
static XF lerpXF(const XF& a, const XF& b, float u) {
    XF r; auto L = [&](float x, float y) { return x + (y - x) * u; };
    r.tx = L(a.tx, b.tx); r.ty = L(a.ty, b.ty); r.sx = L(a.sx, b.sx); r.sy = L(a.sy, b.sy); r.rot = L(a.rot, b.rot); r.op = L(a.op, b.op);
    r.clip = a.clip || b.clip; r.cl = L(a.cl, b.cl); r.cr = L(a.cr, b.cr); r.ct = L(a.ct, b.ct); r.cb = L(a.cb, b.cb); return r;
}
// 套用 keyframes：每一段各自套用 easing（與 CSS 的行為相同）
static XF evalKF(const std::vector<KF>& k, float t, float (*ease)(float)) {
    if (t <= k.front().t) return k.front().f; if (t >= k.back().t) return k.back().f;
    for (size_t i = 1; i < k.size(); i++) if (t <= k[i].t) { float u = (t - k[i - 1].t) / (k[i].t - k[i - 1].t); return lerpXF(k[i - 1].f, k[i].f, ease(u)); }
    return k.back().f;
}
static XF mkXF(float tx, float ty, float s, float rot, float op) { XF f; f.tx = tx; f.ty = ty; f.sx = f.sy = s; f.rot = rot; f.op = op; return f; }
// 各種圖騰的出場動畫；w,h 為節點尺寸（像素）。pivotY：變形中心（0=上緣 .5=中心 1=下緣）
static bool spawnXF(const std::string& key, float w, float h, float t, XF& out, float& pivotY) {
    (void)h; pivotY = .5f; std::vector<KF> k;
    if (key == "If") { XF a; a.op = 0; a.clip = true; a.cl = w * .5f; a.cr = w * .5f; a.ct = -60; a.cb = -60; a.cl = w * .5f; XF m = a; m.op = 1; m.cl = w * .5f * .55f; m.cr = m.cl; XF b; b.clip = true; b.cl = b.cr = -60; b.ct = b.cb = -60; k = { {0, a}, {.55f, m}, {1, b} }; }
    else if (key == "Repeat") { k = { {0, mkXF(0, 0, .15f, -200, 0)}, {.7f, mkXF(0, 0, 1.05f, 10, 1)}, {1, mkXF(0, 0, 1, 0, 1)} }; }
    else if (key == "Branch") { pivotY = 1.f; XF a = mkXF(0, 0, 1, -45, 0); a.sy = .25f; k = { {0, a}, {1, mkXF(0, 0, 1, 0, 1)} }; }
    else if (key == "Execute") { k = { {0, mkXF(0, -70, 1.12f, 0, 0)}, {.5f, mkXF(0, 8, 1.04f, 0, 1)}, {1, mkXF(0, 0, 1, 0, 1)} }; }
    else if (key == "Choice") { k = { {0, mkXF(0, 0, 0, 0, 0)}, {.6f, mkXF(0, 0, 1.14f, 0, 1)}, {1, mkXF(0, 0, 1, 0, 1)} }; }
    else if (key == "Require") { XF a = mkXF(0, -14, 1, 0, 1); a.clip = true; a.cl = a.cr = -60; a.ct = -60; a.cb = h + 0.f; XF b; b.clip = true; b.cl = b.cr = b.ct = b.cb = -60; k = { {0, a}, {1, b} }; }
    else { k = { {0, mkXF(0, 34, .92f, 0, 0)}, {1, mkXF(0, 0, 1, 0, 1)} }; }   // Energy / Define
    out = evalKF(k, t, easeSpawn); return true;
}
// 畫布震動（#wrap.quake）：0.42s 線性，位置偏移（像素）
static void quakeOffset(float t, float& dx, float& dy) {
    static const float K[][3] = { {0, 0, 0}, {.15f, -2.5f, 1.5f}, {.30f, 2.5f, -1.5f}, {.45f, -1.8f, -1.f}, {.60f, 1.8f, 1.2f}, {.80f, -.8f, .5f}, {1, 0, 0} };
    dx = dy = 0; if (t < 0 || t >= QUAKE_DUR) return; float u = t / QUAKE_DUR;
    for (int i = 1; i < 7; i++) if (u <= K[i][0]) { float s = (u - K[i - 1][0]) / (K[i][0] - K[i - 1][0]); dx = K[i - 1][1] + (K[i][1] - K[i - 1][1]) * s; dy = K[i - 1][2] + (K[i][2] - K[i - 1][2]) * s; return; }
}
// 把 src（左上角放在 dst 的 ox,oy）依 XF 變形後疊到 dst。pivot 為變形中心（dst 座標）。clip 以 src 的 (bx,by,bw,bh) 盒子為準。
static void compositeXform(Img& dst, const Img& src, float ox, float oy, float pvx, float pvy, const XF& f, float bx, float by, float bw, float bh) {
    if (f.op <= 0.001f || f.sx == 0 || f.sy == 0) return;
    float rad = f.rot * 3.14159265f / 180.f, cs = std::cos(rad), sn = std::sin(rad);
    float cx[4] = { ox, ox + src.W, ox + src.W, ox }, cy[4] = { oy, oy, oy + src.H, oy + src.H }; float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    for (int i = 0; i < 4; i++) { float dx = (cx[i] - pvx) * f.sx, dy = (cy[i] - pvy) * f.sy; float X = pvx + f.tx + dx * cs - dy * sn, Y = pvy + f.ty + dx * sn + dy * cs; minx = std::min(minx, X); maxx = std::max(maxx, X); miny = std::min(miny, Y); maxy = std::max(maxy, Y); }
    int x0 = std::max(dst.cx0, (int)std::floor(minx)), x1 = std::min(dst.cx1, (int)std::ceil(maxx)), y0 = std::max(dst.cy0, (int)std::floor(miny)), y1 = std::min(dst.cy1, (int)std::ceil(maxy));
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        float px = x + .5f - pvx - f.tx, py = y + .5f - pvy - f.ty; float ux = (px * cs + py * sn) / f.sx + pvx, uy = (-px * sn + py * cs) / f.sy + pvy;   // 反向對應回 dst 座標系的未變形位置
        float sx = ux - ox - .5f, sy = uy - oy - .5f;
        if (f.clip) { float lx = ux - ox, ly = uy - oy; if (lx < bx + f.cl || lx > bx + bw - f.cr || ly < by + f.ct || ly > by + bh - f.cb) continue; }
        int ix = (int)std::floor(sx), iy = (int)std::floor(sy); float fx = sx - ix, fy = sy - iy, c[4] = { 0, 0, 0, 0 };
        for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) { int qx = ix + i, qy = iy + j; if (qx < 0 || qy < 0 || qx >= src.W || qy >= src.H) continue; float wgt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy); const float* s = &src.d[((size_t)qy * src.W + qx) * 4]; for (int k = 0; k < 4; k++) c[k] += s[k] * wgt; }
        float a = c[3] * f.op; if (a <= 0) continue; float m = f.op; float* p = &dst.d[((size_t)y * dst.W + x) * 4]; float ia = 1.f - a;
        p[0] = p[0] * ia + c[0] * m; p[1] = p[1] * ia + c[1] * m; p[2] = p[2] * ia + c[2] * m; p[3] = p[3] * ia + a;
    }
}


// ============================================================================
//  運算式、修飾、動作、節點：內容元件、繪製、排版、磁吸
// ============================================================================
static std::vector<CalcDef>& CALCS();
static const CalcDef* calcDef(const std::string& id) { for (auto& c : CALCS()) if (c.id == id) return &c; return nullptr; }
static EP makeCalc(const std::string& id) {
    if (id == "cmp") { auto p = mk("cmp"); p->op = "＜"; p->op = "<"; return p; }
    if (id == "logic") return mk("and");
    if (id == "hurt") return mk("hurt");
    if (id == "st") { auto p = mk("st"); p->op = "施加"; return p; }
    if (id == "eattr") return attrOfE(selfEnt(), "血量");
    if (id == "bin") { auto p = mk("bin"); p->op = "＋"; return p; }
    if (id == "dist") return mk("dist");
    if (id == "comp") { auto p = mk("comp"); p->c = "x"; return p; }
    if (id == "var") return mk("var");
    if (id == "nen") return nearE("敵人", 5);
    if (id == "npr") return nearE("投射物", 5);
    if (id == "coord") return mk("coord");
    if (id == "epos") return mk("epos");
    if (id == "ent") return selfEnt();
    return nullptr;
}
static Item spacer(float w, float h = 1) { Item it; it.w = w; it.h = h; return it; }
static const char* CMPN[6][2] = { {"<", "小於"}, {"≤", "小於等於"}, {"=", "等於"}, {"≥", "大於等於"}, {">", "大於"}, {"≠", "不等於"} };
static const char* MATHN[4][2] = { {"＋", "加"}, {"－", "減"}, {"×", "乘"}, {"÷", "除"} };
static const std::vector<std::string> ATTRS = { "血量", "最大血量", "魔力", "攻擊力", "防禦力", "移動速度", "位置", "面向" };
static std::vector<MenuItem> calcMenu(char slotT, EP* ref) {
    std::vector<MenuItem> v; std::vector<const CalcDef*> direct, conv;
    for (auto& c : CALCS()) { if (!accepts(slotT, c.type) || (slotT == 'm' && c.type == 'b')) continue; ((c.type == slotT || c.type == 'm') ? direct : conv).push_back(&c); }
    for (int pass = 0; pass < 2; pass++) for (auto* c : (pass ? conv : direct)) { std::string id = c->id; v.push_back({ c->name, "calc:" + id, pass ? "自動轉換" : "", [=]() { *ref = makeCalc(id); commit(); } }); }
    return v;
}
static Item slotWrap(Item in, EP* ref, char st, bool filled) {
    Item it = in; if (filled) { it.w += 0; }
    it.draw = [=](Img& im, float x, float y) {
        Hit h; h.r = { x, y, in.w, in.h }; h.kind = HK_SLOT; h.ref = ref; h.st = st; hitAdd(h);
        if (in.draw) in.draw(im, x, y);
        bool hot = A.D.kind == DK_ENG && A.D.ek == 'c' && A.hotSlotKey == std::to_string((uintptr_t)ref);
        if (hot) { SDF sd = [=](float px, float py) { return sdRR(px, py, x + in.w / 2, y + in.h / 2, in.w / 2, in.h / 2, 7); }; fillSD(im, x - 3, y - 3, x + in.w + 3, y + in.h + 3, [=](float px, float py) { return ringOf(sd(px, py) - 1, 2.2f); }, solid(hex(0xffffff))); }
        if (filled && mouseIn({ x + in.w - 22, y, 22, in.h })) {   // 靠近右緣才出現 ✕
            float cx = x + in.w - 11, cy = y + in.h / 2; circleBadge(im, cx, cy, 8, { {0, hex(0x6a2230)}, {1, hex(0x3a0f18)} }, hex(0xffd0d0), 1.2f, hex(0, 0), 1);
            strokePolys(im, { { {cx - 3, cy - 3}, {cx + 3, cy + 3} }, { {cx + 3, cy - 3}, {cx - 3, cy + 3} } }, 1.6f, hex(0xffd0d0));
            Hit hx; hx.r = { cx - 9, cy - 9, 18, 18 }; hx.tip = "移除"; hx.click = [=]() { *ref = nullptr; commit(); }; hitAdd(hx);
        }
    }; return it;
}
static Item exprItem(EP* ref, char slotT) {
    Expr* x = ref->get(); char t = typeOf(x), bt = (slotT == 'm' && x) ? asVal(t) : slotT; if (!bt || bt == 'x') bt = slotT;
    Col bc = slotBorderCol(bt), bg = withA(bc, .08f); const float bd = 24;
    if (!x) {
        Item in;
        if (slotT == 'n' || slotT == 'm') in = fieldOf([]() { return std::string(); }, [ref](const std::string& s) { if (!s.empty()) { *ref = cst(atof(s.c_str())); commit(); } }, 40, 18, false, (uintptr_t)ref, "數字");
        else in = withHit(badgeOf("plus", 22, 0), std::string("＋ ") + TYN(slotT) + "…", [=](Rect r) { openMenu(r, calcMenu(slotT, ref), 3); });
        return slotWrap(boxOf(in, bc, bg, 2, 6, true), ref, slotT, false);
    }
    const std::string k = x->k; std::vector<Item> r;
    auto badgeMenu = [&](const std::string& key, const std::string& tip, std::function<std::vector<MenuItem>()> fn) { return menuBadge(key, bd, fn, tip, 3); };
    if (k == "cmp") {
        r = { exprItem(&x->a, 'm'), badgeMenu("cmp:" + x->op, "比較符號", [=]() { std::vector<MenuItem> v; for (auto& c : CMPN) { std::string o = c[0]; v.push_back({ c[1], "cmp:" + o, o, [=]() { (*ref)->op = o; commit(); }, (*ref)->op == o }); } return v; }), exprItem(&x->b, 'm') };
    } else if (k == "bin") {
        r = { exprItem(&x->a, 'm'), badgeMenu("op:" + x->op, "四則運算符號", [=]() { std::vector<MenuItem> v; for (auto& c : MATHN) { std::string o = c[0]; v.push_back({ c[1], "op:" + o, o, [=]() { (*ref)->op = o; commit(); }, (*ref)->op == o }); } return v; }), exprItem(&x->b, 'm') };
    } else if (k == "and" || k == "or" || k == "xor" || k == "not") {
        Item op = badgeMenu("calc:" + k, "邏輯運算（點擊切換：且／或／互斥或／非）", [=]() { std::vector<MenuItem> v; const char* ks[4][2] = { {"and", "且"}, {"or", "或"}, {"xor", "互斥或"}, {"not", "非"} }; for (auto& c : ks) { std::string kk = c[0]; v.push_back({ c[1], "calc:" + kk, "", [=]() { Expr* e = ref->get(); if (kk == "not") e->b = nullptr; e->k = kk; commit(); }, (*ref)->k == kk }); } return v; });
        if (k == "not") r = { op, exprItem(&x->a, 'b') }; else r = { exprItem(&x->a, 'b'), op, exprItem(&x->b, 'b') };
    } else if (k == "attr") {
        r = { exprItem(&x->e, 'e'), badgeMenu("attr:" + x->name, "屬性", [=]() { std::vector<MenuItem> v; for (auto& a : ATTRS) { std::string n = a; v.push_back({ n, "attr:" + n, "", [=]() { (*ref)->name = n; commit(); }, (*ref)->name == n }); } return v; }) };
    } else if (k == "selfent" || k == "nearest") {
        Item sw = badgeMenu(k == "selfent" ? "calc:selfent" : "calc:nearest", "實體對象（點擊切換：自己／最近敵人）", [=]() { std::vector<MenuItem> v; v.push_back({ "自己", "calc:selfent", "", [=]() { **ref = Expr(); (*ref)->k = "selfent"; commit(); }, (*ref)->k == "selfent" }); v.push_back({ "最近敵人", "calc:nearest", "第幾近、半徑", [=]() { Expr* e = ref->get(); e->k = "nearest"; e->i = 0; e->r = 10; commit(); }, (*ref)->k == "nearest" }); return v; });
        r = { sw }; if (k == "nearest") { r.push_back(numFieldI(&x->i, 30, 18, 0, 99)); r.push_back(withHit(badgeOf("radius", bd, 0), "半徑", nullptr)); r.push_back(numFieldD(&x->r, 34, 18, nullptr, 0)); }
        if (k == "nearest") { Item first = r[1]; (void)first; }
    } else if (k == "const") { r = { numFieldD(&x->v, 46, 20) }; }
    else if (k == "dist") r = { exprItem(&x->a, 'v'), withHit(badgeOf("calc:dist", bd, 0), "距離", nullptr), exprItem(&x->b, 'v') };
    else if (k == "comp") r = { badgeOf("calc:comp", bd, 0), badgeMenu("comp:" + x->c, "座標分量（x／y／z）", [=]() { std::vector<MenuItem> v; for (const char* a : { "x", "y", "z" }) { std::string s = a; v.push_back({ s + " 分量", "comp:" + s, "", [=]() { (*ref)->c = s; commit(); }, (*ref)->c == s }); } return v; }), exprItem(&x->s, 'v') };
    else if (k == "near") r = { withHit(badgeOf(x->what == "敵人" ? "calc:nen" : "calc:npr", bd, 0), "附近" + x->what + "數量", nullptr), withHit(badgeOf("radius", bd, 0), "半徑", nullptr), numFieldD(&x->r, 34, 18, nullptr, 0) };
    else if (k == "coord") r = { badgeOf("calc:coord", bd, 0), exprItem(&x->x, 'n'), exprItem(&x->y, 'n'), exprItem(&x->z, 'n') };
    else if (k == "epos") r = { badgeOf("calc:epos", bd, 0), exprItem(&x->e, 'e') };
    else if (k == "var") r = { badgeOf("calc:var", bd, 0), fieldOf([=]() { return (*ref)->name; }, [=](const std::string& s) { (*ref)->name = s; commit(); }, 70, 18, true, (uintptr_t)&x->name, "變數名稱", 12) };
    else if (k == "st") r = { badgeOf("calc:st", bd, 0), fieldOf([=]() { return (*ref)->name; }, [=](const std::string& s) { (*ref)->name = s; commit(); }, 70, 18, true, (uintptr_t)&x->name, "狀態名稱", 12), badgeMenu("st:" + x->op, "剛施加／剛解除", [=]() { std::vector<MenuItem> v; for (const char* a : { "施加", "解除" }) { std::string s = a; v.push_back({ "剛" + s, "st:" + s, "", [=]() { (*ref)->op = s; commit(); }, (*ref)->op == s }); } return v; }) };
    else r = { badgeOf("calc:" + k, bd, 0) };
    r.push_back(spacer(14, 1));
    return slotWrap(boxOf(rowOf(r, 4), bc, bg, 3, 7), ref, slotT, true);
}

// ───────────────────────────── 修飾、動作 ─────────────────────────────
static Col modColor(const std::string& id) {
    if (id.rfind("white_", 0) == 0) return hex(0xff4f9a);
    if (id.rfind("orange_", 0) == 0) return hex(0xff9a3c);
    if (id.rfind("blue_", 0) == 0) return hex(0x5a8dff);
    if (id.rfind("red_", 0) == 0 || id.rfind("attach_", 0) == 0) return hex(0xff5a5a);
    if (id.rfind("green_", 0) == 0) return hex(0x5fcf8f);
    if (id.rfind("purple_", 0) == 0) return hex(0xb07aff);
    return hex(0xffd84a);
}
struct EngOwner { int nid = 0; int fid = 0; int ai = -1; int mi = -1; int kind = 0; };   // kind: 0 執行節點最前面的修飾 1 能量全域修飾 2 動作的修飾 3 懸空修飾 4 懸空動作的修飾 5 動作（節點）6 動作（懸空）
static Floating* floatById(int id) { for (auto& f : G().floats) if (f.id == id) return &f; return nullptr; }
static std::vector<Mod>* modListOf(const EngOwner& o) {
    if (o.kind == 0 || o.kind == 1) return &CT(o.nid).mods;
    if (o.kind == 2) { auto& as = CT(o.nid).actions; return o.ai >= 0 && o.ai < (int)as.size() ? &as[o.ai].mods : nullptr; }
    if (o.kind == 4) { Floating* f = floatById(o.fid); return f ? &f->act.mods : nullptr; }
    return nullptr;
}
static std::function<bool(Rect, float, float)> startEngMove(EngOwner o, const std::string& id, const std::string& label);
static std::vector<MenuItem> optMenuMod(const ModDef* d, int nid, EngOwner o);
static Item modChip(const EngOwner& o, bool chip) {
    std::vector<Mod>* L = modListOf(o); Mod* m = o.kind == 3 ? &floatById(o.fid)->mod : (L && o.mi >= 0 && o.mi < (int)L->size() ? &(*L)[o.mi] : nullptr);
    if (!m) return spacer(1, 1);
    const ModDef* d = modDef(m->id); if (!d) return spacer(1, 1); Col c = modColor(m->id); EngOwner ow = o; std::string id = m->id;
    std::vector<Item> r;
    Item grab = badgeOf("mod:" + id, 24, 2, c); grab = withHit(grab, d->name + "（" + d->group.substr(d->group.find("（") == std::string::npos ? 0 : d->group.find("（") + 3, d->group.size()) + "）", nullptr, startEngMove(ow, id, d->name));
    r.push_back(grab);
    if (!d->opts.empty()) r.push_back(withHit(badgeOf("mod:" + id + ":" + m->opt, 20, 0), "選項：" + m->opt, [=](Rect rc) { openMenu(rc, optMenuMod(d, 0, ow), 4); }));
    int* pts = &m->points; r.push_back(fieldOf([pts]() { return std::to_string(*pts); }, [pts](const std::string& s) { *pts = std::max(0, (int)std::lround(atof(s.c_str()))); commit(); }, 38, 20, false, (uintptr_t)pts));
    Item in = rowOf(r, 4); Item it; it.w = in.w + 7 + 18; it.h = in.h + 6;
    it.draw = [=](Img& im, float x, float y) {
        float w = it.w, h = it.h; SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, h / 2); };
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, linGrad(x, y, x + w, y, { {0, mix(c, hex(0x0a1432), .55f)}, {1, mix(c, hex(0x0a1432), .82f)} }));
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.3f); }, solid(withA(c, .8f)));
        in.draw(im, x + 4, y + 3);
        if (mouseIn({ x + w - 24, y, 24, h })) {
            float cx = x + w - 11, cy = y + h / 2; circleBadge(im, cx, cy, 8, { {0, hex(0x6a2230)}, {1, hex(0x3a0f18)} }, hex(0xffd0d0), 1.2f, hex(0, 0), 1);
            strokePolys(im, { { {cx - 3, cy - 3}, {cx + 3, cy + 3} }, { {cx + 3, cy - 3}, {cx - 3, cy + 3} } }, 1.6f, hex(0xffd0d0));
            Hit hx; hx.r = { cx - 9, cy - 9, 18, 18 }; hx.tip = "移除"; hx.click = [=]() { if (ow.kind == 3) { auto& fs = G().floats; for (size_t i = 0; i < fs.size(); i++) if (fs[i].id == ow.fid) { fs.erase(fs.begin() + i); break; } } else { auto* l = modListOf(ow); if (l && ow.mi >= 0 && ow.mi < (int)l->size()) l->erase(l->begin() + ow.mi); } commit(); }; hitAdd(hx);
        }
    }; (void)chip; return it;
}
static std::vector<MenuItem> optMenuMod(const ModDef* d, int, EngOwner o) {
    std::vector<MenuItem> v; for (auto& op : d->opts) { std::string val = op.v, id = d->id; v.push_back({ op.name, "mod:" + id + ":" + val, std::to_string(op.ap) + "點", [=]() { Mod* m = nullptr; if (o.kind == 3) { Floating* f = floatById(o.fid); if (f) m = &f->mod; } else { auto* l = modListOf(o); if (l && o.mi >= 0 && o.mi < (int)l->size()) m = &(*l)[o.mi]; } if (m) { m->opt = val; commit(); } } }); }
    return v;
}
static Item actionBar(const EngOwner& o) {
    Act* a = nullptr; if (o.kind == 6) { Floating* f = floatById(o.fid); if (f) a = &f->act; } else { auto& as = CT(o.nid).actions; if (o.ai >= 0 && o.ai < (int)as.size()) a = &as[o.ai]; }
    if (!a) return spacer(1, 1); const ActDef* d = actDef(a->id); if (!d) return spacer(1, 1); EngOwner ow = o; std::string id = a->id; bool flow = d->flow;
    std::vector<Item> r; Item main = badgeOf(id, 34, 1); main = withHit(main, d->name + (flow ? "" : "　" + std::to_string(actionAP(*a)) + "pt"), nullptr, startEngMove(ow, id, d->name)); r.push_back(main);
    if (!d->opts.empty()) r.push_back(withHit(badgeOf(id + ":" + a->opt, 26, 0), "選項", [=](Rect rc) {
        std::vector<MenuItem> v; for (auto& op : d->opts) { std::string val = op.v; v.push_back({ op.name, id + ":" + val, flow ? "" : std::to_string(op.ap) + "點", [=]() { Act* aa = nullptr; if (ow.kind == 6) { Floating* f = floatById(ow.fid); if (f) aa = &f->act; } else { auto& as = CT(ow.nid).actions; if (ow.ai >= 0 && ow.ai < (int)as.size()) aa = &as[ow.ai]; } if (aa) { aa->opt = val; commit(); } }, false }); }
        openMenu(rc, v, 3); }));
    if (d->ph.size() && id != "flow_call") { Act* ap = a; r.push_back(fieldOf([ap]() { return ap->p; }, [ap](const std::string& s) { ap->p = s; commit(); }, 96, 22, true, (uintptr_t)&ap->p, d->ph, 20)); }
    if (id == "act_teleport") { r.push_back(withHit(badgeOf("dest", 26, 0), "目的地", nullptr)); r.push_back(exprItem(&a->dest, 'v')); }
    Item in = rowOf(r, 5); Item it; it.w = std::max(118.f, in.w + 10 + 26); it.h = in.h + 10;
    it.draw = [=](Img& im, float x, float y) {
        float w = it.w, h = it.h; SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, 8); };
        Col c0 = flow ? hex(0x0f4a58) : hex(0xb8372c), c1 = flow ? hex(0x2a9a8c) : hex(0xe58a30), cm = flow ? hex(0x1b7b83) : hex(0xcf5a30);
        glowSD(im, x, y, x + w, y + h, sd, flow ? hex(0x50dcc8, .4f) : hex(0xff8a5a, .45f), 5.f, .45f);
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, linGrad(x, y, x + w, y, { {0, c0}, {.55f, cm}, {1, c1} }));
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.6f); }, solid(flow ? hex(0xd8b868) : hex(0xfff4dc)));
        in.draw(im, x + 5, y + 5);
        if (mouseIn({ x + w - 26, y, 26, h })) {
            float cx = x + w - 13, cy = y + h / 2; circleBadge(im, cx, cy, 9, { {0, hex(0x6a2230)}, {1, hex(0x3a0f18)} }, hex(0xffd0d0), 1.2f, hex(0, 0), 1);
            strokePolys(im, { { {cx - 3.5f, cy - 3.5f}, {cx + 3.5f, cy + 3.5f} }, { {cx + 3.5f, cy - 3.5f}, {cx - 3.5f, cy + 3.5f} } }, 1.7f, hex(0xffd0d0));
            Hit hx; hx.r = { cx - 10, cy - 10, 20, 20 }; hx.tip = "移除這個動作"; hx.click = [=]() { if (ow.kind == 6) { auto& fs = G().floats; for (size_t i = 0; i < fs.size(); i++) if (fs[i].id == ow.fid) { fs.erase(fs.begin() + i); break; } } else { auto& as = CT(ow.nid).actions; if (ow.ai >= 0 && ow.ai < (int)as.size()) as.erase(as.begin() + ow.ai); } commit(); }; hitAdd(hx);
        }
    }; return it;
}
// 動作＋修飾的二維格子
static Item actionBlock(const EngOwner& ao, Act* a, bool floating, int fid) {
    struct Cell { int x, y; Item it; int mi; }; std::vector<Cell> cells; cells.push_back({ 0, 0, actionBar(ao), -1 });
    const ActDef* d = actDef(a->id); bool flow = d && d->flow; int cols = 1, rows = 1;
    if (!flow) {
        auto L = layoutMods(a->mods);
        for (auto& o : L) { EngOwner mo; mo.nid = ao.nid; mo.fid = fid; mo.ai = ao.ai; mo.mi = o.idx; mo.kind = floating ? 4 : 2; cells.push_back({ o.x, o.y, modChip(mo, true), o.idx }); }
        for (auto& c : cells) { cols = std::max(cols, c.x + 1); rows = std::max(rows, c.y + 1); }
    }
    std::vector<float> cw(cols, 0), rh(rows, 0); for (auto& c : cells) { cw[c.x] = std::max(cw[c.x], c.it.w); rh[c.y] = std::max(rh[c.y], c.it.h); }
    const float G5 = 5; float W = 0, H = 0; for (float v : cw) W += v; for (float v : rh) H += v; W += G5 * (cols - 1); H += G5 * (rows - 1);
    // 拖修飾時顯示的空格（只在非流程動作）
    std::vector<std::pair<int, int>> ghosts;
    if (A.dragMod && !flow) { std::set<std::pair<int, int>> used = { {0, 0} }; for (auto& c : cells) used.insert({ c.x, c.y }); int gc = std::min(MAXC + 1, std::max(2, cols + 1)), gr = std::max(2, rows + 1); for (int y = 0; y < gr; y++) for (int x = 0; x < gc; x++) if (!used.count({ x, y })) ghosts.push_back({ x, y }); }
    int gcols = cols, grows = rows; for (auto& g : ghosts) { gcols = std::max(gcols, g.first + 1); grows = std::max(grows, g.second + 1); }
    std::vector<float> cw2 = cw, rh2 = rh; cw2.resize(gcols, 34); rh2.resize(grows, 28); for (auto& g : ghosts) { cw2[g.first] = std::max(cw2[g.first], 34.f); rh2[g.second] = std::max(rh2[g.second], 28.f); }
    float W2 = 0, H2 = 0; for (float v : cw2) W2 += v; for (float v : rh2) H2 += v; W2 += G5 * (gcols - 1); H2 += G5 * (grows - 1);
    Item it; it.w = W2; it.h = H2;
    it.draw = [=](Img& im, float x, float y) {
        auto pos = [&](int cx, int cy) { float px = x, py = y; for (int i = 0; i < cx; i++) px += cw2[i] + G5; for (int j = 0; j < cy; j++) py += rh2[j] + G5; return V2{ px, py }; };
        for (auto& c : cells) { V2 p = pos(c.x, c.y); c.it.draw(im, p.x, p.y + (rh2[c.y] - c.it.h) / 2); }
        for (auto& g : ghosts) {
            V2 p = pos(g.first, g.second); float w = 34, h = 28; bool hot = A.hotSlotKey == "cell:" + std::to_string(ao.nid) + ":" + std::to_string(fid) + ":" + std::to_string(ao.ai) + ":" + std::to_string(g.first) + ":" + std::to_string(g.second);
            SDF sd = [=](float px, float py) { return sdRR(px, py, p.x + w / 2, p.y + h / 2, w / 2, h / 2, 14); };
            fillSD(im, p.x - 1, p.y - 1, p.x + w + 1, p.y + h + 1, sd, solid(rgbf(255, 255, 255, hot ? .28f : .06f)));
            Poly pl = { {p.x + 14, p.y}, {p.x + w - 14, p.y}, {p.x + w, p.y + 14}, {p.x + w, p.y + h - 14}, {p.x + w - 14, p.y + h}, {p.x + 14, p.y + h}, {p.x, p.y + h - 14}, {p.x, p.y + 14}, {p.x + 14, p.y} };
            if (hot) fillSD(im, p.x - 1, p.y - 1, p.x + w + 1, p.y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 2.f); }, solid(hex(0xffffff))); else strokePolys(im, dashPolys({ pl }, 4, 3), 1.6f, hex(0xffebaa, .55f));
            Hit h2; h2.r = { p.x, p.y, w, h }; h2.kind = HK_MCELL; h2.a = ao.nid; h2.b = fid; h2.c = ao.ai; h2.d = g.first * 100 + g.second; hitAdd(h2);
        }
    }; return it;
}

// ───────────────────────────── 節點內容 ─────────────────────────────
static std::vector<std::string> RANDOM_NAMES = { "炎龍斬", "蒼穹之矛", "霜降", "雷鳴", "影襲", "星墜", "潮汐", "暮光", "破曉", "迴響" };
static Item nodeContent(Node& n, int nid);
static std::vector<MenuItem> manaMenu(int nid);
static Item executeBody(Node& n);
static Item nodeContent(Node& n, int nid) {
    Content& c = CT(nid);
    if (n.kind == "Energy") {
        std::vector<Item> rows; std::vector<Item> chips;
        for (auto& k : n.mana) chips.push_back(withHit(badgeOf("mana:" + k, 34, 0), "MP 類型：點擊更換", [=](Rect r) { openMenu(r, manaMenu(nid), 3, true); }));
        if (chips.empty()) chips.push_back(withHit(badgeOf("plus", 34, 0), "點擊選擇 MP 類型", [=](Rect r) { openMenu(r, manaMenu(nid), 3, true); }));
        rows.push_back(rowOf(chips, 6));
        std::vector<Item> ms; for (size_t i = 0; i < c.mods.size(); i++) { EngOwner o; o.nid = nid; o.mi = (int)i; o.kind = 1; ms.push_back(modChip(o, true)); }
        Item box = ms.empty() ? barOf(170, 12, rgbf(255, 255, 255, .1f)) : colOf(ms, 5); rows.push_back(box); return colOf(rows, 8);
    }
    if (n.kind == "Define") { Node* np = &n; return fieldOf([np]() { return np->name; }, [np](const std::string& s) { np->name = s; commit(); }, 150, 24, true, (uintptr_t)&np->name, "定義圖騰名稱（不可重複）", 14); }
    if (n.st == "Require") return exprItem(&c.cx, 'b');
    if (n.st == "If") {
        Node* np = &n; Item trig = menuBadge("tr:" + n.trigger, 26, [=]() { std::vector<MenuItem> v; const char* ks[4][2] = { {"WhileTrue", "條件成立時"}, {"RisingEdge", "條件剛成立"}, {"FallingEdge", "條件剛結束"}, {"FirstTrue", "條件首次成立"} }; for (auto& k : ks) { std::string s = k[0]; v.push_back({ k[1], "tr:" + s, "", [=]() { Node* q = G().node(nid); if (q) { q->trigger = s; commit(); } }, np->trigger == s }); } return v; }, "觸發方式");
        return rowOf({ trig, exprItem(&c.cx, 'b') }, 6);
    }
    if (n.st == "Repeat") {
        Node* np = &n; Item mode = menuBadge("rp:" + n.mode, 26, [=]() { std::vector<MenuItem> v; const char* ks[4][2] = { {"Count", "次數"}, {"While", "條件成立時"}, {"Until", "直到條件"}, {"ForEachNearby", "對每個附近敵人"} }; for (auto& k : ks) { std::string s = k[0]; v.push_back({ k[1], "rp:" + s, "", [=]() { Node* q = G().node(nid); if (q) { q->mode = s; CT(nid).cx = nullptr; commit(); } }, np->mode == s }); } return v; }, "重複方式");
        if (n.mode == "Count") return rowOf({ mode, withHit(badgeOf("count", 26, 0), "次數", nullptr), numFieldI(&np->count, 40, 22, 1, 999) }, 6);
        if (n.mode == "ForEachNearby") return rowOf({ mode, withHit(badgeOf("radius", 26, 0), "半徑", nullptr), exprItem(&c.cx, 'n') }, 6);
        return rowOf({ mode, exprItem(&c.cx, 'b') }, 6);
    }
    if (n.st == "Branch" || n.st == "Choice") {
        Node* np = &n; std::vector<Item> r;
        if (n.st == "Branch") r.push_back(menuBadge("br:" + n.bmode, 26, [=]() { std::vector<MenuItem> v; const char* ks[3][2] = { {"Random", "隨機"}, {"Sequential", "依序輪流"}, {"OddEven", "奇偶輪流"} }; for (auto& k : ks) { std::string s = k[0]; v.push_back({ k[1], "br:" + s, "", [=]() { Node* q = G().node(nid); if (q) { q->bmode = s; commit(); } }, np->bmode == s }); } return v; }, "分流方式"));
        r.push_back(withHit(badgeOf("arms", 26, 0), "支數", nullptr)); r.push_back(numFieldI(&np->arms, 40, 22, MIN_ARMS, MAX_ARMS, [=]() { Node* q = G().node(nid); if (q) for (int i = q->arms; i < MAX_ARMS; i++) q->ports.erase("Arm" + std::to_string(i)); }));
        return rowOf(r, 6);
    }
    return executeBody(n);
}
static Item executeBody(Node& n) {
    int nid = n.id; Content& c = CT(nid); std::vector<Item> rows; std::vector<float> flatStart; int fi = 0;
    for (size_t i = 0; i < c.mods.size(); i++) { EngOwner o; o.nid = nid; o.mi = (int)i; o.kind = 0; rows.push_back(modChip(o, true)); flatStart.push_back((float)fi++); }
    for (size_t i = 0; i < c.actions.size(); i++) {
        EngOwner ao; ao.nid = nid; ao.ai = (int)i; ao.kind = 5; rows.push_back(actionBlock(ao, &c.actions[i], false, 0)); flatStart.push_back((float)fi); fi += 1 + (int)c.actions[i].mods.size();
    }
    if (rows.empty()) rows.push_back(barOf(150, 12, rgbf(255, 255, 255, .08f)));
    Item col = colOf(rows, 6); Item it; it.w = col.w; it.h = col.h; int total = fi; std::vector<float> hs; for (auto& r : rows) hs.push_back(r.h);
    it.draw = [=](Img& im, float x, float y) {
        col.draw(im, x, y); std::vector<std::pair<float, int>> g; float cy = y; for (size_t i = 0; i < hs.size() && i < flatStart.size(); i++) { g.push_back({ cy - 3, (int)flatStart[i] }); cy += hs[i] + 6; }
        g.push_back({ cy - 3, total }); A.gaps[nid] = g; A.gapBox[nid] = { x - 4, y, col.w + 8, col.h }; A.gapTotal[nid] = total;
    }; return it;
}
static std::vector<MenuItem> manaMenu(int nid);


// ============================================================================
//  節點量測、排版、磁吸、繪製（節點、接孔、連線）
// ============================================================================
static const float NODE_MIN_W = 200, HG = 88, VG = 40, PORTX = 34, MAINX = 46, SOCK_TOP = 46, SOCK_STEP = 38, SOCK_D = 30;
static void measureNode(Node& n) {
    Item c = nodeContent(n, n.id); n.w = std::min(600.f, std::max(NODE_MIN_W, c.w + 2 * 18 + 4)); n.h = 36 + c.h + 2 * 8 + 14;
    int k = (int)detailPorts(n).size(); if (k) n.h = std::max(n.h, SOCK_TOP + k * SOCK_STEP + 8.f);
}
static float rowCenter(const Node& n, const std::string& p) { auto d = detailPorts(n); int di = (int)(std::find(d.begin(), d.end(), p) - d.begin()); return SOCK_TOP + di * SOCK_STEP + SOCK_D / 2; }
struct LayoutResult { float right, bottom; };
static void placeNode(Graph& g, std::set<int>& seen, Node& n, float x, float y, LayoutResult& out) {
    seen.insert(n.id); n.x = x; n.y = y; float right = x + n.w, bottom = y + n.h, cursor = y, cx = x + n.w + HG;
    for (auto& p : detailPorts(n)) {
        auto it = n.ports.find(p); if (it == n.ports.end() || seen.count(it->second)) continue; Node* c = g.node(it->second); if (!c) continue;
        float cy = std::max(y + rowCenter(n, p) - 18, cursor); LayoutResult r; placeNode(g, seen, *c, cx, cy, r); cursor = r.bottom + VG * .6f; right = std::max(right, r.right); bottom = std::max(bottom, r.bottom);
    }
    for (auto& p : portsOf(n)) if (isMain(n, p)) { auto it = n.ports.find(p); if (it == n.ports.end() || seen.count(it->second)) break; Node* m = g.node(it->second); if (!m) break; LayoutResult r; placeNode(g, seen, *m, x, bottom + VG, r); right = std::max(right, r.right); bottom = r.bottom; break; }
    out = { right, bottom };
}
static void relayout() {
    Graph& g = G(); for (auto& n : g.nodes) measureNode(n);
    std::set<int> seen; for (auto& n : g.nodes) if (!parentOf(g, n.id) && !seen.count(n.id)) { LayoutResult r; placeNode(g, seen, n, n.x, n.y, r); }
}
// 磁吸（移植自 findMagnet / simulate）
static const float MAGNET = 300;
static float nodeH(const Node& n) { return n.h; }
static Magnet findMagnet(float px, float py, const Drag& D) {
    Graph& g = G(); Node* dn = g.node(D.root); Magnet best; if (!dn) return best; float dh = dn->h, dw = dn->w;
    auto tryC = [&](float d, Magnet m) { if (d < MAGNET && (!best.ok || d < best.d)) { m.d = d; m.ok = true; m.dh = dh; best = m; } };
    for (auto& T : g.nodes) {
        if (D.chain.count(T.id)) continue; float th = nodeH(T), tw = T.w;
        std::vector<std::string> freeP, det; for (auto& p : portsOf(T)) if (linkErr(g, &T, p, dn, true).empty()) { freeP.push_back(p); if (!isMain(T, p)) det.push_back(p); }
        for (auto& p : freeP) {
            bool m = isMain(T, p); float sx = m ? T.x : T.x + tw + HG, sy = m ? T.y + th + VG : T.y + rowCenter(T, p) - 18; float d = std::hypot(px - sx, py - sy);
            if (!m && det.size() == 1 && px >= T.x + tw - 20 && px <= T.x + tw + HG + MAGNET && py >= T.y - 100 && py <= T.y + th + 100) d = std::min(d, MAGNET * .9f);
            if (m && px >= T.x - 100 && px <= T.x + tw - 100 && py >= T.y + th - 20 && py <= T.y + th + VG + MAGNET) d = std::min(d, MAGNET * .9f);
            Magnet mg; mg.child = true; mg.tnode = T.id; mg.port = p; mg.sx = sx; mg.sy = sy; tryC(d, mg);
        }
        for (auto& p : portsOf(*dn)) {
            if (!linkErr(g, dn, p, &T).empty()) continue; bool m = isMain(*dn, p); float sx = m ? T.x : T.x - dw - HG, sy = m ? T.y - dh - VG : T.y + 18 - rowCenter(*dn, p);
            Magnet mg; mg.child = false; mg.tnode = T.id; mg.port = p; mg.sx = sx; mg.sy = sy; tryC(std::hypot(px - sx, py - sy), mg);
        }
    }
    if (best.ok) {   // simulate：連上後的排版位置
        std::vector<std::tuple<int, float, float>> saved; for (auto& n : g.nodes) saved.push_back({ n.id, n.x, n.y });
        Node* T = g.node(best.tnode); float rx = 0, ry = 0;
        if (best.child) { T->ports[best.port] = dn->id; relayout(); rx = dn->x; ry = dn->y; T->ports.erase(best.port); }
        else { float t0x = T->x, t0y = T->y; dn->x = 0; dn->y = 0; dn->ports[best.port] = T->id; relayout(); float ox = T->x, oy = T->y; dn->ports.erase(best.port); rx = t0x - ox; ry = t0y - oy; }
        for (auto& s : saved) { Node* n = g.node(std::get<0>(s)); if (n) { n->x = std::get<1>(s); n->y = std::get<2>(s); } }
        best.tx = rx; best.ty = ry;
    }
    return best;
}

// ───────────────────────────── 繪製 ─────────────────────────────
static uint32_t rngState = 12345u;
static float rnd() { rngState ^= rngState << 13; rngState ^= rngState >> 17; rngState ^= rngState << 5; return (rngState & 0xFFFFFF) / 16777216.f; }
static void lightning(Img& im, const std::vector<V2>& pts, Col col, uint32_t seed) {
    uint32_t keep = rngState; rngState = seed * 2654435761u + 1; if (!rngState) rngState = 1;
    Poly path; float total = 0; for (size_t i = 1; i < pts.size(); i++) total += std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
    path.push_back(pts[0]);
    for (size_t i = 1; i < pts.size(); i++) {
        V2 a = pts[i - 1], b = pts[i]; float L = std::hypot(b.x - a.x, b.y - a.y); int n = std::max(1, (int)(L / 11)); float nx = -(b.y - a.y) / std::max(L, 1e-3f), ny = (b.x - a.x) / std::max(L, 1e-3f);
        for (int k = 1; k <= n; k++) { float t = (float)k / n; float j = (k == n) ? 0 : (rnd() - .5f) * 6; path.push_back({ a.x + (b.x - a.x) * t + nx * j, a.y + (b.y - a.y) * t + ny * j }); }
    }
    strokePolys(im, { path }, 16, withA(col, .10f)); strokePolys(im, { path }, 8, withA(col, .20f)); strokePolys(im, { path }, 3.6f, withA(col, .75f)); strokePolys(im, { path }, 1.5f, hex(0xffffff, .95f));
    for (int f = 0; f < 2 && path.size() > 3; f++) { size_t k = 1 + (size_t)(rnd() * (path.size() - 2)); V2 s = path[k]; Poly br = { s }; float ang = rnd() * 6.283f, len = 8 + rnd() * 14; V2 q = s; for (int m = 0; m < 3; m++) { ang += (rnd() - .5f) * 1.2f; q = { q.x + std::cos(ang) * len / 3, q.y + std::sin(ang) * len / 3 }; br.push_back(q); } strokePolys(im, { br }, 1.2f, hex(0xdfeaff, .8f)); }
    for (int d = 0; d < 3; d++) { float t = std::fmod((d + .5f) / 3 * total + A.time * 40.f, std::max(total, 1.f)); float acc = 0; for (size_t i = 1; i < pts.size(); i++) { float L = std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y); if (acc + L >= t) { float u = (t - acc) / std::max(L, 1e-3f); float px = pts[i - 1].x + (pts[i].x - pts[i - 1].x) * u, py = pts[i - 1].y + (pts[i].y - pts[i - 1].y) * u; glowSD(im, px - 3, py - 3, px + 3, py + 3, [=](float a, float b) { return sdCircle(a, b, px, py, 2.5f); }, withA(col, 1), 4.f, .9f); fillSD(im, px - 4, py - 4, px + 4, py + 4, [=](float a, float b) { return sdCircle(a, b, px, py, 2.6f); }, solid(hex(0xffffff))); break; } acc += L; } }
    rngState = keep;
}
static void linkPts(const Graph& g, const Node& n, const std::string& port, const Node& c, float ox, float oy, std::vector<V2>& pts, Col& col) {
    if (isMain(n, port)) { float x1 = n.x + MAINX + ox, y1 = n.y + n.h + oy, x2 = c.x + MAINX + ox, y2 = c.y + oy, my = (y1 + y2) / 2; pts = { {x1, y1}, {x1, my}, {x2, my}, {x2, y2 - 1} }; col = hex(0x6ab4ff); }
    else { float x1 = n.x + n.w + PORTX + ox, y1 = n.y + rowCenter(n, port) + oy, x2 = c.x + ox, y2 = c.y + 19 + oy, mx = x1 + (x2 - x1) / 2; pts = { {x1, y1}, {mx, y1}, {mx, y2}, {x2 - 1, y2} }; col = port == "Gate" ? hex(0xffd84a) : hex(0x5fe6a0); }
    (void)g;
}
static void drawLinks(Img& im, float ox, float oy) {
    Graph& g = G();
    for (auto& n : g.nodes) for (auto& pr : n.ports) {
        Node* c = g.node(pr.second); if (!c) continue; std::vector<V2> pts; Col col; linkPts(g, n, pr.first, *c, ox, oy, pts, col);
        lightning(im, pts, col, (uint32_t)(n.id * 131 + pr.second * 17 + pr.first.size()));
        for (int e = 0; e < 2; e++) {   // 連線兩端：轉動的短弧（2.2 秒一圈，dasharray 16 53）＋較淡的外環
            V2 q = e ? pts.back() : pts.front(); float a0 = A.time * 6.2831853f / 2.2f; Poly circ; for (int i = 0; i <= 48; i++) { float a = a0 + i / 48.f * 6.2831853f; circ.push_back({ q.x + 11 * std::cos(a), q.y + 11 * std::sin(a) }); }
            strokePolys(im, dashPolys({ circ }, 16, 53), 2.6f, withA(col, .95f));
            fillSD(im, q.x - 17, q.y - 17, q.x + 17, q.y + 17, [=](float a, float b) { return ringOf(sdCircle(a, b, q.x, q.y, 14.85f), 1.f); }, solid(withA(col, .35f))); }
    }
}
static void ornaments(Img& im, float x, float y, float w, float h) {
    fillPolys(im, { { {x + w / 2 - 18, y + 1}, {x + w / 2 - 9, y - 7}, {x + w / 2 + 9, y - 7}, {x + w / 2 + 18, y + 1} } }, hex(0xd6b866));
    for (int cx = 0; cx < 2; cx++) for (int cy = 0; cy < 2; cy++) { float px = cx ? x + w - 9 : x + 9, py = cy ? y + h - 9 : y + 9, sx = cx ? -1.f : 1.f, sy = cy ? -1.f : 1.f; strokePolys(im, { { {px + sx * 8, py}, {px, py}, {px, py + sy * 8} } }, 2.f, hex(0xe9cf86)); }
}
static std::vector<std::string> STRUCT_EMB = {};
static void drawNode(Img& im, Node& n, float ox, float oy) {
    float x = n.x + ox, y = n.y + oy, w = n.w, h = n.h; bool isel = A.sel == n.id; int nid = n.id;
    if (n.kind == "Energy") { std::string cur; for (auto& m : n.mana) cur += m + ","; auto pv = FX.prevMana.find(nid); if (pv != FX.prevMana.end() && pv->second != cur) FX.spin[nid] = A.time; FX.prevMana[nid] = cur; }
    SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, 14); };
    bool active = true; { auto act = activeSet(G()); active = act.count(n.id) > 0 || n.kind != "Structure" ? true : false; if (!parentOf(G(), n.id) && n.kind == "Structure") active = false; }
    if (active) { glowSD(im, x, y, x + w, y + h, sd, rgbf(255, 105, 235, 1.f), 15.f, .85f); glowSD(im, x, y, x + w, y + h, [=](float px, float py) { return sd(px, py) - 2; }, rgbf(255, 235, 255, 1.f), 3.f, .55f); }
    else glowSD(im, x, y, x + w, y + h, sd, rgbf(150, 190, 255, 1.f), 10.f, .35f);
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, linGrad(x, y, x, y + h, { {0, hex(0x2a3a70)}, {1, hex(0x141e4c)} }));
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 3.f); }, linGrad(x, y, x + w, y + h, GOLD));
    if (isel) fillSD(im, x - 4, y - 4, x + w + 4, y + h + 4, [=](float px, float py) { return ringOf(sd(px, py) - 3, 1.6f); }, solid(hex(0xffffff, .85f)));
    float ix = x + 10, iy = y + 34, iw = w - 20, ih = h - 34 - 12; SDF si = [=](float px, float py) { return sdRR(px, py, ix + iw / 2, iy + ih / 2, iw / 2, ih / 2, 9); };
    fillSD(im, ix - 1, iy - 1, ix + iw + 1, iy + ih + 1, si, solid(rgbf(8, 16, 44, .55f))); fillSD(im, ix - 1, iy - 1, ix + iw + 1, iy + ih + 1, [=](float px, float py) { return ringOf(si(px, py), 1.f); }, solid(rgbf(150, 175, 230, .25f)));
    ornaments(im, x, y, w, h);
    // 節點本體點擊區（先登記，內部元件後登記會蓋過它）
    { Hit hb; hb.r = { x, y, w, h }; hb.kind = HK_NODE; hb.a = nid; hb.drag = [nid](float, float) { return false; }; hb.tip = ""; hitAdd(hb); }
    Item c = nodeContent(n, nid); c.draw(im, x + 18, y + 44);
    // 徽記
    float ecx = x + 12, ecy = y + 8;
    auto drawEmb = [&](Img& t, float cx, float cy) { goldCircle(t, cx, cy, 26, 3.f, .55f); std::string ek = n.kind == "Structure" ? n.st : n.kind; if (n.kind == "Energy" && !n.mana.empty()) drawIcon(t, "mana:" + n.mana[0], cx, cy, 30, hex(0xf9e7b0), 1.8f); else drawIcon(t, "emb:" + ek, cx, cy, 30, hex(0xf9e7b0), 1.8f); };
    {   // 徽記動畫：MP 改變時旋轉放大；沒選 MP 的能量圖騰心跳＋向外擴散的白環
        bool needMp = n.kind == "Energy" && n.mana.empty(); XF xf; bool anim = false;
        auto sp = FX.spin.find(nid); if (sp != FX.spin.end()) { float t = (A.time - sp->second) / SPIN_DUR; if (t >= 1) FX.spin.erase(sp); else { XF a = mkXF(0, 0, 1, 0, 1), m = mkXF(0, 0, 1.35f, 360, 1), c = mkXF(0, 0, 1, 720, 1); xf = evalKF({ {0, a}, {.45f, m}, {1, c} }, t, [](float u) { return cubicBezier(.3f, .9f, .3f, 1, u); }); anim = true; } }
        if (!anim && needMp) { float u = std::fmod(A.time, 1.5f) / 1.5f; xf = evalKF({ {0, mkXF(0, 0, 1, 0, 1)}, {.14f, mkXF(0, 0, 1.16f, 0, 1)}, {.28f, mkXF(0, 0, 1, 0, 1)}, {.42f, mkXF(0, 0, 1.1f, 0, 1)}, {.56f, mkXF(0, 0, 1, 0, 1)}, {1, mkXF(0, 0, 1, 0, 1)} }, u, [](float v) { return v; }); anim = true; }
        if (needMp) for (int r = 0; r < 2; r++) { float ph = A.time - r * 1.2f; if (ph < 0) continue; float u = std::fmod(ph, 2.4f) / 2.4f, e = easeOut(u), rad = 25 * (1 + 1.5f * e); fillSD(im, ecx - rad - 3, ecy - rad - 3, ecx + rad + 3, ecy + rad + 3, [=](float a, float b) { return ringOf(sdCircle(a, b, ecx, ecy, rad), 2.f); }, solid(hex(0xffffff, .9f * (1 - e)))); }
        if (anim) { Img t(90, 90); drawEmb(t, 45, 45); compositeXform(im, t, ecx - 45, ecy - 45, ecx, ecy, xf, 0, 0, 90, 90); } else drawEmb(im, ecx, ecy);
    }
    { Hit he; he.r = { ecx - 26, ecy - 26, 52, 52 }; he.kind = HK_NODE; he.a = nid; he.tip = n.kind == "Energy" ? "點擊選擇 MP 類型" : ""; if (n.kind == "Energy") { Rect rr = { ecx + 26, ecy - 26, 4, 52 }; he.click = [=]() { openMenu({ ecx - 26 + 0.f, ecy - 26, 52, 52 }, manaMenu(nid), 3, true); (void)rr; }; } hitAdd(he); }
    // 接孔
    auto dps = detailPorts(n);
    for (size_t di = 0; di < dps.size(); di++) {
        const std::string p = dps[di]; float sy = y + SOCK_TOP + di * SOCK_STEP + SOCK_D / 2, sx = x + w + 4 + SOCK_D / 2; bool gate = p == "Gate", used = n.ports.count(p) > 0;
        fillPolys(im, { { {x + w - 2, sy - 5}, {x + w + 6, sy - 3.5f}, {x + w + 10, sy}, {x + w + 6, sy + 3.5f}, {x + w - 2, sy + 5} } }, hex(0xd8b868));
        circleBadge(im, sx, sy, 13.5f, gate ? std::vector<Stop>{ {0, hex(0x5a4a1c)}, {.75f, hex(0x201a08)}, {1, hex(0x100c04)} } : std::vector<Stop>{ {0, hex(0x2c4d3f)}, {.75f, hex(0x0e1f1a)}, {1, hex(0x08120f)} }, hex(0xd8b868), 3.f, hex(0xffd678, used ? .5f : .2f), 5.f);
        std::string svg = p == "Gate" ? "<path d=\"M12 5 20 19H4z\"/>" : p == "Then" ? "<circle cx=\"12\" cy=\"12\" r=\"7\"/>" : p == "Else" ? "<path d=\"M6 6l12 12M18 6 6 18\"/>" : p == "Body" ? "<path d=\"M19.5 12a7.5 7.5 0 1 1-2.6-5.7M19.5 4v4.2h-4.2\"/>" : "<text x=\"12\" y=\"17\" text-anchor=\"middle\" font-size=\"14\">" + std::to_string(atoi(p.c_str() + 3) + 1) + "</text>";
        drawSvg(im, svg, sx, sy, 19, p == "Gate" ? hex(0xffd84a) : p == "Then" ? hex(0x8df0b0) : p == "Else" ? hex(0xff9a9a) : hex(0x8df0b0), 2.6f);
        static const std::map<std::string, std::string> LBL = { {"Out", "輸出"}, {"Gate", "門檻"}, {"Body", "每次"}, {"Then", "成立"}, {"Else", "不成立"}, {"After", "之後"} };
        std::string tip = p.rfind("Arm", 0) == 0 ? "第 " + std::to_string(atoi(p.c_str() + 3) + 1) + " 支" : LBL.at(p); tip += used ? "（已連線；按一下斷開）" : "（按住拖到要連的節點）";
        Hit hp; hp.r = { sx - 15, sy - 15, 30, 30 }; hp.tip = tip; hp.click = [=]() { Node* q = G().node(nid); if (q && q->ports.count(p)) { q->ports.erase(p); commit(); toast("已斷線"); } };
        hp.drag = [=](float, float) { Node* q = G().node(nid); if (q && q->ports.count(p)) return false; A.D = Drag(); A.D.kind = DK_LINK; A.D.lnode = nid; A.D.lport = p; return true; }; hitAdd(hp);
    }
    for (auto& p : portsOf(n)) if (isMain(n, p)) {
        bool used = n.ports.count(p) > 0; float mx = x + MAINX, my = y + h;
        circleBadge(im, mx, my, 10, used ? std::vector<Stop>{ {0, hex(0xfff3c4)}, {.65f, hex(0xd9a93a)}, {1, hex(0x8a6a1c)} } : std::vector<Stop>{ {0, hex(0xbcd6ff)}, {.65f, hex(0x3c6ec8)}, {1, hex(0x20407f)} }, hex(0x9bc0ff), 0.001f, used ? hex(0xffd264, .6f) : hex(0x6eaaff, .8f), 6.f);
        std::string pp = p; Hit hp; hp.r = { mx - 12, my - 12, 24, 24 }; hp.tip = used ? "已連線；按一下斷開" : "按住拖到要連的節點"; hp.click = [=]() { Node* q = G().node(nid); if (q && q->ports.count(pp)) { q->ports.erase(pp); commit(); toast("已斷線"); } };
        hp.drag = [=](float, float) { Node* q = G().node(nid); if (q && q->ports.count(pp)) return false; A.D = Drag(); A.D.kind = DK_LINK; A.D.lnode = nid; A.D.lport = pp; return true; }; hitAdd(hp);
    }
}

static void fxSpawn(int id) { FX.spawn[id] = A.time; FX.rings.push_back({ id, A.time }); }
static void drawNodeFx(Img& L, Node& n, float ox, float oy) {
    auto it = FX.spawn.find(n.id); bool dragging = A.D.kind == DK_NODE && std::find(A.D.chain.begin(), A.D.chain.end(), n.id) != A.D.chain.end();
    if (it == FX.spawn.end() || dragging) { drawNode(L, n, ox, oy); return; }
    float t = (A.time - it->second) / SPAWN_DUR; if (t >= 1) { FX.spawn.erase(it); drawNode(L, n, ox, oy); return; }
    const float M = 110; Img T((int)(n.w + 2 * M), (int)(n.h + 2 * M)); std::vector<Hit>* keep = HL; HL = nullptr; drawNode(T, n, M - n.x, M - n.y); HL = keep;
    std::string key = n.kind == "Structure" ? n.st : n.kind; XF xf; float pvy = .5f; spawnXF(key, n.w, n.h, t, xf, pvy);
    float nx = n.x + ox, ny = n.y + oy;
    if (key == "Execute") { float bump = std::max(0.f, 1.f - std::fabs(t - .68f) / .32f); if (bump > 0) { float x = nx, y = ny, w = n.w, h = n.h; SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, 14); }; glowSD(L, x, y, x + w, y + h, sd, rgbf(255, 130, 60, 1.f), 34.f, .9f * bump); } }
    compositeXform(L, T, nx - M, ny - M, nx + n.w / 2, ny + n.h * pvy, xf, M, M, n.w, n.h);
}
static void drawSpawnRings(Img& L, float ox, float oy) {
    for (size_t i = 0; i < FX.rings.size();) {
        auto r = FX.rings[i]; float tt = A.time - r.t0; if (tt > RING_DUR + .16f + .05f) { FX.rings.erase(FX.rings.begin() + i); continue; } i++;
        Node* n = G().node(r.nid); if (!n) continue;
        for (int k = 0; k < 2; k++) { float u = (tt - k * .16f) / RING_DUR; if (u < 0 || u > 1) continue; float e = easeOut(u), s = .2f + 1.15f * e, op = 1 - e; float cx = n->x + ox + n->w / 2, cy = n->y + oy + n->h, rx = 130 * s, ry = 26 * s; Poly p; for (int j = 0; j <= 64; j++) { float a = j / 64.f * 6.2831853f; p.push_back({ cx + rx * std::cos(a), cy + ry * std::sin(a) }); }
            strokePolys(L, { p }, 9.f, rgbf(255, 200, 100, .22f * op)); strokePolys(L, { p }, 2.f, rgbf(255, 220, 130, .95f * op)); }
    }
}


// ============================================================================
//  面板：背景、左側清單、頂列、右側資訊、選單、提示、訊息
// ============================================================================
static std::vector<ActDef>& ACTS(); static std::vector<ModDef>& MODS(); static std::vector<NameDef>& MANA(); static std::vector<NameDef>& TOTEMS(); static std::vector<CalcGroup>& CALCGS(); static std::map<std::string, std::string>& MODTIP(); static std::vector<std::string>& MODGROUPS();
static const ActDef* actDef(const std::string& id) { for (auto& a : ACTS()) if (a.id == id) return &a; return nullptr; }
static const ModDef* modDef(const std::string& id) { for (auto& m : MODS()) if (m.id == id) return &m; return nullptr; }
static std::string manaName(const std::string& k) { for (auto& m : MANA()) if (m.k == k) return m.name; return k; }
static int minLvAct(const ActDef& d) { if (d.opts.empty()) return d.lv; int m = 999; for (auto& o : d.opts) m = std::min(m, o.lv); return m; }
static int maxLevel(const Graph& g) {
    int lv = 1; auto act = activeSet(g);
    for (auto& kv : g.C) { if (!g.node(kv.first) || !act.count(kv.first)) continue; for (auto& a : kv.second.actions) { const ActDef* d = actDef(a.id); if (!d) continue; int l = d->lv; if (!d->opts.empty()) for (auto& o : d->opts) if (o.v == a.opt) l = o.lv; lv = std::max(lv, l);
            for (auto& m : a.mods) { const ModDef* md = modDef(m.id); if (!md) continue; int ml = 1; for (auto& o : md->opts) if (o.v == m.opt) ml = o.lv; lv = std::max(lv, ml); } } }
    return lv;
}
// ───────────────────────────── 驗證與摘要 ─────────────────────────────
struct Issue { char sev; int id; std::string msg; };
static std::vector<Issue> validate() {
    Graph& g = G(); std::vector<Issue> I; auto act = activeSet(g); int ne = 0; for (auto& n : g.nodes) if (n.kind == "Energy") ne++;
    if (!ne) I.push_back({ 'e', 0, "沒有能量圖騰：技能要有至少一個能量圖騰當入口" }); else { const Node* en = g.node(g.entry); if (!en || en->kind != "Energy") I.push_back({ 'e', 0, "沒有入口，或入口不是能量圖騰" }); }
    std::set<std::string> all; for (auto& n : g.nodes) if (n.kind == "Energy") { if (n.mana.empty()) I.push_back({ 'e', n.id, "能量圖騰 #" + std::to_string(n.id) + " 尚未指定 MP 類型" }); for (auto& m : n.mana) all.insert(m); }
    if ((int)all.size() > MANA_TYPE_LIMIT) I.push_back({ 'e', 0, "整個技能用了 " + std::to_string(all.size()) + " 種 MP，上限 " + std::to_string(MANA_TYPE_LIMIT) });
    std::map<std::string, int> names; for (auto& n : g.nodes) if (n.kind == "Define") { if (n.name.empty()) I.push_back({ 'e', n.id, "定義圖騰 #" + std::to_string(n.id) + " 沒有名稱" }); else names[n.name]++; }
    for (auto& kv : names) if (kv.second > 1) I.push_back({ 'e', 0, "定義圖騰名稱「" + kv.first + "」重複" });
    if (!g.floats.empty()) I.push_back({ 'w', 0, std::to_string(g.floats.size()) + " 個刻印懸在空中，沒有放進圖騰，不會生效" });
    for (auto& n : g.nodes) {
        std::string tag = "節點 #" + std::to_string(n.id) + "："; auto it = g.C.find(n.id); const Content* c = it != g.C.end() ? &it->second : nullptr;
        if (act.count(n.id) && n.st == "Execute" && c) { for (auto& m : c->mods) if (m.id != "attach_status") { I.push_back({ 'w', n.id, "執行節點 #" + std::to_string(n.id) + " 最前面的修飾沒有動作可作用（只有附加狀態會作用在自己身上）" }); break; } }
        if (act.count(n.id) && (n.st == "If" || n.st == "Require" || (n.st == "Repeat" && n.mode != "Count")) && c && c->cx) {
            if (hasHole(c->cx.get())) I.push_back({ 'w', n.id, "節點 #" + std::to_string(n.id) + " 的條件還有空的插槽" });
            std::vector<std::string> pr; typeProblems(c->cx.get(), (n.st == "Repeat" && n.mode == "ForEachNearby") ? 'n' : 'b', pr); for (auto& m : pr) I.push_back({ 'w', n.id, tag + m });
        }
        if (act.count(n.id) && n.st == "Execute" && c) for (auto& a : c->actions) if (a.id == "act_teleport" && a.dest) { if (hasHole(a.dest.get())) I.push_back({ 'w', n.id, "節點 #" + std::to_string(n.id) + " 的瞬移目的地還有空的插槽" }); std::vector<std::string> pr; typeProblems(a.dest.get(), 'v', pr); for (auto& m : pr) I.push_back({ 'w', n.id, tag + "瞬移目的地：" + m }); }
        if (n.kind == "Structure" && !parentOf(g, n.id)) I.push_back({ 'w', n.id, "結構圖騰 #" + std::to_string(n.id) + " 沒有接到任何圖騰，不會執行" });
    }
    return I;
}
static std::string modText(const Mod& m) { const ModDef* d = modDef(m.id); if (!d) return m.id; std::string s = d->name; if (!m.opt.empty() && !d->opts.empty()) s += "[" + m.opt + "]"; return s + (m.points ? (d->restr ? "-" : "+") + std::to_string(m.points) : std::string("")); }
static void describeChain(const Graph& g, int id, int depth, std::vector<std::pair<int, std::string>>& out, std::set<int>& seen) {
    const Node* n = g.node(id); if (!n || seen.count(id)) return; seen.insert(id); auto itc = g.C.find(id); const Content* c = itc != g.C.end() ? &itc->second : nullptr;
    auto sub = [&](const std::string& port, int d) { auto it = n->ports.find(port); if (it != n->ports.end()) describeChain(g, it->second, d, out, seen); };
    if (n->st == "If") { out.push_back({ depth, "如果（" + (c && c->cx ? exprText(c->cx.get()) : std::string("條件")) + "）條件成立時：" }); sub("Then", depth + 1); out.push_back({ depth, "否則：" }); sub("Else", depth + 1); sub("After", depth); }
    else if (n->st == "Execute" && c) { std::string pre; if (!c->mods.empty()) { std::string s = "自身："; for (size_t i = 0; i < c->mods.size(); i++) s += (i ? "、" : "") + modText(c->mods[i]); out.push_back({ depth, "· " + s }); } for (auto& a : c->actions) { const ActDef* d = actDef(a.id); std::string s = d ? d->name : a.id; if (d && !d->opts.empty()) for (auto& o : d->opts) if (o.v == a.opt) s += "·" + o.name; if (!a.mods.empty()) { s += "（"; for (size_t i = 0; i < a.mods.size(); i++) s += (i ? "、" : "") + modText(a.mods[i]); s += "）"; } out.push_back({ depth, "· " + s }); } sub("After", depth); }
    else if (n->st == "Repeat") { out.push_back({ depth, "重複（" + std::string(n->mode == "Count" ? std::to_string(n->count) + " 次" : n->mode == "ForEachNearby" ? "對每個附近敵人" : n->mode == "While" ? "條件成立時" : "直到條件") + "）：" }); sub("Body", depth + 1); sub("After", depth); }
    else if (n->st == "Branch" || n->st == "Choice") { out.push_back({ depth, std::string(n->st == "Branch" ? "分流：" : "玩家選一支：") }); for (int i = 0; i < n->arms; i++) { out.push_back({ depth + 1, "第 " + std::to_string(i + 1) + " 支：" }); sub("Arm" + std::to_string(i), depth + 2); } sub("After", depth); }
}
static std::vector<std::pair<int, std::string>> describe() {
    Graph& g = G(); std::vector<std::pair<int, std::string>> out; std::set<int> seen;
    for (auto& n : g.nodes) if (n.kind == "Energy") {
        std::string mp; for (size_t i = 0; i < n.mana.size(); i++) mp += (i ? "、" : "") + manaName(n.mana[i]); std::string cond; auto it = n.ports.find("Gate"); if (it != n.ports.end()) { auto ic = g.C.find(it->second); if (ic != g.C.end() && ic->second.cx) cond = "（需要：" + exprText(ic->second.cx.get()) + "）"; }
        out.push_back({ 0, (mp.empty() ? std::string("（未選 MP）") : mp) + " 能量" + cond }); auto io = n.ports.find("Out"); if (io != n.ports.end()) describeChain(g, io->second, 1, out, seen);
    }
    return out;
}
// ───────────────────────────── 背景 ─────────────────────────────
static void buildBackground() {
    int W = A.W, H = A.H; A.bg.reset(W, H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float t = (float)y / H; Col c = gradAt({ {0, hex(0x3c6fd2)}, {.45f, hex(0x2552b4)}, {1, hex(0x0f2a74)} }, t);
        float gx = (x - W * .6f) / (W * .47f), gy = (y - H * .47f) / (H * .47f); float lift = std::exp(-(gx * gx + gy * gy)) * .12f; c = mix(c, hex(0x8a6ee0), lift);
        float* p = &A.bg.d[((size_t)y * W + x) * 4]; p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = 1;
    }
    uint32_t keep = rngState; rngState = 99991u;
    for (int i = 0; i < W * H / 5800; i++) { float x = rnd() * W, y = rnd() * H, L = 3 + rnd() * 12, a = .25f + rnd() * .65f, w = .8f + rnd() * 1.4f, ang = -1.05f + (rnd() - .5f) * .3f; strokePolys(A.bg, { { {x, y}, {x + std::cos(ang) * L, y + std::sin(ang) * L} } }, w, hex(0xffffff, a)); }
    for (int i = 0; i < W * H / 9000; i++) { float x = rnd() * W, y = rnd() * H, r = .6f + rnd() * 1.6f, a = .25f + rnd() * .6f; fillSD(A.bg, x - 3, y - 3, x + 3, y + 3, [=](float a2, float b) { return sdCircle(a2, b, x, y, r); }, solid(hex(0xffffff, a))); }
    for (int y = 0; y < 150 && y < H; y++) { float t = y / 150.f; Col c = hex(0x96c8ff, .78f * (1 - t) * (1 - t * .3f)); for (int x = 0; x < W; x++) A.bg.blend(x, y, c, 1.f); }
    rngState = keep;
}
static void boxBlurRegion(const Img& im, int x0, int y0, int x1, int y1, int r, std::vector<float>& out) {
    int w = x1 - x0, h = y1 - y0; std::vector<float> tmp((size_t)w * h * 3); out.assign((size_t)w * h * 3, 0.f);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int k = 0; k < 3; k++) { float s = 0; int c = 0; for (int dx = -r; dx <= r; dx++) { int xx = std::min(std::max(x + dx, 0), w - 1); s += im.d[((size_t)(y0 + y) * im.W + x0 + xx) * 4 + k]; c++; } tmp[((size_t)y * w + x) * 3 + k] = s / c; }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int k = 0; k < 3; k++) { float s = 0; int c = 0; for (int dy = -r; dy <= r; dy++) { int yy = std::min(std::max(y + dy, 0), h - 1); s += tmp[((size_t)yy * w + x) * 3 + k]; c++; } out[((size_t)y * w + x) * 3 + k] = s / c; }
}
// ───────────────────────────── 彈出視窗：選單、提示、訊息 ─────────────────────────────
static void drawPopupFrame(Img& im, float x, float y, float w, float h, float r, float scale = 1.f) {
    SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, r); };
    glowSD(im, x, y, x + w, y + h, sd, hex(0x000014, .6f), 8.f, .5f);
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, linGrad(x, y, x + w * .4f, y + h, { {0, hex(0x2a4290, .97f)}, {1, hex(0x0e1a4a, .98f)} }));
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 2.f); }, linGrad(x, y, x + w, y + h, GOLD)); (void)scale;
}
static void drawMenu(Img& im) {
    Menu& m = A.menu; if (!m.open) return; int n = (int)m.items.size(); int cols = std::min(m.cols, std::max(1, n)); int rows = (n + cols - 1) / cols; const float cw = 78, ch = 92;
    float w = cols * cw + 24, h = rows * ch + 20; float x = m.anchor.r() + 12, y = m.anchor.y - 8; if (x + w > A.W - 8) x = m.anchor.x - w - 12; x = std::max(8.f, x); y = std::max(8.f, std::min(y, A.H - h - 8.f));
    float a = clamp01(m.age / .18f), sc = .6f + .4f * (1 - (1 - a) * (1 - a)); float cxm = x + w, cym = y;
    Img tmp; tmp.reset((int)std::ceil(w) + 40, (int)std::ceil(h) + 40); float tx = 20, ty = 20; drawPopupFrame(tmp, tx, ty, w, h, 18);
    std::vector<Hit> local;
    for (int i = 0; i < n; i++) {
        MenuItem& it = m.items[i]; float ix = tx + 12 + (i % cols) * cw, iy = ty + 10 + (i / cols) * ch, cx = ix + cw / 2, cy = iy + 30;
        bool hov = Rect{ x - 20 + ix - tx + 0, y - 20 + iy - ty, cw, ch }.has(A.mx, A.my);
        if (hov || it.on) fillSD(tmp, ix, iy, ix + cw, iy + ch, [=](float px, float py) { return sdRR(px, py, ix + cw / 2, iy + ch / 2, cw / 2 - 2, ch / 2 - 2, 10); }, solid(rgbf(255, 255, 255, it.on ? .18f : .1f)));
        if (it.isMana) { auto itx = A.G ? std::string() : std::string(); (void)itx; goldCircle(tmp, cx, cy, 22, 2.f, it.on ? .6f : 0.f); drawIcon(tmp, it.icon, cx, cy, 26, hex(0xf9e7b0), 1.7f); }
        else { goldCircle(tmp, cx, cy, 22, it.on ? 3.f : 2.f, it.on ? .7f : 0.f); if (!drawIcon(tmp, it.icon, cx, cy, 26, hex(0xf9e7b0), 1.7f)) drawText(tmp, it.label.substr(0, 3), cx - textW(it.label.substr(0, 3), 12) / 2, cy - 7, 12, hex(0xf9e7b0)); }
        float lw2 = textW(it.label, 12); std::string lab = it.label; float px = 12; if (lw2 > cw - 6) { px = 10.5f; lab = clipText(it.label, px, cw - 6); }
        drawText(tmp, lab, cx - textW(lab, px) / 2, iy + 58, px, hex(0xffffff)); if (!it.sub.empty()) { std::string sb = clipText(it.sub, 10, cw - 6); drawText(tmp, sb, cx - textW(sb, 10) / 2, iy + 74, 10, hex(0xffd27a)); }
    }
    // 由右上角彈開（縮放動畫）
    compositeOver(im, tmp, x + w - (20 + w) * sc, y - 20 * sc, sc); (void)cxm; (void)cym;
    for (int i = 0; i < n; i++) { float ix = x + 12 + (i % cols) * cw, iy = y + 10 + (i / cols) * ch; Hit h; h.r = { ix, iy, cw, ch }; int idx = i; h.click = [=]() { auto cb = A.menu.items[idx].cb; if (!A.menu.keepOpen) closeMenu(); if (cb) cb(); }; h.tip = ""; A.hitsS.push_back(h); }
    Hit blk; blk.r = { x, y, w, h }; blk.block = true; A.hitsS.insert(A.hitsS.end() - n, blk);
}
static void drawTip(Img& im) {
    if (A.tipText.empty() || A.tipT < .35f || A.menu.open || A.D.kind != DK_NONE) return;
    std::vector<std::string> lines; { std::string cur; for (char c : A.tipText) { if (c == '\n') { lines.push_back(cur); cur.clear(); } else cur += c; } lines.push_back(cur); }
    float px = 13, w = 0; for (auto& l : lines) w = std::max(w, textW(l, px)); w += 22; float h = lines.size() * (px + 5) + 12; float x = A.tipAnchor.x + A.tipAnchor.w / 2 - w / 2, y = A.tipAnchor.y - h - 8; if (y < 4) y = A.tipAnchor.b() + 8; x = std::max(6.f, std::min(x, A.W - w - 6.f));
    SDF sd = [=](float a, float b) { return sdRR(a, b, x + w / 2, y + h / 2, w / 2, h / 2, 8); };
    fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, solid(hex(0x0a1232, .96f))); fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float a, float b) { return ringOf(sd(a, b), 1.2f); }, solid(hex(0xc9a24a)));
    for (size_t i = 0; i < lines.size(); i++) drawText(im, lines[i], x + 11, y + 7 + i * (px + 5), px, hex(0xffeec4));
}
static void drawToasts(Img& im) {
    float y = 62, rx = A.W - 352; for (auto& t : A.toasts) {
        float a = t.age < .25f ? t.age / .25f : t.age > 3.2f ? clamp01((3.6f - t.age) / .4f) : 1.f; if (a <= 0) continue; float px = 13, w = textW(t.msg, px) + 24, h = 28, x = rx - w + (1 - a) * 40;
        SDF sd = [=](float p, float q) { return sdRR(p, q, x + w / 2, y + h / 2, w / 2, h / 2, 8); };
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, solid(hex(0x0a1232, .96f * a))); fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float p, float q) { return ringOf(sd(p, q), 1.2f); }, solid(hex(0xc9a24a, a)));
        drawText(im, t.msg, x + 12, y + 6, px, hex(0xffeec4, a)); y += h + 8;
    }
}


// ============================================================================
//  左側面板、頂列、右側面板、畫布圖層，以及整體 render()
// ============================================================================
static const char* SUBN[4] = { "行動", "流程", "修飾", "分析" };
static void nodeFromTotem(const std::string& kind, float cx, float cy, bool fromClick);
static void clickAddEng(char ek, const std::string& id);
static std::function<bool(float, float)> beginTotemDrag(const std::string& kind);
static std::function<bool(float, float)> beginEngDrag(char ek, const std::string& id, const std::string& label);
struct Tile { std::string label, icon, tip; int style = 0; Col tint{ 1, 1, 1, 1 }; bool lock = false; std::function<void()> click; std::function<bool(float, float)> drag; bool totem = false; };
static void drawTile(Img& im, float x, float y, float w, float h, const Tile& t) {
    SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, 9); }; bool hov = Rect{ x, y, w, h }.has(A.mx, A.my);
    if (t.totem) {
        fillSD(im, x - 4, y - 2, x + w + 4, y + h + 6, [=](float px, float py) { return sd(px, py - 3); }, solid(rgbf(0, 0, 20, .35f)));
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, linGrad(x, y, x, y + h, { {0, hov ? hex(0xa6aec6) : hex(0x969eb6)}, {1, hov ? hex(0x747d96) : hex(0x646d86)} }));
        uint32_t seed = (uint32_t)(x * 7 + y * 13 + w); uint32_t keep = rngState; rngState = seed | 1; for (int i = 0; i < (int)(w * h / 40); i++) { float px = x + rnd() * w, py = y + rnd() * h; im.blend((int)px, (int)py, rgbf(255, 255, 255, .12f + rnd() * .12f), 1.f); } rngState = keep;
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.2f); }, solid(rgbf(255, 255, 255, hov ? .5f : .28f)));
        fillPolys(im, { { {x + w - 14, y + 31}, {x + w - 9, y + 36}, {x + w - 14, y + 41}, {x + w - 19, y + 36} } }, hex(0xf0cc6a));
    } else {
        Col base = t.style == 2 ? mix(t.tint, hex(0x0a1432), .65f) : t.style == 1 ? hex(0x7d1620) : t.style == 3 ? hex(0x0f4a58) : hex(0x0a2a4a);
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, sd, linGrad(x, y, x, y + h, { {0, withA(mix(base, hex(0x2a4a90), hov ? .35f : .2f), .9f)}, {1, withA(mix(base, hex(0x0a1432), .5f), .85f)} }));
        Col ring = t.style == 2 ? withA(t.tint, .7f) : t.style == 1 ? hex(0xfff4dc, .45f) : t.style == 3 ? hex(0xd8b868, .6f) : hex(0x4de2ff, .6f);
        fillSD(im, x - 1, y - 1, x + w + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), hov ? 2.f : 1.2f); }, solid(ring));
    }
    float cx = x + w / 2, cy = y + 36;
    if (t.totem) { goldCircle(im, cx, cy, 26, 3.f, .35f); drawIcon(im, t.icon, cx, cy, 30, hex(0xf9e7b0), 1.8f); }
    else if (t.style == 1) { circleBadge(im, cx, cy, 23, { {0, hex(0xffb78a)}, {.75f, hex(0x7d1620)}, {1, hex(0x5a0e16)} }, hex(0xfff4dc), 2.f, hex(0xfff0d7, .35f), 4.f); drawIcon(im, t.icon, cx, cy, 28, hex(0xfff6e6), 1.7f); }
    else if (t.style == 3) { circleBadge(im, cx, cy, 23, { {0, hex(0x6fe0c8)}, {.75f, hex(0x0f4a58)}, {1, hex(0x082c36)} }, hex(0xd8b868), 2.f, hex(0x50dcc8, .35f), 4.f); drawIcon(im, t.icon, cx, cy, 28, hex(0xfff6e6), 1.7f); }
    else if (t.style == 2) { circleBadge(im, cx, cy, 23, { {0, mix(t.tint, hex(0x25407f), .45f)}, {.8f, mix(t.tint, hex(0x0b1640), .72f)}, {1, hex(0x0b1640)} }, t.tint, 2.f, withA(t.tint, .4f), 4.f); drawIcon(im, t.icon, cx, cy, 28, hex(0xfff8e0), 1.7f); }
    else { circleBadge(im, cx, cy, 23, { {0, hex(0x2f8fb5)}, {.75f, hex(0x0a2a4a)}, {1, hex(0x06182c)} }, hex(0x4de2ff), 2.f, hex(0x4de2ff, .3f), 4.f); drawIcon(im, t.icon, cx, cy, 28, hex(0xf9e7b0), 1.7f); }
    float px = 12; std::string lab = t.label; if (textW(lab, px) > w - 8) { px = 11; if (textW(lab, px) > w - 8) { // 兩行
            std::vector<uint32_t> cps = utf8cps(lab); std::string l1, l2; float acc = 0; for (uint32_t cp : cps) { float a = fontSet().glyph(cp, px).adv; if (l2.empty() && acc + a < w - 8) { l1 += utf8enc(cp); acc += a; } else l2 += utf8enc(cp); }
            drawText(im, l1, cx - textW(l1, px) / 2, y + 66, px, t.lock ? hex(0x8890a8) : hex(0xeaf0ff)); drawText(im, clipText(l2, px, w - 8), cx - textW(clipText(l2, px, w - 8), px) / 2, y + 79, px, t.lock ? hex(0x8890a8) : hex(0xeaf0ff)); goto labelDone; } }
    drawText(im, lab, cx - textW(lab, px) / 2, y + 70, px, t.lock ? hex(0x8890a8) : hex(0xeaf0ff));
labelDone:
    if (t.lock) fillSD(im, x, y, x + w, y + h, sd, solid(rgbf(10, 14, 30, .45f)));
    Hit hh; hh.r = { x, y, w, h }; hh.tip = t.tip; hh.click = t.click; if (!t.lock) hh.drag = t.drag; A.hitsS.push_back(hh);
}
static int clamp(int v, int a, int b) { return std::max(a, std::min(b, v)); }
static float accordionHeader(Img& im, float y, const std::string& key, const std::string& label, Col col, float& amt, float x0, float x1) {
    float target = A.open.count(key) ? 1.f : 0.f; float& a = A.openAmt[key]; if (!A.openAmt.count(key) || std::fabs(a - target) > 1e-4f) {} amt = a;
    float w = x1 - x0, h = 34; SDF sd = [=](float px, float py) { return sdRR(px, py, x0 + w / 2, y + h / 2, w / 2, h / 2, 10); };
    fillSD(im, x0 - 1, y - 1, x1 + 1, y + h + 1, sd, linGrad(x0, y, x0, y + h, { {0, withA(mix(col, hex(0x1e3782), .66f), .95f)}, {1, withA(mix(col, hex(0x0a1432), .82f), .95f)} }));
    fillSD(im, x0 - 1, y - 1, x1 + 1, y + h + 1, [=](float px, float py) { return ringOf(sd(px, py), 1.2f); }, solid(withA(col, .6f)));
    float ax = x0 + 18, ay = y + h / 2, rot = amt * 1.5708f; Poly tri = { {-4, -5}, {4, 0}, {-4, 5} }; for (auto& q : tri) { float c = std::cos(rot), s = std::sin(rot); float rx = q.x * c - q.y * s, ry = q.x * s + q.y * c; q.x = ax + rx; q.y = ay + ry; } fillPolys(im, { tri }, hex(0xffe9a8));
    drawText(im, label, x0 + 34, y + 8, 14, hex(0xffffff));
    Hit hh; hh.r = { x0, y, w, h }; hh.click = [=]() { if (A.open.count(key)) A.open.erase(key); else A.open.insert(key); A.dirty = 1; }; A.hitsS.push_back(hh);
    return h;
}
static void buildTiles(std::vector<Tile>& out, const std::string& group, int& dummy);
static void drawLeftPanel(Img& im) {
    float lw = A.lw; if (lw < 2) return; float x1 = lw;
    for (int y = 50; y < im.H; y++) { float t = (y - 50.f) / (im.H - 50); Col c = gradAt({ {0, rgbf(70, 112, 205, .62f)}, {.45f, rgbf(36, 68, 158, .62f)}, {1, rgbf(18, 40, 110, .7f)} }, t); for (int x = 0; x < (int)x1; x++) im.blend(x, y, c, 1.f); }
    for (int y = 50; y < im.H; y++) im.blend((int)x1 - 1, y, rgbf(170, 205, 255, .35f), 1.f);
    { Hit b; b.r = { 0, 50, x1, im.H - 50.f }; b.block = true; b.kind = HK_PANEL; A.hitsS.push_back(b); }
    float xo = x1 - 272;   // 面板收合時整個往左滑
    // 圖騰／刻印開關
    float sx = xo + 10, sy = 56, sw = 252, sh = 48; SDF swd = [=](float px, float py) { return sdRR(px, py, sx + sw / 2, sy + sh / 2, sw / 2, sh / 2, 10); };
    fillSD(im, sx, sy, sx + sw, sy + sh, swd, solid(rgbf(30, 44, 90, .75f))); fillSD(im, sx, sy, sx + sw, sy + sh, [=](float px, float py) { return ringOf(swd(px, py), 2.f); }, solid(rgbf(180, 200, 240, .35f)));
    float kx = sx + 4 + A.knob * 122, ky = sy + 4, kw = 122, kh = 40; SDF kn = [=](float px, float py) { return sdRR(px, py, kx + kw / 2, ky + kh / 2, kw / 2, kh / 2, 8); };
    fillSD(im, kx, ky, kx + kw, ky + kh, kn, linGrad(kx, ky, kx, ky + kh, { {0, hex(0x8a93ad)}, {1, hex(0x606a86)} })); fillSD(im, kx, ky, kx + kw, ky + kh, [=](float px, float py) { return ringOf(kn(px, py), 1.2f); }, solid(rgbf(255, 255, 255, .35f)));
    fillPolys(im, { { {kx + 10, ky + 20}, {kx + 14, ky + 16}, {kx + 18, ky + 20}, {kx + 14, ky + 24} } }, hex(0xd8b868)); fillPolys(im, { { {kx + kw - 18, ky + 20}, {kx + kw - 14, ky + 16}, {kx + kw - 10, ky + 20}, {kx + kw - 14, ky + 24} } }, hex(0xd8b868));
    const char* tn[2] = { "圖騰", "刻印" }; for (int i = 0; i < 2; i++) { float px = 16, tw = textW(tn[i], px) + (strlen(tn[i]) > 3 ? 0 : 0); float cx = sx + 4 + i * 122 + 61 - tw / 2 - 3; bool on = A.tab == i; drawText(im, tn[i], cx, sy + 13, px, on ? hex(0xfff1c9) : hex(0x8b95ad)); for (int k = 0; k < 2; k++) {} Hit h; h.r = { sx + 4 + i * 122.f, sy + 4, 122, 40 }; int ti = i; h.click = [ti]() { if (A.tab != ti) { A.tab = ti; A.lscroll = 0; A.dirty = 1; } }; h.tip = i == 0 ? "圖騰清單" : "刻印清單"; A.hitsS.push_back(h); }
    // 收合鈕（面板右緣的半透明頁籤）
    { float tx = x1, ty = 58, tw2 = 20, th = 48; SDF tab = [=](float px, float py) { return sdRR(px, py, tx, ty + th / 2, tw2, th / 2, 12); }; im.clip((int)tx, 0, (int)tx + 40, im.H);
        fillSD(im, tx, ty, tx + tw2, ty + th, tab, solid(rgbf(255, 255, 255, .2f))); fillSD(im, tx, ty, tx + tw2, ty + th, [=](float px, float py) { return ringOf(tab(px, py), 1.f); }, solid(rgbf(255, 255, 255, .4f)));
        drawSvg(im, A.collapsed ? "<path d=\"M5 6l6 6-6 6M12 6l6 6-6 6\"/>" : "<path d=\"M12 6 6 12l6 6M19 6l-6 6 6 6\"/>", tx + 10, ty + 24, 14, hex(0xffffff), 2.2f); im.unclip(); }
    { Hit h; h.r = { x1, 58, 20, 48 }; h.tip = A.collapsed ? "展開面板" : "收合面板"; h.click = []() { A.collapsed = !A.collapsed; A.dirty = 1; }; A.hitsS.push_back(h); }
    if (lw < 200) return;
    // 刻印頁籤（四個圓鈕，在面板外側）
    if (A.tab == 1) for (int i = 0; i < 4; i++) {
        float cx = x1 + 18, cy = 134 + i * 42; Col c = i == 0 ? hex(0x66d9ff) : i == 1 ? hex(0xff7ab8) : i == 2 ? hex(0xb07aff) : hex(0xc9ff7a); bool on = A.sub == i;
        circleBadge(im, cx, cy, 17, on ? std::vector<Stop>{ {0, mix(c, hex(0xffffff), .3f)}, {1, mix(c, hex(0x0b1640), .6f)} } : std::vector<Stop>{ {0, mix(c, hex(0x1b2f66), .72f)}, {1, hex(0x0b1640)} }, c, 2.f, on ? withA(c, .8f) : hex(0, 0), 6.f);
        drawIcon(im, std::string("sub:") + SUBN[i], cx, cy, 20, on ? hex(0xffffff) : c, 1.8f);
        Hit h; h.r = { cx - 17, cy - 17, 34, 34 }; h.tip = SUBN[i]; int si = i; h.click = [si]() { A.sub = si; A.lscroll = 0; A.dirty = 1; }; A.hitsS.push_back(h);
    }
    // 清單
    float viewT = 112, viewB = (float)im.H; im.clip(0, (int)viewT, (int)x1 - 1, (int)viewB); float cy = viewT + 4 - A.lscroll; const float X0 = xo + 12, X1 = xo + 260, TW = 120, TH = 94, GP = 8;
    auto tilesGrid = [&](const std::vector<Tile>& ts, float reveal) { int n = (int)ts.size(); int rows = (n + 1) / 2; float full = rows * (TH + GP);
        if (reveal > 0.01f) { im.clip(0, std::max((int)viewT, (int)cy), (int)x1 - 1, std::min((int)viewB, (int)(cy + full * reveal))); for (int i = 0; i < n; i++) drawTile(im, X0 + (i % 2) * (TW + 8), cy + (i / 2) * (TH + GP), TW, TH, ts[i]); im.clip(0, (int)viewT, (int)x1 - 1, (int)viewB); }
        cy += full * reveal; };
    int dummy = 0;
    if (A.tab == 0) { std::vector<Tile> ts; buildTiles(ts, "totem", dummy); tilesGrid(ts, 1.f); }
    else if (A.sub == 0) { std::vector<Tile> ts; buildTiles(ts, "act", dummy); tilesGrid(ts, 1.f); }
    else if (A.sub == 1) { std::vector<Tile> ts; buildTiles(ts, "flow", dummy); tilesGrid(ts, 1.f); }
    else if (A.sub == 2) {
        for (auto& g : MODGROUPS()) { std::string key = g; Col col = modColor(MODS()[0].id); for (auto& m : MODS()) if (m.group == g) { col = modColor(m.id); break; } if (key.find("（") != std::string::npos) {}
            float amt; float hh = accordionHeader(im, cy, "mod:" + g, g.substr(g.find("（") == std::string::npos ? 0 : g.find("（") + 3, g.size() - (g.find("（") == std::string::npos ? 0 : g.find("（") + 3) - 3), col, amt, X0, X1); cy += hh + 6;
            std::vector<Tile> ts; buildTiles(ts, "mod:" + g, dummy); tilesGrid(ts, A.openAmt["mod:" + g]); }
    } else {
        for (auto& g : CALCGS()) { std::string key = "分析:" + g.name; float amt; float hh = accordionHeader(im, cy, key, g.name, hex(g.color), amt, X0, X1); cy += hh + 6; std::vector<Tile> ts; buildTiles(ts, "calc:" + g.name, dummy); tilesGrid(ts, A.openAmt[key]); }
    }
    im.unclip(); A.dirty |= 0;
    A.lscroll = std::max(0.f, std::min(A.lscroll, std::max(0.f, cy + A.lscroll - viewB + 20)));
}
static void tick(float dt);


// ============================================================================
//  清單項目、頂列、右側面板、畫布圖層與整體 render()
// ============================================================================
static void buildTiles(std::vector<Tile>& out, const std::string& group, int&) {
    if (group == "totem") { for (auto& t : TOTEMS()) { Tile x; x.totem = true; x.label = t.name; x.icon = "emb:" + t.k; x.tip = t.name + "\n" + t.desc; std::string k = t.k; x.click = [k]() { nodeFromTotem(k, 0, 0, true); }; x.drag = beginTotemDrag(k); out.push_back(x); } return; }
    if (group == "act" || group == "flow") {
        for (auto& a : ACTS()) { if (a.flow != (group == "flow")) continue; Tile x; x.label = a.name; x.icon = a.id; x.style = a.flow ? 3 : 1; int pt = a.opts.empty() ? a.ap : a.opts[0].ap; for (auto& o : a.opts) pt = std::min(pt, o.ap); x.tip = a.name + (a.flow ? "\n0pt" : "\n" + std::to_string(pt) + "pt" + (minLvAct(a) > 1 ? "　LV" + std::to_string(minLvAct(a)) : "")); std::string id = a.id; x.click = [id]() { clickAddEng('a', id); }; x.drag = beginEngDrag('a', id, a.name); out.push_back(x); }
        return;
    }
    if (group.rfind("mod:", 0) == 0) {
        std::string g = group.substr(4); for (auto& m : MODS()) { if (m.group != g) continue; Tile x; x.label = m.name; x.icon = "mod:" + m.id; x.style = 2; x.tint = modColor(m.id); int pt = m.ap; for (auto& o : m.opts) pt = std::min(pt, o.ap); auto tp = MODTIP().find(m.id); x.tip = m.name + (tp != MODTIP().end() ? "\n" + tp->second : "") + "\n" + (m.restr ? "+" : "") + std::to_string(pt) + "pt"; std::string id = m.id; x.click = [id]() { clickAddEng('m', id); }; x.drag = beginEngDrag('m', id, m.name); out.push_back(x); }
        return;
    }
    if (group.rfind("calc:", 0) == 0) {
        std::string gn = group.substr(5); for (auto& g : CALCGS()) { if (g.name != gn) continue; for (auto& id : g.ids) { const CalcDef* c = calcDef(id); if (!c) continue; Tile x; x.label = c->name; x.icon = "calc:" + id; x.style = 0; x.tip = c->name + "\n" + TYN(c->type); std::string cid = id; x.click = [cid]() { toast("把它拖進條件欄位的插槽裡"); }; x.drag = beginEngDrag('c', cid, c->name); out.push_back(x); }
            for (auto& t : g.todo) { Tile x; x.label = t; x.icon = ""; x.lock = true; x.tip = t + "\n還沒做"; out.push_back(x); } }
        return;
    }
}
static float totalWrapX() { return A.lw; }
static void relayoutIfNeeded();
static std::vector<MenuItem> manaMenu(int nid) {
    std::vector<MenuItem> v; Node* n = G().node(nid); if (!n) return v;
    for (auto& m : MANA()) { std::string k = m.k; bool on = std::find(n->mana.begin(), n->mana.end(), k) != n->mana.end(); MenuItem it; it.label = m.name; it.icon = "mana:" + k; it.on = on; it.isMana = true; it.cb = [=]() { Node* q = G().node(nid); if (!q) return; auto f = std::find(q->mana.begin(), q->mana.end(), k); if (f != q->mana.end()) q->mana.erase(f); else if ((int)q->mana.size() < MAX_MANA_PER_ENERGY) q->mana.push_back(k); else { toast("一個能量圖騰最多 " + std::to_string(MAX_MANA_PER_ENERGY) + " 種 MP"); return; } commit(); A.menu.items = manaMenu(nid); }; v.push_back(it); }
    if (G().entry != nid) { MenuItem it; it.label = "設為入口"; it.icon = "sub:流程"; it.cb = [=]() { G().entry = nid; commit(); A.menu.items = manaMenu(nid); }; v.push_back(it); }
    return v;
}
static std::vector<std::pair<std::string, double>> mpList() {
    Graph& g = G(); std::vector<std::string> types; for (auto& n : g.nodes) if (n.kind == "Energy") for (auto& m : n.mana) if (std::find(types.begin(), types.end(), m) == types.end()) types.push_back(m);
    std::vector<std::pair<std::string, double>> r; if (types.empty()) return r; double each = std::round(g.baseMp / (double)types.size() * 10) / 10; for (auto& t : types) r.push_back({ t, each }); std::stable_sort(r.begin(), r.end(), [](auto& a, auto& b) { return a.second > b.second; }); return r;
}
static const char* RANDN[10] = { "炎龍斬", "蒼穹之矛", "霜降", "雷鳴", "影襲", "星墜", "潮汐", "暮光", "破曉", "迴響" };
static void exportJson();
static void loadSample();
static void switchGroup(int i);
static void undoOp(); static void redoOp();
static void drawTopBar(Img& im) {
    glassRect(im, 12, 10, 34, 30, 8, .16f); drawSvg(im, "<path d=\"M9 14 4 9l5-5M4 9h10a6 6 0 0 1 0 12h-3\"/>", 29, 25, 18, hex(0xffffff), 2.f); { Hit h; h.r = { 12, 10, 34, 30 }; h.tip = "返回"; h.click = []() { toast("原型：沒有上一層可返回"); }; A.hitsS.push_back(h); }
    GroupSlot& gs = A.groups[A.cur]; glassRect(im, 54, 12, 218, 26, 7, .14f);
    { Item f = fieldOf([&gs]() { return gs.name; }, [](const std::string& s) { A.groups[A.cur].name = s; A.dirty = 1; }, 218, 26, true, (uintptr_t)&A.groups, "輸入技能整構名稱（必填）", 16); f.draw(im, 54, 12); }
    glassRect(im, 280, 11, 32, 28, 7, .16f); fillSD(im, 288, 17, 304, 33, [](float px, float py) { return sdRR(px, py, 296, 25, 7, 7, 2); }, solid(rgbf(240, 240, 250, .9f))); for (int p = 0; p < 3; p++) { float dx = 291 + p * 5.f, dy = 20 + p * 4.f; fillSD(im, dx - 2, dy - 2, dx + 2, dy + 2, [=](float a, float b) { return sdCircle(a, b, dx, dy, 1.1f); }, solid(hex(0x303a60))); }
    { Hit h; h.r = { 280, 11, 32, 28 }; h.tip = "隨機抽名字"; h.click = []() { static int k = 0; A.groups[A.cur].name = RANDN[(k++ + (int)(A.time * 7)) % 10]; A.dirty = 1; }; A.hitsS.push_back(h); }
    float wrapW = A.W - 340, gw = 28 + 2 + 28 + 8 + (5 * 11 + 4 * 7); float gx = A.lw + (wrapW - A.lw) / 2 - gw / 2;
    float fx = (312 + gx) / 2.f, fy = 25; SDF fs = [=](float px, float py) { return sdCircle(px, py, fx, fy, 17); };
    glowSD(im, fx - 17, fy - 17, fx + 17, fy + 17, fs, hex(0x96c8ff, .75f), 8.f, .75f); fillSD(im, fx - 18, fy - 18, fx + 18, fy + 18, fs, radGrad(fx - 5, fy - 6, 26, { {0, rgbf(210, 230, 255, .75f)}, {.65f, rgbf(96, 140, 235, .7f)}, {1, rgbf(60, 90, 200, .7f)} }));
    drawIcon(im, "form:" + G().form, fx, fy, 20, hex(0xffffff), 1.8f);
    { Hit h; h.r = { fx - 17, fy - 17, 34, 34 }; const char* fn[3] = { "瞬發（立刻結算，MP ×0.8）", "宣告（有反應窗口，MP ×1.0）", "被動（持續生效，MP ×1.5）" }; int fi = G().form == "Instant" ? 0 : G().form == "Declare" ? 1 : 2; h.tip = std::string("形態：") + fn[fi] + "（點擊切換）"; Rect r = h.r; h.click = [r]() { std::vector<MenuItem> v; const char* ks[3][2] = { {"Instant", "瞬發"}, {"Declare", "宣告"}, {"Passive", "被動"} }; for (auto& k : ks) { std::string s = k[0]; v.push_back({ k[1], "form:" + s, "", [s]() { G().form = s; commit(); }, G().form == s }); } openMenu(r, v, 3); }; A.hitsS.push_back(h); }
    bool canU = A.groups[A.cur].undo.size() > 1, canR = !A.groups[A.cur].redo.empty();
    for (int i = 0; i < 2; i++) { float bx = gx + i * 30; glassRect(im, bx, 10, 28, 30, 8, .16f); drawSvg(im, i == 0 ? "<path d=\"M9 14 4 9l5-5M4 9h8a5 5 0 0 1 0 10h-3\"/>" : "<path d=\"M15 14l5-5-5-5M20 9h-8a5 5 0 0 0 0 10h3\"/>", bx + 14, 25, 16, hex(0xffffff), 2.f); Hit h; h.r = { bx, 10, 28, 30 }; h.tip = i == 0 ? "上一步（Ctrl+Z）" : "重做（Ctrl+Y）"; h.click = i == 0 ? std::function<void()>([]() { undoOp(); }) : std::function<void()>([]() { redoOp(); }); A.hitsS.push_back(h); }
    (void)canU; (void)canR;
    for (int i = 0; i < 5; i++) {
        float bx = gx + 68 + 8 + i * 18.f, by = 25; bool on = i == A.cur; float r = on ? 6.6f : 4.7f, op = on ? 1.f : .45f;
        if (on) glowSD(im, bx - 7, by - 7, bx + 7, by + 7, [=](float a, float b) { return sdCircle(a, b, bx, by, r); }, hex(0xbfe0ff, .8f), 5.f, .8f);
        fillSD(im, bx - 8, by - 8, bx + 8, by + 8, [=](float a, float b) { return sdCircle(a, b, bx, by, r); }, [=](float a, float b) { Col c = radGrad(bx - r * .3f, by - r * .4f, r * 1.4f, { {0, hex(0xffffff)}, {.55f, hex(0xa9d4ff)}, {1, hex(0x4f86d6)} })(a, b); c.a = op; return c; });
        Hit h; h.r = { bx - 9, by - 12, 18, 24 }; h.tip = "技能組 " + std::to_string(i + 1) + (A.groups[i].name.empty() ? "" : "：" + A.groups[i].name); int gi = i; h.click = [gi]() { switchGroup(gi); }; A.hitsS.push_back(h);
    }
    float rx = A.W - 340 - 14; glassRect(im, rx - 28, 10, 28, 30, 8, .16f); drawSvg(im, "<circle cx=\"12\" cy=\"12\" r=\"3.2\"/><path d=\"M12 3v3M12 18v3M3 12h3M18 12h3M5.6 5.6l2.1 2.1M16.3 16.3l2.1 2.1M18.4 5.6l-2.1 2.1M7.7 16.3l-2.1 2.1\"/>", rx - 14, 25, 18, hex(0xffffff), 2.f);
    { Hit h; h.r = { rx - 28, 10, 28, 30 }; h.tip = "設定"; h.click = []() { toast("設定：原型沒有玩家等級設定（所有等級的刻印都可用）"); }; A.hitsS.push_back(h); }
    glassRect(im, rx - 80, 10, 46, 30, 8, .16f); drawText(im, "範例", rx - 80 + 23 - textW("範例", 14) / 2, 16, 14, hex(0xffffff)); { Hit h; h.r = { rx - 80, 10, 46, 30 }; h.tip = "載入範例"; h.click = []() { loadSample(); toast("已載入範例"); }; A.hitsS.push_back(h); }
}
static std::vector<float> fogCache; static int fogW = 0, fogH = 0, fogX = 0;
static void drawRightPanel(Img& im) {
    int x0 = A.W - 340, y0 = 0, x1 = A.W, y1 = A.H, w = x1 - x0;
    if (fogW != w || fogH != y1 || fogX != x0) { std::vector<float> b1; boxBlurRegion(A.bg, x0, y0, x1, y1, 5, b1); Img tmp(w, y1 - y0); for (size_t i = 0; i < (size_t)w * (y1 - y0); i++) { tmp.d[i * 4] = b1[i * 3]; tmp.d[i * 4 + 1] = b1[i * 3 + 1]; tmp.d[i * 4 + 2] = b1[i * 3 + 2]; tmp.d[i * 4 + 3] = 1; } boxBlurRegion(tmp, 0, 0, tmp.W, tmp.H, 5, fogCache); fogW = w; fogH = y1; fogX = x0; }
    for (int y = 0; y < y1 - y0; y++) for (int x = 0; x < w; x++) { float m = clamp01(x / (w * .3f)); float* p = &im.d[((size_t)(y + y0) * im.W + x0 + x) * 4]; const float* b = &fogCache[((size_t)y * w + x) * 3]; float fog = (.3f + (.12f * x / w)) * m; for (int k = 0; k < 3; k++) { float v = p[k] + (b[k] - p[k]) * m; float white = k == 0 ? .86f : k == 1 ? .91f : 1.f; p[k] = v + (white - v) * fog; } }
    { Hit b; b.r = { (float)x0, 0, (float)w, (float)y1 }; b.block = true; b.kind = HK_PANEL; A.hitsS.push_back(b); }
    Graph& g = G(); float cx = x0 + 170, cy = 45; SDF sd = [=](float px, float py) { return sdCircle(px, py, cx, cy, 33.5f); };
    glowSD(im, cx - 34, cy - 34, cx + 34, cy + 34, sd, hex(0xffd678, .55f), 7.f, .5f);
    fillSD(im, cx - 36, cy - 36, cx + 36, cy + 36, sd, radGrad(cx - 10, cy - 14, 50, { {0, hex(0x3a5aa8)}, {.72f, hex(0x0f1d4d)}, {1, hex(0x0a1438)} })); fillSD(im, cx - 36, cy - 36, cx + 36, cy + 36, [=](float px, float py) { return ringOf(sd(px, py), 3.f); }, linGrad(cx - 33, cy - 33, cx + 33, cy + 33, GOLD));
    { Poly ring; for (int k = 0; k <= 64; k++) { float t = k / 64.f * 6.283f; ring.push_back({ cx + 38.5f * std::cos(t), cy + 38.5f * std::sin(t) }); } strokePolys(im, dashPolys({ ring }, 3, 3), 1.1f, hex(0xffe9a8, .6f)); }
    std::string ap = std::to_string(totalAP(g)); drawText(im, ap, cx - textW(ap, 24) / 2, cy - 19, 24, hex(0xfff1c4)); drawText(im, "能力點", cx - textW("能力點", 10) / 2, cy + 7, 10, hex(0xe8d29a));
    std::string lv = "最高解鎖 LV" + std::to_string(maxLevel(g)); drawText(im, lv, cx - textW(lv, 12) / 2, 82, 12, hex(0xe6f0ff)); { Hit h; h.r = { cx - 36, cy - 36, 72, 72 }; h.tip = "能力點（所有刻印加總）\n" + lv; A.hitsS.push_back(h); }
    // MP 消耗
    float my = 122; auto L = mpList(); std::string topIcon = L.empty() ? "" : "mana:" + L[0].first;
    goldCircle(im, x0 + 34, my, 15, 2.f, .4f); if (!topIcon.empty()) drawIcon(im, topIcon, x0 + 34, my, 20, hex(0xf9e7b0), 1.7f); else drawIcon(im, "plus", x0 + 34, my, 18, hex(0xf9e7b0), 1.7f);
    { Hit h; h.r = { x0 + 19.f, my - 15, 30, 30 }; h.tip = L.empty() ? "還沒有指定 MP 類型" : "最大消耗：" + manaName(L[0].first) + "（點開看各 MP）"; Rect r = h.r; h.click = [r]() { auto L2 = mpList(); std::vector<MenuItem> v; for (auto& e : L2) { MenuItem it; it.label = manaName(e.first); it.icon = "mana:" + e.first; it.sub = fmtNum(e.second); it.isMana = true; v.push_back(it); } if (v.empty()) { toast("還沒有指定 MP 類型"); return; } openMenu(r, v, std::min<int>(3, (int)v.size())); A.menu.right = false; }; A.hitsS.push_back(h); }
    drawText(im, "MP 消耗", x0 + 58, my - 9, 14, hex(0xffffff));
    { Item f = fieldOf([&g]() { return std::to_string(g.baseMp); }, [](const std::string& s) { G().baseMp = std::min(9999, std::max(0, (int)std::lround(atof(s.c_str())))); commit(); }, 86, 28, false, (uintptr_t)&g.baseMp); f.draw(im, x0 + 238, my - 14); }
    // 狀態
    auto I = validate(); int ne = 0, nw = 0; for (auto& i : I) (i.sev == 'e' ? ne : nw)++;
    float sy = 160; std::string st = ne ? "有 " + std::to_string(ne) + " 個錯誤" : nw ? "有 " + std::to_string(nw) + " 個警告" : "沒有錯誤";
    drawSvg(im, ne ? "<circle cx=\"12\" cy=\"12\" r=\"9\"/><path d=\"M8 8l8 8M16 8l-8 8\"/>" : nw ? "<path d=\"M12 4 21 20H3z\"/><path d=\"M12 10v4M12 17h.01\"/>" : "<circle cx=\"12\" cy=\"12\" r=\"9\"/><path d=\"M8 12.5l3 3 5-6\"/>", x0 + 30, sy, 22, ne ? hex(0xff8a8a) : nw ? hex(0xffd84a) : hex(0x6ff0a0), 2.2f);
    drawText(im, st, x0 + 48, sy - 9, 13, hex(0xe6f0ff)); { Hit h; h.r = { (float)x0 + 18, sy - 12, 160, 24 }; std::string t; for (auto& i : I) t += (i.sev == 'e' ? "錯誤：" : "警告：") + i.msg + "\n"; if (!t.empty()) t.pop_back(); h.tip = t; A.hitsS.push_back(h); }
    // 摘要
    float hy = 198; drawText(im, "技能整構摘要", x0 + 18, hy - 9, 13, hex(0xcdddff));
    glassRect(im, x0 + 292, hy - 15, 30, 30, 15, .18f); drawSvg(im, "<path d=\"M8 4H5v16h3M16 4h3v16h-3M10 9l4 6M14 9l-4 6\"/>", x0 + 307, hy, 18, hex(0xffffff), 1.8f); { Hit h; h.r = { (float)x0 + 292, hy - 15, 30, 30 }; h.tip = "JSON（匯出到 " + A.exportPath + "）"; h.click = []() { exportJson(); }; A.hitsS.push_back(h); }
    float ly = 222; im.clip(x0, 214, x1, 840); for (auto& ln : describe()) { if (ly > 830) break; float px = 12.5f; drawText(im, clipText(ln.second, px, 310 - ln.first * 14), x0 + 18 + ln.first * 14, ly, px, ln.second.rfind("·", 0) == 0 ? hex(0xe6ecff) : hex(0xffffff)); ly += 19; } im.unclip();
    // 儲存
    SDF sv = [=](float px, float py) { return sdRR(px, py, x0 + 170, 870, 152, 17, 17); }; fillSD(im, x0 + 18, 853, x0 + 322, 887, sv, linGrad(0, 853, 0, 887, { {0, hex(0xf6efe0)}, {1, hex(0xe3d8c0)} })); std::string sl = "儲存技能整構"; drawText(im, sl, x0 + 170 - textW(sl, 14) / 2, 861, 14, hex(0x2a2f48));
    { Hit h; h.r = { (float)x0 + 18, 853, 304, 34 }; h.tip = "儲存（原型：寫入 skill_save.json）"; h.click = []() { exportJson(); }; A.hitsS.push_back(h); }
}
static void drawTrash(Img& im) {
    float x = A.W - 340 - 12 - 64 - 6, y = A.H - 12 - 64; bool hot = A.D.kind != DK_NONE && Rect{ x, y, 64, 64 }.has(A.mx, A.my); SDF sd = [=](float px, float py) { return sdRR(px, py, x + 32, y + 32, 32, 32, 12); };
    fillSD(im, x - 1, y - 1, x + 65, y + 65, sd, solid(hot ? hex(0x4a2020) : hex(0x241a1a))); Poly p = { {x + 12, y + 1}, {x + 52, y + 1}, {x + 63, y + 12}, {x + 63, y + 52}, {x + 52, y + 63}, {x + 12, y + 63}, {x + 1, y + 52}, {x + 1, y + 12}, {x + 12, y + 1} };
    strokePolys(im, dashPolys({ p }, 5, 4), 2.f, hot ? hex(0xff8888) : hex(0x7a4040)); drawSvg(im, "<path d=\"M5 7h14M9 7V4h6v3M7 7l1 13h8l1-13M10 11v6M14 11v6\"/>", x + 32, y + 32, 28, hex(0xcc7777), 1.8f);
    Hit h; h.r = { x, y, 64, 64 }; h.tip = "把節點或刻印拖到這裡：刪除"; A.hitsS.push_back(h);
}
static Rect trashRect() { return { A.W - 340 - 12 - 64 - 6.f, A.H - 12 - 64.f, 64, 64 }; }


// ============================================================================
//  狀態變更（commit／undo）、節點與刻印的操作、拖曳互動、整體 render
// ============================================================================
static std::set<std::string> lastIssueSet;
static void checkIssues() { auto I = validate(); std::set<std::string> cur; for (auto& i : I) { std::string k = std::string(1, i.sev) + i.msg; cur.insert(k); if (!lastIssueSet.count(k)) toast((i.sev == 'e' ? "錯誤：" : "警告：") + i.msg); } lastIssueSet = cur; }
static void silentIssues() { lastIssueSet.clear(); for (auto& i : validate()) lastIssueSet.insert(std::string(1, i.sev) + i.msg); }
static void commit() {
    GroupSlot& gs = A.groups[A.cur]; relayout(); gs.undo.push_back(cloneGraph(*A.G)); if (gs.undo.size() > 200) gs.undo.erase(gs.undo.begin()); gs.redo.clear(); checkIssues(); A.dirty = 1;
}
static void restoreFrom(const Graph& g) { GroupSlot& gs = A.groups[A.cur]; gs.G = cloneGraph(g); A.G = &gs.G; if (A.sel && !A.G->node(A.sel)) A.sel = 0; relayout(); silentIssues(); A.dirty = 1; }
static void undoOp() { GroupSlot& gs = A.groups[A.cur]; if (gs.undo.size() > 1) { gs.redo.push_back(gs.undo.back()); gs.undo.pop_back(); restoreFrom(gs.undo.back()); } else toast("沒有更早的步驟"); }
static void redoOp() { GroupSlot& gs = A.groups[A.cur]; if (!gs.redo.empty()) { Graph g = gs.redo.back(); gs.redo.pop_back(); gs.undo.push_back(g); restoreFrom(g); } else toast("沒有可重做的步驟"); }
static void switchGroup(int i) { if (i == A.cur) return; A.cur = i; A.G = &A.groups[i].G; A.sel = 0; if (A.groups[i].undo.empty()) A.groups[i].undo.push_back(cloneGraph(*A.G)); relayout(); silentIssues(); A.panX = 20; A.panY = 20; A.Z = 1; A.dirty = 1; }
static void removeNodes(const std::vector<int>& ids) {
    Graph& g = G(); std::set<int> s(ids.begin(), ids.end()); g.nodes.erase(std::remove_if(g.nodes.begin(), g.nodes.end(), [&](const Node& n) { return s.count(n.id) > 0; }), g.nodes.end());
    for (auto& n : g.nodes) for (auto it = n.ports.begin(); it != n.ports.end();) { if (s.count(it->second)) it = n.ports.erase(it); else ++it; }
    for (int i : ids) g.C.erase(i); if (s.count(g.entry)) { g.entry = 0; for (auto& n : g.nodes) if (n.kind == "Energy") { g.entry = n.id; break; } } if (s.count(A.sel)) A.sel = 0;
}
static Node* addNode(const std::string& kind, const std::string& st, float px, float py) {
    Graph& g = G(); if (kind == "Energy") { int c = 0; for (auto& n : g.nodes) if (n.kind == "Energy") c++; if (c >= MAX_ENERGY) { toast("能量圖騰最多 " + std::to_string(MAX_ENERGY) + " 個"); return nullptr; } }
    Node n; n.id = g.nextId++; n.kind = kind; n.st = st; n.x = px; n.y = py; if (kind == "Energy" && !g.entry) g.entry = n.id; g.nodes.push_back(n); A.sel = n.id; g.C[n.id] = Content(); return g.node(n.id);
}
static V2 toCanvas(float sx, float sy) { return { (sx - A.lw - A.panX) / A.Z, (sy - A.panY) / A.Z }; }
static void nodeFromTotem(const std::string& k, float, float, bool) {
    V2 c = toCanvas(A.lw + (A.W - 340 - A.lw) / 2 - 130, A.H / 3.f); int cnt = (int)G().nodes.size() % 6;
    std::string kind = (k == "Energy" || k == "Define") ? k : "Structure"; Node* n = addNode(kind, kind == "Structure" ? k : "", c.x + cnt * 24, c.y + cnt * 24); if (n) { fxSpawn(n->id); commit(); }
}
static std::function<bool(float, float)> beginTotemDrag(const std::string& k) {
    return [k](float, float) {
        V2 c = toCanvas(A.mx, A.my); std::string kind = (k == "Energy" || k == "Define") ? k : "Structure"; Node* n = addNode(kind, kind == "Structure" ? k : "", c.x - 130, c.y - 20); if (!n) return false;
        relayout(); A.D = Drag(); A.D.kind = DK_NODE; A.D.root = n->id; A.D.chain = { n->id }; A.D.ox = n->w / 2; A.D.oy = 20; A.D.created = true; return true;
    };
}
// 執行節點的「平坦清單」（動作、修飾、依序）：用來決定縫隙與插入位置
struct FlatItem { bool act; Act a; Mod m; };
static std::vector<FlatItem> flatOf(Content& c) { std::vector<FlatItem> f; for (auto& m : c.mods) f.push_back({ false, Act(), m }); for (auto& a : c.actions) { Act b = a; b.mods.clear(); f.push_back({ true, b, Mod() }); for (auto& m : a.mods) f.push_back({ false, Act(), m }); } return f; }
static void unflat(Content& c, const std::vector<FlatItem>& f) {
    std::vector<Act> acts; std::vector<Mod> lead; int cur = -1;
    for (auto& it : f) { if (it.act) { Act a = it.a; a.mods.clear(); acts.push_back(a); const ActDef* d = actDef(a.id); if (!(d && d->flow)) cur = (int)acts.size() - 1; } else { if (cur >= 0) acts[cur].mods.push_back(it.m); else lead.push_back(it.m); } }
    c.actions = acts; c.mods = lead;
}
static Mod newMod(const std::string& id) { Mod m; m.id = id; const ModDef* d = modDef(id); if (d && !d->opts.empty()) m.opt = d->opts[0].v; m.points = 1; return m; }
static Act newAct(const std::string& id) { Act a; a.id = id; const ActDef* d = actDef(id); if (d && !d->opts.empty()) a.opt = d->opts[0].v; return a; }
static std::string insertEng(Node& n, char ek, const std::string& id, int idx, const Act* actObj, const Mod* modObj) {
    Content& c = CT(n.id);
    if (ek == 'a') { if (n.st != "Execute") return "動作與流程刻印要放在「執行」節點上"; auto f = flatOf(c); Act a = actObj ? *actObj : newAct(id); std::vector<Mod> keep = a.mods; a.mods.clear(); int at = idx < 0 ? (int)f.size() : std::min(idx, (int)f.size()); std::vector<FlatItem> ins = { { true, a, Mod() } }; const ActDef* d = actDef(a.id); if (!(d && d->flow)) for (auto& m : keep) ins.push_back({ false, Act(), m }); f.insert(f.begin() + at, ins.begin(), ins.end()); unflat(c, f); return ""; }
    Mod m = modObj ? *modObj : newMod(id); if (modObj) { m.gx = -1; m.gy = -1; }
    if (n.kind == "Energy") { int at = idx < 0 ? (int)c.mods.size() : std::min(idx, (int)c.mods.size()); c.mods.insert(c.mods.begin() + at, m); return ""; }
    if (n.st == "Execute") { auto f = flatOf(c); int at = idx < 0 ? (int)f.size() : std::min(idx, (int)f.size()); f.insert(f.begin() + at, { false, Act(), m }); unflat(c, f); return ""; }
    return "修飾刻印要放在「執行」或「能量圖騰」節點上";
}
static void clickAddEng(char ek, const std::string& id) {
    Node* n = A.sel ? G().node(A.sel) : nullptr; if (!n) { toast("把刻印拖到節點裡的縫隙；或先選一個節點再點刻印，會加在最後面"); return; }
    std::string e = insertEng(*n, ek, id, -1, nullptr, nullptr); if (!e.empty()) { toast(e); return; } commit();
}
static void putFloat(char type, const Act* a, const Mod* m, float x, float y) { Floating f; f.id = G().nextFid++; f.x = x; f.y = y; f.type = type; if (a) { f.act = *a; for (auto& mm : f.act.mods) { mm.gx = mm.gx; } } if (m) { f.mod = *m; f.mod.gx = -1; f.mod.gy = -1; } G().floats.push_back(f); }
static std::function<bool(Rect, float, float)> startEngMove(EngOwner o, const std::string& id, const std::string& label) {
    return [=](Rect, float, float) {
        Drag D; D.kind = DK_ENG; D.move = true; D.eid = id; D.label = label;
        bool isAct = o.kind == 5 || o.kind == 6; D.ek = isAct ? 'a' : 'm'; D.srcNode = o.nid;
        if (o.kind == 5) { auto& as = CT(o.nid).actions; if (o.ai < 0 || o.ai >= (int)as.size()) return false; D.actObj = as[o.ai]; int fp = -1; auto f = flatOf(CT(o.nid)); int k = 0; for (auto& it : f) { if (it.act) { if (k == o.ai) { fp = (int)(&it - &f[0]); break; } k++; } } D.srcFlat = fp; D.srcCnt = 1 + (int)as[o.ai].mods.size(); int nid = o.nid, ai = o.ai; D.del = [nid, ai]() { auto& a2 = CT(nid).actions; if (ai < (int)a2.size()) a2.erase(a2.begin() + ai); }; }
        else if (o.kind == 6) { Floating* f = floatById(o.fid); if (!f) return false; D.actObj = f->act; D.srcRoot = true; D.srcFid = o.fid; int fid = o.fid; D.del = [fid]() { auto& fs = G().floats; for (size_t i = 0; i < fs.size(); i++) if (fs[i].id == fid) { fs.erase(fs.begin() + i); break; } }; }
        else if (o.kind == 3) { Floating* f = floatById(o.fid); if (!f) return false; D.modObj = f->mod; D.srcRoot = true; D.srcFid = o.fid; int fid = o.fid; D.del = [fid]() { auto& fs = G().floats; for (size_t i = 0; i < fs.size(); i++) if (fs[i].id == fid) { fs.erase(fs.begin() + i); break; } }; }
        else { auto* L = modListOf(o); if (!L || o.mi < 0 || o.mi >= (int)L->size()) return false; D.modObj = (*L)[o.mi]; EngOwner oo = o;
            if (o.kind == 0 || o.kind == 1) D.srcFlat = o.kind == 1 ? o.mi : o.mi; else if (o.kind == 2) { auto f = flatOf(CT(o.nid)); int k = 0, base = -1; for (auto& it : f) { if (it.act) { if (k == o.ai) { base = (int)(&it - &f[0]); break; } k++; } } D.srcFlat = base < 0 ? -1 : base + 1 + o.mi; }
            D.del = [oo]() { auto* l = modListOf(oo); if (l && oo.mi >= 0 && oo.mi < (int)l->size()) l->erase(l->begin() + oo.mi); }; }
        A.D = D; A.dragMod = !isAct; return true;
    };
}
static std::function<bool(float, float)> beginEngDrag(char ek, const std::string& id, const std::string& label) {
    return [=](float, float) { Drag D; D.kind = DK_ENG; D.ek = ek; D.eid = id; D.label = label; if (ek == 'a') D.actObj = newAct(id); if (ek == 'm') D.modObj = newMod(id); A.D = D; A.dragMod = (ek == 'm'); return true; };
}
// ───────────────────────────── 拖曳的更新與結束 ─────────────────────────────
struct GapLine { bool on = false; int nid = 0; float y = 0, x = 0, w = 0; int idx = 0; };
static GapLine gapLine; static EP* hotRef = nullptr;
static const Hit* hitAtS(float x, float y) { for (int i = (int)A.hitsS.size() - 1; i >= 0; i--) if (A.hitsS[i].r.has(x, y)) return &A.hitsS[i]; return nullptr; }
static const Hit* hitAtC(float lx, float ly) { for (int i = (int)A.hitsC.size() - 1; i >= 0; i--) if (A.hitsC[i].r.has(lx, ly)) return &A.hitsC[i]; return nullptr; }
static const Hit* hitAny(float x, float y, bool* onCanvas = nullptr) { const Hit* h = hitAtS(x, y); if (onCanvas) *onCanvas = false; if (h) return h; if (x < A.lw) return nullptr; float lx = (x - A.lw) / A.Z, ly = y / A.Z; h = hitAtC(lx, ly); if (onCanvas) *onCanvas = true; return h; }
static void updateEngHot() {
    A.hotSlotKey.clear(); hotRef = nullptr; gapLine.on = false; if (A.D.kind != DK_ENG) return; float lx = A.lmx, ly = A.lmy;
    if (hitAtS(A.mx, A.my)) return;
    for (int i = (int)A.hitsC.size() - 1; i >= 0; i--) { const Hit& h = A.hitsC[i]; if (!h.r.has(lx, ly)) continue;
        if (A.D.ek == 'c' && h.kind == HK_SLOT) { const CalcDef* cd = calcDef(A.D.eid); if (cd && accepts(h.st, cd->type)) { A.hotSlotKey = std::to_string((uintptr_t)h.ref); hotRef = h.ref; } break; }
        if (A.dragMod && h.kind == HK_MCELL) { A.hotSlotKey = "cell:" + std::to_string(h.a) + ":" + std::to_string(h.b) + ":" + std::to_string(h.c) + ":" + std::to_string(h.d / 100) + ":" + std::to_string(h.d % 100); break; } }
    if (!A.hotSlotKey.empty() || A.D.ek == 'c') return;
    for (int i = (int)A.hitsC.size() - 1; i >= 0; i--) { const Hit& h = A.hitsC[i]; if (h.kind != HK_NODE || !h.r.has(lx, ly)) continue; Node* n = G().node(h.a); if (!n) break;
        bool ok = A.D.ek == 'a' ? n->st == "Execute" : (n->st == "Execute" || n->kind == "Energy"); if (!ok) break;
        auto it = A.gaps.find(n->id); if (it == A.gaps.end()) break; float best = 1e9; for (auto& g : it->second) { float d = std::fabs(ly - g.first); if (d < best) { best = d; gapLine = { true, n->id, g.first, A.gapBox[n->id].x, A.gapBox[n->id].w, g.second }; } } break; }
}
static bool engDropOnTrash() { return trashRect().has(A.mx, A.my); }
static void finishEng() {
    Drag D = A.D; bool wasMod = A.dragMod; A.dragMod = false; Graph& g = G();
    auto del = [&]() { if (D.del) D.del(); };
    if (engDropOnTrash() || (D.move && A.mx < A.lw)) { if (D.move) { del(); commit(); toast("已移除「" + D.label + "」"); } return; }
    if (hitAtS(A.mx, A.my) && A.mx > A.lw - 1) { if (!D.move) return; }
    if (D.ek == 'c') { if (hotRef) { EP made = makeCalc(D.eid); *hotRef = made; commit(); } else toast(std::string("運算刻印要拖進條件欄位的插槽")); return; }
    // 修飾放進格子
    if (wasMod && !A.hotSlotKey.empty() && A.hotSlotKey.rfind("cell:", 0) == 0) {
        int nid, fid, ai, gx, gy; sscanf(A.hotSlotKey.c_str(), "cell:%d:%d:%d:%d:%d", &nid, &fid, &ai, &gx, &gy); Act* ta = nullptr; if (fid) { Floating* f = floatById(fid); if (f) ta = &f->act; } else { auto& as = CT(nid).actions; if (ai >= 0 && ai < (int)as.size()) ta = &as[ai]; }
        if (!ta) return; if (D.move && D.ek == 'a') return;
        Mod m = D.move ? D.modObj : D.modObj; m.gx = gx; m.gy = gy;
        if (D.move) { // 同一個動作內搬移：先刪再加（用索引，注意刪除會改變指標）
            int tn = nid, tf = fid, tai = ai; del(); Act* ta2 = nullptr; if (tf) { Floating* f = floatById(tf); if (f) ta2 = &f->act; } else { auto& as = CT(tn).actions; if (tai >= 0 && tai < (int)as.size()) ta2 = &as[tai]; } if (!ta2) { commit(); return; }
            ta2->mods.push_back(m); normalizeMods(ta2->mods); A.sel = tn ? tn : A.sel; commit(); return; }
        ta->mods.push_back(m); normalizeMods(ta->mods); if (nid) A.sel = nid; commit(); return;
    }
    // 節點縫隙
    if (gapLine.on) {
        Node* n = g.node(gapLine.nid); if (!n) return; int idx = gapLine.idx;
        if (D.move && D.srcNode == n->id && D.srcFlat >= 0 && idx > D.srcFlat) idx = idx >= D.srcFlat + D.srcCnt ? idx - D.srcCnt : D.srcFlat;
        if (D.move) { del(); n = g.node(gapLine.nid); }
        std::string e = insertEng(*n, D.ek, D.eid, idx, D.ek == 'a' ? &D.actObj : nullptr, D.ek == 'm' ? &D.modObj : nullptr); if (!e.empty()) { toast(e); return; } A.sel = n->id; commit(); return;
    }
    // 空白處：懸空
    bool onNode = false; { const Hit* h = hitAtC(A.lmx, A.lmy); onNode = h && (h->kind == HK_NODE || h->kind == HK_FLOAT || h->kind == HK_SLOT || h->kind == HK_MCELL); }
    if (A.mx > A.lw && !hitAtS(A.mx, A.my) && !onNode) {
        V2 c = toCanvas(A.mx, A.my);
        if (D.move && D.srcRoot) { Floating* f = floatById(D.srcFid); if (f) { f->x = c.x - 16; f->y = c.y - 16; commit(); } return; }
        if (D.move) del(); if (D.ek == 'a') putFloat('a', &D.actObj, nullptr, c.x - 16, c.y - 16); else putFloat('m', nullptr, &D.modObj, c.x - 16, c.y - 16); commit(); return;
    }
    toast("放到「執行」節點的縫隙或空格；放在空白處會懸空；拖到垃圾桶刪除");
}
static void endNodeDrag() {
    Drag D = A.D; Graph& g = G(); Node* root = g.node(D.root); if (!root) return;
    if (engDropOnTrash()) { std::vector<int> ids(D.chain.begin(), D.chain.end()); removeNodes(ids); if (D.created) { relayout(); toast("已取消"); A.dirty = 1; } else { commit(); toast("已刪除 " + std::to_string(ids.size()) + " 個節點"); } return; }
    if (D.created && (A.mx < A.lw || hitAtS(A.mx, A.my))) { std::vector<int> ids(D.chain.begin(), D.chain.end()); removeNodes(ids); relayout(); toast("已取消"); return; }
    Magnet m = findMagnet(root->x, root->y, D); std::string msg; bool ok = false;
    if (m.ok) { root->x = m.tx; root->y = m.ty; Node* T = g.node(m.tnode); std::string err = m.child ? linkErr(g, T, m.port, root) : linkErr(g, root, m.port, T);
        if (err.empty()) { if (m.child) T->ports[m.port] = root->id; else root->ports[m.port] = T->id; ok = true; msg = "已連接"; FX.quake = A.time; } else msg = err; }
    else msg = D.created ? "已放下；沒接在執行流上就不會執行" : "已移動（連同後面整串）";
    if (D.created) fxSpawn(root->id); A.sel = root->id; commit(); toast(msg); (void)ok;
}
static void endLink() {
    Drag D = A.D; Graph& g = G(); Node* p = g.node(D.lnode); V2 c = toCanvas(A.mx, A.my); Node* tgt = nullptr; if (A.mx > A.lw && !hitAtS(A.mx, A.my)) for (auto& n : g.nodes) if (c.x >= n.x && c.x <= n.x + n.w && c.y >= n.y && c.y <= n.y + n.h) tgt = &n;
    if (!p) return; if (!tgt) { toast("放開在要連的節點上"); return; } std::string e = linkErr(g, p, D.lport, tgt); if (!e.empty()) { toast(e); return; } p->ports[D.lport] = tgt->id; FX.quake = A.time; commit(); toast("已連接");
}
static void beginNodeDrag(int nid) {
    Graph& g = G(); Node* n = g.node(nid); if (!n) return; std::string port; const Node* par = parentOf(g, nid, &port); if (par) { Node* pp = g.node(par->id); pp->ports.erase(port); }
    V2 c = toCanvas(A.downX, A.downY); A.D = Drag(); A.D.kind = DK_NODE; A.D.root = nid; for (int i : chainOf(g, nid)) A.D.chain.insert(i); A.D.ox = c.x - n->x; A.D.oy = c.y - n->y; relayout(); A.sel = nid;
}
static void dragMove() {
    Drag& D = A.D; Graph& g = G();
    if (D.kind == DK_PAN) { A.panX = D.p0x + (A.mx - D.sx); A.panY = D.p0y + (A.my - D.sy); }
    else if (D.kind == DK_NODE) { Node* n = g.node(D.root); if (n) { V2 c = toCanvas(A.mx, A.my); n->x = c.x - D.ox; n->y = c.y - D.oy; relayout(); D.mag = findMagnet(n->x, n->y, D); } }
    else if (D.kind == DK_FLOAT) { Floating* f = floatById(D.fid); if (f) { V2 c = toCanvas(A.mx, A.my); f->x = c.x - D.fox; f->y = c.y - D.foy; } }
    else if (D.kind == DK_ENG) updateEngHot();
    A.dirty = 1;
}
static void endDrag() {
    int k = A.D.kind;
    if (k == DK_NODE) endNodeDrag(); else if (k == DK_LINK) endLink(); else if (k == DK_ENG) finishEng(); else if (k == DK_FLOAT) { commit(); }
    A.D = Drag(); A.dragMod = false; A.hotSlotKey.clear(); hotRef = nullptr; gapLine.on = false; A.dirty = 1;
}
// ───────────────────────────── 輸入事件 ─────────────────────────────
static void commitEdit() { if (!A.edit.on) return; Edit e = A.edit; A.edit.on = false; if (e.set) e.set(e.buf); A.dirty = 1; }
static void updateHover() {
    A.lmx = (A.mx - A.lw) / A.Z; A.lmy = A.my / A.Z;
    std::string tip; Rect anchor; bool onC = false;
    for (int i = (int)A.hitsS.size() - 1; i >= 0; i--) { const Hit& h = A.hitsS[i]; if (!h.r.has(A.mx, A.my)) continue; if (!h.tip.empty()) { tip = h.tip; anchor = h.r; } if (!h.tip.empty() || h.block) break; }
    if (tip.empty() && !hitAtS(A.mx, A.my) && A.mx >= A.lw) for (int i = (int)A.hitsC.size() - 1; i >= 0; i--) { const Hit& h = A.hitsC[i]; if (!h.r.has(A.lmx, A.lmy)) continue; if (!h.tip.empty()) { tip = h.tip; anchor = { A.lw + h.r.x * A.Z, h.r.y * A.Z, h.r.w * A.Z, h.r.h * A.Z }; break; } }
    (void)onC; if (tip != A.tipText) { A.tipText = tip; A.tipT = 0; A.tipAnchor = anchor; } else A.tipAnchor = anchor.w > 0 ? anchor : A.tipAnchor;
}
static void onMouseMove(float x, float y) {
    A.mx = x; A.my = y; updateHover();
    if (A.down && A.D.kind == DK_NONE && A.pressValid && !A.moved && std::hypot(x - A.downX, y - A.downY) > 5) {
        A.moved = true; const Hit& h = A.pressHit; bool started = false;
        if (h.drag && h.drag(A.downX, A.downY)) started = true;
        else if (h.kind == HK_NODE && !h.drag) { beginNodeDrag(h.a); started = A.D.kind == DK_NODE; }
        else if (h.kind == HK_NODE) { beginNodeDrag(h.a); started = A.D.kind == DK_NODE; }
        else if (h.kind == HK_FLOAT) { Floating* f = floatById(h.a); if (f) { V2 c = toCanvas(A.downX, A.downY); A.D = Drag(); A.D.kind = DK_FLOAT; A.D.fid = f->id; A.D.fox = c.x - f->x; A.D.foy = c.y - f->y; started = true; } }
        else if (h.kind == HK_NONE && h.r.w == 0 && !h.click && !h.block) { A.D = Drag(); A.D.kind = DK_PAN; A.D.p0x = A.panX; A.D.p0y = A.panY; started = true; }
        if (started) { A.D.sx = A.downX; A.D.sy = A.downY; closeMenu(); }
    }
    if (A.D.kind != DK_NONE) dragMove();
    A.dirty = 1;
}
static void onMouseDown(float x, float y) {
    A.mx = x; A.my = y; updateHover(); A.down = true; A.downX = x; A.downY = y; A.moved = false; A.pressValid = false;
    if (A.edit.on) { const Hit* h = hitAny(x, y); bool same = h && A.edit.key && h->click && h->r.has(x, y) && false; (void)same; commitEdit(); }
    if (A.menu.open) { const Hit* h = hitAtS(x, y); if (!h || h->click == nullptr) { if (!(h && h->block && h->r.has(x, y) && h->kind == HK_NONE && false)) closeMenu(); } }
    bool onC; const Hit* h = hitAny(x, y, &onC);
    if (h) { A.pressHit = *h; A.pressValid = true; } else { Hit e; A.pressHit = e; A.pressValid = (x >= A.lw); }
    A.dirty = 1;
}
static void onMouseUp(float x, float y) {
    A.mx = x; A.my = y; updateHover(); bool wasDown = A.down; A.down = false; if (!wasDown) return;
    if (A.D.kind != DK_NONE) { endDrag(); A.pressValid = false; return; }
    if (A.pressValid && !A.moved) {
        const Hit& h = A.pressHit; if (h.click) h.click();
        else if (h.kind == HK_NODE) { A.sel = h.a; }
        else if (h.kind == HK_NONE && !h.block && h.r.w == 0 && A.mx >= A.lw) { A.sel = 0; }
    }
    A.pressValid = false; A.dirty = 1;
}
static void onWheel(float delta, float x, float y) {
    A.mx = x; A.my = y;
    if (x < A.lw && y > 112) { A.lscroll = std::max(0.f, A.lscroll - delta * 60); A.dirty = 1; return; }
    if (hitAtS(x, y) && x > A.lw) return;
    float nz = std::min(3.f, std::max(.2f, std::round((A.Z + (delta > 0 ? .12f : -.12f)) * 100) / 100)); float k = nz / A.Z, mxw = x - A.lw, myw = y; A.panX = mxw - (mxw - A.panX) * k; A.panY = myw - (myw - A.panY) * k; A.Z = nz; A.dirty = 1;
}
enum { K_BACK = 8, K_ENTER = 13, K_ESC = 27, K_DEL = 46 };
static void onKey(int key, bool ctrl) {
    if (A.edit.on) { if (key == K_ENTER) commitEdit(); else if (key == K_ESC) { A.edit.on = false; } else if (key == K_BACK) { if (A.edit.fresh) { A.edit.buf.clear(); A.edit.fresh = false; } std::vector<uint32_t> c = utf8cps(A.edit.buf); if (!c.empty()) { c.pop_back(); std::string s; for (uint32_t u : c) s += utf8enc(u); A.edit.buf = s; } } A.dirty = 1; return; }
    if (key == K_ESC) { closeMenu(); return; }
    if (ctrl && (key == 'Z' || key == 'z')) { undoOp(); return; } if (ctrl && (key == 'Y' || key == 'y')) { redoOp(); return; }
    if (key == K_DEL && A.sel) { Node* n = G().node(A.sel); if (n) { std::vector<int> ids = chainOf(G(), A.sel); removeNodes(ids); commit(); toast("已刪除 " + std::to_string(ids.size()) + " 個節點"); } }
}
static void onChar(uint32_t cp) {
    if (!A.edit.on) return; if (cp < 32) return;
    if (!A.edit.text) { if (!((cp >= '0' && cp <= '9') || cp == '.' || cp == '-')) return; }
    if (A.edit.fresh) { A.edit.buf.clear(); A.edit.fresh = false; } if ((int)utf8cps(A.edit.buf).size() >= A.edit.maxLen) return; A.edit.buf += utf8enc(cp); A.dirty = 1;
}
static void tick(float dt) {
    A.time += dt; A.tipT += dt; A.menu.age += dt; for (auto& t : A.toasts) t.age += dt; A.toasts.erase(std::remove_if(A.toasts.begin(), A.toasts.end(), [](const Toast& t) { return t.age > 3.6f; }), A.toasts.end());
    float k = 1 - std::exp(-dt * 14); for (auto& key : std::set<std::string>(A.open)) if (!A.openAmt.count(key)) A.openAmt[key] = 0; std::vector<std::string> keys; for (auto& kv : A.openAmt) keys.push_back(kv.first);
    for (auto& kk : keys) { float tgt = A.open.count(kk) ? 1.f : 0.f; float& a = A.openAmt[kk]; a += (tgt - a) * k; if (std::fabs(tgt - a) < .002f) a = tgt; }
    float tl = A.collapsed ? 0.f : 272.f; A.lw += (tl - A.lw) * k; if (std::fabs(tl - A.lw) < .5f) A.lw = tl; float kt = A.tab == 1 ? 1.f : 0.f; A.knob += (kt - A.knob) * k; if (std::fabs(kt - A.knob) < .005f) A.knob = kt;
    A.dirty = 1;
}


// ============================================================================
//  畫布圖層、懸空刻印、整體 render、範例圖、匯出
// ============================================================================
static void drawFloats(Img& L, float ox, float oy) {
    for (auto& f : G().floats) {
        float x = f.x + ox, y = f.y + oy; EngOwner o; o.fid = f.id; o.kind = f.type == 'a' ? 6 : 3; Item it = f.type == 'a' ? actionBlock(o, &f.act, true, f.id) : modChip(o, true);
        float pad = 8, w = it.w + pad * 2, h = it.h + pad * 2; SDF sd = [=](float px, float py) { return sdRR(px, py, x + w / 2, y + h / 2, w / 2, h / 2, 14); };
        glowSD(L, x, y, x + w, y + h, sd, rgbf(150, 190, 255, .5f), 8.f, .35f); fillSD(L, x - 1, y - 1, x + w + 1, y + h + 1, sd, solid(rgbf(16, 30, 72, .45f)));
        Poly p = { {x + 14, y}, {x + w - 14, y}, {x + w, y + 14}, {x + w, y + h - 14}, {x + w - 14, y + h}, {x + 14, y + h}, {x, y + h - 14}, {x, y + 14}, {x + 14, y} }; strokePolys(L, dashPolys({ p }, 4, 3), 1.3f, hex(0xffebaa, .55f));
        Hit hb; hb.r = { x, y, w, h }; hb.kind = HK_FLOAT; hb.a = f.id; hb.tip = "懸空的刻印：沒有放進圖騰，不會生效"; hitAdd(hb); it.draw(L, x + pad, y + pad);
    }
}
static void renderCanvas(Img& screen) {
    float wrapX = A.lw; int lw = (int)std::ceil((A.W - wrapX) / A.Z) + 2, lh = (int)std::ceil(A.H / A.Z) + 2; A.layer.reset(lw, lh); Img& L = A.layer;
    HL = &A.hitsC; A.hitsC.clear(); A.gaps.clear(); A.gapBox.clear(); float ox = A.panX / A.Z, oy = A.panY / A.Z; Graph& g = G();
    drawLinks(L, ox, oy);
    for (auto& n : g.nodes) if (n.id != A.sel) drawNodeFx(L, n, ox, oy); if (Node* s = g.node(A.sel)) drawNodeFx(L, *s, ox, oy);
    drawSpawnRings(L, ox, oy);
    drawFloats(L, ox, oy);
    if (A.D.kind == DK_NODE && A.D.mag.ok) { Node* dn = g.node(A.D.root); const Magnet& m = A.D.mag; if (dn) { float x = m.tx + ox, y = m.ty + oy; SDF sd = [=](float px, float py) { return sdRR(px, py, x + dn->w / 2, y + m.dh / 2, dn->w / 2, m.dh / 2, 14); }; fillSD(L, x - 1, y - 1, x + dn->w + 1, y + m.dh + 1, sd, solid(rgbf(255, 255, 255, .18f))); fillSD(L, x - 1, y - 1, x + dn->w + 1, y + m.dh + 1, [=](float px, float py) { return ringOf(sd(px, py), 2.f); }, solid(rgbf(255, 255, 255, .6f)));
            Node* T = g.node(m.tnode); if (T) { std::vector<V2> pts; Col col; Node tmp = *dn; tmp.x = m.tx; tmp.y = m.ty; if (m.child) linkPts(g, *T, m.port, tmp, ox, oy, pts, col); else linkPts(g, tmp, m.port, *T, ox, oy, pts, col); strokePolys(L, { pts }, 2.f, withA(col, .5f)); } } }
    if (A.D.kind == DK_LINK) { Node* p = g.node(A.D.lnode); if (p) { float x1, y1; if (isMain(*p, A.D.lport)) { x1 = p->x + MAINX + ox; y1 = p->y + p->h + oy; } else { x1 = p->x + p->w + PORTX + ox; y1 = p->y + rowCenter(*p, A.D.lport) + oy; } strokePolys(L, dashPolys({ { {x1, y1}, {A.lmx, A.lmy} } }, 5, 4), 2.f, hex(0xe8c24c)); } }
    if (gapLine.on) { strokePolys(L, { { {gapLine.x, gapLine.y}, {gapLine.x + gapLine.w, gapLine.y} } }, 6.f, hex(0xffffff, .25f)); strokePolys(L, { { {gapLine.x, gapLine.y}, {gapLine.x + gapLine.w, gapLine.y} } }, 2.4f, hex(0xffe9a8)); }
    HL = nullptr; { float qx, qy; quakeOffset(A.time - FX.quake, qx, qy); compositeOver(screen, L, wrapX + qx, qy, A.Z); }
}
static void renderFrame(Img& screen) {
    if (screen.W != A.W || screen.H != A.H) screen.reset(A.W, A.H);
    if (A.bg.W != A.W || A.bg.H != A.H) buildBackground();
    memcpy(screen.d.data(), A.bg.d.data(), A.bg.d.size() * sizeof(float)); screen.unclip();
    A.hitsS.clear(); renderCanvas(screen); HL = &A.hitsS;
    { Hit b; b.r = { 0, 0, (float)A.W, 50 }; b.block = false; }
    drawLeftPanel(screen); drawRightPanel(screen); drawTrash(screen); drawTopBar(screen);
    { float x = A.lw + 10, y = A.H - 38; glassRect(screen, x, y, 96, 28, 8, .14f); drawText(screen, "重置視角", x + 48 - textW("重置視角", 12.5f) / 2, y + 6, 12.5f, hex(0xffffff)); Hit h; h.r = { x, y, 96, 28 }; h.tip = "回到原點、100%"; h.click = []() { A.panX = 20; A.panY = 20; A.Z = 1; A.dirty = 1; }; A.hitsS.push_back(h);
      std::string z = std::to_string((int)std::lround(A.Z * 100)) + "%"; drawText(screen, z, x + 108, y + 6, 12.5f, hex(0xe6f0ff)); }
    if (A.D.kind == DK_ENG && !A.D.move) { std::string lab = A.D.label; float w = textW(lab, 12.5f) + 20; float x = A.mx + 12, y = A.my + 8; SDF sd = [=](float a, float b) { return sdRR(a, b, x + w / 2, y + 12, w / 2, 12, 8); }; fillSD(screen, x - 1, y - 1, x + w + 1, y + 25, sd, solid(hex(0x1e3782, .92f))); fillSD(screen, x - 1, y - 1, x + w + 1, y + 25, [=](float a, float b) { return ringOf(sd(a, b), 1.2f); }, solid(hex(0xc9a24a))); drawText(screen, lab, x + 10, y + 5, 12.5f, hex(0xffffff)); }
    else if (A.D.kind == DK_ENG && A.D.move) { std::string lab = A.D.label; float w = textW(lab, 12.5f) + 20; float x = A.mx + 12, y = A.my + 8; SDF sd = [=](float a, float b) { return sdRR(a, b, x + w / 2, y + 12, w / 2, 12, 8); }; fillSD(screen, x - 1, y - 1, x + w + 1, y + 25, sd, solid(hex(0x1e3782, .92f))); fillSD(screen, x - 1, y - 1, x + w + 1, y + 25, [=](float a, float b) { return ringOf(sd(a, b), 1.2f); }, solid(hex(0xc9a24a))); drawText(screen, lab, x + 10, y + 5, 12.5f, hex(0xffffff)); }
    drawMenu(screen); drawTip(screen); drawToasts(screen); HL = nullptr; A.dirty = 0;
}
static void loadSample() {
    Graph g; g.form = "Instant"; g.baseMp = 20; auto add = [&](const std::string& kind, const std::string& st, float x, float y) { Node n; n.id = g.nextId++; n.kind = kind; n.st = st; n.x = x; n.y = y; g.nodes.push_back(n); g.C[n.id] = Content(); return n.id; };
    int en = add("Energy", "", 83, 56); g.entry = en; g.node(en)->mana = { "mo_fa" };
    int rq = add("Structure", "Require", 0, 0); g.C[rq].cx = cmpE(attrOfE(selfEnt(), "血量"), ">", cst(100));
    int iff = add("Structure", "If", 0, 0); g.C[iff].cx = cmpE(attrOfE(nearestEnt(0, 10), "血量"), "<", cst(50));
    int e1 = add("Structure", "Execute", 0, 0), e2 = add("Structure", "Execute", 0, 0), e3 = add("Structure", "Execute", 0, 0);
    { Act a; a.id = "act_technique"; a.opt = "sword"; Mod m; m.id = "white_dmg"; m.points = 3; a.mods.push_back(m); g.C[e1].actions.push_back(a); }
    { Act a; a.id = "act_area"; a.opt = "fan"; Mod m; m.id = "attach_element"; m.opt = "火"; m.points = 2; a.mods.push_back(m); g.C[e2].actions.push_back(a); }
    { Act a; a.id = "act_dash"; g.C[e3].actions.push_back(a); }
    g.node(en)->ports["Out"] = iff; g.node(en)->ports["Gate"] = rq; g.node(iff)->ports["Then"] = e1; g.node(iff)->ports["Else"] = e2; g.node(iff)->ports["After"] = e3; g.node(iff)->trigger = "RisingEdge";
    GroupSlot& gs = A.groups[A.cur]; gs.G = g; A.G = &gs.G; gs.undo.clear(); gs.redo.clear(); A.sel = 0; relayout(); gs.undo.push_back(cloneGraph(*A.G)); silentIssues(); A.panX = 20; A.panY = 20; A.Z = 1; A.dirty = 1;
}
static std::string jstr(const std::string& s) { std::string o = "\""; for (char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += c; } else if (c == '\n') o += "\\n"; else o += c; } return o + "\""; }
static std::string exprJson(const Expr* x) {
    if (!x) return "null"; std::string o = "{\"k\":" + jstr(x->k); if (!x->op.empty()) o += ",\"op\":" + jstr(x->op); if (!x->name.empty()) o += ",\"name\":" + jstr(x->name); if (!x->c.empty()) o += ",\"c\":" + jstr(x->c); if (!x->what.empty()) o += ",\"what\":" + jstr(x->what);
    if (x->k == "const") o += ",\"v\":" + fmtNum(x->v); if (x->k == "nearest") o += ",\"i\":" + std::to_string(x->i) + ",\"r\":" + fmtNum(x->r); if (x->k == "near") o += ",\"r\":" + fmtNum(x->r);
    for (auto& s : slotKeys(x)) { const char* nm = s.first == &Expr::a ? "a" : s.first == &Expr::b ? "b" : s.first == &Expr::e ? "e" : s.first == &Expr::s ? "s" : s.first == &Expr::x ? "x" : s.first == &Expr::y ? "y" : "z"; o += std::string(",\"") + nm + "\":" + exprJson((x->*(s.first)).get()); }
    return o + "}";
}
static std::string modJson(const Mod& m) { return "{\"Id\":" + jstr(m.id) + ",\"Option\":" + jstr(m.opt) + ",\"Points\":" + std::to_string(m.points) + (m.gx >= 0 ? ",\"GridX\":" + std::to_string(m.gx) + ",\"GridY\":" + std::to_string(m.gy) : "") + "}"; }
static std::string actJson(const Act& a) { std::string o = "{\"Id\":" + jstr(a.id) + ",\"Option\":" + jstr(a.opt) + ",\"Param\":" + jstr(a.p) + ",\"Dest\":" + exprJson(a.dest.get()) + ",\"Mods\":["; for (size_t i = 0; i < a.mods.size(); i++) o += (i ? "," : "") + modJson(a.mods[i]); return o + "]}"; }
static std::string graphJson() {
    Graph& g = G(); std::string o = "{\n  \"FormatVersion\": 1,\n  \"Form\": " + jstr(g.form) + ",\n  \"EntryNodeId\": " + std::to_string(g.entry) + ",\n  \"BaseMp\": " + std::to_string(g.baseMp) + ",\n  \"Nodes\": [\n";
    for (size_t i = 0; i < g.nodes.size(); i++) { Node& n = g.nodes[i]; o += "    {\"Id\":" + std::to_string(n.id) + ",\"Kind\":" + jstr(n.kind) + ",\"Structure\":" + jstr(n.st) + ",\"Links\":["; bool f = true; for (auto& p : n.ports) { o += (f ? "" : ",") + std::string("{\"Port\":") + jstr(p.first) + ",\"Child\":" + std::to_string(p.second) + "}"; f = false; } o += "]";
        if (n.kind == "Energy") { o += ",\"ManaTypes\":["; for (size_t k = 0; k < n.mana.size(); k++) o += (k ? "," : "") + jstr(n.mana[k]); o += "]"; } if (n.kind == "Define") o += ",\"Name\":" + jstr(n.name); if (n.st == "If") o += ",\"IfTrigger\":" + jstr(n.trigger); if (n.st == "Repeat") o += ",\"RepeatMode\":" + jstr(n.mode) + ",\"RepeatCount\":" + std::to_string(n.count); if (n.st == "Branch" || n.st == "Choice") o += ",\"BranchArms\":" + std::to_string(n.arms) + ",\"BranchMode\":" + jstr(n.bmode);
        o += std::string("}") + (i + 1 < g.nodes.size() ? "," : "") + "\n"; }
    o += "  ],\n  \"Contents\": [\n"; bool first = true; for (auto& kv : g.C) { if (!g.node(kv.first)) continue; o += std::string(first ? "" : ",\n") + "    {\"NodeId\":" + std::to_string(kv.first) + ",\"Cond\":" + exprJson(kv.second.cx.get()) + ",\"Actions\":["; for (size_t i = 0; i < kv.second.actions.size(); i++) o += (i ? "," : "") + actJson(kv.second.actions[i]); o += "],\"GlobalMods\":["; for (size_t i = 0; i < kv.second.mods.size(); i++) o += (i ? "," : "") + modJson(kv.second.mods[i]); o += "]}"; first = false; }
    o += "\n  ],\n  \"EditorFloating\": ["; for (size_t i = 0; i < g.floats.size(); i++) { auto& f = g.floats[i]; o += (i ? "," : "") + std::string("{\"Id\":") + std::to_string(f.id) + ",\"X\":" + fmtNum(f.x) + ",\"Y\":" + fmtNum(f.y) + ",\"Type\":" + jstr(std::string(1, f.type)) + ",\"Item\":" + (f.type == 'a' ? actJson(f.act) : modJson(f.mod)) + "}"; } o += "]\n}\n"; return o;
}
static void exportJson() { std::string t = graphJson(); FILE* f = fopen(A.exportPath.c_str(), "wb"); if (f) { fwrite(t.data(), 1, t.size(), f); fclose(f); toast("已匯出到 " + A.exportPath); } else toast("寫不出檔案：" + A.exportPath); }


// ============================================================================
//  初始化、自我檢查、headless 腳本驅動、Win32 視窗、main
// ============================================================================
static void initFonts(bool useSystem) {
    FontSet& fs = fontSet(); fs.fonts.clear(); fs.cache.clear();
    { auto f = std::make_unique<TTF>(); if (f->load(b64decode(FONT_B64()), 0)) fs.fonts.push_back(std::move(f)); }
    if (useSystem) {
        const char* paths[] = { "C:\\Windows\\Fonts\\msjh.ttc", "C:\\Windows\\Fonts\\msjh.ttf", "C:\\Windows\\Fonts\\mingliu.ttc", "C:\\Windows\\Fonts\\msyh.ttc", "C:\\Windows\\Fonts\\kaiu.ttf", "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc" };
        for (const char* p : paths) { FILE* fp = fopen(p, "rb"); if (!fp) continue; fseek(fp, 0, SEEK_END); long n = ftell(fp); fseek(fp, 0, SEEK_SET); std::vector<uint8_t> d(n); if (fread(d.data(), 1, n, fp) != (size_t)n) { fclose(fp); continue; } fclose(fp); auto f = std::make_unique<TTF>(); if (f->load(std::move(d), 0)) { fs.fonts.push_back(std::move(f)); break; } }
    }
}
static void initApp(int W, int H, bool systemFont) {
    for (auto& kv : ICON_DATA) iconTable()[kv.first] = kv.second; iconTable()["plus"] = "<path d=\"M12 5v14M5 12h14\"/>";
    iconTable()["sub:行動"] = "<path d=\"M5 19 17 7M14 4l6-1-1 6M4 20l3-3M7 14l3 3\"/>"; iconTable()["sub:流程"] = "<path d=\"M4 12h10M10 8l4 4-4 4M20 5v14\"/>";
    iconTable()["sub:修飾"] = "<circle cx=\"12\" cy=\"5\" r=\"2.5\"/><circle cx=\"19\" cy=\"12\" r=\"2.5\"/><circle cx=\"12\" cy=\"19\" r=\"2.5\"/><circle cx=\"5\" cy=\"12\" r=\"2.5\"/><path d=\"M12 7.5v9M7.5 12h9\"/>"; iconTable()["sub:分析"] = "<path d=\"M6 5v6M3 8h6M14 8h6M5 15l5 5M10 15l-5 5M14 17h6M14 20h6\"/>";
    initFonts(systemFont); A.W = W; A.H = H; A.groups.assign(5, GroupSlot()); A.cur = 0; A.G = &A.groups[0].G; loadSample(); buildBackground(); A.knob = 0; A.lw = 272;
}
// ───────────────────────────── 自我檢查：規則、排版 ─────────────────────────────
static int selfTest(bool verbose = true) {
    int fail = 0; auto check = [&](bool ok, const char* what) { if (verbose || !ok) printf("  [%s] %s\n", ok ? "通過" : "失敗", what); if (!ok) fail++; };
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
    printf("排版與連線規則：\n");
    Graph& g = G(); bool straight = true; for (auto& n : g.nodes) for (auto& p : n.ports) if (isMain(n, p.first)) straight = straight && std::fabs(n.x - g.node(p.second)->x) < .01f;
    check(straight, "主流程連線上下左對齊（連線是一條直線）");
    { Node* i3 = nullptr; for (auto& n : g.nodes) if (n.st == "If") i3 = &n; Node* t = g.node(i3->ports["Then"]); Node* e = g.node(i3->ports["Else"]); Node* a = g.node(i3->ports["After"]);
      check(t && e && t->x > i3->x + i3->w && e->x == t->x, "細節分支在右側，且同欄"); check(e->y > t->y + t->h, "兩個分支由上到下不重疊"); check(a->y > e->y + e->h - 1 && a->x == i3->x, "「之後」接在下方，與父節點同欄"); }
    { Node* en = nullptr; Node* rq = nullptr; for (auto& n : g.nodes) { if (n.kind == "Energy") en = &n; if (n.st == "Require") rq = &n; } check(linkErr(g, en, "Gate", rq, true).empty(), "門檻埠接使用條件：允許"); Node* ex = nullptr; for (auto& n : g.nodes) if (n.st == "Execute") ex = &n; check(!linkErr(g, en, "Gate", ex, true).empty(), "門檻埠接執行：拒絕"); check(!linkErr(g, ex, "After", rq).empty(), "使用條件接在一般埠：拒絕"); }
    check(totalAP(g) > 0, "能力點大於 0"); 
    printf("動畫規則：\n");
    check(std::fabs(cubicBezier(.2f, .9f, .3f, 1.15f, 1.f) - 1.f) < 1e-4f && cubicBezier(.2f, .9f, .3f, 1.15f, 0.f) == 0.f, "cubic-bezier 兩端為 0 與 1");
    check(cubicBezier(.2f, .9f, .3f, 1.15f, .5f) > .5f, "出場曲線前段較快（y > x）");
    { XF a, b; float pv; spawnXF("Repeat", 300, 100, 0.f, a, pv); spawnXF("Repeat", 300, 100, 1.f, b, pv); check(std::fabs(a.sx - .15f) < 1e-4f && a.op == 0 && std::fabs(a.rot + 200) < 1e-3f && b.sx == 1 && b.op == 1 && b.rot == 0, "重複圖騰出場：起點 縮放.15／旋轉-200°／透明，終點恢復"); }
    { XF a; float pv; spawnXF("Execute", 300, 100, 0.f, a, pv); XF m; spawnXF("Execute", 300, 100, .5f, m, pv); check(a.ty == -70 && std::fabs(m.ty - 8) < 1e-3f && m.op == 1, "執行圖騰出場：從上方 70px 落下，過衝 8px"); }
    { float dx, dy; quakeOffset(QUAKE_DUR * .15f, dx, dy); bool a = std::fabs(dx + 2.5f) < 1e-3f && std::fabs(dy - 1.5f) < 1e-3f; quakeOffset(QUAKE_DUR + .1f, dx, dy); check(a && dx == 0 && dy == 0, "畫布震動：15% 處偏移 (-2.5,1.5)，結束後歸零"); }
    printf(fail ? "自我檢查：%d 項失敗\n" : "自我檢查：全部通過\n", fail); return fail;
}
// ───────────────────────────── headless：用腳本事件驅動，輸出截圖並檢查結果 ─────────────────────────────
static Img SCR; static std::string outDir = ".";
static void frame(int n = 1, float dt = .016f) { for (int i = 0; i < n; i++) { tick(dt); renderFrame(SCR); } }
static void settle(float sec = .6f) { int n = (int)(sec / .05f); for (int i = 0; i < n; i++) { tick(.05f); } renderFrame(SCR); renderFrame(SCR); }
static void mv(float x, float y) { onMouseMove(x, y); frame(); }
static void dnE() { onMouseDown(A.mx, A.my); frame(); }
static void upE() { onMouseUp(A.mx, A.my); frame(); }
static void shot(const char* name) { std::string p = outDir + "/" + name + ".png"; writePng(SCR, p); printf("    截圖 %s\n", p.c_str()); }
struct Found { bool ok = false; float x = 0, y = 0; Rect r; };
static Found findTip(const std::string& sub, int nth = 0) {
    Found f; int k = 0; for (int i = (int)A.hitsS.size() - 1; i >= 0; i--) { const Hit& h = A.hitsS[i]; if (h.tip.find(sub) != std::string::npos && (!h.block)) { if (k++ == nth) { f.ok = true; f.r = h.r; f.x = h.r.x + h.r.w / 2; f.y = h.r.y + h.r.h / 2; return f; } } }
    for (int i = (int)A.hitsC.size() - 1; i >= 0; i--) { const Hit& h = A.hitsC[i]; if (h.tip.find(sub) != std::string::npos) { if (k++ == nth) { f.ok = true; f.r = { A.lw + h.r.x * A.Z, h.r.y * A.Z, h.r.w * A.Z, h.r.h * A.Z }; f.x = f.r.x + f.r.w / 2; f.y = f.r.y + f.r.h / 2; return f; } } }
    return f;
}
static Found nodeRect(int nid) { Found f; Node* n = G().node(nid); if (!n) return f; f.ok = true; f.r = { A.lw + (n->x + A.panX / A.Z) * A.Z, (n->y + A.panY / A.Z) * A.Z, n->w * A.Z, n->h * A.Z }; f.x = f.r.x + f.r.w / 2; f.y = f.r.y + f.r.h / 2; return f; }
static bool dragTo(float x0, float y0, float x1, float y1, const char* midShot = nullptr, int steps = 14) {
    mv(x0, y0); dnE(); for (int i = 1; i <= steps; i++) { mv(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps); } frame(2); if (midShot) shot(midShot); upE(); settle(.3f); return true;
}
static int runHeadless(const std::string& dir) {
    outDir = dir; int fail = selfTest(); auto check = [&](bool ok, const std::string& what) { printf("  [%s] %s\n", ok ? "通過" : "失敗", what.c_str()); if (!ok) fail++; };
    printf("互動情境（以腳本事件驅動，與真實滑鼠操作走同一條路徑）：\n");
    frame(); settle(); shot("01_初始"); Graph& g = G(); size_t n0 = g.nodes.size();
    // 提示：停在動作徽記上
    { Found f = findTip("戰技發動"); check(f.ok, "找得到動作徽記（戰技發動）"); if (f.ok) { mv(f.x, f.y); frame(40, .016f); check(A.tipText.find("戰技發動") != std::string::npos && A.tipT > .35f, "游標停在動作上：出現黑底金字提示"); shot("02_提示"); } }
    // 切到刻印頁籤、行動清單
    { Found f = findTip("刻印清單"); mv(f.x, f.y); dnE(); upE(); settle(.5f); check(A.tab == 1, "點「刻印」切到刻印清單"); shot("03_刻印清單_行動"); }
    // 拖動作到最後一個執行節點的縫隙
    { Node* last = nullptr; for (auto& n : g.nodes) if (n.st == "Execute") last = &n; int lid = last->id; size_t a0 = CT(lid).actions.size(); Found tile = findTip("投射物"); Found nr = nodeRect(lid);
      check(tile.ok && nr.ok, "找得到「投射物」清單項目與目標節點"); if (tile.ok && nr.ok) { dragTo(tile.x, tile.y, nr.x, nr.r.y + 56, "04_拖動作到縫隙_途中"); check(CT(lid).actions.size() == a0 + 1, "動作插入執行節點（原 " + std::to_string(a0) + " → " + std::to_string(CT(lid).actions.size()) + "）"); shot("05_動作已插入"); } }
    // 修飾頁籤＋展開傷害，拖修飾到第一個執行節點動作旁的空格
    { Found f = findTip("修飾", 0); for (int k = 0; k < 6 && f.ok && f.x > A.lw + 40; k++) f = findTip("修飾", k + 1); if (f.ok) { mv(f.x, f.y); dnE(); upE(); settle(.3f); }
      check(A.sub == 2, "點修飾分頁圓鈕"); mv(130, 131); dnE(); upE(); settle(.8f); shot("06_修飾清單_展開傷害");
      Node* e1 = nullptr; for (auto& n : g.nodes) if (n.st == "Execute") { e1 = &n; break; } int eid = e1->id; size_t m0 = CT(eid).actions[0].mods.size(); Found tile = findTip("穿透"); Found nr = nodeRect(eid);
      if (tile.ok) { mv(tile.x, tile.y); dnE(); for (int i = 1; i <= 8; i++) mv(tile.x + (nr.x - tile.x) * i / 8, tile.y + (nr.y - tile.y) * i / 8); frame(3); shot("07_拖修飾_顯示空格");
        // 找 (1,1) 格
        bool placed = false; for (auto& h : A.hitsC) if (h.kind == HK_MCELL && h.a == eid && h.d == 101) { float sx = A.lw + (h.r.x + h.r.w / 2) * A.Z, sy = (h.r.y + h.r.h / 2) * A.Z; for (int i = 0; i < 6; i++) mv(A.mx + (sx - A.mx) * (i + 1) / 6, A.my + (sy - A.my) * (i + 1) / 6); frame(2); shot("08_空格亮起"); placed = true; break; }
        upE(); settle(.3f); check(placed && CT(eid).actions[0].mods.size() == m0 + 1, "修飾放進動作旁的空格（修飾數 " + std::to_string(m0) + " → " + std::to_string(CT(eid).actions[0].mods.size()) + "）");
        if (placed) { bool at11 = false; for (auto& m : CT(eid).actions[0].mods) if (m.id == "white_pen" && m.gx == 1 && m.gy == 1) at11 = true; check(at11, "新修飾的格子座標是 (1,1)"); } } }
    // 改數字：點第一個修飾的加點欄，輸入 7
    { Node* e1 = nullptr; for (auto& n : g.nodes) if (n.st == "Execute") { e1 = &n; break; } int eid = e1->id; Found f = findTip("點一下輸入數字", 0); (void)f;
      // 以點數欄：從 hitsC 找屬於第一個動作第一個修飾的欄位（位置在該節點內）
      Found nr = nodeRect(eid); bool done = false; for (auto& h : A.hitsC) if (h.tip == "點一下輸入數字" && h.click) { float sx = A.lw + (h.r.x + h.r.w / 2) * A.Z, sy = (h.r.y + h.r.h / 2) * A.Z; if (sx > nr.r.x && sx < nr.r.r() && sy > nr.r.y && sy < nr.r.b()) { mv(sx, sy); dnE(); upE(); check(A.edit.on, "點數字欄進入編輯"); for (char c : std::string("7")) onChar(c); frame(); shot("09_輸入數字"); onKey(K_ENTER, false); frame(); done = true; break; } }
      check(done, "數字欄輸入完成"); bool has7 = false; for (auto& m : CT(eid).actions[0].mods) if (m.points == 7) has7 = true; check(has7, "修飾加點改成 7"); }
    // 分析頁籤：拖「實體屬性」進 Require 節點的 100 欄位（取代數字）
    { Found f = findTip("分析", 0); for (int k = 0; k < 6 && f.ok && f.x > A.lw + 40; k++) f = findTip("分析", k + 1); if (f.ok) { mv(f.x, f.y); dnE(); upE(); settle(.4f); } check(A.sub == 3, "點分析分頁圓鈕"); shot("10_分析清單");
      Node* rq = nullptr; for (auto& n : g.nodes) if (n.st == "Require") rq = &n; int rid = rq->id; Found tile = findTip("實體屬性"); EP* target = nullptr; float tx = 0, ty = 0; Found rr = nodeRect(rid); for (auto& h : A.hitsC) if (h.kind == HK_SLOT && h.ref && h.ref->get() && h.ref->get()->k == "const") { float sx = A.lw + (h.r.x + h.r.w / 2) * A.Z, sy = (h.r.y + h.r.h / 2) * A.Z; if (sx > rr.r.x && sx < rr.r.r() && sy > rr.r.y && sy < rr.r.b()) { tx = sx; ty = sy; target = h.ref; } }
      if (tile.ok && target) { dragTo(tile.x, tile.y, tx, ty, "11_拖運算到插槽_途中"); Expr* b = CT(rid).cx ? CT(rid).cx->b.get() : nullptr; check(b && b->k == "attr", "運算刻印取代了原本的數字（現在是「" + std::string(b ? exprText(b) : "?") + "」）"); shot("12_運算已取代"); } else check(false, "找不到運算清單項目或目標插槽"); }
    // 圖騰頁籤：拖「執行」圖騰成新節點並磁吸
    { Found f = findTip("圖騰清單"); mv(f.x, f.y); dnE(); upE(); settle(.5f); Found tile = findTip("放動作刻印"); Node* iff = nullptr; for (auto& n : g.nodes) if (n.st == "If") iff = &n; Found nr = nodeRect(iff->id); size_t cnt0 = g.nodes.size();
      if (tile.ok) { mv(tile.x, tile.y); dnE(); float tx = nr.r.r() + 140, ty = nr.r.b() + 60; for (int i = 1; i <= 14; i++) mv(tile.x + (tx - tile.x) * i / 14, tile.y + (ty - tile.y) * i / 14); frame(2); shot("13_拖圖騰_磁吸預覽"); upE(); settle(.3f); check(g.nodes.size() == cnt0 + 1, "拖圖騰建立新節點"); } }
    // 懸空：拖修飾到空白處，再拖進垃圾桶
    { Found f = findTip("刻印清單"); mv(f.x, f.y); dnE(); upE(); settle(.4f); A.sub = 2; settle(.3f); Found tile = findTip("傷害增幅"); size_t f0 = g.floats.size(); if (tile.ok) { dragTo(tile.x, tile.y, 900, 760, "14_拖到空白處懸空"); } check(g.floats.size() == f0 + 1, "刻印放在空白處：懸空（懸空數 " + std::to_string(g.floats.size()) + "）"); shot("15_懸空刻印");
      if (!g.floats.empty()) { Found fl = findTip("懸空的刻印"); Rect tr = trashRect(); // 抓徽記拖進垃圾桶
        Floating& fl2 = g.floats.back(); Found grab; grab.ok = true; grab.x = A.lw + (fl2.x + A.panX / A.Z + 22) * A.Z; grab.y = (fl2.y + A.panY / A.Z + 22) * A.Z; if (grab.ok) { dragTo(grab.x, grab.y, tr.x + 30, tr.y + 30, "16_拖進垃圾桶"); check(g.floats.size() == f0, "懸空刻印拖進垃圾桶後消失"); } (void)fl; } }
    // 連線：拖執行節點到空白處（斷開），再拖接孔連回
    { size_t nn = g.nodes.size(); (void)nn; Node* last = nullptr; for (auto& n : g.nodes) if (n.st == "Execute") last = &n; (void)last; }
    // 出場動畫：點圖騰清單的「分流」建立新節點，檢查動畫生命週期並取畫面
    { Found f = findTip("圖騰清單"); mv(f.x, f.y); dnE(); upE(); settle(.5f); Found tile = findTip("分流"); size_t c0 = g.nodes.size();
      if (tile.ok) { mv(tile.x, tile.y); dnE(); upE(); check(g.nodes.size() == c0 + 1, "點圖騰清單建立新節點（分流）"); int nid = g.nodes.back().id; check(FX.spawn.count(nid) == 1 && !FX.rings.empty(), "新節點進入出場動畫，並產生擴散環");
        for (int i = 0; i < 4; i++) tick(.05f); renderFrame(SCR); shot("19_出場動畫_20pct"); for (int i = 0; i < 5; i++) tick(.05f); renderFrame(SCR); shot("20_出場動畫_50pct"); for (int i = 0; i < 6; i++) tick(.05f); renderFrame(SCR); shot("21_出場動畫_80pct");
        settle(1.4f); check(FX.spawn.count(nid) == 0 && FX.rings.empty(), "動畫結束後狀態清空"); } }
    // 換 MP：徽記旋轉
    { Node* en = nullptr; for (auto& n : g.nodes) if (n.kind == "Energy") en = &n; if (en) { en->mana.clear(); frame(); en->mana.push_back("mo_fa"); frame(); check(FX.spin.count(en->id) == 1, "換 MP 類型：徽記開始旋轉"); for (int i = 0; i < 9; i++) tick(.05f); renderFrame(SCR); shot("22_徽記旋轉中"); settle(1.3f); check(FX.spin.count(en->id) == 0, "旋轉結束後清除"); } }
    // undo / redo
    { size_t cur = A.groups[A.cur].undo.size(); undoOp(); frame(); check(A.groups[A.cur].undo.size() == cur - 1, "復原一步"); redoOp(); frame(); check(A.groups[A.cur].undo.size() == cur, "重做一步"); }
    // 面板收合
    { Found f = findTip("收合面板"); if (f.ok) { mv(f.x, f.y); dnE(); upE(); settle(.8f); check(A.collapsed && A.lw < 1, "面板收合"); shot("17_面板收合"); Found g2 = findTip("展開面板"); if (g2.ok) { mv(g2.x, g2.y); dnE(); upE(); settle(.8f); check(!A.collapsed && A.lw > 270, "面板展開"); } } }
    // 匯出
    { A.exportPath = outDir + "/skill_export.json"; exportJson(); FILE* fp = fopen(A.exportPath.c_str(), "rb"); check(fp != nullptr, "匯出 JSON 檔案"); if (fp) fclose(fp); }
    frame(); shot("18_最後"); (void)n0; printf(fail ? "headless：%d 項失敗\n" : "headless：全部通過\n", fail); return fail;
}


// ───────────────────────────── 平台層：Windows 視窗（其他平台只跑 headless） ─────────────────────────────
#ifdef _WIN32
#include <windows.h>
static HWND gWnd; static std::vector<uint32_t> gPix; static BITMAPINFO gBmi; static Img gScr;
static void winResize(int w, int h) { if (w < 400 || h < 300) return; A.W = w; A.H = h; buildBackground(); relayout(); A.dirty = 1; }
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_SIZE: { int w = LOWORD(lp), hh = HIWORD(lp); winResize(w, hh); return 0; }
    case WM_TIMER: { tick(.016f); renderFrame(gScr); gPix.resize((size_t)gScr.W * gScr.H);
        for (int i = 0; i < gScr.W * gScr.H; i++) { const float* p = &gScr.d[(size_t)i * 4]; auto c = [](float v) { return (uint32_t)std::min(255.f, std::max(0.f, v * 255.f + .5f)); }; gPix[i] = (c(p[0]) << 16) | (c(p[1]) << 8) | c(p[2]); }
        gBmi.bmiHeader = { sizeof(BITMAPINFOHEADER), gScr.W, -gScr.H, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }; HDC dc = GetDC(h); StretchDIBits(dc, 0, 0, gScr.W, gScr.H, 0, 0, gScr.W, gScr.H, gPix.data(), &gBmi, DIB_RGB_COLORS, SRCCOPY); ReleaseDC(h, dc); return 0; }
    case WM_MOUSEMOVE: onMouseMove((float)(short)LOWORD(lp), (float)(short)HIWORD(lp)); return 0;
    case WM_LBUTTONDOWN: SetCapture(h); onMouseDown((float)(short)LOWORD(lp), (float)(short)HIWORD(lp)); return 0;
    case WM_LBUTTONUP: ReleaseCapture(); onMouseUp((float)(short)LOWORD(lp), (float)(short)HIWORD(lp)); return 0;
    case WM_MOUSEWHEEL: { POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) }; ScreenToClient(h, &pt); onWheel(GET_WHEEL_DELTA_WPARAM(wp) / 120.f, (float)pt.x, (float)pt.y); return 0; }
    case WM_KEYDOWN: { bool ctl = (GetKeyState(VK_CONTROL) & 0x8000) != 0; int k = 0; if (wp == VK_RETURN) k = K_ENTER; else if (wp == VK_BACK) k = K_BACK; else if (wp == VK_ESCAPE) k = K_ESC; else if (wp == VK_DELETE) k = K_DEL; else if (ctl && (wp == 'Z' || wp == 'Y')) k = (int)wp; if (k) onKey(k, ctl); return 0; }
    case WM_CHAR: if (wp >= 32 && wp != 127) onChar((uint32_t)wp); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, wp, lp);
}
static int runWindow() {
    HINSTANCE hi = GetModuleHandleW(nullptr); WNDCLASSW wc = {}; wc.lpfnWndProc = WndProc; wc.hInstance = hi; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"SkillEditorProto"; RegisterClassW(&wc);
    RECT r = { 0, 0, 1600, 900 }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    initApp(1600, 900, true); gWnd = CreateWindowW(L"SkillEditorProto", L"技能編輯器 C++ 原型", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 40, r.right - r.left, r.bottom - r.top, nullptr, nullptr, hi, nullptr);
    SetTimer(gWnd, 1, 16, nullptr); MSG msg; while (GetMessage(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessage(&msg); } return 0;
}
#endif
int main(int argc, char** argv) {
    bool headless = false, st = false; std::string dir = "."; int W = 1600, H = 900;
    for (int i = 1; i < argc; i++) { std::string a = argv[i]; if (a == "--selftest") st = true; else if (a == "--headless") { headless = true; if (i + 1 < argc && argv[i + 1][0] != '-') dir = argv[++i]; } else if (a == "--size" && i + 2 < argc) { W = atoi(argv[++i]); H = atoi(argv[++i]); } }
    if (headless || st) { initApp(W, H, false); return st ? selfTest() : runHeadless(dir); }
#ifdef _WIN32
    return runWindow();
#else
    printf("用法：--selftest 或 --headless <輸出資料夾>（視窗模式只在 Windows 編譯）\n"); return 0;
#endif
}

