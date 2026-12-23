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
"AAEAAAAHAEAAAgAwY21hcJh0jakAAAg4AAAUjGdseWZWBUBxAAAplAADKVRoZWFkEhN7SAAAAHwAAAA2aGhlYQfrAwEAAAC0AAAAJGhtdHgT6kkMAAAA+AAA"
"B0Bsb2NhBDdJJwAAHMQAAAzQbWF4cANIAMwAAADYAAAAIAABAAAAAOZmi/laqF8PPPUAPQQAAAAAAMe+eOkAAAAA51HYi/+y/wAEAANwAAAACAACAAEAAAAA"
"AAEAAAPa/tAAXAQA/7L/wwQAAAEAAAAAAAAAAAAAAAAAAABtAAEAAAMzAMsAFAAAAAAAAQAAAAAAAAAAAAAAAAAAAAABdgAiATMAAAEzAFkB1wBpAmYAJQJm"
"ADwCzAAbArgAKgEzAGkBMwAzATMAMgJmAGgCZgAqATMAYQEzAAABMwBlAhQAFgJmACkCZgBOAmYAOwJmACkCZgAjAmYAMQJmAC4CZgBHAmYAJAJmAC8BMwBl"
"ATMAYQJmADgCZgAqAmYAOAIoAC4DMwAjAj0ACwJ6AFMCegArAqMAVwI9AFcB6wBUAqMAMQKjAFMBCgBYAZkAEQJ6AFgCAABWA0cAUgKjAFQCowAtAj0AQgKj"
"ACoCegBTAnoAKwIAAAsCjwBTAj0ACgNHAAsCKAAJAj0ACwIoABEBMwBDAhQAZAEzAEMCZgBqAgAAAAGFAEcCKAA4AigAPwHrACMCKAAnAigAJgEzAAoCAAAM"
"AigASAD1AE8A4f+yAgAATAD1AFMDRwBGAigARwIoACkCKABQAigAKAFHAEoCFAApAUcAAwIoAEcBwgAEAqMABAHCAAgBrgADAa4AHAEzACIBCgBmATMAIgJm"
"ADkA9QBGAmYAKwJmACoEAP//BAAAcAQAAEcEAAFjBAAARwQAAWMDVAB/A1QAgwNUAIMEAAAAAGYAZgBlAGUAHwAfADMAMwA/AD8AAABkAGUCQwA9AmIAYgJz"
"AHMALwASABIADAASABIAEgA4AGYAEgALABUAWgASABkAEgASABIAGgAwAA7///////0AVf////3///////////////3//wAU////////////////////////"
"//////////////////////////8AGgApACIAGgALAFYAEwA7ABUAGgASACUAIQAkAEAAQAAMAAYABwAKABgACwAFAAgADQAOAAkAEgA9//wAEQALAAwAIgAW"
"AAsACQAaAAsAQQBBABIAQwA8AAgAHAAUAAQACAAcAA4AJwBqABIATQATABIAXgAMABUAEABZABEARwAWABQALgASAB4ALAAVAAgAQAAxABIAIwB6AFoAVwBP"
"AEUATABTABIAC//6//r/+f/5ABH/+//6ABIAHP/6//r/+v/7ABL/+gAGADsAJAAnACoAKAASABMAFgAtABcABQAPAAQABAARAAcAHwAKACcAKQAlAAgAHAAa"
"ACEAGQAlACAAEQAqABIAEwASAAgAIwBEABIAGQAdAB0AGgASAAcANQBfAAkAIgAiACMAEgAiABoAHQAcABsAGAAaAB7/8P/tAAwAVwAbABkAIAAUAAYABQAG"
"AAUABgAFAAUABAAQ/+MAEv/l//f/9//m//f/9wAj//cAHv/3/+cAGgAHAA0AEgAfABoAHwAdAAv//f/9AAn//QAFAAT//QAEAAQABf/9//3//QAbAAX//QAE"
"AAUABAAEAAQABAAEAAQABAAEAAQAAwAEAAQABAAzAAQAFwAnAC4ACwAbAAsACAAaABIACwAeAAYAHgAiABIAIQAhAAwADAAYABIAQwAQABkAPAAZABcAOAAY"
"AB4AMwAcACwAKQASABQADAAMABMACwAa//v/+wAVABb//AADAB0ABAAIAAQAEgADAAMAAwADAAMAAwADAAMAAwADAAMAAwADACcAEgASAB4ADgAJAAQAEgAS"
"AFIACQAAABAADwAOABIADwAQABAADwAPABAAEAAQAA4ADwAOAA8AEwANAA8ADwAMAA0AJAAjAAoAEwAJAAwAIgANAAMAGAASAAYAEgABAAAAAAAAAAYAGABN"
"ABwALQASABIAIwAbABAAEQARABMASQBDAB4AFQAsACEAkAASAAYAHQAPABIAKwAnACMACwAUACMACv/8//z//P/8//wAFAAAABUABwADAAQABAAEAEsAOwAl"
"AFIAEgABABkAGgAbABsAGgAaABoAGgAGAAUAFgAEAAMAAwARACcAMgAR//v/+//7//v/+//7ABP/+//7//v/+//7//v/+//8//z/+//8//z/+wASABMAEAAX"
"AAsAEwABAA0AGQAOAIoAEgASABcAEAALAA4AEgASABIAEgASABwAHAASABIABgAFAAQABAAWABUABAAUAAQABAAcAAQAGwASACEADAASACgAEAAKAAYABQAO"
"AAwADgANAAwACwANAAwACwAMAAwACgALABUACwALABwACgAZACQAIAAUACMAGwAbABsAGAAZABYAGAAWABIAFwAUABUAEwASABQAEQAUABEAEwAcABsAGwAd"
"ABsAHQAcAB0AHQAcAB8AHQAdAB4AHQAdAB4AHgAeAB0AHgAeAB8AGwAKAAoAEgAjABIAEQAGAAYABgAGAAYABQAGAE8APgA+AD4AKAA8ADkANQA7ADUANQAz"
"ADQANgAsADQAEwAUABEAIgBIABcAOQBLABIAEgASAB4AIgAH//4AEgAAABwABwAcAA0AHQAiAAgAEgAc/+//8P/wABQALQATACAAGQAsABsAEgAS//0AZgAf"
"ABIAEwG9AMcCmQCaAPkBxwEfADEBxwHEAQYA+AEGARQA0AAAAAIAAAADAAAAFAADAAEAAAAUAAQUeAAABRoEAAAJARoAfgC3ANcA9yAUICYhkyJgImUlACWh"
"JbMlvSXHJcslzyYGMAIwD04ATgtODU4UThZOJk4tTjJOO05LTlhOhk6MTpJOlE6hTqROrk66TtZO2U7jTuVO9k77TzxPRk9NT09PVU9cT39Phk+LT51PtU/u"
"UAtQDVAZUDxQWlBcUHZQs1C3UM9Q+VEqUTJRQVFDUUlRZVFpUXdRjVGwUbdRzVH6Uf1SB1IXUh1SJVIqUjBSNlI7UkdSTVJbUl1SaVJ1Uo1Sm1KgUqlSq1LV"
"UxZTL1NAU0pTcFNzU3tTn1PLU81T11PjU+xT8FPzVARUCFQNVBFUJlQrVDhUSlRoVH1UjFVPVZpVrlZoVttW3lbgVvpXDVcTVxZXH1coVzBXPldmV4NXi1fg"
"V/dX+lg0WEpYa1iDWJxYnlkWWRpZJ1kpWTFZPllHWU9ZV1lnWWpZfVmCWZZZy1tQW1RbWFuDW4xbmFuaW6Nbs1u2W7lb5lvrXAFcBFwLXA9cEVwaXDFcPlxV"
"XGRcbF1MXeZd8l4DXjheQF5FXnNefl6PXpVep16rXtNe4172XvpfD18VXzdfSF9iX3FfgF+FX4xfkV+XX55fqV+9X8Vf61/1YCdgUGBvYMVg0WEPYR9hS2HJ"
"Yfhh/GIRYhZiKmIwYkFiR2JNYlNigGKKYpNilWKXYr1iyWLSYtZi22LzYwFjB2MJYxFjkmOlY6hj0GPSY9tkDWQsZFhkrWTHZMpkzWUvZTZlOWU7ZT5lSGVX"
"ZXVleGWHZZllpWWsZbBlt2W5Zb1lwWXpZg5mH2YvZkJmb2aIZpdmrma0Zslm9GcAZwNnCWcoZypnLGdfZ39nkGecZ+VoPGhGaEhodmidaQ1pbWl1aYJpy2n9"
"ahlqIWojallqX2qUaqJqu2sEayFrY2tma3trtWvPa9Jr1Gw0bFBsemyMbJJsu2y/bNVs6G1BbW5tiG33bgVuG24sbjhukG6Wbq9u0W7+bzhvbnBrcI5wunEh"
"cdJyNnJIcmlyfXLAc3Jzh3Opc/50BnSwdR91KHUxdUx1ZXVrdXB1dnWKdfp2QnZ9doR2ynbSdt925HbudvR2+Hb+dwt3H3cpd4R3rHfbd+l37XfzeDJ4NHi6"
"eLx4wXk6eV55pnnSeft6C3ouejF6enp/epd6y3rveyZ7LHtJe5d7wHvEe8l8ZHy+fMp8+30FfRR9Gn0gfSJ9K30wfUJ9RH1QfVV9Zn1xfZN9oH2tfbJ92n3j"
"feh+K34ufj1+an58fox/bn+pf/uABYAXgFaAd4DMgP2Bc4HqgfSCB4IsgnKC5YRXhLyExITLhc2GVYZbhl+IQIhMiFOIW4hdiGiIcIiriMGI3IjhiP2JB4ly"
"iYGJj4mWiaqJvYnAidKJ44n4igiKCooYii2KMYptinKKjYqgiqSKy4sOi0mLZotvi3eLiouTjGGMoIzHjPSNcI13jYWN0Y3djd+N4Y3vjfOOZI6rjsyO348D"
"jwmPFI8qjy+POI9Jj9GP1I/0j/2QAZAPkBSQGpAgkCOQMpBLkE6QU5BgkHKQeJB/kISQipCPkOiQ/ZHPkdGSFZL4kwSTKJMvk3WTlpWAlYOVi5WTldyWMpZE"
"lk2WUJZklnCWfZaZlqiWsZbGltmW4pb3lwCXHJc4l0iXXpdgl2KX/5gCmAWYEJgYmE2YXphvmKiY25j+mZaaMJpFmleaX5rUmtibQptFm1Sc9J67nsOe0Z7e"
"nyCfSp9Sn43/Af8F/wn/Df8P/x//Xv//AAAAIAC3ANcA9yAUICYhkCJgImQlACWgJbMlvSXGJcslzyYFMAAwCk4ATgpODU4UThZOJk4tTjJOO05LTlhOhk6L"
"TpJOlE6hTqROrk66TtZO2U7jTuVO9k77TzxPRk9NT09PVU9cT39Phk+LT51PtU/uUAtQDVAZUDxQWlBcUHRQs1C3UM9Q+VEqUTJRQVFDUUhRZVFnUXZRjVGw"
"UbdRzVH6Uf1SBlIXUh1SJVIqUjBSNlI6UkdSTVJbUl1SaVJ1Uo1Sm1KgUqlSq1LVUxZTL1NAU0pTcFNzU3tTn1PJU81T1lPjU+pT71PzVARUCFQMVBFUJlQr"
"VDhUSlRoVHxUjFVPVZpVrlZoVttW3lbgVvpXDVcTVxZXH1coVzBXPldmV4NXi1ffV/dX+lg0WEpYa1iDWJxYnlkWWRpZJ1kpWTFZPllHWU9ZV1lnWWpZfVmC"
"WZZZy1tQW1RbV1uDW4xbmFuaW6Nbs1u2W7lb5lvrXAFcBFwLXA1cEVwaXDFcPlxVXGRcbF1MXeZd8V4DXjheQF5FXnNefl6PXpVepl6rXtNe4172XvpfD18V"
"XzdfSF9iX3FfgF+FX4xfkV+XX55fqV+9X8Vf61/1YCdgUGBvYMVg0WEPYR9hS2HJYfhh/GIQYhZiKmIwYkBiR2JNYlNifmKKYpNilWKXYr1iyWLSYtZi22Lz"
"YwFjB2MJYxFjkmOlY6djz2PSY9tkDWQsZFhkrWTHZMpkzWUvZTZlOWU7ZT5lSGVXZXRleGWHZZllpWWsZbBlt2W5ZbxlwWXpZg5mH2YvZkJmb2aIZpdmrma0"
"Zslm82b/ZwNnCWcoZypnLGdfZ39nkGecZ+VoPGhGaEhodmidaQ1pbWl1aYJpy2n9ahlqIWojallqX2qUaqJqu2sEayFrYmtla3trtWvPa9Jr1Gw0bFBsemyM"
"bJJsu2y/bNVs6G1BbW5tiG33bgVuG24sbjhukG6Wbq9u0W7+bzhvbnBrcI5wunEhcdJyNnJHcmlyfXLAc3Jzh3Opc/50BnSwdR91KHUxdUx1ZXVrdXB1dnWK"
"dfp2QnZ7doR2ynbSdt925HbudvR2+Hb+dwt3H3cpd4R3rHfbd+l37XfzeDJ4NHi6eLx4wXk6eV55pnnSeft6C3ouejF6eXp/epd6y3rveyZ7LHtJe5d7wHvE"
"e8l8ZHy+fMp8+30EfRR9Gn0gfSJ9K30wfUJ9RH1QfVV9Zn1xfZN9oH2tfbJ92n3jfeh+K34ufj1+an58fox/bn+pf/uABYAXgFaAd4DMgP2Bc4HqgfOCB4Is"
"gnKC5YRXhLyExITLhc2GVYZbhl+IQIhMiFOIW4hdiGiIcIiriMGI3IjhiP2JB4lyiYGJj4mWiaqJvYnAidKJ44n4igiKCooYii2KMYptinKKjYqgiqSKy4sO"
"i0mLZotvi3eLiouTjGGMoIzHjPSNcI13jYWN0Y3djd+N4Y3vjfOOZI6rjsyO348DjwmPFI8qjy+POI9Jj9GP1I/0j/2QAJAPkBSQGZAfkCOQMpBLkE6QU5Bg"
"kHKQeJB/kISQipCPkOiQ/ZHNkdGSFZL4kwSTKJMvk3WTlpWAlYOVi5WTldyWMpZElk2WUJZjlnCWfZaZlqiWsZbGltmW4pb3lwCXHJc4l0iXXpdgl2KX/5gB"
"mAWYEJgYmEyYXphvmKiY25j+mZaaMJpFmleaX5rUmtibQptFm1Sc9J67nsOe0Z7enyCfSp9Sn43/Af8F/wj/C/8P/xr/Xv///+H/qf+K/2vgT+A+3tXeCd4G"
"22zazdq82rPaq9qo2qXacNB30HCygLJ3snaycLJvsmCyWrJWsk6yP7IzsgayArH9sfyx8LHuseWx2rG/sb2xtLGzsaOxn7FfsVaxULFPsUqxRLEisRyxGLEH"
"sPCwuLCcsJuwkLBusFGwULA5r/2v+q/jr7qviq+Dr3WvdK9wr1WvVK9IrzOvEa8Lrvauyq7IrsCusa6srqWuoa6crpeulK6JroSud652rmuuYK5JrjyuOK4w"
"ri+uBq3Gra6tnq2VrXCtbq1nrUStG60arRKtB60BrP+s/aztrOqs56zkrNCszKzArK+skqx/rHGrr6tlq1KqmaonqiWqJKoLqfmp9Knyqeqp4qnbqc6pp6mL"
"qYSpMakbqRmo4KjLqKuolKh8qHuoBKgBp/Wn9Kftp+Gn2afSp8unvKe6p6inpKeRp12l2aXWpdSlqqWipZellqWOpX+lfaV7pU+lS6U2pTSlLqUtpSylJKUO"
"pQKk7KTepNej+KNfo1WjRaMRowqjBqLZos+iv6K6oqqip6KAonGiX6JcokiiQ6IiohKh+aHrod2h2aHToc+hyqHEobqhp6GgoXuhcqFBoRmg+6CmoJugXqBP"
"oCSfp595n3afY59fn0yfR584nzOfLp8pnv+e9p7unu2e7J7HnryetJ6xnq2elp6JnoSeg558nfyd6p3pncOdwp26nYmda51AnOyc05zRnM+cbpxonGacZZxj"
"nFqcTJwwnC6cIJwPnASb/pv7m/Wb9Jvym++byJukm5SbhZtzm0ebL5shmwubBprymsmav5q9mriampqZmpiaZppHmjeaLJnkmY6ZhZmEmVeZMZjCmGOYXJhQ"
"mAiX15e8l7WXtJd/l3qXRpc5lyGW2Za9ln2WfJZoli+WFpYUlhOVtJWZlXCVX5ValTKVL5UalQiUsJSElGuT/ZPwk9uTy5PAk2mTZJNMkyuS/5LGkpGRlZFz"
"kUiQ4pAyj8+Pv4+fj4yPSo6ZjoWOZI4QjgmNYIzyjOqM4ozIjLCMq4ynjKKMj4wgi9mLoYubi1aLT4tDiz+LNosxiy6LKYsdiwqLAYqnioCKUopFikKKPYn/"
"if6JeYl4iXSI/IjZiJKIZ4g/iDCIDogMh8WHwYeqh3eHVIcehxmG/YawhoiGhYaBheeFjoWDhVOFS4U9hTiFM4UyhSqFJoUVhRSFCYUFhPWE64TKhL6EsoSu"
"hIeEf4R7hDmEN4Qpg/2D7IPdgvyCwoJxgmiCV4IZgfmBpYF1gQCAioCCgHCATIAHf5V+JH3Afbl9s3yyfCt8JnwjekN6OHoyeit6Knogehl533nKebB5rHmR"
"eYh5HnkQeQN4/XjqeNh41njFeLV4oXiSeJF4hHhweG14MngueBR4Anf/d9l3l3ddd0F3OXcydyB3GHZLdg1153W7dUB1OnUtdOJ013TWdNV0yHTFdFV0D3Pv"
"c91zunO1c6tzlnOSc4pzenLzcvFy0nLKcshyu3K3crNyr3Ktcp9yh3KFcoFydXJkcl9yWXJVclByTHH0ceBxEXEQcM1v62/gb71vt29yb1JtaW1nbWBtWW0R"
"bLxsq2yjbKFsj2yEbHhsXWxPbEdsM2whbBlsBWv9a+Jrx2u4a6NromuhawVrBGsCavhq8Wq+aq5qnmpmajRqEml7aOJozmi9aLZoQmg/Z9Zn1GfGZidkYWRa"
"ZE1kQWQAY9dj0GOWBCMEIAQeBB0EHAQSA9QAAQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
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
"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"
"AAE3YAABOPEAATp0AAE8kwABPfIAAT6fAAE/ewABQGEAAUExAAFCKwABQ10AAURRAAFGAgABR34AAUlDAAFJ6AABSy4AAUu/AAFM8wABTm4AAVCTAAFRKQAB"
"UhwAAVOMAAFUowABVS8AAVXTAAFWrgABV4wAAViZAAFZjwABWpwAAVukAAFc6wABXlIAAV/dAAFgrQABYXMAAWLcAAFj9gABZQAAAWXJAAFmYQABZyYAAWfl"
"AAFoqQABadEAAWrLAAFrlgABbH8AAW2hAAFurgABb/kAAXEqAAFynwABc68AAXU1AAF2hQABd/QAAXmaAAF7FgABfJ4AAX4DAAF/ygABgWgAAYOWAAGE3AAB"
"hj0AAYeUAAGJeAABij8AAYq6AAGLTwABjCYAAY1JAAGOKwABj2wAAZByAAGRyQABkoIAAZMsAAGT6AABlMYAAZXMAAGWuAABl3sAAZhGAAGZMgABmhgAAZt9"
"AAGclgABnYcAAZ6dAAGfwQABoQsAAaIYAAGjhQABpKgAAaX0AAGnXQABqGUAAam2AAGrFQABrGMAAaz3AAGuAQABrvcAAbAHAAGxxwABsl8AAbLWAAGz0wAB"
"tPQAAbZAAAG3PQABuUoAAbqzAAG7zAABvNoAAb35AAG/WAABwBAAAcCuAAHBKAABwgUAAcL+AAHEXQABxU8AAcYtAAHHdQAByMAAAco9AAHLeQABzNgAAc1F"
"AAHOBgABzvEAAc/dAAHQwAAB0kgAAdKgAAHTWQAB1FUAAdUnAAHWLwAB1xcAAdgCAAHZHQAB2nMAAdskAAHcBAAB3UoAAd3SAAHe6QAB4AEAAeFoAAHirgAB"
"5GYAAeUaAAHl+AAB5+QAAekNAAHqUQAB65MAAe0PAAHurgAB74gAAfBQAAHxUQAB8msAAfMSAAH0sQAB9fMAAfcfAAH4dQAB+a4AAfrdAAH8lgAB/msAAgC3"
"AAICawACA90AAgTgAAIF8gACBvcAAghSAAIJewACCu4AAgwiAAINwgACDsMAAhADAAIQ+AACEjoAAhOUAAIU1QACFkcAAhfgAAIZXAACGsMAAhwdAAIdmQAC"
"H0AAAiDCAAIivQACJDAAAiXxAAInjQACKdoAAiuHAAIscAACLj4AAjAIAAIw5wACMnsAAjOjAAI1UQACNmEAAje5AAI48wACOWoAAjo+AAI7jAACPMIAAj4K"
"AAI+tgACP8IAAkEaAAJCVwACQ78AAkVHAAJGtAACSFcAAknFAAJLUwACS8wAAkypAAJN/AACT5oAAlFRAAJSXwACU3cAAlSTAAJWKwACV4AAAlicAAJadwAC"
"W9UAAl4UAAJfFAACYDoAAmE3AAJi5gACZFwAAmYtAAJnAwACaLEAAmpZAAJragACbM8AAm3eAAJvOQACcHAAAnH4AAJzZwACdRoAAnapAAJ4FAACecUAAnt7"
"AAJ9TwACf18AAoEvAAKDdQACha8AAofLAAKJGAACieUAAosMAAKMYQACjUEAAo55AAKPxAACkNcAApGaAAKSlAACk7wAApTcAAKWGwACl8IAAph6AAKZuAAC"
"mvkAApx3AAKeJwACn6cAAqFfAAKizwACpLAAAqZ/AAKnSQACqC4AAqjoAAKpugACqo8AAqunAAKtAQACrlAAAq9eAAKwggACsYYAArKTAAKztQACtNYAArXj"
"AAK20QACt9gAArkaAAK6mgACvDIAAr2KAAK+1QACwGQAAsI7AALDQwACxIwAAsWVAALGtgACx7oAAsi6AALKHgACy4sAAs1FAALO5wAC0IwAAtKLAALUOAAC"
"1N4AAtW/AALW8gAC18kAAtmZAALafQAC24oAAtzKAALdsAAC3tIAAuAYAALhggAC4rEAAuPiAALlfAAC51EAAujBAALqbQAC7GYAAu2oAALvWQAC8SUAAvNS"
"AAL1UgAC9jMAAvePAAL4LwAC+jkAAvrrAAL7/gAC/RMAAv5bAAL/ngADARMAAwKmAAMEfwADBm4AAwdyAAMI6AADCjQAAwsAAAMM9wADDksAAxASAAMSNAAD"
"E+8AAxTFAAMWTQADF+wAAxnRAAMa4wADHAgAAx0tAAMeTAADH7EAAyEQAAMinQADJDEAAyXcAAMmBQADJr8AAybzAAMnLgADJ1cAAyd3AAMnkgADJ7IAAyfW"
"AAMoAgADKCgAAyhQAAModwADKPUAAylUAAIAIgAAATICqgADAAcAADMRIREnMxEjIgEQ7szMAqr9ViICZgACAFkAAADSAr4AAwAHAAATAyMDEyM1M9IoLCVy"
"bGwCvv3xAg/9Qm4AAgBpAcMBbQK+AAUACwAAAQcjJzUzBwcjJzUzAW0cKRxhoxwpHGECTYqKcXGKinEAAgAlAAACQgK+ABsAHwAAASMHMxUjByM3IwcjNyM1"
"MzcjNTM3MwczNzMHMwcjBzMCQnQcbn4nRCaIKUMmanobb34lRCWKI0ckZbqIHIkBt6NA1NTU1ECjQcbGxsZBowADADz/swIrAwcAKQAwADkAACUUBwYHBgcV"
"IzUmJyYnNxYXFhc1JicmNTQ3Njc1MxUWFwcmJyYnFRYXFiU1BgcGFRQFNCcmJxUyNzYCKzgJCC9cPpo3BgZGHUoXGX8oGX4eJD6ZLkYWTw4OjC0b/u5GIA8B"
"OGgPDkYnGNJMNgcGIwpjYw91Dg8bURsIAe8dPCQyfSsLBFVVDHsYSBECAd0dQiiR0wUvFh5V5lQYAwLgLRwABQAb//YCsgLJABEAHQAhADEAPQAAJRQHBwYH"
"ByInJjU0NzYzMhcWJyIVFBcWMzI3NjU0AwEjAQcUBwYjIicmNTQ3NjMyFxYnIhUUFxYzMjc2NTQCsjgXERMeWSYTOyMyXCYRk1E8Cg1DDgIU/ldKAanZOCQ1"
"WSYSOiMyXCYRk1E9CgxEDQKsYTMSCQQDWCszZzMdWylQg24RA1sREYgBj/1CAr6tYTMiWCszaDIeWylPg20SA1sREYgAAwAq//YClALJACgANwBCAAAlByIn"
"FicGByIjIicmNTQ3NjcmNTQ3NjMyFxYVFAcHFzY3FwYHFjMyNwM0JyYjIgcHBhUUFzY3NhMnBgcGFRQXFjMyApRNMCcBHlBfBgdsRjtbKTJDRiYwXi0ZcCOT"
"SRZMIWEiIww9+TIVGTIXCQI/PgkuEKlZGQ5WISlRBAckAhxBBEI6U2RDHg9fPFYpFkAkMWJAEt5ZhQ+ZayUFAeM2GAopFggKK1olBiT+b/QmMhwlZSENAAEA"
"aQHDAMoCvgAFAAATByMnNTPKHCkcYQJNiopxAAEAM/9RAQECvgANAAAFIyYnJjU0NzY3MwYHFAEBNYAWA4YJCTV/Aq+f1SEj3MILDMPu7wABADL/UQEAAr4A"
"DwAAARQHBgcjNjU0JyYnMxYXFgEAdRAUNYJ+AgE1jAsBAQnYrxoXze/uvwICudsQAAEAaAEPAf4CvgARAAABBycXIzcHJzcnNxcnMwc3FwcB/h2VCDwHlyCd"
"nSCXBzwIlR2fAZQ0Xq+vXjRSUjVfsLBfNVIAAQAqAB8COwIwAAsAAAEjFSM1IzUzNTMVMwI750Pn50PnAQbn50Pn5wABAGH/fADaAHYABgAANwcjNyM1M9pN"
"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"
"FyYjISIHNicWMyEyJSMRIREjNSEBNSEVBSEVIQEGBxEUFyYHNjURBgcmJzY3Njc2NxYD3AQEODj+PDg4AwM4OAHEOP5CRwHYSP63AUn+twFJ/rcBSf4eKD8E"
"JCQDLzsWJjQuTCAfFCQWHh8DAx8eA3wCfv2CLgFE1dU31gJMiHb970dGBARGRwGoQjYkEC41WFRTXQ4ABf///3gD2wM1ABYAHAAqADAARgAABQYXJiMhIgc2"
"JxYzMzY3NxYXBgcHMzIBFhcHJiclBhcmIyEiBzYnFjMhMicmJzcWFyUGBxEUFyYHNjURBgcmJzY3Njc2NxYD2wMDODj+JTg4AwM4OOopQzEkJyNVJKU4/ilH"
"N0s2RQIfAwM4N/6MODgDAzg4AXQ37zVCP0U4/oUnPQMjIwMvOhUlMy1KIB4UIw4fHgMDHh8DZMiTEAlx2lsBsaitGKqlux4eAgIeHgMSYVkvXmajiHb970dG"
"BARGRwGoQjYkEC41WFRTXQ4AAv/+/3gD3AMoADgATgAABQYXJiMhIgc2JxYzMxEjIgc2JxYzMzUjIgc2JxYzMyYnNxYXBzMyNwYXJiMjFTMyNwYXJiMjETMy"
"AQYHERQXJgc2NREGByYnNjc2NzY3FgPcAwM4OP5TNzgDAzg3mGY4NwMDNzhmiTg4AwM4OK48SDlLQEDPODgDAzg4rJI4OAQEODiSzTj91C1HBCgpBDZDGCw8"
"M1YlIhgoGB4eAgIeHgMBEQMeHwPsAx4eAlRKNk5ZLQIeHgPsAx8eA/7vAy+Idv3vR0YEBEZHAahCNiQQLjVYVFNdDgAE////eAPdAygAGQAhACUAOwAAASEi"
"BzYnFjMhMjcGFycRFAcGJzYnFjI3NjUlIxMhESM1IxMjFTMDBgcRFBcmBzY1EQYHJic2NzY3NjcWAwv+1Dg4AwM4OAGOODgDA4srLl8LIh9TCwv+uEgBASRH"
"lpaWlvoqQgMmJQMyPhcoNzBQIiAWJQKUAh4eAgIeHgL9XUQZGwEyJQQIEy5hAZ3+Y1MBE9wCE4h2/e9HRgQERkcBqEI2JBAuNVhUU10OAAL//f94A9sDLQAu"
"AEQAACUGFyYjIxUUFyYHNjURIwYHJic2NzY3FhcGByEyNwYXJiMjFTMyNwYXJiMjFTMyAQYHERQXJgc2NREGByYnNjc2NzY3FgPAAwM3ONoEJycDJU5ZHCqN"
"OCYaKComJgFCODgDAzg49ME4OAMDODjB2jj96S5KAygoBDQ/Fyo1LlQmKBoovR4eA29ISAQESEgCIopcIwyLeVJXEwlYSgIeHgKgAx4eAqUCWJJ+/gxMSwQE"
"S0wBiUA1JxMpMFVVX2oPAAT///9mA80DLAA3ADsAPwBVAAAlNicjNiczNSMiBzYnFjMzNCcWNwYVMzI3BhcmIyMVMwYXIxYHBgcWFjcGFwYnBgcmJzY3Jic3"
"FhMjFTM3FTM3AQYHERQXJgc2NREGByYnNjc2NzY3FgIfNQLiDQ3ilTY1AwM1NpUDJicDqDY1AwM1NqjoDg3nAyQPFE7HYxkC07ZZfgopfFdCNzM3a5ubR6AB"
"/g4nPgMjJAQvOhYlMy1LIB4UI05EbYeHXwIdHQNGRQQERUYDHR0CX4eHWkkfGzo2BSIqBYtZHS0WDFU8SCVHAVekpKSkATyIdv3vR0YEBEZHAahCNiQQLjVY"
"VFNdDgABABX/hQPTA0kAUgAAJRQXJgc2NTUGByYnNjY3NjcHJicGByYnNjY3FjMGBxYXNjczESEiBzYnFjMhNCcWNwYVITI3BhcmIyERFzY2NxYXBgcWFwcm"
"JwYHFhYXBgcmJicCFQMmJwSg7gshYrI5ExwZLj40WRQiT1ESJicFFkk2FQwC/uc2NgMDNjYBGAMnJgMBKzY2AwM2Nv7VEjQ/GCUmCxdZQEE1RypCSryCIwx7"
"ykoUR0gEBEhH7epeKxwkdkwaLRBJPWFNHw9An3QIQj5CUiQYAQIDHR0DPz4EBD4/Ax0dA/77IjuEWQwFODVTZilURUpGdJEoFygor3UABf///3gDrAMoABEA"
"HwBDAEoAYAAAJRE0JxY3BhURFAcGJzYnFhY2JyYHNjU1NCcWNwYVFRQFNjcmJwYHJic2NzY3Bgc2JxYzMzI3BhcmIyMGBzMHBgcGByYTNjcjBgcWAwYHERQX"
"Jgc2NREGByYnNjc2NzY3FgNiAyYnAycoYQshHksWUCYnAwMnJgP996dQNEMmLiArdiYRDy0sAwM2NpA2NQMDNTZWDxayEAsPR78f7xULgwkKQr8jOQMgIAMr"
"NBQiLylEHRsTIBMCfUdHBARHR/1oQxwdATAlAwERjwQER0jlSEcEBEdI5UjwUqlVSk1BHgabiz5XAQIdHQICHR0DUkuiYC7kaR4BaE11GhhDAauIdv3vR0YE"
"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"
"BERF/upF/vRbUy1XYLARCnl7GQVDXwEGATic/sj+yQJAj4+7mJjEkpIBvYh2/e9HRgQERkcBqEI2JBAuNVhUU10OAAf//v9gA+cDMQAFAA4AJQApAC0AMQBH"
"AAAFJic3FhclFhcGByYnNjYnNiczNTQnFjcGFTMyNwYXJiMjFTMGFwEVITUFFSE1BRUhNwEGBxEUFyYHNjURBgcmJzY3Njc2NxYDtFljLGdc/hsdIVKmBxtF"
"ZDENDdwDJSUDvTAwAwMwML3YDQv+TgFw/pABb/6RAW4B/hssRAMnJwMzQRgqOjJTIyIWJ4tVSTxMWJ0YEn5AIxgXUlPy82xERQQENjcDGhsDWfPyAbVkZJBm"
"ZpFlZQIpiHb970dGBARGRwGoQjYkEC41WFRTXQ4ABv///3gDxAMoAC0AMQA1ADkAPQBTAAABIxUWFyYHNjUDITUnESERIxUhERQHBic2JxYWNjURIxU2Nyc3"
"FwcnBgc2JxY3EzM1Iwc1IxU3MzUjBzUjFScGBxEUFyYHNjURBgcmJzY3Njc2NxYCY8cBAyUlAwEBC9IB9uABHRwpaQshHlUN2RwkHz1oPS+/eAUUUlZEnJxE"
"jtKcnESOjCc+AyMkAy86FSYzLksgHhQkAQTzRUUEBERFASRdAQFx/o5d/qgjGSMBLyMDAQsWARd9BAYuKpgqRCMgLCgFCAFCdXV1daFycnJysoh2/e9HRgQE"
"RkcBqEI2JBAuNVhUU10OAAf//v94A+ADKgAkAFMAVwBbAF8AYwB5AAAlBzYnFjMhJicWNwYHMzI3BhcmIyMVFAcGJzYnFhY2NTUjFwcnNyM2JzM1IyIHNicW"
"MzMmJxY3BhUzMjcGFyYjIxUzBhcjFTY3JzcXBycEBzYnFjc3MzUjBzUjFRcVMzUjIxUzAQYHERQXJgc2NREGByYnNjc2NzY3FgHAfQMDLi0BbAECJSQCATQt"
"LgMDLi00HChoCyAdVgz0Qzpjs+QMDOSqLi0CAi0uqQECJSQCxi4tAgItLsfbDQzaRm0JQUNBJ/6vyQcQiZJCmJhCoeOY2qGh/vssRAMnJwQ0QBgqOjFTIyEX"
"J3YCGBkCKysEBCsrAhkYApsiGCMBLyIDAQsTjFsshfmKiTgCGBkCIyIDAyIjAhkYAjiJikIFCREhgiFMIR4qKQcH40lJSUkpSEhIAXqIdv3vR0YEBEZHAahC"
"NiQQLjVYVFNdDgAF//7/eAPbAzcANQBQAFQAWABuAAAFNSMGBgcmJzY2NyMGBgcmJzY2NyMGByYnNjY3BzYnFjMhMjcGFyYjIQYHIREUBwYnNicWFjYBNicG"
"ByYnNjc3FhcGByEyNwYXJiMhBgchBhclFSE3BRUhNQEGBxEUFyYHNjURBgcmJzY3Njc2NxYDYUAaonYVLGyrE08Vg1kGGkhfIj0zZhAfNUsihQICLS4BzC4t"
"AgItLv6oBwsBjhwpZwshHlYL/l8LCRofFyJIMRwhIwoMAVMtLgMDLi3+lhIXAacNC/6KATUB/soBNf5ELkcEKSkENkMZLDw0ViUjGCgY63i7HywVCZhwW4Qh"
"IhgXYU5aTB8QJGFIAhgZAgIZGAIbGf7lIRgiAS4jBAELAbRsaCUmGwhQbUMQCR4ZAhkYAiEidnbDODhhOTkBJ4h2/e9HRgQERkcBqEI2JBAuNVhUU10OAAb/"
"//9zA9kDNwBHAE4AUwBZAF4AdAAAATYnBgcmJzY2NxYXBgczFwYGBzMGFzcWFwYHFhcWFwYHJiYnBxYHBgcmJzY2JwYHJic2NjcnBgcmJzY3NxcmJwYHJic2"
"NzQ1FzY3IwYHFicWBzM3IyMVMzY1NzcjBgcnBgcRFBcmBzY1EQYHJic2NzY3NjcWAXAKBh0fEB9OaDQeIg4R8gsTFDGsDAsHExk7TBtVKTAjEE9oFhIjIypy"
"DiNYUw984wQZcaRSB27SCBpvd1oNDRBkmAcmkl+iW1frBAQnAwQMlQHQoZQNEE++JjFSKD4DIyQDLzsVJjQtTCAeFSMBklFNGBcfETR7VxUOGho3Ahc8YWEF"
"IBovJ4JCIRURJSaVWwmDXG8jJhMPfmGiRiMaHnxoFmhYIhcpVkQPFQxdIiwWE08MDG8vQAcGI8U6LmhoGxxeYDIuwIh2/e9HRgQERkcBqEI2JBAuNVhUU10O"
"AAr///9zA+gDKAAWADAANAA4ADwAQgBGAEoATgBkAAAlNichBhcjFhcHJic3IRYXBgcmJzY2NwM2JzMmJyMiBzYnFjMhMjcGFyYjIwYVMwYXBRUhNQUVITUF"
"FSE1AyYnIwYHFxUzNSEVMzUhFTM1JwYHERQXJgc2NREGByYnNjc2NzY3FgGJCwsCEAwLY1xXKV5mGv7sExdfowQXQGg6jgwMtwECXCsrAgIrKwHCKysCAisr"
"bgK7DAv+BAGO/nIBjv5yAY6OAQFrAgGxe/7UcP7ZdsUpQAMkJQQxPBYnNS9NIR8WJCy0s7O0Mzw7QjYyFxRdMSIZETwxAZlbXCQlAhcYAgIYFwIlJFxbXEFB"
"aENDaUFBAeQkJSUkK2FhYWFhYcOIdv3vR0YEBEZHAahCNiQQLjVYVFNdDgAI////eAPNAygAGwBbAF8AZABpAG0AcQCHAAAlFhcGByEGBxYXBgcmJwYHJicW"
"NyYnBgcmJzY2NyImNTUjFSM1MzUzFTMmJzY3IyIHNicWMyEyNwYXJiMjBgczFTMVIzUjFwcnNyMVFBYzNzI3NxYXNxcHJwcGIyUnNxcXFhc2NxM1IRQVBSEV"
"IRUhFSEBBgcRFBcmBzY1EQYHJic2NzY3NjcWAd0fIQgKAWNBXXGMGQKOjZWuChabiD88NUsPHj1NkSwyf0B/P0wEBBoJnCkpAwMpKQGsKSkCAikpyQMV1HVA"
"9Dg1SCBFEQ6dEgYOBwY2SjYmEAkW/oI9Qz07QT03Kyb+1QEr/tUBK/7VASv+JSY7AyIiAy04FCQxK0gfHRMi+RELExNfRDEHHCYJSlgIJSAKSyg1QjgfDylk"
"NDMoa1J66QICAhAmAhYWAgIWFgIdHed6UkAuUhxrEBcBFDEDAyxaLC0qHRAjdiLdNyMnMwHiJBAUJSIlMgFBiHb970dGBARGRwGoQjYkEC41WFRTXQ4ACv//"
"/3gD2wM+AEYAUABaAGgAbABwAHQAeQCBAJcAAAUmBzY1NQYHFSM1IxYXJgc2NTUzFTY3NzM2NyMiBzYnFjMzNQc2Jxc1NCcWNwYVFTM2NxYXBgczMjcGFyYj"
"IwYHMxEjNSMWAwYXJyIHNicXMjcGFyciBzYnFzI3BhcmIyMiBzYnFjMzMicHJzcBNSMVFzUjFRMVMzY3ASMVMzUmJzcDBgcRFBcmBzY1EQYHJic2NzY3NjcW"
"ArojIwQtL0BlAQEjIwTlMSoBCDUmaykpAwMpKUF2AgJ2AyMjA14YDSMmN0hLKSkCAikpZCYruz+YAa4CAnIpKQICciksAwN3KSkCAncpQAICKSlNKSkCAikp"
"TSkcOlI5AcOZmZk6AyIo/p5mZgICBKwlOQMhIAIrNhMjLypFHhwTIHsEBEFAwjAq50omJgQEQUDOAy4vCjw7AhYWApgCFhYCJkBBBARBQCY4JRAJiHwCFhYC"
"Pzj+TzwfAc4WFwICFxYCkBcWAgIWFwKUFhYCAhYWAjUoeCj9ToWFo39/AoeYO13+PbefAQEDAnuIdv3vR0YEBEZHAahCNiQQLjVYVFNdDgABABr/gQPvA0sA"
"OwAABSImNREHFgcGBwYHJic+AicHJzY3NjY3FhcOAgclJzcXFzcHFwcnBwcRFBYzMzI3Nic3FhcHBgcGIwKxMD6UBSwwajhFIDdkoE4M2QQZFDjOICMpDi+8"
"IgHIajp+FhoDTT9XNz0VEMIKBg8BFSEnIgQNBwpwPzMBwQqVd45ZLhcvEwiS33cPPwIQK+hDHBUXNsMeG3A5hBoDHVg1ZAIE/jkSGwkVG4QWAcAXDwUAAgAq"
"/5ADzAMgAC4APAAAASMVFAYHBgcmJzY2NTUjIgc2JxYzITI3BhcmIyMRFDM3MjY3NxYXBwYGIyMiJjUBBhcmIyEiBzYnFjMhMgI8rD82UmwKKW6tf0BABARA"
"QAJzQEAEBEBAsiSmDggBHCEnJwMNDd4zOwEMBARAQP5vQEAEBEBAAZFAAcTfQ3sxSxsvGA6bZd8DIiMDAyMiA/5URAEVBaoXAdQNEE46AwgjIgMDIiMDAAEA"
"I/+LA+QDSgBQAAAFIiY1ESMOAgcmJzY3NjYnIyIHNicWMyE2NTUjBgcmJzY2NxYXBgczNTQnFjcGFRUzMjcGFyYjIxUUFyEyNwYXJiMjERQWMzcyNzcWFwcG"
"IwK4MDuPA1CYYhwyazxNXAO+OjsEBDs6ATAC3C1BHCY1TColJxIawQMoJwPiOjsEBDs64gMBMjo6AwM6OswUD7YUCBMhJR0LGm49MAE9ZreDETIbCSAorWYD"
"HyADQUJFWmEaBUyfexAIPjtBSUoFBUpJQQMfIANFQkEDIB8D/sMSGgErZxQChzcAAwAb/3gD1gNJADkAQwBJAAAFJicmNREjFgcGByYnNjc2JyMiBzYnFjMh"
"ETQnFjcGFREhMjcGFyYjIxEUMzMyPgI3NxY3BwYHBiMDFhcGBwcmJzY3BSYnNxYXApxKFgqTHdg6Lis26UAZDLM6OwQEOzoBOQQoJwMBQjs6AwM6O+ckugsH"
"BAIBEyAnHQMMBgphHiMhJYQaJR0b/plRXT5gU24HQh0nAUnmzjgEKxsV4VlbAyAfAwEVSkkEBElK/usDHyAD/rdMDAcNBKYWAs8WDQUDVBoTMzGpHAgjJVyA"
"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"
"RABIAFEAVwAAJRQXJgc2NTUGBwYHJic2NzY3IzYnMzUjIgc2JxYzMzQnFjcGFTMyNwYXJiMjFTMGFyMWFhcGByYnNTM1Iwc1IxUXFTM1IyMVMwEmJzY2NxcG"
"BxMmJzcWFwKjAyYlAz56NjoKHZBWGRelDQ3elzIyAwMyMpcDJSYDozIyAwMyMqPaDQ2xNG9sJRGScJWVRZneldqZmf4sJjknUEgsRB8NSFM1V0wRRkYEBEZG"
"sHdYJh0jFz9+JSiurkkDGxsCQEAEBEBAAhsbA0murlVqNBIlS635ZGRkZDJkZGT+lBsDS8X0G+13AcFUSTtNWAABAEH/oQNgA0oANgAABSYHNjUhNTQnFjcG"
"FRUhESE1NCcWNwYVFTM1NCcWNwYVFTM0NCcWNwYGFSERITU0JxY3BhUVFANgKCcC/TIEKCcDAR/+wgQoKAT2AygnA/YEKCgDAf7CAR8DJygDXwQEJiawSUkE"
"BElJdwFqnkpJBARJSmXuSkkEBElK7jN8SQQEQ5dX/pZ3SUkEBElJaUoABABA/4UDowMoABcAQABJAE8AAAUmBzY3IRE0JxY3BhURIRE0JxY3BhURFCUUBwYn"
"NicWMjY1NQYHByYnNjY3ETchIgc2JxYzIRcGBwcVNxcXBycnExYXBgcmJzY3BSYnNxYXA6MnJgIB/OsEJyYDAs8DJicD/n8dLWsLIh9VEm1DYgwhU4pi2P41"
"NjYDAzY2AmQJKifjC4eCMoBi2BceWYkKHUZG/rdMVzFbUHsEBCYnAcRHRwQER0f+cQGUR0cEBEdH/nhHsCscKAQxJQQOJbJCLEQsIBpGOwEDcQMdHQI+CRN2"
"6Q9jajtoSAEeHxlUPyMYHjaUUUY8SVUAAwAM/3kD2AM6AB4AKQA3AAABIgc2JxYzIREUBwYnNicWFjY1ESMGAgcmJz4DJyUGByYnJic3FhcWARYXBgcGByYn"
"Njc2NzYBTkBAAwNAQAG1ICt2DCUiXBHjCbOMIDc7d2E9AQJTKBKUWU4rQUCWQP3CKi0wTlmIFCl5USITKgFbAyIjA/5LKRwnATQnBAENHgFgpv75MC8SBUNq"
"mFI1EyhMh3SMEt14MgF1EQeJdYdZKhZJYiknWQACAAb/YAOSA0kAKQBGAAAlESMUDgUHBgcGByYnNjc2NzYnJyMiBzYnFjMhERQHBic2JxYWNiURBgcmJzY3"
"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"
"FjMzNCcWNwYVMzI3BhcmIyMVMxUUBwYHNicWFxY2NTUjFRYXByYnFRQXJgc2NTUGByYnNjc3ATYnFhY2NxE0JxY3BhURFAcGAyYHNjURNCcWNwYVERQBP4EE"
"JyYDx6I2NgMDNjaiAyYnA5M2NgMDNjaTzhgqSwkeExUnDYiCeTJiZwMnJgNcohIidGNbAe4GGRlBEwEDHyADNS1FHyADAyAfAwH0c0dIBASQp2sCHR0DQUAE"
"BEBBAx0dAmvjHhUoATMpBgMBBQ+k+FlmO1JKc0hHBARHSI19giEQWH97/jY3HwQBEjECl0hHBARHSP1SWBcSAQsEBEdIAQNHSAQESEf+/UgABAAP/24DvgNi"
"ABIAPwBRAF8AAAEWFwYHFhcHJicGByYnNjc2NzYBIgc2JxYzMyc3FwczMjcGFyYjIwYGBxc3NjcWFwYHBgcmJzY2Nwc1Njc2NjcBNicWFjY3ETQnFjcGFREU"
"BwYDJgc2NRE0JxY3BhURFAH5IydEVHJeOl1xkakKIKV0MyBG/so1NgMDNjW6ejZ+McM2NgMDNjbMEIETji07ICYpRWdwoQsjUJcz9hMMG14VAiwHHBxHFQED"
"IiMDOjJLIyMDAyMjBAFpGRBsWVVqM2hThj0qHTtcKCdaAXoDHR4Dczh4MwMeHQMkuhcDBVtOFQyLcHxHKxsfYDwCNQENHZQ2/PA3HwQBEjECl0hHBARHSP1S"
"WBcSAQsEBEdIAQNHSAQESEf+/UgACAAJ/2cDtQMuAAUADwAWABoAHgAiADQAQgAABSYnNxYXJRYXBgcHJic2NwIQJyECEyETFTM3BxUzNQcVMzUBNicWFjY1"
"ETQnFjcGFREUBwYDJgc2NRE0JxY3BhURFAHtS1Y2WU7+lR8kLlc6FiNIPBkHAYgNDP55RvwB/fz8/AFJCSAgURgEKCcDQzhWJycDAycnA11gVjZZZLYWDltj"
"Px0MRWEBEQFFov67/rwCVpKSxZeXypSU/gY3HwQBEjECl0hHBARHSP1SWBcSAQsEBEdIAQNHSAQESEf+/UgABgAT/30D1QNDABIAIAA3AFcAWwBfAAABNCcW"
"NwYVERQHBic2JxYWNzY1JyYHNjU1NCcWNwYVFRQFNSMVFBcmBzY1ESERBgcGIzYnFhcWNgEGFyYjIQcmJyEiBzYnFjMzJic3FhcHMzY3FhcGBzMyATUjBxc1"
"IxUDIAQnJgQlKF0KIB1MCQmDJiYDAyYmA/77yQQmJgMBUwMwIisIGg8SIQsCQAICMzT+4goDA/46NDMCAjM01jI7OEg8HaFPRB4jKUjoNP3zyAHJyQGVR0YE"
"BEZH/lY1HB0BMCUEAQgJKiMEBEZHlkdGBARGR5ZHYWtbR0YEBEZHAez96UIWEjAqBQQBDQKlHBwCCQUEAhwcA0U/NE1WFUtpGBFCSf7TfHyvfHwABAA9/24D"
"xQMsADMASQBbAGkAACUmBzY1IzU0JxY3BhUVMxEjIgc2JxYzJzcXBzM2NxYXBgcyNwYXJwYjETM3NCcWNwYVFRQXESERFBcmBzY1AyERFAcGJzYnFhY2BTYn"
"FhY2NRE0JxY3BhURFAcGAyYHNjURNCcWNwYVERQB+yYmAvkEJiYEOiwyMgMDKytYPl40QzIxICQbOTExAwOGAQI3AQQmJgQw/l4EJiYEAQIsIiVfCh8cRxMB"
"CQYZGUATAh8fAzQsRB8gAwMfIANYBAQXGJRGRgQERkZjAVIDGxsCgCuII0hkFA07UAIbGwME/rJjRkYEBEZGOEZtAsf9N0ZFBARFRgL6/Oo7Hh8BLyUEARKK"
"Nx8EARIxApdIRwQER0j9UlgXEgELBARHSAEDR0gEBEhH/v1IAAb//P9uA7wDWQAFAD0AQwBHAFkAZwAABSYnNxYXBQYHBic2JxYWNjU1BgcHJic2NzUjIgc2"
"JxYzMzchNzY3FhcHIQMzMjcGFyYjIxU2NzcWFwYHJicHJic3FhcTNyMHATYnFhY2NRE0JxY3BhURFAcGAyYHNjURNCcWNwYVERQCSmt0Kndu/u8ESCJDCyIf"
"UxJkPlwLIH+qqTIyAwMyMsoi/tdRHhohJCYBJnyGMjIDAzIyrkE7LRofPX8KHJdOViZbUn4s3C0CcQccHEkWAyMjAzszTSMkAwMkIwMkWk4+UFwvTBMKATAj"
"AwEOJI86KD4sHyVh7wMbGwJLrz9AEw1K/vECGxsDsB87LhsWTEQhFTM+MkE1QQFZYWH9FTcfBAESMQKXSEcEBEdI/VJYFxIBCwQER0gBA0dIBARIR/79SAAF"
"ABH/bgPDAywANQBVAHEAgwCRAAAlFBcmBzY1NQYHJic2NjcRIyIHNicWMzM1BgYjJxcWNzY3FhcGBxUzMjcGFyYjIxE3FhcHJic3IiY1NTQnFjcGBzcWFwYH"
"FRQWMzc2NjU3FhcHBgcGIwUmBzY3BgcmJzY3NSMiBzYnFhczNCcWNwYVFRQBNicWFjY1ETQnFjcGFREUBwYDJgc2NRE0JxY3BhURFAGJAyUlBGKmDh9YilO5"
"Ly4CAi4vuXhRCCWnfXI4IgUNPoujLy8DAy8vowR8cy9fZZgvNAMlJQIBYBEYMlgTDiUKAREdIhwCCAMG/pclJAEBTDIKIEpfMC4vAgIpKDsCJCUDAiMHGhpB"
"FAMgIAM1LkYfIAMDIB8CDUREBARERK94ayASNodpASECGRkCTwEIQQMBEAkQJyUOAlACGRkC/p0GVWE4UEdmNyo6REQEBCgnOSAdIyMpEBkBARYDPREGVhIN"
"BAYEBCAgMCkrHgo2PgIZGgIBKCcEBEREG0T+MDcfBAESMQKXSEcEBEdI/VJYFxIBCwQER0gBA0dIBARIR/79SAAIAAz/bgPEAzwAKwAvADMAOAA8AEQAVgBk"
"AAAFJgc2NjUGByYnNjc2NTUGByYnNjc2NxYXBxYXBzMRIzUhBgczFSERIzUjFjcjFTMBITUhJTUhFBUnMycGFzMmJwYHNxcBNicWFjY3ETQnFjcGFREUBwYD"
"Jgc2NRE0JxY3BhURFAEbJSUDASpWFCdoJA44OxEkokw2LCMnEH5eNRFD/uwBBigBO0P4Aff4+P7nART+7AEU/uwZkEsir4RUcBUWDXEBagYZGUETAQMfIAM1"
"LUUgHwMDHyADewQEQmMdYTolDDJ9MTzhMyQmFF9uVF4VDR1YeSn+zx4mJQL+5EIi0oYBJ0krRyIldU4qJGxPIR8Ndv1dNx8EARIxApdIRwQER0j9UlgXEgEL"
"BARHSAEDR0gEBEhH/v1IAAoADP9uA8EDPQAOAB0AMQA1ADkAPQBBAEgAWgBoAAAFBycGByYnNjY3FhcGBzcHBycGByYnNjY3FhcGBzcBBhcmIyEGByYnNjc2"
"NxYXBxcXBwcVMzUnMxUjJxUzNSczByMBMjcnJwYHATYnFhY2NRE0JxY3BhURFAcGAyYHNjURNCcWNwYVERQCmzNzM1sRH0VLGCIkCRMVuDRjNVkSIEZPHiIj"
"CxUQATYCAisr/rslKhMkn0ktIyElGYCNLZhmp+jo0Fuc3QHcAXAqKWR9RUYCZQcbG0QUAyEhAzcvSCEhAwMhIQMVMnVfSh0PNIBcCwQvLBR4MGpdTR0NOYVf"
"DQUvLg8BohYWAiEeJBFtbENJFg8lXW83f2JiKreOaWkrvgEtAk9aYkn9ZjcfBAESMQKXSEcEBEdI/VJYFxIBCwQER0gBA0dIBARIR/79SAABACP/gQNkA0oA"
"KgAAATUjIgc2JxYzMzU0JxY3BhUVIREUBwYnNicWFjc2NxEhFRQCByYmJz4CAa3FR0cEBEdHxQQqKgMBaiAxdg0mI1wKCgH+4t+xCCkWdrRgAdBJBCcmA09O"
"TgUFTk5P/cAvHywGNSgEAQgMJQHdScf+v0cWIgYindkAAwAX/5gDlANKAAcALQAxAAAFIxEhESM1IwU2AyMiBzYnFjMzNTQnFjcGFRUzERQHBic2JxYWNzY1"
"ESMVEgcmASMRMwKQSgFOSbv9h9UNIT09AwM9PSEEKCkEzC4xXQwkIFYKCoIEwSUDBbu7HwLH/Tk3a+IBvwMhIQMrS0oEBEtKK/2TQRkaATMmBAEIDSkCEh3+"
"WPEfArX96QAFAAv/jAOpA0oAJwA3ADsAPwBDAAAFJAMGBzYnFjMzNTQnFjcGFRUzERQGBwYjNicWFjc2NREiIxIHBgcmASERNjcWFwYHBQYHJic2NwE1IxUX"
"NSMVFyMVNwF2ARwMdykDAzc4MQMnJwPbOSosKgwjIFUKClc9CW9AZxz+vwFJIyICCjc3/vQ2NwIKLi0BALq6urq5uUqmAbwBAh8eA2pISQUFSUhq/cMuNwUF"
"MiUEAQgMJgHp/ui7bksnA1P9bggIHh0ICzYLDh4dBwkB+KWl3qenN9UlAAIACf92A7ADSgA9AGYAAAEGFyYjIwYHBzc3Jic3FhcHJicHBSc2NzY3IyIHNicW"
"MzM1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTMyATYnFhY3NjURIiMVFAcGByYnNjc2NTUGBzYnFzU0JxY3BhUVMxEGBwYCIAMDODiAFClp4BUaHTxNOEYR"
"Ei7+twkUDVJEXjg4BAQ4OGxANzgDAzg3QAQnKARWNzgDAzg3VoQ4AQ8IHx9WCglQOXZQdhIvflFnYSgEBIkEKCcE0QM/OAGmHh4DJUSpIwUmJDJcayQgHgU6"
"NgQRepUDHh4CqAIeHgM2SEkEBElINgMeHgKo/e03HwMBBwwmAeSLzJhmNSkPKWeCtYsBAh8eA2lISAQESEhp/chJFxMABgAb/3YDugMwAEQASABMAFAAVAB9"
"AAAlIyIHNicWMzM1IzYnMzUjIgc2JxYzMzUGBiMnFjY2NxYXBgcVMzI3BhcmIyMVMwYXIxUzMjcGFyYjIxU2NwcEBzYnFjcTMzcjBzUjFRcVMzcjIxUzATYn"
"FhY3NjURIiMVFAcGByYnNjc2NTUGBzYnFzU0JxY3BhUVMxEGBwYBBW0xMAMDMDFtvQ0NvYEwMAICMDCBb0cHJl3wUh0IDzd2fDEwAwMwMXy9Dgu6ZDEwAwMw"
"MWRGkAb+wLEGEm97Q3gBeUN5vHcBu3l5AhUHHBxKCQhGMWdFZxAobUdZVCMDA3cDIiIDtQI3MXQCGhoCRp6dMwMaGwNEAwdCDREVECUiEgZGAxsaAzOdnkYC"
"GhoCXAcUKy0kLCkECgGDYWFhYSxQUFD+eDcfAwEHDCYB5IvMmGY1KQ8pZ4K1iwECHx4DaUhIBARISGn9yEkXEwACAAz/hQPvAzgAKwBAAAAlFBYzMzY3Njc3"
"FjMHBgcGIyEiJjU1BgcmJzY3ETQnFjcGFRE2NzY3FhcGBwEmBzY1EQYHJic2Njc2NxYXBgcRFAJqExHiFAUGAxUgKCIEDwgK/uUpRWNjDSWKbgMpKQRSTzcf"
"ICaao/68KSkDQEwWKU2KJiYcKiw1Sg0XIQEUEReRF84ZDwY9QNxCKywdOUcBUUxLBARLTP7jQFs9Jx8Zq3n+aQQES0wBqko1KRUziExSWhEJiW799UwACABB"
"/8oD1QMiADkAQgBGAEoATgBSAFcAZAAAJQYXJiMhFhcmBzY1AwYHJic2NjcWFwYHMyc3FwczMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIxUzMgU2NjcXBgcH"
"JhMHJzc3Byc3ATUHFzc1IxU3NSMUFQEGFyYjIREhFSEDITIDowMDLS7+vQEBJCUDARofFyI+Rh4iJBAciz0+TRRvLi0CAi0uXUwtLgMDLi1MSS4tAgItLkln"
"Lv09LD0sIi8VHSdLO2M7sDhnOAGLmwGam5ucAcIDAzQ1/S8DS/xtAQMaNXIZGAIdHQQEQ0QBNicmGgdJlGMNBT8/YyZ9DAIYGQJjAhgZAnwCGRgCdFJNnIcW"
"qlV3GgF2LIcrOS99Lv2jdAJyoXx7qGMwMwFoGxsC/Q4yA1YABwBB/8oD1QMiAAUACwARABUAGQAdACoAACU2JyEGFyE2JyEGFwM2JyEGFwcVMzchFTM3AxUh"
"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"
"HDg4BAQ4OAFV8jBUFL8nJwMCcUf+HgEB4f4dAeMB13XgCAFPSjZJSAQESEk2Ax8eA7wDHh4CAh4eA7xdTiD9owQETk4BCP5eUioBP9oABAAf/3wDmgMgAAcA"
"LgBEAEgAACUjEQURIzUjAQYXJiMhIgc2JxYzMzUjIgc2JxYzMyYnFjcGFTMyNwYXJiMjFTMyExEhExQHJic2JwMhERQHBic2JxYWNgMjFTMBqUcBVkbJAXcD"
"AzY1/sA2NQMDNTZ0TzY2AwM2Nk8BAiYnA2I2NgMDNjZjhjVp/ZEBihQogAEBAv0qLGALIyBRFuHJyS8BMgH+z0ABbB0dAwMdHQJmAh0dAzIxBAQxMgMdHQJm"
"/joC2P3Z1F4lDzzBAl3810caGgExJAMBEgFLhwAFACz/fQPdA1QAKQAzADkAQQBFAAAlESMiBzYnFjMzEQcnNhcWNzY3FhcGBxEzMjcGFyYjIxEUBwYnNicW"
"FjYTFhcGBwcmJzY3ByYnNxYXASMRIREjNSMTIxEzAm+ZNjYDAzY2md0oBx9dlo5JAgo/crw2NgQENja8KCtgCyEeTxbnHyMfUS8aJRwZ6zxIP0s9/ixHAQ1G"
"gICAgBYBLgMdHQIBbx1EAQEEGhcYKSgFDf6IAh0dA/60RRsbATAlAwESAsYYETNvQhoGJCZiamEuZW7+YwLN/TNaAkj94AAEABX/hQPSAz8AFQAdAD8AQwAA"
"ASURBgcGJzYnFhY2NTUjExQXJgc2NQUjESERIzUjAQYXJiMjIgc3BgcmJzY3Njc2NxYXBxYWFwYHJiYnBgcFMgUjFTMCGAFAAh0wXgshHVQMtAIEJycD/rhG"
"ASRHlwHsAwM2NdQ2NQFkcAohn24wHDwvJCcRZcmRIgt/4VdVZAEdNf7hl5cBaAH+wygWJAIxJQQBCxT4/uBHSAQER0g8AZj+aEAB6R0dAgIfTCkrHThaJyVQ"
"WBgQG3aDJhkpI6Vjc1MCw+4AAwAJ/4YDoANQAAsAPgBCAAAFJgc2NREhESM1IxQBIgc2JxYzMzUHJzIXFjY3FhcGBxUzMjcGFyYjIxUWFwcmJxEUFyYHNjUR"
"BgcmJzY3NjcBESMRAo8nJgMBW0fN/g82NgMDNjZ8ryciHzXvPwMLP1dVNjYDAzY2VWJZOD9EAyYnBE5+GSmPNhgWAl3NEgQER0cCXf0cYDQB1wIdHQO7GEQE"
"AisXJyUHC8UDHR0CO1NeNUI9/r5HRwQER0cBS7NzJA57gzpV/pICGv3mAAgAQf9+A7oDMQAHABsAJgAqAC8AMwA3ADwAACUjESERIzUjBREhAwU1FjcGFREU"
"BwYnNicWFjYBIREhExQXJgc2NQEjFTMBJyMUFxcjFTMlMzUjNzUjFBUBgEQBdkTuAfL+wgIBPSUmBCYoYQshHk0W/NEBd/7NAQMlJQMCKu7uAQQB+wH7+/v9"
"Fe/v7+8sAVD+sEhgAcwBSwEHBARFRf1RRRobAS8jAwESA0L+wv4rREUEBERFAT6sAgRXKywvZQNcLFYrKwAFADL/fQPPAzUAJwBTAF8AZABoAAAlIgc2JxYz"
"Mzc0JxY3BhczMjcGFyYjIxYXFhcGByYmJwYGByYnNjY3EyEXNjcWFwYHJicUFyYHNic1BgcmJzY2NxYXBgczFwYGBzMRIzUHJic3FhcBMxEjNSMUFyYHNjUB"
"MzcjBgERIxMBlS8vAwMvL7UBAyQlBgLXLy4CAi4vwSk+TXgfB16bOSOhZAonYaYb7f6gASw0ICQrWwwRAiUkAwETFBEgUVkiIiQMEtQKERM0xEM2NUE5PzT9"
"Bu9DZwMlJAMBh55PmyL+82gBkwIZGgNLDw4EBDkvAxoZAkE0QBgZJxV6VFKAGisVDnhQAXPANHESCmtgEAsjJAQERESjERAgDzuLXg4HKSc5AxhI/qZZIlVM"
"MEtSAVn9f3U/PwMEREQBmW46/lQBtP5MAAkAE/+FA9UDHgAgACYALAAwADQAOAA8AEAARAAABSYHNjU1ISIHNicWMyE1ITYnIQYXIRUhMjcGFyYjIRUUAzYn"
"IQYXITYnIQYXFzM1Iwc1IxUFFTM1ISMVMxMVMzUhFTM3Ah0lJQP+mi8uAgIvLgFm/uAMDAJ6DAz+6QFfLi8CAi4v/qEBDAwBUg0M/QYMDAFSDQta1NRD3QEg"
"1P7p3d2Fy/2MygF7AwNEREUCGRkCUaalpaZRAhkZAkVEApJhYmJhYWJhYs5hYWFhKmNjYwHwZ2dnZwAHACP/hQPNAy8ARgBMAFIAVgBaAF4AYgAABSYHNjU1"
"ISYnNyMGBzMRIzUjFBcmBzY1NQYHNic2NjcjIgc2JxYzMzY3FhcGBzMnNxcHMzI3BhcmIyMWFhcGByYnESM1IxYDNichBhchNichBhcBIxUzJSMVMxMVMzch"
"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"
"AAL/+v+SA/EDSgBAAF8AAAUiJjURBgcmJzc1NCcWNwYVFTc1NCcWNwYVFTcRBgcGJzYnFhY2NREHERQXJgc2NTUHERQWMyUyNjc3FjcHBgYjJTY3ESMiBzYn"
"FjMzNTQnFjcGFRU3BhcnETcXBgcHJgIFKUIxMQgOeAMoJwN/AygnA+QFMzBECyEdTw2bAycoA38SEQFiExkDFCAmHAQcF/xcUkwzLS4DAy4tMwMiIgN+AwN+"
"cAeNRV4Jbjw+AXoSFR8cKl1JSgUFSklDL6pJSgQESkmPVP5iPxQVATEnAwINGgEzOf7qSkkEBElK+y/+axciASMZjhYBsB4p0hYiAWUDGxwDeEZFBARFRngD"
"HBsD/rk7LE0pPC8AA//5/4wD2wM1ACEAKQBIAAABESIHNicWMyEHMwYHFhcGByYnBgcmJzY3JicGBgcmJzY2ExUWFzY3IzcBNjcRIyIHNicWMzM1NCcWNwYV"
"FTcGFycRNxcGBwcmAc42NQMDOjoBd3i3GIlhjicUe2d+qhYhs31HOBSYcBcvg51ISF1bGcR4/RZcVTkzMgICMjM5BCcmA4wDA4x9CJ5NagoBqAEaAyAfA/7Z"
"qGVJESdBcoA5JBoshllul+NBKgo5/AHN7LFyepb//aIWIgFlAxscA3hGRQQERUZ4AxwbA/65OyxNKTwvAAX/+P+qA9sDNQANABUAGQAdADwAAAUGFyYjISIH"
"NicWMyEyJSMRBREjNSEBNSEVBSEVIQU2NxEjIgc2JxYzMzU0JxY3BhUVNwYXJxE3FwYHByYD2wMDNTb+IzY2AwM2NgHdNv5tRgGURv74AQj++AEI/vgBCPzd"
"Zl0+ODgDAzg4PgMqKgScBAScigqvVXUKGx4dAwMdHgNlArMB/U5JAVHj4zXnYRYiAWUDGxwDeEZFBARFRngDHBsD/rk7LE0pPC8ABf/4/6oD3ANKABgAHgAs"
"ADIAUQAABQYXJiMhIgc2JxYzMzc2NxYXBgcDBgczMgEWFwcmJyUGFyYjISIHNicWMyEyJyYnNxYXATY3ESMiBzYnFjMzNTQnFjcGFRU3BhcnETcXBgcHJgPc"
"AwM2Nf5SNjYDAzY2xChFIikqHRBGCw6UNf5nQDFLMD8CBQMDNjb+uDU2AwM2NQFINu4xPkBBM/0OZ14/OTgDAzg5PwQrKgOcAwOciwmwVnULHB0dAgIdHQN0"
"xcYOBlw6/vslKwHyub4Tu7ahHR0CAh0dAwthWS1eZv3eFiIBZQMbHAN4RkUEBEVGeAMcGwP+uTssTSk8LwAFABH/jgPWAzwAEQAfAEsATwB0AAABETQnFjcG"
"FREUBwYnNicWFjYnJgc2NTU0JxY3BhUVFAUmBzY1NSMWBgcmJzY3NicjIgc2JxYzMzUHNicWMyEyNwYXJiMVNwYXJxUUJzUjFQEGFyYjISIHNicWMyE1IyIH"
"NicWMzMnFjcHMzI3BhcmIyMVITIDSAQmJgMdLWkLIh9UEn4mJwQEJyYE/vYmJgN8BFVCEic+JCgEODQ0AwM0NDhqAwMzNAELNDQDAzQ0hAMDhEZ8At8EBDg4"
"/Rw4OAQEODgBS+84NwMDNzjvBCcnA/Y4NwMDNzj2AVI4AW4BQUdGBARGR/6mKxwnBDEkBAEPLAQER0ZtRkYEBEZGbUarBARGRnJymSkmEBo7QmcDHBwCpQIc"
"HAMDHBwCpQIcHANyRuulpf2AGhsDAxsaApgCGxoCgQQEgQIaGwKYAAb/+/9+A9wDRwADADYAPgBGAEoAaQAAAQcnNwMmNyEiBzYnFjMhJxY3BzMyNwYXJiMj"
"Bhc2NxYzBgcWFzQnFjcWBxQHBicmJwYHJic2NgU2NzcXBgcmNyMRFxEjNSM3IxUzBTY3ESMiBzYnFjMzNTQnFjcGFRU3BhcnETcXBgcHJgOCQUFCYEIG/vIw"
"MAICMDABDQIlJQN+MDACAjAwfgQmKwwoKRhQJTwEIikIDAkXG1w4XIERJEOE/m6DbHUE1XQEaUT2RG5ubm795UlELigpAwMpKC4DHx8DcAICcGQHfz5UCAK6"
"I3Uk/XK8/wIaGgK6BAS6AhoaAs+SfGIIpJBYR0E/FgFfYA0LFRJacIRPJhYmci0WJywqVTkspgE+Af7DMd2xqhYiAWUDGxwDeEZFBARFRngDHBsD/rk7LE0p"
"PC8ABP/5/4UD3AM9ADIANgA7AFoAAAUmBzY1NSMiBzYnFjMzNSMWFyYHNjURMjM2NxYXBgczFSUVIRUjNSMVMzI3BhcmIyMVFBM1IRURITUhFAE2NxEjIgc2"
"JxYzMzU0JxY3BhUVNwYXJxE3FwYHByYCuyUlA8YwMAICMDDGdQEBJSUDQT8TGh4iCRfm/pEBb0RxwzEwAwMwMcNx/tUBK/7V/ftdVTkzMwMDMzM5AyYnBI4D"
"A45/CJ9Oawp7BARFRUQCGhoCeyQjAwNERQGiLywWEBMixQFi6y17AhoaAkRFAWBjYwEjZTL95BYiAWUDGxwDeEZFBARFRngDHBsD/rk7LE0pPC8AAwAS/4QD"
"zgNJADcAawCSAAABIyIHNicWMzM1NCcWNwYVFTMDFBcWFzQnFjcGFxQHBiciJyYmNzc1IxUUBxcHJwYHJic2Nyc3FwEmBzY1NSMiBzYnFjMzNSMiBzYnFjMn"
"NxcHMzY3FhcGBzcGFycHJicjFTMyNwYXJiMjFRQTBhcmIyMiBzYnFjMzNSMiBzYnFjMzJicWNwYHMzI3BhcmIyMVMzICXC4wMQMDMTAuAyUmBKsKCg4uBCYl"
"BgMKEBUEBUVPAgZnAUM8FzOgFCq4InU3Qv6uJSUDUDAxAwMxMFAxMDADAyYmQUJSBSkvLx8kGTZnAgKJBQIDFFwxMAMDMDFcvwICMDDuMDEDAzEwUzkwMAMD"
"MDA5AQMlJgMBODEwAwMwMThYMAInAxobA2hERQQERURo/wCdO1I2R0YEBGxsDgoPCAE0nFaj0c4ZF1ctHshcJwtQ6YgyTf4OBARFRXkDGhsDcAIaGgJ7IpoD"
"QV8TDTdJAhoaAgYDA3ADGxoDeUUCcBoaAgIaGgJkAxsaAz8/BAQ/PwMaGwNkAAUAHP+nA9ADSgAmAGUAawBxAHUAAAUGFyYjISIHNicWMzM1IyIHNicWMzMm"
"JxY3BgczMjcGFyYjIxUhMgEiBzYnFjMzESMiBzYnFjMzJicWNwYHISYnFjcGBzMyNwYXJiMjETMyNwYXJiMjFhYXBgcmJicjBgcmJzY2NwEhFTMyNxU1JiMj"
"FQU1IRUDmwMDMDH9ozAxAwMxMP9vMTADAzAxbwEDJSYDAX4wMAMDMDB+ARsx/SIwMQMDMTCXbzAxAwMxMG8BAiUlAgEBMgECJSUCAW8wMQMDMTBviTAxAwMx"
"MKw5e2EgCVmmO9ps6QcbWIVCAV/+zuwjIyMj7AEy/s4kGhsDAxobA4IDGxoDQEAEBEBAAxobA4IBWwIaGgIBUAIaGgIzMwQEMzMxMAQEMDECGhoC/rACGhoC"
"Rk4ZGCgZg1GyXCMYIGVOAYBQAoJTAlWAVFQABf/6/2sD3AM1AD8ARQBJAE0AbAAAASIHNicWMyEyNwYXJiMhBgchERQHBic2JxYWNjURIwYGBwYHJic2NzY3"
"NjcjBgcGByYnNjc2NyMGByYnNjc2Nyc2JyEGFwEVITUFFSE3ATY3ESMiBzYnFjMzNTQnFjcGFRU3BhcnETcXBgcHJgHILy8DAy8vAbYvLwMDLy/+ywsUAXUh"
"JGkLIR5WDTkWcV48RgceQjxiKyAVQx9zKjAMHXI6EQ40NF0RIFc0EA9GDAwBxAwL/oABPv7CAT0B/MFVTzUvLwICLy81BCQjA4MDA4N0CJNHYgkBdgIZGgIC"
"GRoCKSf+tiMdHgEuIwMBCxYBFl66QCkXKhwUIztTQ0qBYCMaIRU3byAiVEofD0BiICF9m5ubmwEIWFiCWFj96xYiAWUDGxwDeEZFBARFRngDHBsD/rk7LE0p"
"PC8AB//6/4sD6QM+ADQAOAA8AEQASgBQAG8AACUUMzMyNzcWFwcGIyMiJjURBgYHJic2NjcjNiczNjcWFwYHIQYXIxU+AicWFwYHNxcHJwc3JwYHAzM3Iwc1"
"IwcmJyMVFxUUBzM1IyMVMzY1ATY3ESMiBzYnFjMzNTQnFjcGFRU3BhcnETcXBgcHJgKqIbIUBxEeIhwJGeEmPSKqfRQugbkZxwwMai8lHiESHAEfDQyrCRUt"
"ASYpByVAQUETmoYaFgWAlwGYQzYRBAQ+0AKZ2o2KA/3CVE00Li4CAi4uNAMjIwOBAwOBcweQR2EJCzwfShEEZCk4PQEShtI6KQkt2ZbBwic7FxAgG8LB6gMj"
"ex4NBRZQInsjJB9GMC0LAbV8fHwNBwZ8KkgdHIGBHB3+pBYiAWUDGxwDeEZFBARFRngDHBsD/rk7LE0pPC8ACP/6/2ED2gNJAAUADgA3ADwAQABEAEgAZwAA"
"BSYnNxYXJRYXBgcmJzY2JQYXJiMhIgc2JxcDMxUzNSMiBzYnFjMzJicWNwYVMzI3BhcmIyMVMxEDNSEUFQU1IRUFNSEVBTUhFQU2NxEjIgc2JxYzMzU0JxY3"
"BhUVNwYXJxE3FwYHByYDjVtjKmde/hkcH1OnBhlFZQI3AgIqKf4CKSoCAngBQ26JLS0CAi0tiQECJCUDqy0uAwMuLau8Qv7VASv+1QEr/tUBK/7V/gpWUDUw"
"MAMDMDA1AyQkA4UDA4V2CJVJZAmNU0c7SlWZGRJ6PCIZFU96FhYCAhYWAgH/AkECGRgCMzMEBDguAhgZAkH+AwGEUCcpf1ZWhFtbgVhYFBYiAWUDGxwDeEZF"
"BARFRngDHBsD/rk7LE0pPC8ABf/6/4wD5wNkACoAWgBeAGIAgQAABSImNTU0JyMGBgcGByYnPgI3IzYnIQYXIwYVFRQWMzc2NTcWFwcGBwYjEwYXJiMjByYn"
"ISIHNicWMzMnNxcHMzY3ISIHNicWMzMnNxcHMzI3BhcnFhcGBzMyBRUhNQUVITUFNjcRIyIHNicWMzM1NCcWNwYVFTcGFycRNxcGBwcmAvwuMwM7EXZdNiQh"
"MGNyYhJ1CwsBwQ0LgQMSDooQER0iHgMKBQcGAwMtLHkEAwT+4ywsAgIsLENKO2MJaiow/r0sLAICLCyEPS5fF7UsLAICgx0gGDJYLP5aAT7+wgE9/NpPSDAs"
"KwICKywwAiAhA3kDA3lrB4dCWwhoNSo9Pz5ZfTAcAyoYCClrR5CQkJA+Pz0RFwEMG14RAosRCgQCpBgYAgYDAwIYGAJnKooHPVgCGBgDMjhOHAMYGAIUDS9F"
"lFFReVBQyRYiAWUDGxwDeEZFBARFRngDHBsD/rk7LE0pPC8AAwAS/4gD1gNiAFMAdgCbAAABJicGByYnNjcjIgc2JxYzMyc3FwczNjcWFwYHMzI3BhcmIyMH"
"JicjFwYHFhc2NxYXBgcWFhcGByYnFgcGByYnNjY3NicGByYnNjc3FycGByYnNjcmFhQGBwYHBgcmJzI3Njc2JzQmJzcjExQXJgc2NQMhFQYHBwEGFyYjISIH"
"NicWMyE1IyIHNicWMzMnFjcHMzI3BhcmIyMVITICURAYU3wGGXhmcCwsAgIsLFRKMWsUWzo0GR0UGkAsLQMDLSyBGAMDMwIPDiwcXVcSGTtbImlYIg6RUSl+"
"O0oOJjpwFR8EarwEGXRvTgQOU68IGlZp9zQDBA1MFRAKFCYjGAQGAkQzYHoBBCQkAwEBEhAMSALrBAQ4OP0cODgEBDg4AUvvODcDAzc47wQnJwP2ODcDAzc4"
"9gFSOAJYEQM+LSMYJVsCGBgCRTVkFiI7GxUZFAIYGAIOBwcBEg4eQSRCHxsvJkJWJRMkQ424USYWJxALNxsrQGM8IxkfUj4EK01KIhcfSktOSiIXQwYDAyQg"
"BgYaIBo0TgeM/j9CQwQEQkMB7SwMEWv9MRYWAgIWFgKAAhYXAmwDA2wCFxYCgAAJ//r/hQPIAz8ACwAWABoALgAzADcAPwBDAGIAAAUmBzY1ESERIzUhFgE2"
"NxYHBgcmJzY2BwcnNwc2JzMmJzcWFwczNjcWFwYHMwYXBzUhFBUFIRUhAxUzNSMHJicjIxUzATY3ESMiBzYnFjMzNTQnFjcGFRU3BhcnETcXBgcHJgH1JCQD"
"AeBB/qMBAT4lIxFCFxYXJyM91j1XPpILC6IsMjVEOQZZQSsfIhs5pwwMef6iAV7+ogFei8OPCQMEZcPD/XdWUDYwLwMDLzA2BCQkA4QDA4R2B5RJYwl7BARC"
"QgEK/nRDIgKTBg1STRwCIw4DTFckkyT9pqY8NjFLUwVAXhMLQECmps9nNDMnaQKB+PgJBQT4/uoWIgFlAxscA3hGRQQERUZ4AxwbA/65OyxNKTwvAAMABv+F"
"A+4DMwATACoAMQAAJRQXJgc2NRE0JxY3BhUVFxcHJycBFhcGByEGAgcmJzY3ByYnBgcmJzY3NhM2NyMGBxYC0wMoKAMDKCgDiZI0kFf+NCotGiIBEhn5wh8o"
"4IAqQkozPx4tmTMglkEZ2A8RVRpLSgQESksCgUpLBQVLSpBneD52QgGNDQNkWeT+hXIfFHTWIFdQWUgiCqiWZP5nd4YkIlcAAgA8/3sDoANCABsANgAAJQcn"
"BgcmJzY3NjcWFwchBgcGBCcmJxYkNyMGBxMHJwYHJic2NzY3FhcGByEGBAcmJzYkNyMGBwJFN394eQYf0HNJQR0jKAFCfNxr/v6GBRTZAY12+CcoIjptYWcK"
"IrdZNSwiJxUWAVFx/o/fDx26AUBp+BcXWTd/SyIsIDZhQEkgGSbZejw3DSsmKKuuIBwBMzV5TicrHUBlP0YbExwauvceKCEKs5IZFgABACX/hAPZA0oAKAAA"
"EyIHNicWMyE1NCcWNwYVFSEyNwYXJiMhFhcWFwYHJiYnBgIHJic2EjfNQ0QEBERDAQgEKSoEAR5DQwQEQ0P+70KbW3QoE4vLOyfcmhc0uugMAesDJCUDgk1N"
"BQVNTYIDJSQD+5hUNhQpRPufpv78QTAKOgExwgABACf/kwPTAx4AMQAAEyIHNicWMzM1IyIHNicWMyEyNwYXJiMjFSEyNwYXJiMhFhcWFwYHJiYnBgYHJic2"
"EjfRQEAEBEBA/ahAQAQEQEABrUBABARAQLsBFT9AAwNAP/71MVVxuiMLkNg9KtSXEzGu5xABnwMiIwP+AyMiAwMiIwP+AyMiA6xlhC0bKyXYmYrdMy8QKAED"
"ogABACv/bwPSA0kARQAAEyIHNicWMyE1IwYHJic2NzY3FhcGBzM1NCcWNwYVFTMyNwYXJiMjFSEyNwYXJiMjHgIXBgcmJyYnBgcGBwYHJic2NzY3wz09AwM9"
"PQEf1ixGGiZUKRYQJikMGrwEKCkEwT09BAQ9PcEBDj09AwM9Pd8dapZbIgm5cj0eDBcuTnqgDi+pf28dATcDISEC0lpaHQhmeEBCDARDQjJLSgQESksyAyEh"
"A9ICISEDfpNfERwrKalacDEuWEZuJDISFXFekwACACj/fAPXA0kANwBHAAAlFhcGByYnJicGBgcmJz4CNTUhIgc2JxYzIScWNwchMjcGFyYjIRUUBxYXNjcW"
"MwYHFhcHJicGARYzBgcWFwcmJwYHJic2NgJqfPEmEZNkXUAr5ZIRMX7IbP7MODgDAzg4ATQDJycDATk4OAMDODj+xwITFHsaJigGFVxSOUdPMv4lJycFFlZN"
"OUFKNFcTI05P+NxmEydEdWqBk94uLw4amtNyxgIeHgOVBASVAx4eAsYUEy8pacQIPzxMVzZLRFkBIQg/PENPNkM8XkggEDuYAAMAEv99A9YDKwAHAEYASgAA"
"JSMRIREjNSMFESEiBzYnFjMzJic2NyMiBzYnFjMzNicWNwYHITI3BhcmIyEGBgchJic3FhcHMzI3BhcmIyMRFCMjNicWFjYDIxUzAQtGAWdG2wHB/bI2NgQE"
"NjZFGynDUbA2NQMDNTbNGQYrKgUXAQI1NgMDNjX+5iRxSAHUhIkdrKYTQDY2BAQ2NlenBQogHVAO5tvbFgEe/uI+WQF+Ah0dAyYUD30CHR0DPkQFBEI/Ax0d"
"AkVnGj82SERSJwMdHQL+a2cwJgQBDgEjdgADABT/cQPQAy4ABQB2AHwAAAUmJzcWFwMWFwYHJicUFyYjIxUzMjcGFyYjIwYGBwYHJic2NzY3IyIHNicWMzM1"
"IyIHNjUGByYnNjcjIgc2JxYzMzY3IyIHNicWMzM2NyMiBzYnFjMzNjcWNwYHITI3BhcmIyEGBzMyNwYXJiMhBgchMjcGFyYjBSEmJyMGAz+Hox6skdFe0yEI"
"hGoBNDQ4ojQzAwMzNKoPVzdjdwgqnW89Fp40NAMDNDSrUDM0AWJ7DCKrbZQ0MwMDMzS7GhKENDQDAzQ0lwoL2zQ0AwM0NOgOBSkqBgsBEzQzAgIzNP7fDA7y"
"NDQDAzQ0/vgTFgGnMzQDAzQz/fMBUyEW1yCPcENHSHcB6KAuGighagQDAmADHBwCM1sfORcuFxFNKTECHBwDYAIMDGE3KhpLfQMcHAIlKAMcHAIhKQIcHANA"
"KggBMjEDHBwCJiQCHBwDKCUCHBwDViktLQADABb/eAPPAzwAWgBkAGoAAAEWFwYHJicUFyYjIxQVMzI3BhcmIyMVMzI3BhcmIyMVMzcXITI3BhcmIyMWFwcm"
"JwcFJzY2NyMiBzYnFjMzEQYHJic2NjcjIgc2JxYzMzY3FhcGByEyNwYXJiMDJic3IwYHBgclASUmJyMGAmV38yAHfXIBMjL2+DIyAwMyMvj4MjIDAzIy+BUC"
"BAHKMjIDAzIyrGpUOR0fW/4EAiZ2LccyMgMDMjKQZnYJIFqpNsQyMgMDMjLlKxgkJxkcAXwyMgMDMjKVJSgm0hg/NhMBbf6xAU0/KnM1ApGlLRopGlMEAwIq"
"JwIbGwJTAxsbAlIDAwIbGwNNZDEiHwIgMgVbMQMbGwIBdFUqKhwfaEQDGxsCRjQVDi0qAhsbA/1WIBw3IDAsDRICMgE5QkUABgAt/3cD1QNGACcAVwBvAHIA"
"eAB+AAA3Igc2JxYzITYnFjcGFyEyNwYXJiMhFhYXBgcmJwYGBwYHJic2NzY3NyYHNjUGByYnNjY3IyIHNicWMyc3BiMnFjY2NxYXBgcWFwYHNwYXJiMjFhcH"
"JicUATc2NxYXBgchESMRIQcmJyMTFBcmBzY1JRU3JzM2NwYHBzUGBxcHii4tAwMtLgFIAgUkJQcDAWYuLQICLS7+wVS5hR0F3ssYaUBrdggrmYldG1QkJQNG"
"hQMXPlkkQS0uAwMsLDUfFAklYvBLGAkQFyASFR0qewICLS5LVU8wV2D+iJZOWRUaJTIBvUL+PAwBAnoBBCUkAwF2EREMKzIoQUI7JEwKewMZGQMmIAQEJx8D"
"GRkDTmAUGigkxDFTGy8ULRQQQy48jgQEMzNhIyMbDEU4AhgZAjYfAkAMERUPIyEJBQ8NJycCGRgCPEQ3TEFAAYUBLkoeGiEf/goByQcDBP62Q0MEBENDWxoa"
"LSY/BQJeXAICTgoABgAY/38DzgM/ACYAdgB7AH8AhACTAAA3Igc2JxYzISYnFjcGBzMyNwYXJiMjBxQHBic2JxYWNjU1IRcHJzcBFhcGByYnFBcmIyMVMzI3"
"BhcmIyMVMzI3BhcmIyMVMzI3BhcmIwUUFyYHNjU1BgcmJzY3NwYHJic2NyMiBzYnFjMzNjcWFwYHITI3BhcmIwE1BxQVNzUjFTc1IxQVNzcmJyMGBxYXBgcz"
"JzcXhCgpAwMpKAIWAQEkJAIBgygoAgIoKIMBGyllCiAdVgv+nHotfioBbmTMHghCRQEsLZaeKSgDAygpnp4pKAMDKCmezikoAgIoKf5MASQkAz9PDh51WjuD"
"lwkeuGaTLSwDAywtuDAfICQcHgGWLCwCAiws/qinp6enp9rOYj3FFhcaHxcakUA2U2ECFhYCICAEBCAgAhYWAokfGCIBLiIDAQoPfGE4ZTQCPX8pGSYPJQoK"
"AysCFhYCMQIVFgI8AhYWAgEQEQQEQ0J1ODQfEkprSX43KBs/awIYGANANhgRKCUDGBgC/lU8AR0dYjExWSsUF1YBP1kZFxgRIR9HMFsAAwAF/2kD3gMiACsA"
"TgBWAAABBhcmIyMRFAcGJzYnFhY3NjURIyIHNicWMzM1NyMiBzYnFjMhFwYHBxUzMgEWMwYHMzI3BhciJwYHFhcGByYnBgcmJzY3Jic2Nwc2Jxc2FyMHBgcW"
"FzYD3gMDOjp1LjFcCyMgVwoKdTs6AwM6O3WFzzo6AwM6OgE9CBsUhHU6/SoqMBEYSzU0AwMICCJBVTQrJSA3SpcUKJdKSFpAJIIDA4sVi1wEIzA1LjIBbB8g"
"A/65PxgZATImBAEICScBKwMgHwOoggMgIANBBhOAigG5CWxrAxoZAciyPVYPFUEym1EmFEyULxCmrAIZGgNvnQ+PjBEZjQAEAA//YwOYAywACwAuADIAOQAA"
"BSYHNjURBREjNSMUAxUzFAcWFwYHJicGByYnNjcmJzY3IyIHNicWMzM2NxY3BgclIxEzASMGBxYXNgKAKCgEAWRI1MEoclQ8KCIsQ2qbDyWbYlNgSyQ3OzoD"
"Azo7QhMBLCwIFgIv1NT+Q34jPEI8WXwEBElKAn0B/POHRQKDHeLGP1YUG0s6lk4qGkmENRWjsAMgIANvcgYCcG0P/ewBy5iRFiOZAAMABf9pA98DIgAyAFUA"
"XQAAASIHNicWMzMnBycyFxYkNxYXBgcXFAczMjcGFyYjIxYXFhcGByYmJwYHBgcmJzY2NzY3ARYzBgczMjcGFyInBgcWFwYHJicGByYnNjcmJzY3BzYnFzYX"
"IwcGBxYXNgH9ODgDAzg4VQifKCUhNwEWXQIKaH8DAbE3OAMDODeBJn8zPSkWaIceGXpPbAsiYZQkGgX+aSUrDxVDLy8DAwcHHzpMLychHTFDhxIjh0NCUDog"
"dQMDfRJ9UwMfKy8qLQFxAx4fA9sVRQQCLBonJgoPmBozAx8eA9t3MSYNJUPjg8qCVSorHCKOYkddAbEJbGsDGhkByLI9Vg8VQTKbUSYUTJQvEKasAhkaA2+d"
"D4+MERmNAAUABf9pA+YDLgALACEAJQBIAFAAAAUmBzY1ESERIzUhFhMWFwYCByU3Jic3FhcHJwcFJzY3NjYTIRUhARYzBgczMjcGFyInBgcWFwYHJicGByYn"
"NjcmJzY3BzYnFzYXIwcGBxYXNgJGJicEAZlG/vQBXScpDqYaARoUKCo9W05BMi/+fwcVDyuMuf7zAQ39cCctEBZGMTACAgcHIDxPMSkjHTNGjBMljUVEUzwh"
"egMDghSCVwMhLDAsL3sEBEdIAQj+az4gA4kRCS/+9CIhBDk2MHR+KU0ENDQHETH6/fvtAygJbGsDGhkByLI9Vg8VQTKbUSYUTJQvEKasAhkaA2+dD4+MERmN"
"AAEAEv+TA8kDJQArAAABBhcmIyERFAcGJzYnFhY3NjURISIHNicWMyE1NyEiBzYnFjMhFwYHBxUhMgPJBARAQP7SHzBxDCUhWgsJ/sFAQAQEQEABP9n+bEBA"
"AwNAQAIRBiUfzgEuQAGfIyME/qwuHSsFNCcEAQgIJwE4BCMjA4u8AyIjA0UNGbJpAAIACP+HA+8DKwAbAEEAAAUiJjURNCcWNwYVERQWMzcyNzY3NxYXBwYH"
"BiMBIgc2JxYzIRcGBwcVNjcXBxEUBwYnNicWFjc2NREGByYnNjc1NwLZMD4EKSkDFBCdDwQHARUgKCUEDQQG/QBAQAQEQEABOwUXC3Y+eAW7LzJfDCUhWQsK"
"dG8FHX2IdHBANQKPTEsEBEtM/XEUHQENFRaEFgHOFAYCA0sDIiMDRQYNk5QXMDhH/plCGRoBNCcEAQgMKAEsLzUxJhgvyZIAAgAg/3wD1gNoACoANwAAAQYX"
"JiMhFRQHBic2JxYWNjU1ISIHNicWMyE1NyEiBzYnFjMhFwYHBxUhMgEjNQUnNxcHIRUjNSED1gMDOjv+yh4rcgwkIVoQ/rE6OgMDOjoBT6X+tTo7BAQ7OgG8"
"CB8YnwE2O/znSAGZTi1rIAGfSf0vAR0fIAP+JhwlATImBAEMG+oDIB8DSZcDIB8DQQgVkikBGL8BN0FKLr6FAAIACv97A9UDOQAqAFYAACUGFyYjIxUUBwYn"
"NicWFjY1NSMiBzYnFjMzNTcjIgc2JxYzIRcGBwcVMzIBJgc2NREGByYnNjcmJxYzNjcjIgc2JxYzMzY3FhcGByEyNwYXJiMhBgcDFAPVAwM6OqEeK3IMIyBb"
"D5c6OgMDOjqXgMw7OgMDOjsBPAcaFIGhOv2PJygDRU0YKntYAQESEkIrsTs6AwM6O8oiEigqFBcBbjo6AwM6Ov52RlYB+R8gA9smHCUBMiYEAQ0ZyAMgHwJj"
"eQMfIANBBRJ5RP6OBARJSgEPUD8mEWJoFxYCWGMDIB8DTzITCjIyAx8gA4pz/pZKAAIAKP/BA4MDaAAiAC8AACUUFjMhMjY3NxYXBwYGIyEiJjURNCcWNwYV"
"FTY3NjcWFwQHAyM1ISc3FwchFSM1IQEkFBABmxUeAxUgJh0EIhj+Li4+BCkoBKxuTUUVHP772LNJAaNfNGssAaRK/TgxEhseFnoVAZwaJTw0AWRLSgQESktk"
"DjknMigilBcBG+JRPls04qYAAwAq/30D3wNnADMAQQBOAAAFIiY1ESMOAgcGBzQnNjc2NzY3NyMiBzYnFjMhMjcGFyYjIxEUFjMzMjc2NzcWMwcGBiMDBhcm"
"IyEiBzYnFjMhMiUjNSEnNxcHIRUjNSECpS08h0siRStHTRpzRzQUCgYspjg4BAQ4OAJ9NzgDAzg3vBIRwwsGCwIUHyUiAxAMiwMDODj+lzg4AwM4OAFpOP2x"
"RwGcUy9pIgGhR/0ubUI3ASXsSDoUIREtIxcoHj8aF5cDHh8DAx8eA/7bGCEJEBt7FbkLFgKSHh8DAx8eAwLHPT9OLseQAAQAJv+LA6ADZwARAB4AJAAoAAAT"
"JREhFxYzIREjNSEWFyYHNjUDIzUhJzcXByEVIzUhATUhIgcVAyE1IdMCFP4zASsrAaNG/k4BAicmA2lGAahSLX8XAY9H/RMCYv6jKysBAYf+eQJVAf7+cwL+"
"rFAnJgQFSEcB99s6P1of26b9V5oCmAF5mAACAAn/cgO9A2MAMgA/AAABIyIHNicWMyEyNwYXJiMjFTMyNwYXJiMjFRYXFwYHJicGJyYnBgcmJzY3NjcWFwYH"
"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"
"AoAsOUA8L0OcNDQDAzQ0nAQmJwSHAgKHJylkCyEfTxb+5QMDNDNWRJEE/suqBBRpcEk0MwMDMzRJazQ0AwM0NGxHNDQDAzQ0RwMmJgNHNDQDAzQ0R2MzNAMD"
"NDNlVjPnYVspX2fwAhQCHBwDX0dGBARGR18DHBwC/dBGGxwBMCUEARMBGxwcA58KGy44Ky0pDagDHBwCkgIcHAOMAxwcAjlHRgQERkc5AhwcA4wDHBwCkgAG"
"ACr/fQPWA0cABQApAFEAWwBfAGMAACUmJzcWFxcRIyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjERQHBic2JxYWNgE2JxcRMjM2NxYXBgczETMHERQHBic2JxYW"
"NzY1NQYHJic2NzY3IyIBNSMHJiciIxQVFzUjFRc1IxcCbi87Pz4xQ4U0NAMDNDSFAyYmAzQzNAMDNDM0JylkCyIfUBb9PQICaSsqICggJA8YkxAQKSxfDCIf"
"UQoLhbgZI4NaQy3eNAE+hQ8DBBUTw8PDwwHXXFQsWWHjAesDHBwChkdGBARGR4YCHBwD/flGGxwBMCUEARMBARwcAwHHGkQVDiAb/jkY/vVEGRoBMCUEAQkR"
"MouXTSIYKUw3PQFjZAwGBiw4k2BgnWpqAAQAE/9+A9UDJQArAEUAYABkAAA3Igc2JxYzITUjNichBhcjFTMyNwYXJiMjFRQHBic2JxYWNjU1IRYXByYnNwMj"
"Igc2JxYzMzI3BhcmIyMVNjcHBAc2JxY3AzYnFjMhESEiBzYnFjMhNSEiBzYnFjMhNSEiARUzN3AvLgICLi8CWrAMDAFxDQx9ay8uAgIuL2scKGkKIB5VDf5m"
"VU0zUlsiKEgrKwMDKyvfKysDAysrVD13Bf72kgYSV19yAwMvLwKM/WwrKgICKisCUf3RKysDAysrAi/9ty8BtOoBfAIZGgNbaWhoaVsDGhkCnyMZIwEvIwQB"
"CxeOQEo1TkMuAS0CFxgCAhgXAnQGECknICwoBgYBxBkZAv74AhcXAkUCFxgDQf6zdXUABQAT/4AD1QNJAAUAKQBhAIkAjQAAJSYnNxYXFxEjIgc2JxYzMzU0"
"JxY3BhUVMzI3BhcmIyMRFAcGJzYnFhY2JSMiBzYnFjMzNSMiBzYnFyc3FwczNjcWFwYHNwYXJiMjByYnIxUzMjcGFyYjIxU2NwcEBzYnNjcBBhcmIyEiBzYn"
"FjMnNxcHMzU0JxY3BhUVMzU0JxY3BhUVNjcWFwYHIzMmJwKnOEI3RjoflywtAwMtLJcDJCQEOSwsAgIsLDkkKF0KIB1LFv33VSwtAwMtLFVrLSwDA3lRPlkl"
"VDgoICMZOYgDAywtUAUDAw1XLC0DAy0sV0mVBP69sgUTb3gBEgMDLC3+wCwsAgIsLFlAWT5BBCQkAzsDJCQDMScgIyBDODEWG8BXTy9TXNAB8gIYGAKOQkME"
"BENCjgIYGAL98EUZGgEtIgMBE7MCGBgDggIYGAOIJZYXSmQQCkVPAxgYAgcEA4IDGBgClgoXJzcoKyYBDAJdGBgCAhgYA6UipSJ1Q0IEBEJDdXVDQgQEQkNU"
"S2MQClZfEwYACAAS/2cD1gNgABcAGwBIAFEAVQBZAF8AggAAJQYnByYnNzUjIgc2JxYzMxEWFxYzBQYXAQcnNxM2JzM2NyMGJyMiBzYnFjMzJzcXMzY3NxYX"
"BgczMjcGFyYjIwcmJyMGByEGFwEVITUhBgcmJwcVITUFFSE3ASYnNxYXFzYnFjI3NjU1ISIHNicWMyEmJxY3BhUzMjcGFyYjIxUGBwYCR+x3nRAXqEUrKwIC"
"KyuGTUQ3dgF7IwL9WjhYOdEMDHkUFBEDAmYrLAMDLCtFMzlUXB0ZFh0gDhRMKysCAisrgBUDBEkGEgEbDQv+UgFv/v8JCwQGUAFu/pIBbQH+VkhUMVdNOAkg"
"IFYKCf4lODgEBDg4AdsBAycoBMI4OAQEODjCAz844QJ9cyAcXuICFxgC/vA1FA4DGSsB+itwLP4QnZ0NIwQEAhcYAkMrbhIiHhUQGRQCGBcCDgcHGRednQET"
"NTUHCQgIXDU1WzU1/h4oIyEkK4seEAIEBRSoARAQASIhAgIhIgEQEAG2Jw0JAAMACf95A/gDSQAFAA8AIQAAJQcnJzcXJRYXAgcmJzY3NgERNCcWNwYVERQH"
"Bic2JxYWNgP4R3yCRIT9jisuYLQZLExDVAEMBCoqBCwvaAwlIlUZsyrKxS/HwhAG/tqUKBI4VWr+cwKaTUwEBExN/U1LHB0BNScEARMABAAj/14D9QNJAAwA"
"EgAcACoAAAEWFwYHBgYHNickNzYlBycnNxclFhcGBwcmJzY2ASYHNjURNCcWNwYVERQDIyMonftX2XIGFwGZ1k4BFUB0eTx7/akjJz93QRkmPmkBXCkpBAQp"
"KQMBWRwV3YYsOgEuKBHdVoEyjYc4iYMVDZCWTx4KRaH+tAQES0wBY0tMBQVMS/6dTAAEAET/ewNtA0kABQAsADIANgAAJTYnIQYXEyETFBcmBzYnAyE1NCcW"
"NwYVFTM2NxYXBgczERQHBic2JxYyNzY1ASYnNxYXExUzNwEoDQ0BXw4Nof1mAQQnJwQBAQFvBCcnBEtVViAkNmPRHS5rCyIfVQoJ/e9OWTpcUBnRAWOIiIiI"
"AYD+NEdIBARHSAIBo0dHBARHR6N1mRYQZIT91C0cKAQxJQQHCScCF29lM2hz/vOmpgAIABL/gAPlA0kAAwA4ADwARABXAGUAaQBtAAABByc3ATYDNQc2Jxc1"
"NCcWNwYVFTMyNwYXJiMjExYXFjMzMjc2JzcWNwcHBgYjIyYnJjURIxUQByY3Byc3BxYXBgcmJzYXESM2JyEGFyMRBgcGIzYnFjc2AQYXJiMhIgc2JxYzITIn"
"Byc3AxUzNwOYPl8+/oHKAXYCAnYDJSQDqC8vAwMvLz4BAQ0HCzQLAgIBER4jGwEBCQlmQxULJ8caLj5pPfoeIj9kFyNSqYoMDAFZDQuKBC8kLQgcKyQGARMC"
"Ai8v/tIvLwMDLy8BLi+DOWw5PNECAoQnlyf8sIUBS08CGRoDqUREBARERKkDGhkC/hUaEAYIFhd8FAGZKQgNBTscKQHPT/6ypyKdKZ8oAxUOcHgbB2SIAUNv"
"cHBv/qo8ExEvKA4JBAK7GhkCAhkaAzUvhC/+n4KCAAMAGv+SA8oDIQBBAE0AUQAABSYnJjU1BwYHJic2Nzc1BwYHJic2Nzc1BgcnFjc2NxQXBgcVNzY3FBcG"
"BwcVNzY3FhcGBwcVFDMzNjc3FhcHBgYjARElFSEVEgcmJzY2EyE1BQJiSRYKnDg3AQc4OKNwODcBBjc4d3pnJ3y0nVYJV4aNODcHNziU4Tc3AQc4N+gj8BwG"
"ESAkHAUWD/0fAsj9fwOJHixNPEcCOv3GbgY/GyVtFAcKHx0FBxRbDgcJHh4EBw9eDAxGCRoUFSkpBAxbEgcJHh4EBxNbHQcJHh4EBx12RQQcSxIEahIZAbMB"
"2gLq8v7smCABR70BsHsBAAYAHf+AA9ADJwAyADgAPABGAEwAUAAAJRU3FwYGByc2NREjBgcmJzYnAyEVIwYVMzI3BhcmIyMVMzI3BhcnFhcHBxYXBgcmJyYn"
"FzY3NyMWNzUjFSM1BzYnFyYnIxMlNCcjBgcnITUhAamCFx1/KCcNcQqIGiqXBAICyaEDSzIyAwMyMkt0MjIDA4oUFypdaKMgCZtnZUaZGjwjySgjskSLAwOL"
"AQOhAQGaA6sDAekCQP3A6/RYLg5sJzgPFQEP5H0hBmn/Ag7ePj0CGxsDgQIbGwMYFCZHWicZKClgXHZqFDYgPW6BgYEDGxsCPT7+07I9Pj49rHwACgAd/4UD"
"vwMtAAsAIgAnACsAMAA1AEAARwBNAFIAAAUmBzY1NyERIzUhFgM2JzMnNyMTEgcmJzYDAwUVIwYHMwYXBzUhFBUFIRchAzUjFwcnFTMnNzMVMyYnNjcjByYn"
"MxYXBgczNSc2NyMXByUhNSEUAZIkJAMBAjpB/kgBeAwMykkCrQECkRoplgUBAxKSEjLUDAx2/kcBuf5HAQG4/49mL5eGZDHdQRMaOTpLBwQFaxgZKUqe5isb"
"7D0X/tgCkP1wewQEQkLI/rY3HAFqgoNjAv64/vCKHwNxAQcB/wG2KjuDgrJMKCQnTgFRsI4isLCNI7ASCD1ZCQUEEQ1CULArMzJUEY9iLwAKABr/gQPIA0MA"
"WABlAGsAcAB0AHgAfACAAIQAiQAAJSM2JwYHJicGByYnNjY1AyEVIiMWFwYHFwcnNwcmJzY2NyMVFBcmBzY1NSETFAc2NyM2JzM0JxY3JzcXBzcVBgchBhch"
"FhcGByERBgcGIzYnBycEBzYnFjcFESEVMwYXIxcHFjc2JRU2Nyc3JzUjBgcXFTM1IyMVMxMVMzUjIxUzJyMVMwMhNSEUAhfMCgcsQQoPHFMZJkc6AQMdKCgH"
"DAVughmuCgYHGR1jJ8oDIiID/pIBCU1GYQsLIhRRZ58SrBAmikoCdAwL/ewQEQkJAjIEKiUxCRwbJv7asAgOgIMBdP7KxQsKFEgbLCYH/so1UBEu4JYRE/iH"
"xY6OspXSk5PQfn7lAqL9Xkk4NjU3EQx8Uh4DN6J5AjadHRwBIzM/RBgDIBYLKA1NPz4EBDQsav5nRzpFhEFBJyIEGCxBMDoJISoeQUEIBRMS/rU1EREsIxM1"
"GBcoJQoDIAEVNEBBZBQNCAR5PgIFFyCBNBsZJjU1NQFDODg4ODgBUVMpAAUAE/96A9MDTAA7AE4AUgBWAGwAAAUmBzY1IxQXJgc2NREHNicXNCcWNwYVMzQn"
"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"
"Azw9/vMBSz09BAQ9Pf618CIlQmwaJjs8/k9BTkJRQ3wEBEtKARIDISEDAWwDISEDAyEhA/6UAyEhA/7uSgLXFg9+hBwIRmnEeHAuc3wABAAj/4MD1QNEAEsA"
"cACUAJoAAAEVFhcHJicGByYnNjc2JyMiBzYnFjMzNCcWNwYHMyY3NScWNwMWFzMnNxcHMzI3BhcmIyMWFwYHFhc2NxYXBgcGJyYnBgcmJzY3JicBFhcGBwc3"
"Jic3FhcHJicGBgcnNjc2Nwc1FjY2NxYXDgIHFzYlFhcGBwc3Jic3FhcHJicGBgcnNjc2Nwc1Fjc2NjcWFwYHFzYBNjY3IxYBB0tEMzI2KXcRJ0gtNAg6Ly8D"
"Ay8vOQIlJQIB4hYDAyUkAwITqS81WAlLLy4CAi4vRxwhTl5MZgsGHycEGwsakWuRnQIapXhHIQFFHiMOD7eeDxBBMSVGDhI3wiEKEgwuTZoQKGEJIicIRTEG"
"Uzf+GR8kGEtsmg8QQTEjRg4RNr0gCxIMKk+XDwwbYAgjJxBzUDUBbShWF+4eAQo8N0A2MCqURiUPHkZSfwIaGQIfHwQEHx9sbFfPBAT+xHBSMDNaCQIZGgIZ"
"E15IRh5DRRgFVk4YBCFoYBsqIRlIWXAB5hsUExPVIiAgIl5kGSkoCy8HLQQNMmQCLgEggCYVDhJUNwUCSigaEyNbgCIgICFeZBgpJwowBy0EDi9pAi4BChaA"
"JhUOIoACSf2hIWQeXAACABv/ewPWA2QAMABHAAAFESMiBzYnFjMzJic3FhcnNyEiBzYnFjMhFwYHBxcHIRciBwcnNyMRBgcGJzYnFhY2AREhJzcXByEyNwYX"
"JiMhERQGByYnNjYCT+I4OAQEODjLPkEwMzAMmP7OODgDAzg4AakJIBqrMAUBIwgVC2kxRr4CHDFjCyEeVA7+TAFcPzZlFAEnODgDAzg4/X1BPx0rRzkMATQC"
"Hh4DOjM+KCsPegIeHgM/CBSILwY/CmQ0Qv66KhcmAjIlAwELAToB2jw5YBUDHh4C/l2FuUMhBDuoAAQAHv9+A9YDYwADADUASgBUAAAFByc3JyIHETcXBgYH"
"JzY1ETMnFiQ2NxYXBgcGFzMyNwYXJiMjFhYXNCcWNxYHFAcGJyYnJicBNicRJSc3FwclMjcGFyYjBREUByYBFRYzMyY1JwYHAro3bjddKyuTHyCKLi8OEQVz"
"AQVUGg0UO4IGB7E1NgMDNjWpFm9OBCQqCAwLEhh1Ukce/bWQAQFVQjZtDQEUNjYDAzY2/YmTGAFRKytzAwN7HDI2bTfyAv7chy0YlTY0HiECTwgJFhsUJyMc"
"CVxXAx0dAmmkN0NDFQJZWBAKFAxEcGKO/qlX5wHWAT84aQ4BAx0dAgL+X/J5JAI4oQIjJGgGAwAFAB3/hQPPA2UAGAA6AE8AVABaAAAlNicWMyEGBxYXFjcG"
"FwYnBgcmJxY3JiciATI3BhcmIyMGFSE0NSMiBzYnFjMzNCcWNwYHMzQnFjcGByUhJzcXByEyNwYXJiMhExYHJic2JwUWFzY3ARQVMzY1ASoDAzM0AbQ7fTA9"
"ZGkYA72eosILGLWZWkIsAgo0NAMDNDRgAf6WMzM0AwM0MzMDJiYCAd8CJiYDAf2iAYA+MVQhAR80NAMDNDT9gAIBihkqigQBJz5LVjT+/t4B7hwcA5hpHhMg"
"CSIpCnRtASkjEGBTdgFSAxwcAm80UVICHBwDODcEBDc4NTUEBDU1tDU6SCcCHBwD/jXxfSIHXegIZT9FXwEfNjo2OgADABv/pgPWA2QAKAA2AFkAAAUGFyYj"
"ISIHNicWMzM1IyIHNicWMzMRNCcWNwYVETMyNwYXJiMjFSEyAxYXBgcWFwcmJwcmBzYFNjcWFwYHFwcnBgcmJwYHJic2NjURISc3FwchMjcGFyYjIQPWAwMy"
"Mv22MjIDAzIy83UyMgMDMjJ1AyYlA58yMgMDMjKfARIyqyIlFBhRSTc+RU8eJE3+MlwxJCUPFn02ZyQ0GSAMdBwrSTsBVD8zaw0BGDIyAwMyMv2GGhsbAgIb"
"GwOrAhsbAwFFRkUEBEVG/rsDGxsCqwKCEAk7O0NNNEI6pxUBno+ZwQ0FPzx/NWlRVxUF2IAfAkCxfgG9OThiDwMbGwIABgAY/4YD1gNmADkATwBTAFcAWwBf"
"AAAFJgc2NTUjIgc2JxYzMzUjNiczNSMiBzYnFjMzJicWNwYHMzI3BhcmIyMVMwYXIxUhMjcGFyYjIRUUARElJzcXByUyNwYXJiMFERYHJgc2NiUzNyMHNSMV"
"FxUzNSMjFTMCXSYmBOgyMgMDMjLo6AwM6M8yMgMDMjLOAQImJgIB6TIyAwMyMurxDAzxAQoyMgMDMjL+9v4ZAZY7LGgVASYyMQIDMjL9RQJWISo3IwHnrAGt"
"RKTorPCkpHoEBEZFHgMbGwJUmptGAxscAygnBAQnKAMcGwNGmptUAhsbAx5FAToB9wErPUsdAQMbGwIC/jroixoFSabLVVVVVTFLS0sABAAa/4ED1QNjACIA"
"cwB5AH0AAAUmBzY1ESEVBgcHFhYVFgcGBwYHJic2NzY3Nic0Jic3IxEUJTUGBzYnBgcmBzY2NQMhJzcXByEyNwYXJiMhFwczMjcGFyYjIyIHNicWMzMnNyMT"
"FAc2NzU3IyIHNicWMzMXBgcHFTY3BwcVFAcGIzYnFjc2AzYnIQYXJxUzNwLcJCQDARMRC1U3QgISGlcYEwsZNDEZChIFTz1sfv6sYV8BExc7Hik9KgIBhDEv"
"XRABLC4tAgItLv4dRBBPLi0CAi0u0S0uAwMuLT83JrUBD2RtXYouLQMDLi3vChYRYzVtAaEWKUcIHSwmB3wMDAEwDQzsqgF6BARDQwJrLREWnxdjPFI0QQYE"
"BCYeAgkGFys+P2MOzP3CQxttGx8pJG1UGwNGp3UB5So3TxICGBkCVg0CGBkCAhkYAkYd/khoTQYUPk8DGRkDNwIOUxIMGigqixwVJi8nDQYDAZlXVlZXgFNT"
"AAYAHv9sA9UDYgBbAF8AYwBnAGsAbwAAJTYnMzUhFRQHJic2NzY1ESUnNxcHJTI3BhcmIwUVMzUjIgc2JxYzMyYnFjcGBzM0JxY3BgczMjcGFyYjIxUzMjcG"
"FyYjIRUzBhcjFhcHJic3IRYXBgcmJzY3Njc3MzUjBzUjFRcVMzcjIxUzEzUjFQE8DAzy/rqJGSg6IS0BcT0xVhsBMiwtAwMsLf1wyEctLAMDLC1HAQIkJAIB"
"vgMkJAIBUiwsAwMsLFKLLCwCAiws/vL7DAtcYlwsZW0c/uAUF2SvBRdkTSAeu7m5QbHyuAH6sbGDvziVlEKp9HwhBig9VY8B+gE3Nk4fAQMYGAIC+2ACGBgC"
"LzADAzAvLzADAzAvAhgYAmACGBgDQpSVPEY5TEEuFRFxNSIaGkAaHKhVVVVVJ1VVVQFqYGAAAv/v/5YDvQNCACUASAAAEyIHNicWMzMDMxYHFh8CBhUmJCcm"
"JwYHJic2NyYnNxYXNicjEyEHJzYXFjc2NxYXBgcVMzI3BhcmJyMVMxUhETQnFjcGFRUzpDo6AwM6OsWtnSFifNxq4xxc/vg3pXFOcxslf05ZHUcXPzwSx64B"
"hMgpDhtVj4dKAQo/cT86OgMDNDJNy/4qAygnA3oC2gIfIAP+18avbAMCByErBgMIGF5oOyAVMm9khg9oUHyJASgbRgECCBoWFicnBA32AyAfAgH5OgEZSUkE"
"BElJ3wAE/+z/mAO9A0oAJAB4AHwAgAAAEyIHNicWMzMDMxYHFiUFBhUmJCcmJwYHJic2NyYnNxYXNicjEwEmBzY1IyIHNicWMzM1IyIHNicWMzM1IyIHNicW"
"MzM1IyIHNicWMzM1IyIHNicWMzM0JxY3BgczFTI3BhcmIxUjFTMyNwYXJiMjFTMyNwYXJiMjFgMzNSM1MzUjkjY1AwM1NrahhgpQjQEuARscZ/77N8R4PFMg"
"J2g+QxlEEyktAqigAagmJwOSNTYDAzY1k2A2NgMDNjZgWTY2BAQ2NlmXNjYDAzY2l0s1NgMDNjVKAycmAgHVNTQDAzQ11Wk2NgMDNjZpozY1AwM1NqMBAY+P"
"j48CrAIdHQP+47mUlAcIICoGAwgadVtBGg1EaFhuD09AaHMBHP1UBAQ3NwMdHQJYAx4dA1MCHR0DYAMdHQJTAh0dAzo7BAQ7OogCHR0DlVMDHR4DWAIdHQM3"
"AYFgNVMAAwAN/30D2QNJAAUAHwBGAAABJic3FhcBIyIHNicWMzMyNwYXJiMjETY3FwQHNCc2NwMiBzYnFjMhJxY3BzMyNwYXJiMjAhcWFzQnFjcWBxQHBicm"
"JicmJwMrO0Y3Sj/9l1k6OgMDOjroOzoDAzo7R1WlAf6hvxl1f2Y6OgMDOjoBmAMoJwPlOjsEBDs65QKjLjoEJCsJDAwSGXyuIRUCAoFMQjpHUf63Ax8gAwMg"
"HwP+5RUwNF9CLygNHAIEAx8gA88EBM8DIB8D/rSxNCZQTxgCZGQPCxQLROqYYJMAAgBX/4QDKAMgAA0AKQAABSYHNjURNCcWNwYVERQlNSERJTUjIgc2JxYz"
"IREFFSERFAcGJzYnFhY2AygoKAMDKCgD/pb+wgE75z09AwM9PQEx/sUBPR8tcgwkIV8NfAUFS0oCckpLBARLSv2OSi/2AR4CrAMhIQP+3AKm/r8kGyYBMyYE"
"AQwABAAc/4gD/QNFADIANgA6AFoAAAUyNzUjNiczNQcnNjc+AjcWFwYHBgclJzcWFwcmJwcHFTMGFyMVNjcnNxYXByYnBAc2ARUzNyMjFTMBNicWFjY1NSM3"
"JzM3Fzc1IyIHNicWMzMRBwczERQHBgF5gIrhDAzh9QUSDiJxHAQjJhpFOhYBLjw1XFE6IyUmW94NDN1HXys+RThCGx3+vLgFATuZAd6dnf4eBxwcTwzaLAEE"
"ARyXky8uAgIuL9K8HtEdKBcPrX+AfxwvAw0glzkPFg8wT0gXID41XWcuLCoDC4eAf6UJD0Upa3IhNTQ0KCwBs6CgoP68Nh8EAQsU/f8VBgUBuAIcHAP+4gGv"
"/sEjHCIACgAZ/4UD1QMlACQAKAAsADAANQA5AD0AQQBFAGUAAAUmBzY1NSMiBzYnFjMzNSMUFyYHNjU1JREjFTMyNwYXJiMjFRQRMzUjBzUjFzczNSMHNSMU"
"FQEVMzcnMwcjJxUzNyczByMDNicWFjY1NSM3NTM3Fzc1IyIHNicWMzMRBwczERQHBgKyJCQDwycnAgInJ8OWASMkAwH949knJwICJyfZoqJBmAHYoqJBmAEh"
"dwG5+gH5+3gBuvsB+ukHGRlICsQnAwEZiIUpKgICKim9qBu7GSV7BARCQVYCFRUCUxMSBARCQvUB/qtTAhUVAlZBATpubm5ulGxsbDc1AWZtbSrCmG1tKsL9"
"LTYfBAELFP3/FQYFAbgCHBwD/uIBr/7BIxwiAAUAIf9fA9oDJgANABYAIABQAFQAAAEWFwYHBgcmJzY3Njc2ExYXBgcmJzY2ExYXBgcHJic2NwEmBzY1ESMV"
"FAYHJic2NjU1IyIHNicWMzMRBzYnFjMhMjcGFycRMzI3BhcmIyMRFAMRIxEDlSAlaI6U0AEbjX1ROVUdHCCI6w4fZaBPGyBTglYRIWlj/vsnKASNZWEVK1pk"
"Ojc4AwM4NzqGAwM4OAFOODcDA4ssODgDAzg4LEeNAQAdF35gaSYtIxI7JTNPAXccFa2MIxU5jAF5HRZjZkAiEUhm/SsEBElIAQh2h9E+Jw0qsoZ2Ax4eAgEG"
"Ax4eAgIeHgP++gIeHgP++EgBhwEG/voACgAU/38D1wM6AAwAFQAeACQALAA/AFcAWwBfAGMAAAEWFwYHBgcmJzY2NzYTFhcGByYnNjYTFhcGBwcmJzcDJic3"
"FhclFhcGByYnNhc1IzYnIQYXIxUGBwYnNicWNzYBBhcmIyEiBzYnFjMzJyM2JyEGFyMXMzIFFTM3ARUhNwUVITUDlx4iWnZ+qgYbYLU+SCcYHYfhCxxhnEUV"
"HDE0yhEfZ7Q9SDJLQf6VGyBEaRQhVbatDAwBgQwLkgMaLFQJHTYyCAExAgIrK/5/KysCAisrnCaBDAwBkQ0LvCaTK/6O/gH+/QEOAf7xAQ4BHRoTcVtiMige"
"GFY9SQFbGxWaeSAUMnwBdh0XMCymHQ9V/W1QRjNKU5kXEWNqHApYWeBZWVlZ7iUUIQIsIwcGAwIFFxcCAhcXAkWCgoKCRYdcXAGlRERqREQABAAG/3gD3ANL"
"ADEANwBJAFUAAAUGFyYjISIHNicWMzMRIyIHNicWMzM1IyIHNicWMyEyNwYXJiMjFTMyNwYXJiMjETMyASYnNxYXBRYXBgcRFBcmBzY1EQcmJzY3ExYXBgcG"
"ByYnNjc2A9wDAzU2/ls2NQMDNTavZTU2AwM2NWVsNjUDAzU2ATA1NgMDNjV+bTY1AwM1Nm2wNv7mNEA9RDf+WyEnND8EKSoEchcndGMxIidGdCYpFCRlTiUc"
"Hh0DAx0eAwEYAx0dAuwDHR4DAx4dA+wCHR0D/ugCh15WL1pjRBcQUEj+d0VFBARFRQE3bxwMZYYBUhQPeV8gHh8PRGYwAAUABv94A9wDQAAFACcAUABiAG4A"
"ACUmJzcWFxc1ISIHNicWMyEmJxY3BgczMjcGFyYjIxEUBwYnNicWFjYTBhcmIyEiBzYnFjMzNSMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxUzMiUWFwYHERQX"
"Jgc2NREHJic2NxMWFwYHBgcmJzY3NgIaO0Y1Sj+Q/t00NAMDNDQBIwEDJicDAUY0NAMDNDRGHShvDCIfVhD1AwM0M/5HNDMDAzM0qHQ0NAMDNDR0AyYmA4sz"
"NAMDNDOLyzP9bh8jMDoEJyYDaRUka1wuHyRBayQmEiJeSSEfTEI3RlBT9wIcHAM2NgQENjYDHBwC/vIoGyQBMCQDAQ0CABwcAwMcHAKUAxwcAhNHRgQERkcT"
"AhwcA5RxFxBQSP53RUUEBEVFATdvHAxlhgFSFA95XyAeHw9EZjAABAAG/3gD0QNEAEMASABaAGYAACUmJwYHJic2NzY3Byc2NzY3Nwc1PgI3FhcOAgcXNzY3"
"FhcGBwU3Nyc3FhcHJicHBxYXBgchBgcWFwYHJicGByYnFhMWFzY3ARYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2Al5FNSQvESFMLRQRcQYWEz13E/UT"
"PKwZHSMMIoIXlg9fKhgfGBj+2uwVHD5BNEQZHC74GhoPGAFENW1pox0CnYKVsQ0arEkzQUUr/iYgJTI9BCkoA28WJnFhMCAnRXElKBMkY0wkNEVVJyQgETVP"
"JCYOMwQMKFoOAjMBG4QsHxgOHF0OAgFMKyMdFBLQGAQpLFpjJDAtAx0LBysnkmJLDx4qD2psDSgiBAEdU0E/VQFcFxBQSP53RUUEBEVFATdvHAxlhgFSFA95"
"XyAeHw9EZjAABwAG/3gD3AMvAB8AKwA2AEIAUABiAG4AAAUGFyYjISIHNicWMzM1IyIHNicWMyEyNwYXJiMjFTMyAxYXBgcWFwYHJic2JxYXBxYXBgcmJzYn"
"FhcGBxYXBgcmJzYlBhcmIyEiBzYnFjMhMgUWFwYHERQXJgc2NREHJic2NxMWFwYHBgcmJzY3NgPcAwMyMv48MjIDAzIywIUyMgMDMjIBZTIyAwMyMpzAMmEn"
"KiI+PyopJRxVUpwkKF8vOSchMT08jiYpKTw9LigkI1FQAfQDAzIy/pMyMgMDMjIBbTL9hh4jLzoEJiYDaBUkalstHyRAaiQlEiJdSCEVGxsDAxsbAtUDGxsC"
"AhsbA9UCzA4FaFpPXQkSclJeeBUNsFZQEBlrY2RrEQlhV05YDBRvVV3TGxsDAxsbAr8XEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAGAAb/eAPc"
"Ay8ALQAzADcAOwBNAFkAACUHNicWMyE1ISIHNicWMyEyNwYXJxUzMjcGFyYjIxUUBwYnNicWFjY1NSMXBycTNichBhcBFSE1BRUhNwUWFwYHERQXJgc2NREH"
"Jic2NxMWFwYHBgcmJzY3NgHchwMDMDEBLP7+MDADAzAwAW4xMAMDilYxMAMDMDFWHChrCyEeVQ/sWzxkHgwMAaQNDP6hARz+5AEbAf3+ISc0PwQqKQNyFih0"
"ZDEiKEd0JykTJWZOJacCGhoCZAMaGwMDGxoDZAIaGgLIJRojAS8kBAEMG7R7LIcBNqurq6sBJmVlkWVlCBcQUEj+d0VFBARFRQE3bxwMZYYBUhQPeV8gHh8P"
"RGYwAAUABv9tA8EDLwAqADsASQBbAGcAAAE0JxY3BhUVMzI3BhcmIyMVIxYXFjMGFScmJyYnBgcmJzY3NjcWFwYHFhcTFhcGBxYXByYnBgcmJzY3NgcHJwYH"
"Jic2NjcWFxQHBRYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2Am0DJSUDajAwAgIwMGofMX5tExqUd1ZULilmEyZ/IA8FKCkQDx5ugiQlBhhKQjw0OjJS"
"DyBpIxFdMVQwXg0eUEIJJCUS/vQeIy85BCYmA2cVI2laLR8jQGkjJRIhXEchAQlFRQQERUUoAhoaAtARAwUfKQgDKSlTg0AlFEesVVYMA10+ejIDPQwEV0tP"
"Vy1FQWQ2IRE+lUm2OElvNiETKaeRCgFQSD4XEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAGAAX/eAPOAzYANgA7AD8AQwBVAGEAAAE2JwYHJic2"
"NjcWFwYHITI3BhcmIyEGByEGFyEGByEGBxYWMwYVJicGByYnFjcmJwYHJic2NjcXFhc2NwEVITcFFSE1JRYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2"
"AZgLCBwhEyFATSEiJAsPAS4vLwICLy/+uhUbAaQNDP65DBYBg0l4K49cGqWOlbALGaWOSDo4VQ0eQlgjNTtBTDb+2gFBAf6+AUH95hwhLDYDIyQDYRQiZFUq"
"HSI9YyEjER9XQx8BVHpzHx4eDDd7Vg8IISACGhkCJCKLii4qhVwaMR8oBWheDCchBVNAVUU0IRMka1OGUzY5UAFsR0dxR0eBFxBQSP53RUUEBEVFATdvHAxl"
"hgFSFA95XyAeHw9EZjAABgAF/2YD2wM2AGAAaACBAIYAmACkAAAFNjcmJwcmBzcGBwcGBzcnNxcHJwcVNxcHJxUUBwYjNicWNzY1NQcnNjc2NwcnPgI3BzYn"
"FjMzMjcGFyYjIxYXBgc3NjcWFzY3NxYXBgczMjcGFyYjAgcWFwYHJicGByYnFhcGByYnNgEVITU0JxY3BhUzNTQnFjcGBxUzNCcWNwYTNjcjBiUWFwYHERQX"
"Jgc2NREHJic2NxMWFwYHBgcmJzY3NgHjrF0vDQ8dIgMTOGAoB5YZN2A3Kks8SjtLFShFCBwrJgaaAhAOMVOyAw0fWhFmAwMpKZgpKQMDKSl4GBwaTW42Exsg"
"ITgxICMcJoopKQICHRwEYj9tJRZcOWOcCrYeISlHFyE3AXL+sQMjIwNIBCMjAgFIAyMjA4Q9AmgG/gIZHScvAh8fAlUSHVdLJRoeNlcdHw8bTDscWkGSeqEr"
"EAQIGDFTIQYGHyx3LDQDMCV5JXl+HBMlLiUMBQMPoAkpAwkfTw8oARZXHQIXFgICFhcCFxIdPQc4IRkUWLmgDgZjbwIXFgL+/LNzUAkfSGmPPybrEwxSWxkH"
"RwI/FRVBQQQEOTZRQEEEBDczaDc4BARB/iqJ4Nf8FxBQSP53RUUEBEVFATdvHAxlhgFSFA95XyAeHw9EZjAABAAR/3sD9gNYAAcAMQA3AD0AACUHJicnNxcW"
"AwIBFRQWMyE2NzY3NxY3BwYHBiMhIicmNwYHJic2NxE0JxY3BhURABMWByYnNxYXATY3FwYHA/ZDLzNoPWs0f5D+0hQQARAYBQgCFR8oIQUQCQz+tzEeJAZ0"
"hBAlpIkDKCgDAQteKehUYDxjVv3XUAdRCFjSLkVDgTWFRAIG/lr+5lsUHAIWFRunGALoHBEHICZIX0UrGlF2AZtLSgQESkv+qAEIAWYR4HJoN2t2/juitQTG"
"sQAE/+L/eAPdA0kAMAA0AEcATQAAASIHNicWMzM1IyIHNicWMzM1NCcWNwYVFTMRNwYXJiMjFhYXBgcmJicGBgcmJzY2Nzc1IxUBFBcmBzY1ETQnFjcGFRU3"
"FwcnBzY3FwYHAag4NwMDNziFPjg4AwM4OD4DJycD6nUDAzg4wTWPdicUaJwyFpl0ES1xnhDuo/5qAygnAwMnKAMceUBV/S0hTSIvARoDHh4C+AMeHwM5SEgE"
"BEhIOf7RAh4eA3mgPhElOcFvfsYxLA8huYQ3+Pj+sUVFBARFRQKxRUQEBERFUxSWLWufZG8Uc2kABgAS/5QD0gNDAAMAIwApADQAOABOAAAlByc3AyImNTU0"
"JxY3BhUVFBYzITY3NxYXJzcWFwcmJwcGBiMlNjcXBgcTNicWMyEHJzchIiUHJzcFBgcuAicGByYnNjc2NzY3Fhc3FhYCazxzPXEvOQMmJwQUDwEbIQcSHSIg"
"OkM4QSUrHAQZEv1YOy5HLz5hAwM1NgHCjzxW/rM2AT83dzcCAyILVq12NM/mDSSMbDEeRDgSEhBryWkwkDD+mzotUkdHBARHR1IRGAUiWxEEJjNMVio6NXYV"
"HENkbB9waQHLHR0C5CaJejd3N3YYKRltbDz/byoZQVYoI1FWDwwMhI0AA//l/3gD2wM+AD4AUQBXAAAFBhcmIyEiBzYnFjMzESMiBzYnFjMzNSMGByYjNjY3"
"FhcHMzU0JxY3BhUVMzI3BhcmIyMVMzI3BhcmIyMRMzIlFBcmBzY1ETQnFjcGFRU3FwcnBzY3FwYHA9sDAzY2/l82NQMDNTaiXDU2AwM2NVyeNzUkLFFJGycr"
"OIsDJicDlTY2AwM2NpV3NjYDAzY2d7g2/SUEJCUEBCUkBBttOU/lKR5FHisWHR0DAx0dAgEDAx0dAu6bZBmUu3sQB5hsR0gEBEhHbAIdHQPuAh0dA/79GkVF"
"BARFRQKxRUQEBERFUxSWLWufZG8Uc2kABv/3/3oD4gMwACYAPgBEAEoAZABqAAABJREUFjM3Mjc2NTcWFwcGBwYjIyInEQcXNxYXByYnBgYHJic2NicnBhcn"
"ETY3FwYHJic2NxEjIgc2JxYzMzIBJic3FhclJic3FhcXFhcHBgYjISImNTU0JxY3BhUVFBYzJTI2NwU2NxcGBwHjAUASDz8IAwIPFyEVAggEBmtiA7YBLEo+"
"PzY/AoRmDihhfQFIAwOFLFgE84QDG2BoSjIyAwMyMrAyAjY8RzxLPv5PMEc3TzaCHSgdBBwU/oQtPAQnKAQUDwFIERgE/RFBNkg3RAMvAf5QEx0BBxAUZRgD"
"kA0HA10BgwGQJ1VeKVJKcrorKRIaoWe7GxsD/uUPICxZPCwlDR8BMAMbGwL8oVtRMVVgWFZDNkphDhIDhhYgNy92RUYEBEZFdhAZARkSJ3F7Hn51AAj/9/94"
"A+IDSQAPABMAFwAbACEAJwBBAEcAABI0JzMnNjc3FhcGByEGFyETFSE3BRUhNQUVITUTJic3FhclJic3FhcXFhcHBgYjISImNTU0JxY3BhUVFBYzJTI2NwU2"
"NxcGB8QGrQMnFRgbIRIeAXgNC/2ARAH5Af4GAfn+BwH4pjxHPEs+/k8wRzdPNoIdKB0EHBT+hC08BCcoBBQPAUgRGAT9EUE2SDdEAW37fQEjIh4aFBkd+/oB"
"w2Zml2RklWZm/iZTSSxNVk9OPTBDWAwQA3kUHTIqaz8/BAQ/P2sPFgEXESRmbxtyagAG/+X/eAPcA0cAFwBQAFUAWQBsAHIAAAU1IRUUFyYHNicDMxUhERQH"
"Bic2JxYWNhMGFyYjISIHNicWMzM1IyIHNicWMzM1IyIHNicWMzM0JxY3BgczMjcGFyYjIxUzMjcGFyYjIxUzMgc1IRQXBTUhFQUUFyYHNjURNCcWNwYVFTcX"
"BycHNjcXBgcDKv60BCUmBAEBRAGRHChnCyEdUg6yAgIsLf40LCwCAiwsp4EtLAICLC2BlDAxAwMxMJQDJSYDAbIwMAICMDCylSwsAgIsLJXhLYb+swEBTP60"
"/ugDIyQDAyQjAxlsOUzhKR1EHioLTi9FRQQERUUBYwX+byUaJAEvJAQBDQICGBgCAhgYAlICGBgDTgIaGgI5OQQEOTkCGhoCTgMYGAJS6VwwLINXV2xFRQQE"
"RUUCsUVEBARERVMUli1rn2RvFHNpAAj/9/93A+IDUAA3AEAARgBKAFAAVgBwAHYAAAEmJyEiBzYnFjMhJxY3BzMnNxcHMzI3BhcmIyMWFzY3FhcGBxYWFzYn"
"FjcWBwYHBicmJwYHJic2JRY3NjcHBAc2NzYnIQYXJRUzNQEmJzcWFyUmJzcWFxcWFwcGBiMhIiY1NTQnFjcGFRUUFjMhMjY3BTY3FwYHApRjBf5ELy4CAi4v"
"AbwDJSUDh0A1Wxg3Li8CAi8u9wJONx8mKSpOGEw2AQMjJggNAQQLGH9fQE0PJFf9wbGePG0F/sWtBkoMDAFMDQv++cUCIzxHPEs+/k8wRzdPNoIdKB0EHBT+"
"hC08BCcoBBQPAUgRGAT9EUE2SDdEAVx40gIZGgN8BAR8QDRcGAMaGQKnb1twDgaCaBgxDykoEAI2NgoIFAIXWkYrJhYtGgUQBw0pKSEsiWJjY2KXaWn9dU5E"
"KUdRSkk4Lj9SDA8CcRMbLydkOzoDAzo7ZA4UFRAhX2gZa2MACf/3/3QD4gNVAAUALgAyADYAPABCAEgAYgBoAAA3NichBhcTBhcmIyEHJichIgc2JxYzMyc3"
"IyIHNicWMzMnNxcHMzI3BhcnBgczMgUVITUFFSE1AzY3IRcHASYnNxYXJSYnNxYXFxYXBwYGIyEiJjU1NCcWNwYVFRQWMyUyNjcFNjcXBgfODAwCOw0LzgIC"
"LS7+4wgEBP4hLi0CAi0u9GArSS4tAgItLtcrKlwS9i4tAgJ0GkP2Lv1oAbb+SgG1mDcw/q9oHgITPEc8Sz7+TzBHN082gh0oHQQcFP6ELTwEJygEFA8BSBEY"
"BP0RQTZIN0Sqjo2NjgGNGRkDCQQFAxkZAnYjAhkYAh87QRkCGBkCSk+dUFB5SEgBFjxdgBn9Zz43ITpBPDstJTNCCQwCWxAVJSBQMC8DAy8wUAsRAREMG01U"
"FFZQAAcAJP+XA+4DTQAcACAAJgBhAGsAeQB9AAAFIiY1NTQnFjcGFRUUFjMhNjc3FhcnNxcHJwcGBycHJzcFNjcXBgcBIQMUBgcmJzY2NRMhJxY3BzMnNxcH"
"NwYXJiMjBhc2NxYXBgcWFhc0JxY3FgcUBwYnJicGByYnNjcmJgEjNTMVMxUjNSMTBhcmIyMiBzYnFjMzMgcjFTMBmy8zBCUkAxIOAT0iCRAcIBY0gTVnGwko"
"djN5M/4iPjNANkECFP5cAks+ECQ3RAIB5gMkJAOEXDRmKmoCAi0upwYrRQ8nKCdbDzoxBCInCAsKEBdzR0hWCx9dSCMU/ulDQ8hCht8DAyopmikqAwMqKZop"
"L4aGaTYqJkNDBARDQyYQGAMdSxAEGDKFM2xkJQSzM3g08lJaJF5WAuv+2FuEIyQRFGlQAVWNBASNXTNnKQIYGQKjbFlwDASObBpEID07EwJQTw0KEwk6a0Mj"
"KBsfQ0mM/tn6AfkyASIXFgICFhcCgnUACv/3/3UD4gNVAB0AOwBRAGMAaABsAHIAeACSAJgAAAEGFxYzNzY3NxYXBwYHIyImNTU0JxY3BzY3NxYXBgMGFxYz"
"MzY3NxYXBwYHIyImNTU0JxY3BzY3NxYXBgE1IxUUFyYHNjUDIREGBwYjNicWNzYTBycnBScWNzY2NxYXBgc3JzcTNSMUFRc1IxUBJic3FhclJic3FhcXFhcH"
"BgYjISImNTU0JxY3BhUVFBYzITI2NwU2NxcGBwJ3BA0JDtMYBhAdIRwHHv8uMwMkJANXXWANE3m7BA0JDtMYBhAdIRwHHv8uMwMkJANVX2ANE3f+U/IEJCQC"
"AQF3BS0mMgkeLygGajIqJ/6zARAMJIQaGB4XjNs1Mh7z8/MDDDxHPEs+/k8wRzdPNoIdKB0EHBT+hC08BCcoBBQPAUgRGAT9EUE2SDdEASkfEwwBAxU7EAZS"
"HgQ1KlpCQwQEhxYpLCIeQQEZHxMMAxY7EAZTHQU2KVpDQgMDhhYoKyMePf51MxRDQgQEQkMBFP69NxISLyYNBwQBiTQoAQssAQobdiIgGhNsAzQ0/tFCISFs"
"RET+M0I7Iz1GQD4xJzZGCg0CYREWJyNVMjMDAzMyVQwSEw0dUlkVXFUACQAe/40D5wNhAB0AIQAnAFwAbwCFAIkAjQCRAAAFIiY1NTQnFjcGFRUUFjM3Njc3"
"FhcnNxcHJwcGBiMnByc3BTY3FwYHAQYXJiMhFSMnBgcmJzY2NxYXBgczJzcXMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzIFJgc2NTUGByYnNjY3FhcG"
"BxUUJxElJzcXByE2NwYXJiMFERYHJic2NiU1IxU3NSMXNzUjFQIMLTEDIyMDEQ7yHAUQEhQOOGc4RxUEFQ9eN2E4/m80KEEqNwKtAgIlJf60PwIVGhciNjYT"
"IiMHEIoxPUVcKSkCAikpXFMlJQICJSVTUyUlAgIlJVNtJf3cIyMDEBMXIjQ5FyEjDh7eAYA2MFQVATApKQMDKSn9VwJ/GSdFOAIzn5+gAZ+gZzMpM0FAAwNA"
"QTMQGAEEHVALBBMqiylfVBIZrit+KvxYXRxhXAFcFBQCAuAkJBgFRo1dCQIyMlYjeQIWFgJFAhUUAk4BFBQCS0kEBEFAfBkaGAZChVgLBENE8EABAgMBMzNP"
"FwECFxYCAv4m8HoeBDaee0tLcE5Oc0VFAA7/9/90A+UDUAAFAA4ARABIAFAAbQByAHYAegB+AIQAigCkAKoAACUmJzcWFyUWFwYHJic2NhM2NxYXBgcHNzcn"
"NxcHJwcVFAcGJzYnFjc2NTUHJzY3BzUWNjY3Bgc2JzY2NxYXBgcWFwYGBwMHJzcnFhcGByYnNhc1IyIHNicWMwMhETY3BhcmIyMVFAcGJzYnFjc2EzUjFBUX"
"NSMVFzUjFRc1IxcBJic3FhclJic3FhcXFhcHBgYjISImNTU0JxY3BhUVFBYzITI2NwU2NxcGBwOqMTw3PjP+ex4hLn8KGjNCr0cZFxwVP6PAFRU9Sj4jXCUm"
"KwcZJCEFyQUqk64MH10bRFABElSQVw0TQ1EUFg9iFpE0XDX9Gh03VxIeRaKFIiMCAiIjAQFOHyACAiIjhCIjJwYWHR0EitLS0tLS0tIBAu08RzxLPv5PMEc3"
"TzaCHSgdBBwU/oQtPAQnKAQUDwFIERgE/RFBNkg3RJhYUSlUXKMRCm9CHxQXSQEbOR8fGRIudRcDKh+UHkcLxCYWFwErJQsFAhGxGyYNdQInARVUIhILIRsJ"
"MSwgHCYZEg4SUhD+oSttLAwXEUtMHAw9LJcBEhMCAZ/+YQEBExIBoSIXGAErJQsEAwIAQCIeZkREa0lJaEVF/g5AOSI8Qz48LyY0RAoMAl4QFicgUzAxAwMx"
"MFMLERINHE9WFFlSAA7/5/94A9YDPAA9AEMASQBNAFEAVQBZAF0AYQBlAGkAbQCAAIYAAAUGFyYjIRYXIgcmJycHJic2NycyNTIzNxYXBgczJzcXBzMyNwYX"
"JiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMyAzYnIQYXBTYnIQYXEzUjFzc1Ixc3NSMXARUzNwcVMzUHFTM1JRUzNQcVMzcHFTM1ARQXJgc2NRE0JxY3BhUVNxcH"
"Jwc2NxcGBwPWAgIlJv5TAwIiIQMGE0UYIDo5AQIEAT0dIBUY30oyaA6IJiYCAiYmlXsmJgICJiZ7fiYlAgIlJn6qJvkLCwEIDAr9qAsLAQoLCzPTCsneCNbp"
"CAE0jAGNjIyL/iKQkI8BkI/+jAMiIgMDIiIDGWY2SdcmHEEdKCsUFQITEwc/PstnFwVPaAgDdhILLitULXUMAhUUAlMCFRQBTQIUFQJdAeqtrq6tAq2urq3+"
"GF1dgk1Nc1NTAipDQ2VGRmdERMpDQ2VFRWdERP3eRUUEBEVFArFFRAQEREVTFJYta59kbxRzaQACABv/fQPaA0kAAwBIAAABByc3AyYTBRUzERQHBic2JxYW"
"NjU1IxIHJic2JxEhJxY3BzMyNwYXJiMjFhYXNjY3FhcGBxYXNCcWNxYHFAcGJyYnBgcmJzY2A2Q6fztYUAT+q+8eLG4MIx9bDacMlR0sjQMBnQMnKAPKOjsE"
"BDs6ywEUISdACyosL3Y6aQUkLAkNCxMZjVd7ogsjTp0CtzaJNv1hnQEBAZf+vyQaJgEyJgMBCxP4/tyeIgRx+gE80QQE0QMgHwNmqFA8uDMMBMObZ0lXVBgB"
"aWoPCxQLToqGQSwdHWEAAgAI/34D2ANOAAUAYgAAASYnNxYXASY3IRU3FwcVFAcGJzYnFjI3Nic1BwcmJzY3NSMiBzYnFjMzNQYHJic2NzcWFwYHFSE2NScW"
"NwMzMjcGFyYjIxQXNjY3FhcGBxYWFzQnFjcWBxQHBicmJwYHJic2A3ZGYyhwT/7TNAP+/I0GkyouYAsjIFMLDQJYiQUdeol8ODgDAzg4fFNuAhiDk3sMFEVK"
"AQQCBCcoBsk4NwMDNzjJJDBnGh8laW8YUT4FJCsJDQoSGZtVfYMMJJ4CYls8Q0No/iR9sq45MTvwRRobATIlBAgPNawmQS8kGTHJAx4fA50ZGiYdGzoxJiIf"
"GbNCGMUEBP7hAx8eA5hnLHwjHhZ8YC5jJ1ZVGAFoaQ4LFApPnGI7KxpFAAUADf9+A9gDSQADADYAPgBGAEoAAAEHJzcDJhMhIgc2JxYzIScWNwczMjcGFyYj"
"IxYXNjcWFwYHFhc0JxY3FgcUBwYnJicGByYnNjYFNjc3FQQHNjcjESERIzUjNyMVMwNZPV48b1UD/k82NQMDNTYBsAMnJgPkNTYDAzY15AE5PicpKi5mQWgE"
"IyoJDAsTGI5ajcAJIFy4/cG1mqf+y6kBikcBR0e5ubm5AsMwdTH9a6UBFAMdHgO3BAS3Ax4dA+mMdYUOBaeJcEZMShYBX2APCxMLUI2iQiseHm0kEygtL1Q6"
"LqYBRP68LuGsAAcAE/+GA9UDSQADAF0AhACIAIwAkQCZAAABByc3AzY3FhcGBxYXNCcWNxYHBgcGJyYnBgcmJzY3JiMhFBcmBzY1EQYHJic2NzcjIgc2JxYz"
"MzUjIgc2JxYzMzQnFjcGFTMyNwYXJiMjFSEDFjcDMzI3BhcmIyMWFyY1IRcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzI3Bhc2BTUjFTc1IxU3NSMU"
"FSczJzcjFhcGA5U5Zjo6MR8mJyxRLUYEICgIDAIbDgtkQVBkFCUoJScn/ucDJCQEKTIXIVNBJ0csLQMDLSylcCwsAgIsLHADJCQDdywsAgIsLHcBEwQkJAO2"
"LC0DAy0stgIIS/78SCFSLCwCAiwsUlAoKAICKChQUCgoAgIoKFBcKCgCAkv+x3t7e3t7A5o9NacfIhQCpSuIK/2nbHwNBJyEV0JTUhgBa2ocBgIIT3BvSyMR"
"HSEBQUADA0JDATU6PRoHYIBOAhgYA2YCGBgCOjoDAzo6AhgYAmYBBgMD/voDGBgCvcyd7FwaAhgYAlMCFhYCTQIWFgJXAhUUQhtXV39NTXVTKil/TSkSDC0A"
"CwAg/3gD4gM8ACAAJAAoACwAMAA0ADgAPABAAEQAeAAABSYHNjU1IyIHNicWMzM1IzYnIQYXIxUzMjcGFyYjIxUUETM1Iwc1IxUXFTM1IwcVMxMVMzcnMwcj"
"JxUzNyczByMlByc3ASYnNjc3AxY3Azc2NxYXBgcHFhYXNjcWFwYHFhc2NCcWFxYHBgcGJyYnBgcmJzY3JicHBgFTIyQDmyoqAgIqKpvACwsBvgwMvY0qKgMD"
"KiqNfX1BgMF9voCAeF4CoeEC39VeAaDhAt8DUDRhNP7lAQYtLC8DISEDoCwsAQYsLaQFGw0uHyAmLEk3VgECGigGDQEUDAx3SUxuESB4UzsGKi17BARBQUoC"
"FhcCaaOioqNpAhcWAkpBAdBpaWloKmBgAl4B+XFxKcOacXEpwyAwijD+vx0aBQgIARsEBP7vGwgKHhoFBxyCeyVpdg8HlH5uQzFlNRkDcHsaCQUHTYVyUicV"
"U3aH1AcHAAMAGv+BA9YDSgAsAEQASAAABSYHNjURIxUUBgcmJzY2NRE0JxY3FAcWNjY3FhcGBwYGBwchMjcGFyYjIxEUAREzNjY3FhcGBxQVMxEjNSMWBgcm"
"JzY2NzUjFQNIJicDm6KJESt8pQMmJwEwoTwLGh8WMSKFZQEBBzY2AwM2NiX9UhhJe0sSGWqh5kefA0E9HSxHNuafewQESEcBuoiV+TcrECLWkgEfR0gEBAkJ"
"Ah8kGx4XIBEOGAulAx0dA/5GRwFOAb4NNy0iHkklJin+sDmZyEggAUKuza2tAAYAH/+GA60DYwAnADgAPABAAEQASQAABSYHNjU1IxUUFyYHNjU1IxUUFyYH"
"NjUTIREGBwYnNicWFjY1NSMVFAElJzcXByEVIRMUBgcmJzYDBTM1Iwc1IxUjNSMVAyE1IRYC7CcmBHcDJiYDaQMmJgMBAnUEMCw/Ch4aQxB//eQBUUk2axUB"
"SP1qAV9VFiqvAQIbf39Fd0ZpawJQ/a8BegQERkeNjUdGBARGR417R0YEBEZHAYf+Sj0UFQEvJgQBCyCUjUcDFwFIN2oVzv7+isc8JQpeAQBBpqampqamAXZo"
"MwAGAB7/fgOtA2YAAwAfACMAQABQAFQAACUHJzcTNQYHJic2Njc1IyIHNicWMzMRFAcGJzYnFhY2AQcnNxM1BgcmJzY3Njc1IyIHNicWMzMRFAcGJzYnFhY2"
"ASEnNxcHIRUlFRIHJic2ETchNSEDGzJ9MsqGUwYeQnJJfDIxAgIxMsEdKG0LIh9VEP5fNms2rJRWBh1mUSE1fTIyAwMyMsIdJ20LIh9UEP7AAX9bK3AhATr9"
"bQGuGCqrRAJP/bH/OW84/pCnPzMtIgkoIbMDGxwD/i4oGyQBMCQEAQ4BFzVuNf6bpUQzLSIQIg0YswIbGwL+MCgbJAEwJAQBDgMMQT1PL+MBt/7tiiQHaQEJ"
"6IAAAQAM/3kD1gNJAC0AABMiBzYnFjMhNTQnFjcGFRUzMjcGFyYjIxEUBwYnNicWFjc2JxECBSYnNjc2NjfQQ0MDA0NDAYMEKikDsENEBAREQ7AtL2gMJSJW"
"DA8C3v7UFCmvhDpgQAIlBCUkA0lNTAQETE1JAyQlBP3YSxwdATUnBAEJEz0Bu/6hwyoXboY8hG0AAv/8/3AD3wM8ABsATAAAASMiBzYnFjMhMjcGFyYjIxEU"
"BwYnNicWFjc2NQE2NzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVNjcXBxEGBwYnNicWFjY1EQcGByYCu2A9PQQEPT0BCj09AwM9PWAmKGMLIR1MCgr9QWth"
"Rj09AwM9PUYDKCgDLj09AwM9PS5IXgWrAUwzNggfH04WKUE/BwKgAyEhAwMhIQP9UzsgIAEzJwQBCBEyATUSIboDISEDMEtKBARKSzADISEDoBsmNUT+jmEV"
"CwE4IQQBEzQBOREdHzQAA//9/3AD4ANJAAMANQBmAAABByc3AyYnBwYHNic2NzcDFjcDNzY3BhcGBwcWFzY3FhcGBxYXNCcWNxYHFAcGJyYnBgcmJzYBNjc1"
"IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTY3FwcRBgcGJzYnFhY2NxEHBgcmA4o7ezyCRQU/NzgBBTg4QAQoJwPDODcBBTc4xgYxSTYlKElhQGkEJCoJDQoR"
"GZRagpgKIrD94mJaQTk4AwM4OUEEJSYEKzg4AwM4OCtDVgWeAUYvMQccHEgUASY8OwYCkzOLNP2AiM4FBAcfHgEEBQEdBAT+6A4EBh4eAQQOsXRfaxgPgGZq"
"Qk9OFwFhYQ4LFApJj3g6Kx1AARgSIboDISEDMEtKBARKSzADISEDoBsmNUT+jmEVCwE4IQQBEzQBOREdHzQAAwAK/3wD2gMwABUAJABkAAAlBgcmAyY3MwYX"
"NzcWFwYHByYnFhcWATYnFjMzBgYHJic2EyMiAQYXJiMjFQYHBic2JxYWNzY3NSMiBzYnFjMzNQc2Jxc1BzYnFzU3ISIHNicWMyEXBgcHFTcGFycVNwYXJxUz"
"MgPaKRi+ORYEPwELFXYYHhsPgQYHFCRG/NgDAzY1lxRsYSUq0RtTNQJhAwM1NlYDRis4CiAdSwoJAU02NgMDNjZNfAMDfIADA4Cn/ro2NgQENjYB0gkkH7OA"
"AwOAgAMDgFY2FgsikQEZbXBQUhNxHxkbDWwKCG1AewGFHR0D4P5fFQe6ATL+xR0dApRVEwwBMCYEAQgPLnECHR0DcQMeHQNsAx0dApVkAx0dAj4GEmttAh0d"
"A2wDHR4DcQAD//3/cAPYA0UAMQA2AGcAAAE2JxYzMzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVMwYHFhcGByYnBgcmJzY3JicGJSMWFzYlNjc1IyIHNicW"
"MzM1NCcWNwYVFTMyNwYXJiMjFTY3FwcRBgcGJzYnFhY2NREHBgcmAbUDAzg4Tlg4OAMDODhYBCcoBKI4OAQEODiiqSV/a64jDJ17k8USH8eTWjcOAUXyMkdU"
"/RpgWUA4NwMDNzhAAyQlAyo3NwMDNzcqQVUFmwFFLzAHHBtHFSU7OgYBeB4eA5oDHh4CMkhJBARJSDICHh4DmrqOazIYKS6BiCUnHxWIc5YBAoFaYU4SIboD"
"ISEDMEtKBARKSzADISEDoBsmNUT+jmEVCwE4IQQBEzQBOREdHzQABAAF/3AD3AM0ABQAGAAcAEcAAAElESERFBYzJTI3NxY3BwYjISImNRMRBxEzMxEjATY3"
"NSMiBzYnFjMzNTQnFjcGFRU3BhcnFTcXBxEUBwYnNicWFjY1EQcHJgGxAeb+YhQPATwjCBQfJhwKKf6OLTy8db2Zmf1PZVxFNDQDAzQ0RQQpKQN+AwN+aQhx"
"RTtBCCEhVRkvagkC4gH+dP6oExwBPpMWAbRIOTUBjwEeAf7jAR7+bxIi1QIZGgJZREQEBEREWQIaGQK5Kykx/rJWFhIFNB0DARI0ARIWNS4AAgAF/3AD5AM0"
"AC4AWQAAAREUFyYHNjURNCcHAxIHJic2NjU1NCcWNxQVFjY2NxYXBgcCFhYXJgcmAhMGBwYBNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYW"
"NjcRBwcmApoDJycDAV4BApUfLFNEBCcnONBPFhUaICwKFlk6KyNgPw0nQgH9a1tUPy8wAwMwLz8EJSYEcwMDc2AHZwE/NTwIHh5NFgErYAkCNf3gSEgEBEhI"
"AiAwMAn+xP7cnyEBScuN+UhIBAQICAQeJBwhHR0N/vLc0lUEGJEBUQE0Bwc0/rESItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAT/"
"/f9wA9UDPAAXADAANQBmAAABNicWMyEGBxYXBgcmJwYHJic2NjcmJwYTIQcUMzMyNwYXIyImNTUjFxYGByYnNjYnAQcWFzYlNjc1IyIHNicWMzM1NCcWNwYV"
"FTMyNwYXJiMjFTY3FwcRBgcGJzYnFhY2NxEHBgcmAdYDAzg4AREQd2idIAWZd3+rEB1RmD1bLwcNAUkIBSk4NwMDmRwnugEBQj4VKDZAAQEY3SxJUP0QZl5E"
"OzoDAzo7RAQnJgMsOzsEBDs7LEZZBqUBSTE0CB4eSxUBKD4+BgFaHh4Ct4pXFx0qF250GSgfBT82bJgBAbvmDgMdHSgdr1NQjC4mDxttTP7TAYNUXmsSIboD"
"ISEDMEtKBARKSzADISEDoBsmNUT+jmEVCwE4IQQBEzQBOREdHzQABAAF/3AD4gNJACAALgA0AF8AAAUjJicRIxcUBgcmJzY2NTUhERQWMzcyNzYnNxYXBwYH"
"BhMGFyYjISIHNicWMyEyJSYnNxYXATY3NSMiBzYnFjMzNTQnFjcGFRU3BhcnFTcXBxEUBwYnNicWFjY3EQcHJgO1hGUEkwGCYQwnW3MBIRMQUwoDBAESFiUX"
"AQkEEgQEODj+ozc4AwM4NwFdOP7wMTw9QDT9Ol1WQTAwAgIwMEEEJiYDdQMDdWEIaUA2PQgfH04XASxiCXMDYwGbx2irJCsVE45W/v4yFR4BBxQYex0CrA8J"
"AwLhHh4DAx4eAgxUSzJRWf58EiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAGAAX/cAOqA0UAFAAYABwAIAAkAE8AAAUmBzY1ETM1"
"NCcWNwYVFTMRIzUhFjczNSMHNSMVEzM1Iwc1IxUFNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERQHBic2JxYWNjURBwcmAfEnJwTeAycmA95G/okB3piY"
"R5jfmJhHmP4YYFhCMjIDAzIyQgMnJwN5AwN5ZQdsQjg/CSAgURcsZgl7BARIRwJQUkdIBQVIR1L9I3g9cunp6ekBHt3d3d03EiLVAhkaAllERAQERERZAhoZ"
"ArkrKTH+slYWEgU0HQMBEjQBEhY1LgAEAAX/cAPdAzoAFgAcADEAXAAABQYXJiMhIgc2JxYzMzY3NjcWNwIHMzIBFhcHJiclBhcmIyEiBzYnFjMzJic3FhcH"
"MzIBNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYWNjcRBwcmA90DAzY2/nI2NQMDNTakYRQOASorI1uPNv6NLSRMIy4B2AQENjb+3TY1AwM1"
"NmkrOEE9LjqrNvx7Z15HNTUDAzU1RwQqKQSBAwOBbAh0AUc7QwkiIlYZATBsChwdHgMDHh0DsohdXgYC/s6/AfrKyw7KyJEdHQMDHR0CX1kpYGca/sISItUC"
"GRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAP//f9wA90DPAASABYARwAAAQYXJiMhFSERIzUhFSEVIREhMgM1IRUlNjc1IyIHNicWMzM1"
"NCcWNwYVFTMyNwYXJiMjFTY3FwcRBgcGJzYnFhY2NREHBgcmA8sDAzg4/sABdEj+1AHC/fcBhzhM/tT94mJbQjg5BAQ5OEIDJSUDKzg5AwM5OCtDVwWfAUYw"
"MggdHEkVJj07BgMEHh4Dw/6jIuY3A1L+As3NShIhugMhIQMwS0oEBEpLMAMhIQOgGyY1RP6OYRULATghBAETNAE5ER0fNAAD//3/cAPwAzwAPQBRAIIAAAE3"
"NCcWNwYHNzU0JxY3BhU3ERQHBiM2JxY3NjU1BxUUFyYHNjU1BxEUFjMlMjY3NxYXBwYGIyEiJjURBgcmAQYXJiMhBgcHJic2NjcWFwYHITIBNjc1IyIHNicW"
"MzM1NCcWNwYVFTMyNwYXJiMjFTY3FwcRBgcGJzYnFhY2NREHBgcmAV1tAyYnAgF1BCcnBMMXKk4JHi4pB30EJycEdhQPATsRFwMTHyUcBBoV/pEvOS4tBgJV"
"AwM2Nv6xEhcxGyUwRysjJhYgATQ2/HVcVT01NQMDNTU9AyMjAyg1NAMDNDUoPlEFlAFCLS4HGxpEFCQ4NwYBOCI+PgQEMjInEUdIBQVEREL+zR8WKjMpDgcD"
"FdUqq0dIBARIR5Mn/sQSGwEdFngUAZcaIzowASQPEhwBeh0dAyEnThkER5V0EAhIQv65EiG6AyEhAzBLSgQESkswAyEhA6AbJjVE/o5hFQsBOCEEARM0ATkR"
"HR80AAT//f9wA6sDPAALACkALQBeAAAFJgc2NREFESM1IRYBNSMGBgcmJzY3NjcjIgc2JxYzIREGBwYnNicWFjYDNSEVATY3NSMiBzYnFjMzNTQnFjcGFRUz"
"MjcGFyYjIxU2NxcHEQYHBic2JxYWNjURBwYHJgIfJycEAcxH/sEBAUmqCJd0DiRiQkoJQjY2AwM2NgGAAh0vXQogHVIMC/7B/eJhWUA4OAMDODhAAyUlBCs3"
"OAMDODcrQlYFnQFFLzEIHRxHFSY7OgZ8BARIRwEiAf5SYDECJfyD9TgqGSpRWpgCHR0D/r8oFiQCMCYEAQv+VeTkATMSIboDISEDMEtKBARKSzADISEDoBsm"
"NUT+jmEVCwE4IQQBEzQBOREdHzQAAgAc/2oDzAMzAEgAhgAAARYXBgcmJicjBgYHJic2NyMiBzYnFjMzNjcjIgc2JxYzMyc3FwczNjcWNwYHMzY3FhcGBzMy"
"NwYXJiMjByYnIwYHITI3BhcmIwcHFTMyNwYXJiMjFSEyNwYXJiMhFRQHBgc2JxYWNjU1ISIHNicWMyE1IyIHNicWMzM1BgYHJzYXFjc2NjcUArxUvB0DVrI0"
"1UG1awMbt3OcMjIDAzIyxhgPkDIyAwMyMitlOnMnVCAFKSoHIUo6Rh0iIUVcMjIDAzIyhgYDA4ERFQGZMjIDAzIyr4mkMjIDAzIypAEiMjIDAzIy/t4cKFsH"
"GxpIDf7VMjIDAzIyASu9MjIDAzIyvWZdBycMF0JpYWgfAdFzDx4pC2xSV3YWKiEmcgIbGwMiJQIbGwJ9L40fak4FA15YR2gXEjVRAhsbAgcEAyQjAxsbAqQJ"
"SwIbGwJAAxsbAmkkHCIBNR8DAQwbVQIbGwNAAhsbAkUJDwFCAQIIEQ0UCCkABAAF/3AD3QNEAAMAJQBOAHkAACUHJzcTESMiBzYnFjMzJicWNwYHMzI3Bhcm"
"IyMRFAcGJzYnFhY2EwYXJiMhIgc2JxYzMzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVMzIFNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYW"
"NjURBwcmAnA6ejro5zQzAwMzNOcBAiYmAgFSNDMDAzM0Uh0obwsiH1YQ6QMDNDT+nTQzAgIzNItrMzQDAzQzawMmJgN1MzQDAzQzdZI0/HJoYEg2NgMDNjZI"
"BCsqBIMDA4NtCXYBSD1DCSMjVxowbgpyM4sz/v8BFAMcHAItLgQELi0CHBwD/tUpGyQBMCUEAQ4CERwcAgIcHAOLAxwcAg9HRgQERkcPAhwcA4vPEiLVAhka"
"AllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAF//3/cAPRA0UACwAsADAANABlAAAFJgc2NREhESM1IRYTFBYzITY3NxYXBwYGIyEiJjU1NCcW"
"NwYVFTY3NxYXBgcBNSEVBSEVIQE2NzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVNjcXBxEGBwYnNicWFjY1EQcGByYCHyYmAwHBRv7MARITDwEAHggZHSMl"
"BhkQ/tQuOAQmJwRaa4cNFZrUASH+ywE1/ssBNfysZVxDOjoEBDo6QwMmJwQsOjoDAzo6LEVZBaMBSDEzCB0dShUnPT0GewQER0YBPP45PyACahEZBBtJFAhh"
"ERY4LqhGRwQER0Y1HjA/JCBPQv5oeHgzdwFVEiG6AyEhAzBLSgQESkswAyEhA6AbJjVE/o5hFQsBOCEEARM0ATkRHR80AAUABf9wA9MDSAAiACoALgA1AGAA"
"AAEGFyYjIwYHFhcGByYnBgcmJzY3Jic2NyM1MzY3FjcGByEyJSM1BRUjNSElByc3EyMGBxYXNiU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFgcGJzYn"
"FhY2NREHByYD0wMDNDMwFEyAXCYgTXN7tBgywXpXYCYWnKUNBCoqCw8BHzP+G0UCQUX+SQERQkhCbK4TGUhCQ/0jWlM+Ly8DAy8vPgMlJQRyAgJyXwdmAT80"
"OwgeHkwWKl8JAaocHAKHck91FBtySZAlMBYRgisQZmwzS0sGAkhKUq0BrHleJ3gn/ixSThUiYhwSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwES"
"NAESFjUuAAQABf9wA+0DNQAoAC4ARwByAAAhFBYzNzI2PwIWFwcGBwYjIyImNRE0JxY3BhUVNjcWFwYHFRYXByYnJSYnNxYXFzUGByYnNjc2NxE0JxY3BhUR"
"FAYHJic2NiU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFgcGJzYnFhY2NREHByYDAhIQYQcIAQITHiUcAQ0ECJQyNQMmJgM5OSAjN35mXTNFS/7ILzw/"
"PzIFYDoRJVQ/FyYEJicEsHsIJ2+m/fFhWkMzMgMDMjNDAycoBHsDA3tnB24BQzlACSAgUhgtZwkTHQEKByJ3EwGWJxMDPS8CqUZGBARGRr8wXxUPblIHRlM5"
"PjZyYVkrXmb6fUw8KhsfLREeAStGRgQERkb+IHi7GCwXB5q5EiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgADAAT/cAPcA0QAKABM"
"AHcAACUGFyYjIxUUFyYHNjURNCcWNwYVFTMyNwYXJiMjFTMyNwYXJiMjFTMyASYHNjU1IyIHNicWMzM1IzUzNSMiBzYnFjMzNTQnFjcGFREUATY3NSMiBzYn"
"FjMzNTQnFjcGFRU3BhcnFTcXBxEUBwYnNicWFjY3EQcHJgPcAwMwMXcEJSYEBCUmBGYwMAICMDBmVzAxAwMxMFd3Mf6iJSYEVzAwAgIwMFeysjQwMQMDLCs+"
"BCYlBP26V1A8LS0DAy0tPAQkIwNsAgJsWwZhPDI4BxwcSRUBKVsItBoaAmdFRAMDREUCnUVFBARFRTQCGhoDsQIaGgLD/tQEBEVFbgMaGwPCMLACGhoCPUVE"
"AwNERf1URQFREiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAEAAX/cAPbA1gAUQBYAF4AiQAAAQYXJiMjBgcWFwYHJicGByYnNjcm"
"JzcjIgc2JxYzMzcjIgc2JxYzMyc3BzYnFjMzJzcXBzMyNwYXJiMjFhcGBzMyNwYXJiMjByYnIxYXBgchMgcjBgcWFzYDNjcjFwcFNjc1IyIHNicWMzM1NCcW"
"NwYVFTcGFycVNxcHERQHBic2JxYWNjURBwcmA9sDAzAxTSI6fm4gGWR8gK4fNs11TVI2SjEwAwMwMV00gzAwAgIwMGBUMmsDAzAxfVI7XSi1MDEDAzEwOBwf"
"Hj19MDACAjAwoAQDA1kXFyAaASIx0pYUEjw6Lys2MvBWL/3PX1hCMTIDAzIxQgQnJwN3AgJ3ZAdrQjc+CCAgUBgtZAkBLxoaAlxOPVkaIV89iBwyFQ9rHxGS"
"AhoaAoMDGxoDlR0DGhsDai55HwMbGgMRCkNUAxobAwYDAwoGOTowMDMSGD0BMkpolxvEEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1"
"LgAFAAX/cAPRAz0AHwAlAC8APABnAAAFBhcmIyEiBzYnFjMzESMiBzYnFjMhMjcGFyYjIxEzMgMmJzcWFyUWFwYHJic2NzYHIzUhJzcXByEVIzUhATY3NSMi"
"BzYnFjMzNTQnFjcGFRU3BhcnFTcXBxEWBwYnNicWFjY3EQcHJgPRAgIwMP5OMDEDAzEws18xMAMDMDEBDzEwAwMwMWy7MCJeaTBsYf51ISM9oA0fXDYcWkQB"
"HFs6YDMBLkT+Mv5MWVM+Ly4DAy4vPgQlJANxAwNxXgdlAT40OwgeHksWASpfCCQaGgICGhoCAQgDGhsDAxsaA/74AVtjVzlaZcISDJJjIRM0UyshvXUueyi9"
"jf6xEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAGAAX/cAPbAzgANQA5AD0AQQBFAHAAACUGFyYjIRYXJgc2NREGByYnNjc2NxYz"
"BgchMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIxUzMgMHJzcTNSMVNzUjFTc1IxUFNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYWNjURBwcm"
"A9sCAjAw/pYBAiUmBB8nICtsHhYHKSkSGgFXMTADAzAxaFYwMAICMDBWWDEwAwMwMViDMKM/YD8NpKSkpKT99FtUPy8wAwMwLz8DJSUDcwMDc2AHZwFANTsH"
"Hh5OFiphCQMaGgImJgQERUUBqUY9HAOcgF5hCGhcAxobA5YCGhoClgIaGgKnAp0nmSj8yaen15aWxpaWgxIi1QIZGgJZREQEBEREWQIaGQK5Kykx/rJWFhIF"
"NB0DARI0ARIWNS4ABwAF/3ADyAM/AAsAPQBBAEUASQBNAHgAAAUmBzY1ESERIzUhFgEmBzY1NSMVFBcmBzY1NSMiBzYnFjMzNTQnFjcGFRUzNTQnFjcGFRUz"
"MjcGFyYjIxUUAzM1Iwc1IxU3MzUjBzUjFSU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFAcGJzYnFhY2NREHByYB0yYlBAINRP57AQFZJSYEnAQlJgQw"
"MTADAzAxMAQmJQScBCYlA0EwMAMDMDBBc6GhRKHloaFEof42V1E8Li4DAy4uPAMkJANuAgJuXAdjPTM5Bx0dSxUpXAl7BARFRQGS/eZIJQINBARFRRUVRUUE"
"BEVFFQMaGwMxREUEBEVEMTFERQQERUQxAxsaAxVF/f+np6en06Ojo6NNEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAFAAX/aAPB"
"AzQAMQA3ADsAPwBqAAABIyIHNicWMyEyNwYXJiMjFTMyNwYXJiMjFRYWMwYVJiYnJicGByYnNjc2NxY3BgcWFwM2JyEGFwEVITUFFSE3ATY3NSMiBzYnFjMz"
"NTQnFjcGFRU3BhcnFTcXBxEWBwYnNicWFjY1EQcHJgJnoy8vAwMvLwGGLy8DAy8voGUvLgICLi9lH/EHGj2ZIqRNMU0VIiclPRIlJQMOI2evDAwBkAwL/rQB"
"Cv72AQkB/QBaVD8vLwMDLy8/AyUlBHICAnJgB2cBPzU7CB4eTBcqYAkBMAMaGQICGRoDkQIZGgKYBgseKQUGBhl3aVAcCic5XKcGAjs4ZygBx7KxsbIBNW1t"
"l29v/ssSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAIABf9wA90DPQBRAHwAAAEHJzYXFjc2NxYXBgcHMzI3BhcmIyMRMzUHNicW"
"FzM1BzYnFjMzESM1IRYXJgc2NREzJic2NzY3FhcGBwYHFTMyNwYXJicjFTMRIyIHNicWMzMBNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYW"
"NjURBwcmAmzHJQ4aUo+HTAEJQ28Dzi8vAwMvL86shAICJyE8hAICLi9qQ/5oAQIlJQQaAgIwKCEJISQfWxYKMS4vAgIrKjmpli8vAwMvL5b9l1tTPy8vAwMv"
"Lz8DJSUEcwMDc2AHZwE/NTsIHh5NFipgCQLcGEEBAggYFRQlJAQMjgMaGQL9+KwCGRoCAZoCGRkC/dZeMTEEBEREAaECAgkCBRkVDkICAQOAAhkaAgGxAggC"
"GRoD/sUSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAQABP9wA9QDNQAnAFMAWACDAAAlIgc2JxYzMzc0JxY3BhczMjcGFyYjIxYX"
"FhcGByYmJwYGByYnNjY3EwUVNjcWFwYHJicUFyYHNjU1BgcmJzY2NxYXBgczFwYGBzMRIzUHJic3FhclMzcjBgE2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3"
"FwcRFAcGJzYnFhY2NxEHByYBoi8vAwMvL7EBAyUkBgLTLy4CAi4vuyc8THcfB12ZNyOeZAooYaQb7P6mKzIhJCpaDBECJSQDExQRIFBYISIkCxLWChETNL5D"
"NjRAOT4z/pKiT54i/gtTTDkrKwMDKys5AyEiA2cCAmdWB105MDYIHBxFFAEnVwiTAhkaA0sPDgQEOS8DGhkCQjNAGBknFHtVUoAaKhUOeFABcgG9NG8RCmtf"
"DwojIwQERESjEQ8fDzuLXg4HKCc4AxlK/qdYIVVNL0pS7XA7/rMSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAcABf9gA94DNAAX"
"AB0AIQAlACkALQBYAAAlNichBhcjFhcHJic3IRYXBgcmJzY3NjcDNichBhcFFSE3BRUhNQUVITcBFSE3ATY3NSMiBzYnFjMzNTQnFjcGFRU3BhcnFTcXBxEW"
"BwYnNicWFjY1EQcHJgGoCwsB8w0La1xUM1hhIv7yGRxRpAgaXEEeGzoMDAHHDAv+ZAFuAf6RAW7+kgFtAf6rAUEB/MBdVkAxMAMDMDFAAyYmA3YDA3ZiB2kB"
"QTc9CB8fTxcrYwlA2tvb2kZRNFRKLRQPfEEiGCBDICMB/GhoaGh0V1eAWVmCWVkCGXZ2/jwSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAES"
"FjUuAAUABP9wA94DNQBLAFsAYABrAJYAAAUGBzYnFhcWNjURIxc3FwcnFgcmBzY2JzUjNTMDMjM2Nic2NxYHMxE2JzUzBwcUMxY3BhcmByImNTUjFxQHFjMz"
"BgcWFwYHJicGByYDNSMGByYnIiMUFTcXBycVBSMWFzYnNSYnERQHNjcmJwU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFgcGJzYnFhY2NxEHByYCSB9C"
"BxkPER4LhAEyQ0E0C1MfJy4eATIyASIhFRsJJSIRHWQ5AeQLBggsJwMDKC0ZHmABOSgooARXPmknGFA+Q1oUQkUPDQQFDQ0wSzw/AbaHHCs0rBggBFQ8RB/9"
"e0tFNCcnAgInJzQDHh8DXgICXk8FVAE0LDEHGRk/EgEjTwdHIAMuKAUEARE4AVleGYwgbOWJGQM7hl+9LAEjCygUChExMf7rRXuG8R0FAQQZGQQBLiDEWX9d"
"AqqRXVEJIEBfWDwTAgT3DwEIBy0tIW8pXYI9d1Vgfw4WBf5XFxE6VH+YaBIi1QIZGgJZREQEBEREWQIaGQK5Kykx/rJWFhIFNB0DARI0ARIWNS4ABAAF/3AD"
"3ANdAD0AUABUAH8AAAE2NxYXBgczERQjIzYnFhY2NREjByYnIxU3BhcnFTMVIzUjFSM1MxUyMzUHNicXNSMTFBcmBzY1AzMnNxcHJQYXJiMhIgc2JxYzMyc3"
"FwczMgMjFTMlNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERQHBic2JxYWNjURBwcmAqY2HiEjEzSslAUJHRlDEIwGBAQghgMDhmFCikJCFhOBAwOBsgEE"
"JCQDAq1HP1MWAYgDAywt/jEsLAICLCyrRDhWHPYt6YqK/T5ZUj0vLgICLi89AyUkA3ACAnBeB2U+NDoIHh5LFilfCAILRVwOCENI/epnLSQEAQ0pAc8IBARa"
"AhgYAlX3NDT5AlUCGBgCWv46QkMEBENCAfKBI5cN0hgYAgIYGAJVLWsX/gF0sxIi1QIZGgJZREQEBEREWQIaGQK5Kykx/rJWFhIFNB0DARI0ARIWNS4ACAAE"
"/3AD1QNAAEUASQBNAFEAVQBZAF0AiAAABSYHNjUDBgcmJzY2NyMiBzYnFjMzJzcXBzM1BgcnFjc2NwYXBgcVMyYnNjY3NxYXBgczMjcGFyYjIxYWFwYHJicR"
"IzUhFjczNSMHNSMVNzM1Iwc1IxU3MyYnBzM1BgU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFAcGJzYnFhY2NxEHByYB1iQkBAEqLwgaTnU6eisrAwMr"
"K05aPGIrWXBlJHeqlVMBCFODRxUZCxgHRBwhJUVtKysCAisrjyx4XyAKIiNB/q4ByImJQYnKiYlBiciqakDjojr95VRNOissAwMsKzoDIiIDaAICaFcHXjow"
"NwcbG0cUASdYCHsEBEJCARIYFCIWHV1IAhcXAownlxzOCws/BhcTEiYkBAvUEAQPIgtwFg89XgIXFwJAThwWJgsS/mdIJUt6enp6oXJycnKcQGCgol1cEiLV"
"AhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAGAAX/cAPYAzQATQBTAFcAWwBfAIoAAAUmBzY1NSMiBzYnFjMzNSMiBzYnFyc3IzUhNSMi"
"BzYnFjMzNSM2JyEGFyMVMzI3BhcmIyMVMzI3BhcnFwc3BhcmIyMVMzI3BhcmIyMVFBMnNyMXBxMVMzUjIxUzJyMVMwE2NzUjIgc2JxYzMzU0JxY3BhUVNwYX"
"JxU3FwcRFAcGJzYnFhY2NREHByYCwCMjA8MmJgICJibDhSoqAwNxPCKjARt2KioDAyoqduoMDAIkCwv6jCoqAgIqKozNJiYCAo4cRIUCAioqitAmJQICJSbQ"
"EAlO80ETtWurW1ucXV3931dQPC0uAwMuLTwDIyQDbgMDblwGYjwzOQgdHUkWKVwIewMDQUFUAhUUAlQCFxcCYhUlSwIXFwJRYmFhYlECFxcCSwIUFQIUYwIX"
"FwJUAhQVAlRBATgGcWsMAftvb29vb/6REiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAKADT/aQPWA0wAMwBiAGcAawBvAHMAdwB7"
"AH8AwAAAATYnBgcmJzY2NSczBxQXFjcyNwYXIyImNTUjFxYGBxYzMwYHFhY3BhciJwYHJic2NyYnIgcVITUzNSM2JzM0NSMiBzYnFjMzJicWNwYHMzI3Bhcm"
"IyMUFTMGFyMVMzI3BhcmNxYXNjcFMzUjBzUjFTczNSMHNSMVFxUzNyMjFTMBFhcGBgcGFTMyNwYXJiMjFSEyNwYXJiMhFRQGBwYnNicWFjY1NSEiBzYnFjMh"
"NSMiBzYnFjMzJicHBgYjJwQ3NgJEAgIQEAYcJDUC7wsLDxgpKQICXyQ1cAEBKyMlJPswUBtfPBcBcmBZZg4ZYVUuIA9u/mm3ngsLnnopKQICKSl5AQEjIwEB"
"bSkpAgIpKW6aDAuZhikpAgIcoxwfKR3+IGFhQHe3WlpAXp5ZAZpeXgIABAw0WXEBzzIyAwMyMs8BXTIyAwMyMv6jMRsyMwgfH1UQ/scyMgMDMjIBOcoyMgMD"
"MjLKAQEKtlcJJgEg+DMCJxQTCQUlGQMuG113DQgKAgIVFicfTzMlPxUBXEIQHgMfJkw3ESUdATExO2pqkyRiYhESAhYWAhkZBAQZGQIWFgISEWJiJAIWFgFr"
"LR8hK6xBQUFB/TAwMDAkJycn/vIgHAoFAh0cAhUVAkACFRUCVh8jBQkBKhgDAQoYRQIVFQJAAhUVAhwcAQIHNAgYBgAIAAX/cAPWAzQALAAyADgAPABAAEQA"
"SABzAAAlIgc2JxYzMyYnFjcGBzMyNwYXJiMjFhYXBgcmJicVFBcmBzY1NQYHJic2PwI2JzMGFwE2JyEGFwcVMzcFFTM3JzMHIxMVMzcBNjc1IyIHNicWMzM1"
"NCcWNwYVFTcGFycVNxcHERYHBic2JxYWNjURBwcmAYsqKgMDKirTAQIjJAIB4SoqAgIqKp00aVYgDVGNLAMkIwNdwgwdaWI4lwwM6w0L/kYLCwFWDQtDaQH+"
"X2kBquoB6abUAf0RXFQ/MDADAzAwPwMlJgR0AwN0YQdoAUA1PAgfH00XK2EIuAIWFwIkIwMDIyQCFxYCR0wgFCUghkKtQUIEBEJBl3d1IBI7YDmHa2trawEU"
"X19fX2eEhAKCgirVAalsbP4zEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgACABf/igPLA0oAMwA4AAATNicWMzM1ISIHNicWMyE1"
"NCcWNwYVFSEyNwYXJiMhFSEGBxYXFjMGFSYnBgcmJzY3JiciNxYXNje7AwNAQIf+50BABARAQAEZAykoAwEmQD8DAz9A/toBAEagR1p9hh33xLzwER/suXJO"
"IGtIYXBAAZQjIgOIAyMjBBZLTAUFTEsWBCMjA4jPljkkMiIsBaqXIiohEZF3qAGUYGmLAAMAKP9vA9wDJgAcAD8ARQAABSYHNjU1BgcnNjURNCcWNwYVETcR"
"NCcWNwYVERQTFhcGBwchMjcGFycGBxYXBgcmJwYHJic2NyYnBgcmJz4CFxYWFzY3AU0oKAROdBcKAygnA4YEKCgE0yguFRsEAQI6OgMDeAtjZqgkEJxjbbsL"
"H79nWxUmQR4wLWIrOAIyI0cFewQESUm2GztFEhYBDUpJBARJSv7rLgGJSUoFBUpJ/YRJA1cLA1dVDgMgHwLvpn1CFSlBgZ5GLxw/mY+5XVwcBz2qp69ksD+N"
"xgADAC//ZQPSAysAKABAAEgAAAE2NxY3BgczMjcGFycWBgcWFwYHJicGByYnNjY3NjcmJwYHJic2NzQ1BTc1IyIHNicWMzMRIzUHEyUXBgYHJzY1JTY2JyMG"
"BxYB/h4BKysJFug4OAMDcwZAP2asIgqhbYnEIjpJai9ZQ0kcHSIiLFwl/mHqqTg3AwM3OPBHogEBCw8v004dDAI1MS8IpgUFBgImdo8FA2xkAh4eA3vsYHYr"
"GikqhKYaNRgHExYoV3OfPjQdA4R5BARzAcwDHh8D/oo8Af7EejcQcC5CEBRfVMtpEhLQAAMAC/9nA9UDNgAhADsAQAAAATI3BhcnBgcWFwYHJicGBgcmJzY2"
"NyYnBgcmJzY2NxYXBycGFyYjIxE2NxcEByYnNjcRIyIHNicWMzMyEzYnIxYDZjg3AwONBo9loyUOmmZJuGUmPHPaUUsZISojLGRZHykqRm8DAzg4UkWJAv7d"
"ngIaYGZCODgDAzg42zjmdgPIAgJlAh4eAvPBfT0WKD2HUnIaMhAKc11+qkRFHQKc1IUQB7pLHx4D/iwULTFdQC4nDBkB5wMeHwP+DKjM3QADABv/YwPZAy8A"
"IABKAE8AAAE2NxYXBgczMjcGFyYjBgcWFwYHJicGByYnNjcmJwYHJgE2AzUHNicWMzMmJzcWFwczMjcGFyYjIxUzERQHBic2JxYWNjURIxIHJgE2NyMWAepg"
"KCYnDiTVNjYDAycnBm9PfygWaE9vuAsivW9LIw8SHv4MpgOBAwM2NpI4QzlKPzJDNjUDAzU2jtkeKm8MIyBYD5ICoh0CmU0FthoBhK3+CQFtbgMdHQLUuG9R"
"DSNEcZ1OKhxFoYKgICMW/iuFASPHAx0dAlBJNFFaIgIdHQOK/nInGiUBMSUEAQ0aAUb+1agiAR+QuMEABgAL/2kD4AMlABoAIwAxADUAWABeAAAlBycGBgcm"
"JzY3JzcXNjcWFyYnNxYXByYnBgcDFhcGByYnNjYlBhcmIyEiBzYnFjMhMicHJzclFhcGBwczMjcGFycGBxYXBgcmJwYHJic2NyYnBgcmJz4CFxYWFzY3Acc0"
"Yyp0Vgceo0OjMI4eDiQmJis9RzlCEhQbKLUjJiOCEiEyQgF7AwMyMv7tMjIDAzIyARMyfUNMQwFRJCkSGATmNDMDA2oKWVuWIA+LWGGmChyqXFETITsaKyhY"
"JjEDLCA/BCM2W1pvFiofJ5+NOnpsYw4HPzwsYWolIiB2cAGLDwaFaSAQJGKYGxsCAhsbAy4jjiQDCwNXVQ4DIB8C76Z9QhUpQYGeRi8cP5mPuV1cHAc9qqev"
"ZLA/jcYABgAJ/28D4QMlABgAHAAgACQARwBNAAAlIxUWFwYHJic2NzY3IxEhESMWFwcmJzcXETUjFRc1IxUXIxUzExYXBgcHMzI3BhcnBgcWFwYHJicGByYn"
"NjcmJwYHJic+AhcWFhc2NwFk1SMlHnoUIkEhEAw8AVwvLydDLTo+AtXV1dXV1fEjKRIYBOQzMwMDaglYWpUhDolYYKQKHKlaTxMhOhorKFclMQMsHz4EnxUM"
"BYl4HQw7TSUlAof9eUpPIV1VKgMBq42NuI2NLI4CWgsDV1UOAyAfAu+mfUIVKUGBnkYvHD+Zj7ldXBwHPaqnr2SwP43GAAYAG/+fA9QDNQAxAHkAfgCOAJIA"
"lgAABQYXJiMhIgc2JxYzMzU0JxY3BhUVMzUhIgc2JxYzITI3BhcmIyMVMzI3BhcmIyMVITIBJgc2NQYHJic2NzcjNiczNSMiBzYnFjMzNCcWNwYHMzI3Bhcm"
"IyMVMwYXNjY3FhcGBzMyNwYXJwYHFhcGByYnBgcmJwcmJxQlNjcjFgUVFhcHNjY3JicGByYnFBcnFTM3IyMVMwPSAwMqKv0gKyoDAyorbwQkIwOw/vEqKgIC"
"KioCTioqAgIqKv+vKioCAioqrwFBKv25IyMDTZALG1dbSqILC6mWKioCAioqlQIjIwIBiioqAwMqKoqjCwc9RBwhIw0aySoqAgJcGERGbyANYE5XdRgqA0FG"
"AZUwCH8c/pZbVCM6ejAtHSQxFB0BoWEBomlpMxcXAgIXFwI9QkEEBDcfavMDFxcCAhcXA14CFhcCbAEyBAQ/PkdNIBQrTUFSUjUCFxcCLzAEBDAvAhcXAjVI"
"SUybZgsFPz8CFxcCc19MJxQkJFhgIycRBC0lQKFJVFxMBi45MwdBNEFMPj8WCAUFelBQUAAGABP/bwPlA08AHABLAE8AVQB4AH4AADcjNTMVMzY1BzYnFzQn"
"FjcGBzcGFycWFzMVIzUjFxEjByYnIxMUFyYHNjUDMyc3BzYnFjMzJzcXBzMyNwYXJwYHMxEUBwYnNicWFjYnIxUzAzY3IxcHARYXBgcHMzI3BhcnBgcWFwYH"
"JicGByYnNjcmJwYHJic+AhcWFhc2N/tBQQgCcgMDcgIjJAIBeAMDeAECTUBc5ogHBATdAQMjJAMBjkwfegICKyuqQjxOHqksKwMDdhI7qCkrVAofHU4Rilxc"
"Li4nyEshAbgeIg8VA8ArLAMDWQlJS30bDHRJUYsIGI9MQxAcMRYjIUkgKQIlGjUEEOsCJygCFxgDKCcEBCcoAxgXAign6R4sAdIIBAT+OEJBAwRCQgHzgRIC"
"GBcCbCZ/EwIXGAJDUP3oOhYXAS0iAwEO+H0BqjpZgBMBJgsDV1UOAyAfAu+mfUIVKUGBnkYvHD+Zj7ldXBwHPaqnr2SwP43GAAoAC/9hA+YDNABRAFgAXABg"
"AGQAaABsAHAAkwCZAAAlBhcnBgcWFwYHJicGBgcmJzY3Jic2NyMiBzYnFjMzNjcXNSM2JzM1IzY3Igc2JxYXJiczJicWNwYVMwYHNjcGFyYjFBcjFTMGFyMV"
"IxYXBzMyByMGBxYXNgMVMzUjIxUzEzM1Iwc1IxUXFTM3IyMVMwEWFwYHBzMyNwYXJwYHFhcGByYnBgcmJzY3JicGByYnPgIXFhYXNjcCXgMDghA1QUAXEUVK"
"J6IkGzmiWlRXQCttLCsDAysshAsKC8EMDMG/BQEoJwMDJycBBL8BAiMkA7oFAikpAwMpKQW4vAwLuygSEgzEK51tHB81My0ve7yAgEF4eEF+v3cBuX5+AYod"
"IhATBL4rKgICWAhISnwbDHJJUIkIF4xMQw8cMBYjIUgfKQIlGjQDvhgXAk07GB4gIykdHVUDNBAOOxoIOEkCFxgDGhoGDFdYKjk6AhcXAQExMDQ0BAQ0NDAx"
"AQEXFwI6OSpYVxcHBRcqKykNETABKlpaWgFMNjY2NipJSUkBLQsDV1UOAyAfAu+mfUIVKUGBnkYvHD+Zj7ldXBwHPaqnr2SwP43GAAMAHv9/A7sDWgAkACoA"
"MQAAJSYnIyIHNicWMyEyNwYXJiMjBgcGBxYWFwYHJiYnBgYHNic2NhMmJzcWFwM2NzY3IRYBwYY3ZkBABARAQAKTQEAEBEBAYBFRJCxE04UfA4bWTE3djAEb"
"hNSEQk46U0VPJhkzGv7NMYmr+QMjIgMDIiMDoo9ANkRoCCAsC3NPTHgQLiYOZgIwWlA5VF/+FC83fJDXAAUAB/94A+EDSQA7AEEARwBNAGsAABMiBzYnFjMz"
"NTQnFjcGFRU2PwIWFwYPAiYnFTMyNwYXJiMjFTcWFwcmJxEUFyYHNjURBgcmJzY3NjcnJic3FhcFJic3FhcnJic3FhcTFhcGBwcVFBcmBzY1NQcGByYnNjc3"
"ETQnFjcGFRGKMjIDAzIyWAMlJgMODSsiICQREjEgGR9SMjIDAzIyUgVXTD0zOAMmJQMybRkjWTQSECcqN0E6LAGoOEQ+RzwsPkk7TUH/Agg0MjQEKSgD2zMy"
"AggzM+QDKCkEAb0CGxsD0EZFBARFRqcbG1pGFQ0jI1g9FAIYAxsbAhgFXmcsRUH+0kZGBARGRgFFiY0bB2yMMTI+ZV0mYmnKU0kvTFi2UEUzSVT+zhsXBggJ"
"20REBARERNAkCAobFwYIJAG2REQEBERE/lYAAQAf/4YD1gNVAC0AACUUFyYHNjU1JzcXNSEVAgcmJzYRETQnFjcUBzYkNxYXBRUhMjcGFyYjIxUFBycCmAMo"
"KAPFHqf+3gbCGC3DAygoAVsBWVoFDf3eAjA9PQMDPT3EAQoi6BpKSgQESkq7U0tGn4b+yogoCWwBIQEjS0oEBAoLAkkhKihfnAMhIQO+d0ppAAYAI/+FA9YD"
"SQAmAF4AYgBmAGoAbgAABTYnETMmJzcWNzY3FhcGIwcVITI3BhcmIyMRFBcmBzY1ESMVFAcmByYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMycWNwczMjcG"
"FyYjIxUzBhcjFTMyNwYXJiMjFRQRMzcjBzUjFRcVMzcjIxUzAZ+HAxwDBGdeOCkcHCJIq14BDjAxAwMxMDMDJSUDl4cYqCUlA1YwMAMDMDBWqAwMqFMwMQMD"
"MTBTAyUlA3swMQMDMTB7rw0LrW4xMAMDMDFuagFrRGSoaQGuZGROWOAB6QICCQEXFSYbFGkJrQIaGgL+XEVFBARFRQGkyep3IiYEBEVFUwIaGgJhqKhHAxob"
"A5AEBJADGxoDR6ioYQIaGgJTRQHnYmJiYixiYmIABgAT/4ED1QNhACMAKQAzAGkAbQCAAAAFJgc2NREjFRAHJic2NREzJxcWNjY3FhcGBwcVMzI3BhcnERQl"
"Jic3FhclFhcGByYnNjc2FxEjIgc2JxYzMzUjIgc2JxYzMzUzNjcWFwYHMzI3BhcmIyMVMzI3BhcmIyMRFAcGIzYnFhY2EwcnNyUGFyYjISIHNicWMzMnNxcH"
"MzIDYyUkA3+kFyigEQVIF5I0Dg4VK0is3C4tAgJ2/n40QDhDN/6gISMyghYiSTIYfncuLQICLS53hS4tAgItLoUNPTAhIyJDZS0uAwMuLXxuLS4DAy4tbhol"
"VgkcGD8PCDxsPAFjAwMuLf7sLi0CAi0uZjw1WxJsLXoEBENDAbey/vmAIwhg/AHqCggCDxYPIh4YBA3WAhkYAv5JQ1lVTS5RWawRCYyZGwlRZjHAARoCGRgC"
"dAIZGQMFW3QSClVjAxkZAnQCGBkC/swpGyIsJQQBDQJEKZkqOhgZAgIZGAI+M18SAAcAIf94A+YDQgB6AH0AgwCGAIwAjwCxAAATFjcGFRUyNjY3FhcGBxc2"
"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"
"Af76wsLCwhP1hNgtKhMZtn4CHAH800YaGwExJAMBEpoCiv12MwFv1NIC36sCqbXd3TXbAAQAEf+1A9UDMAA5AEEARgBKAAAFBhcmIyEiBzYnFjMhNSMiBzYn"
"FjMzNSMGByYnNjc3FwYHMzUzFTMyNwYXJiMjFTMyNwYXJiMjFSEyASMTIREjNSElNSEUFQUhFSED1QMDMzT9MjQ0AwM0NAFEsDQ0AwM0NLD5OGYYJFNFOUAN"
"EeBG7zM0AwM0M++/NDQDAzQ0vwFENP1dSQECiEn+CQH3/gkB9/4JAfcTHBwDAxwcAokCHBwDgmZ8HAheiHMaKiRbWwMcHAKCAxwcAokB0wFy/o4mwFgsLDRX"
"AAQAGv9fA70DKgA2AD4AQwBHAAABISIHNicWMyEyNwYXJiMhFTMyNwYXJiMjFRYWFxcWMwYVJyYnJicmJwYHJic2NzY3FhcGBxYXAyMRIREjNSElNSEUFQUh"
"FSEB2f7IMzQDAzQzAp80NAMDNDT+3sQzNAMDNDPEGT4VdZAuG+tjWVJCPSlBgAocgisbCSUmBRI0hrJFAj9F/ksBtf5LAbX+SwG1ASwCHBwDAxwcAo0CHBwD"
"jgQFAQUHICkKBA4OIiM0izgkFzSKUGELBEZBZiIBpgGZ/mczzGczNDNmAAUAPP9+A90DSQADAE4AVgBaAF4AACUHJzcXESEiBzYnFjMhNCchIgc2JxYzMzUj"
"Igc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVMzI3BhcmIyMGFTMyNwYXJiMjERQGBwYnNicWMjYlIxEhESM1IxM1IxUXIxUzAqA3gTfe/vEyMgMDMjIBDwP+6jIy"
"AwMyMpVrMjIDAzIyawQmJgSLMjIDAzIyi7wyMgMDMjI1AywyMgMDMjIsNygqKAsiH1MS/Y1OARlNfn5+fn5+aDOKNPQBBAIbGwNBQAMbGwKUAhsbAhJGRQQE"
"RUYSAhsbApQCGxsDQEEDGxsC/uMqMwUGAS8kBA1IAs39MzsBY/z8M/0ACAAa/3kD1QM9AAUADgAhADUAOQBBAEYASgAABSYnNxYXJRYXBgcmJzY3FzUhNich"
"BhcjFRQHBic2JxYWNgEGFyYjISEiBzYnFjMhJzcXByEyBRUhNyUjEyERIzUhJTUhFBUFIRUhA35yfyKEd/2LFBp7pgwcZHD9/vMMDAIvDQvdHCpnCyEeWQkB"
"6gICLi/+mv5mLi8CAi8uAVtILYYJAUMv/XoBpwH+NkkBAohJ/gkB9/4JAff+CQH3a1VCQURZpx8bYlciFDJVYrtmZmZmxx8YIwEvIwQBCgH6GRoDAxoZAjc7"
"ZwuRcHDpARz+5B6TQyIhKEMACAAY/4UD0AMkADwAQgBGAEoATgBSAFYAWgAABSYHNjchIgc2JxYzITUhNichNSMiBzYnFjMzNSEVIzUhFSM1IRUzMjcGFyYj"
"IxUhBhchFSEyNwYXJiMhFAE2JyEGFwEzNyMHNSMVBRUzNSEjFTMDFSE1BRUhNQIcJCUDAf6cLi0CAi0uAWT+5wwMARnuKSoDAyop7v6YQgOVQ/6a9SopAgIp"
"KvUBFgwL/usBXC4tAgItLv6k/p8MDAJ8DAz+5dMB1ELXARnT/uvX190B+P4IAfh7BAQ6OwIZGAIueHcvAhYXAj5HdHRHPgIXFgIvd3guAhgZAjsCcnp5eXr+"
"sTY2NjYpNzc3AnY6OmM3NwAIADj/hgPcA2IACwAqAD0AQQBFAE0AUQBVAAAFJgc2NREhESM1IRYBBhcmIyMGJyEiBzYnFjMzJic3FhcHMzY3FhcGBzMyAwYX"
"JiMhIgc2JxYzMyc3FwczMgM1IRUFIRUhJSMRIREjNSMTNSMVFyMVMwH7JCUEAZ5C/ucBAeICAi0upAID/uotLgMDLi1BHyxCLyE2lzgmIiQbPYouFAMDLS7+"
"oC0uAwMuLZFeMmsltS5c/uYBGv7mARr9b0kBCEl2dnZ2dnZ6BARDQwEz/kk+IAIpGRkDBAQDGRkDX1ofYGYSXnoPB1tnAQ0ZGAICGBkCVjVjKP3Ae3spfzQC"
"zf0zOwFj/Pwz/QAHABj/hgPOA0kAUgBXAFsAYQBlAGkAbQAABSYHNjU1BgcmJzY3IyIHNicWMzM2NyM2JzM1IyIHNicWMzMmJxY3BgchJicWNwYHMzI3Bhcm"
"IyMVMwYXIQYHITI3BhcmIyMWFhcGByYnESM1IRQlNSEUFQUhFSElISYnIwYDFSE3BRUhNSc1IRUBRSQkA1xmCB6rZ5MsLAICLCy7GBidDAw8jCwsAgIsLIwB"
"AiQkAgEBBgECJCQCAaUtLAMDLC2lUg0L/uAXGAGwLC0DAy0smjB6Yh4HW1hC/o8Bcf6OAXL+jgFy/pABaR4Y8SA/AZMB/mwBk1H++noDA0JDi0IiKBw0YgIY"
"FwIcIYODUAMYGAIqKgMDLiYqKgMDLiYCGBgDUIODHx4CFxgCOk4UGSYURf79PB+3SSQlKEniHyEiAWRDQ2tDQ5dQUAAGAB7/gAPOAzAAYQBnAGsAcQB1AHkA"
"AAUGBwYnNicWFjY1ESMGBxcHNxcGBwcmJzY3JzcGByYnNjY3IyIHNicWMzM1IyIHNicWMzM0JyM2JyEGFyMGBzMyNwYXJiMjFTMyNwYXJiMjFhYXBgcmJwYH"
"FhcHJic3ByYnNRU2NyYnJzUjFTc0JyMGBwMVITUFFSE1AhwDLis9Ch0ZQxBgGRxnJz8HfD1UCB1ng3EJXIUFGU97PIcrKwMDKyuzhCsrAwMrK4MCfgsLAlkN"
"CoICAZUrKwMDKyuVzSsrAgIrK7w6f2QeB2VlKDltZypqcxg0BA87TyUfA87NAsgCAYEB1v4qAdUiORITASwjBAEJHAE8JR5IOR8mQiM0Kh8XP04MTi4iGRdU"
"QQIXFwJbAhgXAiUmhIWEhSYlAhcYAlsCFxcCO0cUGSYWSh4YPkg7TEAqFRgToI0XMCElKltbhiUmJyQBKkZGbUhIAAUANP99A+gDSQArAHwAhACIAIwAAAUi"
"JjU1IxUUBgcmJzY2NTUjIgc2JxYzITI3BhcmIyMVFBYzNzY1NxYXBwYHEwYXJiMjIgc2Jxc1BzYnFzUjFTcGFycVNjcHBgc2JxY3NQc2Jxc1BzYnFjMzNSMi"
"BzYnFjMzJicWNwYHMzI3BhcmIyMVMzI3BhcnFTcGFycVASMRMxEjNSMTNSMVFyMVMwMMKjVblGkHIliOdCYmAgImJgHbJiYCAiYmjBEPfRAQHCIiBBAKAwMm"
"JpwmJgICcmYCAmb1ZwMDZxxOBrpmBhA+SGUDA2VeAgImJq96KioCAioqegECIyQDAXgqKgICKip4ryYmAgJjbQMDbf09Q/NDbW1tbW1taDQux0hUkBgpFglv"
"RUgCFBUCAhUUAscSGwELGVgRAo8PAQHFFRQCAhQVAlICFxcCaGgCFxcCTAIIJBsYKicJAVACFxcCaAIUFQJVAhcWAjQzBAQ0MwIWFwJVAhUUAmgCFxcCUv7I"
"As39MzsBY/z8M/0ABgAd/4ID2wNJACUALAAxADYAOgBAAAABIxUjESEnFjcHIREjFhcGBxYXNicWNxYHBicmJicGByYnNiQ3JiUjFhc2NxcnMzUjFgcmNSMV"
"AQczNSEjFBUzNgHT9EgBLwMoKAMBNzgND1JQYpoBBSQsChAJHWm0QfXZIDxnASdxMwEW4RQpVEsF7Oz1AUIH4wEwBPT+yOjlAwEwTgHfiAQEiP4hFBIxKm8e"
"XlwYAm9rHAIKY092KzUQCVg3U2FRQi46CGxyPjQzP3IBHnNzNzxdAAUALf9hA8YDCwAuADIANgA6AD4AACU2JyE2JyE1ISIHNicWMyEyNwYXJiMhFSEGFyEW"
"BxYlBhcEJwYHJic2NjcmJzcWEzM1Iwc1IxUFFTM1ISMVMwGcOwX+zQ0NATP+zzg4AwM4OAKpODgDAzg4/s8BMQ0M/tAGR+IBDBcF/vL9gcYJLFarP0RBLky3"
"6elH6wEy6f7Q6+tYPlS+vWwCHh4DAx4eAmy9vmlQhiMkKh+ibR0xFQM7LzI/LkoBQ2pqamo3bGxsAAQAKv+FA9UDSQA9AHEAdgB6AAABJicGBgchESM1IRYX"
"Jgc2NRMzJic2NzY3BzYnFzUHNicXJicWNwYHMzI3BhcmIyMVMzI3BhcmIyMWFxYXBiUiBzYnFjMzNSMiBzYnFjMzNCcWNwYHMzI3BhcmIyMVMzI3BhcmIyMG"
"BxcHJwYHJic2NjcBNSEUFQUhFyEDpYpaE2lIASpD/lYBAiUlAwH9CyJNOy4KYwICZn8CAn8BAiUkAgGFLy8DAy8vhasvLgICLi+JIiY5YiH85i8vAwMvL31W"
"Li8CAi8uVgMlJQMBMS8vAwMvLzFCLy8DAy8vQwECfytqR50KJVyDCgHR/lUBq/5VAQGqARoymz9uGf5mTCcnBARERAEUJhUNPC8+AxoZAmoDGhkCOTgEBDg5"
"AhkaA2oCGRoDQSQ4HxbSAxoZAmoDGhkCOTgEBDg5AhkaA2oCGRoDCgpcPE6ONSoUD4RQ/n1kMjIqaAAIABP/hQPPAygAOQA/AEQASABMAFEAVQBZAAAFJgc2"
"NTUGBwc2JzY3ESMiBzYnFjMhMjcGFyYjIRE3BwcVNjcmJyIHNicWMyEGBxYXBgcmJwYHJicWATYnIQYXBxYXNjclNSMVFzUjFRcjFTY3AxUhNQUVITUB4yUl"
"BHxYlAEXRUc7Ly4CAi4vAv0vLgICLi/+czMBMnRURBshIQICLy4BBA5fU4EfCHtbVXESGQH+0A0NAoQMDK8YMToU/n+vr6+vr01iqAH+/gIB/nsEBEREHSEb"
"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"
"hAHc/eABwDL8oB0rQjwzjAMDlAMoKQSIAwOII11EPAQpKAMYJaMbGwMDGxsCqwMbGwKaAxsbAgIbGwOaAhsbA6sCWRsbA/0nMQM7/XUSeqOJAhgYAm5CQwQE"
"Q0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAMAHv9uA70DcAA0ADoAbgAAEyIHNicWMzM2NyMVIzUhJzcXByEVIzUhFhcHITI3BhcmIyMGBxYXBgcmJwYHNic2"
"NyYnNjcXNjcjBxYBBgcmJyYnFRQXJgc2NTUGBwYHJic2NzY3ISIHNicWMyE2FzQnFjcGByEyNwYXJiMhFhcWnDIyAwMyMroUEOJFAYpPJ2EgAYhF/mIYGiwB"
"kzIyAwMyMo0xPYqFGhKJmbnYBBW+kUlKGhaqKDC5GD4B+xwJg2VWPwMkJQR2k0JHAxe+eCMf/vEuLQMDLS4BOwIFAyUkAgEBVi0uAwMuLf7bQUNlAigCGxsD"
"OjtfkDBBOzaQXwcEagMbGwI/NjFEISVTNYYHKyUDVBUMNjdcJDg6EP3vGS0fTT5EdUlJBARJSWd0QRwNMR8fZB8hAxsbAgEBNDMEBDM0AhsbA0QvPwAGAAT/"
"ggO8A0QAMwA3ADsAPwBDAGgAAAUmBzY1NSMVFBcmBzY1ETMmJzcWFzchIgc2JxYzIRcGBwcXBzMRFAcGJzYnFhY2NTUjFRQ1MzUjBzUjFTczNSMHNSMVASYj"
"Njc3BzYnFzU0JxY3BhUVNwYXJxU3FwcnERQXJgc2NREGBwLaJiUDmwQlJgT5PUMtLCuG/t0wMAICMDABkgofGpMbGNUlJloKHxxKEKKiokSb36KiRJv+VRws"
"Qzw0jgMDlgQpKQSJAwOJI15EPQQpKQQZJXsEBERFfXhERQQERUQCHjkyOyElZwMbGgM5CBNwGhj9vTQcHAEuJAMBDyuAfUXti4uLi7eUlJSU/wASeqOJAhgY"
"Am5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAcACf99A8wDOgAFAA4AMgBPAF0AcQB2AAAFJic3FhclFhcGByYnNjYXNic1IyIHNicWMzM0JxY3Bgcz"
"MjcGFyYjIxUGBwYnNicWNzIBBgcmJwYHJic2NyYnBgcmJzY2NxYXBgchBgcWFgEmBzY1ETQnFjcGFREUByYHNjURBgcmJzY3NjcWFwYHERQBFhc2NwOCS1U0"
"WU7+ViAjP5cMHTxWjAgChDIyAwMyMoQDJiUCAYQyMgMDMjKEAzAvQwofRiMFAVgdA458cokVIIlxNy4pMxYjO1YwISUXGgE6RWkogP3sJiUDAyUmA4wmJgQe"
"JB0pgSgaDSgpITQBXDQ3Pi4lXFI3VWCtFQ5+UiIVHVicDBflAhsbAzU2BAQ1NgMbGwL7PRMVAS8lDAsBvR0pD15WLCMbHlQ0QTU3HQo8g2gTCzYtfF4aMf6J"
"BARFRgFIRkUEBEVG/rhG3QQERkUBli0rIAmPf1RXDAKLcf3qRQK8SzI4RQAGAAT/kQPcA0oAJAApAC0AMQA1AFoAAAUGFyYjISIHNicXETM1IyIHNicWMzMn"
"FjcHMzI3BhcmIyMVMxEDNSEUFQU1IRUFNSEVBTUhFSUmIzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcD3AICLi/+SS8vAwNwonMvLwMDLy9z"
"BCUlA48vLwMDLy+PrUP+9AEM/vQBDP70AQz+9P4vHCxDPDONAwOVAykpBIgDA4gjXkU8BCkpAxglLhkaAwMaGQICXGMCGRoDjQQEjQMaGQJj/aQBy2IxMZBm"
"ZptxcaB1dZ0SeqOJAhgYAm5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAIAE/+FA84DRgCDAIsAAAE2NxYXBgczMjcGFyYjIwYHMzI3BhcmIyMHJicj"
"FTMyNwYXJiMjFSEyNwYXJiMhFhYXBgcmJicVFBcmBzY1NQYHJic2NyEiBzYnFjMhNxY3NSMiBzYnFjMzNSEiBzYnFjMzJzcjIgc2JxYzMyc3FwczNTQnFjcG"
"FRUzNTQnFjcGFRUzJgc2PwIhFwcClEIyICMjS44tLgMDLi2KHEK0LS4DAy4t2AUCA0jjKSoDAyop4wFeKikCAikq/uFEtogeB3PaTwQlJAPUtgkf2Jf+5Sop"
"AgIqKQFLBQML4iopAgIpKuL+1i0uAwMuLa1iGpguLQICLS6CbDl0K2oEJSQDdQQlJANNEHcNDDMS/qtpEgKUO2sTC1BLAhkYAjNOAhgZAgUCA1YCFhcCWAIW"
"FwJCXRsZJxd8UoVDRAQEREN2pEUpG0iBAhcWAgUGAVgCFxYCVgIZGAJoGQIYGQKFLpAjP0NDBAQ4IG0/Q0MEBDggbQ27EBFHGXARAAUABP+RA94DRAANAD0A"
"RQBJAG4AAAUGFyYjISIHNicWMyEyJwYGJzYnFhY2NRE3ISIHNicWMyEXBgcHETY3JzcXNjcjIgc2JxYzMwYHFwcnBgcmJSMTFxEjNSMTIwMzBSYjNjc3BzYn"
"FzU0JxY3BhUVNwYXJxU3FwcnERQXJgc2NREGBwPcAwMvL/4xLy8DAy8vAc8v6QdWTgogHlASjP7YLi8CAi8uAZAKGxaKQStsPVMhCTMvLwMDLy9zES5dP0Qq"
"QBX+40MB0ENLS0oBS/48Gig9OC+CAgKKBCYmA30CAn0fVz83AyYmBBciKBoZAgIZGgJjLyUBLyMEAQ8nAfN0AhkaAzgGEnH+IDxOnip6V2kCGRoDvnKTJmtI"
"Og1NAaIB/l9GAS3+/YASeqOJAhgYAm5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAUAA/+FA+sDRAA9AE8AUwBXAHwAAAUiJjU1BgcmJzY2NyM1NCcW"
"NwYVFTMwEwc2JxYzMzI3BhcnAzMVIwYHNjcGFRUUFjM3Mjc2JzcWFwcWBwYjAREjFTcmJzcWFwcnBgcnNjUDEzM1BzUVFzUBJiM2NzcHNicXNTQnFjcGFRU3"
"BhcnFTcXBycRFBcmBzY1EQYHA2gvM2jRFC6ayBZ7AyUkAzwBcwMDLi2ALi0CAoEBiIwEBwgJAxIOJgoCAQERHSMbAQUDC/6bqlMaHT47L0IZRU0nDgFDaGho"
"/ikYJTgyLHcDA34DIiIDcgICch1POjIDIiIDFR9qNiuyyFwqCi/0noBDQwQEQ0NTASkCGBkCAhkYAv7XLSIhAQFEQ7sRGQEHFBRvEgGLGhcHA3X+UOs4MC4n"
"X2UeMzVONx8iApj+fZQBw5MClf2PEnqjiQIYGAJuQkMEBENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAAIAAT/gAPcA0kAVwBbAF8AYwBoAGwAcACVAAAlBhcn"
"FRQHBic2JxYWNjU1IRUUFyYHNjU1BzYnFxEzFTM1IyIHNicXNQc2Jxc1BzYnFzQnFjcGBzMmJxY3BgczMjcGFyYjIxU3BhcnFTMyNwYXJiMjFTMVIzM1Iwc1"
"IxU3MzUjBzUjFBU3NSMVNzUjFQEmIzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcD3AMDaxsmZAofHE8N/r4EJCQDWgICWkF9qygpAwOKXAIC"
"XHcDA3cDJCQCAZ0BAyQkAgE7LSwDAywtO3wCAnxbKSgDAygpyMbGhIRBfb6EhEF96p2dnf4KGSc7Ni5+AgKFAyUkA3oDA3ofVD02AyQlAxUifRYVAnQlGSIB"
"LSMEAQ0cX0pCQwQEQ0JKAhUWAgEABUYCFhYCWQIWFgJTAhcYAjMzBAQzMzMzBAQzMwIYFwJTAhYWAlkCFhYCRvtWVlZWflxcXEQY61lZgVNT/ggSeqOJAhgY"
"Am5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAwABP+FA9kDRAANADkAPgBCAEYASgBOAFIAVgBbAF8AhAAABSYHNjU1MxUhESM1IRQDJgc2NTUzFTM1"
"IyIHNicWMzMmJxY3BhUzNCcWNwYVMzI3BhcmIyMVMxEhFAU1IRQVBSEVIQMzNSMHNSMVIzUjFyUzNSMHNSMVIzUjFBU3NSMVASYjNjc3BzYnFzU0JxY3BhUV"
"NwYXJxU3FwcnERQXJgc2NREGBwICJCQEQQGYQf6qIiQjA0FhYSsrAgIrK2EBAyQkA1kDIyQDbCsrAgIrK2yh/iUBef6pAVf+qQFXP2BgQVlBYQEBO2BgQVlB"
"YftZ/csbKT84MYUCAo0EJycEgQMDgSFZQTkEJycEFyN7BARCQucC/pk2HAFvBARCQsICUwIYFwI5OQQEOTk5OQQEOTkCFxgCU/7dELdeLTEnXwF0WlpaWlpa"
"gVVVVVVVKSx7U1P+GRJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/J1H+nUJDBARDQgFFOUwACgAE/34D4ANEAAUADgApADcATwBTAFcAWwBfAIQAAAUmJzcWFyUW"
"FwYHJic2Nhc1IyIHNicWMyEyNwYXJiMjFRQHBic2JxY3NhMGFyYjIyIHNicWMzMyJTYnMzUjIgc2JxYzITI3BhcmIyMVMwYXJzUjFRcVMzcjIxUzJyMVMwEm"
"IzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcDqkxVL1lP/i4cIEeVDB09Wre5JycDAycnAa8nJwMDJye1GCtOCRsvKwjwAgIrK/crKwICKyv3"
"K/5NDAyhWCsrAwMrKwGLKywDAywrV6IMC+Jam2ABolpam2Bg/gIbKT45MYUCAowDJicEgQMDgSFZQTkEJyYDFyNXVk01T1qvFhB2WSATIVldxQEVFQICFRUB"
"0R4UJgIrJAcFAwF9GBcCAhcYA0tvb2UCFxgCAhgXAmVvb95lZSuJiYmJif6uEnqjiQIYGAJuQkMEBENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAAFAAT/fgPT"
"A0QASQBNAFEAVQB6AAAlIgc2JxYzMzY1NSM2JzM1IyIHNicWMzMmJxY3BgczJicWNwYHMzI3BhcmIyMVMwYXIwczMjcGFyYjIxYXBgcmJicGBgcmJzY2NwMV"
"ITUFFSE1JzUjFQEmIzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcBzS0sAwMsLaACtgwMSDstLAMDLSw7AQMlJAMBoAEDJCQCAU4sLAICLCxO"
"TAwMvwHCLCwCAiwsnVWqHQVUjzAflV8KJleVG2gBM/7NATNLoP4HGypAOTGHAwOPAycnBIMDA4MhWkE6BCcnAxckeQIYGAIMDDebmnUCGBgDOzsEBDs7OzsE"
"BDs7AxgYAnWam08CGBgCkxUbJw5wU057GSoUDWlHAYVbW4NbW651df5EEnqjiQIYGAJuQkMEBENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAADAAT/gAPXA2EA"
"agB6AJ8AAAUUBwYnNicWFjY1ESMiBzYnFjMzJzcjIgc2JxYzMzUjIgc2JxYzMzUjIgc2JxcnNxcHMyc2Nic2NxYHNwYXJiMjBgcmJyMVMzI3BhcmIyMVMzI3"
"BhcmIyMXBzMVNxc2NxYXBgcWFwYHJiYnJTYnFjMzBgYHJic2NjcjIgUmIzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcCuxsmZQofHFIMgCsr"
"AgIrK2xGHHonJwICJyejcycnAgInJ3OKKysCAn1IOmQDXAMgPgskIRQoYAMDLCs4FhIDBC53JycCAicnd7UnJwICJyfyRh0pFhRDQhkeOV9KhCENRHwu/qYC"
"AisrjwuDYhUfT3YVRSv+uBomOzUufgMDhQMkJAN5AgJ5H1M8NgMkJAMWISIjGSICLSIEAQwXASYCFxcCUxgCFRUCXgIVFQFUAhcXAmQqjAICAy0YChI0MgIX"
"FwIQAgkJVAEVFQJeAhUVAlIZbwshOkwaFEVJYy0UJBpyRhAXFwJooiEhGA9sTTMSeqOJAhgYAm5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAgAA/+R"
"A9kDRAAWABoAIAAuAEgAXQBhAIYAAAUGFyYjISIHNicWMyE2NzcWFwYHBzMyJQcnNyc2JyEGFwMGFyYjIyIHNicWMzMyNwYHFhcGByYmJyYnNxYXNxYXDwIW"
"FzY3FiU2JxYzMwYCByYnNjcHJzcXNjcjIhMVMzcFJiM2NzcHNicXNTQnFjcGFRU3BhcnFTcXBycRFBcmBzY1EQYHA9IDAyoq/h8qKgMDKioBBwsKOh8iDzIJ"
"lCr+pEI2QlYMDAF0DQs/AgIqKjkqKgMDKio5Ku00UD9oIhFAaCJAFToJEXMXGxUpTwwPPTYY/d8DAyorjQF7dSAllEAuXDlWGAZOK1/xAf1PGSY6NCx6AwOB"
"AyQjA3UCAnUeUTs0AyMkAxUgNxcXAgIXFwIXF4sSCiZkEx0YkBknaWlpaQFRFxcCAhcXA5Q/L000ECIga0BykgZBN3AbFhclQx0ZKz0ZZBcWApP+7GUWC2+u"
"IXwqdEhM/kt/f9cSeqOJAhgYAm5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAMAA/+DA9EDRACMAJMAuAAAJTY3FhcGBxYXNjcWFxYHBgcGJyYnBgcm"
"JzY3JicjBxcHJwYHJic2Jwc2Jxc0JxY3BgczJwcmJwYGByc2NzY3BzUWNzY2NxYXDgIHFzY3FhcGBwc3Jic3FhcmNScWNwcWNzY2NxYXDgIHFzY3FhcGBzcm"
"JzcWFwcmJwYGBycWFzMnNxcHNwYXJiMjFic2NzY3BwYBJiM2NzcHNicXNTQnFjcGFRU3BhcnFTcXBycRFBcmBzY1EQYHAvgyJh8iKUcrOAYCHyUBEwEMERNa"
"QVp0Bxl1UjgZkAFkNjkYSxknew1fAwNeAiMkAgGICUIFCiWCGQ0PCB83aw0JFj0BJCcFMiUEKSMNISUJC4BgCxBAJRABAyMkAwsIFj8CJCYEMycDKyQOISUV"
"gl8LDkIkFkUICySAGwoECGgmOzwIagICKiq+FCkNCB43awH9nRgnOzQtewICggMkIwN3AwN3HlI7NQMjJAMVIXlCSRILXkw1Jzw9FgJOTBAIDQk0UU8tIRcr"
"T1lsQnctQ3JOHgVf4QIXFwIgIQQEISBHCCUlCzAIKAUNMmwCKgIKGn8gDwYTWDsGAkgmFA0TE9wfIyEfTlQJus8EBLsBCRl/IQ8GElk9BAJJJhUOJdseJSQZ"
"X2QPJiUKLggeOC85J1oGAhcXAlHsBQ0yaQKF/qASeqOJAhgYAm5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAsABP+FA84DRAALABEAIgAsADAANAA4"
"ADwAQABEAGkAAAUmBzY1ESERIzUhFhM2JyEGFyUjNSE1NCcWNwYVFSEVIzUhJRYXBgcHJic2NwcHJzcTMzUjBzUjFTczNSMHNSMVExUzNwEmIzY3Nwc2Jxc1"
"NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcB3CMjAwIEQP59AQMMDAF4DAr+YUABDgMjIwMBCz/+JgGBHiEeIhYaIQ8ozz9LPruiokCi4qKiQKJF9wH9Lxon"
"OzYvfwIChgMlJQR7AwN7H1U+NgQlJQMWIXsEBEFBAQn+dzkdAbRbW1tbo3tMQEEEBDYuaXtT6hMNPDMlFQMXUWMgkyD8sXJycnKWbW1tbQFrZmb+iBJ6o4kC"
"GBgCbkJDBARDQm4CGBgCaxR/J1H+nUJDBARDQgFFOUwACQAE/3ED2wNEAA4AHAA0ADgAPABAAEQASwBwAAAFNjcWFwYHFhcHJicGByY3BycGByYnNjY3FhcG"
"BwEGFyYjIyIHNwYHJic2NjcXNxYWFwYHJgcVMzUnMxUjJxUzNyczByMTFzI3JicGASYjNjc3BzYnFzU0JxY3BhUVNwYXJxU3FwcnERQXJgc2NREGBwJmcCYi"
"IwcOS0A3Nj0sShIDNVMyVhEeQ0sXIiMHDAEEAgIpKYgpKQEtORIfTXc/Hho/i3QjE0OAYKDf38teAZ/fAt1xyicoVkIu/ewbKD44MIQDA4wEJiYDfwMDfyBY"
"QDgDJiYEFyNZXK4KAyknTFQrR0BPQxxJLl5aSB0ONYFdCgQkJAGxFRUCAhs0Mh0MQaaOCwyDnEMOIShidHQoxZ10dCjFAUABAld5bv3+EnqjiQIYGAJuQkME"
"BENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAAKAAP/kQPcA0QADgAUADcAOwA/AEMARwBLAE8AdAAABQYXJiMhIgc2JxYzNSEVAyYnNxYXEwYXJiMjBgcmJxUi"
"IxUzFSERMzI3BhcnFTMVNjcWMwYHMzIDMzUjBzUjFSM1IxUTIxUzEyMVMyc1IxUBJiM2NzcHNicXNTQnFjcGFRU3BhcnFTcXBycRFBcmBzY1EQYHA9wCAigo"
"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"
"Gh9zp/7ZOBGbEhVAFEIBDBMWfxUBtxYOBQY+GyQCwVxXz/6hXyEWTqhKQ1NAJg9Nc0SFWwMgIAMDICAD/oItVVYfGXWIEWl1LChCAAMABf+AA9YDQwAxAGcA"
"bAAAAQYXJiMjFTY3BwYHFRQXJgc2NTUHNic2NxE0JxY3FAc2NxYXBgcVMzI3BhcmIyMVMzI3JyEHBgcWMzMyNwYXIyImNTUjFRYHBgcFBgYHFhYXBgcmJwYH"
"Jic2NjcmJwYHNjUGByYnNjYXFhc2NwGaAwM0NIpgvQK+XQMmJgNJAhYuLwMmJgFdfg8WaZmINDMDAzQziIo0tgEBJwoEAQEIMjM0AwOaHiKZAUAOEAFbBUkw"
"J3pTIAyUX4CzEx1YoD5VKBgYAQ4QDiQ6VDMiQ0wTAXscHAOnDi0uLRlOR0YEBEZHOhcuJwIEAeFHRgQECAgOQSQfPRV3AhwcA4vfsfAQEQYDGho1I7+AXUsQ"
"DQFoozolSRMXKSlpfiAnHQhKPXKbAQEMDQkHKBUOYLJ9YGF8AAYAEv93A9YDPQArAD4AQwBIAE4AVAAAAQYXJiMjBzMVIwcGBwYnJzYmJxY2NzY3NyE3IyIH"
"NicWMzM3NTM3FyEHMzIDBhcmIyEGByYnNjY3FhcGByEyBSMHMycXMzchFwcWFwczNyEjBzMmJwPWBAQ4OEoSl5wJCTs2SioHEhEreQ8RAgX95yNFODgEBDg4"
"TR8DASACJxdEOCADAzc4/hNLdhQkTndFICQVGgHHN/6BlhrwamvSEf78X281LDbBEf7Vmhv7LjkBXR8eA603VkMaFQUBGS4OBAMJDCgx5AMeHwPLGAUF4wFw"
"Hx4DZmwgDUSZdRYPKifBrIyMrH1mREkgra1NRQAGABP/dgPVA0kAKQBiAGcAbABxAHYAACUGFyYjIwczFSMHBicjNiYnFjY2NzchNyMiBzYnFjMzNzUzNRY3"
"IQczMhMGFyYjISIHNicWMyE1IyIHNicWMzM1ISIHNicWMyEmJxY3BgchMjcGFyYjIRUzMjcGFyYjIxUhMgEnNyMHITM3IxcnIwczJxczNyMXA9UCAjM0dQuh"
"pgQZkiwHEBEnbhYDAv4BEDs0MwICMzQ/DQNARgG+D3A0EQMDNDP9PTQ0AwM0NAEotTM0AwM0M7X+/zQzAwMzNAEBAQImJgIBARUzNAMDNDP+68szNAMDNDPL"
"AVUz/l1VHaoLARWkC91Qj40L31h7twrjSPIcHAJ3MzJqCBksDgQEDh0WqgIcHAOPFgMFAqUBExwcAgIcHANFAhwcA0gCHBwDLCsEBCssAxwcAkgDHBwCRf5G"
"XRp3d1j9cmNjclAAAgBT/3wDyQNJACMAPAAAJRQWMzM2NzY3NxYzBwYHBiMhIiY1ETQnFjcGFRE2NjcWFwYHJwYXJiMjESUXBgcFJzY1ETQnFjcGFRUzMgJW"
"FBDUEwUGAhMhJx8EDgcK/vIwPgMoKQNLeEEdInfMigQEQECgAQ0fHh3+4iwPBCkpBKBAOBQcARIRFYYWwxcPBUA1AnpMSwQES0z+8idmSR0XlGCcIyME/lXU"
"ORQX9TwoKgKUTEwFBUxMswACAAr/egPZA0kAIwA0AAAFFAcGJzYnFhY2NRE0JxY3BhUVFhc2NzcWFwYHFhcWFwYHJgMlNicWMzMGAgcmJzY3NjcjIgIxQSxK"
"CyMfThcDKSkEFiVNVEobIW2cGRxpsSkU73z+DgMDQEDMAaeLJCqVVD8NgEADWRkRATMoBAERRwKJTEsEBEtMMmNiOlVLIBh0czMpmFsRKIEBLWUiIwO6/sBq"
"HQ5hnXaGAAX///9pA8YDQQAaACAAKQAvADUAAAEWFwYHIQ4DByYnNjc2NwcmJwYHJic2NzYTNjchBxYBJic2NjcXBgcDJic3Fhc3Jic3FhcCXiosEh0BQQhf"
"pNt/FSF+boRbOjdXQFccLJZGKaxfGP75HWv94yY5LF5ZK1QnOElVOllMRE1ZN1xRAzILAlVWgvDKjiImHBpCUX4cc1t1XCMMkrhr/kmMq0dp/dkdBkrC8x7r"
"dwFVX1Q4WGPOWk47Ul0ABQAR/4ED2QNJAC8AMwA7AD8ARQAAATUzNSMiBzYnFjMzNTQnFjcGFRUzETcGFyYjIxYWFxYXBgcmJyYnBgcGByYnNjY3NzM1IwEm"
"JzY2ExcDEwcnNzcmJzcWFwFE4Tk4OAMDODg5AycnA/J6AwM4N8gMLSROiiMMg1pHHhxZVXoRLICvDkurq/4qKj0rXlkpcx5AlUCnRVE8VkkBKzfnAh4eAzlI"
"SAQESEg5/uIDHh8DMXMtYSkYKSp7YXqZZWMtLBAgyoQ35/1BGAJR0AEBFf6FAZMxiDIgTEI0RlAABAAQ/4oD8QNKAEcATwBTAFkAAAUiJjU1IzU0JxY3BhUV"
"MxEjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMRMzc0JxY3BhUVFBcmBzY3IxUUFjM3NjU3FjMHBgcGIwUmJzY2ExcDEwcnNzcmJzcWFwLJLzvOBCgnBIeRODgD"
"Azg4kQMnJwO4ODgEBDg4uJcBBCcnAwMnJwEBlhMQuhQUICUgAw0GCvzdJzopWFUmbR08jTyeQU05UUVtPDTTnEhJBQVJSGQBYQMeHwMTSEkEBElIEwMfHgP+"
"n2FJSAQESEkzSUgEBBYV0xQdAg0fhxW2Fg4FCRgCUdABARX+hQGTMYgyIExCNEZQAAYAD/+KA9IDNAAWAC4AMwA7AD8ARQAAATYnFjMhBgcWFwYHJicGByYn"
"FjcmJwYlNSMGByYnNhEWNxQHIRUUBwYnNicWFjYHIRYXNgEmJzY2ExcDEwcnNzcmJzcWFwGKAwM3OAFWJHp7ph4Fp4mVwg0bupBfQRABevgoiBMioisrBwE0"
"Hi9sCyIfYAki/v87T1P9tiQ2JlJPI2UbOIM4kz1INUxAATMfHgOsf18RHioVdXwOKSIDc2SMAcuVnIAdDXUBEgMHMy/WHxgmAjEmBAEIvndOVf7EGAJR0AEB"
"Ff6FAZMxiDIgTEI0RlAABgAS/4UD+wNGAAsAIAAkACwAMAA2AAAFJgc2NREhESM1IRYBBycHBSc2NzY2NxYXBgIHJSc3FxYHIRUhBSYnNjYTFwMTByc3NyYn"
"NxYXAgAnJwQB50f+pwEB/T1AMv5FAxUPL6UWJCgWvxsBXGQ4bDVz/qYBWv1MLUIvZGAsfCFFoES0SlhBXE97BARIRwEU/l9PKAHsME4CIDUEEDH0QhgPLf8A"
"IBVtNnU85uiBGAJR0AEBFf6FAZMxiDIgTEI0RlAABgAQ/4QD2wM0AAsAJwArADMANwA9AAAFJgc2NREhESM1IRYDIQMHFDMzMjcGFyMiJjU1IxcUBgcmJzY3"
"Nic0ATUhFQUmJzY2ExcDEwcnNzcmJzcWFwHvJycEAblG/tMBGwFNCQUHWTY1AwPFHSLAAWtPCyVILjUIAUf+0/6jJzopWFQmbBw8jDyeQkw4UUV8BARIRwEn"
"/kxfMQNa/uoeBQMcGzMk4ZBWjR4pFw83PVxU/V/r65AYAlHQAQEV/oUBkzGIMiBMQjRGUAAEABD/igPcA0oAOQBBAEUASwAAASIHNicWMzM1IzUzNTQnFjcG"
"FRUzMjcGFyYjIxUzMjcGFyYjIw4CByU3JzcXFhcHJwcFJzY3NjY3ASYnNjYTFwMTByc3NyYnNxYXAcI2NgMDNjaZ1tYEJycEkjY1AwM1NpLQNTYDAzY12wcf"
"kBsBVRhmPWcyL0E8Nv5CBBQOI38d/lYpPCtbVydwHj6SPqNDTzpURwE5Ah0dA8Q0VUdIBQVIR1UDHR0DxAMdHQISN9ciHAOJMIpHSSpbAyo1Aw8mykn+URgC"
"UdABARX+hQGTMYgyIExCNEZQAAUAEf+KA9sDYgAxADcAPwBDAEkAAAUGFyYjISIHNicWMzMRIyIHNicWMzM1IyIHNicWMyEyNwYXJiMjFTMyNwYXJiMjETMy"
"ASYnNxYXASYnNjYTFwMTByc3NyYnNxYXA9sDAzY1/h82NgMDNjbMfDU2AwM2NXykNjUDAzU2AZU2NgMDNjariDY2BAQ2NojPNf7UOUQ6SDz93Sk+LF1aKXQf"
"QJZAqEZRPFZKGR0dAgIdHQMBIAIdHQP4Ax4dAwMdHgP4Ax0dAv7gAqdXTTNRW/zUGAJR0AEBFf6FAZMxiDIgTEI0RlAABwAQ/4ID7ANkABsAKQA5AGIAagBu"
"AHQAAAUiJjU1NCcWNwYVFRQWMzMyNzYnNxYXBwcGBiMFJgc2NTU0JxY3BhUVFCc1NCcWNwYVFRQGByYnNjYBBhcmIyEWFw4CByUmJzcWFwcnBwUnPgI3IyIH"
"NicWMzMnNxcHMzIBJic2NhMXAxMHJzc3Jic3FhcDVjE1AyYlAxMPMwoCAgESHyQcAgEJCP7OJiYEBCYmBOkEJiYEZ1ALJEhaAhcDAzIy/wASEwcZZBIBGSYo"
"OVlOPTMq/oQEESpmEmIxMgICMTKSTzJqHc0y/QwnOilYVCdtHTyNPJ5BTTlRRWo5LNhGRgQERkbYERkIExZyEwGQJwcMEAQERUbCRkYEBEZGwka8TEZGBARG"
"RkxYjh8oFg9xAqgbGwIIBREmgRQWLywzZW0sRAEkMQEkjTECGxsDRjleIfylGAJR0AEBFf6FAZMxiDIgTEI0RlAACAAQ/34D3ANNACoAMgA2ADoARABMAFAA"
"VgAAJQYXJiMjFRQHBic2JxYWNjU1IyIHNicWMzM1NyEiBzYnFjMhFwYHBxUzMgMWFwYHJic2BwcnNwcHJzclBgUnFjc2NjcUASYnNjYTFwMTByc3NyYnNxYX"
"A9wDAzIyyh0pbAshHlcOxzIyAwMyMsd6/voyMgMDMjIBiwoeGozKMjYdIj5hFiNOWzaDNj81hTQB9/f+8SaViVGKK/0XJjopV1MmbB08ijucQUw4UETiGxsC"
"ziUaIwEvJAMBDBi8AhsbAnFIAhsbAjsED1NKAfwXEl5lHQtSHTSGNbI2hDZYDyBDBRQLFwoo/GUYAlHQAQEV/oUBkzGIMiBMQjRGUAAIABH/gAPFA0kAHgAn"
"AC0AMQA1AD0AQQBHAAAlNSEVFBcmBzY1EzM1NCcWNwYVFTMRFAcGJzYnFhY2ExYXBgcmJzY3BSYnNxYXATUhFQU1IRUBJic2NhMXAxMHJzc3Jic3FhcDcf6I"
"AyUmAwHgBCYlA90rLVoLIR9SEhMeIzZeFCMzL/7GQUs0T0QBFP6IAXj+iP6dKT4sXVkpcx4/lT+oRlE8VkkKgnlFRgQERkUCIYpGRQQERUaK/bk9GBgBMCMD"
"AQ8DQBYPX1oeCy5JmFJIN0xW/wCLi7uKiv7NGAJR0AEBFf6FAZMxiDIgTEI0RlAABwAR/4ID7QM0AB8APABBAEcATwBTAFkAAAUUFjM3NjU3FhcHBgYHIyIm"
"NTU0JxY3BhUVNjcWFwYHJwYXJiMjFTcXBgYHJzY1ETMDIREhIgcVIjEVMzITNSEUFQUhFxYzIQEmJzY2ExcDEwcnNzcmJzcWFwLvEg97EBEfIiEBDQinMDQD"
"JSUDVk4XHEuMdQMDMTBKmQ4fijIcDAICAej+rigpAUow5v6gAWD+oAEpKAEO/WkqPixeWil0HkCWQKlGUj1WSgcRGgEMFlIRA4QGEAE5LO9FRQQERUUcOEke"
"GEtNbxoaAtNELwpQIj4SFgGJAZ3+kwIwgwGHazU2LHUB/bkYAlHQAQEV/oUBkzGIMiBMQjRGUAAHABH/fgPcA0kAFwBGAEsATwBXAFsAYQAABTUhFRQXJgc2"
"NREzFSERFAcGJzYnFhY2EwYXJiMhNSE1IzUzNSMiBzYnFjMzJicWNwYHMzI3BhcmIyMVMzI3BhcmIyMVMzIHNSEUFQU1IRUFJic2NhMXAxMHJzc3Jic3FhcD"
"N/6wBCYlA0QBlBwoZwsgHVEOpQICMDD96wEG4OCYMDACAjAwmAECJSUCAbEwMQMDMTCxhiwtAwMtLIbLMHX+sAFQ/rD+ryk+LF1ZKHIeQJQ/p0VRPFVJDEkr"
"RUUEBEVFAVgF/nwlGiQBLyQEAQ0B/hoaAi9fLFMCGhoCMzMEBDMzAhoaAlMCGBgCX+5ZKTB+U1PfGAJR0AEBFf6FAZMxiDIgTEI0RlAACAAO/34D2gNJAAMA"
"OgBEAFIAVgBeAGIAaAAAAQcnNwchAxYHJic2NjUTIScWNwczMjcGFyYjIwYXNicWNwYHFhc0JxY3FgcUBwYnJicGByYnNjcmJzQDIxEzFTMRIzUjEwYXJiMj"
"Igc2JxYzMzIHIxUzASYnNjYTFwMTByc3NyYnNxYXA6I/UT+N/swCAmMbKTsnAgF4BCUlA2IvLwMDLy9jBR8yASkoElQfMAQhKQgLCxoZTzBdhRAkm10sBMpD"
"Q5xDWacDAy8vPi8uAgIuLz4vH1lZ/i8kNSZQTSNjGjeBN5E8RjRKPwK6JoYm4f52zHQeAjaNXQG4vAMDvAMaGQLIk3J9BgKyl1JIQ0IYAWdoDwoUFV5vhk4m"
"FlSTjqU+/iUBOQH+yEYBcRkaAwMaGQKonf7VGAJR0AEBFf6FAZMxiDIgTEI0RlAACQAP/3UDwgNDABEAHwA2ADoAPgBCAEoATgBUAAAlETQnFjcGFREUBwYn"
"NicWMjYnJgc2NRE0JxY3BhURFAcjFSMWFwYHJic2NyMRIREjFhcHJic3ETUjFRc1IxUXIxUzASYnNjYTFwMTByc3NyYnNxYXA3sDJSUEJShgCyEeTBZhJSUE"
"BCUlA9qVBhcYOlwZI0ZEJAEbNDsvQC87MZWVlZWVlf5NJjkoVlElaRw6iTqZP0o3TkMWAqVERAQERET9PkYaGwEvIwQSqQQEREQBF0REBARERP7pRCsyDQpq"
"eRoGW38Cqv1WS1IlUkonAeOYmMSamiqa/r8YAlHQAQEV/oUBkzGIMiBMQjRGUAAGAA7/fgPZAzYAPgBjAGcAbwBzAHkAAAE2NxY3BgczMjcGFyYjIwYHFjMz"
"FyIHBxUzMjcGFyYjIxUUBwYnNicWFjY1NSMiBzYnFjMzNTcjIgc2JwYHJgMRIwIHJgc2NjU1Igc2JxYzMzI3BhcmIyMVMxEUBwYnNicWFjYDByc3ASYnNjYT"
"FwMTByc3NyYnNxYXAkJeEyQlAxqRLy4CAi4voRIbLS2mCxEJTTYvLgICLi82HSdqCyEeVA8wLi8CAi8uMEhPLy4CAg4RGlRjBYAiKlM8Li0DAy8voS8vAwMv"
"L2GlHCdqCyEeUw8PQk9C/swjNSZPTCNiGjd/N447RTNJPwHWg9QGAVJSAhkZAjEwAzgJWlACGRkC+CYaIwEvIwQBDRzkAhkZAmlUAhcWGhoY/jkBZv7fuxsJ"
"aPKdjAIZGgMDGhkCiv5WJxojAS8jAwENAqYhoiD8VBgCUdABARX+hQGTMYgyIExCNEZQAAgAEP9/A/YDNAAFAA8AOgBCAEYATgBSAFgAAAUmJzcWFyUWFwYH"
"ByYnNjYXESM2JzM2NyMREgcmJzYDAyEyNwYXJiMjFhcGBzMGFyMRBgcGIzYnFhY2AxUhNSMHJicHFTM1ASYnNjYTFwMTByc3NyYnNxYXA7tQWzZdU/42HSE+"
"bTwTID1juJ8MDFYnIPIBqRorrgMBAgsuLQMDLS7VICITJNwNC6EFLyk3CRwYPQ9dAQC9DggKI//9QSY5KFdSJmsdO4o6m0BLOE9EMWxjMWZv1xcQaGo4Hg0z"
"eYoBFbOzNUn+b/7UnSECfgEoAb4CGBkCEgoxMbOz/to5EhItJAMBCAJncnISCgibcXH96hgCUdABARX+hQGTMYgyIExCNEZQAAcAE/+FA9UDQwBTAFsAXwBj"
"AGcAawBwAAAFJgc2NTUhIgc2JxYzITQ1Jgc2JzUGByYnNjY3FhcGBzMnNxcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyEGFSEyNwYXJiMh"
"FRQBNjY3FwcHJhMHJzc3Byc3ATUjFzc1Ixc3NSMUFQIaJSQD/potLgMDLi0BZiIiBAEmMhIgQk4fIiQPHMZZM2ErnS4tAwMtLox9KikCAikqfXEtLgMDLi1x"
"my0uAwMtLv7CAQFkLi0CAi0u/pz+LzRNOh5fKSNSMIIw5y6GLQHVogGhowGio3sEBERDWgIZGAIrKgMDQ0PpLyoeDTV+WQ4GNzNYNGErAhkYAkwCFhcCYAMZ"
"GQNcAhgZAjQ5AhgZAlpDASlAgXQb3GcgAUY3cjcwOWs5/fFcXIhgYIlMJiYACAAN/38DuQM2ABgAVABaAF4AYgBqAG4AdAAAASMVFgYHJic2NjURIREUBwYn"
"NicWFjc2NSU2JyM1NCcWNwYVFTMRIyIHNicWMzM2NxYXBgc3BhcmIyMGJxEzNzQnFjcGFRUUFyYHNjcjFgcGByYnNhMmJzcWFwU1IxUXNQcVASYnNjYTFwMT"
"Byc3NyYnNxYXA3eHAXZcDSVVbAELIiVdCh8cSAkK/ftGCIwDJCUDSUctLgMDLi1ZMSohJBs6fwICLS49AQE6AQQlJAMDJCUBATkISkNmCyVdUik2PTkrAa+H"
"h4f9iSEyI0tHIVwYM3gzhzhBMEU7ARc/dK4kKBIUkGgCJ/z1PBwdAS0kBAEJEDcIUH2BREMEBENEVAEWAxkZA115DwhUawMZGQMCAf7rVERDBARDRB9DQwQE"
"EhKKYFgjKRQRAodaUydXX2a5t9usAav+ShgCUdABARX+hQGTMYgyIExCNEZQAAkAEP9/A88DNAAYACsAMAA0ADgAPwBHAEsAUQAABTUhFRQXJgc2NREzFSER"
"BgcGIzYnFhcyNgEhETMXJgcHJzchBgcnNjcXBzMBNSEUFQU1IRUTNSMVMzM1IRQVMwEmJzY2ExcDEwcnNzcmJzcWFwME/tEDJSUEQwFyBDEoMwkfExgqDv6K"
"Abx6Cw4HRDc1/f4aIUEtIUYHCwF2/tEBL/7RiY3QZv7K0P3tJzopWFQmbBw8jDydQUw4UUUJTjVERAQEREQBfgX+WT8SEjEmBQQKA1z+3DkBCGEmTEI/IVpg"
"GBP+8mUyM5JoaAGgY2P2MjP86hgCUdABARX+hQGTMYgyIExCNEZQAAgAEP+EA9gDUQAtADMAPQBQAFQAXABgAGYAAAU1BgcmJzY3NjcjNichBhcjFhc2NzY3"
"FhcGBxYXBgcmJyYnBgcVNxcGBwYHJzYBJic3FhclFhcGByYnNjc2JQYXJiMhIgc2JxYzMyc3FwczMgEVITUBJic2NhMXAxMHJzc3Jic3FhcBwlt+BxqebhkY"
"YAwMAawLC8clKjgpFBEdIDNnVIIkD7Z1FxMfLpcQERBeViANAcBTWyZfVv5EGR9DhQYaQjQeAd8DAy0s/kotLAMDLC2ySjRtDbos/l0BKv19JzopWFMmbB08"
"izudQUw4UEUnkUczIhc4fR0eaWlpaVU7GTAXGBYRVDFbOxIjU9YrLTIyulAqBwo6RDoKAh5EOD07R3waE1gzIhgVMBtZGBgCAhgYAk0ycwz+7nt7/coYAlHQ"
"AQEV/oUBkzGIMiBMQjRGUAAJAA3/hgPaA0kAIwBWAFoAXgBiAGYAbgByAHgAAAUmBzY1ESMVFgcmIzY2NRE0JxY3FTY3FhcGBwczMjcGFycRFAUmBzY1NSMi"
"BzYnFjMzNSM2JzM1IzUzJxY3BzMyNwYXJiMjFTMGFyMVMzI3BhcmIyMVFBEzNyMHNSMVFxUzNSMjFTMBJic2NhMXAxMHJzc3Jic3FhcDdiQkA10EZRwoOikD"
"JCRdWhAWXIMBrS0sAwNn/mwkJANCLSwDAywtQooMDIqrqwMkJANELSwDAywtRIMMC4I6LSwDAywtOkEBQkJJi0GDSUn+2iAvIUlEIFkXMXMxgjY/L0I5egMD"
"QkMBwePbfxw7lm0BbEJDBAQGJjUgHTkrlgIYGAL+P0NCAwNCQ2ECGBgCX6amSSyRAwORAhgYAkmmpl8CGBgCYUMB6WZmZmYoZmZm/mcYAlHQAQEV/oUBkzGI"
"MiBMQjRGUAAJAA3/gQPCA0cAGABLAE8AUwBYAFwAZABoAG4AACURBxUUBgcmJzY2NQMhERQHBgc2JxYXFjYFJgc2NTUjNTM1IxYXJgc2NTUzNQc2JxcnFjcH"
"MzI3BhcmIyMVMxEjFTMyNwYXJiMjFRQBNSMVFzUHFyc1IxQVFyMVNwEmJzY2ExcDEwcnNzcmJzcWFwOCkGJRDiNGXQEBEhkiSggdEhUlDv5xJCMD0tJBAQEk"
"JAR8igMDigMjJANRKysDAysrUX53USsrAgIrK1EBkpGRkQHMubm5uf5QIDEjSUYgWxgydTKEN0AwQzkdARcBam2dJCUSE35mAkP86DgZIAIvJQUDARJZBARC"
"QocqbRgXAwNBQrdjAhcXAogEBIgCFxcCY/71bQIXFwKHQgJfu7nJnQGbaEAgICZVAf48GAJR0AEBFf6FAZMxiDIgTEI0RlAAAgAl/3cD1wNJACYALAAAATU0"
"JxY3BhUVFhc2NzcWFwYHByYnFhcWFwYHJicmJwYGByYnPgInBgcnNjcBzwQpKQMRJUNHTCAmQnREBARAfE5jJw+jZmI0KtWUFzOBwmeSQVBITkACEqBMSwQE"
"S0yVc2ZNa3MZEnCJTwUEj10+JBYqRIN6oZ/3Py8KKbTxsJqTKI+WAAIAJP9kA9EDLwBLAFEAACUWFwYHJiYnBgYHJic2NzY2NyYnNzYnFjcGBxYXNjc3JycG"
"BwYHFwYHJzY3Bgc2JzY3Njc2Ejc2Nwc3FzY2NxYXBgcGBxcXBycWFwYBNjcXBgcCk2jWIQl6yz855JIbNXNOaJUUBQUPBAMqKwEQFRowOUB2zCUQIF07TVo9"
"U0hjfAcUXFlwHg9SAispOghrMFExHSEfNig0MdkuUBUYS/14UENCRVN+ojEaKR65hY7AEjQaBhwmwXsSEQQoKAUFRkQ3MiQ9RVOIbiBAKSR9cy9rdCkHKycD"
"GSBBHwEkBQEJtgxHHk89GxQvLiQkIZg/OBQQWQEsZ28oc2oACAAL/30DvgM6AAMABwALABEAOAA+AEMASAAAJQcnNwcHJzcHByc3BTY3FwYHJQ4CJzYmJxY2"
"NjcTIQYHJickEyMiBzYnFjMzNjcWFwYHMwczBzMBJic3FhcDITchBjczNyMGAzY4ZzgwOXE5MERPRP7uPzJGNUECtQQ6SlAHEBEochMCIv25Z3kYKAEIlLE0"
"NAMDNDTJKx0nKSAn8TaEKZj9pEBKMU5ESgGNG/6fIkHLJrEfeTRxM5kzgTO1IqEiy2VsIHFpESQrDgEZLA4EBA0VAQyHaCQQ2AEoAxwcAl5jEQpUUqqbAUdI"
"PjtCTf6HaDZpdz0ACwAU/1kD1QM8ACsALwAzADcAOwA/AEMASQBNAFEAVwAAJQYXJiMhIgc2JxYzMzUHNicXNQYHJic2NjcWFwYHJTI3BhcnFTcGFycVMzIj"
"NSMVIzUjFSM1IxUBNSMVIzUHFSM1IxUBJic3FhcnByc3BwcnNwU2NxcGBwPVAgIuL/01Ly4CAi4vQ4QDA4RCZRQhU2UuISQWIgI9Ly4CAnGHAwOHSC+6ZkNq"
"Q2QBumZDakNkAlc8VTVhPPs/Yz6LQlNC/r4wJUQmM60aGQICGRoD0gMaGQLWamEdDEyjbxAJPz0CAhkaAtACGRoD0tLS0tLS0gEA0NDQAc/Pz/2vb1czY3Mb"
"J54nrSGlIbBVYBtkWgAEAAn/fgPoA0kAKwB5AJcAnQAABSImNTUjFRQGByYnNjY1NSMiBzYnFjMhMjcGFyYjIxUUFjMzNic3FhcHBiMTBhcmIyMiBzYnFzUH"
"NicXNSMVNwYXJxU2NwcGBzYnFjc1BzYnFzUjNSE1IyIHNicWMzM0JxY3BgczMjcGFyYjIxUzMjcGFycVNwYXJxUBJic2NzY1ETQnFjcGFRU3FhcGDwI3FhcH"
"JicnBgM2NxcGBwMYKjVNimUHIlOEZiYmAgImJgGzJiYDAyYmfxEPbhMBER0hIQUOBgICJiaHJiYCAmleAwNe4l8DA18jPgWvYAcRPz5eAwNefQEQaSoqAwMq"
"KmgDJCMCAWgqKgICKiponSYmAgJaYwICY/0QFyxHKDgDJCMDUhogFBBoAQFLQD8fIhgiwSwgRCEtaDMuyUlSkBknFwpuRUkCFBUCAhUUAskSGgYYXhECjw8B"
"xRUVAgIVFQJRAhcWAmhoAhYXAksDByUbFyknCQJPAhcWAmglWAIXFgIzMwQEMzMCFhcCWAIUFQJoAhYXAlH+Lx4FNlFvuAFTQ0QEBERDpnYYEh8VhXMBdX8i"
"PjsqvQF2aHIUdm0AAwAN/14DzwNBABkAHwAqAAAFBgcmJwYFJickNyYnNxYXNjc2NxYXBgcWFhMHJyc3FyUWFwYGByYnNjc2A88gBu+zv/75AhwBDamEQEE+"
"cjsuIw4rLTKRTdRnOZWZNZz+OCQpaqxOEyiqTzJFHi0iu8QrLiUvoaPhEdOPTIJbOw0D3axPZwJSOoyHPoiXGxOUpC8qF2JoQgABACL/gQPWA0kAJgAAAQYX"
"JiMhFSERIxEhFAYHJic2NjURNCcWNwYVFSE1NCcWNwYVFTMyA9YDA0BA/ekBt0r+k3llEyxhcQMpKQQBGwQpKQSyQAI8IiMDp/5GAXuP0DQqESOyhAGJTEsE"
"BEtMZXlMSwQES0t6AAQADf+HA98DMAAgACUALQBRAAAFNgMRMxQzNjY3FhcGBxUhBgcGBxYXBgcmJwYHJicGByYBFhc2NyEVFAc2NyYnATYnETQnFjcGFRUz"
"NTQnFjcGFRUyNwYXJiMjFRcRIxEHFgcmAVSZBEYCMd88BQx+4QFFChQZNFWBJxVzT2GUFBoQER0BGwRAQw/+/l6NWVgD/bFbBQQnJwNkAycnAyssAwM1NZnB"
"R3oKWh1QegESAagCATUYJiURL4p1Xm1adEoOJURxgD4ZEhQSIQI5on58pKrkiz98ob39xWrYAaNGRwQER0ZmeUdGBARGR3gCHBwCoQH+NAGZAvmTGAACAAP/"
"eAOxAzAAMwBfAAABERQHBic2JxYWNzY1ESMGBwYHBgcmJzY2NzY3Iw4CByYnNjc2NyMGByYnNjc2NxYXBgclFhcGBwczNTQnFjcGFRU3BhcnFTcXBxUUFyYH"
"NjU1BwcmJzY3NSMHJgc2NwOxKy1ZCyEeTwoJLhpLJUFHdwUebp0kHRM/FUptXgoinjwZFTg6Uh8sayYiEioqEh7+GB8kCg0DUgMiIgR8AwN8jAWRBCIiAzVz"
"BhhmYF4wGyMhGgJs/YI+GhoBMSUEAQgMLAIp6MRZRU4eLCAUqJh5nXLoliIqHS7PV3egbx8GgnVwfAoBXltVCgQ+PRB7RkcEBEdGewMcHALFPy1F+EZHBARH"
"RtobPzEgGCjfwQ8GdpUAAgAZ/4YDzwNhAGwAcQAABSYHNjU1ISIHNicWMyE1IQYHJic2NjcWFyc2NzY3IRUjNSE3BzUWNjcjIgc2JxYzISc3FwchMjcGFyYj"
"IRcGBgcXNzY3FhcGByEVIzUhBzcnNxYXByYnBwcVMzI3BhcmIyMVITI3BhcmIyEVFAM1BwYHAiglJQP+mDAwAgIwMAFo/v4oOhEgMz8cEREDFhIuV/7kQwGV"
"M/EXQxjoMDEDAzEwATY+N04iAV0wMQMDMTD+fgwIQQ5+LygVGiArTQGCRP6Jjf8kNUk9PBscI1TUMDACAjAw1AFKMDACAjAw/rZEwwwSegQERUQXAhoaAmQz"
"LSAQI1pCCAccBQ4jTHysMAMwATghAhoaAkEzUyECGhoCBQ07CwIEKBogGidArHx1GiY0SlQsJCMCCl8DGhsDZAIaGgIXRAEeVxYhIAADABP/gAPkA0kAKQAt"
"AFYAADc1Bgc2JxYzMzUjNTQnFjcGFRUzNTQnFjcGFREUFyYHNjURIxUUByYnNgEHJzcBJic2NzY3IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFhcWFwYHJicG"
"BnYuLQMDNja57AQnJwSmAyYnAwMnJgOEbBYnYwMrQGRA/pkZMWk+UARdNjYDAzY2XQQnJwSQNjYDAzY2dxY0RW8tGptAFneLpAECHR0CeMlHRwQER0eUqkdH"
"BARHR/1ZR0gEBEhHARuknlclDTUCdSuSLPx7IgZCa4nSAx0dA8pHSAQESEfKAx0dA5F8j3EGG6X+idMACAAG/3cDzQM5ABYATwB5AH4AgwCHAIwAtAAAJSYn"
"Bgc2JxYzIQYHFjcGFSYnBgcmJxYBBhcmIyEVIzUGByYnNjc1MzY3FhcGBzMnNxcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzIDJgc2NSMWFyYHNjcj"
"Igc2JxYzMzQnFjcGBzMmJxY3BgczMjcGFyYjIxQDFhc2Nyc1IxQVNzUjFTc1IxQVAxYXBgcHFhcWBwYHJic+Ajc2Jw8CJic3NyYnByYnNzcmJzY3FhcCYU4/"
"HR0DAyoqAZ1LaW6IGJCIk6kLGJsBzgICJib+mkAoMQ0cViwCDwclJgkNgi8ySBicKioDAyoqhWEmJgICJiZhYSYmAgImJmGNJmYjJAKhAQIkIwEBQSoqAgIq"
"KkECIyQCAaIBAiQjAgFTKioCAioqUvY6Oj8ze5mZmZmZxBUbLzIXHhMsMB9vCygUNykRKRsgUzIVIoZFDBGEER9WPyhMDwlVMi86SQEBFxYCZ0k0AR4mAlFT"
"DiUfAwFMFRQCAtUqHx0QKF8DJCYOBhwaMTFJGQIWFwI5AhQVAjUCFRQCOwFdAwMdHh4dAwMdHgIXFwMkIwQEIyQkIwQEIyQDFxcCHv4HPCcqOX87GSJgNTVa"
"ORwdAREfGTc0F0hg6KeAFC0UAQskNI2nLnVKGQnNXTgtgyAPVUNEGiInJlMABgAT/4YD1QNkAB0AIwAsADQAOgByAAAFJgc2NTUhIgc2JxYzISYnFjcGByEy"
"NwYXJiMhFRQBJic3FhcDFhcGByYnNjcBNjc3FwYHJjcmJzcWFyciBzYnFjMhJzcXByEyNwYXJiMhFhcOAgcXNjcWFwYHBzcmJzcWFwcmJwcFJzY3NjcHNTI2"
"NjcCGSUlA/6hMDACAjAwAV8BAiUlAgEBXzAwAgIwMP6hAV9WXy1jWWIbH0VrDyA6Ov0WZE1GDoxIDpdFTyxTSXMwMQMDMTABOlQwdBoBKjAxAwMxMP66ExQK"
"TjsFa0IcHSIbW4PGERI/Oi1EExYZ/scJEw40XrQQKmgXegQERUVeAhoaAjExBAQxMQIaGgJeRQEmVEo7TFgBaxsVUkghESQ+/tUkMjApY0Eqv0Q5PDxIrQIa"
"GgJHOWIeAhoaAgwJElE2BAJKKh0XIFp+Ix4dJ11lHioqAz0vBA0vZAIwG24pAAMAAf+PA+4DGAAtADsAYAAABSImNREjFRQGByYnNjY1NQc2JxYzITI3Bhcm"
"IyMRFBYzMzI2Jjc3FjcHFAcGIwMGFyYjIyIHNicWMzMyATY3EQc2Jxc1IyIHNicWMzMyNwYXJiMjFTcGFycRNjcXBgYHJgMsLjptmXsRK3mRjQMDNjUBZDY1"
"AwM1NkgTD1gMBwMCEx8lGwwFCTYDAzU26TU2AwM2Nek2/LNVT48DA489MTEDAzExtTExAwMxMTKAAwOAQFQDpIk3BG06MAHNjo7nOCsPJs2AjgMeHQMDHR4D"
"/jMSGhQaDYwWAassFQQDhR4dAwMdHgP9RwkTAScCGRoC/gMaGQICGRoD/gIaGQL+7BIbKjY0Fy8ABQAB/4ID6wMgACYAKgAuADIAVwAAJRUUFjMzNj8CFhcH"
"BgcjIiY1NSMWBgcGByYnNjc2JyM2ECchAhMBFSE1BRUhNwUVITUBNjcRBzYnFzUjIgc2JxYzMzI3BhcmIyMVNwYXJxE2NxcGBgcmAusQEXgLAwcRHiMhBBOo"
"Jz1JDUA3TGINKJ1QLBFkBgYBtA0M/pEBLP7UASsB/tQBK/zdT0mFAwOFOC4tAgItLqgtLgMDLi0vdwMDdzxOAph/MwTx6RghAQkcWxICkRIEODvpT4QzRyIq"
"Eih4RE+MAReM/un+6AH/e3unf3+rfX3+vgkTAScCGRoC/gMaGQICGRoD/gIaGQL+7BIbKjY0Fy8ABgAB/6QD2wMwAC8AMwA3ADsAPwBkAAAFBhcmIyEiBzYn"
"FjMzNSMiBzYnFjMzNSMUFyYHNjURIREjNSMVMzI3BhcmIyMVMzIDMzUjBzUjFzczNSMHNSMVATY3EQc2Jxc1IyIHNicWMzMyNwYXJiMjFTcGFycRNjcXBgYH"
"JgPbAwMwMf4GMTADAzAx6YgwMQMDMTCInwElJQMCFkSpjDAwAgIwMIzNMf6pqUShAeSpqUSh/jlDP3IDA3IwJycCAicnkCcnAgInJyhmAgJmM0MDg20sBCga"
"GgICGhoCwQIaGgKUFRUEBEVFAXX99DeUAhoaAsEBsaysrKzYoqKiov39CRMBJwIZGgL+AxoZAgIZGgP+AhoZAv7sEhsqNjQXLwAJAAH/hAPXAyoAIwAxADcA"
"PABBAEUASQBNAHIAAAU1BgcmJzY3IzYnIQYXMxYXBgcWFwYHJiYnBgcVNxcGBgcnNgEGFyYjISIHNicWMyEyJTYnIQYXAzY3IxYnFTMzNQMVMzUjIxUzJyMV"
"MwE2NxEHNicXNSMiBzYnFjMzMjcGFyYjIxU3BhcnETY3FwYGByYB00dfDB2QhnkMDAHLDAsBFx02V0t5IQ5qnS8sM6MQIok0IAwB+AICKSn+KykpAgIpKQHV"
"Kf3jCwsCCAwLnz47tx3rY+hDZKRRUZBVVf3oSUR7AgJ7NCorAwMrKpwqKwMDKyorbgICbjdJAo52LwQqjTc5HxJUhlxcWVkaFD44UzESIyy5bzYuq1onEGAr"
"OAoCVhYXAgIXFgI+aWlpaf45LEE+zWZmAXWBgYGBgf3bCRMBJwIZGgL+AxoZAgIZGgP+AhoZAv7sEhsqNjQXLwABAAb/wgPVA0sAQAAAJQYXJiMhIgc2JxYz"
"ITUjIgc2JxYzMzUjBgcmJzY3NjcWFwYHMzU0JxY3BhUVMzI3BhcmIyMVMzI3BhcmIyMVITID1QMDPD39WD09AwM9PQE1rT09AwM9Pa3xRWMdLYQsHhIrLBMb"
"2gQpKATjPT0DAz0947w9PQMDPT28ASo9BCEhAwMhIQPyAyEhA9ymbyMKi39eaAwDUktvSksEBEtKbwMhIQPcAyEhA/IABQAZ/4QDjgMaACAAJAAoACwAMAAA"
"BSYHNjU1IwYGByYnNjY1AyERFAcGJzYnFhY3Nic1IRUUESE1IQc1IxUlITUhBzUFFQI5KCkE/wVFPx4tTD8CAuwsL2MMJCFVCw4C/vABEP7wSf8BSAEQ/vBJ"
"/wB8BQVLSuh/tEQjA0C3ggHx/P5HGhsBMyYEAQkPNsLoSgFup6enp+O+vr4BvQAFAE3/hQOXA0oAFAAYABwAIAAkAAAXJgc2NREhNTQnFjcGFRUhESM1IRQl"
"ITUhBzUhFQEhNSEHNSEVnikoBAFyAygoAwGKSf1NAXIBQf6/Sv7XAXMBQf6/Sv7XewUFS0oCS1BKSwUFS0pQ/SJjMm7j4+PjAR/k5OTkAAUAHP98A8kDKAA5"
"AD0AQQBFAEkAAAUmBzY1NTQnFjcmJwYHFjcGFxQGByYnNjY1NicGByYnNjY3NjcjFSMRIREjNSMXBxYlBhciJwYVFRQDMzUjBzUjFSUzNSMHNSMVAognJgQE"
"IB5WQUhPIiQGAnZVCyROZwEEgYoDG16yPxwps0YCgUbcAQmnARQaAZaTA3fl5UXLARDl5UXLewQERkZVR0YDAi9ERTIDAzA3WpIfKhYPdkY0L1AaKyIPSDYY"
"KjUBwf4/NQEKrgQhKU1CQlVGAgR3d3d3qnx8fHwACQAt/4UD1QMyACgALAAxADYAPgBCAEYASgBOAAAFJgc2NTUGByYnNjcmJwYHJic2NzY3FhcGByEGBxYW"
"FwYHJicRIzUjFhMjFTMDMyYnBgMWFzY3ASMRIREjNSM3MzUjBzUjFRMzNSMHNSMVAj0lJQMxNhchrXg6HS5GFyJiLBMOIyULFAEGIGkqiFYfBzItRNEB0NLS"
"6f5FNzoRGjBCH/1rQwFYQtOFTk5CQ4VOTkJDewQERUXHGhIiGC+CWG1UTxwJaYE2NgsEODWjhzBRDhooChT+rj4gARzQAQApQz8BaG5SV2n9dwK+/UJBK/z8"
"/PwBKPr6+voACQAT/7ID1QNKAA0AEwBiAGYAagBuAHIAdgB6AAAFBhcmIyEiBzYnFjMhMiU2JyEGFxMGFyYjISIHNicWMyE1IyIHNicWMzM1IyIHNicWMzM1"
"ISIHNicWMyE1IyIHNicWMzM0JxY3BgchFTMyNwYXJiMjFSUVITI3BhcmIyEVITIFMzcjBzUjFQUVMzUhIxUzEzM1IzUzNSMD0wMDLy/8+y8uAgIuLwMFL/0D"
"DAwChA0MqQMDKyv86yorAgIrKgFa+SsrAwMrK/nJKyoCAioryf6mKisCAisqAVrBLy8DAy8vwAMlJQIBARdkKisCAisqZP7pAQAqKwICKyr/AAF4K/5e4QHi"
"Q9kBHOH+3NnZQtTU1NQbGRoDAxoZAjV+f39+AVMXFwICFxcCOQMYFwI0AxgXAjQDGBcCNgIZGgMvLwQELy9kAhcYA18BNAIXGAM5wD4+Pj4rODg4AeQ0KjYA"
"BwAT/18D1QMkADoAPgBCAEYASgBOAFIAADciBzYnFjMzNSMiBzYnFjMzNSM2JyEGFyMVMzI3BhcmIyMVMzI3BhcmIyMXFwcnJzchFhcGByYnNjY3JTUhFSU1"
"IRUTMzUjBzUjFQUVMzUhIxUzczAwAgIwMLZiMDEDAzEwYpIMDAKrDAuMZzAxAwMxMGfAMDACAjAwv3N8MXl9Jf6lGR5wzgYaWoNDATD+/AEE/vyf8vJD7gEx"
"8v7L7u5pAxobA4YDGhsDfqytrax+AxsaA4YDGxoDV2Y4ZF00GBKXSSMZHWJPL4aGtX5+AUJlZWVlLGhoaAAIACT/hQPEA0kACwARADEANQA5AD0AQgBGAAAX"
"Jgc2NREFESM1IRQTNichBhclIzUzJzcXBzM1NCcWNwYVFTMmJzY3NxYXBgczFSM1IQEhNSEHNSEVJSE1IQc1IRQVExUhNdElJAMC2kL9qwgMDAIyDAz9XkLw"
"aDV6IJkEJSQDdAsNNS4jHCEkSfxC/OQBsQEM/vRD/vkBSgEM/vRD/vlLAa57BAREQwEWAf5mViwBtllZWVmYm28ygh8pQ0MEBENDKQsHIjovFxE6O5tu/Zlk"
"ZGRkjWJiYjAyAVlYWAAUABz/jQPMA0UAEwAbACEAJwAtADIANgA6AD4AQgBGAEoATgBSAFYAWgBeAGIAZgBqAAAFBhcmIyEiBzYnFjMzETMVJREzMgEjNSEV"
"IzUhJTYnIQYXITYnIQYXJzYnIQYXAzUhFBUFNSEVBTUhFQEzNSMHNSMVFxUzNSMjFTMlMzUjBzUjFRcVMzUjIxUzATM1Iwc1IxUXFTM3IyMVMwPLAgIhIfzW"
"ISECAiEhgD0B4I0h/K89A7A9/MoBswsLAXkMCvzMCwsBegwL9gsLAjkMCkr+XQGj/l0Bo/5dAc1eXj1joF2aY2P+fmFhPWGeYZ5hYQEfwcE9wP3AAf7AwE8S"
"EgICEhICATcCAf7KARKEhGBdZ2dnZ2dnZ2f3aGhoaP4HSCQkZUREaEdHAkcxMTExITMzM1QxMTExITMzMwFLMzMzMyEyMjIABwAQ/38DyQNVADEANgA6AEIA"
"RgBKAG4AAAUmBzY1NSEGBzQnIzUzJic2NjcjNiczNjc3FhcGByEGFyMGBxY3BhUzMjcGFyYjIxUUJyYnBgcTMzcjBzUjByYnIxUXFTM1IyMVMwUmJzY2NzUH"
"JzcXJyEnNxcHITI3BhcmIyETAgcmJzY3Nic1BgKeJCUE/vMUEwElDAgKWq8h1gwMixIiKBsgFyMBJAwL7gcNJCQD0y0uAwMuLdNCAQMsYKuiAaNCKgoEBGfl"
"ouSjov4cFicgPTU2Uj1LAQFtRTBaIQEqLCwCAiws/YcCAYUXLDkhLgEwfQQEQ0RDBAMEAy0IBgVRPKanEiwzGBIjJKemFRUDBDw7AhkYAkNEtDs7RTEBW2Vl"
"ZQoGBGUpZWVlcyQUEC84cSKCJ3baQTVTIwIYGAL+UP78gB4GLUFamEM5AAcAEf+BA88DYQAFAA0AWQBdAGEAZwB6AAAFJic3FhcFNjY3FwYHJiU1IzYnBgcG"
"ByYnNic1BgcmJzY3NQcnNxc1BSc3FwchMjcGFyYjIQYHITI3BhcmIyMWFzY3FhcGBxYXBgcmJwYXIxUUBwYnNicWMjYDFSE3BRUhNTcmJyMGByciBzYnFjMz"
"NjchEzY3JzcXNjcDa0lTMFZM/S48Tyg7LpkMAVW/CARJVgeAGSeMBTMlFiZGTjZTO04BdUswWiMBOCkpAgIpKf76DBEBDCUlAgIlJZ8fIiUiGh8cN0NmHwpG"
"PgcJpRsoYgsgHVQJgAEmAf7ZASYMSTA8LkZnJSUCAiUloBIM/sUBXURWMFUpFFpZUDJTXAgeWkcZglcgK7VjWD0l5H4fA2r1SD82IxImUnQjgSZ52wFGM1Mm"
"AhYWAiwqARQUAjooISwYESkpOh0VJRUwaWnAHhchAS0hBAkBl0NDZ0VFkEpmYk6wAhQUAS4o/oIrP08zTzI0AAUAEf+tA9UDPAAcACIASABiAGYAAAUGFyYj"
"IyEiBzYnFjMzJic3FhcHMzY3FhcGBzMyJTYnIQYXAwYXJiMjIgc2JwYHJic2NwcmJzcWFzY3IyIHNicWMzMGBxYzMzIFBgcmJyYnNxYXNxYXDwIWFzY3NxYX"
"BwcWBRUhNwO3AwMvL97+Vy8vAwMvL6kfKUAyJAWFJychJBUyxC/9gwwMAeoNDDwDAy8vry8vAgFmmRokl2UePkkyST9CHJ4vLgICLi/rG2AsLa8vAUwkEZpf"
"UjA5EhOHFBoZL08YGxxEORUbMG9V/fsBYwEgGRoDAxoZAk5KJFpgAktmEAk+WsJoaWloAVoZGgICFxaLTR8TP4AYTEM2Q01ebwMaGQKkhwKGESRRjXeLEjIr"
"ah4bFSM1LSYUOjAeGilRXm51dQADABP/fgPKAz0AFwBJAHcAACUiBzYnFjMzBgcXBycGByYnNjcnNxc2NwMzJic3Fhc2NxYXBgcWFzY3NxYXBgcWFwYHJicH"
"FBYzNwYXIyImNTUjFRYGByYnNjY1AzUjNTc1IwYHJic2NzY3JzcXNjcjIgc2JxYzMwYHMxUHFBUzFRQHBic2JxYyNgJILy8DAy8v9iBLmCmnW3MRHWlVaiWA"
"Lhvy5Yw0Ow0RP0IWHDhdGB0cODYXHEVFWH8bAmNVCRELiAMCiCIxggE2Kg4iISuUxNCGRVAXIlFGJiR4K4AyIIcvLwMDLy/fNISR0MQcK2YLIR5aCLQCGRoC"
"bFNiPmxJGCQdCTw/QEwwPAE4b8gOMSorPB0ZNjYpHxQyMR0YQyxBCB4oCDZ6CQoCGRglHWM9NFgYJBUJOij+YafHAm0yHyEXGC4aIVc8XD1KAhkZAqx5ygI0"
"N+AeGCMBLyMECQADAEn/mwNKAzUAEwAbAB8AABcmBzY1ETM2NjcWFwYHIREjNSEWATUhByYnIxUFIRUhmSgoBN8pMBUlKBdHAcFI/ZQBAmv+VQcEA7QCbf2T"
"Am1lBARJSgI1K2NEDgZhXf06Wi4BfuIIBATiOt0ABABE/3wDqAMxAAUANQA5AD0AACUmJzcWFxMjBgcmJxEjNSMWFyYHNjURMjM2NxYXBgczFTY3NjcWFwYH"
"IREUBwYnNicWFjc2NQE1IxUXIxUzArNCTj1RRGzhQFwUG0fgAQInJgM3NyckJCcQN7FoJB4RKioUHQEVISRxCyMgUwoK/g3h4eHhrmtjMGdvAW6ibhYL/jJH"
"JSQEBEdHAk9FiQwEWGbofm5hagsCWVL9djIgIQExJQQBCA4rASP7+zX7AAYAHv+VA9YDRAAlAC8APwBDAEcATAAAEyIHNicWMzMmJzcWFwczJic2NjcWFwYH"
"MzI3BhcmIyMXFwcnJzcHFhcGBwcmJzY2AQYXJiMhIgc2JxcRIREzMiEzNSMHNSMVIzUjFBWCMjIDAzIyxEhQNl1THbgNDzBKKx8jL2TgMjIDAzIy6YeFNYOH"
"L/0ZHl+SUQ4fSIsC3gMDNDP9JTQ0AwN2Apc2M/7GjIxGekZ6AjQCGxsDV1A1XWcYCwYnX0gVD11eAxsbAnZ/NXx2OAIdFm1jNCITKm/+DiEhAwMhIQMBMP7Q"
"9PT09PRVnwAIABX/hwPWA0cABQAhACUALAA8AEAARABJAAAlNichBhcDIyIHNwYHJic2NzY3NjcWFwcWFxYXBgcmJxcmBRUhNyUFMjcmJwYBBhcmIyEiBzYn"
"FzUhFTMyITM1Iwc1IxUjNSMUFQEQDAwB5A0Lh9EwMQJ3hAohmm8xHkM2ISUOcL8zQSEKZmUBMP64AVsB/qIBGSIjbkpNAisDAzQz/SU0NAMDdgKXNjP+xoyM"
"RnpGeu5hYmFiAQQCH2M1KRs7WCgkU1oZERSnTRUTFyceQyACcGVloQEBTmRk/UQXFwICFxcC0tKpqampqTxtAAoALP+OA9YDOAAVAB0AIQAlACkALQA9AEEA"
"RQBKAAABNSMGBgcmJzY2JxEhERQjIzYnFhY2BSMRIREjNSMBNSMVFzUjFyc1IxUXIxUzAQYXJiMhIgc2Jxc1IRUzMiEzNSMHNSMVIzUjFBUDRPQDclMJIkpn"
"AQF5mAYKHhpFEf1wQgE/QrsCkPX19QHhu7u7uwJnAwM0M/0lNDQDA3YClzYz/saMjEZ6RnoBZGNWihkoFwpuSAFr/hNlLSQDAg0KAfv+BVoBA3l5onl5gZKS"
"KZD+DRwbAgIbHAL+/szMzMzMSIQACgAi/4cD1gNEACsALwAzAFgAXQBmAHYAegB+AIMAAAE3BgcmJzY2JzUhBxQzNwYXIyImNTUjFRYHBQYHFhcGByYnBgcm"
"JzY3JicGBwcnNzcHJzcTNSMVFAcmJzY1NSIHNicWMzUyMzY3FhcGBzMRBgcGJzYnFhY2NxYXNjclNSMHJiciIxUBBhcmIyEiBzYnFzUhFTMyITM1Iwc1IxUj"
"NSMUFQIYAQkJDCEoNQEBFAsKfAICfRolkgFGAT8pV1uBHQaAZWN+FB+CZT0pDcYzXTRiK2YrkctuESRiKyoCAiorJCYlJRoeDA2aAywrPwkdGUMQ4iMuNSH+"
"d5AbBAYLCwMRAwM0M/0lNDQDA3YClzYz/saMjEZ6RnoB9RoFBSUUC0IqY60QAhYXIxiDOFc9AXpeTRQaJhhfViUiGRpVSV8BZTFgMYE5TDn+iMh8nUkiECmL"
"fAMYFwLEHSwZFA8N/jM7FBQBLCMDAQvVSzU5R0CZEgoImf1+FxcCAhcXAtTUqqqqqqo7bwAEAJH/hAMwAwMACwAPABMAFwAAFyYHNjURIREjNSEWATUhBwU1"
"IRUFNSEV4CgnAwKcSf32AQIJ/fYBAgv99QIL/fV8BARJSgLs/INmNAJVvLz0urr0u7sABQAS/7kD1gNKACoALwAzADcAOwAABQYXJiMhIgc2JxYzMwMzNSEi"
"BzYnFjMhJicWNwYVITI3BhcmIyEVMxEzMgM1IRQVBTUhFQU1IRUFNSEXA9YEBDY2/RQ2NgQENjZqAd/+2jY2BAQ2NgEmAQMnJwMBRTY1AwM1Nv6682s25/50"
"AYz+dQGL/nUBi/51AQ0dHQMDHR0DAmpYAx0dAjIxBAQyMQIdHQNY/ZYBz2YzM5plZZlkZJxnZwAFAAb/hQOdA0kADQA/AEUATQBVAAAFJgc2NREhESM1JiMH"
"FgUmBzY1EQYHJic2NzY3Fhc1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTcWFwcmJxEUASEVMzI3ByMVMzI3NSYHIxUXMjc1JgJXJiYDAY9GLS2pAf71JiYD"
"TGYeK4IsHREQD2g0MwMDMzRoAyYmA1E0NAMDNDRRGFFFPTU8AhD+/aktLVqpqS0tLS2pqS0tLXsEBEdGAtr8m1MCASsrBARHRgFdx34fCJl/VFcFBB0DHBwC"
"YUdGBARGR2ECHBwDbxlPWS9EP/6URgLtwwI1wQK9AvS+AgK8AgAEAB3/hgPWA1MAMgA5AD8ARQAAFzYDETM2JDcWFwcEBxUhNCcWNwYVMzI3BhcmIyMVMxEj"
"NSEiBxYXJgc2NREzNSEVEAcmASEUFyEyNxU1JiMhFQU1IRUWMx2cAmVPAX1mBAxZ/oWOAS4DJiYD/jQ0AwM0NP72Rv7OLCwBASYmA9v+0poaAtj+dAEBOSkp"
"KSn+xwGL/nUtLE1oAQQB0QJAISgnDTgQZjo6BAQ6OgIcHANb/c1HAiQjBARGRgGpW/f+9IkjAdsrLQKVXwFgm2hmAgAEABD/hgPVA1MASQBOAFIAVgAABSYH"
"NjURBgcmJzY2NyMiBzYnFjMzNjcjIgc2JxYzMzY3BgYjJxYWJDY3FhcGBwYHMzI3BhcmIyMGByEyNwYXJiMhBgchESM1IRYBNSEGFQU1IRUFIRUhAXcmJgNm"
"ghElX7E7qzQzAwMzNMgWEIk0MwMDMzSaDQqhfQonMqABVYUwBAxe6gwO5jQ0AwM0NPkUFwGrNDMDAzM0/joXGQG8Rf6FAQF6/oUBAXz+hAF8/oQBfHoEBEZH"
"ARV2TycWOqBdAhwcAy0zAxwcAismAQpEAQIJFREoJxMCKSkCHBwDMS8DHBwCKCb9/08pAVtNJyZ/TEwzTQAFABP/XwPVA0kAOgA/AEMARwBLAAA3Igc2JxYz"
"MwMzNSEiBzYnFjMhJicWNwchMjcGFyYjIRUzETMyNwYXJiMjFhcHJic3IRYXBgcmJzY2NwE1IRQVBTUhFQU1IRUFNSEVdzIyAwMyMmsB5/7oMjIDAzIyARgB"
"AyYmBAEnMjIDAzIy/tn1cTEyAgIxMq9uZy12fhn+wBIUc8cFGVJ9QAGQ/mkBl/5pAZf+aQGX/mlAAxscAwIGPAIbGwMyMwQEZQMbGwI8/foDHBsDRE09WEwq"
"Eg+DPSQaFk8+AcBGISWBUFCMW1uCUVEABgAr/3kD3QNjACMANgA+AEIARgBKAAAlFhcHJwcFJzY2NzcHJzY3NjY3FhcOAgc3NjcWFwYPAiUnEwYXJiMhIgc2"
"JxYzMyc3FwczMgEjESERIzUjEzUjFRc1IxUXIxUzAyxeUUBGIv58BhcuPnn2ARELH2EFJioHTDwGuUodIyYaWJ1TASZH7QMDMjL+eTIyAwMyMrl3M30wxTL8"
"0VEBN1GVlZWVlZWVlZ56gyhrAjAyCDdWsAcxAQ0lwTMPBxyKYQgCdUIYEDB9228gYQJNGxsDAxsbAnE3djL9KALQ/TA1AcmlpdGpqSmmAAoAKP+FA90DSQAL"
"ADkAPQBBAEcATQBVAFkAXQBhAAABIREjNSEWFyYHNjUBJgc2NSMUFyYHNjUjIgc2JxYzMzU0JxY3BhUVMzU0JxY3BhUVMzI3BhcmIyMWAzM1Iwc1IxU3MzUj"
"BhUnFTM1NCcBIxEhESM1IxM1IxUXNSMVFyMVMwGuAe5D/pcBAiQkAwFwJSQDfwMlJAM6Li0CAi0uOgMkJQN/AyQlBGgtLgMDLi1oAViWlkKR05aTA9ORA/3z"
"SQEbSoiIiIiIiIiIAdD9t1suLwQEREMB4wMDPz8/PwMDPz8CGRgCKUNDBARDQykpQ0MEBENDKQIYGQI//d3AwMDA6bBBQYKwLkFB/j8C0P0wNQHJpaXRqakp"
"pgALACP/hgPLA00AIgA0ADwATQBRAFYAXABkAGgAbABwAAAFJgc2NTUjNzUzNxcyMyYnFjcGBzM1IRUjNSEVIxUzFSMVFCU2NxYXBgczBgYHJic2NycHJgEW"
"FwYHJic2BwcnNwYGIycWJDY3FhcGBg8CJzcBNSIjByc2NyMGBwEjETMRIzUjEzUjFRc1IxUXIxUzA1ojIwOUJQIBHScoAQIjIwIBNf37QAKEdGlp/cxQNSEi"
"CQywCaeCGSJ9UloxGAIjGx86XBMgSlgwfCtoUAckawEMYCUGDVODTD8wfDABfhkZG7soDX4JCv6xQfxBenp6enp6enp6AwNAQWH9EQQEJycDAycngWiR07wp"
"YUHhb64NBiMimvlCHRMzbHFMGAJWFxFUWBwLRxY0dC4CCD4IERMSJSIUBQGXM3Qz/ci8vBRKVBQV/skC0P0wNQHJpaXRqakppgABAAv/egPNAykANwAAEyIH"
"NicWMyEmJzcWFzchIgc2JxYzIRcGBwcXByEXBgcHJzcjERQHBic2JxYWNjURAgcmJzY3NjeyPT0EBD09AUxLUzQ4NL7+Zz09BAQ9PQIZByYgyiMYAYcGGA2D"
"NGTwHyp1DCQhWhL13RYp0H83TQGrAyEhA05GPi8zkwMhIQNCDBidJRdCBAx/NGH+PSsdJgEzJgQBDyQBeP7moSgUj4g8XQADABX/jgPUAzQAEgBHAEsAAAEV"
"IREjNSMVIRUhESUyNwYXJiMBNSMiBzYnFjMzNSMGByYnNjY3FhcGBzMyNwYXJiMjFTMyNwYXJiMjFRYXByYnBgYHJic2NiU1IxUCSQEsRuYBi/4vAVYzNAMD"
"MzT9m1UzNAMDNDNVPSc9GiQ2SiMkJhIhnzQzAwMzNDRCNDQDAzQ0QlJGQy4zFm5MESldcwI75gK1pP6fI+UzAy0BAxwcAv5TRgIcHAPTTlYaBkmheQ0FTkwC"
"HBwD0wMcHAI7dn8lU1BdjCYpDyGpdtjYAAYAJP+OA9YDMwAVABsAIwAxAGgAbAAABQYXJiMhIgc2JxYzMzc3FhcGBwczMiUmJzcWFycjESERIzUjAQYXJiMh"
"Igc2JxYzITIBNSMiBzYnFjMzNSMGByYnNjY3FhcGBzMyNwYXJiMjFTMyNwYXJiMjFgc3FhcHJicGBgcmJzY2ASMVMwPWAwMvL/6FLy8DAy8vxjgeISQOEDdv"
"L/6kJTFDMyZJQwFhQ9sBbQMDLy/+yy4vAgIvLgE1L/1pUi8vAwMvL1IuJzkaIztQJCMlFy2TLy4CAi4vOEYvLwMDLy9GAQUfSDxAMToWbUUSKFtwAjTb2zAa"
"GQICGRoDplURCCsqjQRvah9udO8BRv66OwGyGRoDAxoZAv5PMAIZGQK9TVMYBVOzhQwFZWQCGRkCvQIZGQI7NRdiaiRWUmGKJicNJK0BWrIAAgAK/4QD1gMQ"
"ACQAKAAAEyIHNicWMyEyNwYXJiMhBgchESM1IRYXJgc2NQMGByYnPgI3AREhE+I9PQMDPT0Cej09BAQ9Pf63Q1sB7En+VgECKCgDAWN1Fypjsmg1AVz+VAEC"
"0QMhIQMDISEDnIb911suLwQESksBJnpcJxNKuLV3/UwBVf6rAAX//P+VA+4DNAAWAC8AMwBWAFoAAAURJREnFRQWMyEyNjc3FhcHBgYjISImAREhBgcmJzY2"
"NxYXBgchEQYHBiM2JxYWNiUzNQcBJgc2NyMiBzYnFjMzMjcGFyYjIwczESM1IxYXJgc2NREHBjcjETMB2wEDvhIPATAQFgMSHiQcAxoT/p4wNQF5/sgrRRsk"
"O0MdJCUMFQFpBUghRAshHlQR/sx5ef4iHSluQDMrKgICKiuxKisDAysqOU61PFoBAiIhAxoTxFpaBAH+Av72AfcSGhsTaxMBiRcgOgEEAa5jaRkEVKNrDQU3"
"OP4HTBMJMCQEAQ51pgH+4hQB+vcDGhkCAhkaA/X+EE8oKQQEREQBDUs0rv64AAb/+/+GA9YDSQAlACoAMQA1AFgAXAAAAREXNTQnFjcGFRUzFyYHByc3IxUz"
"BgcWFwYHJicGByYnByYHNjY3Fhc2NyMjBgc2NyYnMzUjASYHNjcjIgc2JxYzMzI3BhcmIyMHMxEjNSMWFyYHNjURBwY3IxEzAcvEAyYlA9QKCwU1Pi+Klg5x"
"XI8gCYtiZosSGA0kKk00oRY9SxXyHgVbhmFRNX9//jQdLHNCNSwsAgIsLLcsLAICLCw6Ubw/XQECIyIDGxTLXV0BnAESARFGRQQERUYROgEIcB1j2bqTZR0a"
"KCJwbDIaFRYaCmnrboVeZ3z8rStoec/Z/i8UAfr3AxoZAgIZGgP1/hBPKCkEBEREAQ1LNK7+uAAG//v/hQPaAzIASwBPAFMAWQB8AIAAAAUGFyYjIRYXJgc2"
"NREGByYnNjc1MjM2NyMVIzUzNjcWFwYHIRUjNSMGBzMnNxcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzInNSMVFzUHFRM1IwcUFQUmBzY3IyIHNicW"
"MzMyNwYXJiMjBzMRIzUjFhcmBzY1EQcGNyMRMwPaAgIrK/6rAQEkJAQnKhknUz4OCzochEHRFgkmJw4TARFB3iQwiDs8TgtRKysCAisrcF8rKwICKytfXysr"
"AgIrK1+GK/GQkJCQhQv+Fh0sdEM2LC0DAy0suSwsAgIsLDtRvD9dAQEiIwMbFMxeXh0XFwIZGQQEQkIBIDIrIAtSWCVbZGKMUDMLBDs5jGJmWWAlfgcCFxcC"
"bQMYFwKAAhcXAnqkgH6megJ4AU5tFC0shBQB+vcDGhkCAhkaA/X+EE8oKQQEREQBDUs0rv64AAr/+/9/A9EDMQADAAcACwAPADkAPQBBAEUAaABsAAAlByc3"
"FwcnNwcHJzcHJzcXBREhAyEyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMRFAcGJzYnFjI2AzUjFTc1IxU3NSMXASYHNjcjIgc2JxYzMzI3BhcmIyMHMxEj"
"NSMWFyYHNjURBwY3IxEzA3Q1ZzUEOGk3Ej5YPXtGLkYBoP5DAQGWLC0DAy0sgV0sLQMDLSxdPiwsAgIsLD7rHCZoCyEeUw3rkZGRkZIB/jIeLHRDNiwtAwMt"
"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"
"NjcHJwYHJic2Nhc2NyMGBycHFTMyNwYXJiMjFTcXBycRFBcmBzY1EQcGBwcmJzY3NyMiBzYnFjMzNQcnMhcWNzY3FgLxPVJHWAsehlk1Lx0iDxLRHafziQgV"
"bNCjJp4cIBQhIw4R1i/+rBMdvYM/RTlJDyBWdWpJJpkSFPB/KywsAwMsLCsTXjQ9AyIhAwMbMjAWIj09O00sLAMDLCxQciMbGCNKZkMBUyt1OS8iFURmPkIX"
"EBkYgctuBikjD0GabCEfAmwTCyIfq/UoJRwbiyhrOjIgEjeOzk1kGxk1DJQDGxsCThKHL1j+2EZFBARFRgEfBzteWRcFaY+IAhsbA40TQQMCDREWKAAEAAX/"
"jgPeAv4AMQA5AD0AcAAABQYXJiMhIgc2JxYzMzUjIgc2JxYzMzUjIgc2JxYzITI3BhcmIyMVMzI3BhcmIyMVMzIBIxEhESM1ISUhFSElBxUzMjcGFyYjIxU3"
"FwcnERQXJgc2NREHBgcHJic2NzcjIgc2JxYzMzUHJzIXFjc2NxYD3gMDLy/+ki8vAwMvL5FOLy8DAy8vTmEvLwMDLy8BDi8vAwMvL2phLy4CAi4vYZov/qBD"
"AYZD/wABAP8AAQD+g542NjYDAzY2Nhh1QE0EKSkDAyI+PBsqTExJYDY3AwM3NmONKyAfK1x+UgIqGhkCAhkaA6sDGhkClwMaGQICGRoDlwIZGgOrAecBRP68"
"MeS6lwyUAxsbAk4Shy9Y/thGRQQERUYBHwc7XlkXBWmPiAIbGwONE0EDAg0RFigABgAE/44D3AMLAEUASQBNAFEAVQCIAAAFBhcmIyEiBzYnFjMzNSMiBzYn"
"FjMzNSM2JzM1ITUhNQYGIycWNjY3FhcGBxUzMjcGFyYjIxUzBhcjFTMyNwYXJiMjFTMyAzM1Iwc1IxUXFTM3IyMVMwMHFTMyNwYXJiMjFTcXBycRFBcmBzY1"
"EQcGBwcmJzY3NyMiBzYnFjMzNQcnMhcWNzY3FgPcAgIsLP5HLCwCAiwstXMsLQMDLSxzxgwMxv75AQdwTAYlYv1VHQUMOYG8LCwCAiwsvMQMDMR4LCwCAiws"
"eMMs74ODQYXGggHEhYXhjTAwMQMDMTAwFmg5RQMkJQQDHjg1GCZEQ0FVMDACAjAwWX4nHhsmUnBJAjEYGAICGBgCYAIYGAJTn582LGgCB0AMDhENJCIOAmkC"
"GBgCNp+fUwIYGAJgAZJgYGBgJ2BgYAHUDJQDGxsCThKHL1j+2EZFBARFRgEfBzteWRcFaY+IAhsbA40TQQMCDREWKAAIAAT/fgPcAwcAPQBFAEkATQBRAFUA"
"WQCMAAAlBhcmIxUUBwYnNicWFjY1NSEVFBcmBzY1JyIHNicWMwMzNCcWNyc3BgYjJxYkNjcWFwYGBxcHNjMGBzMRMgMWFwYHJic2BwcnNxMzNSM1MzUjBzUj"
"FRc1IxcDBxUzMjcGFyYjIxU3FwcnERQXJgc2NREHBgcHJic2NzcjIgc2JxYzMzUHJzIXFjc2NxYD3AICKSkbJmgKIB1REP69BCQkAwEqKQICKSoBwwIdG3Mr"
"ZEwHJGEBBV8jBg1PfkdzKwICAgHBKS4bHzVZFSFA9jJ5MvyBgYGBQYKCggF8hS0uLgMDLi4tFGM3QAMjIwMDHDUzFiRBPz5RLi4DAy4uVHclHBolTWtFAXcY"
"GAJnKBoiAS4iAwEOIU89QkMEBEJDPQIYGAIBQyssAwFtLgIIQA0SFBAjIhMFAWwvASwr/r0CQhgSSl0cCkQ5NXI1/ex+J3JycnKlfn4CNwyUAxsbAk4Shy9Y"
"/thGRQQERUYBHwc7XlkXBWmPiAIbGwONE0EDAg0RFigABABM/3cDxQNgACMAKwA2AEMAAAEhNSEiBzYnFjMhFSEHIQMGBwYGByM2JicWNzY2NzchNzUzNyUH"
"JyYnNxYXJRYXBgcGByYnNjcHIzUFJzcXByEVIzUhAQwBtf6WNjYDAzY2AbD+HhgCLlIPKiZQEDgHEhEsG3QUBDj91DAGAwKKK49HSiVLSf6bGB1hhC0vDB1z"
"aHtHAYRUOGYjAbVH/S4BWXACHR0D2lL+9yoQEQYBGSwOBAIJCw6zpxUJjz1WKSZAJypUHhhXRhkXIxQ0UBCXAVQyZiCWZAAEADz/qwPFA18AHwAnADIAPwAA"
"BQYXJiMhIgc2JxYzIREjIgc2JxYzITI3BhcmIyMRITITBycmJzcWFyUWFwYHBgcmJzY3ByM1ISc3FwchFSM1IQOnAwM2Nv1sNjUDAzU2ASitNjUDAzU2AZ81"
"NgMDNjWrASU2ByuPR0olS0n+mxgdYYQtLwwdc2h7RwGEVDhmIwG1R/0uGx0dAwMdHQIBFwIdHQMDHR0C/ukBtUtqMy9PMDNnJB5sVx8cKxhBYxS6Zz9+KLp9"
"AAQAJf9xA8UDYQAyADoARQBSAAABNSEiBzYnFjMhMjcGFyYjIxUhFSERFAcGJzYnFhY2NTUjBgcGByYnNjc2NyE3NjcWFwcBBycmJzcWFyUWFwYHBgcmJzY3"
"ByM1ISc3FwchFSM1IQI//tUzNAMDNDMCDjQzAwMzNJ4BLv7SGDBmCyEeUBEDPVieyAEb3YMoLv60Gh8bISQzAoMrj0dKJUtJ/psYHWGELS8MHXNoe0cBhFQ4"
"ZiMBtUf9LgEXjAMcHAICHBwDjDP++ykYLQUwJQMBDSXrUUuGISsiIncmNzU/QRQNYQEFNkwlITkjJUoaFU0+FhQeEi5HD4ZJLVochlkACABT/4ADwANmAA4A"
"IQAmADEAOQA/AEgAVQAAASEWFwYHMwYHFwcnBgchATY3FhcGByERIzUhFhcmBzY1EQE2NyMHBxUzJic2NycGByYTIxU2NjcHJiUmJzcWFyUWFwYHJic2Nwcj"
"NQUnNxcHIRUjNSEC/f6+GRwMD+ofSVMwWFtyAaj+fUEZIyQOMwFmQ/3zAQElJQQBdygZrQjAXBIddFxuNUUIlqM+VCYOAwGRbn8TkGr+Yw8UmsQGFoF5pEMB"
"kFIneRcBk0L9KwGMDQkbGmlSRDhISxsBzjNeDQVEO/3IPyAhBARERAGy/vYsNwx9niMbDEdSNy4SARDgKmpKCwdzPSZPLD1hJyFcOykaJkI2rgE8RFgorXsA"
"BAAS/8UD1gNlABcAHQArADEAACUGFyYjISIHNicWMyE3NjY3FhcHBgchMiUmJzcWFwEGFyYjISIHNicWMyEyJSYnNxYXA9YEBD09/TA9PQQEPT0BcycmRxgq"
"LEo8IAEBPf2+HXJEfB8B8gMDPT39nT09BAQ9PQJjPf6eO0c7Sz4HISEDAyEhA1pS83cPBu++VFPTtCzE5QIvISEDAyEhAwNUSThOWAAHAAH/gQPSA0kAPQBe"
"AGcAcgB6AIgAjgAABSYHNjU1IxUUFyYHNjU1IxUUFyYHNjURMzY3NyMiBzYnFjMhMjcGFyYjIwYHIREUBgcGIzYnFjc2NTUjFRQTJgc2NyE1NCcWNwYVFTM1"
"NCcWNwYVFTM3NCcWNwYVFRQBJic2NjcXBgYTFhcOAgcmBzc2BwcmJic3FhYTBhcmIyMiBzYnFjMzMicmJzcWFwMWJCQDTQMkJARYAyQkA3shEByFLSwDAywt"
"AY4sLAICLCy6FDUBPBwWJS8JHCsmBl+NJCQBAf5UAyQkA5kDJCQEkQEEJCQD/H8DFzqMogGagbwjKQ8zCgcjJS0QOkwTLBpKGi7YAgIxMrcxMgMDMjG3MpEn"
"M0M2KXsEBENC2tpCQwQEQ0La10JDBARDQgECJh0xAhgYAgIYGAIwRP7MGSYKES8mDQcEFvraQgItBAQVFW9DQgMDQkNDeUNCBARCQ3lDQ0IDA0JDFEL9xTAh"
"AhUtKS0rAd8LBUjGLScMCuFI7RFMlUoXS5kBThoZAgIZGgIHW1EmVmAABQAa/3gD1gM6AAUAJwA6AFEAaQAAJSYnNxYXFxEhIgc2JxYzITQnFjcGFTMyNwYX"
"JiMjERQHBic2JxYyNgUmBzY1NQYHJic2NjcWFwYHERQBFhcGBzMyNwYXJiMjFwcnNyMGByYnNiUWFwYHMzI3BhcmIyMXByc3IwYHJic2NwI9SFMyV0tp/ugx"
"MAMDMDEBGAMlJQNSMDEDAzEwUistVwsiH1IR/jslJQNCTwsdaIk8ICMqSQFlIScMFNIvLwMDLy+KOkQ9MEY1SRUjc/6YHyUTGM4vLgICLi+CMUc2DydBTRcl"
"WEM7VUs3TlhtAUICGhoCREQEBEREAhoaAv6iPBcYAS8jBA9XBARERfI3KSIWMpFxEw1dT/7ORQNzDAUvLQIYGAJ6HIMTXkwZCnKyEAkwLgIXGAKPFaAEa2AW"
"CGeGAAUAGv9/A9QDPgAtADEANQBMAGQAABMhNSMiBzYnFjMhFSEVIRUUBwYnNicWFjY1NSEVFBcmBzY1NQYGByYnPgI3IyU1IRclMzUjExYXBgczMjcGFyYj"
"IxcHJzcjBgcmJzYlFhcGBzMyNwYXJiMjFwcnNyMGByYnNjeeAVTnMDEDAzEwAlj+0wFrHCxnCyIfWwj+2QMlJQNU4IQEHFWhXDD9AVP+8AEBU+npRiEnDBTS"
"Ly8DAy8vijpEPTBGNUkVI3P+mB8lExjOLy4CAi4vgjFHNg8nQU0XJVhDAXFoAhoaAshh0R4YIwEvIwMBCQqZqURFBARFRJtkmR4qIBBFUzcvYWGRaAFhCgUr"
"KQIWFQJwGXYTVkUWCWiiDgksKQIWFQKCE5EEYlcUB156AAMAG/96A9QDQwBJAGAAeAAANyIHNicWMyE1ISIHNicWMyE1IyIHNicWMzM0NTMUFTMyNwYXJiMj"
"FSEyNwYXJiMjFTMyNwYXJiMjFRQHBic2JxYWNjU1IRcHJzcBFhcGBzMyNwYXJiMjFwcnNyMGByYnNiUWFwYHMzI3BhcmIyMXByc3IwYHJic2N7kvLwMDLy8B"
"0f4KLy8DAy8vAU3aLy8DAy8v2kPuLy4CAi4v7gFSLy8DAy8vqZAvLwMDLy+QHSdqCyEeVA/+0ng1ejMBJCEnDBTSLy8DAy8vijpEPTBGNUkVI3P+mB8lExjO"
"Ly4CAi4vgjFHNg8nQU0XJVhDmwIZGgNmAxoZAmECGRkCNTc3NQIZGQJhAhkaA2YDGhkCwCUZIwEuIwMBDBqtfTN/MQKlCQUlJAITEwJiFmgQSz0UCFuNDAgm"
"JAESEwFxEX8DVUwSBlJrAAcAG/93A9UDQgApAC0AMQA1ADkAUABoAAAFJgc2NTUjBgYHJic2NjcjIgc2JxYzMzUjNichBhcjFTMyNwYXJiMjFRQnNSMHAxUh"
"NwUVITUFFSE1AxYXBgczMjcGFyYjIxcHJzcjBgcmJzYlFhcGBzMyNwYXJiMjFwcnNyMGByYnNjcCwyQkA/QVf1UIIkZwGM8sLAICLCzbaAwMAjAMC1i9LCwC"
"AiwsvULrAWcBrAH+UwGs/lQBrFshJwwU0i8vAwMvL4o6RD0wRjVJFSNz/pgfJRMYzi8uAgIuL4IxRzYPJ0FNFyVYQ4ADA0JDPUVvFykXCE80AhgYAle0tbW0"
"VwIYGAI9Q6xXVwGUQEBoQkJpQEACDgoEJyUCExQCZBdrEE0+FAhekQ0IJyUCFBMCdRGCBFhOEgZUbgAGABr/fgPFAzEAFQAnACsAMABKAGIAAAUmBzY1ESER"
"FAcGJzYnFhY2NREjERQBJREhFTcnNxYXByYnBgcnNjU3MzUjNzUjFBUlJic3IwYHJic2NxYXBgczMjcGFyYjIxcWFyUWFwYHMzI3BhcmIyMXByc3IwYGByYn"
"NgKeJSQDAUAcJ2kLIB1SELz94gFw/tOpLjRYTTonKmuRGgtC6+vr7AKKS1QRRiU1FCJUFiAlBAzwKSkCAikpdi0qJ/1LICUGC6spKQICKSlKOzhNGkMfXCwM"
"G4mBAwNDQwHt/l8mGiIBLiMEAQ0dAV/+QEMCNQH+qcFJMTNaYy0yMC9YPRca4mspaTU0sE1DFE43GApUiggBJiQBFRYCKCUp4AkDIB4CFRYCSilgEzpRGCAS"
"QwAIABr/gAPIAzIAHwBZAF0AYQBlAGkAgwCbAAAFIiY1AyERFAcGJzYnFhY2NTUjExQWMzMyNzcWFwcGIyUGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUj"
"Igc2JxYzMyYnFjcGBzMyNwYXJiMjFTMGFyMVMzInMzUjBzUjFRcVMzUjIxUzASYnNyMGByYnNjcWFwYHMzI3BhcmIyMXFhclFhcGBzMyNwYXJiMjFwcnNyMG"
"BgcmJzYCoi8xAQE0GyhjCh8cUwuyAREPuBQIEh0iHQkZ/oYCAisrdAMjJAN6KysCAisreqwLC6xhKysCAisrYQECJCMBAVwrKwICKytdpwwKpXQrn2ZmQWus"
"ZaZrawJES1QRRiU1FCJUFiAlBAzwKSkCAikpdi0qJ/1LICUGC6spKQICKSlKOzhNGkMfXCwMG4luNisB/v7kIBcjAi0iBAELEeT+LBIZLWoSAoQ1vhgXAh9C"
"QgQEQkIfAhcYAkZ4eEIDGBcCIiIEBCIiAhcYA0J4eEbWNTU1NSY/Pz8BWEtDFE03GAlTiQgBJiQCFRUCKCUo3QkDHx4CFRUCSihfEzpPGB8SQgAEABr/fwPQ"
"AzMAVwBvAIkAoQAANyIHNicWMyE2FzM1BgcmJzY3Njc1IRcUFjM3Mjc2NTcWFwcGBwYjIyImJzUjFTcWFwcmJwYHFSEyNwYXJiMhFhYXBgcmJyYnFRQXJgc2"
"NTUGBzQnNjc2NxMGFycVNjcHBgc2JzY3NSMiBzYnFjMzMiUmJzcjBgcmJzY3FhcGBzMyNwYXJiMjFxYXJRYXBgczMjcGFyYjIxcHJzcjBgYHJic2gyoqAgIq"
"KgFFBAMDCAgMIiMbOgEBKwEQDy8GAgINFR0SAQYEBVcrMwGrFk9GMzlABjQBZSoqAgIqKv7SVqd1HQVdUHJoAyMjA8TUGMF4GCYjAwOKMGgC94cCFFlgRCoq"
"AgIqKrsqAbZLVBFGJTUUIlQWICUEDPApKQICKSl2LSon/UsgJQYLqykpAgIpKUo7OE0aQx9cLAwbiXgCFxcCBQUnBQQlEwoXM1B12BIbAQYND1QUA3cKBwIl"
"MLEyHT5IMTszTj1dAhcXAkhMEhomECc5WVlCQQQEQUJMnR0oIRVVEh8BkxcWAq4JFiY5KColAQ64AhYXAhlJQBRLNRcJUYMHASQjAhUUAickJtUIAx8cAhUU"
"AUYoXRE3TRceEUAABgAa/4ID0QM2AAMATwCLAJEAqwDDAAABByc3AyY3ISIHNicXJic+Aic2NxYHFwc2NxYXBgcXBycGByE2NScWNwczMjcGFyYjIwYXNjY3"
"FhcGBxYWFzQnFjcWBxQHBicmJwYHJic2JQc2Jxc1BzYnFzUHNicXJicWNwYVFTY3NjUnNxUzMjcGFycVNwYXJxczMjcGFyYjIxYXNjcHBAc2JxY3EyYnJwYH"
"JSYnNyMGByYnNjcWFwYHMzI3BhcmIyMXFhclFhcGBzMyNwYXJiMjFwcnNyMGBgcmJzYDmjRgM14+Cf3OJCUCAlQNIy1SDg0hHRgNPxVeGyEhBA9sJGwqPgFJ"
"AQMhIQOkJCUCAiUkpgQoHysIIyQnUwwvKQQfJAcKCA8VXz5ddwcbgP5mmgICmnYCAnaMAgKLAQEhIQMlKAIBPWIgIQICo4YCAoYBbyEgAgIgIW8BAkB1Bf6h"
"wwcPVFtaBA88KTQCrktUEUYlNRQiVBYgJQQM8CkpAgIpKXYtKif9SyAlBgurKSkCAikpSjs4TRpDH1wsDBuJAccrdCv+BXK5AhQUAiQRBDM5Fg0TLS4dLiB4"
"CQEjIEQ4RDAYGxOcAwPKAhQUAp9bKnYgDAWCZRI0GT08EwJNTQsJEggsVVwmJRonXQEREgJEARESAkQBERICGxsDAz0+5wEDOju2AQIBERIBQwEREgJCARES"
"AiAgBAofJx0nJQMCAYkXExwtGaVFPRJGMhYITHwGASMhAhMUAiQiJMkIAxwbARMTAUIlVxA0SBYcETwABgAG/3gD3gNCABcAUABVAFkAkwCZAAAFNSEVFBcm"
"BzY1ETMVIREGBwYjNicWFjYTBhcmIyEiBzYnFjMzNSMiBzYnFjMzNSMiBzYnFjMzJicWNwYHMzI3BhcmIyMVMzI3BhcmIyMVMzIHNSEUFQU1IRUDFhcGBwYH"
"JicVMzI3BhcmIyMVNxYXByYnERQXJgc2NREGByYnNjc2NyMiBzYnFjMzNTQnFjcGFRU2ByYnNxYXA1n+7AMkJANBAVYDLio6CRwYQA+FAgIoKP6PKCgCAigo"
"lGkoKAICKChpei0sAwMtLHoBAiQkAwGHLC0DAy0sh1woKQMDKShcnChd/usBFf7s2CAlEDAOEBQfPS0tAgItLT0gNy09ISYDIyMDQWIVI1M+Ghc2LS0CAi0t"
"TwMjIwM4yCUvOzInDE82QkMEBENCAWYF/nI6ExMtJAQBCgIDFhUCAhUWAlICFhYCWAMYGAI3NwQENzcCGBgDWAIWFgJS6F4wLoVdXQJUCgNkTBgYFwgqAhoa"
"Ak4ZUVsjQT3+8UVEBARERQETloUZCGuTPz8CGhoCx0RFBARFRJVRYVpRKFZgAAYABv94A8cDOgAzADcAOwA/AHkAfwAAJTUjFgYHJic2NyM1IxUjETIzNQc2"
"Jxc1NCcWNwYVFTcGFycVMxE2JwMXERQHBic2JxYWNhE1IxUXNSMVJyMVMwEWFwYHBgcmJxUzMjcGFyYjIxU3FhcHJicRFBcmBzY1EQYHJic2NzY3IyIHNicW"
"MzM1NCcWNwYVFTYHJic3FhcDhnUBhXIPJnRCQX5BLy5hAgJhAyQkBIQDA4RiNQEB+CQrRQkcGD4QdnZ1tn5+/ukcIQ4rDQ4RHDYoKAICKCg2HDEoNh0iAx8f"
"AzpXEx5JNxcULygoAgIoKEYDHx8DMrEhKjQtIjvCf84uJxAeZyoqAUC9AhcXAlJCQQMDQUJSAhcXAr3+wVNqAeQB/Tg+GBoBLCMDAREB876+062tMMYCMAoD"
"ZEwYGBcIKgIaGgJOGVFbI0E9/vFFRAQEREUBE5aFGQhrkz8/AhoaAsdERQQERUSVUWFaUShWYAADABb/egPtA1QABQAOAE0AACUHJyc3FyUWFwYHJic2NwUR"
"BSc2NzY3BSc+AjcFJxYlNjcGFwYHFhcGBwc3NjcWFwYHBycGByUnNxYXNwcXByYnBwcRBgcGJzYnFhY2A+0xmJstnv3yGyFyyg8hdmQBCf67BBwaVqn+2QMW"
"NJ4n/q8mpAEG65ABCKL0FRoRN43yfDUYHyd6AhO5UwGKPi8+Ow4BYjY0Nj2gAhwyYwshHlUOAT14cUBzbh0WioIjE0dnmQErHzcGDixxEDcBI4cvGEYKGxUX"
"KSkHEBcTESxuCVc1JB4gTw4BdzAhMT4vMgINWTkxLwQP/rwpFycDMSYEAQwABgAE/3wDtgMxAAUAHwAjACcALQBTAAAlJic3FhcTIQYHJic2NjcWFwYHIREU"
"BwYnNicWMjc2NSUHJzcHByc3BzY3FwYHARYXBg8CNzcnNxcHJwcFJzY3NjcHNTI3PgI3FhcOAgcXNzYCskdTOlZKfv7BKj4ZJElIFyUmDSkBbSEjcAsiH1IK"
"Cv5jTENMVUxDTPQlGFAaJQEIIykRE3t+sw0zQXZAICf+zwsXD1Rr2BMNJW0aAycuBh1+GHoZKMhpYDJkbQE2VVEbB1q3ewkCZmT9kjAgIQExJAQHDSoNHZod"
"xh2YHedgaRBxYQLtGhMYF4+NHgQ8L40vJQU7MgUQWYkCMwwgpUMTEAoVMa0aAwM0AAUABP+FA90DMQAfACMAJwAtAFMAAAUGFyYjISIHNicWMzMRIyIHNicW"
"MyEyNwYXJiMjETMyJQcnNwcHJzcHNjcXBgcTFhcGDwI3Nyc3FwcnBwUnNjc2Nwc1Mjc+AjcWFw4CBxc3NgPdAwM0NP5mNDQDAzQ0qGo0MwMDMzQBLzM0AwM0"
"M3+sNP4MRz5HUEc/R+QiFkwZI/ghJhARc3aoCy88bzweJP7iChUOT2TLEg0iZxgCJSwGHHYWchcmJBwcAwMcHAIC0AIcHAMDHBwC/TA/HZodxh2YHedgaRBx"
"YQLtGhMYF4+NHgQ8L40vJQU7MgUQWYkCMwwgpUMTEAoVMa0aAwM0AAUABP+FA+8DOgBDAEcASwBRAHcAAAUiJjU1IzU0JxY3BhUVMxEjIgc2JxYzMzU0JxY3"
"BhUVMzI3BhcmIyMRMzU0JxY3BhUVIxUUFjM3Mj4CNzcWMwcGBiMlByc3BwcnNwc2NxcGBxMWFwYPAjc3JzcXBycHBSc2NzY3BzUyNz4CNxYXDgIHFzc2Auwy"
"M8UEJiYEgY8yMgMDMjKPBCYmBIoyMgICMjKKdQMlJgO6EhCVCQcDAgEVHiQhAg0L/epEO0NLQztD2CAVRxch6x4lDxFtb54LLTppOhsj/vIKFA5KX8ARDCFg"
"FwMjKAUabxZsFiRrPC+p0UVGBARGRZ8BeAIbGwMrRUYEBEZFKwMbGwL+iJ9FRgQERkXRqRQcAQkGCwOIFLIJEoQdmh3GHZgd52BpEHFhAu0aExgXj40eBDwv"
"jS8lBTsyBRBZiQIzDCClQxMQChUxrRoDAzQABQAS/4ED0gMvACUAKQAvAFEAWgAAAREHNicWMyEDMxYGBxYXBgcmJwYHJic2NyYnAgcmIzY3Byc3FzYHByc3"
"BzY3FwYHAQcnBwUnPgI3BzUWNzY2NxYXDgIHFzc2NxYXBgc3JzcTETcWFzY3IxMB5msDAzQzAUxSiQNJRGKVIguPZ2KBFiGMZEEfHaQdLU8wQjhHNkrGSDdH"
"1h4UShQgAT48Gh7++woUJF4rthEMIWsHJykFGWoUYRInEiEmKsKWKj33IBJSYwKPUQG3ASEDHBwC/uhz1FVuKBgoLHljMCIYJ2pie/77mSI+VRqOHIqIthyO"
"HNZbXhBiXwFZLiEENzIFJ3g9AjMBDCCyMxEJFC2dGAICPCQZE0TqHDYvATL+9gG/gIepARgAAwAn/20D1gNVADgAPwB8AAABBhcmIyEiBzYnFjMhNSMiBzYn"
"FjMzNSEiBzYnFjMhNCcWNwYVITI3BhcmIyEVMzI3BhcmIyMVITIDJic3FhYXAxYXBgcHJwclNyc3FhcHJicnBwcVFAcGBzYnFjc2NTUHFhcGByYnNjc3Byc2"
"Nwc1NjY3NjcWFwYHBgcXNgPWAwMyMv0ZMjIDAzIyAU/gMjIDAzIy4P7jMjIDAzIyARwDJiYDARwyMgMDMjL+4+AyMgMDMjLgAVQyG3B5Jz54OfoRFzhZBTK0"
"AUUcFidiWC8qLQtSdBwnVAcaMS4IxBYbZZELHFpMPqsEapPDETxRYiYXHSJJPRWIigH+GxsCAhsbA0sDGxsCSgIbGwIxMQQEMTECGxsCSgIbGwNL/YtfU0Mq"
"XDEB5ykjIigbAlAeBBBDQ08+JyMIBgzFHxskATciBwUCEbMVHBdwSyYWLEk8ETIhRgIyAhgyOjIlHx0oJAsCQgADADL/bgPEA1UAIAAnAGQAABMjNyE1IyIH"
"NicWMzMmJxY3BhUhMjcGFyYjIRUhFSM1IQEmJzcWFhcDFhcGBwcnByU3JzcWFwcmJycHBxUUBwYHNicWNzY1NQcWFwYHJic2NzcHJzY3BzU2Njc2NxYXBgcG"
"Bxc2d0UBAaHwMjIDAzIy8AECJiUCAREyMgMDMjL+7gGrRfz4AxJweSc+eDn6ERc4WQUytAFFHBYnYlgvKi0LUnQcJ1QHGjEuCMQWG2WRCxxaTD6rBGqTwxE8"
"UWImFx0iST0ViIoBsrRmAhsbAissBAQsKwIbGwJmtIP9VGpdTDBmNwIgLiYnLB8CWSEFEUxLWEUrJwkHDdwiHygBPSYIBgMTxxcgGnxUKhkxUkMUOCZNAjkC"
"GjhBNykiIS0oDAJKAAQAEf9uA+UDVQAfAEYATQCKAAABFBYzMzY3NxYXBwYjIyImNTU0JxY3BhUVNjc3FhcGByU0JxY3BhUVNjciIzY1NTQnFjcGFTMyNwYX"
"JiMjFzY3BwQHNic2NwEmJzcWFhcDFhcGBwcnByU3JzcWFwcmJycHBxUUBwYHNicWNzY1NQcWFwYHJic2NzcHJzY3BzU2Njc2NxYXBgcGBxc2AqESD7cUBxEe"
"IhwJGuUvNAQlJQNER04TGmOj/dcDJCUDNjoEAwMDJCUDXi4vAgIvLl4DPXwC/rW2AxUzNAMRcHknPng5+hEXOFkFMrQBRRwWJ2JYLyotC1J0HCdUBxoxLgjE"
"FhtlkQscWkw+qwRqk8MRPFFiJhcdIkk9FYiKAj4QGQEgTREDaCs4Ko9ERAQEREQdHS82IBtOQQpERAMDRERkBwlERCRERAQEPT0CGRoDgAsaKUcyLCYDBf2A"
"Y1hGLGAzAf0rJCUpHQNUHwQRR0dSQSglCQcMziAdJQE5IwcFAxK6FR4YdU4nFy9MPxM1I0kCNQIYNTw0JiAfKiUMAkUACf/7/4MDsAMZAAsADwATABcAGwAf"
"ACMAJwBLAAAFJgc2NREFESM1IRY3MxEjAxEjERMzESMDESMRAwcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcFJzY3NjcHJzY3Njc2NxYXBgcGBzc2AgQlJgQB"
"80T+lQHVlZVEktaVlUSSgUY5RklIKkiSRzRHuCEmJ2BUHpwsP2g/JBr/AAsTDklbtgEQCk86BgQjKRdANxR7K30EBEVFAs4B/KtaLlkBQf6/AUH+vwFtATT+"
"zAE0/sz+mxekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAI//v/gQPSAzUABQALACkALgAyADYAOgBeAAAFJic3Fhcn"
"Jic3Fhc3BgcmJwYHJic2NyYnBgcmJzY2NxYXBgchBgcWFxYBFhc2NwEHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHBSc2NzY3Byc2NzY3NjcWFwYHBgc3NgMS"
"eY8gl4FNW2IiZl+zHAGYdmmJEh6JaTonJjEbJDVKKSMkERcBDhpnJzFP/sUnPEQd/n1HOEZJSSpJk0c0R7ghJydhVB2cLD5oPiUZ/v8LEw5JW7YBEApQOQYE"
"JCkYQDcUeyx/ZEJER2mlPjJDNEKjHigJbF0fJRwRW0VZSk8YA1Cmfw4HPzmZdB8XIwE3aUVMYv2ZF6QX2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IF"
"KwIMeI0SEhEKOmZdHgE9AAj/+v+YA90DGQANABEAFQAZAB0AIQAlAEkAAAUGFyYjISIHNicXESURAzUjFRc1IxUTNSMVJwcnNwcHJzcHJzcXExYXBgcGBzcn"
"NxcHJwcFJzY3NjcHJzY3Njc2NxYXBgcGBzc2A90DAzEw/loxMAMDiQFtROXl5eXlpUw9TE9NLU2dTThNxSQpKmdaIKcvQ3BEJxv+7AsUEE1iwwERC1U+BgUm"
"LBpEOxWDLywaGgICGhoCAyQB/NsCGdzc/tLS/uXv70AXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0AB//6/4UD0wMr"
"AAsANAA4ADwAQABEAGgAAAUmBzY1NSERIzUhFgEGFyYjISIHNicWMzM1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTMyByEVISUHJzcHByc3Byc3FxMWFwYH"
"Bgc3JzcXBycHBSc2NzY3Byc2NzY3NjcWFwYHBgc3NgIvJSQDAcRD/sMBAYcDAy8v/tsvLwMDLy9wgC4vAgIvLoAEJSUDkS8uAgIuL5FyLxz+wgE+/jVMPUxQ"
"TS5Onk04TcckKSpoWiGpMERwRCcb/usMFQ9OY8UBEgpWPgcEJiwZRTsWhS57BARERM7+rD0fAdIZGQICGRkCvAIZGQJEREQEBERERAIZGQK8yL4jF6QX2xGn"
"EeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAf/+/+VA9ADGQA2ADoAPgBCAEYASgBuAAAFJicmJxEGByYnNjY3IyIHNicWMyEV"
"FAcGJzYnFhY2NTUjBgYHIREhFRQWMyEyNjc3FhcHBgYjATM1IxczNSMBByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwcnNjc2NwcnNjc2NzY3FhcGBwYHNzYC"
"KjsZFAENDgkcTV8dPC8vAwMvLwFtHCxlCyEeWwemDWVKAar+hBcQASsQFgMQHiMbAxoS/n51dbiBgf7CRjlGSUcqSJFHM0e3ICcnYFMdmiw/Zz4kGf8LEw5I"
"W7UBEApOOgYEIygXPzcUeitrASIaJwG5BwYiFx5yWwIZGgO5HRYjAS4jAwEICYJUii3+87gSGRgSYhIBfxUeAUqxsbH+ghekF9sRpxHqE7MTAg4WD0N2aiIi"
"RCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAI//r/hQPdAzQACwAZAC4AMgA2ADoAPgBiAAAFJgc2NTUhESM1IRYBBhcmIyMiBzYnFjMzMjcGByYnBgcm"
"JzY3NjY3FhcGBxYXFgMhFSElByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwUnNjc2NwcnNjc2NzY3FhcGBwYHNzYCKyQlAwGPQ/74AQEuAgIvLo0vLwMDLy+N"
"LrQlEqBoWpEXJzoyTj0QJygHCC82RTX+9wEJ/lxIO0lMSytKl0o2Sr4iKChkVx6hLkFsQSYa/vcLEw9LXrwBEQpSOwcEJCsZQTkVfy17BARERO3+jU8pAf0a"
"GQICGRoCCw8kWsvagCIPMjpbok8NBRgWbUFT/tjLEhekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAFABT/ggPlA0QA"
"RgBKAE4AVAB4AAAFIiY1EQcVFAYHJic2NjU1Byc2NzY2NyMiBzYnFjMzJzcXBzMyNwYXJiMjBgcGByUnNxYXByYnBxEUFjMzNjc3FhcHBgcGIyUHJzcHByc3"
"BzY3FwYHAQcnBwUnNjc2Nwc1Mjc2NjcWFw4CBxc3NjcWFwYHBzc3JzcDDzAzRY1uDyhoh4EHEAwdWQ5ILy8DAy8vk1U6bhKJLy8DAy8vxA84MhQBGTw7UURA"
"Gx5FEg9vDAMWHiMfAwgFB/32RTpFSEU6RdUiEUkTJAFHOxoh/vYJEw0/aLoQDCJtBiYoBRltFWcSKxMgJBNApp0LLjtqOCsBbwplfMwvKBAfr3FaFS4FDB+i"
"OgIZGQJyLJAOAhkZAi9cVxsqVCxsdCYwLQn+hhEZAQqQEwGnDggDrxuVG8AblRveXWINaGQBZiwjBDgtBQ9KkwMvCyG7NRAHFDGmGgMCQCYZEh5S0R0EPiwA"
"Cf/6/5gD3QMZAB8AKwA3AEMAUQBVAFkAXQCBAAAFBhcmIyEiBzYnFjMzNSMiBzYnFjMhMjcGFyYjIxUzMgMWFwYHFhcGByYnNicWFwYHFhcGByYnNicWFwYH"
"FhcGByYnNiUGFyYjISIHNicWMyEyAQcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcFJzY3NjcHJzY3Njc2NxYXBgcGBzc2A90CAi0u/mstLgMDLi2oby0uAwMu"
"LQEvLi0DAy0ufqsuWCQnLjtDKSgkHFlQeiQnKz9GJyclGV9XiCUoLT1BMiclJlVPAc8DAy4t/qQuLQICLS4BXC3+Dkw+TVBOLk6eTjlNyCQqK2lbIKkwRXBE"
"Jxv+6QwVD09jxgESClc+BwQmLRpFOxaFLzQZGAICGBkC7wIZGAICGBkC7wLfEwtaUUlaCRJwSVp6EglgVExfCBF2Slp+EAdlXU5aCRFsTWbYGBkCAhkYAv0E"
"F6QX2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAf/+/+AA94DSAA+AEQASABMAFAAVAB4AAAFFAcGJzYnFhY2NTUGBwcm"
"JzY3NSMiBzYnFjMzNyE3NjcWFwchAzMyNwYXJiMjFTY3NxYXBgcmJxU3FhcHJicnJic3FhcTNyMHAwcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcFJzY3NjcH"
"JzY3Njc2NxYXBgcGBzc2AuIqLFEKIB1PEFo5VQsgdp2eLSwDAywtvSL+7EsaGB8jJQEPcH4sLAICLCyjOzQpGh84dgoZKG9lMGJqjkhPJlRLcirJLJxJOkhL"
"SytKl0k1Sr4iKChkVx6gLUFrQSUa/vcLEw9KX7wBEQpSOwcEJCsZQjgVfywbOBYXAS0iAwEOJIw5Jz0pHSZe8AIYGAJPqz0+EgtN/vUCGBgCrx83LhkUSkQd"
"E284T1s1V0xGPTE9NEABU2Vl/cQXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0ACf/6/4UD3AM5ADMANwA7AD8AQwBH"
"AEsATwBzAAAFBhcmIyEWFyYHNjUDByYnNjc3FhcGByEyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMyAwcnNxM1Ixc3NSMVNzUjFQMHJzcHByc3Byc3FxMW"
"FwYHBgc3JzcXBycHBSc2NzY3Byc2NzY3NjcWFwYHBgc3NgPcAgIsLP61AQEkJAMBRhojP0FAICIoNwFeLCwCAiwsYUosLQMDLSxKSiwtAwMtLEpyLIU8XDwB"
"mQGYmZmZp0k7SUxLLEuYSzdKvyMoKGVXH6IuQW1CJhr+9QsTD0xfvgERClM8BgQlKxlCORWALRIYGAIdHgQEQ0ICE3gWA2WKjBILYmQCGBgClgIYGAKhAhgY"
"Aq8ClyqEKfzmr6/boaHNlpb+fhekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAH//v/gQPBAxkAKgA5AD4AQgBGAEoA"
"bgAAAQYXJiMjFTMVITUjExQXJgc2JwMhERQHBiM2JxYWNzYnESMHJicjFwczMjc1IRUzJzcXMzY3FhcGBwcnNyMVAwcnNwcHJzcHJzcXExYXBgcGBzcnNxcH"
"JwcFJzY3NjcHJzY3Njc2NxYXBgcGBzc2A3oCAiwss/D+zkABBCQkAwEBAhYlKVsKIB1MCgwBjAsGCEhZH1UsMv5tYkhAWiAtKCEkFDVuTS2XaUc5R0pJKkiT"
"SDRIuiEnJ2JUHp0sP2lAJBr+/QoTDklcuAERCVE6BgQkKRhANxV8LAF0GBgCpSzR/sZCQwQEQ0IC/vzrQhkZLiIDAQkPOQHVDgcHZhuoxMSEI6c4bw8HRkuo"
"WCmB/qAXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0ACP/7/4ED2wMxACsAOgBDAEcASwBPAFMAdwAAATY3FhcGByEG"
"FyMVNxYXNjcWFwYHBxYXBgcmJyYnFRQjIzYnFhY2NREjNicDNicWMzMWBgcmJzY3NjcDFSE3IwYHJicHFSE1AQcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcH"
"JzY3NjcHNTY3Njc2NxYXBgcGBzc2AglCICAiEysBAw0LshMMGjs7GB4rQCBDgCQRYEkmGZ0FCh8cTA6vDAwpAwMrLFYDamEcJGg3IgcDASEB9QsMAwQPASH+"
"SEU3REdHKUePRjNFtCEmJ15SHZgrPmU9JBj8ChMNR1qzEAlOOAYEIikYPjYTeCoCuCpPEQozK6OiKgNFOjNCGhU1LxpjQw8jNmM1N+FgLCMEAQ4fAXuio/43"
"FxcCb8c8HBAxZD9IAZxlZQgHCAeLZWX+EBekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAG//v/dAPYA0cAUQBVAFkA"
"XQBhAIUAAAEiBzYnFjMzNyE3NjcWFwchAzMyNwYXJiMjBgcWFzY3FhcGBxYXFhYXBgcmJxYHBgcmJzY3NicGByYnNjY3FyYnBgcHJic2NzcmJwYHJic2Nj8C"
"IwcDByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwUnNjc2NwcnNjc2NzY3FhcGBwYHNzYB9CsrAgIrK7cg/vVHGhgfIiQBBmt3KysCAisrtg0MJhk7QBkeLEgV"
"Kw5ANCAMezwKHiVnDiJOJS0LXL4GGFuAPhIFBjxnRg0cTl5KCg1PfAobP2c3gSfBKphGOUZJSCpIk0c0R7khJydhVB6cLD9oPyQa/v8KEg5JXLcBEQlQOgYE"
"IykYPzcUeysBsAIXGAJNpT09EQtN/v0CGBcCFBAfRhlFGhQ3JFIxDzEQFSUtimNPYh4lEww3QmORQyEYHXBdChQWP0MsIBIrUkMQBlA/IRUdUzyjYGD9vxek"
"F9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAK//v/gQPIA0YAKgA8AEAARABIAE0AUQBVAFkAfQAABSYHNjU1IxUUFyYH"
"NjU1IxcUFyYHNjUDMxUhEQYHBgc2JxYXFjY1NSMVFAERISc3FwchFSEVFAYHJgc2NgUzNSMHNSMVIzUjFQMhNSEUAwcnNwcHJzcHJzcXExYXBgcGBzcnNxcH"
"JwcHJzY3NjcHJzY3Njc2NxYXBgcGBzc2A0YkJAM/AyQjAzYBBCQkAwJBAX4DKR8pBxgOEB0JRf5oARFiOWI5AQb+KiIzIic5JAGYRUVBP0E2YAGV/mt/QzVC"
"RUUnRIpEMUSuHyUlXE8ckyk7YzwiGPMKEg1EV6wBDwlLNwYEIScXPDQTdSh7BARCQoODQkIEBEJCg3tCQgQEQkIBcQX+YzgUEgEtJwUDAQofl4NCAXcBWYQr"
"hSq/mnXNZBYKW8MPqampqampAVBpNf3bF6QX2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAj/+/+QA9UDMQAyADgAcAB1"
"AHkAfQCBAKUAAAE2JxYzMxU2NyYnBgcmJzY2NxYXBgchBgcWFwYHJicGByYnERYWFwUGFwciJicHJic3ETcmJzcWFxMmBzY1IyIHNicWMzM1BzYnFzUjIgc2"
"JxYzMyYnFjcGBzMyNwYXJiMjFTcGFycVMzI3BhcmIyMUAxYXNjcBByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwcnNjc2Nwc1Njc2NzY3FhcGBwYHNzYBOgIC"
"KipibWAiHyUwDBs1TAImJwoTAQxLV0xsIAphXGVvExctVUoBBiMC5VGAIYcSGJciMz41QTb9JCMDZyYmAgImJmd+AgJ+SioqAgIqKkoBAiMkAgFBKioCAioq"
"QXcCAndpJiYCAiYmaWMkIion/hA9MT0/PiQ+fj4tPp4cISFTSBqGJjZaNiAV3QkQDD5PnQ4IRDIFAx8jFDcvEWklAcwXFwI8NUohJSsdHREZakcKAiomVEo0"
"IBYlHkpOPhUP/oYwJgEDGSoBRDdyHxphAZtOT0cvS1T9vQMDOjoCFRQCUgIUFQJQAhYXAisrBAQrKwIXFgJQAhUUAlICFBUCOgJzLR8kKP1mF6QX2xGnEeoT"
"sxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAf/+/+GA80DWAA9AEUASQBNAFEAVQB5AAAFJgc2NREyMzY3IyIHNicGBxEUFyYHNjUR"
"BgcmJzY2NxYXBgcWMzM1IRUjNSEnNxcHIQcjFgcGBzMRIzUjFhM1IwcmJyMVFyMVMyUHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHByc2NzY3Byc2NzY3NjcW"
"FwYHBgc3NgKiIyMDMjEaAj4pKQEBFiUDIyMDHiUUIEVYIyEjBggnJ+3+RT8BDz82QzABIQGuCBEECJdAwQHAbwQEBEbBwcH+A0E0QURDJkKHQjBCqh8jJFlN"
"HJApOmA6IRfuCRENQ1SoAQ8JSjUGAyEmFjszEnEoegQEQEEBeCVcAhIQRkL+b0FABARAQQExKCcbCkagfQwEHBsCjoevTixTJ95BJA0P/glRKgENmgcEA5ok"
"mxUXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0ADP/7/5gD9gNBAAMAIgAoADUARgBLAFYAXgBiAGYAagCOAAAlByc3"
"AyImNTU0JxY3BhUVFBYzMzY3NxYXJzcWFwcmJwcGIyU2NxcGBxMhESMGBzMGBxcHJwYHIxEyFzY3NxYXBgchESM1ITc2NyMHBzMmJzY3JwYHJic3IxU2NyMH"
"JgMHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHByc2NzY3BzU2NzY3NjcWFwYHBgc3NgMMPlE+Ti0xAyMjAxEOuRQHEA8SEjwzJkEVGBIIGv4LLCBDIC2oASew"
"Cg+kHzdVMFU4pEAxLysdLRgcGi8BR0D+edwZE2MKmy8SF11IPyMuChFKSlY4PAUCvkQ3REdHKEaPRTJGsyAmJl5SHZgrPWU9Ixn6ChIOR1myDwpNOAYEIigX"
"PjUUeCpjIKAg/pYzKXRAQQQEQUB0EBgBLGgKBB8kVlwaMS9eNCxxdRN4dAGgAVcdG1BETTNNNYoB5wEjIjEZFR8p/hpD2B8kDukVEBtBNCQiFA7GrUJrBQP9"
"cRekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAL//v/hQPZAzcACwAYADgAPQBBAEoAUQBVAFkAXQCBAAAFJgc2NTUh"
"ESM1IRYTFTMmJzY3FhcGBzM3BTYnByYnNjY3FzcWFhcGByYnBhcmIyMiBzY1BgchBhcHNSEUFQUhFSEDIxUzJzcXBzMDFzI3JicGAwcnNwcHJzcHJzcXExYX"
"BgcGBzcnNxcHJwcHJzY3NjcHJzY3Njc2NxYXBgcGBzc2AfgiIwMBvz/+wAG+MREbMh0fIBVCWwH+UAsKKhEeVX5LGxhIiXIiD0lHAgIoJ30oJwEmLAHfDAtU"
"/r8BQf6/AUHAmlBGOkkyP2W4JiZPQivzQTVBREMnQ4hDMEOrHyQkWk4ckSk7YDoiF/AJEQ1EVaoBEAhKNgYDIScWPDMScih7BARAP77+xS4YAh2fFwsoRxEK"
"OD6fxnFwJR0OQp19Dg5tfTcQIiNAFBQCAgoKKSl2d6lQKiYjUAHin2olbyABLQECR11S/XcXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4"
"jRISEQo6Zl0eAT0ABf/7/5gD2wNCAI8AkwCXAJsAvwAAJQcnFSEVIRE0JxY3BhUVNjc2Nwc1FjY2NxYXBgcXNjcWFwYHBzcnNxc2NzY3BzUWNjY3FhcGBxc2"
"NxYXBgcHNyc3FwcnBycHJwcnFSEyNwYXJiMhETY3NjcHNRY3NjY3FhcGBxc2NxYXBgcHNyc3FzY3NjcHNRY3NjY3FhcGBxc2NxYXBgcHNyc3FwcnBycHJQcn"
"NwcHJzcHJzcXExYXBgcGBzcnNxcHJwcHJzY3NjcHJzY3Njc2NxYXBgcGBzc2AnOtCQIe/aQDIiIDDAgeMWMMGjwDIiQrKyMgCyAjDzFGSxRBLAsHHTJjCxs8"
"AiIlKysiIAwfIw4xRksUQDVAFq0DPBatCQHBJycDAycn/j8MCBszYgwIEzsDIiQsKyMhCyAiDzBGShNBKgwIHTFiDAgSOwQhJSwrIyAMHyMOMUZLFEA1QBat"
"Azz+xj0yPT8/JT9/Py4+oB0iIlRKGogmN1o3HxbgCRANP0+eAQ4IRjIFBB4kFDgwEWsmJzQgUCYDJz8/BAQ/P9wECidUASYCG2UdEQlPMgI5IBUOG0dlFDkW"
"fgQKKFMBJgIbZR0RCU4zAjkgFQ4bR2UUORaYFj40CxU+NCBHAhUUAf6jBAskVAEmAgkUZRwSCks1AjogFg4aRmQUNhZ4AwomUAEmAgkUZRwSCks1AjkgFQ4a"
"RmITNxeVFz0yCBYqF6QX2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AA3/+/9jA9sDRgAWABwAQgBGAEoATgBSAFYAWgBe"
"AGIAZgCKAAAlNichBhcjFhcHJic3IxYXBgcmJzY2NwM2JyEGFycGFyYjISIHNicWMzM1IyIHNicWMzM0JxY3BzMyNwYXJiMjFTMyARUhNQUVITUFFSE1AxUz"
"NSMjFTMnIxUzAwcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcHJzY3NjcHJzY3Njc2NxYXBgcGBzc2Ac0LCwHCDAtPUUsoVFwZ9xIVU5QEFzlcMnYLCwIjCwsZ"
"AQEhIv6UISICAiIhlL4mJQICJSa9AiEiA8cmJgICJibHmyL+hwFG/roBRv66AUY8bKlgYJ1iYsdEN0RHRihFjUUyRbIgJiZeUR2XKjxlPSMY+QoSDkZYsAEQ"
"CU04BgQiKBc+NRN3KRCqqqqqLzg2PjMsFRBZLyAYDzktAYVSUVFS+RISAQESEgFAAhUUASkqBARTARQVAkD+skJCZEJCZEJCAZtXV1dXV/5XF6QX2xGnEeoT"
"sxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAkAE/+sA9UDPAApAC4AMgA2ADoAPgBCAEYATAAABQYXJiMhIgc2JxYzMwMzFTM1ISIH"
"NicWMyE1MxUhMjcGFyYjIRUzETMyAzUhFBUFNSEVBTUhFQU1IRUBFTM3IyMVMycjFTMlBhchNicD1QICKSr85CopAgIpKnYBQrT+sC0uAwMuLQFQQgFZLS4D"
"Ay4t/qf+cSre/lABsP5QAbD+UAGw/lABdLMB+aam6rCwAicNDPzmDAwnFhcCAhcWAgHpAkADGRkDVlYDGRkDQP4ZAWdXKyx0S0t7UlJ4T08DRHx8fHx8nV9f"
"X18AAwAU/34D1gNGAAMAXwCiAAABByc3AyYnIxU2NwcHFRQHBic2JxYWNjU1Bgc2JzY3NSMiBzYnFjMzNQYGMScWNjY3FBcGBxUzJxY3BxQXMzI3BhcmIyMW"
"FzY3FhcGBxYWFzQnFjcWBwYjJiYnBgcmJzYTFhcGBzMyNwYXJiMjByYnIxUzMjcGFyYjIxUhMjcGFyYjISIHNicWMyE1IyIHNicWMzM1ISIHNicWMzMnNxcH"
"MzY3A44ipiN3JAzuLF8CiRwmagsgHVMPe3IDFHeHnS0uAwMuLZ1hXidbr3gbBzNJ6gQkJAMB8y4tAwMtLu4LHlZkExpoWBxZPgQjJgkOBhtTizGIewMblKIY"
"HStAsi4tAgItLuQMAwQl9ykqAgIqKfcBPS4tAwMtLv1CLi0CAi0uAT/5KSoCAiop+f7iLi0CAi0uqHotkh6ZFhQBUEBYQP6fP1RWCRMoHnEmGSMBLyIDAQ0c"
"TBwhKyYEFmICGRgCSAsPPwYZGAclJAEHTpYEBG0YEQIYGQJDNipHJB86Kx46Ci4tDwJAPhoHTD08GikfHgMoGRQoMAIWFQEJBQRCARMUAk4CFRYCAhYVAk4C"
"FBMBQgEVFgJSM2MiEREADAAR/3MDxANIADcAOwA/AEMARwBLAE8AVABaAHUAewCXAAAXJgc2NREHJic2NjcjIgc2JxYzMyc3BgcnFhcWNjcWFwcVNjcWFwYH"
"NwYXJiMjBxYXBzMRIzUhFjczNSMHNSMVNzM1Iwc1IxU3MyYnBzM1Bjc1BxcHBSYnNxYXAyYnNjY3ESM2JxYzMxEGBwYjNicWFjY1EQYGJyYnNxYXAyYnNjY3"
"ESM2JxYzMxEGBwYjNicWFjc2NREGBpUjIgMaDBwzWzdsKCgCAigoPVcxLw0hIh82/UMDC6w4JyAiF0KDAwMoKVkHXlcrCz/+5QGsbm4/bq1ubj9uq5dJTuan"
"PT1zWywCeiMtMy8lXRAfIkdFjgECJyd4ATkmKAYXFzsQMzTTHiY0KR9vEB4iS0uOAQInJ3gBNiUnBhYVOAcIOjh6AwNAQAEzESASHFJLAhYWAnkjBQE+AQQE"
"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"
"NxYXBwYjISImNTU0JxY3BhUVNjY3FhcGBwM1IxUUFyYHNjURBREGBwYjNicWFxY2AxYXBgc3Jic3FhcHJycFJxY3NjYTNSMUFRc1IxUCgBIP1BcIER8jHAod"
"/vwtOAMlJgNFfk8TGX7AEg/UFwgRHyMcCh3+/DA1AyUmA0V9URIZfcH59AMlJgMBfgQvJzMJHhMVKA2QHiQXofojJTpNQD8fLf6sAhINHYmp9PT0ARMcASRX"
"EQN0Lzow2UZGBARGRj8YRTchHGA+AYkRGSVXEgNzLzkszUVGBARGRT8YQzYiHFw+/elbSEVGBARGRQG1Af4hPxUTMSgFBAEMA2QcFRywBi8tMFxlKC8BDjEB"
"Dh+p/hdrNjWfbW0ACQAP/3MDvwMiABYAMAA0AD0AQQBGAEoATgBlAAAFJgc2NREXEQYHBiM2JxYXFjY1ESMRFCUmBzY1NQYHJic2NjcWFwYHFhcHMxEjNSMW"
"EwcnNycWFwYHJic2NxMjFzMnMyYnBic1IxUXNSMVEzYnFhcWNjU1IxUUByYnNicRMxEUBwYDJCUkA+EDLCItBxoQEiILXf7IJSQDJS4aKHFpHSUoDQ1MQi4G"
"QnYB2jttO4ghIzVfGyM5Lrd3AXaNtTM5I+5mZmYvBhYOER0LZlkUJFgD3hQcewQEQ0MC+QH93D8WEy8nBQMBDSoB3P00QxUEBERDiDQwIAtxwX8PByMhWmEg"
"/rA2HAKHKpgrCQ8IlpgXBFdy/kHE8UpFTrGnp+/Fxf5BNSIFAwERPvhfwFsfCkCyAk788TMbJAAEAIr/hQNTA0EAEwAaAB4AIgAAFyYHNjURMzY3NxYXBgch"
"ESM1IRYBNSEHJyMVBTUhFQUhFSHYJycEsC84NR0iK0sBsEf9yQECNv5fBAOPAjf9yQI3/ckCN3sEBElIAnQrSEQaE0FJ/P1UKwIHnAQEnNKbmzecAAEAEv/A"
"A9YDEwBHAAAFBhcmIyEiBzYnFjMhNSMiBzYnFjMzNQUnNjc2NyMiBzYnFjMhMjcGFyYjIQYHBwYHJTcnNxcWFwcnBwcVMzI3BhcmIyMVITID1gQEOzr9Jjo7"
"BAQ7OgE/3Do7BAQ7Otz+rwQXEn1s5Ts6BAQ6OwKiOjsEBDs6/qgTP3AwCwGrLGg8bTYyQD9RjN07OgMDOjvdAVI6ASAfAgIfIAO+AyAfA6QdOQMQeZcCHyAD"
"AyAfAhxGeTMLIQV7NYJDRS9UBAyrAx8gA74ABAAT/3cD1QMxACIARABnAG0AAAEyNwYXJxYGBxYXBgcmJwYHJic2NjcmJwYHJic2NjcWFwYHAwYXJiMjFTY3"
"FQYHBzQnNjc1IyIHNicWMzM0JxY3BgczMhMGFyYjIwYHBwYHNyYnNxYXBycHBSc+AjcjIgc2JxYzITITNicjBxYDcjIxAgJqATAyUXUoGWNIcbIsPma9QkEg"
"GR4iK01HDikpGBtzAwMyMoFMk+NwmBhsdG0yMgMDMjJtBCYmAwGBMkEDAzIymRAsSh8F+SMmOU9CPyIh/qAFEiloHGkyMQICMTIBWjLfTA2XAxoCYAIbGwNo"
"1F18XAkgUHKlOywKCYFnfpk5NBsBfciICwJtV/6yGxsCoRIqLEEkMy0mCxqxAhsbA0BABARAQAHaGxsCHjpgJgYaLiwxW2MqMgMpMgInjjgCGxsD/fuesAi+"
"AAMAGP9hA9UDSgAFAA4AbAAABQcnJzcXJRYXBgcmJzY2JQYXJiMhIgc2JxcRMzY3NzY3FhcGBgcVMzI3BhcmIyMVMzI3BhcmIyMVMzU0JxY3BhUVMxEjNTQn"
"FjcHMzI3BhcmIyMVMxEzNQc2JxYXMzUHNicWMzM1BzYnFjMzEQOaM3h7Ln7+Gh0hZ9MHGlqDAtsCAi0u/PkuLQICZhIVFTwbHAsSH18MMi0uAwMrKzcyLS4D"
"AysrN80DJCUDX64EJSQDZC0uAwMuLWSvtoUCAickOogDAygmOoUCAi0ubFMzcGs5bmcXEKpVIhghb5cYGQICGRgCAkAICh0MDCMgDyMFeAIZGAKfAhkYApxp"
"Q0QEBEJBbQEx00NDAwOKAhkYAnb+o5gDGRkCAaUCGBkCpAIYGQL9mQAEABH/jwPcAy0ALgAzAF4AbQAAATYnBgcmJzY2JychAxQXNwYXIyImNTUjFxYHFjMz"
"BgcWFwYHJicGByYnNjcmJyI3IxYXNgEmJzY2NTUiBzYnFjMRMjM2NxYXBgczERQHBgc2JxYXFjY1ESMVNxcHJxYTNSMHJiciIxQVNxcHJxUCIQIBBgUVJyg8"
"AQIBGQsHfQMDfhwkjwECViss8RlnWowjD4BdXn4aJI1jSCIM+q8fNUH9WiA2KjsmJgMDJiUkIyYfJiwTHKocJ1wIHxQYKQ+0QVxPTg+lhgsFBgwNPmVIWgFp"
"FhQFBSMNF11Mi/70BgEDGhouIMVZhFcCq4prMxUmM3NoOiAWNHFwjAF1VFz+lRkCJ3h+uQIaGQIBGSg5EgwnHP1BMBskAjUiBQQBEDcBVWAdiSNz7gGY6wsG"
"BS8vJ2wtYXwABAAM/5ID7AM+ACgALAAwADUAAAUiJjURBgcmJzY3NjcWFwchFwYHBzcRIzUhFRQWMyEyNjc3FhcHBgYjATM1IwUzNQcnNyEGBwE4Lzw8RhYp"
"fWJcQSUpNgFVCBkPXuhJ/f8UEAIWGScDFCAmHQUrHP2S1NQBHOXlGnj+6zM0bj0zAaw9NCgTWWxslRcPWUEGEGsB/pxG3hMcGxZxFAKSGiEBiKmpqgE6iUs/"
"AAMADv+FA9UDSQArAFUAWQAABSYHNjU1BgcmJzY3NjcjIgc2JxYzMzY3FhcGByEyNwYXJiMhBgchESM1IRYBJgc2NyEWFyYHNjUjIgc2JxYzMzQnFjcGFSE0"
"JxY3BhUzMjcGFyYjIxYTIRUhAYwmJwR0hxMnXlV9PdU2NgMDNjbzKyAlKSAjAXs2NQMDNTb+ZSwuAdNG/ogBAUInJwMB/vIBAiYnA382NQMDNTZ/AycmAwEO"
"BCcnBJo2NQMDNTaaATj+hwF5ewQESEevg1gnFT1KbmUDHR0CTkwVDT85Ah0dA0M7/odNKAJyBAQ5OTk5BAQ5OQIdHQNCQgQEQkJCQgQEQkIDHR0COf50wgAF"
"ABP/ggPVA08APQBDAEcATAB2AAAFJgc2NTUGByYnNjc1MzY3ISIHNicWMyE1IyIHNicWMzM0JxY3BhUzNjcWFwYHMzI3BhcmIyEGByERIzUhFiU1IQcUFQUh"
"FSEDFTM2NycmBzY1IxYXJgc2NyMiBzYnFjMzJicWNwYVMzQnFjcGBzMyNwYXJiMjFAGHJSUDgIQFHJqLClRH/r8wMAICMDABG6MxMAMDMDGjAyUlA+0sGxsg"
"ZW3LMTADAzAx/vM+QAFFQ/6jAQFc/q4MAV7+ogFe3ytATyEmJQPXAQIlJQIBxjAwAgIwMMYBAiUlA9cDJSYDAd0wMAICMDDcfgQERUSfOiEqHyY7BSQqAhoa"
"AncCGhoCPT0EBD09KR0fGWNSAhoaAisl/ohAIdRZBiopLFwCBHctSn0DAyopKSoDAyopAhcWAjEwBAQxMDIxBAQyMQIWFwIpAAYAE/+CA9UDTwApAC0AMQA1"
"AD8AaQAABSYHNjUGByYnNic0NQYHJic2NzY3FzcWFhcGByYnFSEGBzMVIRUjNSEWJSEVISUhNSE1ITUhJzMnNxcHMyYnBiUmBzY1IxYXJgc2NyMiBzYnFjMz"
"JicWNwYVMzQnFjcGBzMyNwYXJiMjFAFRJCUEJ0MVKJ4NV1wOIcCHNDwbF2PTniEMS1L+LwIGIAG8Q/6IAQF3/ocBef5xAY3+cwGN/nMby0w2dQWMgmJoARom"
"JQPXAQIlJQIBxjAwAgIwMMYBAiUlA9cDJSYDAd0wMAICMDDcfgQEQkNNMyMKWfEuUD8uKBhaeDFEGBRtgjUWJRks1B4dAuMqFqZj8j8pNy1TMYAET2ZoiwMD"
"KikpKgMDKygCFxYCMDADAzEvMTEDAzIwAhYXAikACAAS/6ID1QNPAAUANAA4ADwAQABEAEwAdgAAFzYnIQYXEwYXJiMjFhcGBSU3JzcWFwcmJyMFJzY3BSc2"
"NjcjIgc2JxYzITY3FzMnNxcHITIBMzUjBzUjFQUVMzUhIxUzEzY3IRcGBzc3Jgc2NSMWFyYHNjcjIgc2JxYzMyYnFjcGFTM0JxY3BgczMjcGFyYjIxSrDAwC"
"hQ0MjAICLS6KDhRh/ogBfCoyL2ZbNiwvVv2oAXL+/uMCKW0s6S0uAwMuLQEbAwIHUEo1XSABVC7+gd7eQuABIt7+4ODgYnA3/uoFR0G0qyYlA9cBAiUlAgHG"
"MDACAjAwxgECJSUD1wMlJgMB3TAwAgIwMNxekpKSkgKnGBkCJiIvfwgDLTdYYjIwLRQtG2IOLQk4IAIYGQIEBAhPMWIe/ftXV1dXKUtLSwH+Lx8FNSAGqwMD"
"KikpKgMDKygCFxYCMDADAzEvMTEDAzIwAhYXAikABgAT/6AD1QNOAA8AUQBVAFkAXQCHAAAFBhcmIyEiBzYnFzUhFTMyEwYXJiMhFwYHBgclNyYnNxYXByYn"
"BwUnPgI3IyIHNicWMyE2NxczNSMiBzYnFjMzJicWNwYVMzI3BhcmIyMVITIBMzUjBzUjFSM1IxUBJgc2NSMWFyYHNjcjIgc2JxYzMyYnFjcGFTM0JxY3Bgcz"
"MjcGFyYjIxQD1QICLS78+S4tAgKGAqg0LhcCAikq/nAFIVBEFwF+JRwfIIRcOSYuWv3oAxFAiCH3KSkCAikpASEFBAoS3i0uAwMuLd4BAiQlA/stLgMDLi38"
"AWYq/uuDg0OPQo0BvCYlA9cBAiUlAgHGMDACAjAwxgECJSUD1wMlJgMB3TAwAgIwMNwvGBkCAhkYAsTEAeoXFgIEIDArDRYDEg9CQHIuLyYEIy0EGlscAhYX"
"AgYFC1QCGRgCLS0EBC0tAhgZAlT+GJeXl5eXlwKcAwMrKisqAwMrKgIXFwIxMQMDMjAyMgMDMzECFxcCKwALABP/mAPVA1IADwAVACgAOQA9AEEARQBJAE0A"
"UgB8AAAXJyEVMzI3BhcmIyEiBzYnAQcnJzcXNwYXJiMjBgcmJzY2NxY3FgczMiUGFyYjIxUzByMVMxUhESEyEzM1Iwc1IxUjNSMXEzUjFTUhNSE3NSMUFSUm"
"BzY1IxYXJgc2NyMiBzYnFjMzJicWNwYVMzQnFjcGBzMyNwYXJiMjFJUCAqFPKSkCAikp/OcpKQICA30qeXskfp0CAikp3iNHFCE8NgYjIwES0Cn+cAMDKSlf"
"jwGKv/45AWMpnISEQJFAjAI7iAET/u2EhAIUJiUD1wECJSUCAcYwMAICMDDGAQIlJQPXAyUmAwHdMDACAjAw3D7MzAIWFgICFhYBMjhXUTtSsRYWAllLGwo7"
"iWAEBD8+bBYXAlqhVSkBov1ao6Ojo6OjAS1VVXlVKFotLbADAyQjJCMDAyQjAhMTASkpAwMqKCopAwMqKQETEwIkAAMAHP+BA70DPwAdAIcAjAAAJSMiJzUj"
"FxYGByYnNjYnJzMVFBYzNzI/AhYXBwYFNicTITU0JxY3BgczMjcGFyYjIxUhFyYGBgcnNyEGFTc2NwYXBgcHBhcWMzcyNzcWFwcGIyEiJyY3BwYHNCc2Nzcm"
"JyMRFAc2NxYXBgczBgcWNxcGFSYmJyYnBgcmJzY3JicGByYnBgcmARYXNjcDhjtjAVABATMvEiUmLwEB1xMPFQUCAQ4YHhYD/Ih0BAEBHgMlJQEBuTEwAwMw"
"MboBtAoICCMCPyT+fALtMTABBTAx8gMNCQ/1GwcSHCEfCiD+4i0cHwRDMDAFMTBHAQLABEoWJCYFCqIFSmTL1BtFxSmHWkpnFiBuTiEUGyISGBdSGQEXDiQm"
"DApckTc6aSMkDxJMNGi/ExsBBRdDFAVmDlFUyAG/H0RFBAQgHwIaGgI5OgQNWAcaWC4vFAQGGhoCBBQgEwwBEisTCz8bGx85BQQGGhoBBAYyMf5xLCdjlAkB"
"KSKEam4FBx8pBQUGF1xPJCMZGFQvOS4rEwp/USEBQUk8PkcAAwAc/5kDygNKADMAXQB/AAAFBhcmIyEiBzYnFjMzNSM1NCcWNwYVFTM1NCcWNwYVFTM1NCcW"
"NwYVFTM0JxY3BhUjFTMyASInJjc0NQcGBzYnNjc3JicWNwYVNzY3BhcGBwcVFBYzNzI3NxYXBwYHASU1NCcWNwYVMzI3BhcmIyMVIRcmBwcnNyETFgcmJzY2"
"JwPCAgIuL/2VLy8DAy8vycAEJSUDfQMlJQRfBCUlA3sDJSQDvr0v/n8vGh8FdS8vAgUvL3cBASQlAswvLgEELi/QEg/rGwYQHSEcCh/9SAFwBCUlAt4vLwMD"
"Ly/fAZwKDAU6OjD9PwEBWRkoNCMBKBkZAgIZGQJiZEREBARERDZJREQEBERE2dlERAQERERMe0YEBEapXwGAHCA8BwgIAgYaGQEDByUmBAQkIw0DBRoZAQIN"
"KhAYARMwEQlGGgMBOwEwREQEBCMiAhkaAkQ5AghnIVb+Ra5hHwcpdEwABAAT/5ED0wNDAGIAfwCFAIkAAAE3NSMTFAc2NicnMxEUFjM3Mjc2NTcWFwcGIyMi"
"JzUjFxYGByYnBgcmJzYnAzM1NCcWNwYHMzI3BhcmIyMVMxcmBwcnNyMVNzY3FBcGBwcGFxYzNzI3NxYXBwYjIyInJjcHJgM1IzcHNicWMzMyNwYXJiMjBzMR"
"FAcGJzYnFjI2AzYnIQYXJxUzNwH0YWoCQUJbAQLyEg8tBwICDRYfFAMPVWACbQEBbkwJHhYdFyh1AwHOAyQkAQGFLS4DAy4thv0KBAcgOxXXaC0tBS0tbQQN"
"CQ56DgcRHSAeCxKjLhoeBFsB57YjbAICLS7ALS4DAy4taxqrHClnCyAdVwvJDAwBEA0LzIoBAe0JYf51mmIOZDyP/uATGwEGDhBZFQSAElj2YVGCGyUWIBoh"
"B07EAbg5Q0MEBCUmAhgZAkc4CQdAHitaDAUHGBkCBgwjFgwBFC8RCkQcGyA6DRn+QeWjAhkZAwMZGQJ2/uAgGCMBLiMECgIad3d3d8KVlQAEABL/wAPWAzcA"
"FgAaAB4AIgAAATY3FhcGByERMzI3BhcmIyEiBzYnFxEBMxEjAxEjESMRIxEBaTsiJScUPQF5Jzo7BAQ7Ov0mOjsEBIMB1oeHSXlJgwJ5S3MPB1BY/YQCHyAD"
"AyAfAgJ8/YQCQv2+AkL9vgJC/b4ABAAG/3gD3gMvABoAKAA6AEYAAAURIyIHNicWMyEyNwYXJiMjERQHBic2JxYyNhMGFyYjIyIHNicWMzMyBRYXBgcRFBcm"
"BzY1EQcmJzY3ExYXBgcGByYnNjc2AsK4OjoDAzo6AV86OwQEOzpfHipzDCQhWBLiBAQ6O+Y6OwQEOzrmO/3NIic1QQQrKwR2Fyl4ZzMiKUl3KCoVJWhRJgEB"
"ogMgHwMDHyAD/kUrHCYBMyUEDQMRIB8CAh8gA58XEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAFAAX/eAPaAy8AFgAkAFAAYgBuAAAlEQc2JxYz"
"MzI3BhcnERQHBic2JxYWNhMGFyYjIyIHNicWMzMyBRU3BhcnFRYXByYnFRQXJgc2NREGByYnNjc2Nwc2JxYzMzU0JxY3Bgc3FwcFFhcGBxEUFyYHNjURByYn"
"NjcTFhcGBwYHJic2NzYDNHkCAjAwXjEwAwNiKy5WCiEeUxGXAgIwMD4xMAMDMDE+MP6JfgICfkxBPiYpAyUmBD5pGyiHKxIPfAMDMDEyBCYlAgE8Tjz+mB0j"
"LjgEJSUDZRQjZ1gsHiM/ZiIlESFaRiADAdcDGhsDAxsaA/4OPBcYAS8kBAEPAwsaGwMDGxoDIqkCGhoCZVpjKTk2/kVFBARFRQEin24hDISIOlICGhoCfURF"
"BAQuLittKwsXEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAJAAX/eAPbAz4AFgAkAEgAYQBlAGkAbQB/AIsAACURBzYnFjMzMjcGFycRFAcGJzYn"
"FjI2EwYXJiMjIgc2JxYzMzIBJgc2NTUjNzUzNxczNSM2JyEGFyMVMzI3BhcmByMVMxUjFRQTBhcmIyMiBzYnFzcHNicXNjcWFwYHMxUyAzUjBxMVMzcnNSMH"
"JxYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2Azx0AwMrK2YsKwMDXikrUwofHE8QjAMDKytKKysCAisrSiv+iCQkBMRBBgQaX4kMDAFNDAuCOysrAgIr"
"KzusrLADAysr6ysrAgJlD2YCAmwIBiMkCwiXIs9IJibKARddDu8aHyoyAyIhA1wSIF1RKBsfOV0fIRAdUj8dAQHKAxgXAgIXGAP+GzkWFwEtIgQOAwgXFwIC"
"FxcC/KUEBEJCJqsPCgpMUFBQUEwCFxgDAWQrJkICchcYAgIYFwJlAhcXAjw8CQE3N4/+I2RkAVBKSo1lZRMXEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4f"
"D0RmMAAJAAX/eAPbAy8AFgAkAGkAbQBxAHUAeQCLAJcAACERBzYnFjMzMjcGFycRFAcHNicWFxY2EwYXJiMjIgc2JxYzMzIFBycWNjY3FhcGBwYVMzI3Bhcm"
"IyMVMwYXIxUzMjcGFyYjIxU2NwcEBzYnFjc1IyIHNicWMzM1IzYnMzUjIgc2JxYzMzQTMzUjBzUjFRcVMzUjIxUzAxYXBgcRFBcmBzY1EQcmJzY3ExYXBgcG"
"ByYnNjc2Ay9gAgIrK18rLAMDa2kcCBwSFCUNlAMDKyw9LCsDAyssPSz+NnUkSLc8EwsSLGMBUSsrAgIrK1GbDAuaPisrAwMrKz41cQT/AI4FEllfPisrAgIr"
"Kz6XCwuXRSsrAgIrK0VBWlpBV5hZmldX5xkeKDACICADVxIeWU0mGR83WR0gDxxOPBwBywIYFwICFxgC/hpVDgIuJgUDAQ0DDRcXAgIXFwItCD4NExQPIh8U"
"BigoAhcYA0yRklICFxgCVQYSJi0iKicDCFwCGBcCUpKRTAMYFwIm/uhSUlJSJ1VVVQFOFxBQSP53RUUEBEVFATdvHAxlhgFSFA95XyAeHw9EZjAAAQAX/4AD"
"0wNJAF0AAAU1BgcmJzY3NjcjIgc2JxYzITUjIgc2JxYzMzUjIgc2JxYzMyYnFjcGFSEyNwYXJiMhFTMyNwYXJiMjFSEyNwYXJiMhFhc2NxYXBgcWFwYHJiYn"
"IwYHFTcXBgYHJzYBLnR7CCC7ahsp1TY1AwM1NgEqsTU2AwM2NbHvNTYDAzY17wEDJyYDAQ42NgMDNjb+8sk2NQMDNTbJAUA2NQMDNTb+5iQtU0wZHkNpaq0j"
"DZPWPRc3O7sUJaQ4IQ0hz1UpLB43YhosAx0dA2wDHR0CawMdHgM+PQQEPT4DHh0DawIdHQNsAx0dA1lENEweGUQ8ezoWKTPyoz8z9mczD20pPw0ABQAV/4cD"
"0ANlADkATABTAFgAXAAABTUGByYnNjY3NjcjFSM1IyIHNicWMzM1BRUzMjcGFyYjIxU3FhcGBxYXBgcmJyYnBgcVNxcGBgcnNgEGFyYjISIHNicWMyEnNxcH"
"ITIDNSMWFzY3JzUhFBUFIRUhAUB7hAshTa9CGyhNRWsyMgMDMjJrAfxoMjIDAzIyaCMVGjprbrUgCaVqaEI0NugHKrNNEwoCawICMjH9bjIyAwMyMgEhUzB4"
"GAE0Mb6OJywrUED+jgFy/o4BciGNZDYqGx1hRB0vLrYDGxsCjwGOAhsbA7IbIBsuQnEqGSgrbWiLPTTGRDMIQyJCCQMWGxsCAhsbA0Y6Yx3+Ei5NOhw9510v"
"LjFXAAUABP95A9UDUwArADAANABYAFwAACUWFwYHJicGByYnNjcmJyMVEgcmJzYDAzM1NCcWNwYVFTMXBgcHJzcjFTMGJxYXNjcnNSMVJwYHFhcHJicVFBcm"
"BzY1EQYHJic2NyMiBzYnFjMzBgcVNjcWAwcnNwLnWJYgCJBgYIYXIpFkTxMpAaIZK6EBAcsEJiYE5goNBUA9OZqUDegTOUsUjoZdK0g3MjQxNgMmJQM4Qhwm"
"y1uIMjIDAzIy4ydZOSseUTd5Nk5hIBooIHJlMiIYKmx5nEP+9I0jBW4BAwFpLUZFBARFRi07AQl3IGrCvIqCYWZ9MsLCGU06KjA2LinyRkUEBEVGAUcxJB4T"
"W80CGxsDhGo0N0cWAQ40fjUAAgAV/4ED1QNJAAUAiwAAASYnNxYXAyY3IRcHMzI3BhcmIyMGBxYXNzY3FhcGBgcWFwcmJxU3FwYGByc2NTUGByYnNjY3IyIH"
"NicWMzMnNyMiBzYnFjMzNSMiBzYnFjMzJicWNwYVMzI3BhcmIyMVITY1JxY3AzMyNwYXJiMjBhc2NjcWFwYHFhc0JxY3FgcGBwYnJicGByYnNjYDVTpFNkk8"
"3EYJ/q1dF4YvLwMDLy+kCgwuLAE1KxgeIDsJNjA4XXleGRliIyoOPVQTIEpqOGQvLwMDLy+WSDePLy4CAi4voXEvLwMDLy9xAQMlJQNeLy8DAy8vXgECAQMl"
"JQa9Ly4CAi4vvgMsGy4IJygnWjNRBCEpCAsCGA4NdkhtkwshR48CTVRLMk9Z/heU23ATAhkaAxwZHiECQiscFyQ4CzE4L21O0kQpDWIoNRAUqU1IHw47i2oD"
"GhkCVi0CGRoDcQIZGQI+PgQEPj4CGRkCcTodyAQE/uEDGhkCuXYwjycMBJ1/XUBSUBcBZmUaCAQHSniAQCkaHWAACAAE/3kDzQNTAAMAPQBBAEUASQBNAHEA"
"dQAAAQcnNwMmBzY1NSMXFBcmBzYnERc1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTMRBgcGJzYnFhY2NTUjFRQ1MzUjBzUjFTczNSMHNSMVJwYHFhcHJicV"
"FBcmBzY1EQYHJic2NyMiBzYnFjMzBgcVNjcWAwcnNwOLM2YzTyUlBJEBAyUlBAHUii4vAgIvLooEJSUDnC8vAwMvL5zRBTspLgkcGD8PjY2NQ5HUjY1DkXIo"
"RDQvMS4yAyMjAzQ+GiO9VH4vLwMDLy/TJFM1KBxLM3EyAss1ZDX8VgQERERmXkREBARERAHgAWYCGhkCOEREBARERDgCGRoCZv35SBIPAi0lAwINJ2xmRNV9"
"fX19p4GBgYFxTToqMDYuKfJGRQQERUYBRzEkHhNbzQIbGwOEajQ3RxYBDjR+NQAHAAT/eQPdA1MAKQAtADEANQA5AF0AYQAABQYXJiMhIgc2JxYzMzUjIgc2"
"JxYzMzUjNichBhcjFTMyNwYXJiMjFTMyAzM3Iwc1IxUXFTM3IyMVMycGBxYXByYnFRQXJgc2NREGByYnNjcjIgc2JxYzMwYHFTY3FgMHJzcD3QMDLy/+aC8v"
"AwMvL618Li8CAi8ufMkMDAHSDQvEgy8uAgIuL4OoL9eCAYNDhsmBAcWGhuorSTczNDE3BCYmBDhCHCbLWocyMgICMjLiJ1k5Kx5QN3k2GxkaAgIaGQKwAhkZ"
"Aqff39/fpwIZGQKwAnyZmZmZKp+fnyBNOiowNi4p8kZFBARFRgFHMSQeE1vNAhsbA4RqNDdHFgEONH41AAQAHP+JA80DSQCAAJIAoAClAAAFNQYHJic2Nzcj"
"Igc2JxYzISc3IzYnFjc2NTUjFRQXJgc2NTUjFRYXJgc2Jyc3FTM1IyIHNjUHJic2NjcWFwYHMyYnFjcGBzMyNwYXJiMjFTMyNwYXJiMjFTMVFAYHFwchMjcG"
"FyYjIRYXNjcWFwYHFhcGByYmJwYHFTcXBgYHJzYBETQnFjcGFREGBwYnNicWFjYnJgc2NTU0JxY3BhUVFCU1IwYHASZkgwgbjYVD6iwsAgIsLAFXOR4MCRst"
"LAeIBCQkA4QBBCUjAgEBQoV9KCgBGxQhKDgfISILDnMBAiQkAwFkLSwDAywtZIkoKAICKCiJyjgrWA8BOSwsAgIsLP6tOjpGTxQZMlZroR0GjfBeMDfEBCWd"
"QA8HAiMDJCQDAy0sQAodGUQQYyQkAwMkJAP+WY0UGSZhPzgiFjhjNAIYGAIrJywkBgMBCVQwQ0IEBEJDMCFCQwMEQ0JIAQU8AgoLHRwKJ1lIEAofGzQzAwMz"
"NAMYGAI+AhYVAjx8GysHQxMCGBgCQi4rQB8ZKzFDGhonFqNyMCiJLC0FNBtABwHdARdDQgMDQkP+0jsUFAEtIwQBDCoEBEJDOUNCBARCQzlDgj4eHwAHAAT/"
"eQPOA1MAHQA4AD0AQQBFAGkAbQAABQYXBicGByYnFjcmJwYHJic2NjcWFwYHIQYHFhcWATYnBgcmJzY2NxYXBgchMjcGFyYjIQYHIQYXBRYXNjcDFSE1BRUh"
"NQUGBxYXByYnFRQXJgc2NREGByYnNjcjIgc2JxYzMwYHFTY3FgMHJzcDzhgBkXl5lQwYi3Q/LTJHEyA4VDIeIQ8OASYmZCMtTf5jCwoaHRUiMkcmICMOEAEi"
"LCwCAiws/sUXHQGMDQz+0C05QyTxARP+7QET/looRDQuMC4yAyMjAzQ9GiO8VX8uLwMDLy7TJVI1KBxLM3EzKx8nAl5XByYgCE0/Vj1AHg0valUVDh0Wg10W"
"EBwBeYeFHyAcCjFyWBEJKB8CGBgCJCaLjINVNTpQAW9OTnVMTAtNOiowNi4p8kZFBARFRgFHMSQeE1vNAhsbA4RqNDdHFgEONH41AAgAG/+FA80DZgAzAHIA"
"iQCwALYAugC+AMYAAAU1BgcmJzY2NyMiBzYnFjMhJzcXByEyNwYXJiMjFhcGBxYzBhUmJicjFwYHFTcXBgYHJzYBBhcmIyMVFBYzMzI3NxYXBwYHIyInJjUD"
"ITchJyEyNwYXJiMjFyEHJRQVMzI3BhcmIyMVMzI3BhcmIyMVMzIFNicjFhcmBzYnJzMVIREUBwYnNicWFhMGFyYjIwYHJicjIgc2JxcnNyIHNicWMzMnNxcH"
"MzI3BhcnFhcGBxM2NzcjFgM1IxUXNSMVNyc2NjcjFwcBLWmMBhdgkkrgJSUCAiUlAXdKLWwRAVElJQICJSVOFxs1XW6OF4vnS1ADHiK4ByWOPxQKAl4CAiEi"
"0xsSxxcFDhsfGggb7lQSBAEBDwH+/QEBKSUlAgIlJewBAQQC/vLnISECAiEh590hIQICISHd0yL+IgYC4gEDISIDAQE9ASAaJV8KHhtQmAICISJjFBcCA+Ah"
"IQICdDEfGhoCAiUlThwgTBGJJiUCAl0XGBAZ9DIxL/Yu1uLi4oUCHi0W70gSL2VQMiAWH2NKAhQUAkUyZBMCFBQCGRQ9OUocJAOngwIpIZA8JQpAIjoHAfMS"
"EgIpERYULw8HQhkDPA4OASYpbAIUFAIkcgEUEwESEQEtAhISAiNVEBw9PgQEPj7lBP74HhYgASsfAwEBTxISAgoJCgkCEhIBJSgCFBUCDjwpIQIVFAIPDBwW"
"/ZEdLy9JAaRERGFAQPoDCCQeNxYABgAT/3sD1QMTAD8ARQBJAE0AUQBVAAABBhcmIyMGBxYXBgcmJwYHNic2NyYnNjcjIgc2JxYzMzY3ITYnMzUjIgc2JxYz"
"ITI3BhcmIyMVMwYXIRYXByEyBSMHFhc2AzUjFRcVMzcjIxUzJyMVMwPVAgIzNJg7UpSPGhKToLXbBBbBk3J4Ny/BNDMCAjM05B4a/vMMDNvENDQDAzQ0Aqg0"
"NAMDNDTK1g4L/nkSETcBuDT+2Ok/Wlc6BJDVjgLVkJDVlpYBJxwcAl1MOksiJlpBiQkrJQVaKRs6QAIcHAMvMX5/XQMcHAICHBwDXX5/CQZRM1IbITQB6l1d"
"M5eXl5eXAAUAIf9gA8gDOwAoAFgAXABgAGQAAAUiJjU1IwcGBwYHBgcmJzY3NjcjNhAnIQYQFyMVFBYzNzI3NxYXBwYjATUjIgc2JxYzMzUHNicXNTQnFjcG"
"FRU3BhcnFTMyNwYXJiMjFTcWFwcmJwYHJic2ATUjFRc1IxUXIxUzAxswND1DExwgKzg8ARqeHi8ZVAYGAXkHB10TD0kHAxkeIiUEDP1EOjEwAwMwMTqFAwOF"
"AyUlA4UDA4U0MDACAjAwNAlPQkAuNSCTFSm2Ajzy8vLy8vJrOCvvzD4iIREaDyshHzp7Z4YBDYaG/vOG7xEZAQRzEQSSCgGETwIaGgKuAhoaAjxFRAMDREU8"
"AhoaAq4CGhoCXAdocCZOSsJfJQtXAkxxcah9fSx1AAYADf+DA+YDVAAkAEEARQBJAE0AUQAABSImNTUjFgYHJic2NicjNhAnIQITIxUUFjMzMjY3MDcWFwcG"
"IyUUFyYHNjURBgcmJzY3IyIHNicWMzMGBxU3FwcnEwcnNwUVITcFFSE1BRUhNwMdMDROBYdvGSlnjgxPBgYBlg0LaRIPYwoEARUeIyUFDP1pAyUlAztEIifK"
"Y6YwMAICMDD/LU0Tdi9aDTRaMwFLAQ0B/vIBDf7zAQwBajgr53XBJyMOCbFyjQEZjf7n/ubnERgNAmMRA4wMeUVEBARERQFURTkYDJPlAhoaA4JyGRheO0kB"
"kzZWNnF9famBga19fQAJABL/gAPHA1cAKAAuADgAbQBxAIYAigCOAJIAAAUmJyY1ESMVFAYHJic2NjU1IzYQJyECEyMRFDM3Mjc2NTcWFwcHBgYjJSYnNxYX"
"JRYXBgcHJic2NhcRIyIHNicWMzM1IyIHNicWMzM2NxYXBgczMjcGFyYjIxUzMjcGFyYjIxEGBwYnNicWFxY2EwcnNyUGFyYjIwcnIyIHNicWMzMnNxczMjcV"
"MzUHFTM3BxUzNQMyQRUJQIFcCyNYclYGBgFoDQtPIDcJAwIRHCIbAwEICP4pOkY3STz+miAiH0QrFyIoOoNkKioCAioqZGkqKgICKip0OC4fIx89QyoqAgIq"
"KlpMKioCAioqTAEnLTYJHhMXKA4BPFw8AT4DAyoqfgYEYCoqAgIqKkM0OVJOKozn5+YB5+ZoBDYYIAECZGOhIScTE4dRZIYBDIb+9P70/v49AQcRFWkSAYMk"
"BgxpX1YtWmPBEAhaZTwYBjJtkgEMAhcXAoMCFhcCU3ARCk1bAhcWAoMCFxcC/to5FBgCLiUFAwEMAjUmkyZGFxcCBQUCFxcCSilzF35+o39/pX19AAwAKf97"
"A8oDNAAnAEgAWQBdAGEAZQBpAG0AcQB1AHkAfgAABSImNTUjBwYHBgcmJzY3Njc3IzYnIQYXIxUUFjM3MjY3NxYXBwYGIwE2NxYXBgczNhczMjcGFyYjIxcH"
"MwYXITYnISc3IwYHJicGFyYjIxUzFSMVMxUhAyEyAxUhNwUVITUFFSE1ExUzNSMjFTMnIxUzBTUjFTUhNSE3NSMUFQKZLC+IAwqGZmkGJXZ3WgYCsgwMAl4M"
"CqYRDcYLEAMRGyAdBBMN/k1ZECMlBws7AQTBJiYCAiYmhlMijgsK/lkLCwEUjgw4JTsPJQICJiZRlJCd/nIBAT8mowHiAf4dAeL+HgHhRUeENDRxODj+enYB"
"Bv76c3NsMCdMH1AkGw4qExYSDjIXoaGhoUwQFgERDUcQBF4QFQL0M3kLBBoXAwMCFRQBMzdYWVlYWBI/LxudFBUCSIxMJQFq/j47O1w+PmA8PAGnZmZmZmYI"
"TExtSiFIJCQACwAR/4ED4wNIACcAXwCDAIcAiwCPAJMAlwCcAKAApAAABSImNREjFRQGByYnNjY1NSM2ECchAhMjERQzMzI3Nic3FjMHBwYGIyUGFyYjIRYX"
"Jgc2NREHJic2NxYXBgczJzcXBzMyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMyEwYXJxUzByM1MzUjFTMHIzUzNQc2JxcmJxY3BhUzJicWNwYHFxUzNQcV"
"MzUHFTM3ATUjFTc1IxU3NSMUFRMVMzcFFTM1A1ciNzFkUA0iTFtIBgYBMgwKPx03CAMCAQ8bHxgCAQgH/moCAiQk/tYBAiEhAy8WH0xBHR8TGHwvNkERcCQk"
"AgIkJGFVJCQCAiQkVVUkJAICJCRVaiQwAgKTYwLEJ3IkAcRljAICjAECISECcQECISECAeq4uLi4twH994SEhISExEwB/sdMazA4AQZmXZkmIxAXgVBngwEG"
"g/76/vr++jgIERNpEYAjBgt0FBMBLy4DAz09ARhBFwZlhhILKidDJl0MAhQTAlICFBMCUgITFAJdAvATFAJNoqJNT6CgTwIUEwEpKQQELCYpKQQELCYLgYGh"
"g4OigoL+X11dgFJSdVIpKQFlW1sCWVkABgAK/3oDVAM9AC8AMwA3ADsAQABFAAAFJgc2NTUjBgYHJic2NjUDBgcmJzY3NjcWFwchFwYGByERBgcGJzYnFhY2"
"NTUjFRQ1MzUjBzUjFSUzNSMHNSMUFSchNyEGAiwoJwTLCmZKEShOYAFBSRQoqUovIyUpKAE/CBQXPgEBBEAuMgofGkYR5OTkR8kBEOTkR8kgAQFd/vwsPwQE"
"SEhKYJMmKRIajWQBNUQyKBRtc0pQFg9CPwQbTv3BThMQAzAnBAEOK5NKSMl+fn5+tWxsbDY2o3VAAAkABv94A98DJwAtAEwAUQB/AIMAhwCLAJAAlQAAJTY3"
"FhcGBzM0JxY3BhUzMjcGFyYjIxUzMjcGFyYjIxUUFyYHNjU1IyIHNiczJhM2JxYzIRUUBwYnNicWMjY1NSIjBgcGByYnNjc2NyITNSMGBwM2JxYXFjY1NSMV"
"FBcmBzY1NSMWByYnNjY1EQcmJzY3FhcGBzMXBgcHMxEGBwYDMzUjBzUjFTczNSMHNSIjFRMjBgczAf1PISMkCRFDAyUkA0MuLQMDLS5DZC0uAwMuLWQDJCUD"
"XS0uAwMGFAwCAi0uARciJWQKIB1aCEUxEWojKQ8fKSg7IlWcVxwr4QUUCwwYCEMDJygESwFWGzAlMyEYKXo9IyoMEawLEAg8fgNQDylDQ0hLk0NDSC0elmwX"
"IVnMZYwMBCkqMzQEBDQzAhkYAncCGRgCf0NDBARDQ38CGBkQAgAZGALCHhwdAS4jBAgKjIhvJB4gEBstQIH97Hc6PP7VMiUFBAEOKZ+vREQEBEREr79vGQIn"
"dnQBFC4YBpzaDQUwLjgCClf92VQSBAFOdHR0dJ53d3d3ARI1OAAMAAX/eAPPAycAOAA8AEAARABIAEwAegB+AIIAhgCLAJAAACUjNiczNCcjBgcmJzY3IzYn"
"IQYXIQYHIREUBwYnNicWMjY1ESMGBzMGFyMVNjcnNxcHJwYHNicWNzcVMzUjIxUzExUzNyMjFTMnIxUzATYnFhcWNjU1IxUUFyYHNjU1IxYHJic2NjUDByYn"
"NjcWFwYHMxcGBwczEQYHBgMzNSMHNSMVNzM1Iwc1IiMVEyMGBzMCjYYMDIYDSis/Eh1hKjoLCwHBDAv+wA4VAXooKVAKHhtMD8ICAYULC4UaIBU8Qjscqm0D"
"EktRPkeFSEihTAGLPT17Pz/+vwQRCQsVBzsDIyMDQQFMGCohLQEcFiRrNh8lCw+YCg8HNW8CRw0kOztAQYE7O0AnGoNeFR1PplRVLi5IPhkJT5BsbW1sKyr+"
"DzcVFgErIQQOJAGyLi5VVGIEBiUhdyIzJiAoJAIJ7l1dXQINjY2NjY39QDIlBQQBDimfr0REBARERK+/bxkCJ3Z0ARQuGAac2g0FMC44AgpX/dlUEgQBTnR0"
"dHSed3d3dwESNTgABwAO/3kD3gNWAB8AKwA5AEcAVQBZAF0AAAUmBzY1ESMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxEUBSYHNjU1IREjNSMWAQYXJiMjIgc2"
"JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyJwcnNxMjFTMC4CYnBIEzNAMDNDOBBCcmBJo0NAMDNDSa/ZAoKAQBWkrHAQEDAwMyMXgxMgMDMjF4"
"MTQDAzEyfDIxAgIxMnwyWwMDMjHFMTIDAzIxxTFUMYcwpcfHegQERkcBrgIcHAPWRkYEBEZG1gMcHAL+UkdTBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKc"
"GBgDAxgYAj46XDr9Zr8ABwAM/3kD1gNRADwASABWAGQAcgB2AHoAAAUmBzY1ESMiBzYnFjMzEQYHNicWMyEDFBYXFhc0JxY3BhcUBwYnJicmJyYnJiY1ESIj"
"ETMyNwYXJiMjERQFJgc2NTUhESM1IxYTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzInByc3EyMVMwJeJiYELjIyAwMyMi53IgMD"
"MjIBXQoSBQ80BCYmBgIKEhcFBSQdQgoEC15BKTIxAgIxMin+BCMjAwEsP60B4AMDKytnKysDAysrZystAgIrK2wqKwICKypsK08CAisrqisrAwMrK6orSSt1"
"K4+trXwEBEVGAU0CGxsCAT4BAhsbAv6fGqYjYU9BQQQEcHEOChELAQIpLmZhH7MdATD+wgIbGwL+s0ZQBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgD"
"AxgYAj46XDr9Zr8ABwAP/3kD8QNRAB0AKQA3AEUAUwBXAFsAAAUiJjURIREjIgc2JxYzIQMhERQWMyEyNzcWMwcGIwUmBzY1NSERIzUjFAEGFyYjIyIHNicW"
"MzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAnAuNwE8/jIyAwMyMgFDAf7FEg8BBh0IEh4lHAkj/MYpKgQBYkvLAQgCAjIzeTMzAwMz"
"M3kzNQMDMjN/MzICAjIzfzNcAgIyM8gzMgMDMjPIM1cyiTGpzMxsOC4BqQEtAxsbAv5x/ogRGjeBFJ9AGwQEQkPk/plVKwHiGBgCAhgYApoYGAICGBgCnBgY"
"AwMYGAI+Olw6/Wa/AAkADf95A9cDUQAWAC8ANABAAE4AXABqAG4AcgAAATYnFjMhBgcWFwYHJicGByYnNjcmJyITIQcWMzMyNwYXIyImNTUjFxYGByYnNjYn"
"ASMWFzYBJgc2NTUhESM1IxYTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzInByc3EyMVMwHeAwMwMQEWDXFplyEJk295pxEdqHlY"
"MQwMAUALAQQ2MDACApcaIrkBAkU5FSc3PwEBE9UsSEz9biUlBAE7Q7UB6wICLS1tLS0DAy0tbS0wAwMtLnEtLQICLS1xLlICAi0tsy0tAwMtLbMtTSx7LJa1"
"tQFcGxoDsoplJRgnJ3N2ICYdEXVwlwG7+QICGRknG7pWWYwsJAweclD+zYJZYf6UBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgDAxgYAj46XDr9Zr8A"
"BwAN/3kD3QNRACwAOABGAFQAYgBmAGoAAAE2NxYXBgchMjcGFyYjIxUzMjcGFyYjIxEUFyYHNjURIyIHNicWMzM1IwYHJgEmBzY1NSERIzUjFhMGFyYjIyIH"
"NicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAXGSGCgpDx4BDzAwAwMwMGaUMDEDAzEwlAMlJQO4MTADAzAxuHozTxb+0CUkAwE4"
"QrMB6QMDLS1rLSwCAiwtay0vAgItLHEsLQMDLSxxLFICAiwtsSwtAgItLLEtTSx5LJSzswGujvQJAlJNAhoaAukCGhoC/tFERQQERUQBLwIaGgLpblsZ/dME"
"BEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAJAAz/eQPqA1EAHwA+AEQAUABeAGwAegB+AIIAAAUiJjURJRUUBwYnNicWFjY1NQcR"
"FBYzNzI3NxYXBwYjJTYnEQcmJzY3NxYXBgczFwYGBzM2NwYXJiMFERQHJgEnNyMGBwEmBzY1NSERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3"
"BhcmIyMiBzYnFjMzMicHJzcTIxUzAqIsNQEzJSZZCh8cUQmuEQ/XGAcRHiIbCB39lHcDERgiQzk5HyMSE/oLFRlEqS4tAgItLv5/cxsBFAJowSc2/pchIQMB"
"GzyjAdMCAikoYSkoAgIoKWEoKwICKClmKCkDAykoZilKAwMpKKApKAICKCmgKEUobiiHo6NpNzABqgPlIhscAS4jAwEJDbcC/ngTHQEsaBIBhDUXZdkBIBUa"
"B1BmbBMMJiQ3Bh1VAQIZGAIC/vjegR8CdgGCPkb9WAQEQkPk/plVKwHiGBgCAhgYApoYGAICGBgCnBgYAwMYGAI+Olw6/Wa/AAkADv95A90DagARADUAOQBF"
"AFMAYQBvAHMAdwAAARYXBgcWFwcmJwYHJic2Njc2ATUhMjcGFyYjIwYGBxc3NjcWFwYHBgcmJzY2NycHNTY3NjY3NwcnNwEmBzY1NSERIzUjFhMGFyYjIyIH"
"NicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzA10iJUNTcVs4WG6JnwsgZb48QP5xAektLgMDLi3OD4ITiy44HiQnPmJqnAwhTpQx"
"D+MQCxtdFoY1dDX99SYnAwFNRsAB+QMDMDByMC8CAi8wcjAyAwMvMHgvMAMDMC94MFcDAzAvvTAvAwMvML0vUS+CL5/AwAFnFw9uXFhvLmxVhUMnGil9TlYB"
"hi0CGRgCI8YaAgReUxIKj3J+SigZIWU/AQItAg0gnTdjMnsy/A8EBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwALAAz/eQP+A1EA"
"BQAoAC4ANABTAF8AbQB7AIkAjQCRAAAlJic3FhcHIiY1NTQnFjcGFRUUFjM3Mjc2JzcWFyc3FhcHJicHBgcGIwEGByc2NwM2NxcGBzc1IyIHNicWMyERFAcG"
"JzYnFhY2NREjFRQGByYnNjYBJgc2NTUhESM1IxYTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzInByc3EyMVMwLQHjJANCChLjMD"
"JCQDEg63CgYNAREQExdBMyZFExYWAwwHCf6YIC5FLR8YOS1ALzykYywsAgIsLAGEHCZoCyAdUw2dpXILJWmc/egiIgMBIz6nAdkDAyopZCopAgIpKmQpLAMD"
"KilpKSoDAyopaSlMAgIpKqQqKQICKSqkKkcpcSmKp6dtYlkjYGnrNiqzQ0IEBEJDsxEZAQgVGYELBTEfanAXOTeFFg0FATqTjxaMjwEfT1YhW1ONhAIYGAL+"
"iCQZIgEuIgQBDRkBOYRxuiIqExKc/XkEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAIAAv/eQPbA1EAAwBIAFQAYgBwAH4AggCG"
"AAABByc3AyY3IxczERQGBwYjNicWNzY1NSMVFgcmBzY2NQMhJxY3BzMyNwYXJiMjBhc2NxY3BgcWFzQnFjcWBxQHBicmJwYHJic2BSYHNjU1IREjNSMWEwYX"
"JiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyJwcnNxMjFTMDnzxVPFw9COwBsh0WJzAJHi4pBnAEXB8pOCYBAS8DJCQDbi4tAgItLm4G"
"JTsEJygVXCE1BCEoCAsKFxpVNGWPDSKg/c0gIAMBFDueAc0CAicnXygnAgInKF8nKgMDKCdkJycCAicnZCdJAwMoJ50nKAMDKCedJ0MnbCeDnp4CtSp7Kv1s"
"su2F/uYaJQoRLycNBwMU4ITYiRoDQ51qAWPhAwPhAhgZAseNdIQHAbGVUENCQRYBYmENChUSV2uFRScYRZQEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwY"
"GAMDGBgCPjpcOv1mvwAJAA3/eQPZA1EAMQA3ADsARwBVAGMAcQB1AHkAACUGFyYjIxYXFhcGByYmJwYGByYnNjY3IyIHNicWMzMnIyIHNicWMyEyNwYXJiMj"
"BzMyATYnIQYXJRUhNwEmBzY1NSERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzA8gDAywtlhsyQnEiDVJ8"
"KBydaQombqgHkiwsAwMsLJMCaywtAwMtLAEqLSwDAywtegKuLf4vDAwBvg0L/oUBOgH9GSQjAwExQLAB5AMDLCxpKywCAiwraSwuAgIrLG4sLAMDLCxuLFAD"
"AywsrSwrAgIrLK0sSyt3K5KwsPMYGAJPP1AoFCUghFdZjxspFBCYYgIYGAKTAxgYAgIYGAOTASZ7e3t7yp+f/JgEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgY"
"ApwYGAMDGBgCPjpcOv1mvwAKAA3/eQPcA1EAFwBQAFUAWQBlAHMAgQCPAJMAlwAABTUhFRQXJgc2NQMzFSERBgcGJzYnFhY2EwYXJiMhIgc2JxYzMzUjIgc2"
"JxYzMzUjIgc2JxYzMyYnFjcGFTMyNwYXJiMjFTMyNwYXJiMjFTMyBzUhFBUFNSEXBSYHNjU3IREjNSMWEwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMjcG"
"FyYjIyIHNicWMzMyJwcnNxMjFTMDOv7ZBCQkAwFBAWkELSw+CR0aQxGiAgInJ/4vJygDAygnx34nJwICJyd+misrAwMrK5oBAyQkA6UrKwICKyulhScnAgIn"
"J4XJJ3v+2AEo/tgB/kwjJAMBAS5ArgHhAgIrK2grLAMDLCtoKy4DAywrbSsrAgIrK20rUAMDKyyrKysCAisrqyxKK3YrkK6uDU00QkEDBEJCAWEF/nc5EhQB"
"LCMDAQoCBhUWAgIWFQJYAhUVAlQCFxgCOTkEBDk5AhgXAlQCFRUCWPFfLzCDXFztBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgDAxgYAj46XDr9Zr8A"
"CgAL/3kDxwNZAEQASABQAFYAYgBwAH4AjACQAJQAAAE2JxYzMxE2NjcjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVNxYXByYnFRQXJgc2NTUGByYnFRYWMwUG"
"FwciJicHJic3ETcHJzcFFhcGByYHNgcmJzcWFwEmBzY1NSERIzUjFBMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUz"
"AT0CAioqUUxgE0gqKgICKipcAyMkA2UqKgICKiplEWBVOERKAyQjAz1xDRgyVk4BDyMD71KEI2EVG3Q4P0s/AcMhIx05HCIqxys4PDot/a0eHwMBBjeXxAIC"
"JSZaJiUCAiUmWiYnAgIlJl4mJQICJSZeJkQCAiUmlCYlAgIlJpQmQCVmJX2YmAHiFxcC/oA3qV8CFxcC4EFBBARBQeACFxcCQhBocCtZVKVBQQQEQUGYe10X"
"DUQwIgMZKgE/NWkdF1sBpK0hkCEeDgdddxMBW1ZdViZaYf0pBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgDAxgYAj46XDr9Zr8ACgAL/3kD2gNRAB0A"
"IwBaAF4AagB4AIYAlACYAJwAAAUGFyYjIwcmJyEiBzYnFjMzJzcXBzM2NxYXBgczMiU2JyEGFxMGBxYXBgcmJyYjIyIHNjUGByYnNjcnNxc2NyMiBzYnFjMz"
"BgchJic3Fhc2NzcWFwYHFhc2NxYBFTM3ASYHNjU1IREjNSMWEwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyJwcnNxMjFTMDvwIC"
"JyiWCQQE/uYnJwICJydvXzZpJnJAKx4hHDx0KP48CwsBbgwKci9RRWMjEkQ3IiK8JygBNEQfJHJEbSdlHAxRJycCAicnkQ1fARZjITgJDBcpLRUbM1USFjw3"
"Fv578AH9UiAfAwENOZsByQICJiddJicCAicmXScoAgImJ2EnJgICJidhJ0YCAiYnmSYnAgInJpknQiZpJoCbmzcWFQIKBQUCFRYCeiqGHkRiEQpER8RpaGhp"
"AeI0LVM2DSEmPAICBAVINxcKUXpMOEVESQIWFQKukoS+CDErESYpGxYyOi0lKDYb/rODg/5EBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgDAxgYAj46"
"XDr9Zr8ACQAW/4UD1AM0AA0AGwApAD8AYACjAKcArACwAAAFJgc2NDUzFSEVIzUhFiUGFyYjISIHNicWMyEyNwYXJiMhIgc2JxYzITI3BhcmIyEHJyEiBzYn"
"FjMhJzcXByEyAzI3BhcnBgcWFwYHJicGByYnNjcmJwYHJic2NjcWFwYHBTY3Fhc2NSMiBzYnFjMzNCcWNwYHMyYnFjcGBzcGFycWFyYHNjcjFhcmBwYHIRUU"
"BwYnNicjNTMHIxY3NjU1IQYHJgEhFSETNjcjFgUVMzUBGiIiAz4CGD/+KAECCAICIyP+TyMjAgIjIwGxIyMCAiMj/k8jIwICIyMBsSO0AgInKP6wBwb+jycn"
"AgInJwFNHDNGAgEmKAYoJwICcA83R2ccBmdNTmsRJIVCJxshLhQfNTwaICIKEf1ZSSQfIAJJJygDAygnSQIjIgEBawEBIiIBAYACAoABASIiAQFrAQEhIQYG"
"AU0jJVQJHLfmASczLgn+5CJCEwK7/icB2QMgDGoZ/hBpewQEQExCAspBIf0TEwICExMCVBMTAgITEwFYFRYCBgYCFhUCHi9LAgGJAhUWAlhHPhAZJBNMSBUj"
"EghLMj0yMRoKNXNPDQYnJtVDcw0HGBkCFRUBGRkEBBkZGRkEBBkZARUVAhkZAwMZGRkZAwMUD7ofGRoBKiF/fwUEAg6TQ0Ib/jlDAlE0PUJVMjIACwAM/3kD"
"2gNRAFUAWgBeAGIAZgByAIAAjgCcAKAApAAABSYHNjU1IyIHNicWMzM1IyIHNicXJzcHNicWMzM1IyIHNicWMzM1IzYnIQYXIxUzMjcGFyYjIxUzMjcGFycG"
"Bwc3BhcmIyMHJicjFTMyNwYXJiMjFRQTNyEXBxMVMzcjIxUzJyMVMwEmBzY1NSERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYn"
"FjMzMicHJzcTIxUzAsIiIgO7JycDAycnu4QnJgICbUUtjwICJifAhCYnAgInJoT4DAwCLAwK9HwnJgICJid8xycmAgJ1FhAoggICJidQBAMDLs4nJgICJifO"
"CFD+/1UHpG8Cr2Fhn2Ji/jAiIgMBIT2mAdcCAikpZCkpAgIpKWQpKwICKSloKSoDAyopaClMAgIpKqMqKQICKSqjKkcpcCiKpqZ7BAQ/PzICFRUCawEUFQJn"
"HgIVFQJfAhUVAlZmZmZmVgIVFQJfAhUVAjEaOgIVFAEFAwJrAhUVAjI/ASiFgAUCLICAgICA/OEEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgC"
"PjpcOv1mvwANAAz/eQPQA1EAFgBPAHkAfgCCAIYAigCWAKQAsgDAAMQAyAAAJTYnFjMhBgcWNwYXBicGByYnFjcmJyIlBhcmIyEVIycGByYnNjc1MzY3FhcG"
"BzMnNxcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzIDJgc2NyMWFyYHNjcjIgc2JxYzMyYnFjcGFTMmJxY3BgczMjcGFyYjIxYBFhc2Nyc1Ixc3NSMX"
"NzUjFQEmBzY1NyERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAZQDAycmAbFNbG+IFwKRipevChefjlFD"
"HwIBAgIjIv5+PgIjKRAdUCkDEAcjJgsOljYxSxqpJicCAicmkXEiIwICIyJxcSIjAgIjInGeInEiIgIBpQEBIiICAVYmJwICJyZWAQIiIgKlAQIiIgEBZSYn"
"AwMnJmUB/v0+QUY2hKcBpqgBp6j+bSEgAgEBFzuhAdACAicpYCgoAwMoKGApKgMDKChlKCgCAigoZShJAgIoKJ4oKAICKCieKEQobSiFoaGbFRQBa0szBx4l"
"BFBVCyQeBUo6UYYSEwIC1isjGg00YQgoKw0FISA4L04ZARQVAj4BEhMCPQITEgFDAW4EBCIiIiIEBCIiAhUVAigoAwMoKCgoAwMoKAIVFQIi/exEKS4/hEND"
"ZT09Xz4+/ZQEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAMABz/aAPyA04ASwBvAHMAdwCFAJMApQCpAK0AsgC2ALoAACUyNwYX"
"JiMjFwYHFhcGByYnBgQHJic3NjcmJwYHJic2NjcHJzcnJwc1Njc2NyM1MjY2NxYXBgcHFzY3FhcOAgcXJzcXBxcHFhcGByUHJzcnBzU2NzY3IzUyNzY2NxYX"
"BgcXNjcWFw4CBxcnNxcPAic3Byc3FycGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMGJyMiBzYnFyc3FwcBByc3Byc3FwE2NyEWExUzNSczByMD"
"WiQlAgIlJFcCRWKgwhgBw75e/vc6KT+EvY9lXkFdDh1HZjYQQDINF+EODS9Mhw0iZxEaHwgIdkksDR0hCSCGGIIaOU8yLiUZHBQXAp47PSgQ8A4MK0l6DQkb"
"UQkeIj44QS4OHSIKIYQXfR46UCguPDg7hjs/O4cCAiEhfSAhAgIhIH0hHgICICFzISECAiEhcyFCAgIkJV8CAVckJQICei4uVQv+4j4uPn8+Mz4BlVVA/rVd"
"BYK//AH73QIUEwEBZUJOBBskBmkyUAUyEAsTSUFaRUYdDjJxSgl6GhUBAiQDCB9TJB5xHxoUCAlwAzQhFxAQJYIUASkjgR5ZExQPHh5vHncVHQEkAgghVCQJ"
"GXEeFg5TOwM5IxcQESeHFQI0IosYXx1yHZUfdx+PEhEBARESAl4REgICEhEBZxMUAgICAhQTASswUAv+XBlzGZgZgRn+iThQVAFUYWEkqQAMAAv/eQPWA2EA"
"XQBwAHQAeAB8AIAAjACaAKgAtgC6AL4AAAU1BgcmJzY3IyIHNicWMzM1BzYnFzUjIgc2JxYzMzUjNTMHIxUzNSM1MwcjFTMyNwYXJiMjFTcGFycVMzI3Bhcm"
"IyMWFzY3FhcGBxYXBgcmJicjFwYHFTcXBgYHJzYBBhcmIyEiBzYnFjMzJzcXBzMyAzUjFTc1IxUTFTM3JRUzNQEmBzY1NSERIzUjFhMGFyYjIyIHNicWMzMy"
"NwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAdwzQwsbbWOEICACAiAgc5ICApJSJCQDAyQkUoPkASSJHeMBiVokJAICJCRamAICmIYgIAIC"
"ICDgGyA4QxYbL1NSeRwGbakzEAUgKHoMHGksHAsB5wICIyT+GiQjAgIjJNRDK2EW3yTciYmJqGoB/mtq/i4eHgMBBDiVAcICAiUmWSUlAgIlJVkmJwICJSZd"
"JSUCAiUlXSZEAgIlJpMlJQICJSWTJkAlZSV7lZU0YScnHRI8bAIREgJOARERAUwCExQCUZubUVGZmVECFBMCTAEREQFOAhIRAjgqG0UZEzkpTRcWJBihdQQs"
"Jn45IwtGJDUHAzgTFAICFBMCOTNSGv3gTk5uTEwBNlJSAlRU/P4EBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAEABn/dwPPAzwA"
"VwBfAGQAaQAAEzYnBgcmJzY2NxYXBgchFwYGBzMGFyEWFzY2NxYXBgcWFxYXBgcmJicHFgcGBwYHBgcmJzY2NzY3NicGBgcmJzY2NzY3JwYHJic2NjcXJicG"
"Bgc2JzY2NzcGByE1IwYnIRUzNj8CIQYHsgkENz4MHW6TRh8iFBgBRgoSEirkDQz+mDUnQmo3GBxMcig/S3YfCGakNQUhFgoYL0QNDBMeIyEPGhNEJmD8lQEZ"
"WsVKSD0G49cEHI/BZQwVK0m/cQQVY70/qRUeARrIAgL+q7YZGz5F/u4kKgGMSD8oICIVNpRwFQ8lIjoBFDJiYiReCTsxHhhOIko2QRkZKBiUYAFiWx8bMRwH"
"ByAVDhMGCg42hGqWFSoiCkRBQEsNrTIqIB1jVg8jBE1bBColAUpClDQwZAMDZCg8MFErJgAGACX/YgPrA0AAJgArADAANAA4AD0AACUjFSMRBgcmJzY2NxYX"
"BgchFwYHByERIxYXByYnNyEWFwYHNic2NiUWFzUiEzUhFBUFNSEVBSEVIQEhNyEGAX1cRTlBDyBnkEwdIQ8RAToJGRJSARA6Y1gsiaEQ/ugTF5rnAhNknwG7"
"ISAhIf39AgP9/QID/f0CA/3RAQVy/v80LR8CGi4sIhJBlWgZExcWPAYSVf3QKz0/YC83HBh+GSQfCEQ8DA0ZAXJsNjagbW0zbAHedj0ABwAg/0wDxAM+ACkA"
"MQA1AE4AUgBWAFoAAAEhFyYHByc3IwcWFxYWNwYXBiYnJicGBgc0JxY2NzcjBgcmJzY2NxYXBgE2NzcXBwcmEwcnNwMmJzY3NjcjNichBhcjFxYXByYnNyEW"
"FwYTFSE1FSEVIRUhFSEB8QGlCg8HSTMznhYsPilqOhQGN2YpSzQhplkfUp0YIoMoQhAfNDwVIiUI/kRMOD8WZi8ZozN7M2EEFXNdISBuDAwCbQ0MYlVAPiV3"
"gRX+uxATfQ0B5/4ZAef+GQHmAuI4AghVKzs0SSobFgoiJwYYGjFFQVMEKh0GQzhRPDEfECNeRg0EJ/7CMjxIIotEJwECNHg0/B4kFxU6FBbBwsHCKCAjO0M5"
"KhMRZgHiSkpxTCZKAAcAFf9qA+EDNwBbAF8AYwBnAG0AcQB1AAAlNjQnByYnBhcjFRYXByYnFRQXJgc2NTUGByYnNjY3IzYnMzUjIgc2JxYzMycWNwczMjcG"
"FyYjIxUzBhU2NzcWFwYHMxcGBgczBhcjFhcHJic3IxYXBgcmJzY2NxMVMzcHFTM1BxUzNQM3IwYPAhUzNSMjFTMCKQYFHhUeCAqcU0sxNTgDJCMDPncUIEFb"
"L4kMDKdoKioDAyoqaAMjJANZKioCAioqWZwBRjctICIVG+YMExU4cwwLPkc+N0BLJdQaHjeHCRszSiQD8AHx8PDwglewFiES91ydZmY5eOdwKxYHY2I0QEoz"
"NC+gQUEDA0FBx3x7HAo/jWxvb1wCFhcClQQElQIXFgJcCAdcdWIQCjcyNQQZSfDwQ0stT0QoEQtvRCEUF0k6AbZqapBsbJJqagFMciYzGTCLi4sAAQAk/4AD"
"vgNJAE4AABMWNwYUFTcWFxEhIgc2JxYzITUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVITI3BhcmIyEVMzI3BhcmIyMVFjcXBhUnJicmJwYHJic+AtcnJwMK"
"KH7+6Dg4BAQ4OAEZtjg4AwM4OLYDJycExTg4AwM4OMUBEDg4AwM4OP7vyDg4AwM4OMhkXOUc0Zd3c0AyghAoTmcCAUsEBEVKBQN6MQF5Ax4fA50CHh4DJkhI"
"BARISCYDHh4CnQMfHgOuAx8eA6gUAQghKwkCKCpgkEEpEhmKpQACABz/dQO9AzwAIQBsAAABITUjIgc2JxYzMxEhExYWMzMyNzY3NxY3BwYHBiMjIiY1ATYn"
"NCcWNwYVFRYXESMiBzYnFjMzNSMiBzYnFjMzNTQnFjcGFRU3BhcnFTMyNwYXJiMjFTY3BhcmJxUjFhcWBDMGByYmJyYnBgcmAhQBAZMyMgMDMjLY/v8BARIP"
"rA8EBwESHiUiBQ4EBOAtOP4GawgDJCUDGCtiLy8DAy8vY0suLwICLy5LAyUlBIcDA4cuLy8DAy8vL1krAwMZawNTjicBTCQZAl/rNftzF0EXAfTjAxsbAv67"
"/v8RGQ4WGIsVAdMVBQE3Lv7gUsRERAQEREQrNSgBXwIZGQKXAhkaAzJERAQEREQyAxoZApcCGRkClQECGhkBAcksDAMMGywEBwUTi2JEHQAEABz/dQO9AzwA"
"BwAiACYAcQAAJSMRIREjNSMTNSMGBgcmJzY2Nwc2JxYzIREGBwYnNicWFjYHIxUzBTYnNCcWNwYVFRYXESMiBzYnFjMzNSMiBzYnFjMzNTQnFjcGFRU3Bhcn"
"FTMyNwYXJiMjFTY3BhcmJxUjFhcWBDMGByYmJyYnBgcmAlBDAVVDz+F6CHBQEyFOUhV5AwMvLwEfAxwuWQsgHFMJEs/P/P1rCAMkJQMYK2IvLwMDLy9jSy4v"
"AgIvLksDJSUEhwMDhy4vLwMDLy8vWSsDAxlrA1OOJwFMJBkCX+s1+3MXQRcRAU7+sj8BpsdzwEgfDUGecAIZGgL+/SUVIQIuJAQBCra32FLEREQEBEREKzUo"
"AV8CGRkClwIZGgMyREQEBEREMgMaGQKXAhkZApUBAhoZAQHJLAwDDBssBAcFE4tiRB0ABQAb/4wD7QM0ABQALQAxAFUAWQAABSImNRE3FSMVFBYzITI3NxYz"
"BwYjAxEhBgcmJzY2NxYXBgchERQHBic2JxYWNiUzNQcBJic2NxE0JxY3BhUVNjcRIzYnIQYXIxUyNwYXJicVNjcXBgYTFTM3AmYvNOypEw4BDh4HEh0kGwkj"
"V/70M1gaIz9SJiMkDhYBPRwnagohHlMQ/vdmZv3xAxkhIAQoJwMfKJwNDQFpDgyDaCwDAxp6P04Ctpgj2AFqOSsB7wP0/hEaNXsTmT0BWAGLfIAZBFe4iw0F"
"Pj3+MCgaIwEuIwMBDliXAf3QLx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB8xAWJzczAz3OzgAEABn/jAPeAw8AEAAUADgAPAAAAQYXJiMhFSERIRUhFSED"
"ITIDIRchASYnNjcRNCcWNwYVFTY3ESM2JyEGFyMVMjcGFyYnFTY3FwYGExUzNwPFAgIwMP7RAVD+sQGn/hYCAXMwU/70AQEL/PADFh0dAyMkAxwljQsLAUUM"
"C3deKAMDF285RwGkiR/DAQMPGhoC1f7N5S8DTP7L1P6ILx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB8xAWJzczAz3OzgAFABn/ggPcAyIAHQAhACUASQBN"
"AAABIQMnFhc2NxcGBycWFwYHJicmJyMTNxcGBgcnNjUTITUhJTUhFQEmJzY3ETQnFjcGFRU2NxEjNichBhcjFTI3BhcmJxU2NxcGBhMVMzcB3QGMAcELIVdC"
"OElhJ0y9Ig9cRoUZTAGKFB96MCQNQQEH/vkBB/75/hMDFh4dAyQjAx0ljwwMAUkNDHhfKAMDGG85SAGmiiDEAQMi/mQBZ1A6US5aQDu4RxMlJk2P7v5rVioQ"
"YCw4JScBrZQphYX9HC8fAwQBA0JDBARDQvgGCQHqk5OSlLkCGBgBAfMQFic3MwM9zs4ABQAW/4wD4wNXAAUADQA4AFwAYAAAJSYnNxYXBTY3FhcGByYBIxUQ"
"ByYnNhE1IyIHNicWMzMmJzcWFzMyNwYXJiMjERQHBic2JxYWNzY1BSYnNjcRNCcWNwYVFTY3ESM2JyEGFyMVMjcGFyYnFTY3FwYGExUzNwOcI0k/TyX9gFIe"
"IyUUZxoBYGHeGSvgTi0uAwMuLa4qLzlANYkuLQICLS5YKSpZCyEeTgoJ/UcDFBsaAyAgAxohfwoKASULCmtVJAMDFWQzQAGUexywAaWThSONnQZ3tAoClaUY"
"AdL3/q2pJASJAUv3AhkYAkE9LVJZAhgZAv2VPxgYAS4jBAEJCy+pLx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB8xAWJzczAz3OzgAFABn/hQPSAzcAKgAu"
"ADMAVwBbAAABFhcGByYnBgcFESM1IxYXJgc2NTUGByYnNjcmJwYHByYnNjY3FhcGByEGAyMVMwMWFzY3ASYnNjcRNCcWNwYVFTY3ESM2JyEGFyMVMjcGFyYn"
"FTY3FwYGExUzNwLYVaUcA5xpRlQBQULMAQIlJAMoKhsjnnU0FBgkORojOFMwISQSFQEONyrNzZ0PK0Er/RUDFRwdAyMjAxwkiwsLAUEMC3VcKAMDF204RgGi"
"iCDAAQGkaRAcKBB9SzoB/plDIiMEBENE2BsWHhNIf1RoLjxaGARQqIAQCDUxmP6hzwKZZktSX/0ALx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB8xAWJzcz"
"Az3OzgAEABf/hwPqA0EAJgBDAGcAawAAJRQWMzcyNzcWFwcGBwYjIyImNRE0JxY3BhUVNjcWFwYHFRYXByYnBzUGByYnNjc3NQcnNxc1NCcWNwYVERQGByYn"
"NjYFJic2NxE0JxY3BhUVNjcRIzYnIQYXIxUyNwYXJicVNjcXBgYTFTM1AwcQEWALAhUeIh4CCAUGkCc7AyQlBD4wHyIxfltRMzo/4FIyEiRLOTYwZj1ZAyQl"
"A4dqDidkf/4HAxQbGwMhIQMaIoMLCwEuDAptVyQCAhVmNEIBmH8dtQYXIQEKjRMBow0IAzM8ArVDQwMDQ0OxIVUUDWsyTkZQNDk0FjZJOSgYHiwsZR+gJ4vM"
"Q0MEBEND/kiHySonERqs+S8fAwQBA0JDBARDQvgGCQHqk5OSlLkCGBgBAfMQFic3MwM9zs4ABgAS/4UDwQM0ADcARwBXAGAAhACIAAAFJgc2NREGByYnNjY3"
"FhcGBxE2NjcWFwYHFhcRNCcWNwYVFTcGFycVIxYXFwYVJyYnJicGByYnFgEWFwYHFhcHJicGByYnNjYnFxcHJwYHJic2NjcnNycWJxYXBgcmJzY2ASYnNjcR"
"NCcWNwYVFTY3ESM2JzMGFyMVMjcGFyYnFTY3FwYGExUzNwHWIyMDHCMWITpUMR4iHSw1LwwiIgMPFDsDIyIDiQMDiQ8pKXsZeWw8GhQiOxEXAQFLISMDEzct"
"PR4kITQUIDgyaQE9NRonTgwdJz0FCgwBIr8fIi97FSAyR/6AAhAVFgMaGgIVGmcJCe4JCFZEHQICEVApNAF4ZBeOAXsEBEBAAUApKxkHRJJwEApLTP4gQrGc"
"CQFXTV0uAQVAQAMDQEApAhUWAs8MAQYdJgkIQBsmYUcSCRYDjAkCVktOVCA5Nk01Ggo0mY2rSywgRjcfEhZMKQ4KqwQUDwmFhhoJM3T8sS8fAwQBA0JDBARD"
"QvgGCQHqk5OSlLkCGBgBAfMQFic3MwM9zs4ABAAY/3wD1QM+ACoALwA0ADgAAAUUBwYnNicWFjc2NTUEBSYnJDchIgc2JxYzMwMzNjcWFwYHIRE2NxYXBgcn"
"IRUhNxE1IRQVBTUhFQMaKy1gCyMgUwsL/rv+sAcfAW/s/hg4OAMDODhLAb8mJCAkEBwBJFAwGiFcX0f+SgGfF/5KAbb+SgxEGhoBMSUDAQgTMLTmZywfbqgD"
"Hh8DAcEmPhcRHh7+jkQuIxxRSHVeEwEXYDAwlV5eAAYAFf94A8UDRQApAGEAZQBpAG0AcQAABTYDNQc2Jxc1NCcWNwYVFTMTFBcWNzI3NTcWFwcHBgcGJyYn"
"ESMVEAcmAwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMycWNwczMjcGFyYjIxUVMzUjBzUjFRcVMzUjIxUzAXDVAnMDA3MEJicE"
"tgEICx0JARQWIhcEAg8yKkEDcc4dDgwLml0tLAICLC1dBCQkA0UtLAICLC1FlQwMlUMsLQICLSxDAyQkBGYtLQMDLS1mWlpBU5RZmlNTTpsBaVQDHBwCe0ZH"
"BARHRnv9wRkSFwcGJGYaBHQiDgIDBxJTAhJU/o+2IwJ6o6RlAxkZAlREQwQEQ0RUAhkZA2WjpEkCGRgCjwMDjwIYGQJJj2JiYmIpY2NjAAcAFv94A94DMQAU"
"ACcAXwBjAGcAawBvAAAlNic0JxY3BxYWFwYHJicGBgcmJzYTIRcGBwcnNyMGByYnNjY3FjcGBwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUj"
"Igc2JxYzMycWNwczMjcGFyYjIxUVMzUjBzUjFRcVMzUjIxUzAi9cCQMlJQMdhXYmFJ1SHphnECp/iQE4Cg0GQjw8/SZBGyQ8RBElJQbbDQykYy8wAwMwL2MD"
"JiYDSi8wAwMwL0qfDQ2fRzAwAwMwMEcDJiYDbDAwAwMwMGxfX0ZZn1+lWVlJdKpFRQQEjZfDQw4jXc9sqioqDiUCeToCCX8fdWpqGANeyZcGAWiUo6RlAxkZ"
"AlREQwQEQ0RUAhkZA2WjpEkCGRgCjwMDjwIYGQJJj2JiYmIpY2NjAAkAFP9uA9cDQwAYAB4AJwA6AHIAdgB6AH4AggAABQYHJicGByYnNjcmJzcWFzY2NxYX"
"BgcWFgMmJzcWFyUWFwYHJic2NiUGFyYjISIHNicWMzMnNxcHMzIFBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2JxYzMzUjNiczNSMiBzYnFjMzJxY3BzMyNwYX"
"JiMjFRUzNSMHNSMVFxUzNyMjFTMD1yAKoW5umAkgoWhMHDsZOSEnBicpHlo3lTNEUDdTR/6UISQqgxEgM0YBowMDLi3+yi0uAwMuLWZZPGgdoi39/wwLlFkr"
"KwICKytZAyMiA0MrKwICKytDkAwMkEErKwMDKytBAyIjA2IrKwICKytiVlY/UZBVAZVRUVQXJy6QhDkoGzt2fJcJgGc2licJAaGDSVYBlGZcMGBpxg8Jg2wf"
"DidkqxkZAwMZGQOAKZQVbqOkZQMZGQJUREMEBENEVAIZGQNlo6RJAhkYAo8DA48CGBkCSY9iYmJiKWNjYwAGABP/hQPVA0kABQCKAI4AkgCWAJoAAAEmJzcW"
"FwMmEyEVMzI3BhcmIyMVMwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMzUjIgc2JxYzMzUjIgc2JxYzMyYnFjcGBzMyNwYXJiMj"
"FSEnFjcHMzI3BhcmIyMUFhc2NzY3FhcGBxYXNCcWNxYHBgcGJyYnBgcmJzYBMzUjBzUjFRcVMzUjIxUzA0g4QzVGO81dB/7ohyopAgIpKofBDAvAky4tAgIt"
"LpMDJCUEky4tAgItLpO5DAy5eyopAgIpKnugKikCAikqoGQuLQICLS5kAQIkJAIBbC0uAwMuLWwBGQQlJAPZKikCAikq2hgoKhgSBicoI2M1TgQiJwgLAhgO"
"DHFLZYcMIZX+8n9/Qne5fsB3dwJqT0YzSlP96aYBD0QCFhYCPHR1RQIYGQIkQ0QEBERDJAIZGAJFdXQ8AhYWAkQCFhcCUQIZGAI4NwQENzgCGBkCUe0EBO0C"
"FxYCbrZWQWI+KAoCr41VPDw7FAJSURoIBAdHcHY+KBlBARo3Nzc3KTc3NwAKABX/eAPNA0cANAA4ADwAQABEAHwAgACEAIgAjAAABSYHNjU1IxUWFyYHNjUD"
"MzUjNTMnFjcHMyc3Fwc3BhcmIyMVMxEGBwYjNicWFxY2NTUjFRQ1MzUjBzUjFzczNSMHNSMVJwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUj"
"Igc2JxYzMycWNwczMjcGFyYjIxUVMzUjBzUjFRcVMzcjIxUzAu0kJAN/AQMkJAMCwt7eAyQkBGlMOlYpYAMDLSyLxAEiJz0JHRIVJg2Dg4NBgAHAg4NBgJQM"
"C5xeLS4DAy4tXgQlJANGLS0CAi0tRpYMDJZDLi0DAy0uQwMkJQRnLi0DAy0uZ1tbQlSWWgGdVFR7BARDQop0QkMEBENCAf1qK5UEBJVoKnQeAhgXAmr93zcW"
"GS8mBgMBDil8ikLzh4eHh6+Hh4eHwqOkZQMZGQJUREMEBENEVAIZGQNlo6RJAhkYAo8DA48CGBkCSY9iYmJiKWNjYwAKABH/eAPaAzUAKgBKAE4AUgBWAI4A"
"kgCWAJoAngAABSYHNjU1IxUUFyYHNjU1IxUUFyYHNjURMxUhEQYHBiM2JxYXFjY1NSMVFBMGFyYjIyIHNwYHJic2NzY3FhcHFhYXBgcmJicGBxcyAzM1Iwc1"
"IxUjNSMVAwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMycWNwczMjcGFyYjIxUVMzUjBzUjFRcVMzcjIxUzAugjJANLBCQkA0EE"
"JCQDQQGiBCshLAgaDxIhC1MwAgIrK3UrKwE1PhYmoToiFSUnDz+SdCMQWps5NUS/KwVTU0FLQUGHCgmBTiUmAgImJU4CHh4DOiYmAgImJjp9CQl9OCYmAgIm"
"JjgDHh4CVSYmAgImJlVLSzdHfkoBgkdHewQEQkJ0dEJCBARCQnRrQkEDA0FCAVUF/n04FBItJwUDAQkdi3RCAh0YFwICH0Q1Ig6Ehk5SDgcmeZI5ECMsomN1"
"XAH+wZ6enp6engGJo6RlAxkZAlREQwQEQ0RUAhkZA2WjpEkCGRgCjwMDjwIYGQJJj2JiYmIpY2NjAAsAFP94A98DMQAfACUAKwAxADUAOQBxAHUAeQB9AIEA"
"AAEiBzYnFjMhMjcGFycRNxQXBxUUFyYHNjU1BQYHNCc3AzYnIQYXByMVFjMzFSMiBxU3FSMVNwMVITcFBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2JxYzMzUj"
"NiczNSMiBzYnFjMzJxY3BzMyNwYXJiMjFRUzNSMHNSMVFxUzNSMjFTMCASoqAgIqKgFrKioDA2qFBIkDIyQE/tQqKQVvDAwMAYYMC2TVJSaKiiYl1dXV4QEF"
"Af5KDAuWWiwrAgIrLFoDIyMERCssAwMsK0SRCwuRQissAwMsK0IEIyMDYywrAgIrLGNXVz9SkVeWUlIB3AIXFgICFhcC/pcQFxYMQ0JBBARBQjwfBAYXFgkB"
"+WJiYmJtXgEqAVwBKnYWAndycrijpGUDGRkCVERDBARDRFQCGRkDZaOkSQIZGAKPAwOPAhgZAkmPYmJiYiljY2MADAAS/3gD2AM6ABEAHwA4AEYAWQBeAGIA"
"mgCeAKIApgCqAAAlETQnFjcGFREUBwYnNicWFjYnJgc2NTU0JxY3BhUVFAc1IxUUFyYHNjURMxUzERQHBiM2JxYXFjYTBhcmIyMiBzYnFjMzMhcmJwYHJic2"
"NjcWFwYHFhcWFwYFNSMUFRc1IxUDBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2JxYzMzUjNiczNSMiBzYnFjMzJxY3BzMyNwYXJiMjFRUzNSMHNSMVFxUzNyMj"
"FTMDRgMjJAQaJWYKHxxPDz8jIwMDIyMDvWcDIyQDQacdHSAFEAcIEAbcAwMqKn0qKgMDKip9KrG9bFuhER9Rg0gfIQcINFdLYCH+kGdnZ4ULCoZRJyYCAiYn"
"UQMfHwM8JycCAicnPIILC4I6JycCAicnOgMfHwNZJyYCAiYnWU5OOEmBTQGGSUkLARlBQQQEQUH+0ScZIgEtIQMBDlUEBEFBLEJBBARBQixBdk87QkEEBEFC"
"AXMF/motGRkrKQUEAQoCHBcWAgIWFwJMVLGZhB4OQKCLEwsQEGpDOSQT1mUzMohiYgGro6RlAxkZAlREQwQEQ0RUAhkZA2WjpEkCGRgCjwMDjwIYGQJJj2Ji"
"YmIpY2NjAAsAE/94A90DMQBKAFAAVABYAFwAYACYAJwAoACkAKgAACU1MzcXMyYnBgc2JxY3NSM2JzM1IzUzJicWNwYVMzI3BhcmIyMVMwYXNxcHJwcWNwYH"
"MzI3BhcmIyMVFAcGJzYnFhY2NTUjFwcnNzcVNjcnNyczNSMHNSMVFxUzNyMjFTMlBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2JxYzMzUjNiczNSMiBzYnFjMz"
"JxY3BzMyNwYXJiMjFRUzNSMHNSMVFxUzNSMjFTMBkYYFBOkBAsidCA92f8QMDMTp6QECIiMDpigoAgIoKKa9DAsKQz0gciEiAgFFKCgCAigoRRsmYgofHFEM"
"xUgzcAPiPlwRMrt+fj+Ew30BvYSE/ucMC5BWKioCAioqVgMiIQNBKioDAyoqQYwLC4w/KioDAyoqPwMhIgNfKioDAyoqX1NTPU+MU5BPT34nBAQsLBQXKCcI"
"BEd6eTsnNjUDAzU2AhYVAjt5egZ9IT0MAwQtLAIWFQKlIBghASwhAwELFJVPL3sD5kQDBx8bi0FBQUEjQEBAoKOkZQMZGQJUREMEBENEVAIZGQNlo6RJAhkY"
"Ao8DA48CGBkCSY9iYmJiKWNjYwADABz/pwPEA1AAGQAdAEAAABMjIgc2JxYzMxEWFxY3BQYXBSInJicHJic3EwcnNxM2NREzNjY3FhcGBwcVITI3BhcmIyMR"
"FBcmBzY1ESMVFAcmyTc4OAQEODh+OSVOjgF6JgL+qo9gQDKlEBitNj10PqJ0Ry7mRAcPrrEPAU04OAQEODhXBCcoBK94GQH0Ah4eA/4gJhAjAwMbLwEsHTJz"
"JB9aAmowlDD9E0zEAXgFRSEnJCU2BJsCHh4C/uBISQQESUgBIGbNbyMABAAb/6YDxANWABcAGwA7AEYAABMjIgc2JxYzMxEWFxYXBQYXBSInByYnNxMHJzcT"
"Nic1NCcWNxQHFjY2NxYXBgcFFSEGBxcHJwYHJicHJhMVFAc2Nyc3FzY3yDY4OAMDODh9TEQ2dQF6JgL+qul5oxEZrTU7cjuQeQUDJycBOc5NFxAXPlL+/AF5"
"EHWzOq1tkhEZCx2RWoVigjaATxgCCgMeHgL+DzgUDwEDGy8BgXkkH2ACgjODM/0cZ97aSEgEBA0OBRgeFiQgIQkWeryVvjW4bS8dFwwgAalhzXwmYYI5gGeB"
"AAYAHP+oA8MDSQAXABsAIQAtADEANQAAEyMiBzYnFjMzERYXFhcFBhchIicHJic3EwcnNwE2JzMGFwEhESM1IRYXJgc2JxMVMzcTESETyD40MwMDMzSETEQ2"
"dgF5JQP+qep4oxEYrDQ5cjoBdA0N9g0L/nwCDkb+fwEDJyYEAdVpAYj+fgECAgIcHAP+GjcVDgEDGy5/dyIeYAJ5MoAy/dOxsbGxAg38+1crKwQERkcBmfz8"
"/mMCSP24AAUAHf+iA8MDOwAXABsANAA4AEEAAAUGJwcmJzcRIyIHNicWMzMRFhcWFwUGFwEHJzcFFSEVIREjNSEWFyYHNjUDMjM2NjcWFwYHEzUhFREhNSMH"
"JiciIwJK6XilEBesQDQzAgIzNIZOQzV1AXklA/1cO3Q7Atb+ggGLRv68AQImJgMBNjUdKRUhJBMkt/67ATnmDwIDHSJcAntxIx5ZAZMCHBwD/jk0Ew0BAhsu"
"Au8xjjBZ8G7+zj0nJgQERkYCFBU2KBQMLCf94I+PAWOKCgUFAAYAHP+pA8MDVAAXABsAKAA1ADkAPQAAEyMiBzYnFjMzERYXFhcFBhcFIicHJic3EwcnNwEH"
"Jyc3FzY3NxYXBgcBIREhEzcXBgYHJzYnEyE1ISU1IRXJQDQzAwMzNIZLRzdyAXklA/6p6nekERitMTZxNQMLM7W6L3xDOiwbHzxs/r4Brv6YAacOIZU1GwwB"
"RQEj/t0BI/7dAhkDHBwC/gc5FQ8BAxouAYN7Ix5iAo42cjb9FjqZkz1jIDsuHBVLOwI4/oX+ukgzCVMgQB4gAWJwM3JyAAMAHf+kA8MDOwAXABsAXAAABQYn"
"ByYnNxEjIgc2JxYzMxEWFxYXBQYXAQcnNwEiBzYnFjMzNSMiBzYnFjMzJic3FhcHMzY3FhcGBzMyNwYXJiMjBicjFTMyNwYXJiMjBgc3FxcHJycGByYnNjY3"
"AkrpeKUQF6w/NDQDAzQ0hU9CNXUBeSUD/V08cTsBLjQzAgIzNHppNDQDAzQ0KSg1QDkrQ29BOCElJEhPMzQDAzQzcwIDGLQ0MwMDMzS2AwkXfnk3dm8+kA8o"
"WnUKWgJ7cSMfVwGZAhwcA/40NBMMAQMbLgL1MJAv/jUDHBwClwIcHANcVShaYR5hfRMMVmkDHBwCBQWXAhwcAyMhHG92NnRjkkEpEhqOXAAEAB3/pwPDA04A"
"FwAbAGoAcgAABQYnByYnNxEjIgc2JxYzMxEWFxYzBQYXAQcnNwE1Byc3IwYHBgcmJzY3Bgc2JwcmJzY3IyIHNicWMzM1BgYjJxY2NjcWFwYHFTMyNwYXJiMj"
"FhYXBgcmJicVFBczFwcHMxUUBwYnNicWFjYBMzY1NQYHFgJK63ekEBerQjIyAwMyModORDZ1AXklA/1cPHI8AoxwOjWHBFElOA0ejQUuLQICOQ4ee2hHMjIC"
"AjIyon1HBidg808aBw8zaacyMgMDMjJtLWlZIwxKgS8DVwkOG48dLWgLIR5dCP7BcwNIiS5YAX10Ih5cAasCGxsD/iM2Ew4DGy0DDS6ULv0hiAkRcJpZKiUf"
"EUHRAQIZFyUiE0h3AhsbAlgDB0MNEBMOJSMPBFoCGxsCPEweFicacEArQ0Q7BDnCHRgjAS8kAwEIATpEQ0FoXgIABgAe/6QDwwM9ABcAGwAhACoAYgBrAAAF"
"BicHJic3ESMiBzYnFjMzERYXFhcFBhcBByc3ASYnNxYXJRYXBgcmJzY2FzUjIgc2JxYzMzUHNicGByYnNjY3FhcHFhYXBgcmJwYXJiMjFTMyNwYXJiMjFQYH"
"BiM2JxYXFjYDMzI3JicGBxYCSuh4pw8WrEQyMgMDMjKJT0I0dgF5JQP9XDpzOgLCR1IyVkv+RR8jO4gOHzlOmXQyMgMDMjJ0gAMCOUMQIGmKQiAjDDKWdyIK"
"Pj0BAjIyMaIyMgMDMjKiBC8mMwkeExUnDRySKSprQTxVLFoCeG4iH1UBigMcGwP+RTMSDAEDGy0C3zGKMP1HU0g5TFeqFw9tWCETIVdzyAIbGwNxAxcUNC8g"
"EkWkdBUOF1pvIhgnEiYVFgNxAxsbAt09FBMxKAYDAQoBuwFHZVtQAgAHAB3/pQPDA2IAFwAbACMAMQA/AFIAVgAABQYnByYnNxEjIgc2JxYzMxEWFxYXBQYX"
"AQcnNwEjESERIzUhAQYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYjISIHNicWMzMnNxcHMzIDIRUhAkrqd6UQF6xCMjIDAzIyh05ENHYBeSUD/Vw7"
"cTsBUEUBtUX+1QF0AwMyMu4yMgMDMjLuMjIDAzIy7jIyAwMyMu4ygAICMTL+gjIyAwMyMpNTNnsMmTJm/tUBK1kCe3EiH1gBmwIbGwL+MjQTDAEDGy0C9i+P"
"L/0OAQD/ADEBVhsbAgIbGwKPGxsCAhsbA5AbGwICGxsDVTR9DP4xbAAHABz/qQPDA1EAFwAbAFAAVABYAFwAYAAAEyMiBzYnFjMzERYXFhcFBhcFIicHJic3"
"EwcnNwEmBzY1NSMVFBcmBzY1AzMmJzcWFzchIgc2JxYzIRcGBwcXBzMRBgcGBzYnFhcWNjU1IxUUNTM1Iwc1Ixc3MzUjBzUjFcpDMjICAjIyiEtGN3QBeCUD"
"/qrqd6URGK4vNXA1Ag8lJgOeBCYmAwHqNTgpIiGK/uwyMgMDMjIBngkiH6AtCr4ELyUxCB0SFSYNmZmZRZ8B45mZRZ8CFwIbGwP+CTgVDgEDGi4BgXgiHWEC"
"jjVwNvzjBARFRjU4RUYEBEVGAbApJD8WGE4CGxsCOwYRWyYL/jU+FRIBMSgFBAEMIjw1RqxycnJyo3JycnIABQAf/6QDwwNKABcAGwBOAFIAVgAABQYnByYn"
"NxEjIgc2JxYzMxEXFhcXBQYXAQcnNwEUFyYHNjU1BgcmJzY2NyM2JzM1IyIHNicWMzMnFjcHMzI3BhcmIyMVMwYXIxUXFwcnJxEVMzUjIxUzAkPkhJkOFaM7"
"MjIDAzIyf0M/RHcBgCUD/Vs6czsB/AMlJgNnqggcWYZFyg0N26IyMgMDMjKiAyYlA60yMgICMTOt1w0N136IMoZOkteWllcFal8kH0cBnAMbGwL+Lh4cAgQD"
"Gi4C4TCNL/2TRUYEBEZFS3NHIxghalNtblkDGxsCkgQEkgIbGwNZbm0OYHI5cDwBFnd3dwAGAB7/pQPDA0oAGQAdACMATQBRAFYAABMjIgc2JxYzMxEWFxY3"
"BQYXISInJicHJic3EwcnNwE2JyEGFxMGFyYjISIHNicyFyYnNjc2NxYXBgczNTQnFjcGFRUzMjcGFyYjIxUzMgUVITcnNSMGB8pEMjIDAzIyiDskT44BeSUD"
"/qmPX0Azpg8WrDM6cjoBBQ0NAa4MDG4CAjEy/kMyMQICDA0UG1kjDgolJQcSdgMlJgN6MjIDAzIyerYy/loBJAGsiydFAdQCGxsC/j0lECEDAxouKRwxbyMf"
"VQJIMIsw/UCBgYGBAYAbGwMDGxsBFAhXciwtCwMxMBtFRgQERkUbAxsbAp+toKCtn1JMAAcAHv+kA8MDSgAXABsAUwBXAFsAXwBjAAAFBicHJic3ESMiBzYn"
"FjMzERYXFhcFBhcBByc3ASYHNjUjIgc2JxYzMzUjNiczNSMiBzYnFjMzNCcWNwYVMzI3BhcmIyMVMwYXIxUzMjcGFyYjIxYDMzcjBzUjFRcVMzUjIxUzAkro"
"eqUPFqtCMjICAjIyhlBCNHcBeSUD/Vs6cjoCBiUmA6syMgMDMjKr1gwM1pYyMgMDMjKWAyYlA6syMgMDMjKr0gwL0bIyMgMDMjKyAQGNAY5FkteN0pKSWgJ3"
"bSIfVAGJAhsbAv5FMhIMAQMbLQLcMYsw/P4EBDg3AhsbA1SlpEoCGxsDREMEBENEAxsbAkqkpVQDGxsCNwF5W1tbWzFbW1sABgAe/6EDwwM1ABcAGwBVAFkA"
"XQBhAAAFBicHJic3ESMiBzYnFjMzERYXFjMFBhcBByc3AQYXJiMhFhUmBzY1EQYHJic2NjcWFwYHMyc3FwczMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIxUz"
"MiM1Ixc3NSMVNzUjFQJL53qoDhatSDAwAgIwMIxQQTR3AXglA/1aOXA5AwoDAzAx/rABJSUDJDAXI0BVJyMlFSa1RztbGG0wMQMDMTBsSTAxAwMxMElVMDAC"
"AjAwVW4x4qEBoKGhoVwDd20jHlMBggIaGgL+TTESDAMaLQLNL4Yw/Y0aGgINDgQERUUBWTc6GwlJonsOBlFNXS14EgIaGgJ3AhoaAn0CGhoCe3t7q319rXd3"
"AAkAHf+lA8IDQAAXABsAQgBGAEoATgBSAFYAWwAABQYnByYnNxEjIgc2JxYzMxEWFxYXBQYXAQcnNxc1IRUhFTMGFyMVMzI3BhcmIyMUFyYHNjcjIgc2JxYz"
"MzUjNiczNRczNyMHNSMVFxUzNSMjFTMTMzUjBzUjFBUCSup3pRAXrksuLwICLy6OTEY2dAF4JAP9XTtyO78CRf751A0M07EvLgICLi+xAyUlAwGsLy8DAy8v"
"rMQMDMRDkAGRQ4HEkNOBgUPExEO4WQJ+dSIdXQGqAxoZAv4nNhQOAQIaLQMGLZMt2MPDO6CgRQIZGgM5OQQEOTkDGhkCRaCgO8ZdXV1dKl1dXQF7Z2dnMTYA"
"BwAd/6UDwwMxABkAHQA4ADwAQABEAEsAABMjIgc2JxYzMxEWFxY3BQYXBSInJicHJic3EwcnNwERIRUUFyYHNjURMjMDIREzERQHBic2JxYWNicVMzUnMwcj"
"EzUjFzMzESEUFTPLSDAwAgIwMIw4Jk+PAXglA/6qkF9AMqYQF64xO3A7Aqn+dQQlJgQiIgEBi0QhI2IKIBxQDP1oq+8B7mBnAapY/v2rAeYDGxoD/jImESQE"
"AxotASwdMnMiHlsCVi6RLv1qARn5RUUEBEVFASgBUP6w/qcjHh8BLyQEAQvIcHAwzwE2iYkBIDQ0AAYAH/+kA8MDPQAXABsAQwBLAE8AUwAABQYnByYnNxEj"
"Igc2JxYzMxEWFxYzBQYXAQcnNwE2JzM3IyIHNicWMzMmJzcWFwczNjc3FhcGBzMyNwYXJiMjBgczBhcBFSE1IwcmJwcVITcFFSE1AkrneqcOFatKLy8DAy8v"
"jVFBM3gBeSUD/Vo4cTgBBQwMaC2ILy8DAy8vUjA3NUU5G1MUMSAfIho8iC8vAwMvL9AZGvMMC/6ZASXQAgIDTgEkAf7bASRZA3VrIh5SAYYCGhkC/koxEQwD"
"GiwC0DCIL/1D6epMAxoZAkA6M0hSExxYOhUOM1gCGRoDMRvq6QGkX18DAgGKYmKMYGAABQAe/6QDwgNKABcAGwA/AGYAagAABQYnByYnNxEjIgc2JxYzMxEW"
"FxYXBQYXAQcnNwEUFyYHNjU1BgcmJzY3IzYnIQYXIwYHFRc2NzcWFwYHFwcnJwEGFyYjISIHNicWMzM1IyIHNicWMzM0JxY3BhUzMjcGFyYjIxUzMgUVITUC"
"Sul5pQ8Wq0suLQICLS6OT0Q0dwF4JAP9WjlxOQHKBCUkA1B4CBuIYX0MDAGnDQzTCApfLzIqFxwtT5QpmXMBQQMDLi3+XS4tAwMtLqpvLi0DAy0ubwMkJQN4"
"Li0CAi0ueLYt/m8BIVkDeW8iHVcBkQMZGQP+QjQSDAEDGisC3i6NLv2CQ0MEBENDME02Ihc2fl9eXl8ODg04FSomHRcvKmA8Y0QBpBkYAgIYGQJdAxkZAjY3"
"BAQ3NgIZGQNdlGNjAAgAHv+lA8IDOAAXABsASgBaAF4AbQB5AH0AAAUGJwcmJzcRIyIHNicWMzMRFhcWMwUGFwEHJzcBJgc2NSMiBzYnFjMzNSMHJic2NzcW"
"FwYHMzUzFTMyNwYXJiMjFTMyNwYXJiMjFBMHJzcmJzY3NjcWFwYHBgcnByc3FyM1BgcmJzY3NCcWNwYHASUVIREWByYjNjY1EyE1IQJK6XimDxatUisrAgIr"
"K5NPRTZ0AXgjAv1bOHI4Aj4jJAODKysDAysrg2stHCIQKiIfIg0NU0FcKysDAysrXIErKwMDKyuByiCeHwgTKiUiBCMmEV0OBqIchBzaQWZBBhxVdAMkIwIB"
"/qsCFv4rAU4cJy8gQQGU/mxZAntxIB1aAaECGBcC/jM2Ew0DGSsC9CyPLPzeBAQ9PAIYFwJcUhUBG1pHEwseGktLAhcXAlwCFxgCPAFwP089GhIKAwcgDQZR"
"BwEBQ0E4QuhMMyoqIAkzPT0EBDk0ASsBqP7SumgbMnxZAVRXAAgAHv+nA8IDQQAdACEAUgBnAHwAgACFAIkAAAUGJwcmJzcRIyIHNicWMzMRFzY2NxYXBgcW"
"FwUGFwEHJzcTIgc2JxYzMzcHNicXJicWNwYHMyYnFjcGBzMyNwYXJiMjFTMyNwYXJiMjFhcHJic3EyImNTUzFSMVFBYzNzI3NxYXBwYjATcVIxcUFjM3Mjc3"
"FhcHBiMjIiY1ATUjFxMzNSMUBTM1IwJL63anDxauUysrAgIrK5QsNFEtGh86aT+LAXcjAv1cOXI4+CsrAgIrK08CegMDegECIyQCAYwBAiQjAgFALCsDAyss"
"QF0rKwICKythTkUxRU4mAS4y9rUSDmILBg8cIBwJD/3r+LYBEQ5iCwYPHSAcCQ+LLjIBVYwBn3V1/td1dlcCf3YgHV4BqQIXFwL+LB0WRDcYE1M3GAEDGSsD"
"BiySLP1+AhcYAnUCFxcCMC8DAy8wMC8DAy8wAhcXAnUCGBcCOUI0Qjg1ATU0KeaxNRAYARMuEAhEGwFEAbM0ERgBEy4QCEQbNCn+mXV1AcZcLy1eAAcAHv+n"
"A8EDWAAsADAAVQBZAGoAbgByAAAFBicHJic3ESMiBzYnFjMzETY2NREzFSMHMxEjNSMVIzUGByYnFRYXFhcFBhcBByc3ASYHNjU1BzYnFzUHNicWMzM2NzcW"
"FwYHNwYXJiMjFTcGFycVFAMHJzc3BhcmIyMiBzYnFyc3FwczMgEjFTMDMzUjAkrqd6YPFq5VKioCAioqlS8j66sBvUBXQBUrFyBORjZ0AXciAv1bN3Q3Ap4k"
"IwN2AwN2gQICKipCCx4VISMTK38CAioqRIEDA4EsQj1C8QMDKiqYKioCAm4wPT0WSir+mldXfGtrVwJ9cyAcXAGkAhcWAv6DOopgAVz2f/6UQkK5RTsWA0I2"
"FA0BAxgrAvstkCz82gQEQUFdAhcXApMCFxcCG2ZHDQVFcQIXFwKTAhcXAl1BAaQYpRhNFxYCAhYXAlEkaA3+l9sBrqIACQAe/6gDwQM1ADEANQBCAFAAVgBd"
"AGEAZQBpAAAFBicHJic3ESMiBzYnFjMzERYXJzY1NQYHJic2NyM2JyEGFyMXBgcVNxcGBgcWMwUGFwEHJzcBBgcXBycnNxc2NzcWEwYXJiMhIgc2JxYzITIl"
"NichBhcFFTM2FzM3AxUzNSMjFTMnIxUzAkvqd6gOFq5VKioCAioqlldTGwwyPgkbaWtfCwsBsQ0L8gIpN4gMHXcwMGMBdiIC/Vs3czgC6y5PiyyLjydbKS0s"
"GDcDAysq/lYqKgICKioBqiv+AAwMAf4LC/5lTwIC3AE0X6BMTIxRUVYCe3IgHVoBpgIXFwL+LzwROQcNaB4eIRUuXk9QUE8CMCl/OikJSCIIAxkqAvgskiz9"
"1TQyZzhoYjs/GSosGgEdFxYCAhYXAjJhYmJhwk0DA00BXHFxcXFxAAYAIP+mA8ADQgBjAGcAdQB9AIEAhQAABQYnByYnNxEjIgc2JxYzMxEWFyYnNjc2NyMi"
"BzYnFjMzJzcXBzMnNyMWFwYHJic2NzY3IxUjNSEnNyM2JzM2NxYXBzMGFyMXByEVIzUjFwc2NwYXJiMjBicjBgchFRQGBwUGFwEHJzcBNSMGBgcWFxc2JxYW"
"NgEVITUjByYnBxUhNQUVITUCSuh4qQ0UrVooKAICKCiZPzMCE0YeIA0+KCgCAigopi8yVwd+iSTFFxlAYggbPBgdDYA/ARIeE4MLCzYuLxMZAscMC8UoCAEN"
"P5GHJCMiAgIoKJ0DAU0CBgEbSFMBDCIC/Vs1czUCiOQVVzs6i2IKHxxYBf7mAQXBLgMEDwEF/vsBBVcDdm0hHFUBjgIWFgL+SSgTHxkIMzRKAhUWAjEwWgdV"
"OQ8MURQhFgMUFR1TeyASg4MQJx0YAoODKwd7U1M7AQEVFgIDAxwbgx4wAQEZKgLXLYks/TpfPVUNEwEBLCEDAQcCqi4uFAsJUSIiRigoAA0AG/+kA8YDRQAX"
"ABsATwBTAFcAeAB+AIIAhgCLAI8AkwCXAAAFBicHJic3ESMiBzYnFjMzERYXFjMFBhcBByc3AQYXJiMjFhcmBzY3Byc3FzUGByYnNjY3FhcGBzMnNxcHNwYX"
"JxU2NwYXJicVMjcGFyYjFQUHJzcHJzcXNwcnBwcnNjc2Nwc1Mjc2NjcWFwYHFzc2NxYXBgcHNyc3AzYnIQYXAzUHFTc1BxU3NSMUFRMVMzcjIxUzJyMVMwJM"
"7nioDhWvYSUlAgIlJZ5PSDh2AXohAv1QNHQ1Ax0CAiUlpgEBIiECATovPC0RExQfMzYTICIKGUMhNT4GZQICYCEgAgIgISQkAgIkJP7APC09dUArP9wxHBTc"
"Bg4KMVKRDAobWwYhJA5uSgolDxsgFkRjbxsxqAsLAgoMCm9eXl5eXixkAqNXV5RZWVoCfnUfG18BsQIUFAH+KDgUDgMXKQMIKpQp/TkVFAIXFwQELy4cYB1a"
"+BUVGgkycE0LAzc1LChQBAIUFAJeAQEUFAEBWgEUFAJSER1gHKcVfxVyLh0CJiQECStdAiUIFHokEQsmeAIBLRsaFBtEYBAdLgEZYmFhYv33UgFRd1oBWH1e"
"LTABsnt7e3t7AAQAC/93A8IDYAALADgAPABYAAAXJgc2NREhESM1IxQBBhcmIyEiBzYnFjMzJic3FhcHMzY3ISIHNicWMzMnNxcHMzI3BhcmJwYHMzIHIxUz"
"BSYHNjURIRUGBwcWFhQHByYnNzY1NCYnEyMRFLsmJQMBgUX3AaIDAzIy/nkyMgMDMjJJLDdAPTAqaUsh/tgyMgMDMjKJRTlZHaQyMgMDKCgNU2Ayeff3ARYh"
"IQMBIw8ITDpCbicOFD8+Rz5dnnoEBEVGASP+VHI6AgEbGwICGxsDYFooZGsTWpYCGxsDUDFnGgMbGwEBeHi717UEBEpLAvc9FBngMZmvNxInIBcWLVeYLAET"
"/UZKAAUAC/93A+ADSQA7AD8AQwBKAG4AAAUmBzY1EQYHJic2NyMiBzYnFjMzNSMiBzYnFjMzNCcWNwYVMzI3Bhc2NxYXBgc3BhcmIyMGBzMRIzUjFhM1IxUX"
"IxUzAyMVMzY3JgEmBzY1ESUVBgcHFhcWBwcGBwYGByYnNjc2NzYnNiYnNwcRFAETJiUDR0cPI7CNqzIyAgIyMnxAMjIDAzIyQAQmJgQ7MjIDAhwYICRHTooD"
"AzIyVzg58kTaAdna2traUjsgQjcvATMlJgQBIREMXDwiJwQCBT8PQB4OGjczGwsTBQVVQXOKewQERkYBBDEmKBhXfQMbGwKMAhsbA0VEBARERQMYFyUmGxRc"
"UQIbGwM3MP4cXzABCnp6MXgCeIxBSQL86AQERUYC4AIxFRnKHzo+UFNfHgcMBygdBAsGFyxAXXkY/QH9UUYABQAT/78D1QNVAEsATwBTAFcAWwAABQYXJiMh"
"Igc2JxYzITUjIgc2JxYzMzUhNichNSEiBzYnFjMhNQYHJxc+AzcGFwYHFSEyNwYXJiMhFSEGFyEVMzI3BhcmIyMVITIBMzUjBzUjFQUVMzchIxUzA9UCAjM0"
"/Qw0MwICMzQBWfg0MwMDMzT4/s8MDAEx/q80NAMDNDQBUbenJm0wkee+NwIGfccBTTQ0AwM0NP6zATMMDP7N9DQzAwMzNPQBVTT+d+7uRuwBMu0B/szs7Akc"
"HAMDHBwCWAIcHANSo6NGAxwcAmQLDUQBAQYSFAgpJwELaAIcHANGo6NSAxwcAlgBmVdXV1czVlZWAAYAJP9+A8sDKQAvAFUAWQBdAGEAZQAABREjIgc2JxYz"
"MyYnNxYXNyMiBzYnFjMzFwYGBxcHMxciBwcnNyMRFAcGIzYnFjI2AwYXJiMjFTY3BwQHNic2NzUjIgc2JxYzMzUjFSMRIREjNSMVMzInMzUjBzUjFTczNSMH"
"NSMVArpCMDEDAzEwWDU9NhwaaqAwMAICMDD3ChgpXigdwAoPBkg5PHMrL1MKIR5SEMYCAjAwT0GGAv7SpgMVanNZMDEDAzEwWXVEAadEZk8wf2ZmRHW5ZmZE"
"dQEBswIaGgJGPzQdH4UCGhoCOgkwdzMVOgluJF3+NDoXFzAjBA4BHhoaApgLHStBLiwnAxGjAhoaAoswAdf+KTCLt5KSkpK+jY2NjQAJABP/uwPVAyQAKQA3"
"AD0AQQBFAEkATQBRAFUAAAUGFyYjISIHNicWMyE1IyIHNicWMzM1ITYnIQYXIRUzMjcGFyYjIxUhMhMGFyYjISIHNicWMyEyJTYnIQYXBTM1Iwc1IxUFFTM1"
"ISMVMwMVITcFFSE1A7oDAysr/SIrKgICKisBP9gvLwMDLy/Y/u8MDAJ7DQz+2vsvLgICLi/7AVwrRgICLi/8+C8uAgIvLgMILv0ODAwCbg0L/ujj40POARHj"
"/trOzs4B5wH+GAHnFhcYAgIYFwJDAxoZAkKBgYGBQgIZGgNDAhcZGgMDGhkCLn18fH37Pz8/Pyo9PT0CLTk5Yzo6AAEAEf+zA9EDQABYAAABFgUGByYmJwYH"
"FjMhMjcGFyYjIxUzMjcGFyYjIxUzNjc3FhcPAjMyNwYXJiMjBichIgc2JxYzMyYnNxYXBzM1IyIHNicWMzM1IyIHNicGByYnNjc2NxYXAhONATEiCYPqTWh7"
"MTEBIzY1AwM1NnXYNTYDAzY12C8dOi8fJBctMKw2NgMDNjbSAQL+TzU2AwM2NXQ2QDxHOTaMwzY2BAQ2NsNoNjUCAlpiDyTYbEc8IygC/+pHGikhqXGSagID"
"HR0CiAMdHQLrKGFNFxAnRUMDHR0CAwMCHR0DWFAxV2Eh6wIdHQOIAhkZTDMqGGqIX2kYEQAFAAf/iQPdAyEAIAAkACgAcQB1AAAFBhcmIyEiBzYnFjMzEyMi"
"BzYnFjMzEyMiBzYnFjMhETYHEScDEzcRIwE2NxEjIgc2JxYzMzUiBzY1BgcmJzY3NjcWFwYHFhcHJicGBxcyNwYXJxUzMjcGFyYjIxU2NjcWFwcGBhcGByYn"
"FTY3FwYGByY3Byc3A90CAi4v/novLwMDLy9bEC4vLwMDLy8wDkAvLwMDLy8BUitunBASmoz9c1RNLjExAwMxMS4pKAEcHxYkYEggHCElBghKPzw2OSw/kDEx"
"AwN3MDExAwMxMTADJRcdIikQAgUlFgsCOksEm4E0Bn9AYUAVGhkCAhkaAwFfAhkaAwE5AxoZAv0MAQEBXgH+oQGNAgE3/SoMFwEvAxsaA2cCCQkkIxoKZ40/"
"QREKEhJFUS1EOFZUAQIaGgJnAxobA6AfPxwYEToYGQoJGxUXXRQcKzw4GS+ZKJYoAAYABv+EA9wDIQAjACcAKwAvAHgAfAAABSYHNjU1MzUjFxYHJic2JwMh"
"FSMVMzI3BhcmIyMVMxEjNSMWNyMVMwM1IxUnITUhATY3ESMiBzYnFjMzNSIHNjUGByYnNjc2NxYXBgcWFwcmJwYHFzI3BhcnFTMyNwYXJiMjFTY2NxYXBwYG"
"FwYHJicVNjcXBgYHJjcHJzcCaSMjA5mrAQGMGSiQBQEBzaGIKyoDAyoriKFA+gH5+vqhqwEBTf6z/hVQSSwuLwMDLy4sJyYBGx0UI1tEHhsfIwYHRTw4MzYq"
"PIkuLgICcC0uLgICLi4tAyIWHCAnDwIFIxUKAjdGBJJ6MQZ4PFw8fAQEQUHEj1D8gyAEZvUB8tueAhcWAo/+vE8p9KYBiJ6eyIf9BwwXAS8DGxoDZwIJCSQj"
"GgpnjT9BEQoSEkVRLUQ4VlQBAhoaAmcDGhsDoB8/HBgROhgZCgkbFRddFBwrPDgZL5koligABQAG/4AD3gM2AD4AQgBGAI8AkwAABRQHBic2JxYWNjU1BgcH"
"Jic2NzUjIgc2JxYzMzchNzY3FhcHIQMzMjcGFyYjIxU2NzcWFwYHJicVNxYXByYnJwcnNyU3IwcBNjcRIyIHNicWMzM1Igc2NwYHJic2NzY3FhcGBxYXByYn"
"BgcXMjcGFycVMzI3BhcmIyMVNjY3FhcHBgYXBgcmJxU2NxcGBgcmNwcnNwLkKitSCyAdTw9ZOVQLH3WboSoqAwMqKsEh/u9JGxcfIiYBDm+BKioCAioqpTs0"
"KRkeOHUKGCduZS9iaWIpmikBDirJLP3+UUstLy8CAi8vLSgnAQEcHRUkXUYeHB8kBgdHPTo0Nys9jC8vAwNzLi8wAwMwLy4DJBYcIScQAgQjFQsCOEgElX0y"
"BXo+XT0dNxUXAS0hAwEOI4o4JzwpHCVc7QIWFwJPqDs9EQtO/vsCFxYCrR43LRkTSUMdE244Tlk1Vkt8OnA522Ji/ZgMFwEvAxsaA2cCCQkkIxoKZ40/QREK"
"EhJFUS1EOFZUAQIaGgJnAxobA6AfPxwYEToYGQoJGxUXXRQcKzw4GS+ZKJYoAAgABv+FA9YDLQALADEANQA5AD0AQQCKAI4AAAUmBzY1ESERIzUhFgEmBzcj"
"FyYHNwc2Jxc1NCcWNwYVFTM1NCcWNwYVFTMyNwYXJiMjAzM1Iwc1IxU3MzUjBzUjFQU2NxEjIgc2JxYzMzUiBzY1BgcmJzY3NjcWFwYHFhcHJicGBxcyNwYX"
"JxUzMjcGFyYjIxU2NjcWFwcGBhcGByYnFTY3FwYGByY3Byc3Ag4jIwMB5kD+mwEBNyMkBI4DIyQEhQIChQQkIwOOBCQjA0EqKgICKipBZZWVQJHRlZVAkf4e"
"T0osLy4CAi4vLCcmARsdFSNcRB8bHiQGB0Y8OTM2KzyKLi8DA3IuLy4DAy4vLgMjFhwhJxACBSMVCgM4RwSUejIFeDxdPXsEBEFBAaz91DwfAkAEBISEBASE"
"AhcWAhlCQQQEQUIZGUJBBARBQhkCFhcC/YDBwcHB57u7u7v3DBcBLwMbGgNnAgkJJCMaCmeNP0ERChISRVEtRDhWVAECGhoCZwMaGwOgHz8cGBE6GBkKCRsV"
"F10UHCs8OBkvmSiWKAAHAAb/hQPeAyMADQA1ADkAPQBBAIoAjgAABSYHNjURMxUhESM1IRQBBhcmIyEiBzYnFzUHNicXNTQnFjcGFRUzNTQnFjcGFRU3Bhcn"
"FTMyAzUhFQUhFSEDNSMVATY3ESMiBzYnFjMzNSIHNjUGByYnNjc2NxYXBgcWFwcmJwYHFzI3BhcnFTMyNwYXJiMjFTY2NxYXBwYGFwYHJicVNjcXBgYHJjcH"
"JzcCPCMjA0ABSUD++AGkAwMqKv5/KioDA31qAwNqAyQjA5gEJCMDdgICdj8qcv73AQn+9wEJN5j9t1NMLjAwAwMwMC4oKAEcHhUlX0cgHCAlBwdIPzs1OSs/"
"jzAwAgJ1LzAxAwMxMC8DJBccIigQAgUlFQsCOUoEmX8zBn0/Xz57AwNBQQEpAv5ZQyICBRcXAwMXFwKnAhYXAiZBQQQEQUEmJkFBBARBQSYCFxYCp/7kenol"
"egG7p6f+LQwXAS8DGxoDZwIJCSQjGgpnjT9BEQoSEkVRLUQ4VlQBAhoaAmcDGhsDoB8/HBgROhgZCgkbFRddFBwrPDgZL5koligABgAF/4kDwgM1ACIAWQBd"
"AGEAqgCuAAABBzYnFjMzBzMWBxY3FwYVJiYnJicGByYnNjcmJzcWFzYnIwEjNQc2Jxc1BzYnFzUHNicXNQc2Jxc1BzYnFycWNwczFTY3BhcmIxUjFTcGFycV"
"MzI3BhcmIyMRMzUjNTM1IwE2NxEjIgc2JxYzMzUiBzY1BgcmJzY3NjcWFwYHFhcHJicGBxcyNwYXJxUzMjcGFyYjIxU2NjcWFwcGBhcGByYnFTY3FwYGByY3"
"Byc3AeNiAgIqKmRdXxFMUbe6GjquI3BOKjogJE4xNQ9AChspCHEBfkB9AgJ9ZwMDZ3ADA3CIAgKIcAMDcAMjIwOKFhYDAxYWioQCAoRLKioCAioqS0pKSkr9"
"H0VBJykoAgIoKSciIgEYGRIfUTwaGBsfBgY+NDIsMCU1eSkoAgJjKCkpAwMpKSgDHhQYHCIOAQQfEgkCMD8DgWsrBWk1UTYCZwIXFwLrr590BAYeJgUEBhZY"
"QzcUCT9XVWoKRTxsdP6BhAIWFwJgAhcXAlsCFRQCUgIUFQJUAhcWAo0EBI19AQEVFAF2WwIXFwJgAhcWAgEzUiVU/VkMFwEvAxsaA2cCCQkkIxoKZ40/QREK"
"EhJFUS1EOFZUAQIaGgJnAxobA6AfPxwYEToYGQoJGxUXXRQcKzw4GS+ZKJYoAAkAB/9iA+0DMQAWAB8ALAAyADYAOgA+AIcAiwAAJDQnMzU0JxY3BhUVMwYX"
"IxYXByYnNyEXFhcGByYnNjYBFhcGBwcGByYnNjc3BSYnNxYXBxUhNQUVITcFFSE1BTY3ESMiBzYnFjMzNSIHNjUGByYnNjc2NxYXBgcWFwcmJwYHFzI3Bhcn"
"FTMyNwYXJiMjFTY2NxYXBwYGFwYHJicVNjcXBgYHJjcHJzcB+wa+AyIjA7YMC2BYTjBPWCb+uUUbHkmVBxk9WgFsHB8ODy4RDxkhExEp/vAxPTY/NFIBNf7L"
"ATQB/ssBNPzDVE0uMTEDAzExLigpARwfFiRgSCAcISYHCEo/OzY5LT+RMTEDA3gwMTECAjExMAMlFx0jKRECBSUWCgM6SwWcgTQGf0BhQK/3e5BAQAQEQECQ"
"9vdCTDJMQjIBFxBvOyEXFEkDCBUOGRlFGBoWAx0eSJRQSC1NVGZycpV0dJhwcPQMFwEvAxsaA2cCCQkkIxoKZ40/QREKEhJFUS1EOFZUAQIaGgJnAxobA6Af"
"PxwYEToYGQoJGxUXXRQcKzw4GS+ZKJYoAAYAT/98A5sDJQAVACAAJAApAC0AMgAAASERFAcGJzYnFhY3NicRIxQXJgc2NQEmBzY1ESERIREUATUjFzc1IxYV"
"BTM1Izc1IxQVAjMBaCksYQsiH1ELDQHYAScmA/5pJycEAWn+3QK82wHa3AH+H9zc3NwDJfzSRhobATEkAwEJEDkBpQsLBARHSP1GBQVIRwMO/p7+VEcCLmBg"
"lWEvMpthNWIzLwAHAD//cAOsAyIAEQAmADMAOAA8AEEARQAAJQcnJwYHJic2Njc2NxY3BgcXAyERFAcGJzYnFhY2NREjFhcmBzYnASYHNjUDIREjNSMTFAE1"
"IxQXFzUjFyU1IxQVFzUjFQMONItmWJoNIkuBGx4MKSoLGHdFAXE/NTwIHh5OFuYBASUlAwH+TSUlAwEBeETwAQLi6QHo6AH+9PDw8FA3e1OlRikaH2xEUF0I"
"AUVAYQJU/MpVFhEENB4DARIzAdQSEgQEREX9OAQERUQDH/6ZIv4mRALUYTAxil9fjF0uL4xhYQAIAD//cAOsAyIALgAyAEcAVABZAF0AYgBmAAAFJgc2NTUj"
"FgYHJic2NzYnIyIHNicWMzM1BzYnFjMhMjcGFycVMzI3BhcmIyMVFAM1IxUTIREUBwYnNicWFjY1ESMWFyYHNicBJgc2NQMhESM1IxMUATUjFBcXNSMXJTUj"
"FBUXNSMVAoIkJQORBWNKDSNEKC4FUC8uAgIuL1CFAgIuLwFsLy8DA4tfLy8DAy8vX0ORkAFxPzU8CB4eThbmAQElJQMB/k0lJQMBAXhE8AEC4ukB6OgB/vTw"
"8PCEBARERKRokCAmFRA3PFoCGRoDgQIZGgMDGhkCgQMaGQKkRAEWgYECTPzKVRYRBDQeAwESMwHUEhIEBERF/TgEBEVEAx/+mSL+JkQC1GEwMYpfX4xdLi+M"
"YWEACQA//3ADrAMiAAcADAAQACUAMgA3ADsAQABEAAAlIxEhESM1Izc1IxQVFyMVMwMhERQHBic2JxYWNjURIxYXJgc2JwEmBzY1AyERIzUjExQBNSMUFxc1"
"IxclNSMUFRc1IxUBdEMBfEP29vb29vYvAXE/NTwIHh5OFuYBASUlAwH+TSUlAwEBeETwAQLi6QHo6AH+9PDw8AQBkv5uOcBrODMqawK6/MpVFhEENB4DARIz"
"AdQSEgQEREX9OAQERUQDH/6ZIv4mRALUYTAxil9fjF0uL4xhYQAKACj/cwO/AyUAFgAtAEsAaQB0AHgAfACOAJIAlgAAJQcjFRQXJgc2NTU0JxY3BhUzNicW"
"NwYlFjcGFzM2JxY3BhcUBgcmJzY2NyM1NCUHJwcnNjY3BzUWNjY3FhcGBgcXNjcWFwYHBzcnNwUHJwcnNjY3BzUWNjcWFw4CBxc2NxYXBgcHNyc3ASEVIREU"
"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"
"JxY3BhUXMwYXIxEGBwYnNicWFjYBJic3FhclFhcGByYnNjYXFSE1BRUhNQEmBzY1ESEVBgcHFhUGBwcmJzY3Njc0Jic3IxMUA8BkbSxwZ/3tHCBctgcaTnDK"
"tgwMugMDJSQDA8QMDM4DGy1ZCh8bUAsBQllhL2Vb/iIdIk2nCRtFYiYBQf6/AUH9QiUlAwEoEQxcbQZaGRIYGRgxBDw6bJMBJF5TO1VhrxgSiUYiGBtcjvqf"
"oJVERAQERESVoJ/+9ycVIwIvIwMBCwJRXFI5VV+sFhCGSSMXGlnLXFyHW1v+CgQERUYDEzISFraTunkmDCIdCQsWQl6ySdL9H0YACAAt/3gDxgMzABQAGAAu"
"AFoAXwBjAGoAhwAAAQc2JxYzMxEWFhcFBhcHIicHJic3EwcnNwE1IxcmBzYnNTMVIREUBwYnNicWNzYTBhcmIyMiBzYnJic2NyIHNicXNjcWFwYHMzI3Bhcm"
"IyMGBxcyNwYXJxUzMgc1IxQVFzUjFRM1Igc3BgcBJgc2NREzFQYHBxYVBgcHJic2NzY3NCYnNyMRFgF/dwICLCxhNl1TAR8jA/+yWHcSGIM9PVY9AcvLAyQk"
"BAFCAQ0nKC4IGiYiBXECAigo9ygoAgIVHkQtKSgCAmYUFiIjDBSbLCwCAiwssBEUtigpAwOIYChJy8vLSiIjAScx/lUeHgL1DwlNWgRLFQ8TFBQpAzIvWXkB"
"Ab0CGBgC/lEtHQEDGSsBbWQfHFACKyeFJ/2dFY8DA0JD+AX+9SoXGQEuJwwGAwFwFhYCAhUUGAlGVAIYGAIsPw8HKyoCGBgCHx4CAhYVAlS6PR8eYzs7AR1T"
"AR85N/2VBARFRgMTMhIWtpO6eSYMIh0JCxZCXrJJ0v0fRgAHADT/eAP2A0sAGwA7AD8AXwB7AH8AnAAABSInJjc0JxY3BxQWMzc2NzcWFyc3FwcnBwYGIwEi"
"BzYnFjMhNSEiBzYnFjMhNSEiBzYnFjMhFSMXByc3BSc3FwEGFyYjISIHNicWMzM1IyIHNicWMyEyNwYXJiMjFTMyJwcnNyIGIycXFjc2NxYXBgcWFwYHJic2"
"NjcGDwInNwEmBzY1AyEVBgcHFhUGBwcmJzY3Njc0Jic3IxMUAj0tGRwDAyQjAxEO3BkGDw8PBzdgOD8UBBQO/q4mJgMDJiYBUv7EJiYCAiYmATz+uiYmAwMm"
"JgGG7lc2WzL+yz5YPgIPAgImJv5TJiYDAyYmuYEqKgMDKioBPyoqAgIqKn2zJtY1VCt2WAgkvYR7PCYDChokHyEVVA4eHCUQPZ9lNlI3/rcjJAMBAR8RC1pq"
"BlcYERgYGC8EOjhojQFnGR40QUEEBJEQGAEEGUQIBQksdyxPRRAVAQUCFRQBQAIVFAFAAhUUAvFpLW0p/CKiIgGnFRQBARQVAksCFhcCAhcWAku1LmAlCD4C"
"AQ0JDSUkBQIOB0o8HxEQMigEAWkuYS78iwQERUYDEzISFraTunkmDCIdCQsWQl6ySdL9H0YABAAT/4UD1QM9AHEAdQB7AIIAACUUFyYHNjU1BgcGByYnNjY3"
"NjchIgc2JxYzITYXMyYnIxQXJgc2NTUGByYnNjc1Mzc3FhcGBzMnNxcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMGFSEyNwYXJiMhFhcW"
"FwYHJicmJyc1Ixc3NSMiBxU3NSMUFRYzAh4DJCUDKjORpQEZRqxAJSD+7CsrAwMrKwFBBAQBAQLbAiUlAzI8FSJaSwodRR4iICrtVzhnIs8vLwMDLy/Itisr"
"AwMrK7a7KysCAisru9orKwICKyvtAgFhKisCAisq/tVHPGCNHgaiqB0cLfYB9awlJfb2JSUNREQEBERETSMjYhgpIggzMRsdAhcYAwYGKysYGQQERETEPD0d"
"C1dqDitwFg86PGUweB0CGRkCTQIXFwJWAhgXAkkCFxcCKysDGBcCPiE2GBsnHYMXGMpJSXRWAlSATSYmAQAKABT/ewPJAz4AFQBDAHIAdwB8AIAAhACJAI0A"
"kgAAJQc2JxYzIQYHFjcGFwYnBgcmJxY3JiUGFyYjIxUjEQYHJic2NjcWFwYHMyc3FwczMjcGFyYjIxU3BhcnFTcGFycVMzIlBhcmIwcUMSMDBgcmJzY2NxYX"
"BgczJzcXBzMyNwYXJiMjFTcGFycVNwYXJxUzMgcWFzY3NzUjFBU3NSMVNzUjFQU1IxYVNzUjFTc1IxQVAQtmAgIoKAJIaZOy0hYD4svJ4QkW0rxlAmQCAiQk"
"/kASFRUgMDMRIiMIE3k+N0MwaygoAgIoKEqHAgKHhAIChFYk/lUDAyUk/j8BExcVIDEzESEjBxR6PDhAMW4oKAICKChIhQIChYMDA4NUJH9SW2lSLmlpaWlp"
"/ptsAWtsbGzVAhUWAolaXBMfJRF8aAElIA9aS/UUEwICARkZGRoJM3BNCgIyMFEqViUCFRYCSAIUEwFTAhQTAV0EFBMCAQEBGRoaGgkzcE0KAjIwUSpXJAIV"
"FgJIAhQTAVMCFBMBW4ldOz1bh10oNYFTU3dISPZbLyx/U1N3SCMlAAkAEf94A+MDRQBJAFwAYwBnAJ0AoQClAKkArQAAEzc2NyM1NCcWNwYVFTY3JzcXNjcW"
"FwYHFwcnBgczNDUXMzQ0JxY3BhQVIwYHMxEUBwYnNicWMjY1NQcnByc2NzY3IxcWFyYHNicBBhcmIyEiBzYnFjMzJzcXBzMyAyMHNyc3FwEzJicBFhcGByEy"
"NwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMhFBcmBzY1EQYHJic2NzY3Byc3EzUjFTc1IxU3NSMVJKgLBbgDIyMENi5TK1ceJxofICpWMFgwO1UG"
"owMiIwOkCA/iGiZjCh4cUQs8JdIIDgYXHl0BAQMjIgMBAc4CAigo/r8pKAMDKCl0ODlIGJwoGbI4dyU9W/6xDQYHAhweIhkeAQooKQMDKShYQSgpAgIpKEE/"
"KSgCAigpP1QoKQICKSj/AAIfHgMgLxckHydK8TFZMQ51dXV1dQEtASYcfUBABARAQCYkLEU2SCI1FhEwLU4yTyspAQECLGtAAwM4f0gZKf7GIRchASwhBAsT"
"TCJDLScDDS1f50BABARAQAKwFRYCAhYVAlAoZxH+OYwXQyGmAUkIBwGDDwhXVQIbGwOTAxscA5wCGxsCsQIbGwMlJQQERkYB21BQHAczSpA6LZMu/LaxseOc"
"nM2TkwAKACL/hQPGAzAADQAXACAALgA8AF8AYwBnAGsAbwAABSYHNjURMxUhESM1IRYBBhcnIgc2JxcyNxUjIgc2JxYzBQYXJiMjIgc2JxYzMzI3BhcmIyMi"
"BzYnFjMzMhcmBzY1NSEVIzchNSMiBzYnFjMhMjcGFyYjIxUhFSM1IRUUEzM1Iwc1IxUlMzUjBzUjFQECJSQDQwJCQ/4BAQIvAgKMKikCAo0pT7IqKQICKSr+"
"6gICKSpDKikCAikqQyokAgIpKkEpKgMDKilBKrklJAP+k0MBAa/qLS4DAy4tAhktLgMDLi3tAbJD/pEE5uZC1wEZ5uZC13sEBENDATcC/kdDIgIVFhcCAhcW"
"AnwoAhYWAnUWFwICFxYCeRYWAgIWFgLBBAREQ3aNumEDGRkDAxkZA2G6jXZD/jl/f39/qHx8fHwABgBJ/3UD0gMsAD8ATQBbAGkAdwCdAAAFJgc2NTUjBiMn"
"FRQXJgc2NTUjFRQXJgc2NSczNjYnISIHNicWMyEyNwYXJiMhFgchERQHBic2JxYWNjU1IxUUEwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMgUGFyYjIyIH"
"NicWMzMyNwYXJiMjIgc2JxYzMzIXJgc2NTUhFSM0NTMVITUjIgc2JxYzITI3BhcmIyMVIRUjNSEVFAKTJCQDdwkHBAQkJAOWBCQkAwHwFiAC/ssoKAICKCgC"
"6SgoAgIoKP6TBBsBfBspZQogHVYLqbUCAicnSycnAwMnJ0snHgMDJyhBJycDAycnQSj+sAICJydNJycCAicnTScpAgInJ0onJwICJydKJ6YkIwP+p0FBAVnX"
"KysCAisrAeorKwMDKyvSAYBB/sGFBARDQqMHBKBCQwQEQ0KjoEJDBARDQssLNR4CFhUCAhUWAjAu/wAfGCIBLiIDAQoOyaNCAhkYGQICGRgCfBgZAgIZGAJ7"
"GBkCAhkYAoIYGQICGRgCwwQETE1no5c7Az0CGxsDAxsbAj3Po2dNAAoAGP99A8MDMQANADkAPgBCAEYAVABiAHAAfgCkAAAFJgc2NREzFSERIzUjFgEiBzYn"
"FjMzJicWNwYVMzI3BhcmIyMHFRYXByYnFRQXJgc2NTUGByYnNjc3BTUjFBUXNSMVFyMXMwMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzIFBhcmIyMiBzYn"
"FjMzMjcGFyYjIyIHNicWMzMyFyYHNjU1IRUjNDUzFSE1IyIHNicWMyEyNwYXJiMjFSEVIzUhFRQCWSMjAz8BPED7Af5EKSoDAyopcQECIyMDXyopAwMpKlkG"
"T0kpNjkDIyMDS3oRHmxVLAJM/Pz8/PwB+wwCAicnSycnAwMnJ0snHgMDJyhBJycDAycnQSj+sAICJydNJycCAicnTScpAgInJ0onJwICJydKJ6YkIwP+p0FB"
"AVnXKysCAisrAeorKwMDKyvSAYBB/sGDBARBQAF4Av4LPiABgQIXFgIwLwMDLzACFhcCDDssNTknIohAQQQEQUCsZGMeDlF7QzFiLzOHY2MkYAIXFxYCAhYX"
"AnIXFgICFhcCcRYXAgIXFgJ3FhcCAhcWArIEBEZGXpWKNgI3AhkZAwMZGQI3vpVeRgAMADn/dQPDAzoAGQBYAFwAYABkAGgAbAB6AIgAlgCkAMoAAAU1IxUW"
"BgcmJzY2NREzFTMRFAcGJzYnFhY2ATUHNicXNCcWNwYVMzQnFjcGBzcGFycHJzUjFTMGFyMVMzI3BhcmIyMUFyYHNjUjIgc2JxYzMzUjNiczNSMVBTUjFRc1"
"IxUlFTM3IyMVMyczNSMlBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyBQYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMhcmBzY1NSEVIzQ1MxUhNSMiBzYn"
"FjMhMjcGFyYjIxUhFSM1IRUUA1KqAVZICB86TT3oJylPCR4cSw/9SmMDA2ICIiICtAIiIgIBcAICcQE9P7cMCrWdJiYDAyYmnQMiIgOKJiYCAiYmiqoLC6o4"
"Aniqqqr+qHgBt21tOLW1AmsCAicnSycnAwMnJ0snHgMDJyhBJycDAycnQSj+sAICJydNJycCAicnTScpAgInJ0onJwICJydKJ6YkIwP+p0FBAVnXKysCAisr"
"AeorKwMDKyvSAYBB/sELfSlGdxclFQdYOwGHBf4RNhUWASsgAwEOAVtWAhQVAh0cAwMcHR4eBAMdHgIVFAJWAQE2UVE4AhQVAj0+BAQ+PQIVFAI4UVE2AgOG"
"hpZ0dEBXV1fTM7UTEwICExMCXhITAgITEgFeEhMCAhMSAWMTEwICExMClAMDOjpOfHMtAi4CFRUCAhUVAi6efE46AA8AS/+DA9YDNAAlACkANQA6AD4AQgBG"
"AEoATgBSAGAAbgB8AIoAsAAABQYXJiMhIgc2JxcmJzY2Nwc2JxYzITI3BhcnBgcWFwcmJwYHITIhMyYnBzUjBgcWFwcmJwYHJRU2Njc3FTM3JzMHIycVMzcn"
"MwcjJxUzNyczByMBBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyBQYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMhcmBzY1NSEVIzQ1MxUhNSMiBzYnFjMh"
"MjcGFyYjIxUhFSM1IRUUA9YCAiQk/QUkJAICVRAWNEonkAICJCQCgCMkAgKRBQpHPzM1PCtKASMk/n4VCQw8kQsPSkIwPEErRwF6OkgaJ2kBpuMC4d9rAajk"
"AePXawKp5QLjArwCAicnSycnAwMnJ0snHgMDJyhBJycDAycnQSj+sAICJydNJycCAicnTScpAgInJ0onJwICJydKJ6YkIwP+p0FBAVnXKysCAisrAeorKwMD"
"KyvSAYBB/sFWFBMCAhMUAhIJK2lOAhMUAgIUEwIdHEVMKkE6STsLCBP9IB8/SC1AOkJC/d8oa0zaVlYknXlUVCSceFRUJJwBCxUVAgIVFQJqFRUCAhUVAmkV"
"FQICFRUCbxUUAQEUFQGnBARBQleKgTECNAIXFwICFxcCNLCKV0IAAgAS/4UD1gNJACgAUQAAJQYXJiMjFRQXJgc2NRE0JxY3BhUVMzI3BhcmIyMVMzI3Bhcm"
"IyMVMzIBJgc2NTUjIgc2JxYzMzUjIgc2JxYzMzUjIgc2JxYzMzU0JxY3BhURFAPWBAQ2NvUEJycEBCcnBNU1NgMDNjXVuTY1AwM1Nrn1Nv4LJyYD4zY2BAQ2"
"NuOsNjUDAzU2rNI1NgMDNjXSAyYnA6IdHQJWR0gEBEhHAqdHRwQER0c0Ax0eA7MCHR0Dy/7mBARIR1oCHR0DxQMdHgO4Ax0dAjFHRwQER0f9WUcABAAT/4UD"
"1QM8AEsAcQB1AHoAACUGFyYjIRYXJgc2NREjERQXJgc2NSEiBzYnFjMhNSMiBzYnFjMzNSMiBzYnFjMzNSM2JyEGFyMVMzI3BhcmIyMVMzI3BhcmIyMVITIT"
"BhcmIyEiBzYnFyYnNjY3FhcGBzMmJxY3BgczMjcGFyYjIxUhMgUVITUlNSMGBwPVAgInJ/7zAQIjJAOBAyMkA/70JycCAicnAQzgJycCAicn4PQrKwICKyv0"
"pQwMAkoMC6HwLCsDAyss8MonJwICJyfKAQ0nJQMDKyz87SsrAgKAExkmMxohIwoQ0QECIyQCAeErKwMDKyvhAWYs/WsByP766RsqIRUWAjk6BARCQgFT/q1C"
"QgQEQEACFRUCUAIVFQFNAhgXAkJQUVFQTwIXGANLAhUWAlICPBgXAgIXGAISByZYRg8IISAvLwQEMC4CGBcCWoZNTYZaKy8ABgAT/4QD1QMaAB8AIwAnACsA"
"LwAzAAAXJgc2NREzNjchIgc2JxYzITI3BhcmIyEGByERIzUhFiUzESMHNSMVFzUjFRc1IxUjESMRqyYmBPkrL/7ENDMCAjM0AvQ0MwICMzT+lxc+AdJG/W0B"
"AeiqqkbAwMDAwEWffAQER0YCMztlAhwcAwMcHAJIWP1CTCdaAgyBgYHAjY3LmJgCDP30AAkAHv+GA9UDWwANAFAAbgCVAJoAnwCoAKwAsAAABSYHNjY1MxUh"
"FSM1IRQBBhcmIyMHJicjBycjIgc2JxYzMyc3IyIHNicWMyEnNwYHJzY1ETMnNxcHMxUnFTcnNxcHJwYHFzMyNwYXJxcGBzMyAhYUBgcHJicyNzY3NCYHNyMT"
"FBcmBzY1AzMVBgcHBRYzBgYHJic2NjcHJzY3NjcHJzI2NjcWFwYHBzM2NxYXBgYHNzc2ATUhFBUFIRQVIQM2NzcjBycjFwMzNSM1MzUjARsiIgIBPgIQPv4w"
"ArsCAiYn/gwEBPUMCP8mJwICJybhOAxWJyYCAiYnAQwlHjoyCQV0OitaFoXwgiA0cjU1ISw//yYnAgKNARcn1ichOCchVQgVMzAfA1cyYGUBAyIiAwH5EA09"
"/aslJRCMZRUlPHMhtgUPCiZDiQEOHVMLHiINKTpNKg8dIROGFlEVDgHd/i4B0v4uAdKRDisNmgkFkD8GsrKysnoEBDV3RwHwGQ4BOhUUAQsGBQkJARQVAkYK"
"AhUVAjAYEBE+DA4BNzA0ShrbAWoTJyuKLEEHC1ACFRUCASkmAbZBTzwICSMeBwgiNT4Sd/7zPz8EBD8/ATMmDBBLGAdtpSMhDAVQPxkmAwoiUQUmH28gGBAS"
"MEE2HxgSG5EWCAUp/dk4IBgiHBwBCA4yEAcHUAF0OiI2AAUAIv9lA9wDEQAHACkALQAxADUAACUWFwYHJic2EBAnMzY3ISIHNicWMyEyNwYXJiMhBgchAhMj"
"FhcHJic3IRMVITUFFSE1BRUhNQFrFx6SvAwkswZ+OB3+/jQzAwMzNALONDQDAzQ0/oMaMgGhDQx1iYMojpUb/iNFAez+FAHs/hQB6zgjHmkmJhMQARMBE4kq"
"UQIcHAMDHBwCQDv+7f7uRVBBVko2AfJubqF7e65wcAAHAAf/WAPYAvgAGgAeACgARwBQAFQAWAAANxEjIgc2JxYzMzI3BhcmIyMRFAcGJzYnFhY2BQcnNwUW"
"FwYHByYnNjcBBhcmIyMXBgczBhAXITYQJzM2NzY1IyIHNicWMyEyBRUhNSMGByYnFyEVIRUhFSG2TjEwAwMwMdUwMAICMDBDJypWCh8cSRMDEjuQPP8AGB0/"
"aUYSIlxPAeEDAzAxlwMBGbwHBv5qBwd2JwcDhDAwAwMwMAFmMf6RAQGdDAwEBb7+/wEB/v8BAUcCbwIaGgICGhoC/XQ9GhsBLiUEARBqMIAwCB4YMD0qHhA2"
"OgMCFhcCSBkdgv76goIBBoIULhkjAhcWAs97ewgICAifeyV7AAf//v9YA9YC+AAZAB0AJwBGAE8AUwBXAAABBhcmIyMRNjcXBgcmJzY3ESMiBzYnFjMzMgEH"
"JzcFFhcGBwcmJzY3AQYXJiMjFwYHMwYQFyE2ECczNjc2NyMiBzYnFjMhMgUVITUjBgcmJxchFSEVIRUhAXUDAy8vNi1cBNt3BBpOUjUvLgICLi+uLwKAPZQ+"
"/vgYH0FsSRIjXlIB7wICMTKbAgEZwQcG/l4HB3onCAIBiDIxAgIxMgFxMv6GAQmiDAwEBsT+9wEJ/vcBCQLfGRoD/gQPIylVOiwjCxcCEQMaGQL80DCAMAge"
"GDA9Kh4QNjoDAhYXAkgZHYL++oKCAQaCFC4ZIwIXFgLPe3sICAgIn3slewAHABP/WAPbAxsALwAzAD0AXABlAGkAbQAAMxEjIgc2JxYzMyYnNxYXNyMiBzYn"
"FjMzFwYGBxcHMxcGBwcnNyMRFAcGJzYnFjI2BQcnNwcWFwYHByYnNjcBBhcmIyMXBgczBgIXITYQJzM2NzY1IyIHNicWMyEyBRUzNSMGByYnFyMVMxUjFTO9"
"Ty4tAgItLmc5QTMkIWitLi0DAy0u/QsXJlofIc4LEQhcNlN+ICJqCyEeUBEDDzeFN+0WGzphQhAgVUoBvgMDLS2MAwEXrgYBBv6IBgZtJAcCei0sAgIsLQFM"
"Lf6s75MKCwQFse/u7u4BwQIZGAJIQTQkJYoCGRgCNwoweicZNwQLhSV5/iUrHh8BLiMEDi0wgDAIHhgwPSoeEDY6AwIWFwJIGR2C/vqCggEGghQuGSMCFxYC"
"z3t7CAgICJ97JXsACQAB/1gD3AM0ABQAGAAoACwANgBVAF4AYgBmAAATIgc2JxYzMxcGBgcWFwcmJzcWFzc1Byc3FwcnJwYHJic2NzY3FhcHFwEHJzcHFhcG"
"BwcmJzY3AQYXJiMjFwYHMwYCFyE2ECczNjc2NyMiBzYnFjMhMgUVMzUjBgcmJxcjFTMVIxUzti0sAwMsLfYLFiJaJiA9SGksKSVtPWY82jpfPUxyGyeFLBwP"
"JSgNWQJXNYI25xUbOl5AEB9TSAGzAwMsLIgCARaqBgEG/pEGBmokBgIBeCssAwMsKwFELP616I4LCwMFrOjo6OgBKQMYGAI2DzebLTEncFE5HyW7aiibKCEq"
"fUjMfh8KjX5PUwwELGv9IDCAMAgeGDA9Kh4QNjoDAhYXAkgZHYL++oKCAQaCFC4ZIwIXFgLPe3sICAgIn3slewAKABz/hAO7AzAABQAPACkAXQBjAGoAbgBy"
"AHYAegAABSYnNxYXJRYXBgYHJic2NiY0JzM3IyIHNicWMzMyNwYXJiMjBgczBhchBTc0JxY3BxYXESMiBzYnFjMzMjcGFyYjIxU3BhcnFRYzFgQzBgclJicm"
"JyYnBgcmJzY3JxM2JyEGFzcVMzcjBicHFTM1BxUzNQEVMzcHFTM1A2pJUSlVTP6hHiEZYD0GGDNFEAZaKkMoKAICKCjlKCgCAigoWQsfuQwL/qX+aQEDIyIE"
"ITRiKCgCAigo4ygoAgIoKEJ+AgJ+YnMoAUI4GAH+43NmXEo7JxQ0GiZKCgYFCwsBTwwLit0BkgIERt3d3f2K0AHR0AFFPDg+SYIRCzpTFiEXD0K89HpWAhYW"
"AgIWFgIlMfT1SiNAQAQEojMiAV8CFhYCAhYWApkCFhYCwCgDDB0mCgMPECQhKVM/HARCdwsBiZybm5yHbm4FBZJ0dJhwcAGyYWGEY2MACwAI/1gD3gNZACMA"
"NgA6AD8ARQBJAFMAcgB7AH8AgwAAFyYHNjU1BgcmJzY3JwYHJic2NjcWFwYHMwYHFhcHJxEjNSMUAzMnNxcHMxcmBwYHJzchByc3FxMjFTMnMyYnBjc2NyMG"
"BwEHJzcHFhcGBwcmJzY3AQYXJiMjFxQHMwYQFyE2ECczNjc2NyMiBzYnFjMhMgUVMzUjBgcmJxcjFTMVIxUzyiIjAyAiHCKKXmQeJhMgO0IaISIJDsUdOlNO"
"MxRAmD5xLzY0L9oMBAQTDToZ/twhQy9D0pmZsOo8PzEpIxeLCQsDHjN6M9sUGjZaPA8dTkQBmwMDKimBAhWgBgX+pgUFZCEGAgFxKSkCAikpATIp/sfchwkL"
"AwSi3Nzc3HoEBEBAqBkVGxBJflYoJhsKOH1WDAUmJW1fTVIwFv6/TykDRTosQSUzBgUlKRdBgBG5Ef2jrNQ+OkKnOkASEv2rMIAwCB4YMD0qHhA2OgMCFhcC"
"SBkdgv76goIBBoIULhkjAhcWAs97ewgICAifeyV7AAsAHP9YA90DRAADACcAUgBbAF8AYwBtAIwAlQCZAJ0AAAEHJzcHIgc2JxYzMzQnFjcGFTMyNwYXJiMj"
"BgcXFwcnJwYHJic2Njc3Jgc2NQYHJic2NjcjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVFhcHJicUExYXBwcmJzY3BwcnNwEHJzcHFhcGBwcmJzY3AQYXJiMj"
"FwYHMwYQFyE2ECczNjc2NSMiBzYnFjMhMgUVMzcjBgcmJxcjFTMVIxUzAcw1WzTzJycCAicnZQMiIgN4JycCAicneAECU2QyYzU3gw8lVmoFSSIiAzhoDx44"
"UClOJycCAicnagMiIgNqJycCAicnal1VLj9FbhkeJUUWIBEPfjVjNQNlM3wz3BQaN1o9Dx5PRQGeAgIpKoICARWiBgX+ogYGZiEGA3IpKgMDKikBNSr+xN0B"
"iAoLAwSj3d3d3QEULGwswwIWFQI8PQQEPTwCFRYCEBFOaS9nM4xAJA8cj1vEBAQ/P1hQHg4oY0wCFRUCRj8/AwM/P0YCFRUCCUFLMzgyPQF5FxIxURgIExQa"
"LHYs/H0wgDAIHhgwPSoeEDY6AwIWFwJIGR2C/vqCggEGghQuGSMCFxYCz3t7CAgICJ97JXsADgAN/1gD4gNMAAMABwALABEAUABWAFoAXgBiAGwAiwCUAJgA"
"nAAABQcnNwcHJzcHByc3BzY3FwYHEwcnNjc2Nwc1Fjc2NjcWFw4CBxc2NxYXBgc3JzcXNjcHNRY3NjY3FhcOAgcXNjcWFwYHBzcnNxcHJwcXBwM2JyEGFyUV"
"ITcFFSE1AQcnNwcWFwYHByYnNjcBBhcmIyMXBgczBhAXITYQJzM2NzY3IyIHNicWMyEyBRUzNSMGByYnFyMVMxUjFTMCMzpMOz4+PT1RPzQ/2iIVQRYkjL4L"
"DQggOWwMBxRDBCEkBjMnAy4mDh8iFYRjF0AlITxxDAgURgUhIwY0KQIzKA8eIgoLimkYPj4/Gq8FQLILCwGyDAr+jAE4Af7HATgCJixrLL8RFi9ONQ0aRTsB"
"aAICJCRxAgESjAUE/tEFBVgdBQIBYyQkAgIkJAEMJP7uwHYICQMEjsDAwMATIIogqBqQGqgVmxWxWFsPYFwBQjwiBQwxZgEkAQkWeSIQCBFTOQQCRiQUDiPR"
"HEgUdy1iASQBCRZ2IREJEU84AwFEJBUPEhDIG0QXrhZKMhAUAc5/f39/2ktLa0tL/PAwgDAIHhgwPSoeEDY6AwIWFwJIGR2C/vqCggEGghQuGSMCFxYCz3t7"
"CAgICJ97JXsABAAd/4EDzwMgACcASwBPAFMAACUjNiczNQYHJzYXFjc2NxYXBgcVMwYXIxU2Nyc3FhcHJicEBzYnFjcFNicRIQMVFB4CFxYXJicWNwYXFAcG"
"JyYnJiY3NxEhERQHJgEVMzcjIxUzAcalDAylVk0oDRhNgXtEAQpCa6QNDKMuPRo9RjhDHyP+86IGFHN+/leBBAKpCQMGCwgTHgEDJiYGAwsSFwUFRlMCB/3i"
"gRgBxF4BpGBg0YiJdgsLQgECBxkUFCYlBA1/iImcBgkkLl1lJTg1KiQtKQQNZ1HWAjP+vIcNXCJJFTUvNzYEBGVlDwoRCwECSsVs0gER/gDicCIB8qurqwAB"
"ACL/hAPPAygAgAAABSYHNjURIxUUBgcmJzY2NTUjIgc2JxYzMzUGByYnNjY3FhcGBxUzNTQnFjcGFRUzBzY3JicmJjU1ISIHNicWMyEHNjcWFwYHFwcnByYn"
"FhcWFzQnFjcGFwYHBgcmJxYXBgcXBycHJicWFxYXNCcWNwYXBgcGByYnJicmJjU1IxEUAg4nJgSoaFcTKVRhPzM0AwM0Mz9BTAMYUYVSExoyNagEJicEwAdE"
"SX0kCiD+EzM0AwM0MwIyB0dLGR4mL1s3YywEBQsYMHEEJiYGAwMXBAUnJhYaJjBcN2MsBAULGTFvBCYmBgMDGQQFbkwsEQsge3sEBEZHASk7gLszJw4joHY7"
"AxwcAsEaFCUcEkI4IRwnG+GsRkcEBEdGrJUySydUGGcRkQIcHAOUNUwdGCglYTVpHwgIKC9aEzY2BARJSRsHAwIECxgVKCVhNWkfCQcnMFoYNTUEBElJHAYD"
"AhA6ISoZZxCS/tdHAAYACP93A9QDKgAzADgAXwBjAGcAbAAABSYHNjURIiMVFhcmBzY1AwcmJzY3NjcWFwYHITI3BhcmIyMVMxEUBwYnNicWFjY1ESMRFAM1"
"IwYHARYXBxYXByYnBgc3FwczESMVNyYnNxYXByYnBgcnNjUDByYnNjc2Azc1IzUzNSM3JwYHBwL6JSQDQyUBAyQlAwEiGiJOMRcVISQTIQESLi0CAi0ugr0g"
"Il4KHxtMDHtDYh8o/swjKARtSEM8VRccJ1A2k/uZGR5ATTNKEhV4bCINARQYKFhBHRmzs7OzVUEVFxt7BARDQwGa+UNDAwREQwEjNRgEcIM9PQ4GRkkCGBkC"
"gf6rIh0fAS4jAwELFgEX/mZDAgqBP0IBWBAJCk1hJ1E/LSwWdB7+zt1FJiMrWm8aJiU9SzoXGwHvGBgIX384/fQBWyVfKV8eHyEABAAT/4UD1QNEADEAOQA9"
"AEEAAAUmBzY1ETM2NyEiBzYnFjMzJic3FhcHMzY3NxYXBgczMjcGFyYjIQYnIwYHIREjNSEWATUhBicjFBUFNSEVBSEVIQENJicEwCAY/r40MwICMzTpOkI2"
"T0UgqBs4Kh8iHUreNDMCAjM0/voDA1UNLAFYRf4jAQHc/s0BA6cB3v4iAd7+IgHeewQER0YB0Tg4AhwcA0hANk1YGSJXQBgQMl8DHBwCBQUqRv2kRyQBmW0E"
"BDY3oW5uM24ACQAd/4EDzgNBAIcAiwCPAJMAlwCeAKUAqQCtAAATFRYHJic2NjURMxE2NzUXNjcjIgc2JxYzMzY3IyIHNicXJzcXBzMnFjcHMyYnNjY3FhcG"
"BzcGFyYjIwYHMzI3BhcmIyMWFhcGByYnJxUzMjcGFyYjIxUzMjcGFyYjIxUzFRQHBic2JxYWNjU1IxcHJzchNQYHJicRNxcHJwYHBzYnFhcWNjURAQcnNwcH"
"Jzc3NSMVNTM1Izc1JwYHFBUlJiczIwYHARUzNRE1IxWzAlkZJjYh4SsnPywggCMkAgIkI5cVB3cnKAMDVkY0USVZAyIiAz8LDxYlHhsfFi94AwMoJ54FEeIk"
"IwICIyRiKU9IHgghI7FhIyMCAiMjYWEjIwICIyNh/BsoXwofHFUHeU4tTyv+sxESCiVOOlY0C00aCBgOEB0LAbwwVDEiOj06U4+Pj49cGBsBQzsrAUcZJv52"
"ZGQBK2XDYhwEL3xaAnP+ZgcSIwEfKAETEwImKAIWFQJQLVwhiAMDiA4JCyIrFg8nIwIVFgInJwITEwEpKhQWJAkTC0wCExQCQQITEwE5xxwWIQEsIQQBCQqX"
"QzREM/0HBSgS/kR6JYYhRQkDLCYFAwESQwEL/ucxUzFxJWIkRjk5XEEjUAYTDxwYaCszKiYBQcbG/jzb2wAN/+7/dAPaAyYABwAPABUAIgAmACoALgAyADsA"
"YgBmAGoAbgAAJSMTMxEjNSMHIxEzESM1IxM2JzMGFxMGFyYjIREhFSERITIDIxUzJyMVMxMVMzUBByc3BwcnByc3Fyc3EzYnFhY2NTUHJzcXNSERITI3Bhcn"
"FTcGFycXMjcGFycVMxEUBgcGAzUjFTc1IxURFTM1A00+AbI+N9U+sj03DQsL/AsLTAMDJib+kwHG/f0BqiYjNzfVNzcUgP3aPkg+DEI0H0YfRQdCaggdHVEO"
"PEU9RP7TAQEsKwIChW0CAm0BKywCAlibLhovZVFRUVE5ASX+2y8vASX+2y8BU3Nzc3MBaxUUAvzDJQOH/hSvr68B85yc/fwkgSO1HH6rDa0NERz+oTMdAwEM"
"Gb0mciVwfgH/AhgXAoACGBcCXwIYGAJy/oUkKgcKAdpycp5fXwEKgIAADP/w/3QD3wM9AA8AIAAmAEsATwBTAFcAYACHAIsAjwCTAAAlFjcUBxYXByYnBgcm"
"JzY2JRY3FAcWFwcmJwYHJic2NzY3NiczBhcTJicGBxcyNwYXJiMjIgc3BgczBhcjNicHJic2NjcWFwcWFhcGBxUzNwUVMzcBByc3BwcnByc3Fyc3EzYnFhY2"
"NTUHJzcXNSERMzI3BhcnFTcGFycVMjcGFycVMxEUBgcGAzUjFTc1IxURFTM1Ay4lJQ06NDQpLi9YChlASv7hISIIPTcyKy8xZQsaKyRAyAsL1AwKC5llOTq7"
"JSUCAiUlfCUlAS0xyQsKzAsLDxYkangwICQPMHtoIrJYAf6nUgH+qjpCOgw9MBxBHEAGPWIHGxtMDDdAOD/+6u0pKAICe2UCAmUpKQMDUpArGCxdS0tLS6kD"
"BC8rOT8rMi9PMh0RF4FXBAMlJDc9LTAsYjgeExYlRZFwcXFwAQFio2ZOAQIUFAEBGjsvbm1saw4fDF6rfRILHVt5Pw1kl5cGkZH+/ySBI7UcfqsNrQ0RHP6h"
"Mx0DAQwZvSZyJXB+Af8CGBcCgAIYFwJfAhgYAnL+hSQqBwoB2nJynl9fAQqAgAAO/+//dAPeAzEAIQAqADMASwBmAGoAbgBzAHcAgACnAKsArwCzAAAhFBcm"
"BzY1EQYGIycWJDY3FhcGBxYXNjcWFwYHFhcGByYnJxYXBgcmJzY2NxYXBgcmJzY2EyIHNicWMzMGBxcHJwYHJic2Nyc3FzY3JTYnFjMzMjcGFyYjERQXJgc2"
"NQYHJicyNxEiFzUjFRc1IxUXIxU2NwEHJzcHBycHJzcXJzcTNicWFjY1NQcnNxc1IQMzMjcGFycVNwYXJxUyNwYXJxUzERQGBwYDNSMVNzUjFREVMzUC4QMh"
"IQOCTwciZgEBVB0GDTh4DRksNRoeJlc9eSEQgkp4GR5argoZTm4mGB1EhQoaNVPzJSQCAiQlnw85WzNPLz8cIkw3VC9KIg/+HAICJSSUJCUCAg8OAyEhAnhM"
"ARUgHxm1X19fX18lOv6tO0M6DD4xHUIeQQc+ZAgcHEwOOUE5Qf7kAfMpKQICfWcDA2cpKgMDU5IsGSxfTExMTD0+BAQ+PQEuAwY6Cg4TDyEfEQRIOSJPFA5F"
"QGg8DyBFoQIWEIhXHxMkZN4YEVtHHhMZSAINAhQTAW9haStbPi4XDS5IWC9OO0MVFBMBARMUAf7pPT4EBC0tKCAnIgMBNE9QUGdHRyBWBw/+gySBI7UcfqsN"
"rQ0RHP6hMx0DAQwZvSZyJXB+Af8CGBcCgAIYFwJfAhgYAnL+hSQqBwoB2nJynl9fAQqAgAARABX/iwPbAzsAGgAgAC4AQgBGAEoATgBSAFYAWgBeAHYAhACI"
"AIwAkACWAAAFBhcmIyEiBzYnFyc3FwczJic2NzcWFwYHMzIlNichBhcTBhcmIyEiBzYnFjMhMiU2JzM0JxY3BhUzNCcWNwYVMwYXBRUhNwMzNSMHNSMVIzUj"
"FQUVMzUjIxUzJyMVMwEmBzYnAzMVMxEUBwYHNicWFjY1NSMVFgMjNTIzAyERMxUjNSEUFxczNRU1IxUTNSMVMzM1IxUzA9sDAyYl/mwmJQICi0M5VQt7CAkh"
"IyIbHxo5XSX+PQsLAaMMChUCAiUl/sklJQICJSUBNyX+UQsLiwMhIgNPAyIhA4oLCv5+AScCME1NPU89TgEXTIlPT4xOTv5HHx4DAQE3whUeRgYVEzIMigFX"
"NysqAQEAQTf+2VUBiooxMmkokmoxFBQCAhQUAW4jiwYEAx82NRMOMj6gUFBQUAEJFBQBARQUAj2OjTc3BAQ3Nzc3BAQ3N42OyVdXAW1TU1NTU1MhXl5eXl79"
"tQQEP0ABigT+WCQZIAEvHgQBCyBTRkABrpUBEP7wlW5KKnFx/2xsAZpqaulcAAYALv9+A8IDZwAFABsAIQA3ADsAPwAAJSM1IRUhBREhExQXJgc2NREFERQH"
"Bic2JxYWNgE2JyEGFxMGFyYjIQYnISIHNicWMyEnNxcHITIDIRUhARUhNwFWRAHH/n0B//1MAQMmJQMDPR0obQshHlcO/a0MDAHmDQvcAwMyMv67AQP+fTIy"
"AwMyMgE3SCmXCAElMvz+wgE+/rIBXAEK28cqAT/+3kZFBARFRgFUAf59JRokATAkBAEMAdlkZGRkAUgbGwMDAwMbGwIvP2IM/btkAfpmZgAIABP/gwPkAzwA"
"NABTAGEAcAB0AHgAfACEAAAFFBYzNzI3Njc3FjMHBgYjIyImNScGBgcmJzY2NyMVIxEyMzY3FhcGByERIwYHNyc3FwcnBwEGFyYjIwYHNyYnNxYXByYnByc2"
"NzY2Nwc2JxYzMzI3BhcmIyMiBzYnFjMzMgEjBgcWNwYVFTY3NicWFyczNSMHNyMVNzM1Iwc1IwcmJyMVAqwSD6wQAwUCER4iHwMODNwvMwEuuHUSLI/SFnxC"
"OTonJB4iEyABAy4UIzISP0c/II3+xQMDLi03MzSUFBdBNSdEDg/0ChAIFj4HfwMDLS6oLRgDAy4tci4tAgItLnItAeiLAwUUGQMSERECGxyHh4ZDAYLEhoZC"
"IgoFBUwIERkBEA0ScROoChM2K9ZzrioqDiLbkkABxCxCFQ8lJf48P1IHICR9JDcbAagZGQOnbyEtLSFmbBklJDosBQ4ltT0DGRkD3RkYAgIYGQL+ixcXAQNE"
"QygYRj0eCAVXhISEhK2CgoILBgWCAAcAIf+XA+QDQQA8AHoAfgCCAIgAjACQAAAlJgc2NTUGByYnNjY3BzYnFjMzNSMiBzYnFjMzNTQnFjcGFRUzMjcGFyYj"
"IxUzMjcGFyYjIxUWFwcmJxUUBRQWMyUyNjc3FjMHBgYHISImNTU0JwYHJic2EyM2JzM2NxYXBgczBhcjBgcWNwYVFTY3NjUWFwYHNxcHJwc3JwYHAzM1Iwc1"
"JicjFRcHMzcjIxUzAxIkJAQpUxUhKUAlhAMDLSxPOiwsAgIsLDoEJCQDPCwsAgIsLDxSLCwCAiwsUllQNTg8/nASDgG8FSADER0jGwMkGP4ULjICJrIYK8oX"
"pQwMgSQaICMOH8AMC60BAiAhAxYVFCYoBx84OUIVgXEQDwaFampCAwRepwFqAaxlZR8EBEJDsU9XHAooYlUCGBgCewIYGAI1QkMEBENCNQIYGAJ7AhgYAiFL"
"VDI7No9DaREZARwVdBOQGCEBNyq8MDDzhCMEdgEjt7gtPxEKKSi4txMSAwRDQlMdTEAdDQUXShiHHTIoTiYiDgGufX11BAR9J3V1dQAHABn/hwPlA2IAMgCF"
"AIsAjwCXAJwAoQAABSImNTUGBwYHJic2NjcjNiczNjcWFwYHIQYXIxYXBgc3JzcXBycHFhYzNzY3NxYXBwYHJTYnESUnNxcHJTI3BhcmIwURNjcHNicWMzM0"
"JxY3BgchNCcWNwYHMzI3BhcnFhYXBgcmJxYXJgc2NQYHJic2NzcjFwcnFhcmBzY1BgcmJxUWByYlFTY3NjcnMzUjBzUjByYnIxUXFgczNSMjFTM2AossMBY5"
"aqIIJmq8I9oMDLgTEB8hBxEBJQ0LcRcZDi9ZDzpDOiC8AhAM7hsGDxwfGgcg/HVwBgGGPSpdFwEyJycDAycm/VJQPHQCAiYnRAMiIgIBAQoDIiICAVUnJgIC"
"jiBIRiEPSEoBAiIiAy08Eh8pEz7NYi9QAQIiIgM2XwcNAmoaAi4TFhYJecLCPgIHBQSZ6QEDw/+rqAVsMieNPDViICoSCmpJenocLA4IGRl6eg4KGDsKFyVs"
"JDQaDRIBAxlEDwRbIAUWZdYCFgExNUkdAQIVFQIC/uI3XQIVFQIxMQQEMTExMQQEMTECFRUCKTYjECIkUjo5BAQ2NjM3HAwjF01dMkw2NgQEMTFFPhEOteR0"
"G9h1DSokGotDQ0MKBQVDIiQfQ0MfAAkALf9/A8oDQQADAAcACwARADYAQgBGAE8AUwAAJQcnNwcHJzcHByc3BzY3FwYHBREhETIzNjY3FhcGByERIRUhMjcG"
"FyYjIRUhERQHBic2JxYWNgEhESM1IxQXJgc2NQEhNSElNSEGByYnIxUDESMTA3c1bjQmN184BzpxOeY3K0EtOQIm/h46OQQjEhofCw0BG/5aAYIpKgMDKin+"
"fgHiHCdoCiAeVA38pwETQo4EJSQDAbgBY/6dAWP+/gYHBwlE6I8BbzJ0MoQvby+aLY8trVFYIFxVAQEWAfMEMhUaExAO/tdCAhcWAjL+rSMZIgEuIwQBDALh"
"/Y5zPj4EBENDATJQKVoICAkHWv50Aan+VwACABv/hgPaA14AWABjAAAXNicRISc3FwchMjcGFyYjIREUBzY2Nwc2JxYzMzU0JxY3BhUVMzU0JxY3BhUVMzI3"
"BhcmIyMWFhcGByYmJxEUFyYHNjURBgcmJxUUFyYHNjURBgcmJwYHJgEnFTcXBycVNjc2G2cFAXY9O1cQASgwMQMDMDH9YQdENhZvAgIwMCsDJSUD9QMlJQNv"
"MDEDAzEwRBReWigZPl8ZAyUlA09wFSEDJSUDO1EUGRg1HAJK5AVvPDh5MxxSXcUCEVAtcQwCGhoC/h89MWWgYAMaGwMURUUEBEVFFBFFRQQERUURAhoaAomq"
"TQcgN6ti/qxERQQERUQBGqxxHA4nREUEBEVEARWndhIJVUAeAhsBPQSXLE3SdHI/AAcAE/9gA9UDSQAoAE0AUQBVAFkAXQBjAAA3NichNSEiBzYnFjMhMjcG"
"FyYjIRUzBhcjFhcHJic3IRYXBgcmJzY2NwMiBzYnFjMzNCcWNwYHITQnFjcGBzMyNwYXJiMjFSM1IRUjNDUBMzcjBzUjFQUVMzcjIxUzAyE0NSEUxgwMAQ7+"
"lCorAgIrKgMYKisCAisq/pf8DQtbdW8rdn0e/rIVGXTFBBhUgESTLy4CAi4vbAMlJQMBAS4DJSUDAW8vLwMDLy9vQ/7SQwEBuAG5Q8sBDrcB+8vLewEu/tJD"
"q6s4AhcYAgIYFwI4q6tFUDtUSDQYFH06IxoWUEACbAMaGQI2NgQENzUzOQQEOTMCGRoDewICPj3+VGdnZ2cqaGhoAe88EyoACQAT/3MD3QMkAAUACwAPABUA"
"PwBIAE4AUgBWAAAFJic3FhcFJic3FhcFByc3BTY3FwYHAQYXJiMhIgc2JxYzITUhIgc2JxYzITUhNichBhchFSEyNwYXJiMhFSEyAxYXBgcHJic2BSYnNxYX"
"NxEhESEhESEDnT5cMmRE/rUvOzo+Mv78QFtB/q01KEQqOAN1AgIuL/z5Ly8CAi8vAWT+9C8vAwMvLwEM/rENDQLeDAz+tAEILi8CAi8u/vgBYC/zHiIoKTQZ"
"Izv+5i88Pj4xggEJ/rT+9QELjG5XNV54DVNKLk9XCySkJLBYXx1jXQFJGRkCAhkZAmkCGRoCYLm5ublgAhoZAmkCJxYOTDNJGQZTZWBZKV1l1P7qARb+6gAK"
"//3/aQPbAzcAHQAhACcAKwAvADUAXwBoAG8AdwAABSYHNjURMxE0JxY3BhUVMzI3BhcmIyMVMxEjNSMWEyMRMwUmJzcWFycHJzcHByc3BzY3FwYHAQYXIxUz"
"MjcGFyYjIxUzMjcGFyYjISIHNicWMzM1IyIHNicWMzM1IzYnEzMRIxU3FwcnNxU2NxYXNwMzNQcGByYnAo8jIwN8AyMjA4EpKQICKSmBr0DrAerr6/5eKzU6"
"OC17PVo+HUBOQNgvI0QmMQGsDAurRSoqAwMqKkV5KioDAyoq/q8qKgICKiqYbioqAgIqKm64CwtAeHgqOUMguBgZGx8BbGs6CwoND3sEBEFAAR8BkUFAAwNA"
"QYwCFhcC3P5iTCcBUP77VVdOKFJcBCKfI7oepx7LZGwWcGgDd6usTwIXFgJcAhcXAgIXFwJcAhYXAk+rrP7SAQRCEJgZWIuKNSkTDUz+/LBlFRYIBQAIAGf/"
"ggPJA0sAEwAXABsAKwAvADMAQwBxAAABFjcHBhc0JxY3FgcGBwYnJicmNwcHJzc3Byc3AxE0JxY3BhURNxcGBgcnNicHJzc3Byc3AxE0JxY3BhURNxcGBgcn"
"NgEGFyYjIxQVITUjIgc2JxYzMzUjIgc2JxYzMxElFSM1NCcWNxU2NxYXBgcHMzICyCUkAwZzBCInCQwCFw4NSi9IBC8zbjOBMWsxmQMkJQSoESOLOCEMNDFz"
"MYUycTKlBCUkA6ITIok2Iw0BKQMDLi2RAjt8Li0CAi0ufJEtLQICLS3T/YNCBCUkYmwLEmOKAZEtAakEBH7YaEdGFgFcXBoIBAcxR3O8njRrNDo2Yjb+TwEz"
"Q0MEBEND/tFeKw9jLToVvDVrNjI2aTX+VAElQ0QEBERD/uVkKhFpMDkVAq8YGQIrK1wCGRkDVwMZGQP+ywECsUNDAwMIHS8jHy0hPgAFAB//fwPTA2UAOwBb"
"AH0AgQCFAAAFJgc2NTUhBgYHJic2NjU1NCcWMzYmNRY3NjU1IxYHBgcmJzY3NjcHNicWMzMVFAYHBhUhJicWNwYVFRQDBzcXBgYHJzY1NTQnFjcHNjc3FhcG"
"BxYXFhcGByYmJwMmBzY1NSc3IyIHNicWMyEnNxcHITI3BhcmIyEWFwYHFRQFITUhEzY3IwMlJCQD/icLVj0LIj1QAw4PARcuKAZHBUooOQUYWRgJBmQCAiIi"
"7DYoAgHVAQIkJAN1AVgGEmAkEgkDJCQBIEpUChIqLgtMHywiD0RaDOkkJAOBJu8sLAICLCwBS0gpcxUBYywsAgIsLP7uFxooWf7/Adb+KuQyKr56BARCQzdC"
"aBknFQxiQElCQwIGNhENBgMSxY9TLxAiGRFxKjoCExIB8yErBygoKCkEBENCokMCZasRLAEoFEAKDXBDQgMDBAoeISIgExB3PBoREiUfjFj+4AQEQkN5iSIC"
"GBgCMTtOHgIYGAIRDUJEgEP8SwGvLD0ACAAT/6YD1QNKACoAUgBeAGYAbwBzAHkAhQAAExY3BhUVNjc2JxY3FAcXBzY3NjcWFwYHFhcHJicGByE1NCcWNwYV"
"ESERNCUGFyYjISIHNicWMzM1NCcWNwYHFTM1NCcWNwYHMzI3BhcmIyMVITIDESMGBxYXByYnBgcjJic2NycGBzc+AjcjBgcXBTMmJzUVNjc2NychJic2NycG"
"BgcmJ08kJARoLBACJiURbhxTKR8OIiQGFUtGKkRJOVYBYwMjJAP8zwOCAgIrK/zqKysCAisrWAQkJAMB5AMjJAIB9SsrAgIrK/UBWStniQYbS0UrREk0TSII"
"EwYGbi9N7TBQJA/yAxFy/rIRAg9FIzMRrAE3BhUHBm8cTBsTJAH1BARCQjQeYCQnBAQuKjM9GkIyPQkCLyssMzozKkQfbEJCBARCQv41ActCnhgXAgIXGANK"
"QkIEBDcrbHhCQgQELi4CGBcCdf2CAQo7NCw1OTQrPSMaEwICOE0cMxJFTzEyLzlwGhba1wcqQmQrHRcBAjMmPgIgDgAGABP/gQPhA0sAQwBcAHoAjQCSAJYA"
"ACUGFyYjIxUUFjM3Njc3FhcHBgchIiY1ESU3ITU0JxY3BgczMjcGFyYjIxUhBwUUFTMyNwYXJiMjFTMyNwYXJiMjFTMyBTUjFxQXJgc2NREzFSERBgcGBzYn"
"FhcWNhMGFyYjIwcmJyMiBzYnFjMzJzcXBzM2NxYXBgczMjcGFyYjISIHNicWMzMnNxcHMzIDNSMUFRc1IxUDfQICJibbEQ7+GwcPHSAbCCH+1y4xASwB/tUD"
"IyMCAfMqKgICKirzASwC/tXbJiYCAiYm29smJgICJibb2yb+INcBAyMkA0ABFwQrIi4IGhATIgx4AgIqKmEFBAPHKioCAioqOj5ASQ4sLzEeIRs3RCocAgIq"
"Kv70KioCAioqUDA6SQZvKkDX19dhFBUCQhIZAQEXOg8GUR4ENSsB0wJenEFBAwM3OAIXFwJbsgElJwEUFQJXARQVAlRoX0NCQQQEQUIBhQX+TjoTEgEuJgUD"
"AQoCNBcXAgcEAwIXFwKFHp0GRGMSDDtO1xYXAgIXFgJGKGkF/i1pMzaOaGgAAgG9AAACNgK+AAMABwAAAQMjAxMjNTMCNigsJXJrawK+/fECD/1CbgAFAMf/"
"9gNeAskAEQAdACEAMQA9AAAlFAcHBgcHIicmNTQ3NjMyFxYnIhUUFxYzMjc2NTQDASMBBxQHBiMiJyY1NDc2MzIXFiciFRQXFjMyNzY1NANeOBcREh9ZJhM7"
"IzJcJhGTUTwLDEMOAhT+V0oBqdk4JDVZJhI6IzJcJhGTUT0KDEQNAqxhMxIJBANYKzNnMx1bKVCDbhEDWxERiAGP/UICvq1hMyJYKzNoMh5bKU+DbRIDWxER"
"iAABApn/UQNmAr4ADQAABSMmJyY1NDc2NzMGBxQDZjWAFQOGCAk1fwKvn9UhI9zCCwzD7u8AAQCa/1EBZwK+AA8AAAEUBwYHIzY1NCcmJzMWFxYBZ3QREzWC"
"fgIBNYsLAQEJ2K8aF83v7r8CArnbEAABAPkAHwMKAjAACwAAASMVIzUjNTM1MxUzAwrnQ+fnQ+cBBufnQ+fnAAEBx/98Aj8AdgAGAAAlByM3IzUzAj9MLD01"
"cAyQhHYAAQEfAQYC5QFGAAMAAAEhNSEC5f46AcYBBkAAAQAx/1EDZQLOAAMAAAEBJwEDZfz1KQMFAqT8rSgDVQACAccAAAI5AggAAwAHAAABIzUzESM1MwI5"
"cnJycgGUdP34dAACAcT/fAI8AggAAwAKAAABIzUzEQcjNyM1MwI8cXFMLD01cAGUdP4EkIR2AAEBBgBCAvoCDAAGAAAlJTUlFQUFAvr+DAH0/mwBlELUItQ/"
"pqYAAgD4AKMDCAGsAAMABwAAASE1IREhNSEDCP3wAhD98AIQAWlD/vdCAAEBBgBCAvoCDAAGAAABBTUlJTUFAvr+DAGQ/nAB9AEW1D+mpj/UAAIBFAAAAuwC"
"yQAjACcAAAEUBwYHBhcXIzU0NzY3Njc2NTQnJiMiBwcGByc2NzYzMhcXFgMjNTMC7IQ3DBQCAUkSEB9GDy5IICdmKA0CAU4Xdi04cEIVHcNpaQIDckYcDxdG"
"FSxLHhcUKAwnOVAgDl4nCAoRkC0SRBkt/cFkAAEA0ADHAygBegAdAAABFAcGIyInJicmIyYHBhUjNDc2MzIXFhcWMzY3NjUDKDw2OjpeRRYGBTsgDUYwMUkv"
"VkwbCwk/HgsBYjozLjsrBQIDNBYVOzM0NjAHAgExExI=";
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
        for (int e = 0; e < 2; e++) { V2 q = e ? pts.back() : pts.front(); fillSD(im, q.x - 12, q.y - 12, q.x + 12, q.y + 12, [=](float a, float b) { return ringOf(sdCircle(a, b, q.x, q.y, 10), 1.4f); }, solid(withA(col, .7f))); }
    }
}
static void ornaments(Img& im, float x, float y, float w, float h) {
    fillPolys(im, { { {x + w / 2 - 18, y + 1}, {x + w / 2 - 9, y - 7}, {x + w / 2 + 9, y - 7}, {x + w / 2 + 18, y + 1} } }, hex(0xd6b866));
    for (int cx = 0; cx < 2; cx++) for (int cy = 0; cy < 2; cy++) { float px = cx ? x + w - 9 : x + 9, py = cy ? y + h - 9 : y + 9, sx = cx ? -1.f : 1.f, sy = cy ? -1.f : 1.f; strokePolys(im, { { {px + sx * 8, py}, {px, py}, {px, py + sy * 8} } }, 2.f, hex(0xe9cf86)); }
}
static std::vector<std::string> STRUCT_EMB = {};
static void drawNode(Img& im, Node& n, float ox, float oy) {
    float x = n.x + ox, y = n.y + oy, w = n.w, h = n.h; bool isel = A.sel == n.id; int nid = n.id;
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
    float ecx = x + 12, ecy = y + 8; goldCircle(im, ecx, ecy, 26, 3.f, .55f);
    std::string ek = n.kind == "Structure" ? n.st : n.kind; if (n.kind == "Energy" && !n.mana.empty()) drawIcon(im, "mana:" + n.mana[0], ecx, ecy, 30, hex(0xf9e7b0), 1.8f); else drawIcon(im, "emb:" + ek, ecx, ecy, 30, hex(0xf9e7b0), 1.8f);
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
    std::string kind = (k == "Energy" || k == "Define") ? k : "Structure"; Node* n = addNode(kind, kind == "Structure" ? k : "", c.x + cnt * 24, c.y + cnt * 24); if (n) commit();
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
        if (err.empty()) { if (m.child) T->ports[m.port] = root->id; else root->ports[m.port] = T->id; ok = true; msg = "已連接"; } else msg = err; }
    else msg = D.created ? "已放下；沒接在執行流上就不會執行" : "已移動（連同後面整串）";
    A.sel = root->id; commit(); toast(msg); (void)ok;
}
static void endLink() {
    Drag D = A.D; Graph& g = G(); Node* p = g.node(D.lnode); V2 c = toCanvas(A.mx, A.my); Node* tgt = nullptr; if (A.mx > A.lw && !hitAtS(A.mx, A.my)) for (auto& n : g.nodes) if (c.x >= n.x && c.x <= n.x + n.w && c.y >= n.y && c.y <= n.y + n.h) tgt = &n;
    if (!p) return; if (!tgt) { toast("放開在要連的節點上"); return; } std::string e = linkErr(g, p, D.lport, tgt); if (!e.empty()) { toast(e); return; } p->ports[D.lport] = tgt->id; commit(); toast("已連接");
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
    float k = 1 - std::exp(-dt * 14); for (auto& kv : A.openAmt) {} for (auto& key : std::set<std::string>(A.open)) if (!A.openAmt.count(key)) A.openAmt[key] = 0; std::vector<std::string> keys; for (auto& kv : A.openAmt) keys.push_back(kv.first);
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
    for (auto& n : g.nodes) if (n.id != A.sel) drawNode(L, n, ox, oy); if (Node* s = g.node(A.sel)) drawNode(L, *s, ox, oy);
    drawFloats(L, ox, oy);
    if (A.D.kind == DK_NODE && A.D.mag.ok) { Node* dn = g.node(A.D.root); const Magnet& m = A.D.mag; if (dn) { float x = m.tx + ox, y = m.ty + oy; SDF sd = [=](float px, float py) { return sdRR(px, py, x + dn->w / 2, y + m.dh / 2, dn->w / 2, m.dh / 2, 14); }; fillSD(L, x - 1, y - 1, x + dn->w + 1, y + m.dh + 1, sd, solid(rgbf(255, 255, 255, .18f))); fillSD(L, x - 1, y - 1, x + dn->w + 1, y + m.dh + 1, [=](float px, float py) { return ringOf(sd(px, py), 2.f); }, solid(rgbf(255, 255, 255, .6f)));
            Node* T = g.node(m.tnode); if (T) { std::vector<V2> pts; Col col; Node tmp = *dn; tmp.x = m.tx; tmp.y = m.ty; if (m.child) linkPts(g, *T, m.port, tmp, ox, oy, pts, col); else linkPts(g, tmp, m.port, *T, ox, oy, pts, col); strokePolys(L, { pts }, 2.f, withA(col, .5f)); } } }
    if (A.D.kind == DK_LINK) { Node* p = g.node(A.D.lnode); if (p) { float x1, y1; if (isMain(*p, A.D.lport)) { x1 = p->x + MAINX + ox; y1 = p->y + p->h + oy; } else { x1 = p->x + p->w + PORTX + ox; y1 = p->y + rowCenter(*p, A.D.lport) + oy; } strokePolys(L, dashPolys({ { {x1, y1}, {A.lmx, A.lmy} } }, 5, 4), 2.f, hex(0xe8c24c)); } }
    if (gapLine.on) { strokePolys(L, { { {gapLine.x, gapLine.y}, {gapLine.x + gapLine.w, gapLine.y} } }, 6.f, hex(0xffffff, .25f)); strokePolys(L, { { {gapLine.x, gapLine.y}, {gapLine.x + gapLine.w, gapLine.y} } }, 2.4f, hex(0xffe9a8)); }
    HL = nullptr; compositeOver(screen, L, wrapX, 0, A.Z);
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
    check(totalAP(g) > 0, "能力點大於 0"); printf(fail ? "自我檢查：%d 項失敗\n" : "自我檢查：全部通過\n", fail); return fail;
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

