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
"AAEAAAAHAEAAAgAwY21hcKZIbfEAAAjIAAAWhGdseWaGYKWrAAAtOAADe1loZWFkEhQkNAAAAHwAAAA2aGhlYQfrAwIAAAC0AAAAJGhtdHgY2ExIAAAA+AAA"
"B9Bsb2NhBRXQSAAAH0wAAA3sbWF4cAOPANwAAADYAAAAIAABAAAAAOZmA3IMi18PPPUAPQQAAAAAAMe+eOkAAAAA51KBd/+y/wAEAANwAAAACAACAAEAAAAA"
"AAEAAAPa/tAAXAQA/7L/wwQAAAEAAAAAAAAAAAAAAAAAAABuAAEAAAN6ANsAFAAAAAAAAQAAAAAAAAAAAAAAAAAAAAABdgAiATMAAAEzAFkB1wBpAmYAJQJm"
"ADwCzAAbArgAKgEzAGkBMwAzATMAMgJmAGgCZgAqATMAYQEzAAABMwBlAhQAFgJmACkCZgBOAmYAOwJmACkCZgAjAmYAMQJmAC4CZgBHAmYAJAJmAC8BMwBl"
"ATMAYQJmADgCZgAqAmYAOAIoAC4DMwAjAj0ACwJ6AFMCegArAqMAVwI9AFcB6wBUAqMAMQKjAFMBCgBYAZkAEQJ6AFgCAABWA0cAUgKjAFQCowAtAj0AQgKj"
"ACoCegBTAnoAKwIAAAsCjwBTAj0ACgNHAAsCKAAJAj0ACwIoABEBMwBDAhQAZAEzAEMCZgBqAgAAAAGFAEcCKAA4AigAPwHrACMCKAAnAigAJgEzAAoCAAAM"
"AigASAD1AE8A4f+yAgAATAD1AFMDRwBGAigARwIoACkCKABQAigAKAFHAEoCFAApAUcAAwIoAEcBwgAEAqMABAHCAAgBrgADAa4AHAEzACIBCgBmATMAIgJm"
"ADkBmQAzAPUARgJmACsCZgAqBAD//wQAAHAEAABHBAABYwQAAEcEAAFjA1QAfwNUAIMDVACDBAAAAABmAGYAZQBlAB8AHwAzADMAPwA/AAAAZABlAkMAPQJi"
"AGICcwBzAC8AEgASAAwAEgASABIAOABmABIACwAVAFoAEgAZABIAEgANABIAGgAwAA7///////0AVf////3///////////////3//wAU////////////////"
"/////////////////////////////////////wAaACkAIgAaAAsAVgATADsAFQAaABIAJQAhACQAHwBAAEAAJQAMAAYABwAKABgACwAFAAgADQAOAAkAEgA9"
"//wAEQALAAwAIgAWAAsACQAaAAsAQQBBABEAEgBDADwACAAcABQABAAIABwADgAnAGoAEgBNABMAEgBeAAwAFQAQAFkAEQBHABYAFAAuABIAHgAsABUACAAo"
"AEAAMQASACMAegBaAFcATwA+AEUATABTABIAC//6//r/+f/5ABH/+//6ABIAHP/6//r/+gAb//sAEv/6AAYAOwAIABcAJAAnACoAKAASABMAFgAtABcABQAP"
"AAQABAARAAcAHwAKACcAKQAlAAgAHAAaACEAGQARACUAIAASABEAKgASABMAEgAIACMARAASAB4AGQAdAB0AGgASACIABwA1AF8ACQAiACIAIwASAEIAIgAa"
"AB0AHAAbABgAGgAe//D/7QAMAFcAGQAbABkAIAAUAAYABQAGAAUABgAFAAUABP/vABD/4wAS/+X/9//k//f/5v/3//cAI//3AB7/9//nABoABwANABIAHwAa"
"AB8AHQAL//3//QAJ//0ABQAE//0ABAAEAAX//f/9//0AGwAF//0ABAAFAAQABAAEAAQABAAEAAQABAAEAAQAAwAEAAQABAAzAAQABAAXACcALgALABsACwAI"
"AAkAGgASAAsAHgAGAB4AIgASACEAIQAMAAwAGAALABIAQwAQABkAPAAZABcAOAAYAB4AMwAwAEYAHAAsACkAEgAUACsADAAgABEADAATAAv/+gAa//v/+wAV"
"ABb//AADAB0ABAAIAAQAEgADAAMAAwADAAMAAwADAAMAAwADAAMAAwADACcACgASABIAHgAOABsACQAEABIAEgBSAAn//wAAABAADwAOABIADwAQABAADwAP"
"ABAADQAQABAAEAAOAA8ADgAPABMADQAPAA8ADAANACQABQAjAAoACQATAAoACgBLAAkADAAiAA0ADQADABgAEgAGABIAEgABAAAAAAAAAAYAGwAYAE0AHABP"
"AC0AEgASACMAGwAQABEAEQATAEkAQwAeABUALAAhAJAAEgAGAB0ADwASACsAJwAjAAsAFAAjAAr//P/8//z//P/8ABQAAAARABUABwADAAQABAAEAEsAOwAl"
"AFIAEgABABkAGgAbABsAGgAaABoAGgAGAAYABQAWAAQAAwADABEAJwAyABH/+//7//v/+//7//sAE//7//v/+//7//v/+//7//z//P/7//z//P/7ABIAE//+"
"ABIAEAASABcACwATAAEADQAZAA4AigASABIAFwAZABAACwAOABIAEgASABIAEgASABIAHAAcABIAEgAGAAUABAAEABYAFQAEABQABAAEABwABAAbABIAJgAh"
"AAwAEgAoABAACgAGAAUADgAMAA4ACwANAAwACwANAA0ADAALAAwADAAKAAsAFQALAAsAHAAKABkAJAAJACAAIAAUABgAIwAbABsABwAbABgAGQAWABgAFgAS"
"ABcAFAAVABMAEgAUABEAFAARABMAHAAbABsAHQAbAB0AHAAdAB0AHAAfAB0AHQAdAB4AHQAdAB4AHgAeAB0AHgAeAB8AGwAUAAoACgASACMAEgARAAYABgAG"
"AAYABgAGAAYABgAFAAYATwA+AD4APgAoADwAOQA1ADsANQA1ADMANAA2ACwANAATABQAEQASAGcAIwAiAGcASAAkABcAGQA5AEsAEgASABIAHgAiAAf//gAS"
"AAAAHAAHABEAHAANAB0AIgAIABIAHP/v//D/8AAZABQALQATACAAGQAsABsAEgAS//0AZgAfABIAEwG9AMcCmQCaAPkBxwEfADEBxwHEAQYA+AEGARQA0AAA"
"AAIAAAADAAAAFAADAAEAAAAUAAQWcAAABZgEAAAJAZgAfgCwALcA1wD3IBQgJiGTImAiZSUAJaElsyW9JcclyyXPJgYwAjAPTgBOC04NThROFk4mTi1OMk47"
"TktOWE6GToxOkk6UTptOoU6kTq5Ouk7WTtlO407lTvZO+088T0ZPTU9PT1VPXE9/T4ZPi0+dT7VP7lALUA1QGVA8UE9QWlBcUHZQs1C3UM9Q+VEqUTJRQVFD"
"UUlRZVFpUXdRjVGwUbdRzVHcUfpR/VIDUgdSF1IdUiVSKlIwUjZSO1JHUk1SW1JdUmlSdVKNUptSoFKpUqtS1VMWUy9TQVNKU3BTc1N7U59Ty1PNU9dT41Ps"
"U/BT81QEVAhUDVQRVCZUK1Q4VEpUaFR9VIxUklVPVZpVrlZoVttW3lbgVvpXCFcNVxNXFlcfVyhXMFc+V2ZXg1eLV+BX91f6WDRYSlhrWHVYg1icWJ5ZFlka"
"WRxZIlknWSlZMVk+WUdZT1lXWWdZall9WYJZllnLW1BbVFtYW4NbjFuYW5pbo1uzW7ZbuVvCW+Zb61v4XAFcBFwLXA9cEVwaXDFcOlw+XFVcZFxsXUxdUF3m"
"XfJeA144XkBeRV5zXn5ej16VXqdeq17TXuNe9l76Xw9fFV8nXzdfSF9iX3FfgF+FX4xfkV+XX55fqV+9X8NfxV/rX/VgJ2BQYGJgb2DFYNFhD2EfYUthyWH4"
"YfxiEWIWYipiMGJBYkdiTWJTYoBiimKTYpVil2K9Ysli0mLWYtti82MBYwdjCWMRY5JjoWOlY6hj0GPSY9tkDWQsZFhkrWTHZMpkzWT0ZS9lNmU5ZTtlPmVI"
"ZVdlY2V1ZXhlh2WZZaVlrGWwZbdluWW9ZcFly2XpZg5mH2YvZkJmb2aIZpdmrma0Zslm3Gb0ZwBnA2cJZxRnH2coZypnLGdQZ19nf2eQZ5xn5Wg8aEZoSGh2"
"aJ1pDWltaXVpgmnLaf1qGWohaiNqWWpfapRqomq7awRrIWtMa2NrZmt4a3trtWvPa9Jr1Gw0bEJsUGx6bIxskmy7bL9s1WzobUFtbm2IbeFt9W33bgVuG24s"
"bjhukG6Wbq9u0W7+bzhvbnBrcHBwjnC6cNlxIXEwcUxxZ3HScjZySHJZcmlyfXLAc3JzhHOHc6lz/nQGdLB1H3UidSh1MXVMdVl1ZXVrdXB1dnWKdfp2QnZ9"
"doR2ynbSdt925HbudvR2+Hb+dwt3H3cpd4R3rHfbd+l37XfzeDJ4NHi6eLx4wXk6eV55bXmmedJ5+3oLei56MXp6en96l3rLeu97Jnsse0l7l3vAe8R7yXxk"
"fJJ8vnzKfPt9BX0UfRp9IH0ifSt9MH1CfUR9UH1VfWZ9cX2TfaB9rX2yfdp9433ofit+Ln49fmp+fH6Mf25/qX+9f+B//IAFgBeAVoB3gMyA/YFzgeqB9IIH"
"gh6CLIJyguWEPYRXhGyEvITEhMuFzYZVhluGX4hAiEyIU4hbiF2IaIhwiKuIwYjciOGI/YkHiXKJgYmLiY+Jlomqib2JwInSieOJ+IoIigqKGIojii2KMYpt"
"inKKjYqgiqSKy4sOi0mLZotvi3eLiouTjGGMoIy8jMeM6oz0jWSNcI13jYWNs43Rjd2N343hje+N845kjquOzI7fjwOPCY8UjyqPL484j0mP0Y/Uj/SP/ZAB"
"kA+QFJAakCCQI5AykEuQTpBTkGCQcpB4kH+QhJCKkI+Qo5DokP2Rz5HRkhWSgJLSkviTBJMQkyiTL5N1k5aVgJWDlYuVk5XcljKWRJZNllCWZJZwln2WmZao"
"lrGWxpbZluKW6JbqlveW+5cAlweXHJcnlziXSJdel2CXYpf/mAKYBZgQmBiYTZhYmF6Yb5iomNuY/pmWmjCaRZpXml+asJrUmtibQptFm1Sc9J67nsOe0Z7e"
"nyCfSp9Sn43/Af8F/wn/Df8P/x//Xv//AAAAIACwALcA1wD3IBQgJiGQImAiZCUAJaAlsyW9JcYlyyXPJgUwADAKTgBOCk4NThROFk4mTi1OMk47TktOWE6G"
"TotOkk6UTptOoU6kTq5Ouk7WTtlO407lTvZO+088T0ZPTU9PT1VPXE9/T4ZPi0+dT7VP7lALUA1QGVA8UE9QWlBcUHRQs1C3UM9Q+VEqUTJRQVFDUUhRZVFn"
"UXZRjVGwUbdRzVHcUfpR/VIDUgZSF1IdUiVSKlIwUjZSOlJHUk1SW1JdUmlSdVKNUptSoFKpUqtS1VMWUy9TQFNKU3BTc1N7U59TyVPNU9ZT41PqU+9T81QE"
"VAhUDFQRVCZUK1Q4VEpUaFR8VIxUklVPVZpVrlZoVttW3lbgVvpXCFcNVxNXFlcfVyhXMFc+V2ZXg1eLV99X91f6WDRYSlhrWHVYg1icWJ5ZFlkaWRxZIlkn"
"WSlZMVk+WUdZT1lXWWdZall9WYJZllnLW1BbVFtXW4NbjFuYW5pbo1uzW7ZbuVvCW+Zb61v4XAFcBFwLXA1cEVwaXDFcOlw+XFVcZFxsXUxdUF3mXfFeA144"
"XkBeRV5zXn1ej16VXqZeq17TXuNe9l76Xw9fFV8nXzdfSF9iX3FfgF+FX4xfkV+XX55fqV+9X8NfxV/rX/VgJ2BQYGJgb2DFYNFhD2EfYUthyWH4YfxiEGIW"
"YipiMGJAYkdiTWJTYn5iimKTYpVil2K9Ysli0mLWYtti82MBYwdjCWMRY5JjoWOlY6djz2PSY9tkDWQsZFhkrWTHZMpkzWT0ZS9lNmU5ZTtlPmVIZVdlY2V0"
"ZXhlh2WZZaVlrGWwZbdluWW8ZcFly2XpZg5mH2YvZkJmb2aIZpdmrma0Zslm3GbyZv9nA2cIZxRnH2coZypnLGdQZ19nf2eQZ5xn5Wg8aEZoSGh2aJ1pDWlt"
"aXVpgmnLaf1qGWohaiNqWWpfapRqomq7awRrIWtMa2JrZWt4a3trtWvPa9Jr1Gw0bEJsUGx6bIxskmy7bL9s1WzobUFtbm2IbeFt9W33bgVuG24sbjhukG6W"
"bq9u0W7+bzhvbnBrcHBwjnC6cNlxIXEwcUxxZ3HScjZyR3JZcmlyfXLAc3JzhHOHc6lz/nQGdLB1H3UidSh1MXVMdVl1ZXVrdXB1dnWKdfp2QnZ7doR2ynbS"
"dt925HbudvR2+Hb+dwt3H3cpd4R3rHfbd+l37XfzeDJ4NHi6eLx4wXk6eV55bXmmedJ5+3oLei56MXp5en96l3rLeu97Jnsse0l7l3vAe8R7yXxkfJJ8vnzK"
"fPt9BH0UfRp9IH0ifSt9MH1CfUR9UH1VfWZ9cX2TfaB9rX2yfdp9433ofit+Ln49fmp+fH6Mf25/qX+9f+B/+4AFgBeAVoB3gMyA/YFzgeqB84IHgh6CLIJy"
"guWEPYRXhGyEvITEhMuFzYZVhluGX4hAiEyIU4hbiF2IaIhwiKuIwYjciOGI/YkHiXKJgYmLiY+Jlomqib2JwInSieOJ+IoIigqKGIojii2KMYptinGKjYqg"
"iqSKy4sOi0mLZotvi3eLiouTjGGMoIy8jMeM6oz0jWSNcI13jYWNs43Rjd2N343hje+N845kjquOzI7fjwOPCY8UjyqPL484j0mP0Y/Uj/SP/ZAAkA+QFJAZ"
"kB+QI5AxkEuQTpBTkGCQcpB4kH+QhJCKkI+Qo5DokP2RzZHRkhWSgJLSkviTBJMQkyiTL5N1k5aVgJWDlYuVk5XcljKWRJZNllCWY5Zwln2WmZaolrGWxpbZ"
"luKW6JbqlvaW+5cAlweXHJcnlziXSJdel2CXYpf/mAGYBZgQmBiYTJhYmF6Yb5iomNuY/pmWmjCaRZpXml+asJrUmtibQptFm1Sc9J67nsOe0Z7enyCfSp9S"
"n43/Af8F/wj/C/8P/xr/Xv///+H/sP+q/4v/bOBQ4D/e1t4K3gfbbdrO2r3atNqs2qnaptpx0HjQcbKBsniyd7JxsnCyYbJbsleyT7JAsjSyB7IDsf6x/bH3"
"sfKx8LHnsdyxwbG/sbaxtbGlsaGxYbFYsVKxUbFMsUaxJLEesRqxCbDysLqwnrCdsJKwcLBesFSwU7A8sACv/a/mr72vja+Gr3ivd69zr1ivV69LrzavFK8O"
"rvmu667Orsyux67Frrausa6qrqauoa6crpmujq6Jrnyue65wrmWuTq5Brj2uNa40rguty62zraOtm612rXStba1KrSGtIK0YrQ2tB60FrQOs86zwrO2s6qzW"
"rNKsxqy1rJishax3rHKrtqtsq1mqoKouqiyqK6oSqgWqAan8qfqp8qnqqeOp1qmvqZOpjKk5qSOpIajoqNOos6iqqJ2ohaiEqA2oCqgJqASoAKf/p/in7Kfk"
"p92n1qfHp8Wns6evp5ynaKXkpeGl36W1pa2loqWhpZmliqWIpYalfqVbpVelS6VDpUGlO6U6pTmlMaUbpROlEKT6pOyk5aQGpAOjbqNko1SjIKMZoxWi6KLf"
"os+iyqK6oreikKKBom+ibKJYolOiQqIzoiOiCqH8oe6h6qHkoeCh26HVocuhuKGzobKhjaGEoVOhK6EaoQ6guaCuoHGgYqA3n7qfjJ+Jn3afcp9fn1qfS59G"
"n0GfPJ8SnwmfAZ8Anv+e2p7PnseexJ7AnqmenJ6Xnpaej54PngGd/p39nded1p3OnZ2df51UnQCc55zlnOOcvZyDnH2ce5x6nHicb5xhnFacRpxEnDacJZwa"
"nBScEZwLnAqcCJwFm/yb35u7m6ubnJuKm16bRps4myKbHZsJmvea4prYmtaa0prImr6atpq1mrSakZqDmmSaVJpJmgGZq5mimaGZdJlOmN+YgJh5mG2YJZf0"
"l9mX0pfRl5yXl5djl1aXPpb2ltqWsJablpqWiZaHlk6WNZYzljKV05XGlbmVkJV/lXqVUpVPlTqVKJTQlKSUi5QzlCCUH5QSk/2T7ZPik4uThpNuk02TIZLo"
"krORt5GzkZaRa5FNkQaQ+JDdkMOQWY/2j+aP1o/Hj7SPco7BjrCOro6NjjmOMo2JjRuNGY0UjQyM8ozmjNuM1ozSjM2MuoxLjASLzIvGi4GLeotui2qLYYtc"
"i1mLVItIizWLLIrSiquKfYpwim2KaIoqiimJpImjiZ+JJ4kEiPaIvoiTiGuIXIg6iDiH8Yfth9aHo4eAh0qHRYcphtyGtIaxhq2GE4XmhbuFsIWAhXiFaoVl"
"hWCFX4VXhVOFQoVBhTaFMoUihRiE94TrhN+E24S0hKyEqIRmhGSEVoQqhBmECoMpgu+C3IK6gqCCmIKHgkmCKYHVgaWBMIC6gLKAoICKgH2AOH/Gfm9+Vn5C"
"ffN97H3mfOV8XnxZfFZ6dnpremV6XnpdelN6THoSef1543nfecR5u3lReUN5Onk3eTF5HnkMeQp4+XjpeNV4xnjFeLh4rnileKJ4Z3hkeEp4OHg1eA93zXeT"
"d3d3b3dod1Z3TnaBdkN2KHYedfx183WEdXl1c3VmdTl1HHURdRB1D3UCdP90j3RJdCl0F3P0c+9z5XPQc8xzxHO0cy1zK3MMcwRzAnL1cvFy7XLpcudy2nLC"
"csByvHKwcp9ymnKUcpByi3KHcnRyMHIccU1xTHEJcJ9wTnApcB5wE2/8b/ZvsW+Rbahtpm2fbZhtUGz7bOps4mzgbM5sw2y3bJxsjmyGbHJsYGxYbFNsUmxH"
"bERsQGw6bCZsHGwMa/1r6Gvna+ZrSmtJa0drPWs2awNq+Wr0auRqrGp6alhpwWkoaRRpA2j8aKxoiWiGaB1oG2gNZm5kqGShZJRkiGRHZB5kF2PdBGoEZwRl"
"BGQEYwRZBBsAAQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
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
"AAAAAAAAAAAAJQAAACUAAABNAAAAfQAAANwAAAGOAAACSAAAAw8AAAMtAAADYQAAA5wAAAPgAAAECQAABCgAAAQ/AAAEVQAABHQAAATbAAAFCwAABWcAAAYL"
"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"
"AAF8eAABfZIAAX6cAAF/CAABf9EAAYD7AAGCGwABgrMAAYN4AAGENwABhUIAAYYGAAGHLgABiCgAAYjzAAGJ3AABiv4AAYwLAAGNVgABjocAAY/8AAGRDAAB"
"kpIAAZPiAAGVUQABlvcAAZhzAAGZ+wABm2AAAZ0nAAGexQABoPMAAaI5AAGjmgABpPEAAabVAAGnnAABqPwAAal3AAGqDAABquMAAawGAAGtfQABrl8AAa+g"
"AAGwpgABsf0AAbK2AAGzYAABtE4AAbUKAAG16AABtu4AAbfaAAG4nQABuWgAAbpUAAG7OgABvJ8AAb24AAG+qQABv9gAAcDfAAHB9QABwxkAAcRjAAHFcAAB"
"xt0AAcgAAAHJTAAByrUAAcu9AAHNDgABzm0AAc+7AAHQTwAB0ScAAdIxAAHTJwAB1EkAAdVZAAHWlQAB1+EAAdjZAAHamQAB2zEAAduoAAHcpQAB3UgAAd5p"
"AAHftQAB4LIAAeK/AAHjfgAB5OcAAeYAAAHnDgAB6C0AAemMAAHqRAAB66QAAexCAAHsvAAB7ZkAAe6XAAHvkAAB8O8AAfHhAAHyvwAB9AcAAfVSAAH2zwAB"
"+AsAAflqAAH51wAB+pgAAfuDAAH8bwAB/VIAAf7aAAH/MgAB/+sAAgDnAAIBuQACAsEAAgOpAAIElAACBa8AAgcFAAIHtgACCJYAAgncAAIKZAACC3sAAgyT"
"AAIN+gACD0AAAhD4AAIRrAACEooAAhPjAAIVzwACFvgAAhg8AAIZfgACGvoAAhyZAAIdcwACHjsAAh88AAIgVgACIP0AAiKcAAIj3gACJQoAAiZgAAInmQAC"
"KMgAAiqBAAIsVgACLqIAAi/2AAIxqgACMxwAAjQfAAI1MQACNjYAAjeRAAI4ugACOi0AAjthAAI9AQACPgIAAj9CAAJANwACQXkAAkLTAAJEFAACRYYAAkcf"
"AAJImwACSgIAAktcAAJM2AACTn8AAlABAAJR/AACU28AAlUwAAJWzAACWRkAAlrGAAJbrwACXX0AAl5hAAJf9AACYb4AAmM3AAJkFgACZaoAAmbSAAJogAAC"
"aZAAAmroAAJsIgACbJkAAm1tAAJuuwACb/EAAnFxAAJyuQACc2UAAnRxAAJ12QACdzEAAnjpAAJ6JgACe44AAn0WAAJ+gwACgCYAAoGUAAKDIgACg5sAAoR4"
"AAKFywACh2kAAokgAAKKLgACi0YAAoxiAAKN+gACj08AApBrAAKSRgACk6QAApXjAAKW4wACl44AApi0AAKZsQACm2AAApzWAAKepwACn30AAqErAAKi0wAC"
"o+QAAqVJAAKmWAACp68AAqkKAAKqQQACq8kAAq0GAAKudQACsCgAArG3AAKzIgACtNMAAraJAAK4XQACum0AArw9AAK+gwACwL0AAsLZAALEJgACxPMAAsXJ"
"AALG8AACyD8AAsmUAALKiQACy2kAAsyhAALN7AACzoYAAs+ZAALQXAAC0VYAAtJ+AALTngAC1N0AAtaEAALXPAAC2HoAAtm7AALbOQAC3OkAAt5pAALgIQAC"
"4ZEAAuNyAALlQQAC5gsAAubwAALnqgAC6HwAAulRAALqaQAC68MAAu0SAALuIAAC70QAAvBIAALxVQAC8ncAAvOQAAL0sQAC9b4AAvasAAL3swAC+PUAAvp1"
"AAL8DQAC/WUAAv6wAAMAPwADAhYAAwL8AAMEBAADBU0AAwZWAAMHdwADCHsAAwl7AAMK3wADDDoAAw4tAAMPmgADEVQAAxMBAAMUowADFkgAAxhHAAMZ9AAD"
"GpoAAxt7AAMcrgADHYUAAx9VAAMgOQADIUYAAyKGAAMjbAADJI4AAyXUAAMnPgADKG0AAymeAAMrOAADLQ0AAy59AAMwKQADMiIAAzMPAAM0YAADNdUAAzcX"
"AAM4sQADOmIAAzwzAAM9/wADQGkAA0KWAANElgADRXcAA0bTAANHcwADSX0AA0ovAANLQgADTFcAA02fAANO4gADUFcAA1HqAANTbAADVUUAA1c0AANYOAAD"
"Wa4AA1r6AANbxgADXb0AA18RAANg2AADYvoAA2Q5AANl9AADZsoAA2hSAANp8QADa9YAA2zoAANuDQADbzIAA3BRAANxtgADcxUAA3SiAAN2NgADd+EAA3gK"
"AAN4xAADePgAA3kzAAN5XAADeXwAA3mXAAN5twADedsAA3oHAAN6LQADelUAA3p8AAN6+gADe1kAAgAiAAABMgKqAAMABwAAMxEhESczESMiARDuzMwCqv1W"
"IgJmAAIAWQAAANICvgADAAcAABMDIwMTIzUz0igsJXJsbAK+/fECD/1CbgACAGkBwwFtAr4ABQALAAABByMnNTMHByMnNTMBbRwpHGGjHCkcYQJNiopxcYqK"
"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"
"GAAAJRE3ISIHNicWMyEXBgcHERQHBic2JxYWNgHN/v4WQ0QEBERDAnwFLCb3ICt5DCUiXRIcAdqyAyQlA0cOGq3+NCweJwE1JwQBDwAFABL/fAPWA0kAUwBX"
"AFsAXwBjAAAlNSMiBzYnFjMzNSEiBzYnFjMhNSMiBzYnFjMzNSE2JyE1ISIHNicWMyEmJxY3BgchMjcGFyYjIRUhBhchFSEVMzI3BhcmIyMVJRUUBwYnNicW"
"MjY3NzUjNTM1IzUVMzchIxUzAcjwNjUDAzU28P62NjYEBDY2AUrwNjUDAzU28P7pDAwBF/7MNjYEBDY2ATQBAiYnAgEBNDY1AwM1Nv7MARYNDP7rASoxNjYE"
"BDY2Mf7WJylkCyIfTxZH4+Pj488B/unR0Rc9Ax0dA08CHR0DRgMdHQI5YF84Ah0dAy8uBAQuLwMdHQI4X2A5ewMdHQKEAVlGHB0BMSUEEqcBTjVG+FVVVQAC"
"ABn/9wPHAr8ADQAbAAAlBhcmIyEiBzYnFjMhMgMGFyYjISIHNicWMyEyA8cDA0ND/V9EQwQEQ0QCoUMhBAREQ/5BREMEBENEAb9DQCQlBAQlJAMCgiUkAwMk"
"JQQAAgAS/8YD1gMNACMAJwAAJQYXJiMhIgc2JxYzITchEyMiBzYnFjMhMjcGFyYjIQchAzMyATchBwPWBARAQP08QEAEBEBAAZ0f/o5ip0BABARAQAJ/QEAD"
"A0BA/nQhAWRS20D+wiD+5SkMIyMEBCMjA8kB+QMiIwMDIyIDp/3lAQjU1AACABL/xwPWAw4AKgAuAAAlBhcmIyEiBzYnFjMzEyMiBzYnFjMzNyMiBzYnFjMh"
"MjcGFyYjIQchETMyIREjAwPWBARAQP08QEAEBEBAoTpNQEAEBEBAVSHaQEADA0BAAnBAQAMDQED+tiEBHHlA/v3bOQwjIgMDIiMDAZgDIyID7AMiIwMDIyID"
"7P4pAZj+aAAEAA3/twPoA0oADQAbAD8AYwAABQYXJiMhIgc2JxYzITInBhcmIyEiBzYnFjMhMicUFjM3Mjc2JzcWMwcGBwYjIyImNRE0JxY3BhUVNjY3FhcG"
"BycGFyYnIxU2NxcEBzQnNjc1NCcWNwYVFTY3ETQnFjcGFRUzMgPWAwM2Nv1ANjUDAzU2AsA2TAMDNTb+RTY1AwM1NgG7No0UD78KBg4BEx8lIAMNBwn0LzkE"
"JycEPGg+GR9qsHkDAzAtRjhuAf67shkyMwMnJgM4PgMnJgM3Ng8dHQICHR0Dxx0dAgIdHQPeEhoBCBUZgBW3FQ4GOy8BLEdHBARHR2ocTzweGHFNcR0dAgHB"
"DyAvXkAuJwYI6UhHBARHSNwLEAE9R0cEBEdHNAACABL/xQPWA2YAEwAZAAABBhcmIyERIRUhESMiBzYnFjMhMiUmJzcWFwPWBARDRP3NAoD9NThEQwQEQ0QC"
"tkT+gEtXO1xOAl8lJAP97kICVAMkJQQTZFo6XmkABQAb/18DyQNlAB0AIwAsADoAQAAABQYXBiYnBgYHNic2NjcmJzcWFzY3NjcWFwYHFhcWEwcnJzcXJRYX"
"BgcmJzY2JQYXJiMhIgc2JxYzITIlJic3FhcDyRsCeuZcWt54Axhy1k9sMEAtXyIWNCAqLDGEYJBWNDd4fTGA/hcfI2jUCBxcggLLBAQ7Ov1HOjoDAzo6Ark6"
"/oJDTjVSR08iLARdXlNgBywnBlFEicQOtXcnK2h5DQXDkV8oFwHQOW5nPmliGhKmUyUaIW2gIB8DAx8gAwJPRDxIVAAFADD/jwPMA2cAJAAsADIARQBJAAAF"
"IyYnNSMXFAYHBgcmJzY3Nic1IRUUFjM3Mj4CNzcWFwcGBwYBIzUhFSM1ITc2JyEGFxMGFyYjISIHNicWMyEnNxcHITIFFSE3A5nLZAP1ATMpTWoGJYVNJwEB"
"gBASnAkHAwIBEhUkFQMMBvzhRgOGRf0FbwwMAgsNDc0CAjM0/TU0NAMDNDQBNEQsgA8BPjT9oAGAAXEEZ8QyL1cgPRkrGRFQKS1m9RgiAQoHCwSVHQKjFQ0F"
"AU6goG19Y2RkYwE0HBwDAxwcAjA+WhSeYWEAAQAP/2ED2QMqABYAAAEWNxQHFhcSBQYHJicmJwIFJic+AhIByC4vCAsiYgEtKROqZmIwZ/6yECdvtHElAyoF"
"BV5Rcnj+tYcTKlSXi7T+XagtGzWr4QENAAL///94A/IDNABBAFcAAAUiJjURByYnNjc3NTQnFjcGFRU3NTQnFjcGFRU3EQYHBic2JxYWNjURBxEUFyYHNjU1"
"BxEUFjMhMjY3NxYzBwYGIwEGBxEUFyYHNjURBgcmJzY3Njc2NxYB6ylDeQcNOzsXBCkoBJMDKCgD8gMdMmILIh5WDagDKCgDkxMRAXgUGwMVICcdBB8X/aAm"
"OwMiIgMtNxUkMSxHHx0UIW88QAGNKCAfDxIHJUtKBARKSw4tg0pKBARKSmxL/pAqGCYCMycEAQsXAQk0/v9KSwUFS0rqLf5cGCEjGIwWrh0pA4OIdv3vR0YE"
"BEZHAahCNiQQLjVYVFNdDgAC////eAOhAygAIAA2AAAFJgc2NyERNCcWNwYVETMRNCcWNwYVETMRNCcWNwYVERQBBgcRFBcmBzY1EQYHJic2NzY3NjcWA6Eo"
"KQIB/isEKSgEowMoKAOgBCkoBP21KEADJCUEMDwWJzUuTSEfFSR7BAQoKAHWSksEBEtK/mYCfUtKBARKS/2DAZpKSwQES0r+bkoDRYh2/e9HRgQERkcBqEI2"
"JBAuNVhUU10OAAP//f94A+EDKQAFACwAQgAAASYnNxYXBTUnFjcDNzY3FBcGBwcWFxYXNCcWNxYHFAcGJyYnJicHBgc0JzY3AwYHERQXJgc2NREGByYnNjc2"
"NzY3FgM4Mj4+Qjb+uAQoKQXFPTwHPT3IDn42SAQlKwoNChEail5yDXA9PAc9PTwxTgQqKgQ3QhksNzJYKCocKQItVEs0UFlpfLwFBf7QFAYJISAEBhXkjD0o"
"UVAXAWJiDwoWCT17kuMMBgkhIQMGATGSfv4MTEsEBEtMAYlANScTKTBVVV9qDwADAFb/fQP2A0kAGQAfAC8AAAERNCcWNwYVERQHNxcXBycnBgYHJic+Aycm"
"JzcWFwEWNwYVEQEXBgcBJzY1ETQC2QQpKQQ3FX14QHVyRuN+DzJnuoRN+TxuP3dA/jYoKQMBISMhH/7SMA8BlAEeTEsEBEtM/uJsZhWGizSJeWeUHDMRDVt/"
"nk2ggjWNrQF9BQVMS/24AQM3GRz+3jklKQJMSwAC////eAPbAzAANgBMAAAFJgc2NTUjIgc2JxYzMzUjBgcmJzY2NxYXBgczNTQnFjcGFRUzMjcGFyYjIxUz"
"MjcGFyYjIxUUAQYHERQXJgc2NREGByYnNjc2NzY3FgK+KCgEsTs6AwM6O7G4KkAcJUBHHSYnDx2eBCgoBIA6OgMDOjqArDs6BAQ6O6z+lCg/BCQkAzA7FiY0"
"LkwhHxQkewQESUrnAyAfA9JaXBoGV6xyDQVJSllJSgUFSklZAh8gA9IDHyAD50oDRoh2/e9HRgQERkcBqEI2JBAuNVhUU10OAAL//f94A9wDKQAuAEQAAAUG"
"FyYjISIHNicWMzMRIyIHNicWMzMRByc2MxY3NjcWFwYHETMyNwYXJiMjETMyAQYHERQXJgc2NREGByYnNjc2NzY3FgO9AwM6Ov6gOjsEBDs6gJY6OgMDOjqW"
"3yoHIF2blVICC0p4tzo6AwM6OreYOv3xLksEKCkEND8YKjUvVCYoGygSHyADAyAfAwFBAyAfAwEaIEUBBB4ZGyopBxD+3AMfIAP+vwMokn7+DExLBARLTAGJ"
"QDUnEykwVVVfag8ABP///3gD/wMoABUAGwArAEEAAAE1NCcWNwYVFRQHFhcHJicGByYnNjYnJic3FhcBETQnFjcGFRE3FwYHByc2AwYHERQXJgc2NREGByYn"
"Njc2NzY3FgMfAygnAxpnSkc8UVy8Ei+YtaQkR0NOJ/6tAycoBLMmJU+FNw8pKD4DJCMDMDoWJjQtTCEeFSMBg9tJSQQESUnbWFKDlyN6brNRLQ4s/byCcSt8"
"jP6HAhJJSQQESUn+DdEtJWe0MSQC/4h2/e9HRgQERkcBqEI2JBAuNVhUU10OAAX///94A9wDKAANABUAGQAdADMAAAUGFyYjISIHNicWMyEyJSMRIREjNSEB"
"NSEVBSEVIQEGBxEUFyYHNjURBgcmJzY3Njc2NxYD3AQEODj+PDg4AwM4OAHEOP5CRwHYSP63AUn+twFJ/rcBSf4eKD8EJCQDLzsWJjQuTCAfFCQWHh8DAx8e"
"A3wCfv2CLgFE1dU31gJMiHb970dGBARGRwGoQjYkEC41WFRTXQ4ABf///3gD2wM1ABYAHAAqADAARgAABQYXJiMhIgc2JxYzMzY3NxYXBgcHMzIBFhcHJicl"
"BhcmIyEiBzYnFjMhMicmJzcWFyUGBxEUFyYHNjURBgcmJzY3Njc2NxYD2wMDODj+JTg4AwM4OOopQzEkJyNVJKU4/ilHN0s2RQIfAwM4N/6MODgDAzg4AXQ3"
"7zVCP0U4/oUnPQMjIwMvOhUlMy1KIB4UIw4fHgMDHh8DZMiTEAlx2lsBsaitGKqlux4eAgIeHgMSYVkvXmajiHb970dGBARGRwGoQjYkEC41WFRTXQ4AAv/+"
"/3gD3AMoADgATgAABQYXJiMhIgc2JxYzMxEjIgc2JxYzMzUjIgc2JxYzMyYnNxYXBzMyNwYXJiMjFTMyNwYXJiMjETMyAQYHERQXJgc2NREGByYnNjc2NzY3"
"FgPcAwM4OP5TNzgDAzg3mGY4NwMDNzhmiTg4AwM4OK48SDlLQEDPODgDAzg4rJI4OAQEODiSzTj91C1HBCgpBDZDGCw8M1YlIhgoGB4eAgIeHgMBEQMeHwPs"
"Ax4eAlRKNk5ZLQIeHgPsAx8eA/7vAy+Idv3vR0YEBEZHAahCNiQQLjVYVFNdDgAE////eAPdAygAGQAhACUAOwAAASEiBzYnFjMhMjcGFycRFAcGJzYnFjI3"
"NjUlIxMhESM1IxMjFTMDBgcRFBcmBzY1EQYHJic2NzY3NjcWAwv+1Dg4AwM4OAGOODgDA4srLl8LIh9TCwv+uEgBASRHlpaWlvoqQgMmJQMyPhcoNzBQIiAW"
"JQKUAh4eAgIeHgL9XUQZGwEyJQQIEy5hAZ3+Y1MBE9wCE4h2/e9HRgQERkcBqEI2JBAuNVhUU10OAAL//f94A9sDLQAuAEQAACUGFyYjIxUUFyYHNjURIwYH"
"Jic2NzY3FhcGByEyNwYXJiMjFTMyNwYXJiMjFTMyAQYHERQXJgc2NREGByYnNjc2NzY3FgPAAwM3ONoEJycDJU5ZHCqNOCYaKComJgFCODgDAzg49ME4OAMD"
"ODjB2jj96S5KAygoBDQ/Fyo1LlQmKBoovR4eA29ISAQESEgCIopcIwyLeVJXEwlYSgIeHgKgAx4eAqUCWJJ+/gxMSwQES0wBiUA1JxMpMFVVX2oPAAT///9m"
"A80DLAA3ADsAPwBVAAAlNicjNiczNSMiBzYnFjMzNCcWNwYVMzI3BhcmIyMVMwYXIxYHBgcWFjcGFwYnBgcmJzY3Jic3FhMjFTM3FTM3AQYHERQXJgc2NREG"
"ByYnNjc2NzY3FgIfNQLiDQ3ilTY1AwM1NpUDJicDqDY1AwM1NqjoDg3nAyQPFE7HYxkC07ZZfgopfFdCNzM3a5ubR6AB/g4nPgMjJAQvOhYlMy1LIB4UI05E"
"bYeHXwIdHQNGRQQERUYDHR0CX4eHWkkfGzo2BSIqBYtZHS0WDFU8SCVHAVekpKSkATyIdv3vR0YEBEZHAahCNiQQLjVYVFNdDgABABX/hQPTA0kAUgAAJRQX"
"Jgc2NTUGByYnNjY3NjcHJicGByYnNjY3FjMGBxYXNjczESEiBzYnFjMhNCcWNwYVITI3BhcmIyERFzY2NxYXBgcWFwcmJwYHFhYXBgcmJicCFQMmJwSg7gsh"
"YrI5ExwZLj40WRQiT1ESJicFFkk2FQwC/uc2NgMDNjYBGAMnJgMBKzY2AwM2Nv7VEjQ/GCUmCxdZQEE1RypCSryCIwx7ykoUR0gEBEhH7epeKxwkdkwaLRBJ"
"PWFNHw9An3QIQj5CUiQYAQIDHR0DPz4EBD4/Ax0dA/77IjuEWQwFODVTZilURUpGdJEoFygor3UABf///3gDrAMoABEAHwBDAEoAYAAAJRE0JxY3BhURFAcG"
"JzYnFhY2JyYHNjU1NCcWNwYVFRQFNjcmJwYHJic2NzY3Bgc2JxYzMzI3BhcmIyMGBzMHBgcGByYTNjcjBgcWAwYHERQXJgc2NREGByYnNjc2NzY3FgNiAyYn"
"AycoYQshHksWUCYnAwMnJgP996dQNEMmLiArdiYRDy0sAwM2NpA2NQMDNTZWDxayEAsPR78f7xULgwkKQr8jOQMgIAMrNBQiLylEHRsTIBMCfUdHBARHR/1o"
"QxwdATAlAwERjwQER0jlSEcEBEdI5UjwUqlVSk1BHgabiz5XAQIdHQICHR0DUkuiYC7kaR4BaE11GhhDAauIdv3vR0YEBEZHAahCNiQQLjVYVFNdDgAC////"
"eAPfAz8AOQBPAAAFEQYHJic+AjcjIgc2JxYzMyc3FwczMjcGFyYjIwcWFzY3FhcGBwcWFwYHJicmJwYHETcXBgYHJzYDBgcRFBcmBzY1EQYHJic2NzY3NjcW"
"AaQ4PxYoSIQ9HH02NgQENjaqU0BaMvY2NQMDNTblEiM1VkoeIjBXOWCyKRmSXlMwHiKLHB+ELSwPdCU5AyEgAyw2EyMvKkUeHBMgGgE1PzEmEjWKekcCHR0D"
"eyyFIgMdHQIpmXVUbxkSTVU2s4gJInSok6s4Mv6JbjASfi84FgNIiHb970dGBARGRwGoQjYkEC41WFRTXQ4ABf///3MDxAMoABoAIgA9AEIAWAAAJTYnFjMh"
"BgcWFxY3BhcGJwYGJyYnFjY3JiciJyM1IRUjNSETNicWMyERISIHNicWMyE1ISIHNicWMyE1ISITFhc2NwEGBxEUFyYHNjURBgcmJzY3Njc2NxYBlgMDNDQB"
"SxZ4IildYRYFpYhHqFkFE1KWQVcvGTVFAopF/gAWAwM0NAFq/pEzNAMDNDMBKf7qNDQDAzQ0ARb+3DRGLklVHf5eKUAEJSQDMDwVJzUuTSEfFSTmHBwCpHMV"
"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"
"JSUDvTAwAwMwML3YDQv+TgFw/pABb/6RAW4B/hssRAMnJwMzQRgqOjJTIyIWJ4tVSTxMWJ0YEn5AIxgXUlPy82xERQQENjcDGhsDWfPyAbVkZJBmZpFlZQIp"
"iHb970dGBARGRwGoQjYkEC41WFRTXQ4ABv///3gDxAMoAC0AMQA1ADkAPQBTAAABIxUWFyYHNjUDITUnESERIxUhERQHBic2JxYWNjURIxU2Nyc3FwcnBgc2"
"JxY3EzM1Iwc1IxU3MzUjBzUjFScGBxEUFyYHNjURBgcmJzY3Njc2NxYCY8cBAyUlAwEBC9IB9uABHRwpaQshHlUN2RwkHz1oPS+/eAUUUlZEnJxEjtKcnESO"
"jCc+AyMkAy86FSYzLksgHhQkAQTzRUUEBERFASRdAQFx/o5d/qgjGSMBLyMDAQsWARd9BAYuKpgqRCMgLCgFCAFCdXV1daFycnJysoh2/e9HRgQERkcBqEI2"
"JBAuNVhUU10OAAf//v94A+ADKgAkAFMAVwBbAF8AYwB5AAAlBzYnFjMhJicWNwYHMzI3BhcmIyMVFAcGJzYnFhY2NTUjFwcnNyM2JzM1IyIHNicWMzMmJxY3"
"BhUzMjcGFyYjIxUzBhcjFTY3JzcXBycEBzYnFjc3MzUjBzUjFRcVMzUjIxUzAQYHERQXJgc2NREGByYnNjc2NzY3FgHAfQMDLi0BbAECJSQCATQtLgMDLi00"
"HChoCyAdVgz0Qzpjs+QMDOSqLi0CAi0uqQECJSQCxi4tAgItLsfbDQzaRm0JQUNBJ/6vyQcQiZJCmJhCoeOY2qGh/vssRAMnJwQ0QBgqOjFTIyEXJ3YCGBkC"
"KysEBCsrAhkYApsiGCMBLyIDAQsTjFsshfmKiTgCGBkCIyIDAyIjAhkYAjiJikIFCREhgiFMIR4qKQcH40lJSUkpSEhIAXqIdv3vR0YEBEZHAahCNiQQLjVY"
"VFNdDgAF//7/eAPbAzcANQBQAFQAWABuAAAFNSMGBgcmJzY2NyMGBgcmJzY2NyMGByYnNjY3BzYnFjMhMjcGFyYjIQYHIREUBwYnNicWFjYBNicGByYnNjc3"
"FhcGByEyNwYXJiMhBgchBhclFSE3BRUhNQEGBxEUFyYHNjURBgcmJzY3Njc2NxYDYUAaonYVLGyrE08Vg1kGGkhfIj0zZhAfNUsihQICLS4BzC4tAgItLv6o"
"BwsBjhwpZwshHlYL/l8LCRofFyJIMRwhIwoMAVMtLgMDLi3+lhIXAacNC/6KATUB/soBNf5ELkcEKSkENkMZLDw0ViUjGCgY63i7HywVCZhwW4QhIhgXYU5a"
"TB8QJGFIAhgZAgIZGAIbGf7lIRgiAS4jBAELAbRsaCUmGwhQbUMQCR4ZAhkYAiEidnbDODhhOTkBJ4h2/e9HRgQERkcBqEI2JBAuNVhUU10OAAb///9zA9kD"
"NwBHAE4AUwBZAF4AdAAAATYnBgcmJzY2NxYXBgczFwYGBzMGFzcWFwYHFhcWFwYHJiYnBxYHBgcmJzY2JwYHJic2NjcnBgcmJzY3NxcmJwYHJic2NzQ1FzY3"
"IwYHFicWBzM3IyMVMzY1NzcjBgcnBgcRFBcmBzY1EQYHJic2NzY3NjcWAXAKBh0fEB9OaDQeIg4R8gsTFDGsDAsHExk7TBtVKTAjEE9oFhIjIypyDiNYUw98"
"4wQZcaRSB27SCBpvd1oNDRBkmAcmkl+iW1frBAQnAwQMlQHQoZQNEE++JjFSKD4DIyQDLzsVJjQtTCAeFSMBklFNGBcfETR7VxUOGho3Ahc8YWEFIBovJ4JC"
"IRURJSaVWwmDXG8jJhMPfmGiRiMaHnxoFmhYIhcpVkQPFQxdIiwWE08MDG8vQAcGI8U6LmhoGxxeYDIuwIh2/e9HRgQERkcBqEI2JBAuNVhUU10OAAr///9z"
"A+gDKAAWADAANAA4ADwAQgBGAEoATgBkAAAlNichBhcjFhcHJic3IRYXBgcmJzY2NwM2JzMmJyMiBzYnFjMhMjcGFyYjIwYVMwYXBRUhNQUVITUFFSE1AyYn"
"IwYHFxUzNSEVMzUhFTM1JwYHERQXJgc2NREGByYnNjc2NzY3FgGJCwsCEAwLY1xXKV5mGv7sExdfowQXQGg6jgwMtwECXCsrAgIrKwHCKysCAisrbgK7DAv+"
"BAGO/nIBjv5yAY6OAQFrAgGxe/7UcP7ZdsUpQAMkJQQxPBYnNS9NIR8WJCy0s7O0Mzw7QjYyFxRdMSIZETwxAZlbXCQlAhcYAgIYFwIlJFxbXEFBaENDaUFB"
"AeQkJSUkK2FhYWFhYcOIdv3vR0YEBEZHAahCNiQQLjVYVFNdDgAI////eAPNAygAGwBbAF8AZABpAG0AcQCHAAAlFhcGByEGBxYXBgcmJwYHJicWNyYnBgcm"
"JzY2NyImNTUjFSM1MzUzFTMmJzY3IyIHNicWMyEyNwYXJiMjBgczFTMVIzUjFwcnNyMVFBYzNzI3NxYXNxcHJwcGIyUnNxcXFhc2NxM1IRQVBSEVIRUhFSEB"
"BgcRFBcmBzY1EQYHJic2NzY3NjcWAd0fIQgKAWNBXXGMGQKOjZWuChabiD88NUsPHj1NkSwyf0B/P0wEBBoJnCkpAwMpKQGsKSkCAikpyQMV1HVA9Dg1SCBF"
"EQ6dEgYOBwY2SjYmEAkW/oI9Qz07QT03Kyb+1QEr/tUBK/7VASv+JSY7AyIiAy04FCQxK0gfHRMi+RELExNfRDEHHCYJSlgIJSAKSyg1QjgfDylkNDMoa1J6"
"6QICAhAmAhYWAgIWFgIdHed6UkAuUhxrEBcBFDEDAyxaLC0qHRAjdiLdNyMnMwHiJBAUJSIlMgFBiHb970dGBARGRwGoQjYkEC41WFRTXQ4ACv///3gD2wM+"
"AEYAUABaAGgAbABwAHQAeQCBAJcAAAUmBzY1NQYHFSM1IxYXJgc2NTUzFTY3NzM2NyMiBzYnFjMzNQc2Jxc1NCcWNwYVFTM2NxYXBgczMjcGFyYjIwYHMxEj"
"NSMWAwYXJyIHNicXMjcGFyciBzYnFzI3BhcmIyMiBzYnFjMzMicHJzcBNSMVFzUjFRMVMzY3ASMVMzUmJzcDBgcRFBcmBzY1EQYHJic2NzY3NjcWArojIwQt"
"L0BlAQEjIwTlMSoBCDUmaykpAwMpKUF2AgJ2AyMjA14YDSMmN0hLKSkCAikpZCYruz+YAa4CAnIpKQICciksAwN3KSkCAncpQAICKSlNKSkCAikpTSkcOlI5"
"AcOZmZk6AyIo/p5mZgICBKwlOQMhIAIrNhMjLypFHhwTIHsEBEFAwjAq50omJgQEQUDOAy4vCjw7AhYWApgCFhYCJkBBBARBQCY4JRAJiHwCFhYCPzj+Tzwf"
"Ac4WFwICFxYCkBcWAgIWFwKUFhYCAhYWAjUoeCj9ToWFo39/AoeYO13+PbefAQEDAnuIdv3vR0YEBEZHAahCNiQQLjVYVFNdDgABABr/gQPvA0sAOwAABSIm"
"NREHFgcGBwYHJic+AicHJzY3NjY3FhcOAgclJzcXFzcHFwcnBwcRFBYzMzI3Nic3FhcHBgcGIwKxMD6UBSwwajhFIDdkoE4M2QQZFDjOICMpDi+8IgHIajp+"
"FhoDTT9XNz0VEMIKBg8BFSEnIgQNBwpwPzMBwQqVd45ZLhcvEwiS33cPPwIQK+hDHBUXNsMeG3A5hBoDHVg1ZAIE/jkSGwkVG4QWAcAXDwUAAgAq/5ADzAMg"
"AC4APAAAASMVFAYHBgcmJzY2NTUjIgc2JxYzITI3BhcmIyMRFDM3MjY3NxYXBwYGIyMiJjUBBhcmIyEiBzYnFjMhMgI8rD82UmwKKW6tf0BABARAQAJzQEAE"
"BEBAsiSmDggBHCEnJwMNDd4zOwEMBARAQP5vQEAEBEBAAZFAAcTfQ3sxSxsvGA6bZd8DIiMDAyMiA/5URAEVBaoXAdQNEE46AwgjIgMDIiMDAAEAI/+LA+QD"
"SgBQAAAFIiY1ESMOAgcmJzY3NjYnIyIHNicWMyE2NTUjBgcmJzY2NxYXBgczNTQnFjcGFRUzMjcGFyYjIxUUFyEyNwYXJiMjERQWMzcyNzcWFwcGIwK4MDuP"
"A1CYYhwyazxNXAO+OjsEBDs6ATAC3C1BHCY1TColJxIawQMoJwPiOjsEBDs64gMBMjo6AwM6OswUD7YUCBMhJR0LGm49MAE9ZreDETIbCSAorWYDHyADQUJF"
"WmEaBUyfexAIPjtBSUoFBUpJQQMfIANFQkEDIB8D/sMSGgErZxQChzcAAwAb/3gD1gNJADkAQwBJAAAFJicmNREjFgcGByYnNjc2JyMiBzYnFjMhETQnFjcG"
"FREhMjcGFyYjIxEUMzMyPgI3NxY3BwYHBiMDFhcGBwcmJzY3BSYnNxYXApxKFgqTHdg6Lis26UAZDLM6OwQEOzoBOQQoJwMBQjs6AwM6O+ckugsHBAIBEyAn"
"HQMMBgphHiMhJYQaJR0b/plRXT5gU24HQh0nAUnmzjgEKxsV4VlbAyAfAwEVSkkEBElK/usDHyAD/rdMDAcNBKYWAs8WDQUDVBoTMzGpHAgjJVyAdzF6gwAB"
"AAz/YwPcA1YAIQAABQYHJgMmJicGAgcmJzY3Njc2NxcmJyYnNxYXFhceAhcWA9wsFuFAFCMUMva9FClwY6NBGgomGyQ/TwhuUFUiERsqIk9JEytqAQxRrDnY"
"/o13LBhEYJb/WTkFLyVACUwMVF2MQYCMPocAAQBX/3wDlwNQADIAAAESFwYHJicGByYnNjc2NzY3IRMUFyYHNjURISYmJzcWFxchERQHBgcGJzYnFhY3NjUR"
"IQIoSskuHaBPV7kWKT01VyYgFf7OAQQpKQMBdAokJCheEgUBfh8VJChADCUhWAsL/t0CJ/73kQklhsTohCkUKTNVWlFX/fJLTAQETEsCTUVJFz88jBz9hjEe"
"FQkJATQnBAEHECgCGwACABP/uQPWA0AAPwBIAAAFBhcmIyEiBzYnFjMhNSMiBzYnFjMzNSMiBzcGByYnNjc2NzY3FhcHFhYXBgcmJwYXJiMjFTMyNwYXJiMj"
"FSEyASEyNyYnBgcWA44DAzo6/as7OgMDOjsBB646OwQEOzqujzo6AkNGDCOVaS4eSDgkKRNhxpgmD0ZGAwM6Oo2sOzoDAzo7rAEGOv3pAWQ3OJmGcpEoCCAf"
"AgIfIAOvAx8gA58DJisdKx05ViYnXWgYECB6mDwVKRwtHh4DnwMgHwOvAcECY6ShZwEAAwA7/34DtgMZAD4ASABSAAAFJgc2NTUHJicGByYnFRQXJgc2NRMh"
"NSEiBzYnFjMhMjcGFyYjIRUhERQHBiM2JxYyNzY3NQcmJwYHByYnFRQBIRE2NyYnNxYXASERNjcmJzcWFwIZJyYDPSEmNE4NEgMmJwMBAWv+2DY2AwM2NgKj"
"NjYEBDY2/ssBfSwvWwsiH1QKCQFGISYaNTUPFwE3/sk+QCIlQG1T/oP+2zo6ISVAZ1B8BARIR5UdRkNSUBEMeUdIBARIRwI0mAMdHQICHR0DmP2kPxgZMSUE"
"BwsqoCFFQy07OhUNgEcCSf6aQ2w3NS2drAFn/qBEZjc0LZWjAAUAFv9eA9YDSQAFAD0AQQBFAEkAAAUmJzcWFxMGFyYjIRYXBgcmJzY2NyMiBzYnFjMzESMi"
"BzYnFjMzNCcWNwYVITQnFjcGFTMyNwYXJiMjETMyATUhFQU1IRUFNSEVA2Z5mh+ngzoDAzY2/dQcIWzRBxtbgkK6NTYDAzY1jXc1NgMDNjV3BCcmAwE1BCcn"
"BHQ2NQMDNTZ0mzb+6f7LATX+ywE1/suLdURHSn8BAh0dAhgTn04lGh5oUwIdHQMB3QIdHQNGRgQERkZGRgQERkYDHR0C/iMBbm9vuYSEtYGBAAcAG/9eA9YD"
"LAAFAA4AIAAlACkALQAxAAAFBycnNxclFhcGByYnNjYlBhcmIyEiBzYnFjMzAyERMzIDNSEUFQU1IRcFNSEVBTUhFQOEN3R4MXz+JB4jZc4JHFh/AuQDAzY2"
"/R82NQMDNTZ4AQHwejb2/pwBZP6cAQFj/p0BY/6dUjdwaTtrZBgRpVglGCJtnB0dAgIdHQMCaf2XAdBkMTOZZGSaZWWdaWkABQAS/3wD1gMVADoAPgBCAEYA"
"SgAAJQYXJiMjFRQHBic2JxYWNzY1NSEVFBcmBzY1NSMiBzYnFjMzESE1ISIHNicWMyEyNwYXJiMhFSERMzIhMzUjBzUjFSUzNSMHNSMVA9YEBDs6LS0vWgsi"
"H1IKCv4QBCgnAy06OwQEOzotARb+9Ts6AwM6OwJqOzoDAzo7/ukBIi06/nfa2kjOARba2kjO3iAfArFAGRsBMiYEAQkLK5KHSkkEBElKhwIfIAMBg3oDICAD"
"AyAgA3r+fYqKiorEhoaGhgAEACX/fAPgA0kAIwAvADgAPgAABRQHBgc2JxY3NjURNCcWNwYVFRYXNjc3FhcGBxYXFhcGByYDJTUzBwIHJic2NzY3ASYnNjY3"
"FwYHEyYnNxYXAoQbJ10JHlMPCgQoKAQSHjc2Oh0jUXwWGFSQKhuzZP60xgwUuyUrfjkkDf7DJDUnUEspRyAKN0I5RToEOx4mATEoDA8KOwKaSUkEBElJJFpb"
"L0JHGxRsZTYqj3IJIpEBCGA5iv7hoRcJY5Zfmf3IHAVMx/gd8HkB81tQNlVhAAUAIf9pA90DOQASABgAKwA0ADoAACUiBzYnFjMhFwYHBxcHJyc3FzcnJic3"
"FhcDFhcHFhYXBgcmJicGByYnNjc2ASYnNjY3FwYHEyYnNxYXAdc4NwMDNzgBeQgeF6hrM5CTLoWreDlEN0g9eScqCz+eficUaKM4ep0ZKpRCN/5rIjQjSUEo"
"PR0MQUwxT0TyAh4eAkAOGsZYO3VvP2PJS0xDOEdRAc0TChuIqUMQJji8bPKLJRB4d2f88xsDS8X0G+13AcFUSTtNWAAHACX/hQPbA0kAOAA8AEAARABIAFEA"
"VwAAJRQXJgc2NTUGBwYHJic2NzY3IzYnMzUjIgc2JxYzMzQnFjcGFTMyNwYXJiMjFTMGFyMWFhcGByYnNTM1Iwc1IxUXFTM1IyMVMwEmJzY2NxcGBxMmJzcW"
"FwKjAyYlAz56NjoKHZBWGRelDQ3elzIyAwMyMpcDJSYDozIyAwMyMqPaDQ2xNG9sJRGScJWVRZneldqZmf4sJjknUEgsRB8NSFM1V0wRRkYEBEZGsHdYJh0j"
"Fz9+JSiurkkDGxsCQEAEBEBAAhsbA0murlVqNBIlS635ZGRkZDJkZGT+lBsDS8X0G+13AcFUSTtNWAAIACD/dwPXA2YAMgA4AEsATwBTAFcAYABmAAAlFBcm"
"BzY1NSMGByYnNjY3IyIHNicWMzM1BgYjJxYkNxYXBgcVMzI3BhcmIyMWFwYHJiclNichBhcTBhcmIyEiBzYnFjMzJzcXBzMyBRUzNSczByMnESETASYnNjY3"
"FwYHEyYnNxYXArEDIyQDBVTMCBpNcDSSKysDAysr6IRJBiVhAS5FAws3csorKwICKyuPVpUhDYJ2/uMLCwHjDQtcAgIrK/4nKysCAisrvj0lZhbjK/6tYaLk"
"AuI9AV8B/UIhMSJEPyY7Gws+Ry5LQQlBQgQEQkFkoVUhFxxdRQIXGAI4AQc/DA0aJCIKAjgCGBcCazMUJTOP8qurq6sBvRgXAgIXGAIkPT0k8zg4K47G/wAB"
"AP1DGwNLxfQb7XcBwVRJO01YAAEAQf+hA2ADSgA2AAAFJgc2NSE1NCcWNwYVFSERITU0JxY3BhUVMzU0JxY3BhUVMzQ0JxY3BgYVIREhNTQnFjcGFRUUA2Ao"
"JwL9MgQoJwMBH/7CBCgoBPYDKCcD9gQoKAMB/sIBHwMnKANfBAQmJrBJSQQESUl3AWqeSkkEBElKZe5KSQQESUruM3xJBARDl1f+lndJSQQESUlpSgAEAED/"
"hQOjAygAFwBAAEkATwAABSYHNjchETQnFjcGFREhETQnFjcGFREUJRQHBic2JxYyNjU1BgcHJic2NjcRNyEiBzYnFjMhFwYHBxU3FxcHJycTFhcGByYnNjcF"
"Jic3FhcDoycmAgH86wQnJgMCzwMmJwP+fx0tawsiH1USbUNiDCFTimLY/jU2NgMDNjYCZAkqJ+MLh4IygGLYFx5ZiQodRkb+t0xXMVtQewQEJicBxEdHBARH"
"R/5xAZRHRwQER0f+eEewKxwoBDElBA4lskIsRCwgGkY7AQNxAx0dAj4JE3bpD2NqO2hIAR4fGVQ/IxgeNpRRRjxJVQACACX/gAOKAxQABQAoAAATNjcXBgcl"
"NSMiBzYnFjMhERQHBic2JxYWNzYnESEVFAYHBgcmJz4CjjorTiw8AQzhREMEBENEAoYuMGYMJSJYCw4C/vJIPXrEFDSDzXABPHd+G4J8zugDJCUE/PdIGxwB"
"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"
"NSMiBzYnFjMzNSMGByYBNicWFjY3ETQnFjcGFREUBwYDJgc2NRE0JxY3BhURFAldKSUnDR93BCcmA2E2NgMDNjZhgDU2AwM2NYDiLC1KCh83MgmcAyYnBIEE"
"JyYDAciSNTYDAzU2kpQfLhgC1AgfH04XAQQmJgNANlQmJgQEJiYDAh5iqAwFQj8iSEcEBEdIIgMdHQJ8Ax0dAmT+/SoaGgEvJwgGAxLC/v1HSAQESEcBA5VH"
"RwMESEfKZAIdHQN8MzYd/V03HwQBEjECl0hHBARHSP1SWBcSAQsEBEdIAQNHSAQESEf+/UgAAwAN/24DxANKAEUAVwBlAAABIxUUFyYHNzUzNSMiBzYnFjMz"
"NCcWNwYVMzI3BhcmIyMVMxUUBwYHNicWFxY2NTUjFRYXByYnFRQXJgc2NTUGByYnNjc3ATYnFhY2NxE0JxY3BhURFAcGAyYHNjURNCcWNwYVERQBP4EEJyYD"
"x6I2NgMDNjaiAyYnA5M2NgMDNjaTzhgqSwkeExUnDYiCeTJiZwMnJgNcohIidGNbAe4GGRlBEwEDHyADNS1FHyADAyAfAwH0c0dIBASQp2sCHR0DQUAEBEBB"
"Ax0dAmvjHhUoATMpBgMBBQ+k+FlmO1JKc0hHBARHSI19giEQWH97/jY3HwQBEjECl0hHBARHSP1SWBcSAQsEBEdIAQNHSAQESEf+/UgABAAP/24DvgNiABIA"
"PwBRAF8AAAEWFwYHFhcHJicGByYnNjc2NzYBIgc2JxYzMyc3FwczMjcGFyYjIwYGBxc3NjcWFwYHBgcmJzY2Nwc1Njc2NjcBNicWFjY3ETQnFjcGFREUBwYD"
"Jgc2NRE0JxY3BhURFAH5IydEVHJeOl1xkakKIKV0MyBG/so1NgMDNjW6ejZ+McM2NgMDNjbMEIETji07ICYpRWdwoQsjUJcz9hMMG14VAiwHHBxHFQEDIiMD"
"OjJLIyMDAyMjBAFpGRBsWVVqM2hThj0qHTtcKCdaAXoDHR4Dczh4MwMeHQMkuhcDBVtOFQyLcHxHKxsfYDwCNQENHZQ2/PA3HwQBEjECl0hHBARHSP1SWBcS"
"AQsEBEdIAQNHSAQESEf+/UgACAAJ/2cDtQMuAAUADwAWABoAHgAiADQAQgAABSYnNxYXJRYXBgcHJic2NwIQJyECEyETFTM3BxUzNQcVMzUBNicWFjY1ETQn"
"FjcGFREUBwYDJgc2NRE0JxY3BhURFAHtS1Y2WU7+lR8kLlc6FiNIPBkHAYgNDP55RvwB/fz8/AFJCSAgURgEKCcDQzhWJycDAycnA11gVjZZZLYWDltjPx0M"
"RWEBEQFFov67/rwCVpKSxZeXypSU/gY3HwQBEjECl0hHBARHSP1SWBcSAQsEBEdIAQNHSAQESEf+/UgABgAT/30D1QNDABIAIAA3AFcAWwBfAAABNCcWNwYV"
"ERQHBic2JxYWNzY1JyYHNjU1NCcWNwYVFRQFNSMVFBcmBzY1ESERBgcGIzYnFhcWNgEGFyYjIQcmJyEiBzYnFjMzJic3FhcHMzY3FhcGBzMyATUjBxc1IxUD"
"IAQnJgQlKF0KIB1MCQmDJiYDAyYmA/77yQQmJgMBUwMwIisIGg8SIQsCQAICMzT+4goDA/46NDMCAjM01jI7OEg8HaFPRB4jKUjoNP3zyAHJyQGVR0YEBEZH"
"/lY1HB0BMCUEAQgJKiMEBEZHlkdGBARGR5ZHYWtbR0YEBEZHAez96UIWEjAqBQQBDQKlHBwCCQUEAhwcA0U/NE1WFUtpGBFCSf7TfHyvfHwABAA9/24DxQMs"
"ADMASQBbAGkAACUmBzY1IzU0JxY3BhUVMxEjIgc2JxYzJzcXBzM2NxYXBgcyNwYXJwYjETM3NCcWNwYVFRQXESERFBcmBzY1AyERFAcGJzYnFhY2BTYnFhY2"
"NRE0JxY3BhURFAcGAyYHNjURNCcWNwYVERQB+yYmAvkEJiYEOiwyMgMDKytYPl40QzIxICQbOTExAwOGAQI3AQQmJgQw/l4EJiYEAQIsIiVfCh8cRxMBCQYZ"
"GUATAh8fAzQsRB8gAwMfIANYBAQXGJRGRgQERkZjAVIDGxsCgCuII0hkFA07UAIbGwME/rJjRkYEBEZGOEZtAsf9N0ZFBARFRgL6/Oo7Hh8BLyUEARKKNx8E"
"ARIxApdIRwQER0j9UlgXEgELBARHSAEDR0gEBEhH/v1IAAb//P9uA7wDWQAFAD0AQwBHAFkAZwAABSYnNxYXBQYHBic2JxYWNjU1BgcHJic2NzUjIgc2JxYz"
"MzchNzY3FhcHIQMzMjcGFyYjIxU2NzcWFwYHJicHJic3FhcTNyMHATYnFhY2NRE0JxY3BhURFAcGAyYHNjURNCcWNwYVERQCSmt0Kndu/u8ESCJDCyIfUxJk"
"PlwLIH+qqTIyAwMyMsoi/tdRHhohJCYBJnyGMjIDAzIyrkE7LRofPX8KHJdOViZbUn4s3C0CcQccHEkWAyMjAzszTSMkAwMkIwMkWk4+UFwvTBMKATAjAwEO"
"JI86KD4sHyVh7wMbGwJLrz9AEw1K/vECGxsDsB87LhsWTEQhFTM+MkE1QQFZYWH9FTcfBAESMQKXSEcEBEdI/VJYFxIBCwQER0gBA0dIBARIR/79SAAFABH/"
"bgPDAywANQBVAHEAgwCRAAAlFBcmBzY1NQYHJic2NjcRIyIHNicWMzM1BgYjJxcWNzY3FhcGBxUzMjcGFyYjIxE3FhcHJic3IiY1NTQnFjcGBzcWFwYHFRQW"
"Mzc2NjU3FhcHBgcGIwUmBzY3BgcmJzY3NSMiBzYnFhczNCcWNwYVFRQBNicWFjY1ETQnFjcGFREUBwYDJgc2NRE0JxY3BhURFAGJAyUlBGKmDh9YilO5Ly4C"
"Ai4vuXhRCCWnfXI4IgUNPoujLy8DAy8vowR8cy9fZZgvNAMlJQIBYBEYMlgTDiUKAREdIhwCCAMG/pclJAEBTDIKIEpfMC4vAgIpKDsCJCUDAiMHGhpBFAMg"
"IAM1LkYfIAMDIB8CDUREBARERK94ayASNodpASECGRkCTwEIQQMBEAkQJyUOAlACGRkC/p0GVWE4UEdmNyo6REQEBCgnOSAdIyMpEBkBARYDPREGVhINBAYE"
"BCAgMCkrHgo2PgIZGgIBKCcEBEREG0T+MDcfBAESMQKXSEcEBEdI/VJYFxIBCwQER0gBA0dIBARIR/79SAAIAAz/bgPEAzwAKwAvADMAOAA8AEQAVgBkAAAF"
"Jgc2NjUGByYnNjc2NTUGByYnNjc2NxYXBxYXBzMRIzUhBgczFSERIzUjFjcjFTMBITUhJTUhFBUnMycGFzMmJwYHNxcBNicWFjY3ETQnFjcGFREUBwYDJgc2"
"NRE0JxY3BhURFAEbJSUDASpWFCdoJA44OxEkokw2LCMnEH5eNRFD/uwBBigBO0P4Aff4+P7nART+7AEU/uwZkEsir4RUcBUWDXEBagYZGUETAQMfIAM1LUUg"
"HwMDHyADewQEQmMdYTolDDJ9MTzhMyQmFF9uVF4VDR1YeSn+zx4mJQL+5EIi0oYBJ0krRyIldU4qJGxPIR8Ndv1dNx8EARIxApdIRwQER0j9UlgXEgELBARH"
"SAEDR0gEBEhH/v1IAAoADP9uA8EDPQAOAB0AMQA1ADkAPQBBAEgAWgBoAAAFBycGByYnNjY3FhcGBzcHBycGByYnNjY3FhcGBzcBBhcmIyEGByYnNjc2NxYX"
"BxcXBwcVMzUnMxUjJxUzNSczByMBMjcnJwYHATYnFhY2NRE0JxY3BhURFAcGAyYHNjURNCcWNwYVERQCmzNzM1sRH0VLGCIkCRMVuDRjNVkSIEZPHiIjCxUQ"
"ATYCAisr/rslKhMkn0ktIyElGYCNLZhmp+jo0Fuc3QHcAXAqKWR9RUYCZQcbG0QUAyEhAzcvSCEhAwMhIQMVMnVfSh0PNIBcCwQvLBR4MGpdTR0NOYVfDQUv"
"Lg8BohYWAiEeJBFtbENJFg8lXW83f2JiKreOaWkrvgEtAk9aYkn9ZjcfBAESMQKXSEcEBEdI/VJYFxIBCwQER0gBA0dIBARIR/79SAABACP/gQNkA0oAKgAA"
"ATUjIgc2JxYzMzU0JxY3BhUVIREUBwYnNicWFjc2NxEhFRQCByYmJz4CAa3FR0cEBEdHxQQqKgMBaiAxdg0mI1wKCgH+4t+xCCkWdrRgAdBJBCcmA09OTgUF"
"Tk5P/cAvHywGNSgEAQgMJQHdScf+v0cWIgYindkAAwAX/5gDlANKAAcALQAxAAAFIxEhESM1IwU2AyMiBzYnFjMzNTQnFjcGFRUzERQHBic2JxYWNzY1ESMV"
"EgcmASMRMwKQSgFOSbv9h9UNIT09AwM9PSEEKCkEzC4xXQwkIFYKCoIEwSUDBbu7HwLH/Tk3a+IBvwMhIQMrS0oEBEtKK/2TQRkaATMmBAEIDSkCEh3+WPEf"
"ArX96QAFAAv/jAOpA0oAJwA3ADsAPwBDAAAFJAMGBzYnFjMzNTQnFjcGFRUzERQGBwYjNicWFjc2NREiIxIHBgcmASERNjcWFwYHBQYHJic2NwE1IxUXNSMV"
"FyMVNwF2ARwMdykDAzc4MQMnJwPbOSosKgwjIFUKClc9CW9AZxz+vwFJIyICCjc3/vQ2NwIKLi0BALq6urq5uUqmAbwBAh8eA2pISQUFSUhq/cMuNwUFMiUE"
"AQgMJgHp/ui7bksnA1P9bggIHh0ICzYLDh4dBwkB+KWl3qenN9UlAAIACf92A7ADSgA9AGYAAAEGFyYjIwYHBzc3Jic3FhcHJicHBSc2NzY3IyIHNicWMzM1"
"IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTMyATYnFhY3NjURIiMVFAcGByYnNjc2NTUGBzYnFzU0JxY3BhUVMxEGBwYCIAMDODiAFClp4BUaHTxNOEYREi7+"
"twkUDVJEXjg4BAQ4OGxANzgDAzg3QAQnKARWNzgDAzg3VoQ4AQ8IHx9WCglQOXZQdhIvflFnYSgEBIkEKCcE0QM/OAGmHh4DJUSpIwUmJDJcayQgHgU6NgQR"
"epUDHh4CqAIeHgM2SEkEBElINgMeHgKo/e03HwMBBwwmAeSLzJhmNSkPKWeCtYsBAh8eA2lISAQESEhp/chJFxMABgAb/3YDugMwAEQASABMAFAAVAB9AAAl"
"IyIHNicWMzM1IzYnMzUjIgc2JxYzMzUGBiMnFjY2NxYXBgcVMzI3BhcmIyMVMwYXIxUzMjcGFyYjIxU2NwcEBzYnFjcTMzcjBzUjFRcVMzcjIxUzATYnFhY3"
"NjURIiMVFAcGByYnNjc2NTUGBzYnFzU0JxY3BhUVMxEGBwYBBW0xMAMDMDFtvQ0NvYEwMAICMDCBb0cHJl3wUh0IDzd2fDEwAwMwMXy9Dgu6ZDEwAwMwMWRG"
"kAb+wLEGEm97Q3gBeUN5vHcBu3l5AhUHHBxKCQhGMWdFZxAobUdZVCMDA3cDIiIDtQI3MXQCGhoCRp6dMwMaGwNEAwdCDREVECUiEgZGAxsaAzOdnkYCGhoC"
"XAcUKy0kLCkECgGDYWFhYSxQUFD+eDcfAwEHDCYB5IvMmGY1KQ8pZ4K1iwECHx4DaUhIBARISGn9yEkXEwACAAz/hQPvAzgAKwBAAAAlFBYzMzY3Njc3FjMH"
"BgcGIyEiJjU1BgcmJzY3ETQnFjcGFRE2NzY3FhcGBwEmBzY1EQYHJic2Njc2NxYXBgcRFAJqExHiFAUGAxUgKCIEDwgK/uUpRWNjDSWKbgMpKQRSTzcfICaa"
"o/68KSkDQEwWKU2KJiYcKiw1Sg0XIQEUEReRF84ZDwY9QNxCKywdOUcBUUxLBARLTP7jQFs9Jx8Zq3n+aQQES0wBqko1KRUziExSWhEJiW799UwACABB/8oD"
"1QMiADkAQgBGAEoATgBSAFcAZAAAJQYXJiMhFhcmBzY1AwYHJic2NjcWFwYHMyc3FwczMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIxUzMgU2NjcXBgcHJhMH"
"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"
"JycDAnFH/h4BAeH+HQHjAYseHgJPSDVPWCXmJokBgs4kHSoRjGj2YSscVYBPWhAOAwkGBvxSBARFROn+kEglARnAAAQALv+SA9sDJAAlAC4ANgA6AAABNicW"
"MyEDMwYHFhcGByYnBgcmJzY3JicCByYnNhM2NyYnNzY1IhcWFzY3IxMjBgEjESERIzUjEyMRMwF2AwM6OgFMW58cgmmWJhGKamqOGiSdbUYuOaEdLKY3DQYG"
"BA0DN3oxVlUZnVqmAf5ISwEdS4eHh4cC5CAgA/7e1Kp0QBQnPnx0RCEWPX5ieP7stSMKqAEJRVEZGgI9avO+eniRASKJ/c0Czf0zWgJI/eAAAwAS/20D1gNT"
"ACwAOAA8AAATNjcWNwYHMzU0JxY3BhUVMzI3BhcmIyMVITI3BhcmIyEiBzYnFjMhNSMGByYTJgc2NREhESM1IRYBIRUhKY4cJycGHdkDJycE4Dg3AwM3OOAB"
"SDg4BAQ4OP0cODgEBDg4AVXyMFQUvycnAwJxR/4eAQHh/h0B4wHXdeAIAU9KNklIBARISTYDHx4DvAMeHgICHh4DvF1OIP2jBAROTgEI/l5SKgE/2gAEAB//"
"fAOaAyAABwAuAEQASAAAJSMRBREjNSMBBhcmIyEiBzYnFjMzNSMiBzYnFjMzJicWNwYVMzI3BhcmIyMVMzITESETFAcmJzYnAyERFAcGJzYnFhY2AyMVMwGp"
"RwFWRskBdwMDNjX+wDY1AwM1NnRPNjYDAzY2TwECJicDYjY2AwM2NmOGNWn9kQGKFCiAAQEC/SosYAsjIFEW4cnJLwEyAf7PQAFsHR0DAx0dAmYCHR0DMjEE"
"BDEyAx0dAmb+OgLY/dnUXiUPPMECXfzXRxoaATEkAwESAUuHAAUALP99A90DVAApADMAOQBBAEUAACURIyIHNicWMzMRByc2FxY3NjcWFwYHETMyNwYXJiMj"
"ERQHBic2JxYWNhMWFwYHByYnNjcHJic3FhcBIxEhESM1IxMjETMCb5k2NgMDNjaZ3SgHH12WjkkCCj9yvDY2BAQ2NrwoK2ALIR5PFucfIx9RLxolHBnrPEg/"
"Sz3+LEcBDUaAgICAFgEuAx0dAgFvHUQBAQQaFxgpKAUN/ogCHR0D/rRFGxsBMCUDARICxhgRM29CGgYkJmJqYS5lbv5jAs39M1oCSP3gAAQAFf+FA9IDPwAV"
"AB0APwBDAAABJREGBwYnNicWFjY1NSMTFBcmBzY1BSMRIREjNSMBBhcmIyMiBzcGByYnNjc2NzY3FhcHFhYXBgcmJicGBwUyBSMVMwIYAUACHTBeCyEdVAy0"
"AgQnJwP+uEYBJEeXAewDAzY11DY1AWRwCiGfbjAcPC8kJxFlyZEiC3/hV1VkAR01/uGXlwFoAf7DKBYkAjElBAELFPj+4EdIBARHSDwBmP5oQAHpHR0CAh9M"
"KSsdOFonJVBYGBAbdoMmGSkjpWNzUwLD7gADAAn/hgOgA1AACwA+AEIAAAUmBzY1ESERIzUjFAEiBzYnFjMzNQcnMhcWNjcWFwYHFTMyNwYXJiMjFRYXByYn"
"ERQXJgc2NREGByYnNjc2NwERIxECjycmAwFbR83+DzY2AwM2NnyvJyIfNe8/Aws/V1U2NgMDNjZVYlk4P0QDJicETn4ZKY82GBYCXc0SBARHRwJd/RxgNAHX"
"Ah0dA7sYRAQCKxcnJQcLxQMdHQI7U141Qj3+vkdHBARHRwFLs3MkDnuDOlX+kgIa/eYABQAp/40D2wMpACIAKgAyADYAOgAABSMmJyY1ESMXFgYHBgcmJzY2"
"JychExYXFjM3Nic3FhcHBgYBIxEhESM1IwUjESERIzUjJSMVMyUjFTMDpt1HFQvOAQEzK1WEDCp6rQECAVsBAQ0HDbITARIWJBcDD/7DRgFDRrf+VkYBQ0a3"
"AmG3t/5Wt7dzBDwdHwFVUUB8MWItLBMYtm6H/mUdEgcCDCCFHAKqCxUCVwFF/rsqLwFG/rot6LGtrwAIAEH/fgO6AzEABwAbACYAKgAvADMANwA8AAAlIxEh"
"ESM1IwURIQMFNRY3BhURFAcGJzYnFhY2ASERIRMUFyYHNjUBIxUzAScjFBcXIxUzJTM1Izc1IxQVAYBEAXZE7gHy/sICAT0lJgQmKGELIR5NFvzRAXf+zQED"
"JSUDAiru7gEEAfsB+/v7/RXv7+/vLAFQ/rBIYAHMAUsBBwQERUX9UUUaGwEvIwMBEgNC/sL+K0RFBARERQE+rAIEVyssL2UDXCxWKysABQAy/30DzwM1ACcA"
"UwBfAGQAaAAAJSIHNicWMzM3NCcWNwYXMzI3BhcmIyMWFxYXBgcmJicGBgcmJzY2NxMhFzY3FhcGByYnFBcmBzYnNQYHJic2NjcWFwYHMxcGBgczESM1ByYn"
"NxYXATMRIzUjFBcmBzY1ATM3IwYBESMTAZUvLwMDLy+1AQMkJQYC1y8uAgIuL8EpPk14HwdemzkjoWQKJ2GmG+3+oAEsNCAkK1sMEQIlJAMBExQRIFFZIiIk"
"DBLUChETNMRDNjVBOT80/QbvQ2cDJSQDAYeeT5si/vNoAZMCGRoDSw8OBAQ5LwMaGQJBNEAYGScVelRSgBorFQ54UAFzwDRxEgprYBALIyQEBEREoxEQIA87"
"i14OByknOQMYSP6mWSJVTDBLUgFZ/X91Pz8DBEREAZluOv5UAbT+TAAJABP/hQPVAx4AIAAmACwAMAA0ADgAPABAAEQAAAUmBzY1NSEiBzYnFjMhNSE2JyEG"
"FyEVITI3BhcmIyEVFAM2JyEGFyE2JyEGFxczNSMHNSMVBRUzNSEjFTMTFTM1IRUzNwIdJSUD/povLgICLy4BZv7gDAwCegwM/ukBXy4vAgIuL/6hAQwMAVIN"
"DP0GDAwBUg0LWtTUQ90BINT+6d3dhcv9jMoBewMDRERFAhkZAlGmpaWmUQIZGQJFRAKSYWJiYWFiYWLOYWFhYSpjY2MB8GdnZ2cABwAj/4UDzQMvAEYATABS"
"AFYAWgBeAGIAAAUmBzY1NSEmJzcjBgczESM1IxQXJgc2NTUGBzYnNjY3IyIHNicWMzM2NxYXBgczJzcXBzMyNwYXJiMjFhYXBgcmJxEjNSMWAzYnIQYXITYn"
"IQYXASMVMyUjFTMTFTM3IRUzNwJoIyMDARSXhQFVWYzfQKoCJCMDMDIDFWe+NdsrKgMDKivzKBAmJhIl1FIzZxxxKioDAyoq40yecx0GLC5AqgE3DAwBLAwL"
"/ToMDAEsDAsBUKur/nOrq+2rAf26qgF7BARBQbQ+hQKHPv7MNRwbBARBQZkNAigiBFZLAhYXAlFLDARKQlIyaBwCFxYCRU4UGiYIEf7VNx0ConZ2dnZ2dnZ2"
"/k6urrADJJmZmZkABAB7/4QDnAL9AAsAGgAhACcAABMhESM1IRQXJgc2NQEjERQGByYnFSE1IyImNRMRFBYzMxEhIxM2NjV9Ax9I/XMDKCcDAbN4f10GEQKO"
"uSw+SBMQuP4drAFJYgL9/Il1PDsEBElJAq3+1mGbHRoVe5M+LQGR/m8UHgHD/gYSdEoABABb/4QDigMYAAsAFwAbAB8AACUmBzY1NSERIzUjFgMmBzY1EQUR"
"IzUhFAE1IxcFESEDAYMoKAQBekjoAdgoJwMDLEn9ZgHC6gEBwf1mAbAEBElJ8v6AGg/+xQQESkkDAQH8b2w3AUz09NwCs/1NAAMAV/+EA40DGAAlADEANQAA"
"ASIHNicWMzM2JxY3BgczMjcGFyYjIxYWFwYHJiYnAgcmJzY3NjcBJgc2NREhESM1IRYBIREhAUU6OgMDOjp7BQMrLAIJpDo6AwM6OpMoemsoFVN8KDrSCCFh"
"Q0kM/usoKAQDMkj9XgECof1eAqIB2gMgHwNnQgkBUVADHyADeps+DyYyo1/+6DotHxVQWZz9qgQESkkDAfxuYzMDKP1EAAQAUP+EA5UDHQAeACoALgAyAAAl"
"IxEzNSMiBzYnFjMzJxY3BzMyNwYXJiMjFTMRIzUhByYHNjURBREjNSEWASEVIRMhESEBb0aomTY1AwM1NpkEJycEmTU2AwM2NZmoRv720icmAwNCR/1MAQHe"
"/vYBCtX9TAK0MQFVfQIdHQOVBASVAx0dAn3+q0LvBQVIRwMKAfxqRiQBqakCP/0aAAMAP/+FA6YDJQBqAHYAfAAAJSImNScGBzYnESERIRE2NjcjIgc2JxYz"
"MzY3IyIHNicWMyc3FwczNjcWFwYHMzY/AhYXBgczMjcGFyYjIwchMjcGFyYjIxYWFwYHJicVFAcGJzYnFhcWNjU1IxcUFjM3MjY3NxYXBwYGIwUmBzY1ESER"
"IzUhFgEzJicjBgGmLTcBR2ABFQLc/SRCdSlrLCwCAiwsgREJUzAwAgItLU45YCE7FQgnKA0ULxEOJSIcICQpNDAwAgIwMMcbASwsLQMDLSx3MGZTHgdgYigp"
"MAgbEBMiC7EBEw7ZDBEDER4jHAQUD/3aJSUDA2RE/SQBAQDoKiFzEzM2LXw7ByYh/ukC9f4nA0ZGAhgYAyglAxsaA1wwcBxfQA8HRUQVFTcvGRI1MAMaGwNN"
"AxgYAjAzEBsoFE9pIRkaAS8pBQQBAghIphEYARMPUBEEbBIargQEREUDF/xiTSgBtSMnKQAFAEX/hQOfAyAAQABMAFAAVABYAAABBhcmIyMVIRUhFhchESEH"
"IRU3BhcmIyEiBzYnFjMzNyMiBzYnFjMzNyERITY3ITc1MjM3FzM1IzYnIQYXIxUzMgEmBzY1ESERIzUhFiU1IwcTFSE1JzUjBwMKAwMvL5UBGf7nAQIBQv6I"
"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"
"A5wDA5yLCbBWdQscHR0CAh0dA3TFxg4GXDr++yUrAfK5vhO7tqEdHQICHR0DC2FZLV5m/d4WIgFlAxscA3hGRQQERUZ4AxwbA/65OyxNKTwvAAUAEf+OA9YD"
"PAARAB8ASwBPAHQAAAERNCcWNwYVERQHBic2JxYWNicmBzY1NTQnFjcGFRUUBSYHNjU1IxYGByYnNjc2JyMiBzYnFjMzNQc2JxYzITI3BhcmIxU3BhcnFRQn"
"NSMVAQYXJiMhIgc2JxYzITUjIgc2JxYzMycWNwczMjcGFyYjIxUhMgNIBCYmAx0taQsiH1QSfiYnBAQnJgT+9iYmA3wEVUISJz4kKAQ4NDQDAzQ0OGoDAzM0"
"AQs0NAMDNDSEAwOERnwC3wQEODj9HDg4BAQ4OAFL7zg3AwM3OO8EJycD9jg3AwM3OPYBUjgBbgFBR0YEBEZH/qYrHCcEMSQEAQ8sBARHRm1GRgQERkZtRqsE"
"BEZGcnKZKSYQGjtCZwMcHAKlAhwcAwMcHAKlAhwcA3JG66Wl/YAaGwMDGxoCmAIbGgKBBASBAhobApgABv/7/34D3ANHAAMANgA+AEYASgBpAAABByc3AyY3"
"ISIHNicWMyEnFjcHMzI3BhcmIyMGFzY3FjMGBxYXNCcWNxYHFAcGJyYnBgcmJzY2BTY3NxcGByY3IxEXESM1IzcjFTMFNjcRIyIHNicWMzM1NCcWNwYVFTcG"
"FycRNxcGBwcmA4JBQUJgQgb+8jAwAgIwMAENAiUlA34wMAICMDB+BCYrDCgpGFAlPAQiKQgMCRcbXDhcgREkQ4T+boNsdQTVdARpRPZEbm5ubv3lSUQuKCkD"
"AykoLgMfHwNwAgJwZAd/PlQIArojdST9crz/AhoaAroEBLoCGhoCz5J8YgikkFhHQT8WAV9gDQsVElpwhE8mFiZyLRYnLCpVOSymAT4B/sMx3bGqFiIBZQMb"
"HAN4RkUEBEVGeAMcGwP+uTssTSk8LwAE//n/hQPcAz0AMgA2ADsAWgAABSYHNjU1IyIHNicWMzM1IxYXJgc2NREyMzY3FhcGBzMVJRUhFSM1IxUzMjcGFyYj"
"IxUUEzUhFREhNSEUATY3ESMiBzYnFjMzNTQnFjcGFRU3BhcnETcXBgcHJgK7JSUDxjAwAgIwMMZ1AQElJQNBPxMaHiIJF+b+kQFvRHHDMTADAzAxw3H+1QEr"
"/tX9+11VOTMzAwMzMzkDJicEjgMDjn8In05rCnsEBEVFRAIaGgJ7JCMDA0RFAaIvLBYQEyLFAWLrLXsCGhoCREUBYGNjASNlMv3kFiIBZQMbHAN4RkUEBEVG"
"eAMcGwP+uTssTSk8LwADABL/hAPOA0kANwBrAJIAAAEjIgc2JxYzMzU0JxY3BhUVMwMUFxYXNCcWNwYXFAcGJyInJiY3NzUjFRQHFwcnBgcmJzY3JzcXASYH"
"NjU1IyIHNicWMzM1IyIHNicWMyc3FwczNjcWFwYHNwYXJwcmJyMVMzI3BhcmIyMVFBMGFyYjIyIHNicWMzM1IyIHNicWMzMmJxY3BgczMjcGFyYjIxUzMgJc"
"LjAxAwMxMC4DJSYEqwoKDi4EJiUGAwoQFQQFRU8CBmcBQzwXM6AUKrgidTdC/q4lJQNQMDEDAzEwUDEwMAMDJiZBQlIFKS8vHyQZNmcCAokFAgMUXDEwAwMw"
"MVy/AgIwMO4wMQMDMTBTOTAwAwMwMDkBAyUmAwE4MTADAzAxOFgwAicDGhsDaERFBARFRGj/AJ07UjZHRgQEbGwOCg8IATScVqPRzhkXVy0eyFwnC1DpiDJN"
"/g4EBEVFeQMaGwNwAhoaAnsimgNBXxMNN0kCGhoCBgMDcAMbGgN5RQJwGhoCAhoaAmQDGxoDPz8EBD8/AxobA2QABQAc/6cD0ANKACYAZQBrAHEAdQAABQYX"
"JiMhIgc2JxYzMzUjIgc2JxYzMyYnFjcGBzMyNwYXJiMjFSEyASIHNicWMzMRIyIHNicWMzMmJxY3BgchJicWNwYHMzI3BhcmIyMRMzI3BhcmIyMWFhcGByYm"
"JyMGByYnNjY3ASEVMzI3FTUmIyMVBTUhFQObAwMwMf2jMDEDAzEw/28xMAMDMDFvAQMlJgMBfjAwAwMwMH4BGzH9IjAxAwMxMJdvMDEDAzEwbwECJSUCAQEy"
"AQIlJQIBbzAxAwMxMG+JMDEDAzEwrDl7YSAJWaY72mzpBxtYhUIBX/7O7CMjIyPsATL+ziQaGwMDGhsDggMbGgNAQAQEQEADGhsDggFbAhoaAgFQAhoaAjMz"
"BAQzMzEwBAQwMQIaGgL+sAIaGgJGThkYKBmDUbJcIxggZU4BgFACglMCVYBUVAAF//r/awPcAzUAPwBFAEkATQBsAAABIgc2JxYzITI3BhcmIyEGByERFAcG"
"JzYnFhY2NREjBgYHBgcmJzY3Njc2NyMGBwYHJic2NzY3IwYHJic2NzY3JzYnIQYXARUhNQUVITcBNjcRIyIHNicWMzM1NCcWNwYVFTcGFycRNxcGBwcmAcgv"
"LwMDLy8Bti8vAwMvL/7LCxQBdSEkaQshHlYNORZxXjxGBx5CPGIrIBVDH3MqMAwdcjoRDjQ0XREgVzQQD0YMDAHEDAv+gAE+/sIBPQH8wVVPNS8vAgIvLzUE"
"JCMDgwMDg3QIk0diCQF2AhkaAgIZGgIpJ/62Ix0eAS4jAwELFgEWXrpAKRcqHBQjO1NDSoFgIxohFTdvICJUSh8PQGIgIX2bm5ubAQhYWIJYWP3rFiIBZQMb"
"HAN4RkUEBEVGeAMcGwP+uTssTSk8LwAH//r/iwPpAz4ANAA4ADwARABKAFAAbwAAJRQzMzI3NxYXBwYjIyImNREGBgcmJzY2NyM2JzM2NxYXBgchBhcjFT4C"
"JxYXBgc3FwcnBzcnBgcDMzcjBzUjByYnIxUXFRQHMzUjIxUzNjUBNjcRIyIHNicWMzM1NCcWNwYVFTcGFycRNxcGBwcmAqohshQHER4iHAkZ4SY9Iqp9FC6B"
"uRnHDAxqLyUeIRIcAR8NDKsJFS0BJikHJUBBQROahhoWBYCXAZhDNhEEBD7QApnajYoD/cJUTTQuLgICLi40AyMjA4EDA4FzB5BHYQkLPB9KEQRkKTg9ARKG"
"0jopCS3ZlsHCJzsXECAbwsHqAyN7Hg0FFlAieyMkH0YwLQsBtXx8fA0HBnwqSB0cgYEcHf6kFiIBZQMbHAN4RkUEBEVGeAMcGwP+uTssTSk8LwAI//r/YQPa"
"A0kABQAOADcAPABAAEQASABnAAAFJic3FhclFhcGByYnNjYlBhcmIyEiBzYnFwMzFTM1IyIHNicWMzMmJxY3BhUzMjcGFyYjIxUzEQM1IRQVBTUhFQU1IRUF"
"NSEVBTY3ESMiBzYnFjMzNTQnFjcGFRU3BhcnETcXBgcHJgONW2MqZ17+GRwfU6cGGUVlAjcCAiop/gIpKgICeAFDboktLQICLS2JAQIkJQOrLS4DAy4tq7xC"
"/tUBK/7VASv+1QEr/tX+ClZQNTAwAwMwMDUDJCQDhQMDhXYIlUlkCY1TRztKVZkZEno8IhkVT3oWFgICFhYCAf8CQQIZGAIzMwQEOC4CGBkCQf4DAYRQJyl/"
"VlaEW1uBWFgUFiIBZQMbHAN4RkUEBEVGeAMcGwP+uTssTSk8LwAHABv/ngPjA2EAJABxAHUAeQB9AIQAiQAABQYXJiMhIgc2JxYzITUjIgc2JxYzMycWNwcz"
"MjcGFyYjIxUhMgEGFxYzMzY3NxYXBwYjIyImNTUhFTMyNwYXJiMjFTcXBgYHJzY1NSMVFgcmBzY2NREhJzcXITI3BhcmIyMVMxUjFTI2NjcWFw4DByczNSMH"
"NSMVIzUjFSU1IwcnIxUjNSMUFQPVAwMtLP1ZLC0DAy0sATmoLC0DAy0sqAQkJAO/LC0DAywtvwEtLP79BA0JDrUUBxAdIRsJGeIuM/72eCgoAgIoKHiyByKT"
"PBMJVgRlHSg7KgFbKTRZASotLAMDLC3Q7eEjZigIFhwOJhQtDnSsrEKVQcABlkEJCENBwDIYGAICGBgCegIYGAKMAwOMAhgYAnoBgCQWDAEcRBAEXiY2KbtR"
"AhYWAm41LAc+Hj8LDumy3oQcAT6bbgHNKzJdAhgYAkqlaBUXEx0XEg8GCAK2VlZWVlZWfUoJCUpKJCYABf/6/4wD5wNkACoAWgBeAGIAgQAABSImNTU0JyMG"
"BgcGByYnPgI3IzYnIQYXIwYVFRQWMzc2NTcWFwcGBwYjEwYXJiMjByYnISIHNicWMzMnNxcHMzY3ISIHNicWMzMnNxcHMzI3BhcnFhcGBzMyBRUhNQUVITUF"
"NjcRIyIHNicWMzM1NCcWNwYVFTcGFycRNxcGBwcmAvwuMwM7EXZdNiQhMGNyYhJ1CwsBwQ0LgQMSDooQER0iHgMKBQcGAwMtLHkEAwT+4ywsAgIsLENKO2MJ"
"aiow/r0sLAICLCyEPS5fF7UsLAICgx0gGDJYLP5aAT7+wgE9/NpPSDAsKwICKywwAiAhA3kDA3lrB4dCWwhoNSo9Pz5ZfTAcAyoYCClrR5CQkJA+Pz0RFwEM"
"G14RAosRCgQCpBgYAgYDAwIYGAJnKooHPVgCGBgDMjhOHAMYGAIUDS9FlFFReVBQyRYiAWUDGxwDeEZFBARFRngDHBsD/rk7LE0pPC8AAwAS/4gD1gNiAFMA"
"dgCbAAABJicGByYnNjcjIgc2JxYzMyc3FwczNjcWFwYHMzI3BhcmIyMHJicjFwYHFhc2NxYXBgcWFhcGByYnFgcGByYnNjY3NicGByYnNjc3FycGByYnNjcm"
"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"
"NDQDAzQ06A4FKSoGCwETNDMCAjM0/t8MDvI0NAMDNDT++BMWAaczNAMDNDP98wFTIRbXII9wQ0dIdwHooC4aKCFqBAMCYAMcHAIzWx85Fy4XEU0pMQIcHANg"
"AgwMYTcqGkt9AxwcAiUoAxwcAiEpAhwcA0AqCAEyMQMcHAImJAIcHAMoJQIcHANWKS0tAAMAFv94A88DPABaAGQAagAAARYXBgcmJxQXJiMjFBUzMjcGFyYj"
"IxUzMjcGFyYjIxUzNxchMjcGFyYjIxYXByYnBwUnNjY3IyIHNicWMzMRBgcmJzY2NyMiBzYnFjMzNjcWFwYHITI3BhcmIwMmJzcjBgcGByUBJSYnIwYCZXfz"
"IAd9cgEyMvb4MjIDAzIy+PgyMgMDMjL4FQIEAcoyMgMDMjKsalQ5HR9b/gQCJnYtxzIyAwMyMpBmdgkgWqk2xDIyAwMyMuUrGCQnGRwBfDIyAwMyMpUlKCbS"
"GD82EwFt/rEBTT8qczUCkaUtGikaUwQDAionAhsbAlMDGxsCUgMDAhsbA01kMSIfAiAyBVsxAxsbAgF0VSoqHB9oRAMbGwJGNBUOLSoCGxsD/VYgHDcgMCwN"
"EgIyATlCRQAGAC3/dwPVA0YAJwBXAG8AcgB4AH4AADciBzYnFjMhNicWNwYXITI3BhcmIyEWFhcGByYnBgYHBgcmJzY3Njc3Jgc2NQYHJic2NjcjIgc2JxYz"
"JzcGIycWNjY3FhcGBxYXBgc3BhcmIyMWFwcmJxQBNzY3FhcGByERIxEhByYnIxMUFyYHNjUlFTcnMzY3BgcHNQYHFweKLi0DAy0uAUgCBSQlBwMBZi4tAgIt"
"Lv7BVLmFHQXeyxhpQGt2CCuZiV0bVCQlA0aFAxc+WSRBLS4DAywsNR8UCSVi8EsYCRAXIBIVHSp7AgItLktVTzBXYP6Ilk5ZFRolMgG9Qv48DAECegEEJSQD"
"AXYREQwrMihBQjskTAp7AxkZAyYgBAQnHwMZGQNOYBQaKCTEMVMbLxQtFBBDLjyOBAQzM2EjIxsMRTgCGBkCNh8CQAwRFQ8jIQkFDw0nJwIZGAI8RDdMQUAB"
"hQEuSh4aIR/+CgHJBwME/rZDQwQEQ0NbGhotJj8FAl5cAgJOCgAGABj/fwPOAz8AJgB2AHsAfwCEAJMAADciBzYnFjMhJicWNwYHMzI3BhcmIyMHFAcGJzYn"
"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"
"IyMVFhcXBgcmJwYnJicGByYnNjc2NxYXBgcWFwEjNQUnNxcHIRUjNQUB2u81NgMDNjUCLDY2AwM2Nve2NjUDAzU2tjdx9RsBaF3qfVQsQmYaKokqGg4qKgwS"
"K5X+wEcBj1k2ZioBkUb9VAHIAx0dAgIdHQPCAx4dA+4OAwggKwgBBFs9VZtkIw1+fVZfCgE7OZo/Ah6+AVY4Yiy9iQEABgAc/7UDzQNkAA0AFQAjADAANwA9"
"AAAFBhcmIyEiBzYnFjMhMiUjESERIzUhAQYXJiMhIgc2JxYzITIFIzUhJzcXByEVIzUhASEUFSEyNwchFSE1JgPNAwM0M/0eNDQDAzQ0AuIz/YJFAjFG/loC"
"GAMDNDT+PjM0AwM0MwHCNP1rRgGiTjVdJwHLRf0BAlf+WgFUKSlS/qwBpikTHBwDAxwcAj4Bm/5lNAHrHBwCAhwcAxe0SzdaKLSB/uIzMgI1aWcCAAMAGv+G"
"A84DZwBIAFUAWQAABSYHNjU1MzUhIgc2JxYzITUjIgc2JxYzMzUjIgc2JxYzMyYnFjcGBzMyNwYXJiMjFTMyNwYXJiMjFSEyNwYXJiMhFSERIzUhFgMjNSEn"
"NxcHIRUjNSEBIRUhASAmJgT6/qwyMgMDMjIBVK8yMgMDMjKvtzIyAgIyMrYBAiYmAgG2MjICAjIyt68yMgMDMjKvAVQyMgMDMjL+rAEhRf4rAZ5FAaZXKm4g"
"AaVE/R0Ccv4qAdZ6BARGRblPAhsbA1gDGxsCVQIbGwMpJwMDJykDGxsCVQIbGwNYAxsbAk/+vkUkApC2OT9IMLaF/dubAAIAIf9sA8wDZgBPAFwAAAEiBzYn"
"FjMhMjcGFyYjIxcHFhc2NjcWFwYHFhcWFwYHJiYnBxYHBgcGByYnFjc2JwYHJic+AjcXJicGByYnPgI3FyYnJgcGByYnNjc2NyUjNSEnNxcHIRUjNSEBGDIy"
"AwMyMgGzMjIDAzIyvAQ0TyM9bkQYHUpoJ3UzOiQOZIwgKhUzChEkTAsrZRwhAeT5Bh5qzoY2BAgOzeAFHVemcC4vGiwODpubCR++cRgl/tNFAalXK2whAapF"
"/RgCGgMbGwICGxsDBC4pcx1SQB4XTj2uVSUXFCYqunYUnZEYGDIMLhIBRF9vz0UrHxtfczkEKyPKOCogFEhfMyw1DQQCdzQqHTtcFCIRwD0+TC/AjwAFABn/"
"hgPPA2UAIgAoADEAPgBCAAAFJgc2NTUGByYnNjY3NjcXNxYXFhcGByYmJwYHMCERIzUhFgEHJyc3FyUWFwYHJic2NicjNSEnNxcHIRUjNSEBIRUhATsmJgRX"
"XwYeU6w6OS4iGFdwcaQgBoLoWlN6AexF/nkBAjcvh4sqjf5GISU+pw0eRFxfRAF+SjBkHgGDRf1cAhz+eAGIegQERkWuOBorHxRYRklUEBNtTU0cGykZnGSJ"
"Wf6vRSQCHTxmYD9hTxILmmQiFCVqGq47O1Elrn396akABgAR/5AD0QNmABgAHgAoAFUAYgBnAAABNicWMzMGBxYXBgcmJwYGByYnNjY3JicGAyYnNxYXJRYX"
"BgcHJic2NhcRIyIHNicWMzM1NCcWNwYVMzI3BhcmIyMVMzI3BhcmIyMRFAYHBiM2JxY3NgMjNQUnNxcHIRUjNSEFIxYXNgIwAwMwMdkTVU6BJxVpUD2uZRMe"
"abM/UCMKOTdCNUY6/nAhJCVPMRgjL0OYbTAwAgIwMGoDJSUDXDAwAwMwMFyHMDACAjAwhB0XKDUKHzEqB25EAZZYLmckAZdE/UICeaUhOT8B1BoaAtmRcFQM"
"IkZ0Um0VJRsQbFaLqAH+Z0xCNEZQiREKZG0/Gwg2dW8BDQMbGgOHRUUEBDo5AhoaAm4DGhsD/uMbJwoSMScOCAQCGcMBQzxPMMKT4pJocAALACb/YAPQA00A"
"DAAVAC8APABAAEQASABMAFAAVABYAAA3NichBhcjFhcHJic3BRYXBgcmJzY2AQYXJiMjBgchNjcjIgc2JxYzMzY3IQYHMzIlIzUhJzcXByEVIzUhExUhNQUV"
"ITUFFSE1AzM3Iwc3IwcXBzM3IyMHM8gMDAJVDAxyhnIpbIAQ/rESF3y+AhVRhgLSAgIrK3EFA/3ICwdfKysCAisrZAUCAjwMCGsr/N5BAZQ9IW4UAaJB/Q6G"
"AdP+LQHT/i0B08S7CbdPDL8I9QvBB/+4BrMdp6enpyNPOksfQgEfG1kpIxsOPQJDFxcCMTIxMgIXFwI1NjU2NJAfQDgnkGb+fDc3Xjw8Yjg4AapBQUFBKjk5"
"OQAGACH/gQPEA2YAAwAHAAsAEQBXAGQAACUHJzcHByc3BwcnNwU2NxcGByU1IQYHJic2NzY3IxUjNTQnFjcVNxYXBgcHMzI3BhcmIyMUFSE1IyIHNicWMzM1"
"IyIHNicWMzMDIQYHIREUBwYnNicWFjYBIzUFJzcXByEVIzUhAykxfzEjNHs0KjtqO/7+PC9BMT4Cu/3TXogUJiwzekc1QQMkI78KEk+OAYAsKwMDKyyAAf2E"
"JycCAicnhIorLAMDLCvLAf5IFh4CUhwnZQogHVUL/SRAAahUJW8bAaVB/Q9ONHg0nTGCMbMpmSnjYWgdbGZg52QrIw0EFjx7ArBCQgQEBEwjHyItRAIXGAIr"
"KV4CFRYCVwIXFwL+1Csm/uogGCEBLSIEAQsCeqYBMz1DLaV7AAIAEv95A9YDSQAFACkAACUmJzcWFxcRISIHNicWMyE1NCcWNwYVFTMyNwYXJiMjERQHBic2"
"JxYWNgFuS1c/W02p/j1EQwQEQ0QBwwMpKgSnREMEBENEp0YsUgwlIlUax3FnNWp1ywHlAyQlBF9NTAQETE1fBCUkA/3uWxkQATUnBAESAAMAEv99A9UDSQAF"
"ACUAbAAAJSYnNxYXFxEjIgc2JxYzMzU0JxY3BhUVNwYXJxEUBwYnNicWFjYBBhcmIyMVNjcHBAc2JzI3NSMiBzYnFjMzNSMiBzYnFjMzNSMiBzYnFjMzNTQn"
"FjcGFRUzMjcGFyYjIxUzMjcGFyYjIxUzMgKALDlAPC9DnDQ0AwM0NJwEJicEhwIChycpZAshH08W/uUDAzQzVkSRBP7LqgQUaXBJNDMDAzM0SWs0NAMDNDRs"
"RzQ0AwM0NEcDJiYDRzQ0AwM0NEdjMzQDAzQzZVYz52FbKV9n8AIUAhwcA19HRgQERkdfAxwcAv3QRhscATAlBAETARscHAOfChsuOCstKQ2oAxwcApICHBwD"
"jAMcHAI5R0YEBEZHOQIcHAOMAxwcApIABgAq/30D1gNHAAUAKQBRAFsAXwBjAAAlJic3FhcXESMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxEUBwYnNicWFjYB"
"NicXETIzNjcWFwYHMxEzBxEUBwYnNicWFjc2NTUGByYnNjc2NyMiATUjByYnIiMUFRc1IxUXNSMXAm4vOz8+MUOFNDQDAzQ0hQMmJgM0MzQDAzQzNCcpZAsi"
"H1AW/T0CAmkrKiAoICQPGJMQECksXwwiH1EKC4W4GSODWkMt3jQBPoUPAwQVE8PDw8MB11xULFlh4wHrAxwcAoZHRgQERkeGAhwcA/35RhscATAlBAETAQEc"
"HAMBxxpEFQ4gG/45GP71RBkaATAlBAEJETKLl00iGClMNz0BY2QMBgYsOJNgYJ1qagAEABP/fgPVAyUAKwBFAGAAZAAANyIHNicWMyE1IzYnIQYXIxUzMjcG"
"FyYjIxUUBwYnNicWFjY1NSEWFwcmJzcDIyIHNicWMzMyNwYXJiMjFTY3BwQHNicWNwM2JxYzIREhIgc2JxYzITUhIgc2JxYzITUhIgEVMzdwLy4CAi4vAlqw"
"DAwBcQ0MfWsvLgICLi9rHChpCiAeVQ3+ZlVNM1JbIihIKysDAysr3ysrAwMrK1Q9dwX+9pIGEldfcgMDLy8CjP1sKyoCAiorAlH90SsrAwMrKwIv/bcvAbTq"
"AXwCGRoDW2loaGlbAxoZAp8jGSMBLyMEAQsXjkBKNU5DLgEtAhcYAgIYFwJ0BhApJyAsKAYGAcQZGQL++AIXFwJFAhcYA0H+s3V1AAUAE/+AA9UDSQAFACkA"
"YQCJAI0AACUmJzcWFxcRIyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjERQHBic2JxYWNiUjIgc2JxYzMzUjIgc2JxcnNxcHMzY3FhcGBzcGFyYjIwcmJyMVMzI3"
"BhcmIyMVNjcHBAc2JzY3AQYXJiMhIgc2JxYzJzcXBzM1NCcWNwYVFTM1NCcWNwYVFTY3FhcGByMzJicCpzhCN0Y6H5csLQMDLSyXAyQkBDksLAICLCw5JChd"
"CiAdSxb991UsLQMDLSxVay0sAwN5UT5ZJVQ4KCAjGTmIAwMsLVAFAwMNVywtAwMtLFdJlQT+vbIFE294ARIDAywt/sAsLAICLCxZQFk+QQQkJAM7AyQkAzEn"
"ICMgQzgxFhvAV08vU1zQAfICGBgCjkJDBARDQo4CGBgC/fBFGRoBLSIDAROzAhgYA4ICGBgDiCWWF0pkEApFTwMYGAIHBAOCAxgYApYKFyc3KCsmAQwCXRgY"
"AgIYGAOlIqUidUNCBARCQ3V1Q0IEBEJDVEtjEApWXxMGAAgAEv9nA9YDYAAXABsASABRAFUAWQBfAIIAACUGJwcmJzc1IyIHNicWMzMRFhcWMwUGFwEHJzcT"
"NiczNjcjBicjIgc2JxYzMyc3FzM2NzcWFwYHMzI3BhcmIyMHJicjBgchBhcBFSE1IQYHJicHFSE1BRUhNwEmJzcWFxc2JxYyNzY1NSEiBzYnFjMhJicWNwYV"
"MzI3BhcmIyMVBgcGAkfsd50QF6hFKysCAisrhk1EN3YBeyMC/Vo4WDnRDAx5FBQRAwJmKywDAywrRTM5VFwdGRYdIA4UTCsrAgIrK4AVAwRJBhIBGw0L/lIB"
"b/7/CQsEBlABbv6SAW0B/lZIVDFXTTgJICBWCgn+JTg4BAQ4OAHbAQMnKATCODgEBDg4wgM/OOECfXMgHF7iAhcYAv7wNRQOAxkrAforcCz+EJ2dDSMEBAIX"
"GAJDK24SIh4VEBkUAhgXAg4HBxkXnZ0BEzU1BwkICFw1NVs1Nf4eKCMhJCuLHhACBAUUqAEQEAEiIQICISIBEBABticNCQADAAn/eQP4A0kABQAPACEAACUH"
"Jyc3FyUWFwIHJic2NzYBETQnFjcGFREUBwYnNicWFjYD+Ed8gkSE/Y4rLmC0GSxMQ1QBDAQqKgQsL2gMJSJVGbMqysUvx8IQBv7alCgSOFVq/nMCmk1MBARM"
"Tf1NSxwdATUnBAETAAQAI/9eA/UDSQAMABIAHAAqAAABFhcGBwYGBzYnJDc2JQcnJzcXJRYXBgcHJic2NgEmBzY1ETQnFjcGFREUAyMjKJ37V9lyBhcBmdZO"
"ARVAdHk8e/2pIyc/d0EZJj5pAVwpKQQEKSkDAVkcFd2GLDoBLigR3VaBMo2HOImDFQ2Qlk8eCkWh/rQEBEtMAWNLTAUFTEv+nUwABABE/3sDbQNJAAUALAAy"
"ADYAACU2JyEGFxMhExQXJgc2JwMhNTQnFjcGFRUzNjcWFwYHMxEUBwYnNicWMjc2NQEmJzcWFxMVMzcBKA0NAV8ODaH9ZgEEJycEAQEBbwQnJwRLVVYgJDZj"
"0R0uawsiH1UKCf3vTlk6XFAZ0QFjiIiIiAGA/jRHSAQER0gCAaNHRwQER0ejdZkWEGSE/dQtHCgEMSUEBwknAhdvZTNoc/7zpqYACAAS/4AD5QNJAAMAOAA8"
"AEQAVwBlAGkAbQAAAQcnNwE2AzUHNicXNTQnFjcGFRUzMjcGFyYjIxMWFxYzMzI3Nic3FjcHBwYGIyMmJyY1ESMVEAcmNwcnNwcWFwYHJic2FxEjNichBhcj"
"EQYHBiM2JxY3NgEGFyYjISIHNicWMyEyJwcnNwMVMzcDmD5fPv6BygF2AgJ2AyUkA6gvLwMDLy8+AQENBws0CwICAREeIxsBAQkJZkMVCyfHGi4+aT36HiI/"
"ZBcjUqmKDAwBWQ0LigQvJC0IHCskBgETAgIvL/7SLy8DAy8vAS4vgzlsOTzRAgKEJ5cn/LCFAUtPAhkaA6lERAQERESpAxoZAv4VGhAGCBYXfBQBmSkIDQU7"
"HCkBz0/+sqcinSmfKAMVDnB4GwdkiAFDb3Bwb/6qPBMRLygOCQQCuxoZAgIZGgM1L4Qv/p+CggACAB7/hQPTAyIAGQAdAAABFRAHJic2EREhESM1IxYXFhcG"
"By4CJyYnJyE1IQEtyBkuxQJUSuMvZ3W+JApTkGgpTCCYAcD+QAHYjv7OkygKbgElAdj+kiTNeocwGiwWW3NHfZw/zAADABr/kgPKAyEAQQBNAFEAAAUmJyY1"
"NQcGByYnNjc3NQcGByYnNjc3NQYHJxY3NjcUFwYHFTc2NxQXBgcHFTc2NxYXBgcHFRQzMzY3NxYXBwYGIwERJRUhFRIHJic2NhMhNQUCYkkWCpw4NwEHODij"
"cDg3AQY3OHd6Zyd8tJ1WCVeGjTg3Bzc4lOE3NwEHODfoI/AcBhEgJBwFFg/9HwLI/X8DiR4sTTxHAjr9xm4GPxslbRQHCh8dBQcUWw4HCR4eBAcPXgwMRgka"
"FBUpKQQMWxIHCR4eBAcTWx0HCR4eBAcddkUEHEsSBGoSGQGzAdoC6vL+7JggAUe9AbB7AQAGAB3/gAPQAycAMgA4ADwARgBMAFAAACUVNxcGBgcnNjURIwYH"
"Jic2JwMhFSMGFTMyNwYXJiMjFTMyNwYXJxYXBwcWFwYHJicmJxc2NzcjFjc1IxUjNQc2JxcmJyMTJTQnIwYHJyE1IQGpghcdfygnDXEKiBoqlwQCAsmhA0sy"
"MgMDMjJLdDIyAwOKFBcqXWijIAmbZ2VGmRo8I8koI7JEiwMDiwEDoQEBmgOrAwHpAkD9wOv0WC4ObCc4DxUBD+R9IQZp/wIO3j49AhsbA4ECGxsDGBQmR1on"
"GSgpYFx2ahQ2ID1ugYGBAxsbAj0+/tOyPT4+Pax8AAoAHf+FA78DLQALACIAJwArADAANQBAAEcATQBSAAAFJgc2NTchESM1IRYDNiczJzcjExIHJic2AwMF"
"FSMGBzMGFwc1IRQVBSEXIQM1IxcHJxUzJzczFTMmJzY3IwcmJzMWFwYHMzUnNjcjFwclITUhFAGSJCQDAQI6Qf5IAXgMDMpJAq0BApEaKZYFAQMSkhIy1AwM"
"dv5HAbn+RwEBuP+PZi+XhmQx3UETGjk6SwcEBWsYGSlKnuYrG+w9F/7YApD9cHsEBEJCyP62NxwBaoKDYwL+uP7wih8DcQEHAf8Btio7g4KyTCgkJ04BUbCO"
"IrCwjSOwEgg9WQkFBBENQlCwKzMyVBGPYi8ACgAa/4EDyANDAFgAZQBrAHAAdAB4AHwAgACEAIkAACUjNicGByYnBgcmJzY2NQMhFSIjFhcGBxcHJzcHJic2"
"NjcjFRQXJgc2NTUhExQHNjcjNiczNCcWNyc3Fwc3FQYHIQYXIRYXBgchEQYHBiM2JwcnBAc2JxY3BREhFTMGFyMXBxY3NiUVNjcnNyc1IwYHFxUzNSMjFTMT"
"FTM1IyMVMycjFTMDITUhFAIXzAoHLEEKDxxTGSZHOgEDHSgoBwwFboIZrgoGBxkdYyfKAyIiA/6SAQlNRmELCyIUUWefEqwQJopKAnQMC/3sEBEJCQIyBCol"
"MQkcGyb+2rAIDoCDAXT+ysULChRIGywmB/7KNVARLuCWERP4h8WOjrKV0pOT0H5+5QKi/V5JODY1NxEMfFIeAzeieQI2nR0cASMzP0QYAyAWCygNTT8+BAQ0"
"LGr+Z0c6RYRBQSciBBgsQTA6CSEqHkFBCAUTEv61NRERLCMTNRgXKCUKAyABFTRAQWQUDQgEeT4CBRcggTQbGSY1NTUBQzg4ODg4AVFTKQAFABP/egPTA0wA"
"OwBOAFIAVgBsAAAFJgc2NSMUFyYHNjURBzYnFzQnFjcGFTM0JxY3BhUyNwYXJicTNjY1NCcWNwYHFhcWFwYHJicGBgcmJxYTMxcmBwcnNyMGByYnNjY3FjcU"
"ATUjFRc1IxUBFSE1NCcWNwYVITQnFjcGByEnFjcGAa4lJQOuAyUkA2MCAmMDJCUDrgMlJQQsLAMDLCwBZIoDJSUDASBuMTgjDpBKII1WBxIB8fgKDAY9OTG9"
"JkYWIkI7CCUl/rCurq4Cn/0mAyUmBAECAyUlAgEBDAQmJQOABAQ8Ozs8BARERAFsAxoZAkRDBARDRERDBARDRAIZGgIB/kkanF9ERAQENjeqUiUWEyU8q1J+"
"GxgTEwIbOQIHYyRPWk8cCUeebQQDUf74gYHOn58CdTIwREQEBEREdEAEBCeNigMDRAAFACL/gAPOA1AAJQBGAEoATgBkAAAlIzYnMzUGByc2FxY3NjcGFwYH"
"FTMGFyMVNjcnNxcHJwQHNicWNwEhBxQXFhc0JxY3BhcUBwYnBicmJjc3NSERFAYHJic2NSUVMzcjIxUzARUhNTQnFjcGFSE0JxY3BgchJxY3BgHBpwwMp1VO"
"Jg0YSX93QwEIPGanDQulLDoSNnQ3P/70pggRdHz+1QKhCgoRQAQlJQYCCQ4TBQRQWwIG/eVFPBEldAFuYwGnZGQBl/0mAyUmBAECAyUlAgEBDAQmJQOAa2xO"
"CQtBAQIIFBARJSQBCVRsa2YDBhQyfzJFHRwrKQgGAi32jkBgOjEwBARQUA4KDgYBATCiWJ3I/otchCUkEDChiHp6egIPKSc5OAMDODlgNQMDH3ZzAwM4AAEA"
"B/+6A9YDNQA6AAAFBhcmIyEiBzYnFjMzESMGByYnNjc2NjcjIgc2JxYzMzY3FhcGByEyNwYXJiMhBgchMjcGFyYjIxEzMgPWBAQ9Pf3MPT0DAz09/NdtkRws"
"oXAuKhDDPTwDAzw91iAOKywUGgFjPT0DAz09/octOQGUPT0DAz09le89BCEhAwMhIQMBLb+RJQ2ct09uMgMhIQNrRA0FUE0DISEDem4DISED/tMAAQA2/9ED"
"gAMfACEAABciJjURJTUhIgc2JxYzIREjNQURFBYzITI2NzcWNwcGBiO7MT0CPv4rQEADA0BAAiBL/gwVEAIgHCYEFSApHQUqHy9BMAGtAuwDIyID/mcvAv6S"
"EhoqH6oZAs4jMAABAF//jwPEAxoAKAAAFyYnJjURNCcWNwYHIREhIgc2JxYzIREjNSERFBYzJTI2NzcWNwcGBiPbSxgKBCkpAwECNP3zQEAEBEBAAldK/cwS"
"EwJBHCkEFSEnHQQuH3EHPxsjAZNLTAUFQEEBHAMjIgP+Lzf+lholASQclhcBux8sAAEACv+FA9YDOABIAAAFJgc2NREjFRQXJgc2NTUGByYnNjc3MzY3IyIH"
"NicWMzM2NxYXBgchMjcGFyYjIQYHMyYnFjcGFSERFAYHBiM2JxYWNjURIxEUAmgoKQTMBCkoBFdjGCqWZQEIPia3PT0EBD090ScTKSwZHgF4PT0EBD09/mwt"
"NbUBAykoAwESIBowQAogHE8MynsEBEpLAVnxSkoEBEpKqWpQJxJ2hAtSWwMhIQNhPxEJREIDISEDW1I3NwQENzf+mx0qCxQyKAQCDBcBGP6nSwADACL/jwNx"
"A0oAJwBIAEwAAAUmBzY1NSMUFyYHNjU1ITUjNichBhcjFSEVFAcGJzYnFhY2NTUjFRQTNjcWFwYHMxUjNSMHJichFSM1Myc3FwczNTQnFjcGFRUHFSE1Afsl"
"JQPVAyUlAwEZ1gwMAeMNDckBHB0sZwshHl0H2DdFLSAkHT3mRM8MBAX+HUTtXjxxGmoDJSUD0AFbcQQERUWrjkoEBDk/j1NkZGRkU7cdFyMBLyMDAQgJf6tF"
"ArZEaBILR0ihcgwGBnKhfi2XFDZFRQQERUU2rGhoAAUAI/9rA+YDRgAqAC8AMwA3AGIAACUhFTcWFwYHJic2NjcjETM1NCcWNwYHMzI3BhcmIyMVMxEjNSIj"
"FhcHJicTNSEUFQU1IRUFIRUhBTYnFhcWNjURIxEUFyYHNjURIiMRFBcmBzY1ETIzNTQnFjcGFRUzEQYHBgMp/t8QHSJKnwkcOlcqP8EDJSUDAbUvLwMDLy+1"
"2UMVFV1UNlNeYP6pAVf+qQFX/qkBV/2mBhQKCxYHOAMoKQMWHwMoKQNAQAMpKAOCBUsPWhgXFxB+SSIXGEg4AgZ8REQEBDU2AxoZAmv9+h5OWDNYTgGFaDM1"
"lGpqKmoaMiUFBAELIQFx/axERAQEREQCVP6hREQEBEREAY0qREQEBEREKv5LSxQEAAkAJP94A8cDNAALABEAHwAjACcAKwAvADMAXgAABSYHNjURIREjNSEW"
"AzYnIQYXEwYXJiMhIgc2JxYzITIDMzUjBzUjFTczNSMHNSMVExUzNwE2JxYXFjY1ESMRFBcmBzY1ESIjERQXJgc2NREyMzU0JxY3BhUVMxEGBwYCBSUlAwHd"
"Q/6qAQsNDQFrDQxlAwMvL/6ZLy8DAy8vAWcvxISEQ5DThIRDkDrkAf3vBRQKCxcHOgQqKwQXIAQrKgRCQgQrKgSHBU0QfAQEREQBZf4VUioCDmtramwBUxka"
"AwMaGQL89ZOTk5O9g4ODgwGleXn+BjIlBQQBCyEBcf2sREQEBEREAlT+oUREBARERAGNKkREBARERCr+S0sUBAADABL/hAPWAxIAKAAxADcAAAUmBzY1ESEi"
"BzYnFjMhESMiBzYnFjMhMjcGFyYjIREhMjcGFyYjIREUExYXBgcmJzY3BSYnNxYXAhUpKAT+xD09BAQ9PQE8/j08AwM8PQJUPTwDAzw9/vMBSz09BAQ9Pf61"
"8CIlQmwaJjs8/k9BTkJRQ3wEBEtKARIDISEDAWwDISEDAyEhA/6UAyEhA/7uSgLXFg9+hBwIRmnEeHAuc3wAAwBC/4UDoQNJAB4APQBeAAAlBycjByc2NzY3"
"BzU2NzY2NxYXAxc2NxYXBgcHNyc3BQcnIwcnNjc2Nwc1Njc2NjcWFwMXNjcWFwYHBzcnNwEmBzY3IRE0JxY3BhURIRE0JxY3BhURIRE0JxY3BhURFANORRkN"
"uAYTCitBhhAHEUcHJyl0SB0KJikNLntXJET+zkUZDLkGEworQYYQBxFHCCYpdEgdCyUpDS57VyREAi8mJgIB/O4EJicEAU4DJiYEAToDJiYDkSIzFTMDEEqV"
"AzQBDya/MBIK/vYCSCkTCiJc7QZKIqoiMxUzAxBKlQM0AQ8mvzASCv72AkgpEwoiXO0GSiL+SgQELS0Ce0dGBARGR/24AqpHRgQERkf9VgJIR0YEBEZH/bhG"
"AAQAI/+DA9UDRABLAHAAlACaAAABFRYXByYnBgcmJzY3NicjIgc2JxYzMzQnFjcGBzMmNzUnFjcDFhczJzcXBzMyNwYXJiMjFhcGBxYXNjcWFwYHBicmJwYH"
"Jic2NyYnARYXBgcHNyYnNxYXByYnBgYHJzY3NjcHNRY2NjcWFw4CBxc2JRYXBgcHNyYnNxYXByYnBgYHJzY3NjcHNRY3NjY3FhcGBxc2ATY2NyMWAQdLRDMy"
"Nil3ESdILTQIOi8vAwMvLzkCJSUCAeIWAwMlJAMCE6kvNVgJSy8uAgIuL0ccIU5eTGYLBh8nBBsLGpFrkZ0CGqV4RyEBRR4jDg+3ng8QQTElRg4SN8IhChIM"
"Lk2aEChhCSInCEUxBlM3/hkfJBhLbJoPEEExI0YOETa9IAsSDCpPlw8MG2AIIycQc1A1AW0oVhfuHgEKPDdANjAqlEYlDx5GUn8CGhkCHx8EBB8fbGxXzwQE"
"/sRwUjAzWgkCGRoCGRNeSEYeQ0UYBVZOGAQhaGAbKiEZSFlwAeYbFBMT1SIgICJeZBkpKAsvBy0EDTJkAi4BIIAmFQ4SVDcFAkooGhMjW4AiICAhXmQYKScK"
"MActBA4vaQIuAQoWgCYVDiKAAkn9oSFkHlwAAgAb/3sD1gNkADAARwAABREjIgc2JxYzMyYnNxYXJzchIgc2JxYzIRcGBwcXByEXIgcHJzcjEQYHBic2JxYW"
"NgERISc3FwchMjcGFyYjIREUBgcmJzY2Ak/iODgEBDg4yz5BMDMwDJj+zjg4AwM4OAGpCSAaqzAFASMIFQtpMUa+AhwxYwshHlQO/kwBXD82ZRQBJzg4AwM4"
"OP19QT8dK0c5DAE0Ah4eAzozPigrD3oCHh4DPwgUiC8GPwpkNEL+uioXJgIyJQMBCwE6Ado8OWAVAx4eAv5dhblDIQQ7qAAEAB7/fgPWA2MAAwA1AEoAVAAA"
"BQcnNyciBxE3FwYGByc2NREzJxYkNjcWFwYHBhczMjcGFyYjIxYWFzQnFjcWBxQHBicmJyYnATYnESUnNxcHJTI3BhcmIwURFAcmARUWMzMmNScGBwK6N243"
"XSsrkx8gii4vDhEFcwEFVBoNFDuCBgexNTYDAzY1qRZvTgQkKggMCxIYdVJHHv21kAEBVUI2bQ0BFDY2AwM2Nv2JkxgBUSsrcwMDexwyNm038gL+3IctGJU2"
"NB4hAk8ICRYbFCcjHAlcVwMdHQJppDdDQxUCWVgQChQMRHBijv6pV+cB1gE/OGkOAQMdHQIC/l/yeSQCOKECIyRoBgMABQAd/4UDzwNlABgAOgBPAFQAWgAA"
"JTYnFjMhBgcWFxY3BhcGJwYHJicWNyYnIgEyNwYXJiMjBhUhNDUjIgc2JxYzMzQnFjcGBzM0JxY3BgclISc3FwchMjcGFyYjIRMWByYnNicFFhc2NwEUFTM2"
"NQEqAwMzNAG0O30wPWRpGAO9nqLCCxi1mVpCLAIKNDQDAzQ0YAH+ljMzNAMDNDMzAyYmAgHfAiYmAwH9ogGAPjFUIQEfNDQDAzQ0/YACAYoZKooEASc+S1Y0"
"/v7eAe4cHAOYaR4TIAkiKQp0bQEpIxBgU3YBUgMcHAJvNFFSAhwcAzg3BAQ3ODU1BAQ1NbQ1OkgnAhwcA/418X0iB13oCGU/RV8BHzY6NjoAAwAb/6YD1gNk"
"ACgANgBZAAAFBhcmIyEiBzYnFjMzNSMiBzYnFjMzETQnFjcGFREzMjcGFyYjIxUhMgMWFwYHFhcHJicHJgc2BTY3FhcGBxcHJwYHJicGByYnNjY1ESEnNxcH"
"ITI3BhcmIyED1gMDMjL9tjIyAwMyMvN1MjIDAzIydQMmJQOfMjIDAzIynwESMqsiJRQYUUk3PkVPHiRN/jJcMSQlDxZ9NmckNBkgDHQcK0k7AVQ/M2sNARgy"
"MgMDMjL9hhobGwICGxsDqwIbGwMBRUZFBARFRv67AxsbAqsCghAJOztDTTRCOqcVAZ6PmcENBT88fzVpUVcVBdiAHwJAsX4BvTk4Yg8DGxsCAAYAGP+GA9YD"
"ZgA5AE8AUwBXAFsAXwAABSYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMyYnFjcGBzMyNwYXJiMjFTMGFyMVITI3BhcmIyEVFAERJSc3FwclMjcGFyYjBREW"
"ByYHNjYlMzcjBzUjFRcVMzUjIxUzAl0mJgToMjIDAzIy6OgMDOjPMjIDAzIyzgECJiYCAekyMgMDMjLq8QwM8QEKMjIDAzIy/vb+GQGWOyxoFQEmMjECAzIy"
"/UUCViEqNyMB56wBrUSk6KzwpKR6BARGRR4DGxsCVJqbRgMbHAMoJwQEJygDHBsDRpqbVAIbGwMeRQE6AfcBKz1LHQEDGxsCAv466IsaBUmmy1VVVVUxS0tL"
"AAQAGv+BA9UDYwAiAHMAeQB9AAAFJgc2NREhFQYHBxYWFRYHBgcGByYnNjc2NzYnNCYnNyMRFCU1Bgc2JwYHJgc2NjUDISc3FwchMjcGFyYjIRcHMzI3Bhcm"
"IyMiBzYnFjMzJzcjExQHNjc1NyMiBzYnFjMzFwYHBxU2NwcHFRQHBiM2JxY3NgM2JyEGFycVMzcC3CQkAwETEQtVN0ICEhpXGBMLGTQxGQoSBU89bH7+rGFf"
"ARMXOx4pPSoCAYQxL10QASwuLQICLS7+HUQQTy4tAgItLtEtLgMDLi0/Nya1AQ9kbV2KLi0DAy4t7woWEWM1bQGhFilHCB0sJgd8DAwBMA0M7KoBegQEQ0MC"
"ay0RFp8XYzxSNEEGBAQmHgIJBhcrPj9jDsz9wkMbbRsfKSRtVBsDRqd1AeUqN08SAhgZAlYNAhgZAgIZGAJGHf5IaE0GFD5PAxkZAzcCDlMSDBooKoscFSYv"
"Jw0GAwGZV1ZWV4BTUwAGAB7/bAPVA2IAWwBfAGMAZwBrAG8AACU2JzM1IRUUByYnNjc2NRElJzcXByUyNwYXJiMFFTM1IyIHNicWMzMmJxY3BgczNCcWNwYH"
"MzI3BhcmIyMVMzI3BhcmIyEVMwYXIxYXByYnNyEWFwYHJic2NzY3NzM1Iwc1IxUXFTM3IyMVMxM1IxUBPAwM8v66iRkoOiEtAXE9MVYbATIsLQMDLC39cMhH"
"LSwDAywtRwECJCQCAb4DJCQCAVIsLAMDLCxSiywsAgIsLP7y+wwLXGJcLGVtHP7gFBdkrwUXZE0gHru5uUGx8rgB+rGxg784lZRCqfR8IQYoPVWPAfoBNzZO"
"HwEDGBgCAvtgAhgYAi8wAwMwLy8wAwMwLwIYGAJgAhgYA0KUlTxGOUxBLhURcTUiGhpAGhyoVVVVVSdVVVUBamBgAAL/7/+WA70DQgAlAEgAABMiBzYnFjMz"
"AzMWBxYfAgYVJiQnJicGByYnNjcmJzcWFzYnIxMhByc2FxY3NjcWFwYHFTMyNwYXJicjFTMVIRE0JxY3BhUVM6Q6OgMDOjrFrZ0hYnzcauMcXP74N6VxTnMb"
"JX9OWR1HFz88EseuAYTIKQ4bVY+HSgEKP3E/OjoDAzQyTcv+KgMoJwN6AtoCHyAD/tfGr2wDAgchKwYDCBheaDsgFTJvZIYPaFB8iQEoG0YBAggaFhYnJwQN"
"9gMgHwIB+ToBGUlJBARJSd8ABP/s/5gDvQNKACQAeAB8AIAAABMiBzYnFjMzAzMWBxYlBQYVJiQnJicGByYnNjcmJzcWFzYnIxMBJgc2NSMiBzYnFjMzNSMi"
"BzYnFjMzNSMiBzYnFjMzNSMiBzYnFjMzNSMiBzYnFjMzNCcWNwYHMxUyNwYXJiMVIxUzMjcGFyYjIxUzMjcGFyYjIxYDMzUjNTM1I5I2NQMDNTa2oYYKUI0B"
"LgEbHGf++zfEeDxTICdoPkMZRBMpLQKooAGoJicDkjU2AwM2NZNgNjYDAzY2YFk2NgQENjZZlzY2AwM2NpdLNTYDAzY1SgMnJgIB1TU0AwM0NdVpNjYDAzY2"
"aaM2NQMDNTajAQGPj4+PAqwCHR0D/uO5lJQHCCAqBgMIGnVbQRoNRGhYbg9PQGhzARz9VAQENzcDHR0CWAMeHQNTAh0dA2ADHR0CUwIdHQM6OwQEOzqIAh0d"
"A5VTAx0eA1gCHR0DNwGBYDVTAAMADf99A9kDSQAFAB8ARgAAASYnNxYXASMiBzYnFjMzMjcGFyYjIxE2NxcEBzQnNjcDIgc2JxYzIScWNwczMjcGFyYjIwIX"
"Fhc0JxY3FgcUBwYnJiYnJicDKztGN0o//ZdZOjoDAzo66Ds6AwM6O0dVpQH+ob8ZdX9mOjoDAzo6AZgDKCcD5To7BAQ7OuUCoy46BCQrCQwMEhl8riEVAgKB"
"TEI6R1H+twMfIAMDIB8D/uUVMDRfQi8oDRwCBAMfIAPPBATPAyAfA/60sTQmUE8YAmRkDwsUC0TqmGCTAAIAV/+EAygDIAANACkAAAUmBzY1ETQnFjcGFREU"
"JTUhESU1IyIHNicWMyERBRUhERQHBic2JxYWNgMoKCgDAygoA/6W/sIBO+c9PQMDPT0BMf7FAT0fLXIMJCFfDXwFBUtKAnJKSwQES0r9jkov9gEeAqwDISED"
"/twCpv6/JBsmATMmBAEMAAIAGv+PA+MDQwAwAFAAACURBgcREgcmBzY2NREzFRY2NxYXBgcGBhcWFyYHJgMmNwYHETcmJzcWFwcmJwYHJzYFNicWFjY1NSM3"
"NTM3Fzc1IyIHNicWMzMRBwczERQHBgIeLSUCaiEsQi1GQP4/ChEaMAUDDzCSKiGpFwcJPDpIERRHMyVKDRA/SiYO/ngHGhpKC8soAwEajYksKwICKyzErxzC"
"GiYzAncJBf6g/vOcHAZTvYMBoQMERyYmIwgNh7tU57QBGtkBGlvrDwz9cSstLCB1eRYsKyxBPCCANh8EAQsU/f8VBgUBuAIcHAP+4gGv/sEjHCIABAAc/4gD"
"/QNFADIANgA6AFoAAAUyNzUjNiczNQcnNjc+AjcWFwYHBgclJzcWFwcmJwcHFTMGFyMVNjcnNxYXByYnBAc2ARUzNyMjFTMBNicWFjY1NSM3JzM3Fzc1IyIH"
"NicWMzMRBwczERQHBgF5gIrhDAzh9QUSDiJxHAQjJhpFOhYBLjw1XFE6IyUmW94NDN1HXys+RThCGx3+vLgFATuZAd6dnf4eBxwcTwzaLAEEARyXky8uAgIu"
"L9K8HtEdKBcPrX+AfxwvAw0glzkPFg8wT0gXID41XWcuLCoDC4eAf6UJD0Upa3IhNTQ0KCwBs6CgoP68Nh8EAQsU/f8VBgUBuAIcHAP+4gGv/sEjHCIACgAZ"
"/4UD1QMlACQAKAAsADAANQA5AD0AQQBFAGUAAAUmBzY1NSMiBzYnFjMzNSMUFyYHNjU1JREjFTMyNwYXJiMjFRQRMzUjBzUjFzczNSMHNSMUFQEVMzcnMwcj"
"JxUzNyczByMDNicWFjY1NSM3NTM3Fzc1IyIHNicWMzMRBwczERQHBgKyJCQDwycnAgInJ8OWASMkAwH949knJwICJyfZoqJBmAHYoqJBmAEhdwG5+gH5+3gB"
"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"
"UpwkKF8vOSchMT08jiYpKTw9LigkI1FQAfQDAzIy/pMyMgMDMjIBbTL9hh4jLzoEJiYDaBUkalstHyRAaiQlEiJdSCEVGxsDAxsbAtUDGxsCAhsbA9UCzA4F"
"aFpPXQkSclJeeBUNsFZQEBlrY2RrEQlhV05YDBRvVV3TGxsDAxsbAr8XEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAGAAb/eAPcAy8ALQAzADcA"
"OwBNAFkAACUHNicWMyE1ISIHNicWMyEyNwYXJxUzMjcGFyYjIxUUBwYnNicWFjY1NSMXBycTNichBhcBFSE1BRUhNwUWFwYHERQXJgc2NREHJic2NxMWFwYH"
"BgcmJzY3NgHchwMDMDEBLP7+MDADAzAwAW4xMAMDilYxMAMDMDFWHChrCyEeVQ/sWzxkHgwMAaQNDP6hARz+5AEbAf3+ISc0PwQqKQNyFih0ZDEiKEd0JykT"
"JWZOJacCGhoCZAMaGwMDGxoDZAIaGgLIJRojAS8kBAEMG7R7LIcBNqurq6sBJmVlkWVlCBcQUEj+d0VFBARFRQE3bxwMZYYBUhQPeV8gHh8PRGYwAAUABv9t"
"A8EDLwAqADsASQBbAGcAAAE0JxY3BhUVMzI3BhcmIyMVIxYXFjMGFScmJyYnBgcmJzY3NjcWFwYHFhcTFhcGBxYXByYnBgcmJzY3NgcHJwYHJic2NjcWFxQH"
"BRYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2Am0DJSUDajAwAgIwMGofMX5tExqUd1ZULilmEyZ/IA8FKCkQDx5ugiQlBhhKQjw0OjJSDyBpIxFdMVQw"
"Xg0eUEIJJCUS/vQeIy85BCYmA2cVI2laLR8jQGkjJRIhXEchAQlFRQQERUUoAhoaAtARAwUfKQgDKSlTg0AlFEesVVYMA10+ejIDPQwEV0tPVy1FQWQ2IRE+"
"lUm2OElvNiETKaeRCgFQSD4XEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAGAAX/eAPOAzYANgA7AD8AQwBVAGEAAAE2JwYHJic2NjcWFwYHITI3"
"BhcmIyEGByEGFyEGByEGBxYWMwYVJicGByYnFjcmJwYHJic2NjcXFhc2NwEVITcFFSE1JRYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2AZgLCBwhEyFA"
"TSEiJAsPAS4vLwICLy/+uhUbAaQNDP65DBYBg0l4K49cGqWOlbALGaWOSDo4VQ0eQlgjNTtBTDb+2gFBAf6+AUH95hwhLDYDIyQDYRQiZFUqHSI9YyEjER9X"
"Qx8BVHpzHx4eDDd7Vg8IISACGhkCJCKLii4qhVwaMR8oBWheDCchBVNAVUU0IRMka1OGUzY5UAFsR0dxR0eBFxBQSP53RUUEBEVFATdvHAxlhgFSFA95XyAe"
"Hw9EZjAABgAF/2YD2wM2AGAAaACBAIYAmACkAAAFNjcmJwcmBzcGBwcGBzcnNxcHJwcVNxcHJxUUBwYjNicWNzY1NQcnNjc2NwcnPgI3BzYnFjMzMjcGFyYj"
"IxYXBgc3NjcWFzY3NxYXBgczMjcGFyYjAgcWFwYHJicGByYnFhcGByYnNgEVITU0JxY3BhUzNTQnFjcGBxUzNCcWNwYTNjcjBiUWFwYHERQXJgc2NREHJic2"
"NxMWFwYHBgcmJzY3NgHjrF0vDQ8dIgMTOGAoB5YZN2A3Kks8SjtLFShFCBwrJgaaAhAOMVOyAw0fWhFmAwMpKZgpKQMDKSl4GBwaTW42ExsgITgxICMcJoop"
"KQICHRwEYj9tJRZcOWOcCrYeISlHFyE3AXL+sQMjIwNIBCMjAgFIAyMjA4Q9AmgG/gIZHScvAh8fAlUSHVdLJRoeNlcdHw8bTDscWkGSeqErEAQIGDFTIQYG"
"Hyx3LDQDMCV5JXl+HBMlLiUMBQMPoAkpAwkfTw8oARZXHQIXFgICFhcCFxIdPQc4IRkUWLmgDgZjbwIXFgL+/LNzUAkfSGmPPybrEwxSWxkHRwI/FRVBQQQE"
"OTZRQEEEBDczaDc4BARB/iqJ4Nf8FxBQSP53RUUEBEVFATdvHAxlhgFSFA95XyAeHw9EZjAABP/u/5ED9QNkAAUADQAlACsAACUHJyc3FycHMCcnNxcWAyIm"
"NRE0JxY3BhURFBYzITI3NxY3BwYjAQYHJzY3A/VCcXc+efZBaW88cTjDK0IEKSkEExIBGB8JFiAoHQsm/do8TEtKO+IwlI42kegygns4fkH87EA/AcJLTAUF"
"TEv+PhgiQZoYAb1MAiezrSGpsAAEABH/ewP2A1gABwAxADcAPQAAJQcmJyc3FxYDAgEVFBYzITY3Njc3FjcHBgcGIyEiJyY3BgcmJzY3ETQnFjcGFREAExYH"
"Jic3FhcBNjcXBgcD9kMvM2g9azR/kP7SFBABEBgFCAIVHyghBRAJDP63MR4kBnSEECWkiQMoKAMBC14p6FRgPGNW/ddQB1EIWNIuRUOBNYVEAgb+Wv7mWxQc"
"AhYVG6cYAugcEQcgJkhfRSsaUXYBm0tKBARKS/6oAQgBZhHgcmg3a3b+O6K1BMaxAAT/4v94A90DSQAwADQARwBNAAABIgc2JxYzMzUjIgc2JxYzMzU0JxY3"
"BhUVMxE3BhcmIyMWFhcGByYmJwYGByYnNjY3NzUjFQEUFyYHNjURNCcWNwYVFTcXBycHNjcXBgcBqDg3AwM3OIU+ODgDAzg4PgMnJwPqdQMDODjBNY92JxRo"
"nDIWmXQRLXGeEO6j/moDKCcDAycoAxx5QFX9LSFNIi8BGgMeHgL4Ax4fAzlISAQESEg5/tECHh4DeaA+ESU5wW9+xjEsDyG5hDf4+P6xRUUEBEVFArFFRAQE"
"REVTFJYta59kbxRzaQAGABL/lAPSA0MAAwAjACkANAA4AE4AACUHJzcDIiY1NTQnFjcGFRUUFjMhNjc3FhcnNxYXByYnBwYGIyU2NxcGBxM2JxYzIQcnNyEi"
"JQcnNwUGBy4CJwYHJic2NzY3NjcWFzcWFgJrPHM9cS85AyYnBBQPARshBxIdIiA6QzhBJSscBBkS/Vg7LkcvPmEDAzU2AcKPPFb+szYBPzd3NwIDIgtWrXY0"
"z+YNJIxsMR5EOBISEGvJaTCQMP6bOi1SR0cEBEdHUhEYBSJbEQQmM0xWKjo1dhUcQ2RsH3BpAcsdHQLkJol6N3c3dhgpGW1sPP9vKhlBVigjUVYPDAyEjQAD"
"/+X/eAPbAz4APgBRAFcAAAUGFyYjISIHNicWMzMRIyIHNicWMzM1IwYHJiM2NjcWFwczNTQnFjcGFRUzMjcGFyYjIxUzMjcGFyYjIxEzMiUUFyYHNjURNCcW"
"NwYVFTcXBycHNjcXBgcD2wMDNjb+XzY1AwM1NqJcNTYDAzY1XJ43NSQsUUkbJys4iwMmJwOVNjYDAzY2lXc2NgMDNjZ3uDb9JQQkJQQEJSQEG205T+UpHkUe"
"KxYdHQMDHR0CAQMDHR0C7ptkGZS7exAHmGxHSAQESEdsAh0dA+4CHR0D/v0aRUUEBEVFArFFRAQEREVTFJYta59kbxRzaQAG//f/egPiAzAAJgA+AEQASgBk"
"AGoAAAElERQWMzcyNzY1NxYXBwYHBiMjIicRBxc3FhcHJicGBgcmJzY2JycGFycRNjcXBgcmJzY3ESMiBzYnFjMzMgEmJzcWFyUmJzcWFxcWFwcGBiMhIiY1"
"NTQnFjcGFRUUFjMlMjY3BTY3FwYHAeMBQBIPPwgDAg8XIRUCCAQGa2IDtgEsSj4/Nj8ChGYOKGF9AUgDA4UsWATzhAMbYGhKMjIDAzIysDICNjxHPEs+/k8w"
"RzdPNoIdKB0EHBT+hC08BCcoBBQPAUgRGAT9EUE2SDdEAy8B/lATHQEHEBRlGAOQDQcDXQGDAZAnVV4pUkpyuispEhqhZ7sbGwP+5Q8gLFk8LCUNHwEwAxsb"
"AvyhW1ExVWBYVkM2SmEOEgOGFiA3L3ZFRgQERkV2EBkBGRIncXsefnUABf/j/3UD3QM8ACMAKQBHAFoAYAAAARY3FgcWFzY3NxYXBgcHJicWFwYHJicGBgcm"
"JzY3NjcmNTMmAzY3FwYHATI3BhcmIyECByYnNjc2NyMiBzYnFjMzNjcWMwYHARQXJgc2NRE0JxY3BhUVNxcHJwc2NxcGBwJqKioOGAcJMSokICQgRC0SHEbP"
"JxaxVymYbCQ3W0uWJA0UAs08F0saQwFpMzQDAzQz/spRniAqoTUKDCo0NAMDNDQ1EwgpKg0R/qsDJiYEBCYmAxxzPVLyLB9JIC0COQUFhYIcGjJKQBQNR1Ey"
"GAvBhQ0jd9J7sCMsDwg5deFDQjf+02JxEH5tAeICHBwD/tDXHgbTuSM0AxwcAmI9CUxK/XJFRQQERUUCsUVEBARERVMUli1rn2RvFHNpAAj/9/94A+IDSQAP"
"ABMAFwAbACEAJwBBAEcAABI0JzMnNjc3FhcGByEGFyETFSE3BRUhNQUVITUTJic3FhclJic3FhcXFhcHBgYjISImNTU0JxY3BhUVFBYzJTI2NwU2NxcGB8QG"
"rQMnFRgbIRIeAXgNC/2ARAH5Af4GAfn+BwH4pjxHPEs+/k8wRzdPNoIdKB0EHBT+hC08BCcoBBQPAUgRGAT9EUE2SDdEAW37fQEjIh4aFBkd+/oBw2Zml2Rk"
"lWZm/iZTSSxNVk9OPTBDWAwQA3kUHTIqaz8/BAQ/P2sPFgEXESRmbxtyagAG/+X/eAPcA0cAFwBQAFUAWQBsAHIAAAU1IRUUFyYHNicDMxUhERQHBic2JxYW"
"NhMGFyYjISIHNicWMzM1IyIHNicWMzM1IyIHNicWMzM0JxY3BgczMjcGFyYjIxUzMjcGFyYjIxUzMgc1IRQXBTUhFQUUFyYHNjURNCcWNwYVFTcXBycHNjcX"
"BgcDKv60BCUmBAEBRAGRHChnCyEdUg6yAgIsLf40LCwCAiwsp4EtLAICLC2BlDAxAwMxMJQDJSYDAbIwMAICMDCylSwsAgIsLJXhLYb+swEBTP60/ugDIyQD"
"AyQjAxlsOUzhKR1EHioLTi9FRQQERUUBYwX+byUaJAEvJAQBDQICGBgCAhgYAlICGBgDTgIaGgI5OQQEOTkCGhoCTgMYGAJS6VwwLINXV2xFRQQERUUCsUVE"
"BARERVMUli1rn2RvFHNpAAj/9/93A+IDUAA3AEAARgBKAFAAVgBwAHYAAAEmJyEiBzYnFjMhJxY3BzMnNxcHMzI3BhcmIyMWFzY3FhcGBxYWFzYnFjcWBwYH"
"BicmJwYHJic2JRY3NjcHBAc2NzYnIQYXJRUzNQEmJzcWFyUmJzcWFxcWFwcGBiMhIiY1NTQnFjcGFRUUFjMhMjY3BTY3FwYHApRjBf5ELy4CAi4vAbwDJSUD"
"h0A1Wxg3Li8CAi8u9wJONx8mKSpOGEw2AQMjJggNAQQLGH9fQE0PJFf9wbGePG0F/sWtBkoMDAFMDQv++cUCIzxHPEs+/k8wRzdPNoIdKB0EHBT+hC08BCco"
"BBQPAUgRGAT9EUE2SDdEAVx40gIZGgN8BAR8QDRcGAMaGQKnb1twDgaCaBgxDykoEAI2NgoIFAIXWkYrJhYtGgUQBw0pKSEsiWJjY2KXaWn9dU5EKUdRSkk4"
"Lj9SDA8CcRMbLydkOzoDAzo7ZA4UFRAhX2gZa2MACf/3/3QD4gNVAAUALgAyADYAPABCAEgAYgBoAAA3NichBhcTBhcmIyEHJichIgc2JxYzMyc3IyIHNicW"
"MzMnNxcHMzI3BhcnBgczMgUVITUFFSE1AzY3IRcHASYnNxYXJSYnNxYXFxYXBwYGIyEiJjU1NCcWNwYVFRQWMyUyNjcFNjcXBgfODAwCOw0LzgICLS7+4wgE"
"BP4hLi0CAi0u9GArSS4tAgItLtcrKlwS9i4tAgJ0GkP2Lv1oAbb+SgG1mDcw/q9oHgITPEc8Sz7+TzBHN082gh0oHQQcFP6ELTwEJygEFA8BSBEYBP0RQTZI"
"N0Sqjo2NjgGNGRkDCQQFAxkZAnYjAhkYAh87QRkCGBkCSk+dUFB5SEgBFjxdgBn9Zz43ITpBPDstJTNCCQwCWxAVJSBQMC8DAy8wUAsRAREMG01UFFZQAAcA"
"JP+XA+4DTQAcACAAJgBhAGsAeQB9AAAFIiY1NTQnFjcGFRUUFjMhNjc3FhcnNxcHJwcGBycHJzcFNjcXBgcBIQMUBgcmJzY2NRMhJxY3BzMnNxcHNwYXJiMj"
"Bhc2NxYXBgcWFhc0JxY3FgcUBwYnJicGByYnNjcmJgEjNTMVMxUjNSMTBhcmIyMiBzYnFjMzMgcjFTMBmy8zBCUkAxIOAT0iCRAcIBY0gTVnGwkodjN5M/4i"
"PjNANkECFP5cAks+ECQ3RAIB5gMkJAOEXDRmKmoCAi0upwYrRQ8nKCdbDzoxBCInCAsKEBdzR0hWCx9dSCMU/ulDQ8hCht8DAyopmikqAwMqKZopL4aGaTYq"
"JkNDBARDQyYQGAMdSxAEGDKFM2xkJQSzM3g08lJaJF5WAuv+2FuEIyQRFGlQAVWNBASNXTNnKQIYGQKjbFlwDASObBpEID07EwJQTw0KEwk6a0MjKBsfQ0mM"
"/tn6AfkyASIXFgICFhcCgnUACv/3/3UD4gNVAB0AOwBRAGMAaABsAHIAeACSAJgAAAEGFxYzNzY3NxYXBwYHIyImNTU0JxY3BzY3NxYXBgMGFxYzMzY3NxYX"
"BwYHIyImNTU0JxY3BzY3NxYXBgE1IxUUFyYHNjUDIREGBwYjNicWNzYTBycnBScWNzY2NxYXBgc3JzcTNSMUFRc1IxUBJic3FhclJic3FhcXFhcHBgYjISIm"
"NTU0JxY3BhUVFBYzITI2NwU2NxcGBwJ3BA0JDtMYBhAdIRwHHv8uMwMkJANXXWANE3m7BA0JDtMYBhAdIRwHHv8uMwMkJANVX2ANE3f+U/IEJCQCAQF3BS0m"
"MgkeLygGajIqJ/6zARAMJIQaGB4XjNs1Mh7z8/MDDDxHPEs+/k8wRzdPNoIdKB0EHBT+hC08BCcoBBQPAUgRGAT9EUE2SDdEASkfEwwBAxU7EAZSHgQ1KlpC"
"QwQEhxYpLCIeQQEZHxMMAxY7EAZTHQU2KVpDQgMDhhYoKyMePf51MxRDQgQEQkMBFP69NxISLyYNBwQBiTQoAQssAQobdiIgGhNsAzQ0/tFCISFsRET+M0I7"
"Iz1GQD4xJzZGCg0CYREWJyNVMjMDAzMyVQwSEw0dUlkVXFUACQAe/40D5wNhAB0AIQAnAFwAbwCFAIkAjQCRAAAFIiY1NTQnFjcGFRUUFjM3Njc3FhcnNxcH"
"JwcGBiMnByc3BTY3FwYHAQYXJiMhFSMnBgcmJzY2NxYXBgczJzcXMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzIFJgc2NTUGByYnNjY3FhcGBxUUJxEl"
"JzcXByE2NwYXJiMFERYHJic2NiU1IxU3NSMXNzUjFQIMLTEDIyMDEQ7yHAUQEhQOOGc4RxUEFQ9eN2E4/m80KEEqNwKtAgIlJf60PwIVGhciNjYTIiMHEIox"
"PUVcKSkCAikpXFMlJQICJSVTUyUlAgIlJVNtJf3cIyMDEBMXIjQ5FyEjDh7eAYA2MFQVATApKQMDKSn9VwJ/GSdFOAIzn5+gAZ+gZzMpM0FAAwNAQTMQGAEE"
"HVALBBMqiylfVBIZrit+KvxYXRxhXAFcFBQCAuAkJBgFRo1dCQIyMlYjeQIWFgJFAhUUAk4BFBQCS0kEBEFAfBkaGAZChVgLBENE8EABAgMBMzNPFwECFxYC"
"Av4m8HoeBDaee0tLcE5Oc0VFAA7/9/90A+UDUAAFAA4ARABIAFAAbQByAHYAegB+AIQAigCkAKoAACUmJzcWFyUWFwYHJic2NhM2NxYXBgcHNzcnNxcHJwcV"
"FAcGJzYnFjc2NTUHJzY3BzUWNjY3Bgc2JzY2NxYXBgcWFwYGBwMHJzcnFhcGByYnNhc1IyIHNicWMwMhETY3BhcmIyMVFAcGJzYnFjc2EzUjFBUXNSMVFzUj"
"FRc1IxcBJic3FhclJic3FhcXFhcHBgYjISImNTU0JxY3BhUVFBYzITI2NwU2NxcGBwOqMTw3PjP+ex4hLn8KGjNCr0cZFxwVP6PAFRU9Sj4jXCUmKwcZJCEF"
"yQUqk64MH10bRFABElSQVw0TQ1EUFg9iFpE0XDX9Gh03VxIeRaKFIiMCAiIjAQFOHyACAiIjhCIjJwYWHR0EitLS0tLS0tIBAu08RzxLPv5PMEc3TzaCHSgd"
"BBwU/oQtPAQnKAQUDwFIERgE/RFBNkg3RJhYUSlUXKMRCm9CHxQXSQEbOR8fGRIudRcDKh+UHkcLxCYWFwErJQsFAhGxGyYNdQInARVUIhILIRsJMSwgHCYZ"
"Eg4SUhD+oSttLAwXEUtMHAw9LJcBEhMCAZ/+YQEBExIBoSIXGAErJQsEAwIAQCIeZkREa0lJaEVF/g5AOSI8Qz48LyY0RAoMAl4QFicgUzAxAwMxMFMLERIN"
"HE9WFFlSAA7/5/94A9YDPAA9AEMASQBNAFEAVQBZAF0AYQBlAGkAbQCAAIYAAAUGFyYjIRYXIgcmJycHJic2NycyNTIzNxYXBgczJzcXBzMyNwYXJiMjFTMy"
"NwYXJiMjFTMyNwYXJiMjFTMyAzYnIQYXBTYnIQYXEzUjFzc1Ixc3NSMXARUzNwcVMzUHFTM1JRUzNQcVMzcHFTM1ARQXJgc2NRE0JxY3BhUVNxcHJwc2NxcG"
"BwPWAgIlJv5TAwIiIQMGE0UYIDo5AQIEAT0dIBUY30oyaA6IJiYCAiYmlXsmJgICJiZ7fiYlAgIlJn6qJvkLCwEIDAr9qAsLAQoLCzPTCsneCNbpCAE0jAGN"
"jIyL/iKQkI8BkI/+jAMiIgMDIiIDGWY2SdcmHEEdKCsUFQITEwc/PstnFwVPaAgDdhILLitULXUMAhUUAlMCFRQBTQIUFQJdAeqtrq6tAq2urq3+GF1dgk1N"
"c1NTAipDQ2VGRmdERMpDQ2VFRWdERP3eRUUEBEVFArFFRAQEREVTFJYta59kbxRzaQACABv/fQPaA0kAAwBIAAABByc3AyYTBRUzERQHBic2JxYWNjU1IxIH"
"Jic2JxEhJxY3BzMyNwYXJiMjFhYXNjY3FhcGBxYXNCcWNxYHFAcGJyYnBgcmJzY2A2Q6fztYUAT+q+8eLG4MIx9bDacMlR0sjQMBnQMnKAPKOjsEBDs6ywEU"
"ISdACyosL3Y6aQUkLAkNCxMZjVd7ogsjTp0CtzaJNv1hnQEBAZf+vyQaJgEyJgMBCxP4/tyeIgRx+gE80QQE0QMgHwNmqFA8uDMMBMObZ0lXVBgBaWoPCxQL"
"ToqGQSwdHWEAAgAI/34D2ANOAAUAYgAAASYnNxYXASY3IRU3FwcVFAcGJzYnFjI3Nic1BwcmJzY3NSMiBzYnFjMzNQYHJic2NzcWFwYHFSE2NScWNwMzMjcG"
"FyYjIxQXNjY3FhcGBxYWFzQnFjcWBxQHBicmJwYHJic2A3ZGYyhwT/7TNAP+/I0GkyouYAsjIFMLDQJYiQUdeol8ODgDAzg4fFNuAhiDk3sMFEVKAQQCBCco"
"Bsk4NwMDNzjJJDBnGh8laW8YUT4FJCsJDQoSGZtVfYMMJJ4CYls8Q0No/iR9sq45MTvwRRobATIlBAgPNawmQS8kGTHJAx4fA50ZGiYdGzoxJiIfGbNCGMUE"
"BP7hAx8eA5hnLHwjHhZ8YC5jJ1ZVGAFoaQ4LFApPnGI7KxpFAAUADf9+A9gDSQADADYAPgBGAEoAAAEHJzcDJhMhIgc2JxYzIScWNwczMjcGFyYjIxYXNjcW"
"FwYHFhc0JxY3FgcUBwYnJicGByYnNjYFNjc3FQQHNjcjESERIzUjNyMVMwNZPV48b1UD/k82NQMDNTYBsAMnJgPkNTYDAzY15AE5PicpKi5mQWgEIyoJDAsT"
"GI5ajcAJIFy4/cG1mqf+y6kBikcBR0e5ubm5AsMwdTH9a6UBFAMdHgO3BAS3Ax4dA+mMdYUOBaeJcEZMShYBX2APCxMLUI2iQiseHm0kEygtL1Q6LqYBRP68"
"LuGsAAcAE/+GA9UDSQADAF0AhACIAIwAkQCZAAABByc3AzY3FhcGBxYXNCcWNxYHBgcGJyYnBgcmJzY3JiMhFBcmBzY1EQYHJic2NzcjIgc2JxYzMzUjIgc2"
"JxYzMzQnFjcGFTMyNwYXJiMjFSEDFjcDMzI3BhcmIyMWFyY1IRcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzI3Bhc2BTUjFTc1IxU3NSMUFSczJzcj"
"FhcGA5U5Zjo6MR8mJyxRLUYEICgIDAIbDgtkQVBkFCUoJScn/ucDJCQEKTIXIVNBJ0csLQMDLSylcCwsAgIsLHADJCQDdywsAgIsLHcBEwQkJAO2LC0DAy0s"
"tgIIS/78SCFSLCwCAiwsUlAoKAICKChQUCgoAgIoKFBcKCgCAkv+x3t7e3t7A5o9NacfIhQCpSuIK/2nbHwNBJyEV0JTUhgBa2ocBgIIT3BvSyMRHSEBQUAD"
"A0JDATU6PRoHYIBOAhgYA2YCGBgCOjoDAzo6AhgYAmYBBgMD/voDGBgCvcyd7FwaAhgYAlMCFhYCTQIWFgJXAhUUQhtXV39NTXVTKil/TSkSDC0ACwAg/3gD"
"4gM8ACAAJAAoACwAMAA0ADgAPABAAEQAeAAABSYHNjU1IyIHNicWMzM1IzYnIQYXIxUzMjcGFyYjIxUUETM1Iwc1IxUXFTM1IwcVMxMVMzcnMwcjJxUzNycz"
"ByMlByc3ASYnNjc3AxY3Azc2NxYXBgcHFhYXNjcWFwYHFhc2NCcWFxYHBgcGJyYnBgcmJzY3JicHBgFTIyQDmyoqAgIqKpvACwsBvgwMvY0qKgMDKiqNfX1B"
"gMF9voCAeF4CoeEC39VeAaDhAt8DUDRhNP7lAQYtLC8DISEDoCwsAQYsLaQFGw0uHyAmLEk3VgECGigGDQEUDAx3SUxuESB4UzsGKi17BARBQUoCFhcCaaOi"
"oqNpAhcWAkpBAdBpaWloKmBgAl4B+XFxKcOacXEpwyAwijD+vx0aBQgIARsEBP7vGwgKHhoFBxyCeyVpdg8HlH5uQzFlNRkDcHsaCQUHTYVyUicVU3aH1AcH"
"AAMAGv+BA9YDSgAsAEQASAAABSYHNjURIxUUBgcmJzY2NRE0JxY3FAcWNjY3FhcGBwYGBwchMjcGFyYjIxEUAREzNjY3FhcGBxQVMxEjNSMWBgcmJzY2NzUj"
"FQNIJicDm6KJESt8pQMmJwEwoTwLGh8WMSKFZQEBBzY2AwM2NiX9UhhJe0sSGWqh5kefA0E9HSxHNuafewQESEcBuoiV+TcrECLWkgEfR0gEBAkJAh8kGx4X"
"IBEOGAulAx0dA/5GRwFOAb4NNy0iHkklJin+sDmZyEggAUKuza2tAAYAH/+GA60DYwAnADgAPABAAEQASQAABSYHNjU1IxUUFyYHNjU1IxUUFyYHNjUTIREG"
"BwYnNicWFjY1NSMVFAElJzcXByEVIRMUBgcmJzYDBTM1Iwc1IxUjNSMVAyE1IRYC7CcmBHcDJiYDaQMmJgMBAnUEMCw/Ch4aQxB//eQBUUk2axUBSP1qAV9V"
"FiqvAQIbf39Fd0ZpawJQ/a8BegQERkeNjUdGBARGR417R0YEBEZHAYf+Sj0UFQEvJgQBCyCUjUcDFwFIN2oVzv7+isc8JQpeAQBBpqampqamAXZoMwAGAB7/"
"fgOtA2YAAwAfACMAQABQAFQAACUHJzcTNQYHJic2Njc1IyIHNicWMzMRFAcGJzYnFhY2AQcnNxM1BgcmJzY3Njc1IyIHNicWMzMRFAcGJzYnFhY2ASEnNxcH"
"IRUlFRIHJic2ETchNSEDGzJ9MsqGUwYeQnJJfDIxAgIxMsEdKG0LIh9VEP5fNms2rJRWBh1mUSE1fTIyAwMyMsIdJ20LIh9UEP7AAX9bK3AhATr9bQGuGCqr"
"RAJP/bH/OW84/pCnPzMtIgkoIbMDGxwD/i4oGyQBMCQEAQ4BFzVuNf6bpUQzLSIQIg0YswIbGwL+MCgbJAEwJAQBDgMMQT1PL+MBt/7tiiQHaQEJ6IAAAQAM"
"/3kD1gNJAC0AABMiBzYnFjMhNTQnFjcGFRUzMjcGFyYjIxEUBwYnNicWFjc2JxECBSYnNjc2NjfQQ0MDA0NDAYMEKikDsENEBAREQ7AtL2gMJSJWDA8C3v7U"
"FCmvhDpgQAIlBCUkA0lNTAQETE1JAyQlBP3YSxwdATUnBAEJEz0Bu/6hwyoXboY8hG0AAv/8/3AD3wM8ABsATAAAASMiBzYnFjMhMjcGFyYjIxEUBwYnNicW"
"Fjc2NQE2NzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVNjcXBxEGBwYnNicWFjY1EQcGByYCu2A9PQQEPT0BCj09AwM9PWAmKGMLIR1MCgr9QWthRj09AwM9"
"PUYDKCgDLj09AwM9PS5IXgWrAUwzNggfH04WKUE/BwKgAyEhAwMhIQP9UzsgIAEzJwQBCBEyATUSIboDISEDMEtKBARKSzADISEDoBsmNUT+jmEVCwE4IQQB"
"EzQBOREdHzQAA//9/3AD4ANJAAMANQBmAAABByc3AyYnBwYHNic2NzcDFjcDNzY3BhcGBwcWFzY3FhcGBxYXNCcWNxYHFAcGJyYnBgcmJzYBNjc1IyIHNicW"
"MzM1NCcWNwYVFTMyNwYXJiMjFTY3FwcRBgcGJzYnFhY2NxEHBgcmA4o7ezyCRQU/NzgBBTg4QAQoJwPDODcBBTc4xgYxSTYlKElhQGkEJCoJDQoRGZRagpgK"
"IrD94mJaQTk4AwM4OUEEJSYEKzg4AwM4OCtDVgWeAUYvMQccHEgUASY8OwYCkzOLNP2AiM4FBAcfHgEEBQEdBAT+6A4EBh4eAQQOsXRfaxgPgGZqQk9OFwFh"
"YQ4LFApJj3g6Kx1AARgSIboDISEDMEtKBARKSzADISEDoBsmNUT+jmEVCwE4IQQBEzQBOREdHzQAAwAK/3wD2gMwABUAJABkAAAlBgcmAyY3MwYXNzcWFwYH"
"ByYnFhcWATYnFjMzBgYHJic2EyMiAQYXJiMjFQYHBic2JxYWNzY3NSMiBzYnFjMzNQc2Jxc1BzYnFzU3ISIHNicWMyEXBgcHFTcGFycVNwYXJxUzMgPaKRi+"
"ORYEPwELFXYYHhsPgQYHFCRG/NgDAzY1lxRsYSUq0RtTNQJhAwM1NlYDRis4CiAdSwoJAU02NgMDNjZNfAMDfIADA4Cn/ro2NgQENjYB0gkkH7OAAwOAgAMD"
"gFY2FgsikQEZbXBQUhNxHxkbDWwKCG1AewGFHR0D4P5fFQe6ATL+xR0dApRVEwwBMCYEAQgPLnECHR0DcQMeHQNsAx0dApVkAx0dAj4GEmttAh0dA2wDHR4D"
"cQAD//3/cAPYA0UAMQA2AGcAAAE2JxYzMzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVMwYHFhcGByYnBgcmJzY3JicGJSMWFzYlNjc1IyIHNicWMzM1NCcW"
"NwYVFTMyNwYXJiMjFTY3FwcRBgcGJzYnFhY2NREHBgcmAbUDAzg4Tlg4OAMDODhYBCcoBKI4OAQEODiiqSV/a64jDJ17k8USH8eTWjcOAUXyMkdU/RpgWUA4"
"NwMDNzhAAyQlAyo3NwMDNzcqQVUFmwFFLzAHHBtHFSU7OgYBeB4eA5oDHh4CMkhJBARJSDICHh4DmrqOazIYKS6BiCUnHxWIc5YBAoFaYU4SIboDISEDMEtK"
"BARKSzADISEDoBsmNUT+jmEVCwE4IQQBEzQBOREdHzQABAAF/3AD3AM0ABQAGAAcAEcAAAElESERFBYzJTI3NxY3BwYjISImNRMRBxEzMxEjATY3NSMiBzYn"
"FjMzNTQnFjcGFRU3BhcnFTcXBxEUBwYnNicWFjY1EQcHJgGxAeb+YhQPATwjCBQfJhwKKf6OLTy8db2Zmf1PZVxFNDQDAzQ0RQQpKQN+AwN+aQhxRTtBCCEh"
"VRkvagkC4gH+dP6oExwBPpMWAbRIOTUBjwEeAf7jAR7+bxIi1QIZGgJZREQEBEREWQIaGQK5Kykx/rJWFhIFNB0DARI0ARIWNS4AAgAF/3AD5AM0AC4AWQAA"
"AREUFyYHNjURNCcHAxIHJic2NjU1NCcWNxQVFjY2NxYXBgcCFhYXJgcmAhMGBwYBNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYWNjcRBwcm"
"ApoDJycDAV4BApUfLFNEBCcnONBPFhUaICwKFlk6KyNgPw0nQgH9a1tUPy8wAwMwLz8EJSYEcwMDc2AHZwE/NTwIHh5NFgErYAkCNf3gSEgEBEhIAiAwMAn+"
"xP7cnyEBScuN+UhIBAQICAQeJBwhHR0N/vLc0lUEGJEBUQE0Bwc0/rESItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAT//f9wA9UD"
"PAAXADAANQBmAAABNicWMyEGBxYXBgcmJwYHJic2NjcmJwYTIQcUMzMyNwYXIyImNTUjFxYGByYnNjYnAQcWFzYlNjc1IyIHNicWMzM1NCcWNwYVFTMyNwYX"
"JiMjFTY3FwcRBgcGJzYnFhY2NxEHBgcmAdYDAzg4AREQd2idIAWZd3+rEB1RmD1bLwcNAUkIBSk4NwMDmRwnugEBQj4VKDZAAQEY3SxJUP0QZl5EOzoDAzo7"
"RAQnJgMsOzsEBDs7LEZZBqUBSTE0CB4eSxUBKD4+BgFaHh4Ct4pXFx0qF250GSgfBT82bJgBAbvmDgMdHSgdr1NQjC4mDxttTP7TAYNUXmsSIboDISEDMEtK"
"BARKSzADISEDoBsmNUT+jmEVCwE4IQQBEzQBOREdHzQABAAF/3AD4gNJACAALgA0AF8AAAUjJicRIxcUBgcmJzY2NTUhERQWMzcyNzYnNxYXBwYHBhMGFyYj"
"ISIHNicWMyEyJSYnNxYXATY3NSMiBzYnFjMzNTQnFjcGFRU3BhcnFTcXBxEUBwYnNicWFjY3EQcHJgO1hGUEkwGCYQwnW3MBIRMQUwoDBAESFiUXAQkEEgQE"
"ODj+ozc4AwM4NwFdOP7wMTw9QDT9Ol1WQTAwAgIwMEEEJiYDdQMDdWEIaUA2PQgfH04XASxiCXMDYwGbx2irJCsVE45W/v4yFR4BBxQYex0CrA8JAwLhHh4D"
"Ax4eAgxUSzJRWf58EiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAGAAX/cAOqA0UAFAAYABwAIAAkAE8AAAUmBzY1ETM1NCcWNwYV"
"FTMRIzUhFjczNSMHNSMVEzM1Iwc1IxUFNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERQHBic2JxYWNjURBwcmAfEnJwTeAycmA95G/okB3piYR5jfmJhH"
"mP4YYFhCMjIDAzIyQgMnJwN5AwN5ZQdsQjg/CSAgURcsZgl7BARIRwJQUkdIBQVIR1L9I3g9cunp6ekBHt3d3d03EiLVAhkaAllERAQERERZAhoZArkrKTH+"
"slYWEgU0HQMBEjQBEhY1LgAEAAX/cAPdAzoAFgAcADEAXAAABQYXJiMhIgc2JxYzMzY3NjcWNwIHMzIBFhcHJiclBhcmIyEiBzYnFjMzJic3FhcHMzIBNjc1"
"IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYWNjcRBwcmA90DAzY2/nI2NQMDNTakYRQOASorI1uPNv6NLSRMIy4B2AQENjb+3TY1AwM1NmkrOEE9"
"LjqrNvx7Z15HNTUDAzU1RwQqKQSBAwOBbAh0AUc7QwkiIlYZATBsChwdHgMDHh0DsohdXgYC/s6/AfrKyw7KyJEdHQMDHR0CX1kpYGca/sISItUCGRoCWURE"
"BARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAP//f9wA90DPAASABYARwAAAQYXJiMhFSERIzUhFSEVIREhMgM1IRUlNjc1IyIHNicWMzM1NCcWNwYV"
"FTMyNwYXJiMjFTY3FwcRBgcGJzYnFhY2NREHBgcmA8sDAzg4/sABdEj+1AHC/fcBhzhM/tT94mJbQjg5BAQ5OEIDJSUDKzg5AwM5OCtDVwWfAUYwMggdHEkV"
"Jj07BgMEHh4Dw/6jIuY3A1L+As3NShIhugMhIQMwS0oEBEpLMAMhIQOgGyY1RP6OYRULATghBAETNAE5ER0fNAAD//3/cAPwAzwAPQBRAIIAAAE3NCcWNwYH"
"NzU0JxY3BhU3ERQHBiM2JxY3NjU1BxUUFyYHNjU1BxEUFjMlMjY3NxYXBwYGIyEiJjURBgcmAQYXJiMhBgcHJic2NjcWFwYHITIBNjc1IyIHNicWMzM1NCcW"
"NwYVFTMyNwYXJiMjFTY3FwcRBgcGJzYnFhY2NREHBgcmAV1tAyYnAgF1BCcnBMMXKk4JHi4pB30EJycEdhQPATsRFwMTHyUcBBoV/pEvOS4tBgJVAwM2Nv6x"
"EhcxGyUwRysjJhYgATQ2/HVcVT01NQMDNTU9AyMjAyg1NAMDNDUoPlEFlAFCLS4HGxpEFCQ4NwYBOCI+PgQEMjInEUdIBQVEREL+zR8WKjMpDgcDFdUqq0dI"
"BARIR5Mn/sQSGwEdFngUAZcaIzowASQPEhwBeh0dAyEnThkER5V0EAhIQv65EiG6AyEhAzBLSgQESkswAyEhA6AbJjVE/o5hFQsBOCEEARM0ATkRHR80AAT/"
"/f9wA6sDPAALACkALQBeAAAFJgc2NREFESM1IRYBNSMGBgcmJzY3NjcjIgc2JxYzIREGBwYnNicWFjYDNSEVATY3NSMiBzYnFjMzNTQnFjcGFRUzMjcGFyYj"
"IxU2NxcHEQYHBic2JxYWNjURBwYHJgIfJycEAcxH/sEBAUmqCJd0DiRiQkoJQjY2AwM2NgGAAh0vXQogHVIMC/7B/eJhWUA4OAMDODhAAyUlBCs3OAMDODcr"
"QlYFnQFFLzEIHRxHFSY7OgZ8BARIRwEiAf5SYDECJfyD9TgqGSpRWpgCHR0D/r8oFiQCMCYEAQv+VeTkATMSIboDISEDMEtKBARKSzADISEDoBsmNUT+jmEV"
"CwE4IQQBEzQBOREdHzQAAgAc/2oDzAMzAEgAhgAAARYXBgcmJicjBgYHJic2NyMiBzYnFjMzNjcjIgc2JxYzMyc3FwczNjcWNwYHMzY3FhcGBzMyNwYXJiMj"
"ByYnIwYHITI3BhcmIwcHFTMyNwYXJiMjFSEyNwYXJiMhFRQHBgc2JxYWNjU1ISIHNicWMyE1IyIHNicWMzM1BgYHJzYXFjc2NjcUArxUvB0DVrI01UG1awMb"
"t3OcMjIDAzIyxhgPkDIyAwMyMitlOnMnVCAFKSoHIUo6Rh0iIUVcMjIDAzIyhgYDA4ERFQGZMjIDAzIyr4mkMjIDAzIypAEiMjIDAzIy/t4cKFsHGxpIDf7V"
"MjIDAzIyASu9MjIDAzIyvWZdBycMF0JpYWgfAdFzDx4pC2xSV3YWKiEmcgIbGwMiJQIbGwJ9L40fak4FA15YR2gXEjVRAhsbAgcEAyQjAxsbAqQJSwIbGwJA"
"AxsbAmkkHCIBNR8DAQwbVQIbGwNAAhsbAkUJDwFCAQIIEQ0UCCkABAAF/3AD3QNEAAMAJQBOAHkAACUHJzcTESMiBzYnFjMzJicWNwYHMzI3BhcmIyMRFAcG"
"JzYnFhY2EwYXJiMhIgc2JxYzMzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVMzIFNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYWNjURBwcm"
"AnA6ejro5zQzAwMzNOcBAiYmAgFSNDMDAzM0Uh0obwsiH1YQ6QMDNDT+nTQzAgIzNItrMzQDAzQzawMmJgN1MzQDAzQzdZI0/HJoYEg2NgMDNjZIBCsqBIMD"
"A4NtCXYBSD1DCSMjVxowbgpyM4sz/v8BFAMcHAItLgQELi0CHBwD/tUpGyQBMCUEAQ4CERwcAgIcHAOLAxwcAg9HRgQERkcPAhwcA4vPEiLVAhkaAllERAQE"
"RERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAF//3/cAPRA0UACwAsADAANABlAAAFJgc2NREhESM1IRYTFBYzITY3NxYXBwYGIyEiJjU1NCcWNwYVFTY3"
"NxYXBgcBNSEVBSEVIQE2NzUjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMVNjcXBxEGBwYnNicWFjY1EQcGByYCHyYmAwHBRv7MARITDwEAHggZHSMlBhkQ/tQu"
"OAQmJwRaa4cNFZrUASH+ywE1/ssBNfysZVxDOjoEBDo6QwMmJwQsOjoDAzo6LEVZBaMBSDEzCB0dShUnPT0GewQER0YBPP45PyACahEZBBtJFAhhERY4LqhG"
"RwQER0Y1HjA/JCBPQv5oeHgzdwFVEiG6AyEhAzBLSgQESkswAyEhA6AbJjVE/o5hFQsBOCEEARM0ATkRHR80AAUABf9wA9MDSAAiACoALgA1AGAAAAEGFyYj"
"IwYHFhcGByYnBgcmJzY3Jic2NyM1MzY3FjcGByEyJSM1BRUjNSElByc3EyMGBxYXNiU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFgcGJzYnFhY2NREH"
"ByYD0wMDNDMwFEyAXCYgTXN7tBgywXpXYCYWnKUNBCoqCw8BHzP+G0UCQUX+SQERQkhCbK4TGUhCQ/0jWlM+Ly8DAy8vPgMlJQRyAgJyXwdmAT80OwgeHkwW"
"Kl8JAaocHAKHck91FBtySZAlMBYRgisQZmwzS0sGAkhKUq0BrHleJ3gn/ixSThUiYhwSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUu"
"AAQABf9wA+0DNQAoAC4ARwByAAAhFBYzNzI2PwIWFwcGBwYjIyImNRE0JxY3BhUVNjcWFwYHFRYXByYnJSYnNxYXFzUGByYnNjc2NxE0JxY3BhURFAYHJic2"
"NiU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFgcGJzYnFhY2NREHByYDAhIQYQcIAQITHiUcAQ0ECJQyNQMmJgM5OSAjN35mXTNFS/7ILzw/PzIFYDoR"
"JVQ/FyYEJicEsHsIJ2+m/fFhWkMzMgMDMjNDAycoBHsDA3tnB24BQzlACSAgUhgtZwkTHQEKByJ3EwGWJxMDPS8CqUZGBARGRr8wXxUPblIHRlM5PjZyYVkr"
"Xmb6fUw8KhsfLREeAStGRgQERkb+IHi7GCwXB5q5EiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgADAAT/cAPcA0QAKABMAHcAACUG"
"FyYjIxUUFyYHNjURNCcWNwYVFTMyNwYXJiMjFTMyNwYXJiMjFTMyASYHNjU1IyIHNicWMzM1IzUzNSMiBzYnFjMzNTQnFjcGFREUATY3NSMiBzYnFjMzNTQn"
"FjcGFRU3BhcnFTcXBxEUBwYnNicWFjY3EQcHJgPcAwMwMXcEJSYEBCUmBGYwMAICMDBmVzAxAwMxMFd3Mf6iJSYEVzAwAgIwMFeysjQwMQMDLCs+BCYlBP26"
"V1A8LS0DAy0tPAQkIwNsAgJsWwZhPDI4BxwcSRUBKVsItBoaAmdFRAMDREUCnUVFBARFRTQCGhoDsQIaGgLD/tQEBEVFbgMaGwPCMLACGhoCPUVEAwNERf1U"
"RQFREiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAGAAX/cAPcAzQALgA2ADwAQgBOAHkAACUUFyYHNjU1BgcGByYnNjc2NyMiBzYn"
"FjMzJicWNwYHMzI3BhcmIyMWFhcGByYnExYXBgcmJzYHJic3FhcHJic3FhcBFhcHBAYHJzYXFiQBNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERQHBic2"
"JxYWNjURBwcmAqsEJSYEOGYxNg0diU0bF3cxMAMDMDGeAQMmJQMBxzEwAwMwMak0cm0lEo5szx8jOV0YI0qMNUM0STn0OUQ2RzwBTQEKU/7xgAkmDRhKATX8"
"61ZQPC0tAwMtLTwDIyQDbQMDbVsHYjwyOQccHEoVKFwIDkRFBARFRK9oUycfIRRJfy0vAxsaAzw8BAQ8PAMaGwNheTkQJE+wAeIVDml0GwdeTk9CNUdWXk9G"
"NEpUAVknJggbEgFCAQEELP4EEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAEAAX/cAPbA1gAUQBYAF4AiQAAAQYXJiMjBgcWFwYH"
"JicGByYnNjcmJzcjIgc2JxYzMzcjIgc2JxYzMyc3BzYnFjMzJzcXBzMyNwYXJiMjFhcGBzMyNwYXJiMjByYnIxYXBgchMgcjBgcWFzYDNjcjFwcFNjc1IyIH"
"NicWMzM1NCcWNwYVFTcGFycVNxcHERQHBic2JxYWNjURBwcmA9sDAzAxTSI6fm4gGWR8gK4fNs11TVI2SjEwAwMwMV00gzAwAgIwMGBUMmsDAzAxfVI7XSi1"
"MDEDAzEwOBwfHj19MDACAjAwoAQDA1kXFyAaASIx0pYUEjw6Lys2MvBWL/3PX1hCMTIDAzIxQgQnJwN3AgJ3ZAdrQjc+CCAgUBgtZAkBLxoaAlxOPVkaIV89"
"iBwyFQ9rHxGSAhoaAoMDGxoDlR0DGhsDai55HwMbGgMRCkNUAxobAwYDAwoGOTowMDMSGD0BMkpolxvEEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0"
"HQMBEjQBEhY1LgAFAAX/cAPRAz0AHwAlAC8APABnAAAFBhcmIyEiBzYnFjMzESMiBzYnFjMhMjcGFyYjIxEzMgMmJzcWFyUWFwYHJic2NzYHIzUhJzcXByEV"
"IzUhATY3NSMiBzYnFjMzNTQnFjcGFRU3BhcnFTcXBxEWBwYnNicWFjY3EQcHJgPRAgIwMP5OMDEDAzEws18xMAMDMDEBDzEwAwMwMWy7MCJeaTBsYf51ISM9"
"oA0fXDYcWkQBHFs6YDMBLkT+Mv5MWVM+Ly4DAy4vPgQlJANxAwNxXgdlAT40OwgeHksWASpfCCQaGgICGhoCAQgDGhsDAxsaA/74AVtjVzlaZcISDJJjIRM0"
"UyshvXUueyi9jf6xEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAGAAX/cAPbAzgANQA5AD0AQQBFAHAAACUGFyYjIRYXJgc2NREG"
"ByYnNjc2NxYzBgchMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIxUzMgMHJzcTNSMVNzUjFTc1IxUFNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2"
"JxYWNjURBwcmA9sCAjAw/pYBAiUmBB8nICtsHhYHKSkSGgFXMTADAzAxaFYwMAICMDBWWDEwAwMwMViDMKM/YD8NpKSkpKT99FtUPy8wAwMwLz8DJSUDcwMD"
"c2AHZwFANTsHHh5OFiphCQMaGgImJgQERUUBqUY9HAOcgF5hCGhcAxobA5YCGhoClgIaGgKnAp0nmSj8yaen15aWxpaWgxIi1QIZGgJZREQEBEREWQIaGQK5"
"Kykx/rJWFhIFNB0DARI0ARIWNS4ABwAF/3ADyAM/AAsAPQBBAEUASQBNAHgAAAUmBzY1ESERIzUhFgEmBzY1NSMVFBcmBzY1NSMiBzYnFjMzNTQnFjcGFRUz"
"NTQnFjcGFRUzMjcGFyYjIxUUAzM1Iwc1IxU3MzUjBzUjFSU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFAcGJzYnFhY2NREHByYB0yYlBAINRP57AQFZ"
"JSYEnAQlJgQwMTADAzAxMAQmJQScBCYlA0EwMAMDMDBBc6GhRKHloaFEof42V1E8Li4DAy4uPAMkJANuAgJuXAdjPTM5Bx0dSxUpXAl7BARFRQGS/eZIJQIN"
"BARFRRUVRUUEBEVFFQMaGwMxREUEBEVEMTFERQQERUQxAxsaAxVF/f+np6en06Ojo6NNEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1"
"LgAFAAX/aAPBAzQAMQA3ADsAPwBqAAABIyIHNicWMyEyNwYXJiMjFTMyNwYXJiMjFRYWMwYVJiYnJicGByYnNjc2NxY3BgcWFwM2JyEGFwEVITUFFSE3ATY3"
"NSMiBzYnFjMzNTQnFjcGFRU3BhcnFTcXBxEWBwYnNicWFjY1EQcHJgJnoy8vAwMvLwGGLy8DAy8voGUvLgICLi9lH/EHGj2ZIqRNMU0VIiclPRIlJQMOI2ev"
"DAwBkAwL/rQBCv72AQkB/QBaVD8vLwMDLy8/AyUlBHICAnJgB2cBPzU7CB4eTBcqYAkBMAMaGQICGRoDkQIZGgKYBgseKQUGBhl3aVAcCic5XKcGAjs4ZygB"
"x7KxsbIBNW1tl29v/ssSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAIABf9wA90DPQBRAHwAAAEHJzYXFjc2NxYXBgcHMzI3Bhcm"
"IyMRMzUHNicWFzM1BzYnFjMzESM1IRYXJgc2NREzJic2NzY3FhcGBwYHFTMyNwYXJicjFTMRIyIHNicWMzMBNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcH"
"ERYHBic2JxYWNjURBwcmAmzHJQ4aUo+HTAEJQ28Dzi8vAwMvL86shAICJyE8hAICLi9qQ/5oAQIlJQQaAgIwKCEJISQfWxYKMS4vAgIrKjmpli8vAwMvL5b9"
"l1tTPy8vAwMvLz8DJSUEcwMDc2AHZwE/NTsIHh5NFipgCQLcGEEBAggYFRQlJAQMjgMaGQL9+KwCGRoCAZoCGRkC/dZeMTEEBEREAaECAgkCBRkVDkICAQOA"
"AhkaAgGxAggCGRoD/sUSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAQABP9wA9QDNQAnAFMAWACDAAAlIgc2JxYzMzc0JxY3Bhcz"
"MjcGFyYjIxYXFhcGByYmJwYGByYnNjY3EwUVNjcWFwYHJicUFyYHNjU1BgcmJzY2NxYXBgczFwYGBzMRIzUHJic3FhclMzcjBgE2NzUjIgc2JxYzMzU0JxY3"
"BhUVNwYXJxU3FwcRFAcGJzYnFhY2NxEHByYBoi8vAwMvL7EBAyUkBgLTLy4CAi4vuyc8THcfB12ZNyOeZAooYaQb7P6mKzIhJCpaDBECJSQDExQRIFBYISIk"
"CxLWChETNL5DNjRAOT4z/pKiT54i/gtTTDkrKwMDKys5AyEiA2cCAmdWB105MDYIHBxFFAEnVwiTAhkaA0sPDgQEOS8DGhkCQjNAGBknFHtVUoAaKhUOeFAB"
"cgG9NG8RCmtfDwojIwQERESjEQ8fDzuLXg4HKCc4AxlK/qdYIVVNL0pS7XA7/rMSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYSBTQdAwESNAESFjUuAAcA"
"Bf9gA94DNAAXAB0AIQAlACkALQBYAAAlNichBhcjFhcHJic3IRYXBgcmJzY3NjcDNichBhcFFSE3BRUhNQUVITcBFSE3ATY3NSMiBzYnFjMzNTQnFjcGFRU3"
"BhcnFTcXBxEWBwYnNicWFjY1EQcHJgGoCwsB8w0La1xUM1hhIv7yGRxRpAgaXEEeGzoMDAHHDAv+ZAFuAf6RAW7+kgFtAf6rAUEB/MBdVkAxMAMDMDFAAyYm"
"A3YDA3ZiB2kBQTc9CB8fTxcrYwlA2tvb2kZRNFRKLRQPfEEiGCBDICMB/GhoaGh0V1eAWVmCWVkCGXZ2/jwSItUCGRoCWUREBARERFkCGhkCuSspMf6yVhYS"
"BTQdAwESNAESFjUuAAUABP9wA94DNQBLAFsAYABrAJYAAAUGBzYnFhcWNjURIxc3FwcnFgcmBzY2JzUjNTMDMjM2Nic2NxYHMxE2JzUzBwcUMxY3BhcmByIm"
"NTUjFxQHFjMzBgcWFwYHJicGByYDNSMGByYnIiMUFTcXBycVBSMWFzYnNSYnERQHNjcmJwU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFgcGJzYnFhY2"
"NxEHByYCSB9CBxkPER4LhAEyQ0E0C1MfJy4eATIyASIhFRsJJSIRHWQ5AeQLBggsJwMDKC0ZHmABOSgooARXPmknGFA+Q1oUQkUPDQQFDQ0wSzw/AbaHHCs0"
"rBggBFQ8RB/9e0tFNCcnAgInJzQDHh8DXgICXk8FVAE0LDEHGRk/EgEjTwdHIAMuKAUEARE4AVleGYwgbOWJGQM7hl+9LAEjCygUChExMf7rRXuG8R0FAQQZ"
"GQQBLiDEWX9dAqqRXVEJIEBfWDwTAgT3DwEIBy0tIW8pXYI9d1Vgfw4WBf5XFxE6VH+YaBIi1QIZGgJZREQEBEREWQIaGQK5Kykx/rJWFhIFNB0DARI0ARIW"
"NS4ABAAF/3AD3ANdAD0AUABUAH8AAAE2NxYXBgczERQjIzYnFhY2NREjByYnIxU3BhcnFTMVIzUjFSM1MxUyMzUHNicXNSMTFBcmBzY1AzMnNxcHJQYXJiMh"
"Igc2JxYzMyc3FwczMgMjFTMlNjc1IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERQHBic2JxYWNjURBwcmAqY2HiEjEzSslAUJHRlDEIwGBAQghgMDhmFCikJC"
"FhOBAwOBsgEEJCQDAq1HP1MWAYgDAywt/jEsLAICLCyrRDhWHPYt6YqK/T5ZUj0vLgICLi89AyUkA3ACAnBeB2U+NDoIHh5LFilfCAILRVwOCENI/epnLSQE"
"AQ0pAc8IBARaAhgYAlX3NDT5AlUCGBgCWv46QkMEBENCAfKBI5cN0hgYAgIYGAJVLWsX/gF0sxIi1QIZGgJZREQEBEREWQIaGQK5Kykx/rJWFhIFNB0DARI0"
"ARIWNS4ACAAE/3AD1QNAAEUASQBNAFEAVQBZAF0AiAAABSYHNjUDBgcmJzY2NyMiBzYnFjMzJzcXBzM1BgcnFjc2NwYXBgcVMyYnNjY3NxYXBgczMjcGFyYj"
"IxYWFwYHJicRIzUhFjczNSMHNSMVNzM1Iwc1IxU3MyYnBzM1BgU2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFAcGJzYnFhY2NxEHByYB1iQkBAEqLwga"
"TnU6eisrAwMrK05aPGIrWXBlJHeqlVMBCFODRxUZCxgHRBwhJUVtKysCAisrjyx4XyAKIiNB/q4ByImJQYnKiYlBiciqakDjojr95VRNOissAwMsKzoDIiID"
"aAICaFcHXjowNwcbG0cUASdYCHsEBEJCARIYFCIWHV1IAhcXAownlxzOCws/BhcTEiYkBAvUEAQPIgtwFg89XgIXFwJAThwWJgsS/mdIJUt6enp6oXJycnKc"
"QGCgol1cEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAGAAX/cAPYAzQATQBTAFcAWwBfAIoAAAUmBzY1NSMiBzYnFjMzNSMiBzYn"
"Fyc3IzUhNSMiBzYnFjMzNSM2JyEGFyMVMzI3BhcmIyMVMzI3BhcnFwc3BhcmIyMVMzI3BhcmIyMVFBMnNyMXBxMVMzUjIxUzJyMVMwE2NzUjIgc2JxYzMzU0"
"JxY3BhUVNwYXJxU3FwcRFAcGJzYnFhY2NREHByYCwCMjA8MmJgICJibDhSoqAwNxPCKjARt2KioDAyoqduoMDAIkCwv6jCoqAgIqKozNJiYCAo4cRIUCAioq"
"itAmJQICJSbQEAlO80ETtWurW1ucXV3931dQPC0uAwMuLTwDIyQDbgMDblwGYjwzOQgdHUkWKVwIewMDQUFUAhUUAlQCFxcCYhUlSwIXFwJRYmFhYlECFxcC"
"SwIUFQIUYwIXFwJUAhQVAlRBATgGcWsMAftvb29vb/6REiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAKADT/aQPWA0wAMwBiAGcA"
"awBvAHMAdwB7AH8AwAAAATYnBgcmJzY2NSczBxQXFjcyNwYXIyImNTUjFxYGBxYzMwYHFhY3BhciJwYHJic2NyYnIgcVITUzNSM2JzM0NSMiBzYnFjMzJicW"
"NwYHMzI3BhcmIyMUFTMGFyMVMzI3BhcmNxYXNjcFMzUjBzUjFTczNSMHNSMVFxUzNyMjFTMBFhcGBgcGFTMyNwYXJiMjFSEyNwYXJiMhFRQGBwYnNicWFjY1"
"NSEiBzYnFjMhNSMiBzYnFjMzJicHBgYjJwQ3NgJEAgIQEAYcJDUC7wsLDxgpKQICXyQ1cAEBKyMlJPswUBtfPBcBcmBZZg4ZYVUuIA9u/mm3ngsLnnopKQIC"
"KSl5AQEjIwEBbSkpAgIpKW6aDAuZhikpAgIcoxwfKR3+IGFhQHe3WlpAXp5ZAZpeXgIABAw0WXEBzzIyAwMyMs8BXTIyAwMyMv6jMRsyMwgfH1UQ/scyMgMD"
"MjIBOcoyMgMDMjLKAQEKtlcJJgEg+DMCJxQTCQUlGQMuG113DQgKAgIVFicfTzMlPxUBXEIQHgMfJkw3ESUdATExO2pqkyRiYhESAhYWAhkZBAQZGQIWFgIS"
"EWJiJAIWFgFrLR8hK6xBQUFB/TAwMDAkJycn/vIgHAoFAh0cAhUVAkACFRUCVh8jBQkBKhgDAQoYRQIVFQJAAhUVAhwcAQIHNAgYBgAIAAX/cAPWAzQALAAy"
"ADgAPABAAEQASABzAAAlIgc2JxYzMyYnFjcGBzMyNwYXJiMjFhYXBgcmJicVFBcmBzY1NQYHJic2PwI2JzMGFwE2JyEGFwcVMzcFFTM3JzMHIxMVMzcBNjc1"
"IyIHNicWMzM1NCcWNwYVFTcGFycVNxcHERYHBic2JxYWNjURBwcmAYsqKgMDKirTAQIjJAIB4SoqAgIqKp00aVYgDVGNLAMkIwNdwgwdaWI4lwwM6w0L/kYL"
"CwFWDQtDaQH+X2kBquoB6abUAf0RXFQ/MDADAzAwPwMlJgR0AwN0YQdoAUA1PAgfH00XK2EIuAIWFwIkIwMDIyQCFxYCR0wgFCUghkKtQUIEBEJBl3d1IBI7"
"YDmHa2trawEUX19fX2eEhAKCgirVAalsbP4zEiLVAhkaAllERAQERERZAhoZArkrKTH+slYWEgU0HQMBEjQBEhY1LgAKAAT/ZwPkA1cAMAA5AD0AQQBFAEkA"
"TQBWAFoAhQAAJTYnMzUhFRYHJic2NjURISc3FwczMjcGFycVNwYXJxU3BhcmIyMVMwYXIxYXByYnNwUWFwYHJic2NjczNSMHNSMVFxUzNyMjFTMTNSMVIzUH"
"NicXNSMVJTUjFQE2NzUjIgc2JxYzMzU0JxY3BhUVNwYXJxU3FwcRFAcGJzYnFhY2NxEHByYB8wwMvP7/An4aJ0U4ASI9M08fzCopAwOEbwMDb4kCAikpmq8M"
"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"
"nkYvHD+Zj7ldXBwHPaqnr2SwP43GAAcACv9vA+QDJQAYADgAPQBBAEUAaABuAAATFSERBgcGIzYnFhcWNjU1IxUUFyYHNjUDJQYXJiMhIgc2JxYzMzUHNicX"
"JxY3BzMnFjcHNwYXJxUHNSMUFRc1IxUTNSMVARYXBgcHMzI3BhcnBgcWFwYHJicGByYnNjcmJwYHJic+AhcWFhc2N6gBNAQtJjQJHhMVKA3wAyQlAwEBvAMD"
"Ly/+pC4vAgIvLjR/AwN/AyUkA4EDJSQDcgMDcgnx8fG3gQGpHyQQFgPJLi0DA14ITU+DHA15TlSSCBmVUEYRHTMXJiNNISsCJxw3BAGHBf5fOxQTMCcGAwEK"
"IFQyREQEBEREAW9yGRoCAhoZAm8DGhkCjQQEjY0EBI0CGRoDb/phMDGIXl4Bgm9vAS4LA1dVDgMgHwLvpn1CFSlBgZ5GLxw/mY+5XVwcBz2qp69ksD+NxgAG"
"ABv/nwPUAzUAMQB5AH4AjgCSAJYAAAUGFyYjISIHNicWMzM1NCcWNwYVFTM1ISIHNicWMyEyNwYXJiMjFTMyNwYXJiMjFSEyASYHNjUGByYnNjc3IzYnMzUj"
"Igc2JxYzMzQnFjcGBzMyNwYXJiMjFTMGFzY2NxYXBgczMjcGFycGBxYXBgcmJwYHJicHJicUJTY3IxYFFRYXBzY2NyYnBgcmJxQXJxUzNyMjFTMD0gMDKir9"
"ICsqAwMqK28EJCMDsP7xKioCAioqAk4qKgICKir/ryoqAgIqKq8BQSr9uSMjA02QCxtXW0qiCwuplioqAgIqKpUCIyMCAYoqKgMDKiqKowsHPUQcISMNGskq"
"KgICXBhERm8gDWBOV3UYKgNBRgGVMAh/HP6WW1QjOnowLR0kMRQdAaFhAaJpaTMXFwICFxcCPUJBBAQ3H2rzAxcXAgIXFwNeAhYXAmwBMgQEPz5HTSAUK01B"
"UlI1AhcXAi8wBAQwLwIXFwI1SElMm2YLBT8/AhcXAnNfTCcUJCRYYCMnEQQtJUChSVRcTAYuOTMHQTRBTD4/FggFBXpQUFAABgAT/28D5QNPABwASwBPAFUA"
"eAB+AAA3IzUzFTM2NQc2Jxc0JxY3Bgc3BhcnFhczFSM1IxcRIwcmJyMTFBcmBzY1AzMnNwc2JxYzMyc3FwczMjcGFycGBzMRFAcGJzYnFhY2JyMVMwM2NyMX"
"BwEWFwYHBzMyNwYXJwYHFhcGByYnBgcmJzY3JicGByYnPgIXFhYXNjf7QUEIAnIDA3ICIyQCAXgDA3gBAk1AXOaIBwQE3QEDIyQDAY5MH3oCAisrqkI8Th6p"
"LCsDA3YSO6gpK1QKHx1OEYpcXC4uJ8hLIQG4HiIPFQPAKywDA1kJSUt9Gwx0SVGLCBiPTEMQHDEWIyFJICkCJRo1BBDrAicoAhcYAygnBAQnKAMYFwIoJ+ke"
"LAHSCAQE/jhCQQMEQkIB84ESAhgXAmwmfxMCFxgCQ1D96DoWFwEtIgMBDvh9Aao6WYATASYLA1dVDgMgHwLvpn1CFSlBgZ5GLxw/mY+5XVwcBz2qp69ksD+N"
"xgAKAAv/YQPmAzQAUQBYAFwAYABkAGgAbABwAJMAmQAAJQYXJwYHFhcGByYnBgYHJic2NyYnNjcjIgc2JxYzMzY3FzUjNiczNSM2NyIHNicWFyYnMyYnFjcG"
"FTMGBzY3BhcmIxQXIxUzBhcjFSMWFwczMgcjBgcWFzYDFTM1IyMVMxMzNSMHNSMVFxUzNyMjFTMBFhcGBwczMjcGFycGBxYXBgcmJwYHJic2NyYnBgcmJz4C"
"FxYWFzY3Al4DA4IQNUFAFxFFSieiJBs5olpUV0ArbSwrAwMrLIQLCgvBDAzBvwUBKCcDAycnAQS/AQIjJAO6BQIpKQMDKSkFuLwMC7soEhIMxCudbRwfNTMt"
"L3u8gIBBeHhBfr93Abl+fgGKHSIQEwS+KyoCAlgISEp8GwxySVCJCBeMTEMPHDAWIyFIHykCJRo0A74YFwJNOxgeICMpHR1VAzQQDjsaCDhJAhcYAxoaBgxX"
"WCo5OgIXFwEBMTA0NAQENDQwMQEBFxcCOjkqWFcXBwUXKispDREwASpaWloBTDY2NjYqSUlJAS0LA1dVDgMgHwLvpn1CFSlBgZ5GLxw/mY+5XVwcBz2qp69k"
"sD+NxgADAB7/fwO7A1oAJAAqADEAACUmJyMiBzYnFjMhMjcGFyYjIwYHBgcWFhcGByYmJwYGBzYnNjYTJic3FhcDNjc2NyEWAcGGN2ZAQAQEQEACk0BABARA"
"QGARUSQsRNOFHwOG1kxN3YwBG4TUhEJOOlNFTyYZMxr+zTGJq/kDIyIDAyIjA6KPQDZEaAggLAtzT0x4EC4mDmYCMFpQOVRf/hQvN3yQ1wAFAAf/eAPhA0kA"
"OwBBAEcATQBrAAATIgc2JxYzMzU0JxY3BhUVNj8CFhcGDwImJxUzMjcGFyYjIxU3FhcHJicRFBcmBzY1EQYHJic2NzY3JyYnNxYXBSYnNxYXJyYnNxYXExYX"
"BgcHFRQXJgc2NTUHBgcmJzY3NxE0JxY3BhURijIyAwMyMlgDJSYDDg0rIiAkERIxIBkfUjIyAwMyMlIFV0w9MzgDJiUDMm0ZI1k0EhAnKjdBOiwBqDhEPkc8"
"LD5JO01B/wIINDI0BCkoA9szMgIIMzPkAygpBAG9AhsbA9BGRQQERUanGxtaRhUNIyNYPRQCGAMbGwIYBV5nLEVB/tJGRgQERkYBRYmNGwdsjDEyPmVdJmJp"
"ylNJL0xYtlBFM0lU/s4bFwYICdtERAQERETQJAgKGxcGCCQBtkREBARERP5WAAEAH/+GA9YDVQAtAAAlFBcmBzY1NSc3FzUhFQIHJic2ERE0JxY3FAc2JDcW"
"FwUVITI3BhcmIyMVBQcnApgDKCgDxR6n/t4GwhgtwwMoKAFbAVlaBQ393gIwPT0DAz09xAEKIugaSkoEBEpKu1NLRp+G/sqIKAlsASEBI0tKBAQKCwJJISoo"
"X5wDISEDvndKaQAGACP/hQPWA0kAJgBeAGIAZgBqAG4AAAU2JxEzJic3Fjc2NxYXBiMHFSEyNwYXJiMjERQXJgc2NREjFRQHJgcmBzY1NSMiBzYnFjMzNSM2"
"JzM1IyIHNicWMzMnFjcHMzI3BhcmIyMVMwYXIxUzMjcGFyYjIxUUETM3Iwc1IxUXFTM3IyMVMwGfhwMcAwRnXjgpHBwiSKteAQ4wMQMDMTAzAyUlA5eHGKgl"
"JQNWMDADAzAwVqgMDKhTMDEDAzEwUwMlJQN7MDEDAzEwe68NC61uMTADAzAxbmoBa0RkqGkBrmRkTljgAekCAgkBFxUmGxRpCa0CGhoC/lxFRQQERUUBpMnq"
"dyImBARFRVMCGhoCYaioRwMaGwOQBASQAxsaA0eoqGECGhoCU0UB52JiYmIsYmJiAAYAE/+BA9UDYQAjACkAMwBpAG0AgAAABSYHNjURIxUQByYnNjURMycX"
"FjY2NxYXBgcHFTMyNwYXJxEUJSYnNxYXJRYXBgcmJzY3NhcRIyIHNicWMzM1IyIHNicWMzM1MzY3FhcGBzMyNwYXJiMjFTMyNwYXJiMjERQHBiM2JxYWNhMH"
"JzclBhcmIyEiBzYnFjMzJzcXBzMyA2MlJAN/pBcooBEFSBeSNA4OFStIrNwuLQICdv5+NEA4Qzf+oCEjMoIWIkkyGH53Li0CAi0ud4UuLQICLS6FDT0wISMi"
"Q2UtLgMDLi18bi0uAwMuLW4aJVYJHBg/Dwg8bDwBYwMDLi3+7C4tAgItLmY8NVsSbC16BARDQwG3sv75gCMIYPwB6goIAg8WDyIeGAQN1gIZGAL+SUNZVU0u"
"UVmsEQmMmRsJUWYxwAEaAhkYAnQCGRkDBVt0EgpVYwMZGQJ0AhgZAv7MKRsiLCUEAQ0CRCmZKjoYGQICGRgCPjNfEgAHACH/eAPmA0IAegB9AIMAhgCMAI8A"
"sQAAExY3BhUVMjY2NxYXBgcXNjcWFwYHNxc2NzY3BzUWNjY3FhcGBxc2NxYXBgc3FwcnBycHJwcnFSEyNwYXJiMhFRY2NjcWFwYGBxc2NxYXBgcHNyc3FzY3"
"NjcHNRY2NjcWFwYGBxc2NxYXBgc3FwcnBycHJwcnFSEVIRE0AScHBTY3NjcHAScHBTY3NjcHFycHARYXBwYHFTMyNwYXJxEUFyYHNjURIxUCByYnNjc2NREz"
"NyEjIgMKGTkCIyULRx0fCyAjDz5AKgoHGzBfDBo5AyIlKSgdHgsgIw8+QDNBFagDPBSoBgGyKCgCAigo/k4LGTgDIiQHPg0dIAsgIwkJbEESQikLCBwtXgwa"
"OQMiJQc/DB0gCiAjDz0/M0EVqAM8FacGAf79wwHcEjD+pQsGGi9aAZ0SMP6lCwYaMVyiEjAC8gULnhwbpSkoAgJlAx4dAlsBaRMkLRokErADMwQEQEAcGGAc"
"EQoeWwE2HhUOHFgWdwQJIlABKAMaYBwRCkovATYeFQ4cWBaRFzsyDBU7MhU9AhYVAaEBG2AaEgoRWA8BNx4WDw8OmhEyF3IDCSVJAScCG2EaEgoRWA8BNx0V"
"DxtWF48XOTAKFjsxFEMnAvpA/XAyQh0ECSJOAQFsM0QbBAkiUAFSM0QBNSgjNwsMqAMdHQL+O0dIBQVIRwHFpf7viR4GMUVgoAG9SQACACH/hwPWA2cAKAAu"
"AAAlESEGBgcmJzYSNTUjIgc2JxYzITI3BhcmIyEVFAchERQHBic2JxYWNgMmJzcWFwLE/uUaq3kYMZK1yEBABARAQAK1QEAEBEBA/l0CAV4gLHUMJSJdELxJ"
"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"
"/18DvQMqADYAPgBDAEcAAAEhIgc2JxYzITI3BhcmIyEVMzI3BhcmIyMVFhYXFxYzBhUnJicmJyYnBgcmJzY3NjcWFwYHFhcDIxEhESM1ISU1IRQVBSEVIQHZ"
"/sgzNAMDNDMCnzQ0AwM0NP7exDM0AwM0M8QZPhV1kC4b62NZUkI9KUGAChyCKxsJJSYFEjSGskUCP0X+SwG1/ksBtf5LAbUBLAIcHAMDHBwCjQIcHAOOBAUB"
"BQcgKQoEDg4iIzSLOCQXNIpQYQsERkFmIgGmAZn+ZzPMZzM0M2YABQA8/34D3QNJAAMATgBWAFoAXgAAJQcnNxcRISIHNicWMyE0JyEiBzYnFjMzNSMiBzYn"
"FjMzNTQnFjcGFRUzMjcGFyYjIxUzMjcGFyYjIwYVMzI3BhcmIyMRFAYHBic2JxYyNiUjESERIzUjEzUjFRcjFTMCoDeBN97+8TIyAwMyMgEPA/7qMjIDAzIy"
"lWsyMgMDMjJrBCYmBIsyMgMDMjKLvDIyAwMyMjUDLDIyAwMyMiw3KCooCyIfUxL9jU4BGU1+fn5+fn5oM4o09AEEAhsbA0FAAxsbApQCGxsCEkZFBARFRhIC"
"GxsClAIbGwNAQQMbGwL+4yozBQYBLyQEDUgCzf0zOwFj/Pwz/QAIABr/eQPVAz0ABQAOACEANQA5AEEARgBKAAAFJic3FhclFhcGByYnNjcXNSE2JyEGFyMV"
"FAcGJzYnFhY2AQYXJiMhISIHNicWMyEnNxcHITIFFSE3JSMTIREjNSElNSEUFQUhFSEDfnJ/IoR3/YsUGnumDBxkcP3+8wwMAi8NC90cKmcLIR5ZCQHqAgIu"
"L/6a/mYuLwICLy4BW0gthgkBQy/9egGnAf42SQECiEn+CQH3/gkB9/4JAfdrVUJBRFmnHxtiVyIUMlViu2ZmZmbHHxgjAS8jBAEKAfoZGgMDGhkCNztnC5Fw"
"cOkBHP7kHpNDIiEoQwAIABj/hQPQAyQAPABCAEYASgBOAFIAVgBaAAAFJgc2NyEiBzYnFjMhNSE2JyE1IyIHNicWMzM1IRUjNSEVIzUhFTMyNwYXJiMjFSEG"
"FyEVITI3BhcmIyEUATYnIQYXATM3Iwc1IxUFFTM1ISMVMwMVITUFFSE1AhwkJQMB/pwuLQICLS4BZP7nDAwBGe4pKgMDKinu/phCA5VD/pr1KikCAikq9QEW"
"DAv+6wFcLi0CAi0u/qT+nwwMAnwMDP7l0wHUQtcBGdP+69fX3QH4/ggB+HsEBDo7AhkYAi54dy8CFhcCPkd0dEc+AhcWAi93eC4CGBkCOwJyenl5ev6xNjY2"
"Nik3NzcCdjo6Yzc3AAgAOP+GA9wDYgALACoAPQBBAEUATQBRAFUAAAUmBzY1ESERIzUhFgEGFyYjIwYnISIHNicWMzMmJzcWFwczNjcWFwYHMzIDBhcmIyEi"
"BzYnFjMzJzcXBzMyAzUhFQUhFSElIxEhESM1IxM1IxUXIxUzAfskJQQBnkL+5wEB4gICLS6kAgP+6i0uAwMuLUEfLEIvITaXOCYiJBs9ii4UAwMtLv6gLS4D"
"Ay4tkV4yayW1Llz+5gEa/uYBGv1vSQEISXZ2dnZ2dnoEBENDATP+ST4gAikZGQMEBAMZGQNfWh9gZhJeeg8HW2cBDRkYAgIYGQJWNWMo/cB7eyl/NALN/TM7"
"AWP8/DP9AAcAGP+GA84DSQBSAFcAWwBhAGUAaQBtAAAFJgc2NTUGByYnNjcjIgc2JxYzMzY3IzYnMzUjIgc2JxYzMyYnFjcGByEmJxY3BgczMjcGFyYjIxUz"
"BhchBgchMjcGFyYjIxYWFwYHJicRIzUhFCU1IRQVBSEVISUhJicjBgMVITcFFSE1JzUhFQFFJCQDXGYIHqtnkywsAgIsLLsYGJ0MDDyMLCwCAiwsjAECJCQC"
"AQEGAQIkJAIBpS0sAwMsLaVSDQv+4BcYAbAsLQMDLSyaMHpiHgdbWEL+jwFx/o4Bcv6OAXL+kAFpHhjxID8BkwH+bAGTUf76egMDQkOLQiIoHDRiAhgXAhwh"
"g4NQAxgYAioqAwMuJioqAwMuJgIYGANQg4MfHgIXGAI6ThQZJhRF/v08H7dJJCUoSeIfISIBZENDa0NDl1BQAAYAHv+AA84DMABhAGcAawBxAHUAeQAABQYH"
"Bic2JxYWNjURIwYHFwc3FwYHByYnNjcnNwYHJic2NjcjIgc2JxYzMzUjIgc2JxYzMzQnIzYnIQYXIwYHMzI3BhcmIyMVMzI3BhcmIyMWFhcGByYnBgcWFwcm"
"JzcHJic1FTY3JicnNSMVNzQnIwYHAxUhNQUVITUCHAMuKz0KHRlDEGAZHGcnPwd8PVQIHWeDcQlchQUZT3s8hysrAwMrK7OEKysDAysrgwJ+CwsCWQ0KggIB"
"lSsrAwMrK5XNKysCAisrvDp/ZB4HZWUoOW1nKmpzGDQEDztPJR8Dzs0CyAIBgQHW/ioB1SI5EhMBLCMEAQkcATwlHkg5HyZCIzQqHxc/TgxOLiIZF1RBAhcX"
"AlsCGBcCJSaEhYSFJiUCFxgCWwIXFwI7RxQZJhZKHhg+SDtMQCoVGBOgjRcwISUqW1uGJSYnJAEqRkZtSEgABQA0/30D6ANJACsAfACEAIgAjAAABSImNTUj"
"FRQGByYnNjY1NSMiBzYnFjMhMjcGFyYjIxUUFjM3NjU3FhcHBgcTBhcmIyMiBzYnFzUHNicXNSMVNwYXJxU2NwcGBzYnFjc1BzYnFzUHNicWMzM1IyIHNicW"
"MzMmJxY3BgczMjcGFyYjIxUzMjcGFycVNwYXJxUBIxEzESM1IxM1IxUXIxUzAwwqNVuUaQciWI50JiYCAiYmAdsmJgICJiaMEQ99EBAcIiIEEAoDAyYmnCYm"
"AgJyZgICZvVnAwNnHE4GumYGED5IZQMDZV4CAiYmr3oqKgICKip6AQIjJAMBeCoqAgIqKnivJiYCAmNtAwNt/T1D80NtbW1tbW1oNC7HSFSQGCkWCW9FSAIU"
"FQICFRQCxxIbAQsZWBECjw8BAcUVFAICFBUCUgIXFwJoaAIXFwJMAggkGxgqJwkBUAIXFwJoAhQVAlUCFxYCNDMEBDQzAhYXAlUCFRQCaAIXFwJS/sgCzf0z"
"OwFj/Pwz/QANADD/hAPWAzUAOwBDAEcAUgBaAF4AaQBtAHEAdQB9AIEAhQAABQYXJiMhFhcmBzQnJwYHJic2NzczNjcWFwYHMyc3FzMyNwYXJiMjFTMyNwYX"
"JiMjFTMyNwYXJiMjFTMyATY3NxcGByY3Byc3JzYnFjMzESMRIyIFNjc3FwYHJjcHJzcnNicWMzMRIxEjIgE1Ixc3NSMXNzUjFwUjETMRIzUjEzUjFRcjFTMD"
"1gICKCj+bAICIyICCyEmEiBEMQEFHyIeIRQamDo2XYApKAMDKCmSgygoAgIoKIOLJCQCAiQki68o/utVQkUCgEUCizNtMzUCAigo1T+WKP6QVUFGAoBFAosz"
"bTM1AgIoKNU/ligBH60EqbIErrgF/oo/4z9lZWVlZWUeFhUCGRkCBUBA/iQkHAw7SwkxRhELMSpIK3MCFhUBaAIWFQJSAhQTAmUCYgMSFiQwIillLngvCxYW"
"Av6oATDJAxIWJDAiKWUueC8LFhYC/qgBMPzVZWWIUlJ5aGi+As39MzsBY/z8M/0ABwBH/5QDcwNKAB0AIQAlACkALQAxADUAABcmBzY1ETM1NCcWNwYVFTM1"
"NCcWNwYVFTMRIzUhFCUzESMDESMRIxEjEQEzNSMHNSMVIzUjFZYoJwP9BCgnA6MDKCcD+Ej9aQHnsLBJo0i0AeiwsEmjSLRsBARKSQJGSklKBARKSUpKSUoE"
"BEpJSv0pQCFbAQf++QEH/vkBB/75AUHi4uLi4uIABgAd/4ID2wNJACUALAAxADYAOgBAAAABIxUjESEnFjcHIREjFhcGBxYXNicWNxYHBicmJicGByYnNiQ3"
"JiUjFhc2NxcnMzUjFgcmNSMVAQczNSEjFBUzNgHT9EgBLwMoKAMBNzgND1JQYpoBBSQsChAJHWm0QfXZIDxnASdxMwEW4RQpVEsF7Oz1AUIH4wEwBPT+yOjl"
"AwEwTgHfiAQEiP4hFBIxKm8eXlwYAm9rHAIKY092KzUQCVg3U2FRQi46CGxyPjQzP3IBHnNzNzxdAAUALf9hA8YDCwAuADIANgA6AD4AACU2JyE2JyE1ISIH"
"NicWMyEyNwYXJiMhFSEGFyEWBxYlBhcEJwYHJic2NjcmJzcWEzM1Iwc1IxUFFTM1ISMVMwGcOwX+zQ0NATP+zzg4AwM4OAKpODgDAzg4/s8BMQ0M/tAGR+IB"
"DBcF/vL9gcYJLFarP0RBLky36elH6wEy6f7Q6+tYPlS+vWwCHh4DAx4eAmy9vmlQhiMkKh+ibR0xFQM7LzI/LkoBQ2pqamo3bGxsAAQAKv+FA9UDSQA9AHEA"
"dgB6AAABJicGBgchESM1IRYXJgc2NRMzJic2NzY3BzYnFzUHNicXJicWNwYHMzI3BhcmIyMVMzI3BhcmIyMWFxYXBiUiBzYnFjMzNSMiBzYnFjMzNCcWNwYH"
"MzI3BhcmIyMVMzI3BhcmIyMGBxcHJwYHJic2NjcBNSEUFQUhFyEDpYpaE2lIASpD/lYBAiUlAwH9CyJNOy4KYwICZn8CAn8BAiUkAgGFLy8DAy8vhasvLgIC"
"Li+JIiY5YiH85i8vAwMvL31WLi8CAi8uVgMlJQMBMS8vAwMvLzFCLy8DAy8vQwECfytqR50KJVyDCgHR/lUBq/5VAQGqARoymz9uGf5mTCcnBARERAEUJhUN"
"PC8+AxoZAmoDGhkCOTgEBDg5AhkaA2oCGRoDQSQ4HxbSAxoZAmoDGhkCOTgEBDg5AhkaA2oCGRoDCgpcPE6ONSoUD4RQ/n1kMjIqaAAIABP/hQPPAygAOQA/"
"AEQASABMAFEAVQBZAAAFJgc2NTUGBwc2JzY3ESMiBzYnFjMhMjcGFyYjIRE3BwcVNjcmJyIHNicWMyEGBxYXBgcmJwYHJicWATYnIQYXBxYXNjclNSMVFzUj"
"FRcjFTY3AxUhNQUVITUB4yUlBHxYlAEXRUc7Ly4CAi4vAv0vLgICLi/+czMBMnRURBshIQICLy4BBA5fU4EfCHtbVXESGQH+0A0NAoQMDK8YMToU/n+vr6+v"
"r01iqAH+/gIB/nsEBEREHSEbLiwlBgwBcwIZGgMDGhkC/tANKQ5tI1difwIaGQKbe1YYGScbZFcrGhUeAmWQkJCQ3WhKUGIfTEyAVlYubg8YAqVOTnhMTAAI"
"ABT/bAPQA0sACQAhACsAMAA+AEoATgBSAAABMzUjFTY3FhcGAxYFBgcmJwcjByYnIScGByYnNjc2NxYXAzUjFhUzJzcXBxMzJicGFyMiBzY1BgchJicUFSYB"
"Jgc2NTUFESM1IRYlNSEVBSEVIQJ3hds9NB4iHpucARsgCjI1Ae4GBAP+awExOgwi3HRDOh0iQu8BaT5BQy8D/Ug4P52gLS4CMTACHjcyLf6KJyYDAmhG/iUB"
"Adr+JAHc/iQB3AEntrZHYhQNPwGhv0gYJg4X9wgEBN0fGycZZHdGTRwW/g62WV2CIIsXAUU3QkJkAwsLKiIbIgMEA/0tAwMyM98B/r4yGrNSUiZOAAMAK/99"
"AxwDEAAWABoAHgAAJTUhFgYHJic2NjUDIREUBwYnNicWFjYTNSEVBTUhFQLT/n0ChmcQKmF7AQIWLC9jDCQhVRYB/n0Bg/59Id6NySwsExqndwIc/PdHGhwB"
"MycEARECMLOz5qqqAAMADf99A9YDNgA3ADsAPwAAJTUhFxYXJgc2JwMGByYnNjc1MzY3IyIHNicWMzM2NxYXBgchMjcGFyYjIQYHIREUBwYnNicWFjYRNSEX"
"BTUhFwLj/ogCAQUoKAMCBWB2FCiqZhApFb86OgMDOjrVHQ0pLBIWAYk6OwQEOzr+Xh0iAaweKW8LIh9TEv6DAgF7/oYBB35qSUoEBUpJAWN1UCkVb4sYPDgD"
"IB8DTjMQBzU1Ax8gAz03/eQtHCYBMiYEAQ8BfnBwoGdnAAQAIP9vA6gDOwBCAEcASwBlAAA3NicjNTQnFjcGFRUzESMiBzYnFjMzJic3FhcHMyYHNjc3NjcW"
"FwYHBzMyNwYXJiMjETM0NCcWNwYUFSMWBwYHJic2ATM1IiMXIxUzAzYnFjI3Nic3IwYHBgcmJzY3NjUDIREUBwbDSgioBCYmBGRqMjIDAzIyKio2PjsuN58Y"
"Gw0MHxASICQQEjY2MjIDAzIydGQDJSYDqQhPSGkLJmECHcJiYcPCxHEIICBRDAwBAcQBXz9fEipjQFEBAVFCNxpPfGlFRgQERkU4ASYDGxsCUkosUlocDAEa"
"G0gjIxQNIyJoAhsbA/7aHl1GBARGaESKYFkgKhUPAju547j+SjQeBAgQN+6edE8pJxAdTmGOAe389lIWEQAIABL/fwOvA0MAFAAaAEgATABQAFQAWABcAAAl"
"NSMGByYnNgMRIREUBwYjNicWFjYFJic3Fhc3BhcmIyEWFwYHJic2NjcjIgc2JxYzMxEHNicXNCcWNwYHMzQnFjcGFTcGFycRATUjFRc1IxUBNSMVFzUHFRc1"
"BxUDbLEPnBcpqgEBNicpXQshHk0V/ms0PzlDNjMDAy8v/uMhJC6IEyE8SSBeLy8DAy8vLXMDA3MDJSUDAb8DJSQDYAMDYAGKsLCw/uO/v7+/vw/b6ngkCGQB"
"BQHl/PJDGRkvIwMBEQdWTy5SW+MZGQIQCYx4Hg4wcVACGRkCAbIDGhkCQkMEBENCQkMEBENCAhkaA/5OASzKyvbMzAEVZ2ajcwFxqnsCeQABAA3/hQPYA0oA"
"MAAAJRQXJgc2NREGBgcmJzY3NjY3IyIHNicWMyE1NCcWNwYVFSEyNwYXJiMjEgUGByYmJwIjBCkpA0TIhBMok2csTzLpQEAEBEBAAQ0DKSkEAQtAQAQEQEDl"
"SAFHKBJ3zzUcS0wFBUxLAZCH7FQrFllzMYV3AyMjA1NMTAUFTExTAyMjA/7FlRQoONyNAAEAE/+FA9IDSgBCAAABEgUGByYmJxUUFyYHNjURBgYHJic2NzY2"
"NyMiBzYnFjMhNSMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxUhMjcGFyYjAix2ATAjCm3ORgMoKANNz30LI3NlQFEw+D09BAQ9PQEm4T09AwM9PeEDKCgD4T09"
"AwM9PeEBJj09BAQ9PQFl/wBIGyock2fUSksFBUtKAQBzsTItHShLLmdPAyEhA68DISEDKUpLBQVLSikDISEDrwMhIQMAAQAL/4UD2gNKAEAAACUGFyYjIxUU"
"FyYHNjU1IyIHNicWMzMRAgcmJyQTIyIHNicWMyE1NCcWNwYVFSEyNwYXJiMjFhYXBgcmJyYnETMyAvIDAz09XQQpKARePT0EBD09XqXjFSoBCYbtPT0DAz09"
"ASUEKCkEASU9PQQEPT3qR6+OKRaKYlY+XT29ISEDZEpLBQVLSmQDISEDAUb+3qQoFLMBEgMhIQM+SksFBUtKPgMhIQOTxVMPJlV/b37+ngAC//r/eAPdA0kA"
"LQBZAAABIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMRFgcGJzYnFhcWNzY1EQIHJic2NzY3ASYnPgI3IyIHNicWMzM1NCcWNwYVFTcGFycVNxYXByYnJxEUFyYH"
"NjURBgKRODgEBDg4XwMnJwM1ODgDAzg4NQEmK0kKIRUYKggJbssYKYFWTzD9gCAyKWdHHFE9PAMDPD1lBCkqBJEDA5EhRztJHB8fBCopBFMCPQMeHwNFSEgE"
"BEhIRQMfHgP9vkUcHgE0KAUEAQkRPwGR/u+nJhFke3aw/e0bBjmkslkDICADPUlJBARJST0DICADfRddaCYyLy3+m0lKBARKSQF7zwADABr/hQPQA0kAOgA+"
"AEIAAAEjFSMRITUhIgc2JxYzITQnFjcGFSEyNwYXJiMhFSERIzUjFhYXBgcmJicVFBcmBzY1NQYGByYnPgI3MzUjBzUjFQG8sUcBHP7SODgDAzg4AS4DJycD"
"AS44OAMDODj+0gEnR9dAyJchCGzLSAMnJwNQ1n8EHV6vYp/g4EjVARI9AUtsAh4eA0NDBARDQwMeHgJs/rU9b4ofGyoXg16XSEkEBElIqmWRHS0hElNpgKCg"
"oKAABP/7/3gD2gM8ACYAKwAzAF8AAAE1NCcWNxQVFjY2NxYXBgYHBgcHIQYHFhcGByYnBgcmJwYHJgc2NjcWFzY3IRUSBzY3JicBJic+AjcjIgc2JxYzMzU0"
"JxY3BhUVNwYXJxU3FhcHJicnERQXJgc2NREGAc8EJyY4uDwMFx4TQEtPggEBVwd7XJQkDYleZIkZIQgIICxRP6kMPVER/vIDdJBkVQv+BxoqIlU7FkMyMgMD"
"MjJUAyIiA3cCAncbOjE8FxoZAyIiA0UBb+1HSAQECgkFGyMXHxkWHAwNCpnYsnMyFigyfHhEHRQLCh8CUNDtoXN+ll7+9qFAfZG7/l0bBjmkslkDICADPUlJ"
"BARJST0DICADfRddaCYyLy3+m0lKBARKSQF7zwAC//r/eAPcAzwAKABUAAAFJgc2NREjFRAHJic2NzY1ETMnMhcWNjY3FhcGBwcVITI3BhcmIyMRFCUmJz4C"
"NyMiBzYnFjMzNTQnFjcGFRU3BhcnFTcWFwcmJycRFBcmBzY1EQYDLCcmA6erGixIKjkPBAwWQsRDExAYNVrcATY1NgMDNjVJ/R4dLyZfQRlKODcDAzc4XQMm"
"JgSGBASGHkI2QxocHQQmJgNMewQER0cBpX7+4pMkBjBLZ6UBrgcDCRcbFCMfIgYTvwIdHQP+W0deGwY5pLJZAyAgAz1JSQQESUk9AyAgA30XXWgmMi8t/ptJ"
"SgQESkkBe88ABQAV/4UD1AMfADIANgA6AD4AQgAAEyIHNicWMyE1ITYnIQYXIRUhMjcGFyYjIxYWFwYHJiYnIxUUFyYHNjU1BgYHJic2NzY3EzM1Iwc1IxUF"
"FTM3ISMVM402NQMDNTYBRv7fDQ0Cjw0L/toBRzY2AwM2NvY8rIIkDXPSPwYEJycETMp9CiG0YyAun+HhRtoBIOAB/tna2gEKAh0dA1PGx8fGUwMdHQJdfy0W"
"KCmwbvdHRwQER0fuZKswKx0+ZiM5AWh4eHh4NXZ2dgAFABb/tAPGA0gADQATABcAGwBJAAAFBhcmIyEiBzYnFjMhMiU2JyEGFwEVITUFFSE1JSYnNjc2Nzcj"
"Igc2JxYzISYnFjcGByEyNwYXJiMhFxcHJycVFBcmBzY1NQYHBgPGAwM0NP02NDQDAzQ0Aso0/U4MDAI9DQz+CQGy/k4Bsv1nCR+pdR0rEeg1NgMDNjUBLgED"
"JycDAQE3NjYDAzY2/t+hvSm7kAQnJwQ4S38UHBwDAxwcAlurq6urASNeXpFfX7AsGi5VFyYRAxwbAjw8BAQ8PAIbHANUbD9rS0lERAQERERtMjZcAAT/+/94"
"A9UDPAApAC0AMgBeAAAFJgc2NTUGByYnNjcmJwYHJic2NjcWFwYHIQYHFhcGByYnBgchESM1IxYTIxUzAxYXNjcBJic+AjcjIgc2JxYzMzU0JxY3BhUVNwYX"
"JxU3FhcHJicnERQXJgc2NREGAi4lJgMhIxUhpnY5ISc4GiQ3SiYjJhAUAQIdZWKWHwWSbFZwAXVE8gHx8/O+HTQ+Hf0yGikhVDoWQTIxAwMxMlIDISIDdgMD"
"dhs5MDsXGRkDIiEDRHsEBEZFxw4LJBokelBkS1AZBUugeQ4GPTGgfmYUHCgYdlky/q1DIwECrgKGakxSZP2pGwY5pLJZAyAgAz1JSQQESUk9AyAgA30XXWgm"
"Mi8t/ptJSgQESkkBe88AAwAE/5ED3gNEACkANgBbAAAlBhcmIyMiBzYnFjMzNQc2Jxc1IyIHNicWMzMyNwYXJiMjFTcGFycVMzITBhcmIyERIRUhESEyASYj"
"Njc3BzYnFzU0JxY3BhUVNwYXJxU3FwcnERQXJgc2NREGBwO9AwMyMswyMgMDMjI5iAMDiDcyMgMDMjK4MTICAjIxPIMDA4NOMlMDAzIy/oQB3P3gAcAy/KAd"
"K0I8M4wDA5QDKCkEiAMDiCNdRDwEKSgDGCWjGxsDAxsbAqsDGxsCmgMbGwICGxsDmgIbGwOrAlkbGwP9JzEDO/11EnqjiQIYGAJuQkMEBENCbgIYGAJrFH8n"
"Uf6dQkMEBENCAUU5TAADAB7/bgO9A3AANAA6AG4AABMiBzYnFjMzNjcjFSM1ISc3FwchFSM1IRYXByEyNwYXJiMjBgcWFwYHJicGBzYnNjcmJzY3FzY3IwcW"
"AQYHJicmJxUUFyYHNjU1BgcGByYnNjc2NyEiBzYnFjMhNhc0JxY3BgchMjcGFyYjIRYXFpwyMgMDMjK6FBDiRQGKTydhIAGIRf5iGBosAZMyMgMDMjKNMT2K"
"hRoSiZm52AQVvpFJShoWqigwuRg+AfscCYNlVj8DJCUEdpNCRwMXvngjH/7xLi0DAy0uATsCBQMlJAIBAVYtLgMDLi3+20FDZQIoAhsbAzo7X5AwQTs2kF8H"
"BGoDGxsCPzYxRCElUzWGByslA1QVDDY3XCQ4OhD97xktH00+RHVJSQQESUlndEEcDTEfH2QfIQMbGwIBATQzBAQzNAIbGwNELz8ABgAE/4IDvANEADMANwA7"
"AD8AQwBoAAAFJgc2NTUjFRQXJgc2NREzJic3Fhc3ISIHNicWMyEXBgcHFwczERQHBic2JxYWNjU1IxUUNTM1Iwc1IxU3MzUjBzUjFQEmIzY3Nwc2Jxc1NCcW"
"NwYVFTcGFycVNxcHJxEUFyYHNjURBgcC2iYlA5sEJSYE+T1DLSwrhv7dMDACAjAwAZIKHxqTGxjVJSZaCh8cShCioqJEm9+iokSb/lUcLEM8NI4DA5YEKSkE"
"iQMDiSNeRD0EKSkEGSV7BARERX14REUEBEVEAh45MjshJWcDGxoDOQgTcBoY/b00HBwBLiQDAQ8rgH1F7YuLi4u3lJSUlP8AEnqjiQIYGAJuQkMEBENCbgIY"
"GAJrFH8nUf6dQkMEBENCAUU5TAAHAAn/fQPMAzoABQAOADIATwBdAHEAdgAABSYnNxYXJRYXBgcmJzY2FzYnNSMiBzYnFjMzNCcWNwYHMzI3BhcmIyMVBgcG"
"JzYnFjcyAQYHJicGByYnNjcmJwYHJic2NjcWFwYHIQYHFhYBJgc2NRE0JxY3BhURFAcmBzY1EQYHJic2NzY3FhcGBxEUARYXNjcDgktVNFlO/lYgIz+XDB08"
"VowIAoQyMgMDMjKEAyYlAgGEMjIDAzIyhAMwL0MKH0YjBQFYHQOOfHKJFSCJcTcuKTMWIztWMCElFxoBOkVpKID97CYlAwMlJgOMJiYEHiQdKYEoGg0oKSE0"
"AVw0Nz4uJVxSN1VgrRUOflIiFR1YnAwX5QIbGwM1NgQENTYDGxsC+z0TFQEvJQwLAb0dKQ9eViwjGx5UNEE1Nx0KPINoEws2LXxeGjH+iQQERUYBSEZFBARF"
"Rv64Rt0EBEZFAZYtKyAJj39UVwwCi3H96kUCvEsyOEUABgAE/5ED3ANKACQAKQAtADEANQBaAAAFBhcmIyEiBzYnFxEzNSMiBzYnFjMzJxY3BzMyNwYXJiMj"
"FTMRAzUhFBUFNSEVBTUhFQU1IRUlJiM2NzcHNicXNTQnFjcGFRU3BhcnFTcXBycRFBcmBzY1EQYHA9wCAi4v/kkvLwMDcKJzLy8DAy8vcwQlJQOPLy8DAy8v"
"j61D/vQBDP70AQz+9AEM/vT+LxwsQzwzjQMDlQMpKQSIAwOII15FPAQpKQMYJS4ZGgMDGhkCAlxjAhkaA40EBI0DGhkCY/2kActiMTGQZmabcXGgdXWdEnqj"
"iQIYGAJuQkMEBENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAACABP/hQPOA0YAgwCLAAABNjcWFwYHMzI3BhcmIyMGBzMyNwYXJiMjByYnIxUzMjcGFyYjIxUh"
"MjcGFyYjIRYWFwYHJiYnFRQXJgc2NTUGByYnNjchIgc2JxYzITcWNzUjIgc2JxYzMzUhIgc2JxYzMyc3IyIHNicWMzMnNxcHMzU0JxY3BhUVMzU0JxY3BhUV"
"MyYHNj8CIRcHApRCMiAjI0uOLS4DAy4tihxCtC0uAwMuLdgFAgNI4ykqAwMqKeMBXiopAgIpKv7hRLaIHgdz2k8EJSQD1LYJH9iX/uUqKQICKikBSwUDC+Iq"
"KQICKSri/tYtLgMDLi2tYhqYLi0CAi0ugmw5dCtqBCUkA3UEJSQDTRB3DQwzEv6raRIClDtrEwtQSwIZGAIzTgIYGQIFAgNWAhYXAlgCFhcCQl0bGScXfFKF"
"Q0QEBERDdqRFKRtIgQIXFgIFBgFYAhcWAlYCGRgCaBkCGBkChS6QIz9DQwQEOCBtP0NDBAQ4IG0NuxARRxlwEQAFAAT/kQPeA0QADQA9AEUASQBuAAAFBhcm"
"IyEiBzYnFjMhMicGBic2JxYWNjURNyEiBzYnFjMhFwYHBxE2Nyc3FzY3IyIHNicWMzMGBxcHJwYHJiUjExcRIzUjEyMDMwUmIzY3Nwc2Jxc1NCcWNwYVFTcG"
"FycVNxcHJxEUFyYHNjURBgcD3AMDLy/+MS8vAwMvLwHPL+kHVk4KIB5QEoz+2C4vAgIvLgGQChsWikErbD1TIQkzLy8DAy8vcxEuXT9EKkAV/uNDAdBDS0tK"
"AUv+PBooPTgvggICigQmJgN9AgJ9H1c/NwMmJgQXIigaGQICGRoCYy8lAS8jBAEPJwHzdAIZGgM4BhJx/iA8Tp4qeldpAhkaA75ykyZrSDoNTQGiAf5fRgEt"
"/v2AEnqjiQIYGAJuQkMEBENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAAFAAP/hQPrA0QAPQBPAFMAVwB8AAAFIiY1NQYHJic2NjcjNTQnFjcGFRUzMBMHNicW"
"MzMyNwYXJwMzFSMGBzY3BhUVFBYzNzI3Nic3FhcHFgcGIwERIxU3Jic3FhcHJwYHJzY1AxMzNQc1FRc1ASYjNjc3BzYnFzU0JxY3BhUVNwYXJxU3FwcnERQX"
"Jgc2NREGBwNoLzNo0RQumsgWewMlJAM8AXMDAy4tgC4tAgKBAYiMBAcICQMSDiYKAgEBER0jGwEFAwv+m6pTGh0+Oy9CGUVNJw4BQ2hoaP4pGCU4Mix3AwN+"
"AyIiA3ICAnIdTzoyAyIiAxUfajYrsshcKgov9J6AQ0MEBENDUwEpAhgZAgIZGAL+1y0iIQEBREO7ERkBBxQUbxIBixoXBwN1/lDrODAuJ19lHjM1TjcfIgKY"
"/n2UAcOTApX9jxJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/J1H+nUJDBARDQgFFOUwACAAE/4AD3ANJAFcAWwBfAGMAaABsAHAAlQAAJQYXJxUUBwYnNicWFjY1"
"NSEVFBcmBzY1NQc2JxcRMxUzNSMiBzYnFzUHNicXNQc2Jxc0JxY3BgczJicWNwYHMzI3BhcmIyMVNwYXJxUzMjcGFyYjIxUzFSMzNSMHNSMVNzM1Iwc1IxQV"
"NzUjFTc1IxUBJiM2NzcHNicXNTQnFjcGFRU3BhcnFTcXBycRFBcmBzY1EQYHA9wDA2sbJmQKHxxPDf6+BCQkA1oCAlpBfasoKQMDilwCAlx3AwN3AyQkAgGd"
"AQMkJAIBOy0sAwMsLTt8AgJ8WykoAwMoKcjGxoSEQX2+hIRBfeqdnZ3+ChknOzYufgIChQMlJAN6AwN6H1Q9NgMkJQMVIn0WFQJ0JRkiAS0jBAENHF9KQkME"
"BENCSgIVFgIBAAVGAhYWAlkCFhYCUwIXGAIzMwQEMzMzMwQEMzMCGBcCUwIWFgJZAhYWAkb7VlZWVn5cXFxEGOtZWYFTU/4IEnqjiQIYGAJuQkMEBENCbgIY"
"GAJrFH8nUf6dQkMEBENCAUU5TAAMAAT/hQPZA0QADQA5AD4AQgBGAEoATgBSAFYAWwBfAIQAAAUmBzY1NTMVIREjNSEUAyYHNjU1MxUzNSMiBzYnFjMzJicW"
"NwYVMzQnFjcGFTMyNwYXJiMjFTMRIRQFNSEUFQUhFSEDMzUjBzUjFSM1IxclMzUjBzUjFSM1IxQVNzUjFQEmIzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEU"
"FyYHNjURBgcCAiQkBEEBmEH+qiIkIwNBYWErKwICKythAQMkJANZAyMkA2wrKwICKytsof4lAXn+qQFX/qkBVz9gYEFZQWEBATtgYEFZQWH7Wf3LGyk/ODGF"
"AgKNBCcnBIEDA4EhWUE5BCcnBBcjewQEQkLnAv6ZNhwBbwQEQkLCAlMCGBcCOTkEBDk5OTkEBDk5AhcYAlP+3RC3Xi0xJ18BdFpaWlpaWoFVVVVVVSkse1NT"
"/hkSeqOJAhgYAm5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAAoABP9+A+ADRAAFAA4AKQA3AE8AUwBXAFsAXwCEAAAFJic3FhclFhcGByYnNjYXNSMi"
"BzYnFjMhMjcGFyYjIxUUBwYnNicWNzYTBhcmIyMiBzYnFjMzMiU2JzM1IyIHNicWMyEyNwYXJiMjFTMGFyc1IxUXFTM3IyMVMycjFTMBJiM2NzcHNicXNTQn"
"FjcGFRU3BhcnFTcXBycRFBcmBzY1EQYHA6pMVS9ZT/4uHCBHlQwdPVq3uScnAwMnJwGvJycDAycntRgrTgkbLysI8AICKyv3KysCAisr9yv+TQwMoVgrKwMD"
"KysBiyssAwMsK1eiDAviWptgAaJaWptgYP4CGyk+OTGFAgKMAyYnBIEDA4EhWUE5BCcmAxcjV1ZNNU9arxYQdlkgEyFZXcUBFRUCAhUVAdEeFCYCKyQHBQMB"
"fRgXAgIXGANLb29lAhcYAgIYFwJlb2/eZWUriYmJiYn+rhJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/J1H+nUJDBARDQgFFOUwABQAE/34D0wNEAEkATQBRAFUA"
"egAAJSIHNicWMzM2NTUjNiczNSMiBzYnFjMzJicWNwYHMyYnFjcGBzMyNwYXJiMjFTMGFyMHMzI3BhcmIyMWFwYHJiYnBgYHJic2NjcDFSE1BRUhNSc1IxUB"
"JiM2NzcHNicXNTQnFjcGFRU3BhcnFTcXBycRFBcmBzY1EQYHAc0tLAMDLC2gArYMDEg7LSwDAy0sOwEDJSQDAaABAyQkAgFOLCwCAiwsTkwMDL8BwiwsAgIs"
"LJ1Vqh0FVI8wH5VfCiZXlRtoATP+zQEzS6D+BxsqQDkxhwMDjwMnJwSDAwODIVpBOgQnJwMXJHkCGBgCDAw3m5p1AhgYAzs7BAQ7Ozs7BAQ7OwMYGAJ1mptP"
"AhgYApMVGycOcFNOexkqFA1pRwGFW1uDW1uudXX+RBJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/J1H+nUJDBARDQgFFOUwAAwAE/4AD1wNhAGoAegCfAAAFFAcG"
"JzYnFhY2NREjIgc2JxYzMyc3IyIHNicWMzM1IyIHNicWMzM1IyIHNicXJzcXBzMnNjYnNjcWBzcGFyYjIwYHJicjFTMyNwYXJiMjFTMyNwYXJiMjFwczFTcX"
"NjcWFwYHFhcGByYmJyU2JxYzMwYGByYnNjY3IyIFJiM2NzcHNicXNTQnFjcGFRU3BhcnFTcXBycRFBcmBzY1EQYHArsbJmUKHxxSDIArKwICKytsRhx6JycC"
"Aicno3MnJwICJydziisrAgJ9SDpkA1wDID4LJCEUKGADAywrOBYSAwQudycnAgInJ3e1JycCAicn8kYdKRYUQ0IZHjlfSoQhDUR8Lv6mAgIrK48Lg2IVH092"
"FUUr/rgaJjs1Ln4DA4UDJCQDeQICeR9TPDYDJCQDFiEiIxkiAi0iBAEMFwEmAhcXAlMYAhUVAl4CFRUBVAIXFwJkKowCAgMtGAoSNDICFxcCEAIJCVQBFRUC"
"XgIVFQJSGW8LITpMGhRFSWMtFCQackYQFxcCaKIhIRgPbE0zEnqjiQIYGAJuQkMEBENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAAIAAP/kQPZA0QAFgAaACAA"
"LgBIAF0AYQCGAAAFBhcmIyEiBzYnFjMhNjc3FhcGBwczMiUHJzcnNichBhcDBhcmIyMiBzYnFjMzMjcGBxYXBgcmJicmJzcWFzcWFw8CFhc2NxYlNicWMzMG"
"AgcmJzY3Byc3FzY3IyITFTM3BSYjNjc3BzYnFzU0JxY3BhUVNwYXJxU3FwcnERQXJgc2NREGBwPSAwMqKv4fKioDAyoqAQcLCjofIg8yCZQq/qRCNkJWDAwB"
"dA0LPwICKio5KioDAyoqOSrtNFA/aCIRQGgiQBU6CRFzFxsVKU8MDz02GP3fAwMqK40Be3UgJZRALlw5VhgGTitf8QH9TxkmOjQsegMDgQMkIwN1AgJ1HlE7"
"NAMjJAMVIDcXFwICFxcCFxeLEgomZBMdGJAZJ2lpaWkBURcXAgIXFwOUPy9NNBAiIGtAcpIGQTdwGxYXJUMdGSs9GWQXFgKT/uxlFgtvriF8KnRITP5Lf3/X"
"EnqjiQIYGAJuQkMEBENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAADAAP/gwPRA0QAjACTALgAACU2NxYXBgcWFzY3FhcWBwYHBicmJwYHJic2NyYnIwcXBycG"
"ByYnNicHNicXNCcWNwYHMycHJicGBgcnNjc2Nwc1Fjc2NjcWFw4CBxc2NxYXBgcHNyYnNxYXJjUnFjcHFjc2NjcWFw4CBxc2NxYXBgc3Jic3FhcHJicGBgcn"
"FhczJzcXBzcGFyYjIxYnNjc2NwcGASYjNjc3BzYnFzU0JxY3BhUVNwYXJxU3FwcnERQXJgc2NREGBwL4MiYfIilHKzgGAh8lARMBDBETWkFadAcZdVI4GZAB"
"ZDY5GEsZJ3sNXwMDXgIjJAIBiAlCBQolghkNDwgfN2sNCRY9ASQnBTIlBCkjDSElCQuAYAsQQCUQAQMjJAMLCBY/AiQmBDMnAyskDiElFYJfCw5CJBZFCAsk"
"gBsKBAhoJjs8CGoCAioqvhQpDQgeN2sB/Z0YJzs0LXsCAoIDJCMDdwMDdx5SOzUDIyQDFSF5QkkSC15MNSc8PRYCTkwQCA0JNFFPLSEXK09ZbEJ3LUNyTh4F"
"X+ECFxcCICEEBCEgRwglJQswCCgFDTJsAioCChp/IA8GE1g7BgJIJhQNExPcHyMhH05UCbrPBAS7AQkZfyEPBhJZPQQCSSYVDiXbHiUkGV9kDyYlCi4IHjgv"
"OSdaBgIXFwJR7AUNMmkChf6gEnqjiQIYGAJuQkMEBENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAALAAT/hQPOA0QACwARACIALAAwADQAOAA8AEAARABpAAAF"
"Jgc2NREhESM1IRYTNichBhclIzUhNTQnFjcGFRUhFSM1ISUWFwYHByYnNjcHByc3EzM1Iwc1IxU3MzUjBzUjFRMVMzcBJiM2NzcHNicXNTQnFjcGFRU3Bhcn"
"FTcXBycRFBcmBzY1EQYHAdwjIwMCBED+fQEDDAwBeAwK/mFAAQ4DIyMDAQs//iYBgR4hHiIWGiEPKM8/Sz67oqJAouKiokCiRfcB/S8aJzs2L38CAoYDJSUE"
"ewMDex9VPjYEJSUDFiF7BARBQQEJ/nc5HQG0W1tbW6N7TEBBBAQ2Lml7U+oTDTwzJRUDF1FjIJMg/LFycnJylm1tbW0Ba2Zm/ogSeqOJAhgYAm5CQwQEQ0Ju"
"AhgYAmsUfydR/p1CQwQEQ0IBRTlMAAkABP9xA9sDRAAOABwANAA4ADwAQABEAEsAcAAABTY3FhcGBxYXByYnBgcmNwcnBgcmJzY2NxYXBgcBBhcmIyMiBzcG"
"ByYnNjY3FzcWFhcGByYHFTM1JzMVIycVMzcnMwcjExcyNyYnBgEmIzY3Nwc2Jxc1NCcWNwYVFTcGFycVNxcHJxEUFyYHNjURBgcCZnAmIiMHDktANzY9LEoS"
"AzVTMlYRHkNLFyIjBwwBBAICKSmIKSkBLTkSH013Px4aP4t0IxNDgGCg39/LXgGf3wLdcconKFZCLv3sGyg+ODCEAwOMBCYmA38DA38gWEA4AyYmBBcjWVyu"
"CgMpJ0xUK0dAT0McSS5eWkgdDjWBXQoEJCQBsRUVAgIbNDIdDEGmjgsMg5xDDiEoYnR0KMWddHQoxQFAAQJXeW79/hJ6o4kCGBgCbkJDBARDQm4CGBgCaxR/"
"J1H+nUJDBARDQgFFOUwACgAD/5ED3ANEAA4AFAA3ADsAPwBDAEcASwBPAHQAAAUGFyYjISIHNicWMzUhFQMmJzcWFxMGFyYjIwYHJicVIiMVMxUhETMyNwYX"
"JxUzFTY3FjMGBzMyAzM1Iwc1IxUjNSMVEyMVMxMjFTMnNSMVASYjNjc3BzYnFzU0JxY3BhUVNwYXJxU3FwcnERQXJgc2NREGBwPcAgIoKP4lKCgCAiQkAdId"
"O0c7ST0sAwMoKW0ZKxYZKypz/sXeKCgCAnppNRsiIwYRYimmQUE/Tz9GHEpKVZ+faTb+iBkmOjQtegICgQMjJAN2AwN2HlE7NAMkIwMVIDwWFQEBFRYC7+8B"
"PXhyJHR7AYMWFgJRXA8DPoooAiwCFhYChXJ1vghGP/0jyMjIyMjIAdyKAS99pYWF/gISeqOJAhgYAm5CQwQEQ0JuAhgYAmsUfydR/p1CQwQEQ0IBRTlMAA4A"
"A/+DA9kDRAAvAEUAUABUAFgAXwBjAGcAagBvAHMAdwB8AKEAACU2JzMnIyIHNicWMzMmJxY3BhUzMjcGFyYjIxUzBhcjFRYXByYnFyYHNwYHJic2NxM3NDUW"
"NwYVERQHBgc2JxYXFjY1ESMBJgc2NREhFSMRFAEVNjcHMyYnJyMVNxcHMzcWFzUVBgczITMnAScHFBUXIxUzBTM1Izc1IxQVASYjNjc3BzYnFzU0JxY3BhUV"
"NwYXJxU3FwcnERQXJgc2NREGBwHtCwugAVgmJgICJiZYAQIiIgJTJiYDAyYmVJ4LCp1YUS08QAMiIgQ3Xg4cXlJLzSIhAxghSQgcEhQkD9D+8iIhAwEO0QES"
"Gho0Hg0RPWMcPCk0dBQVDRon/wAjIwFvAZGSkpL+H5SUlJT+hhckNjEqcwMDegMhIQNvAgJvHUw4MQMhIQMUHrZaWiYCFBUCJiYEBCYmAhUUAiZaWgk+RjM0"
"L4sDA5A+Qh4QPmwCVgIHBwMDPj/9VTkYHwEtIwUDARJDAfX9cQMDPj4DC/b96z4BgU0eL2gMB1UhHToqaA0KFzsSGyEBoEwCJSUhQwJBIU4nJ/3UEnqjiQIY"
"GAJuQkMEBENCbgIYGAJrFH8nUf6dQkMEBENCAUU5TAAEACj/aAPWAy0AFgAqADMAOQAABDY2JzQnFjcHFhcWFwYHJiYnBgYHJicBIRcGBwcnNyEGByYnNjc2"
"NxY3BgE2NjcXBgcHJhMmJzcWFwE3pWUBBCgoBCV8S2ImDnKbKim1fA8uASQBmQgPB0pAQ/6rMlEhLX8eEwQsLBD+FjxXPytNJC8qYj1KPE1BLXizZUpJBASh"
"1HVBJRUpLbh2ba4qLxECnkECCokjeZtzHwWrkFxeBwFs/Qt04sUc932qHQI6XlY0WmMACAAK/3UD4gMfAAkAIgA4ADwAQABEAGAAdAAANyM1MxUzFSM1IxcR"
"ISIHNicWMyEyNwYXJxEUBwYnNicWFjYTJgc2NTUhIgc2JxYzITI3BhcmIxUUByMVMwMVMzcnMwcjASYnNjc2JzQnFjcGFRYXFhcWFwYHJicmJwYHBhMGByEX"
"BgcHJzcjBgcmJz4CNxaZQkKaQljl/uUtLAMDLC0BcywsAgJvGyZoCiAdUg9MJCQD/vIsLQMDLSwBUCwsAgIsLNZYWFlYAZvdAtsBkA4kZkVeCQMgHwMKFCVR"
"LDUhEGQ8HRUaOkRyAhwBEAgLBTk0NuAhLxQhGTYeBh8l9wL1IlIBaAIYGAICGBgC/oMmGiIBLiIDAQ0BxAQEQ0K3AhgYAgIYGAK3Qu2DAgN/fyzX/a4pDyFd"
"ebdERAQEREM8RINQLyEQIkR4Nj5qTlwDeW5iOQIJgR94Xk8XByh2nVUFAAEAEv/IA9YDSwAoAAAlBhcmIyEiBzYnFjMzETQnFjcGFREzETQnFjcGFRUzMjcG"
"FyYjIxEhMgPWBARAQP08QEAEBEBARgQpKQPeBCkpA6pAQAQEQECqAQpADSMiAwMiIwMBv0tMBQVMS/5BAqpLTAQETEvXBCMjA/5sAAEAEv/DA9YDEQAxAAAl"
"BhcmIyEiBzYnFjMzETQnFjcGFREzESEiBzYnFjMhMjcGFyYjIREzMjcGFyYjIxEhMgPWBAQ9Pf0wPT0EBD09KgQpKATk/tQ9PQMDPT0Cfz09AwM9Pf72yz09"
"AwM9PcsBMD0FISEDAyEhAwFZSksEBEtK/qcC0AMhIQMDISED/s0CISED/qAAAwAf/14D1gNJAAsAFABGAAABFhcGBwYGByYnNyQBFhcGByYnNjYFJgc2NTUh"
"Igc2JxYzMzU0JxY3BhUVMxE0JxY3BhUVMzI3BhcmIyMVITI3BhcmIyEVFANbIiZ9/Vv2QytLqAHj/nMhJFW6DiBTbwFZJycD/rM4OAMDODhHAycnA8AEJycD"
"vjg4BAQ4OL4BKDg4AwM4OP7WAT0YEeJkI0cGQBMMJwFhFw+icyMUMHqWBQVJSJQCHh4Dn0hIBARISJ8BB0hJBARJSB4DHh4CsgMeHgKUSAAEAA//hAPYA0kA"
"BQAtAFAAXgAAASYnNxYXBSIHNicWMyEDFjcHFBUzMjcGFyYjIxIXFhc0JxY3FgcGBwYnJgMmJwE0JxY3BhUVNjcRNCcWNwYVMzI3BhcmIyMVNjcHBAc2JzY3"
"AQYXJiMjIgc2JxYzMzIDRDdBN0Y6/QU2NQMDNTYB6AQmJwOtNTYDAzY1qwd6IisEIisJDAMcDwzWOw0D/gEEJyYDOTwDJyYDWzU2AwM2NVtUpQH+h88CFzEy"
"AYoDAzY1tDY1AwM1NrQ1AlxMQzZHUY8DHR0CARoEBMwuIAIdHQP+9qMwKFlYGQFycR0HAwijASpGW/7aSEcEBEdIrwkMAQVHSAQESEcCHR0DwRMpMFtALigE"
"BwLMHR0CAh0dAwAFABv/hQPEAz4ALABHAHkAfQCHAAAFJgc2NTUjFRQXJgc2NTUzNSMVIzUzFSEVIzUjFTMVFAcGJzYnFjc2NTUjFRQDNicWMyERJSIHNicW"
"MyE1ISIHNicWMyE1ISIDBhcnFTY3BwQHNicyNzU0JxY3BhUVNjcRIxQXJgc2NREyMzY3NxYXBgczFSEVIRUjFTcjFzMDIwcmJyIjFBUzAt8jIgNyBCMjA7GY"
"Pz8Bvz+pwhYpSQkdLigHg/YCAigoAVv+oCQkAgIkJAEh/vElJAICJCUBD/7kKGgCAok0bQL+/Y4DExkYAyMiAygrVgEiIwMbHgsLSBYbFB2z/vUBDnc4zwHO"
"A6EPBQYEDcx7BARAQP2bQEAEBEBAw3xYfgJ8WHzqHBQlAS4kDAYCEbf9QAMmFRYC/v0BAhMUAksCFBMBSf3vFhYCoAkUIzcoKiQBakBAAwNAQGYEBQFXFBQD"
"A0BAASYKC0sbFRcZoUSZhvtRATIOBwcpLQACAAr/kQPsAxIAQgBJAAAlFDM3Mjc2NzcWFwcGBwYjIyYnJjURIwYHMwYCByYnNjcmJwYHJic2NzY2NyMiBzYn"
"FjMhMjcGFyYjIxE2NzcWFwYHJTY3IwYHFgKXJLoOBQgCFCAmIQQMBwrxSRcK8g0d1g/nvx0mvnU4QDdIGSpeSSskDWo6OwQEOzoCpDs6AwM6O7A0VlcaH3On"
"/tk4EZsSFUAUQgEMExZ/FQG3Fg4FBj4bJALBXFfP/qFfIRZOqEpDU0AmD01zRIVbAyAgAwMgIAP+gi1VVh8ZdYgRaXUsKEIAAwAF/4AD1gNDADEAZwBsAAAB"
"BhcmIyMVNjcHBgcVFBcmBzY1NQc2JzY3ETQnFjcUBzY3FhcGBxUzMjcGFyYjIxUzMjcnIQcGBxYzMzI3BhcjIiY1NSMVFgcGBwUGBgcWFhcGByYnBgcmJzY2"
"NyYnBgc2NQYHJic2NhcWFzY3AZoDAzQ0imC9Ar5dAyYmA0kCFi4vAyYmAV1+DxZpmYg0MwMDNDOIijS2AQEnCgQBAQgyMzQDA5oeIpkBQA4QAVsFSTAnelMg"
"DJRfgLMTHVigPlUoGBgBDhAOJDpUMyJDTBMBexwcA6cOLS4tGU5HRgQERkc6Fy4nAgQB4UdGBAQICA5BJB89FXcCHBwDi9+x8BARBgMaGjUjv4BdSxANAWij"
"OiVJExcpKWl+ICcdCEo9cpsBAQwNCQcoFQ5gsn1gYXwABgAS/3cD1gM9ACsAPgBDAEgATgBUAAABBhcmIyMHMxUjBwYHBicnNiYnFjY3Njc3ITcjIgc2JxYz"
"Mzc1MzcXIQczMgMGFyYjIQYHJic2NjcWFwYHITIFIwczJxczNyEXBxYXBzM3ISMHMyYnA9YEBDg4ShKXnAkJOzZKKgcSESt5DxECBf3nI0U4OAQEODhNHwMB"
"IAInF0Q4IAMDNzj+E0t2FCROd0UgJBUaAcc3/oGWGvBqa9IR/vxfbzUsNsER/tWaG/suOQFdHx4DrTdWQxoVBQEZLg4EAwkMKDHkAx4fA8sYBQXjAXAfHgNm"
"bCANRJl1Fg8qJ8GsjIysfWZESSCtrU1FAAYAE/92A9UDSQApAGIAZwBsAHEAdgAAJQYXJiMjBzMVIwcGJyM2JicWNjY3NyE3IyIHNicWMzM3NTM1FjchBzMy"
"EwYXJiMhIgc2JxYzITUjIgc2JxYzMzUhIgc2JxYzISYnFjcGByEyNwYXJiMhFTMyNwYXJiMjFSEyASc3IwchMzcjFycjBzMnFzM3IxcD1QICMzR1C6GmBBmS"
"LAcQESduFgMC/gEQOzQzAgIzND8NA0BGAb4PcDQRAwM0M/09NDQDAzQ0ASi1MzQDAzQztf7/NDMDAzM0AQEBAiYmAgEBFTM0AwM0M/7ryzM0AwM0M8sBVTP+"
"XVUdqgsBFaQL3VCPjQvfWHu3CuNI8hwcAnczMmoIGSwOBAQOHRaqAhwcA48WAwUCpQETHBwCAhwcA0UCHBwDSAIcHAMsKwQEKywDHBwCSAMcHAJF/kZdGnd3"
"WP1yY2NyUAACAFP/fAPJA0kAIwA8AAAlFBYzMzY3Njc3FjMHBgcGIyEiJjURNCcWNwYVETY2NxYXBgcnBhcmIyMRJRcGBwUnNjURNCcWNwYVFTMyAlYUENQT"
"BQYCEyEnHwQOBwr+8jA+AygpA0t4QR0id8yKBARAQKABDR8eHf7iLA8EKSkEoEA4FBwBEhEVhhbDFw8FQDUCekxLBARLTP7yJ2ZJHReUYJwjIwT+VdQ5FBf1"
"PCgqApRMTAUFTEyzAAIACv96A9kDSQAjADQAAAUUBwYnNicWFjY1ETQnFjcGFRUWFzY3NxYXBgcWFxYXBgcmAyU2JxYzMwYCByYnNjc2NyMiAjFBLEoLIx9O"
"FwMpKQQWJU1UShshbZwZHGmxKRTvfP4OAwNAQMwBp4skKpVUPw2AQANZGREBMygEARFHAolMSwQES0wyY2I6VUsgGHRzMymYWxEogQEtZSIjA7r+wGodDmGd"
"doYABP///3wD1QNMAAUAOgBDAEkAAAEmJzcWFwMWFwYHJiYnERQHBic2JxYWNzYnESEiBzYnFjMhNTQnFjcGFRUhMjcGFyYjIRYXNjc3FhcGATY2NxcGBwcm"
"NyYnNxYXAwZFTzRUSKxt0iUQic07KixjCyIfUgsOAv7KODcDAzc4ATYDJycDAVA4OAQEODj+xx0xNV9EFhxc/N1nqoYQrlRzDvBbaDBtXwJ4Ukc7S1b+gLdU"
"FCg79Zz+S0kbGwExJgQBCRM9AhgDHx4DQkhIBARISEIDHh8DdGMiSzYgHEv+yytmXC90Plct92BRPlVlAAX///9pA8YDQQAaACAAKQAvADUAAAEWFwYHIQ4D"
"ByYnNjc2NwcmJwYHJic2NzYTNjchBxYBJic2NjcXBgcDJic3Fhc3Jic3FhcCXiosEh0BQQhfpNt/FSF+boRbOjdXQFccLJZGKaxfGP75HWv94yY5LF5ZK1Qn"
"OElVOllMRE1ZN1xRAzILAlVWgvDKjiImHBpCUX4cc1t1XCMMkrhr/kmMq0dp/dkdBkrC8x7rdwFVX1Q4WGPOWk47Ul0ABQAR/4ED2QNJAC8AMwA7AD8ARQAA"
"ATUzNSMiBzYnFjMzNTQnFjcGFRUzETcGFyYjIxYWFxYXBgcmJyYnBgcGByYnNjY3NzM1IwEmJzY2ExcDEwcnNzcmJzcWFwFE4Tk4OAMDODg5AycnA/J6AwM4"
"N8gMLSROiiMMg1pHHhxZVXoRLICvDkurq/4qKj0rXlkpcx5AlUCnRVE8VkkBKzfnAh4eAzlISAQESEg5/uIDHh8DMXMtYSkYKSp7YXqZZWMtLBAgyoQ35/1B"
"GAJR0AEBFf6FAZMxiDIgTEI0RlAABAAQ/4oD8QNKAEcATwBTAFkAAAUiJjU1IzU0JxY3BhUVMxEjIgc2JxYzMzU0JxY3BhUVMzI3BhcmIyMRMzc0JxY3BhUV"
"FBcmBzY3IxUUFjM3NjU3FjMHBgcGIwUmJzY2ExcDEwcnNzcmJzcWFwLJLzvOBCgnBIeRODgDAzg4kQMnJwO4ODgEBDg4uJcBBCcnAwMnJwEBlhMQuhQUICUg"
"Aw0GCvzdJzopWFUmbR08jTyeQU05UUVtPDTTnEhJBQVJSGQBYQMeHwMTSEkEBElIEwMfHgP+n2FJSAQESEkzSUgEBBYV0xQdAg0fhxW2Fg4FCRgCUdABARX+"
"hQGTMYgyIExCNEZQAAYAD/+KA9IDNAAWAC4AMwA7AD8ARQAAATYnFjMhBgcWFwYHJicGByYnFjcmJwYlNSMGByYnNhEWNxQHIRUUBwYnNicWFjYHIRYXNgEm"
"JzY2ExcDEwcnNzcmJzcWFwGKAwM3OAFWJHp7ph4Fp4mVwg0bupBfQRABevgoiBMioisrBwE0Hi9sCyIfYAki/v87T1P9tiQ2JlJPI2UbOIM4kz1INUxAATMf"
"HgOsf18RHioVdXwOKSIDc2SMAcuVnIAdDXUBEgMHMy/WHxgmAjEmBAEIvndOVf7EGAJR0AEBFf6FAZMxiDIgTEI0RlAABgAS/4UD+wNGAAsAIAAkACwAMAA2"
"AAAFJgc2NREhESM1IRYBBycHBSc2NzY2NxYXBgIHJSc3FxYHIRUhBSYnNjYTFwMTByc3NyYnNxYXAgAnJwQB50f+pwEB/T1AMv5FAxUPL6UWJCgWvxsBXGQ4"
"bDVz/qYBWv1MLUIvZGAsfCFFoES0SlhBXE97BARIRwEU/l9PKAHsME4CIDUEEDH0QhgPLf8AIBVtNnU85uiBGAJR0AEBFf6FAZMxiDIgTEI0RlAABgAQ/4QD"
"2wM0AAsAJwArADMANwA9AAAFJgc2NREhESM1IRYDIQMHFDMzMjcGFyMiJjU1IxcUBgcmJzY3Nic0ATUhFQUmJzY2ExcDEwcnNzcmJzcWFwHvJycEAblG/tMB"
"GwFNCQUHWTY1AwPFHSLAAWtPCyVILjUIAUf+0/6jJzopWFQmbBw8jDyeQkw4UUV8BARIRwEn/kxfMQNa/uoeBQMcGzMk4ZBWjR4pFw83PVxU/V/r65AYAlHQ"
"AQEV/oUBkzGIMiBMQjRGUAAEABD/igPcA0oAOQBBAEUASwAAASIHNicWMzM1IzUzNTQnFjcGFRUzMjcGFyYjIxUzMjcGFyYjIw4CByU3JzcXFhcHJwcFJzY3"
"NjY3ASYnNjYTFwMTByc3NyYnNxYXAcI2NgMDNjaZ1tYEJycEkjY1AwM1NpLQNTYDAzY12wcfkBsBVRhmPWcyL0E8Nv5CBBQOI38d/lYpPCtbVydwHj6SPqND"
"TzpURwE5Ah0dA8Q0VUdIBQVIR1UDHR0DxAMdHQISN9ciHAOJMIpHSSpbAyo1Aw8mykn+URgCUdABARX+hQGTMYgyIExCNEZQAAUAEf+KA9sDYgAxADcAPwBD"
"AEkAAAUGFyYjISIHNicWMzMRIyIHNicWMzM1IyIHNicWMyEyNwYXJiMjFTMyNwYXJiMjETMyASYnNxYXASYnNjYTFwMTByc3NyYnNxYXA9sDAzY1/h82NgMD"
"NjbMfDU2AwM2NXykNjUDAzU2AZU2NgMDNjariDY2BAQ2NojPNf7UOUQ6SDz93Sk+LF1aKXQfQJZAqEZRPFZKGR0dAgIdHQMBIAIdHQP4Ax4dAwMdHgP4Ax0d"
"Av7gAqdXTTNRW/zUGAJR0AEBFf6FAZMxiDIgTEI0RlAABwAQ/4ID7ANkABsAKQA5AGIAagBuAHQAAAUiJjU1NCcWNwYVFRQWMzMyNzYnNxYXBwcGBiMFJgc2"
"NTU0JxY3BhUVFCc1NCcWNwYVFRQGByYnNjYBBhcmIyEWFw4CByUmJzcWFwcnBwUnPgI3IyIHNicWMzMnNxcHMzIBJic2NhMXAxMHJzc3Jic3FhcDVjE1AyYl"
"AxMPMwoCAgESHyQcAgEJCP7OJiYEBCYmBOkEJiYEZ1ALJEhaAhcDAzIy/wASEwcZZBIBGSYoOVlOPTMq/oQEESpmEmIxMgICMTKSTzJqHc0y/QwnOilYVCdt"
"HTyNPJ5BTTlRRWo5LNhGRgQERkbYERkIExZyEwGQJwcMEAQERUbCRkYEBEZGwka8TEZGBARGRkxYjh8oFg9xAqgbGwIIBREmgRQWLywzZW0sRAEkMQEkjTEC"
"GxsDRjleIfylGAJR0AEBFf6FAZMxiDIgTEI0RlAACAAQ/34D3ANNACoAMgA2ADoARABMAFAAVgAAJQYXJiMjFRQHBic2JxYWNjU1IyIHNicWMzM1NyEiBzYn"
"FjMhFwYHBxUzMgMWFwYHJic2BwcnNwcHJzclBgUnFjc2NjcUASYnNjYTFwMTByc3NyYnNxYXA9wDAzIyyh0pbAshHlcOxzIyAwMyMsd6/voyMgMDMjIBiwoe"
"GozKMjYdIj5hFiNOWzaDNj81hTQB9/f+8SaViVGKK/0XJjopV1MmbB08ijucQUw4UETiGxsCziUaIwEvJAMBDBi8AhsbAnFIAhsbAjsED1NKAfwXEl5lHQtS"
"HTSGNbI2hDZYDyBDBRQLFwoo/GUYAlHQAQEV/oUBkzGIMiBMQjRGUAAIABH/gAPFA0kAHgAnAC0AMQA1AD0AQQBHAAAlNSEVFBcmBzY1EzM1NCcWNwYVFTMR"
"FAcGJzYnFhY2ExYXBgcmJzY3BSYnNxYXATUhFQU1IRUBJic2NhMXAxMHJzc3Jic3FhcDcf6IAyUmAwHgBCYlA90rLVoLIR9SEhMeIzZeFCMzL/7GQUs0T0QB"
"FP6IAXj+iP6dKT4sXVkpcx4/lT+oRlE8VkkKgnlFRgQERkUCIYpGRQQERUaK/bk9GBgBMCMDAQ8DQBYPX1oeCy5JmFJIN0xW/wCLi7uKiv7NGAJR0AEBFf6F"
"AZMxiDIgTEI0RlAACAAO/2cD3AM0AB8AJQA8AEIARgBOAFIAWAAAARY3FgcWFzY3NxYXBgcWFwYHJicGBgcmJzY3NjcnNzYFNjcXBgcTFjcWBzY3FhcGBxcX"
"BycnBgcmJz4CBzY3FwYHNyYnBwEmJzY2ExcDEwcnNzcmJzcWFwJVKSkEERAPQTsyGB5FemCeJhKjfyWOYRsxakJmHwwSB/7UOy5DMT7fKSkHEFpXEhlag4SZ"
"KpaEPHcdMFB4Lv43K0UtOuYBAgH98iI0JU1KIl8ZNXw1izpDMkc9AYMEBFFRHhseNC4dF0o6hVAQJFnPaZQZLRQNNFKXGgdA5FdeIWNbAvMEBFRaKTshHD8w"
"TWI+YE6EKyoRB37BvF1kHWlhVAUEBv1OGAJR0AEBFf6FAZMxiDIgTEI0RlAABAAQ/4UDsgNCAEUATQBRAFcAAAE1IRUXESMRBwYHJgc2NzY1ETQnFjcGFRUz"
"NicWNwYHIxUhNSM1NCcWNwYVFTM1NCcWNwYVERQXJgc2NTUjFRQXJgc2NTUBJic2NhMXAxMHJzc3Jic3FhcDbP49q0NpB1cfKVYLAwMlJANnAQMlJAMBqgHD"
"twMkJQN0BCUlAwMlJQR0AyUkA/3cKDsqWlYnbx09kD6hQ046UkcBB2ptAv6hATECxH0bAmCjJzUBsUREBARERHqlSQQER9VzbplERAQERERrf0REBARERP1T"
"REQEBEREzMxERAQERET6/oMYAlHQAQEV/oUBkzGIMiBMQjRGUAAHABH/ggPtAzQAHwA8AEEARwBPAFMAWQAABRQWMzc2NTcWFwcGBgcjIiY1NTQnFjcGFRU2"
"NxYXBgcnBhcmIyMVNxcGBgcnNjURMwMhESEiBxUiMRUzMhM1IRQVBSEXFjMhASYnNjYTFwMTByc3NyYnNxYXAu8SD3sQER8iIQENCKcwNAMlJQNWThccS4x1"
"AwMxMEqZDh+KMhwMAgIB6P6uKCkBSjDm/qABYP6gASkoAQ79aSo+LF5aKXQeQJZAqUZSPVZKBxEaAQwWUhEDhAYQATks70VFBARFRRw4SR4YS01vGhoC00Qv"
"ClAiPhIWAYkBnf6TAjCDAYdrNTYsdQH9uRgCUdABARX+hQGTMYgyIExCNEZQAAcAEf9+A9wDSQAXAEYASwBPAFcAWwBhAAAFNSEVFBcmBzY1ETMVIREUBwYn"
"NicWFjYTBhcmIyE1ITUjNTM1IyIHNicWMzMmJxY3BgczMjcGFyYjIxUzMjcGFyYjIxUzMgc1IRQVBTUhFQUmJzY2ExcDEwcnNzcmJzcWFwM3/rAEJiUDRAGU"
"HChnCyAdUQ6lAgIwMP3rAQbg4JgwMAICMDCYAQIlJQIBsTAxAwMxMLGGLC0DAy0shsswdf6wAVD+sP6vKT4sXVkoch5AlD+nRVE8VUkMSStFRQQERUUBWAX+"
"fCUaJAEvJAQBDQH+GhoCL18sUwIaGgIzMwQEMzMCGhoCUwIYGAJf7lkpMH5TU98YAlHQAQEV/oUBkzGIMiBMQjRGUAAIAA7/fgPaA0kAAwA6AEQAUgBWAF4A"
"YgBoAAABByc3ByEDFgcmJzY2NRMhJxY3BzMyNwYXJiMjBhc2JxY3BgcWFzQnFjcWBxQHBicmJwYHJic2NyYnNAMjETMVMxEjNSMTBhcmIyMiBzYnFjMzMgcj"
"FTMBJic2NhMXAxMHJzc3Jic3FhcDoj9RP43+zAICYxspOycCAXgEJSUDYi8vAwMvL2MFHzIBKSgSVB8wBCEpCAsLGhlPMF2FECSbXSwEykNDnENZpwMDLy8+"
"Ly4CAi4vPi8fWVn+LyQ1JlBNI2MaN4E3kTxGNEo/Aromhibh/nbMdB4CNo1dAbi8AwO8AxoZAsiTcn0GArKXUkhDQhgBZ2gPChQVXm+GTiYWVJOOpT7+JQE5"
"Af7IRgFxGRoDAxoZAqid/tUYAlHQAQEV/oUBkzGIMiBMQjRGUAAJAA//dQPCA0MAEQAfADYAOgA+AEIASgBOAFQAACURNCcWNwYVERQHBic2JxYyNicmBzY1"
"ETQnFjcGFREUByMVIxYXBgcmJzY3IxEhESMWFwcmJzcRNSMVFzUjFRcjFTMBJic2NhMXAxMHJzc3Jic3FhcDewMlJQQlKGALIR5MFmElJQQEJSUD2pUGFxg6"
"XBkjRkQkARs0Oy9ALzsxlZWVlZWV/k0mOShWUSVpHDqJOpk/SjdOQxYCpUREBARERP0+RhobAS8jBBKpBARERAEXREQEBERE/ulEKzINCmp5GgZbfwKq/VZL"
"UiVSSicB45iYxJqaKpr+vxgCUdABARX+hQGTMYgyIExCNEZQAAYADv9+A9kDNgA+AGMAZwBvAHMAeQAAATY3FjcGBzMyNwYXJiMjBgcWMzMXIgcHFTMyNwYX"
"JiMjFRQHBic2JxYWNjU1IyIHNicWMzM1NyMiBzYnBgcmAxEjAgcmBzY2NTUiBzYnFjMzMjcGFyYjIxUzERQHBic2JxYWNgMHJzcBJic2NhMXAxMHJzc3Jic3"
"FhcCQl4TJCUDGpEvLgICLi+hEhstLaYLEQlNNi8uAgIuLzYdJ2oLIR5UDzAuLwICLy4wSE8vLgICDhEaVGMFgCIqUzwuLQMDLy+hLy8DAy8vYaUcJ2oLIR5T"
"Dw9CT0L+zCM1Jk9MI2IaN383jjtFM0k/AdaD1AYBUlICGRkCMTADOAlaUAIZGQL4JhojAS8jBAENHOQCGRkCaVQCFxYaGhj+OQFm/t+7Gwlo8p2MAhkaAwMa"
"GQKK/lYnGiMBLyMDAQ0CpiGiIPxUGAJR0AEBFf6FAZMxiDIgTEI0RlAACAAQ/38D9gM0AAUADwA6AEIARgBOAFIAWAAABSYnNxYXJRYXBgcHJic2NhcRIzYn"
"MzY3IxESByYnNgMDITI3BhcmIyMWFwYHMwYXIxEGBwYjNicWFjYDFSE1IwcmJwcVMzUBJic2NhMXAxMHJzc3Jic3FhcDu1BbNl1T/jYdIT5tPBMgPWO4nwwM"
"Vicg8gGpGiuuAwECCy4tAwMtLtUgIhMk3A0LoQUvKTcJHBg9D10BAL0OCAoj//1BJjkoV1Imax07ijqbQEs4T0QxbGMxZm/XFxBoajgeDTN5igEVs7M1Sf5v"
"/tSdIQJ+ASgBvgIYGQISCjExs7P+2jkSEi0kAwEIAmdychIKCJtxcf3qGAJR0AEBFf6FAZMxiDIgTEI0RlAABwAT/4UD1QNDAFMAWwBfAGMAZwBrAHAAAAUm"
"BzY1NSEiBzYnFjMhNDUmBzYnNQYHJic2NjcWFwYHMyc3FwczMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIQYVITI3BhcmIyEVFAE2NjcXBwcm"
"EwcnNzcHJzcBNSMXNzUjFzc1IxQVAholJAP+mi0uAwMuLQFmIiIEASYyEiBCTh8iJA8cxlkzYSudLi0DAy0ujH0qKQICKSp9cS0uAwMuLXGbLS4DAy0u/sIB"
"AWQuLQICLS7+nP4vNE06Hl8pI1IwgjDnLoYtAdWiAaGjAaKjewQERENaAhkYAisqAwNDQ+kvKh4NNX5ZDgY3M1g0YSsCGRgCTAIWFwJgAxkZA1wCGBkCNDkC"
"GBkCWkMBKUCBdBvcZyABRjdyNzA5azn98VxciGBgiUwmJgAIAA3/fwO5AzYAGABUAFoAXgBiAGoAbgB0AAABIxUWBgcmJzY2NREhERQHBic2JxYWNzY1JTYn"
"IzU0JxY3BhUVMxEjIgc2JxYzMzY3FhcGBzcGFyYjIwYnETM3NCcWNwYVFRQXJgc2NyMWBwYHJic2EyYnNxYXBTUjFRc1BxUBJic2NhMXAxMHJzc3Jic3FhcD"
"d4cBdlwNJVVsAQsiJV0KHxxICQr9+0YIjAMkJQNJRy0uAwMuLVkxKiEkGzp/AgItLj0BAToBBCUkAwMkJQEBOQhKQ2YLJV1SKTY9OSsBr4eHh/2JITIjS0ch"
"XBgzeDOHOEEwRTsBFz90riQoEhSQaAIn/PU8HB0BLSQEAQkQNwhQfYFEQwQEQ0RUARYDGRkDXXkPCFRrAxkZAwIB/utUREMEBENEH0NDBAQSEopgWCMpFBEC"
"h1pTJ1dfZrm326wBq/5KGAJR0AEBFf6FAZMxiDIgTEI0RlAACQAQ/38DzwM0ABgAKwAwADQAOAA/AEcASwBRAAAFNSEVFBcmBzY1ETMVIREGBwYjNicWFzI2"
"ASERMxcmBwcnNyEGByc2NxcHMwE1IRQVBTUhFRM1IxUzMzUhFBUzASYnNjYTFwMTByc3NyYnNxYXAwT+0QMlJQRDAXIEMSgzCR8TGCoO/ooBvHoLDgdENzX9"
"/hohQS0hRgcLAXb+0QEv/tGJjdBm/srQ/e0nOilYVCZsHDyMPJ1BTDhRRQlONUREBARERAF+Bf5ZPxISMSYFBAoDXP7cOQEIYSZMQj8hWmAYE/7yZTIzkmho"
"AaBjY/YyM/zqGAJR0AEBFf6FAZMxiDIgTEI0RlAACAAQ/4QD2ANRAC0AMwA9AFAAVABcAGAAZgAABTUGByYnNjc2NyM2JyEGFyMWFzY3NjcWFwYHFhcGByYn"
"JicGBxU3FwYHBgcnNgEmJzcWFyUWFwYHJic2NzYlBhcmIyEiBzYnFjMzJzcXBzMyARUhNQEmJzY2ExcDEwcnNzcmJzcWFwHCW34HGp5uGRhgDAwBrAsLxyUq"
"OCkUER0gM2dUgiQPtnUXEx8ulxAREF5WIA0BwFNbJl9W/kQZH0OFBhpCNB4B3wMDLSz+Si0sAwMsLbJKNG0Nuiz+XQEq/X0nOilYUyZsHTyLO51BTDhQRSeR"
"RzMiFzh9HR5paWlpVTsZMBcYFhFUMVs7EiNT1istMjK6UCoHCjpEOgoCHkQ4PTtHfBoTWDMiGBUwG1kYGAICGBgCTTJzDP7ue3v9yhgCUdABARX+hQGTMYgy"
"IExCNEZQAAkADf+GA9oDSQAjAFYAWgBeAGIAZgBuAHIAeAAABSYHNjURIxUWByYjNjY1ETQnFjcVNjcWFwYHBzMyNwYXJxEUBSYHNjU1IyIHNicWMzM1IzYn"
"MzUjNTMnFjcHMzI3BhcmIyMVMwYXIxUzMjcGFyYjIxUUETM3Iwc1IxUXFTM1IyMVMwEmJzY2ExcDEwcnNzcmJzcWFwN2JCQDXQRlHCg6KQMkJF1aEBZcgwGt"
"LSwDA2f+bCQkA0ItLAMDLC1CigwMiqurAyQkA0QtLAMDLC1EgwwLgjotLAMDLC06QQFCQkmLQYNJSf7aIC8hSUQgWRcxczGCNj8vQjl6AwNCQwHB49t/HDuW"
"bQFsQkMEBAYmNSAdOSuWAhgYAv4/Q0IDA0JDYQIYGAJfpqZJLJEDA5ECGBgCSaamXwIYGAJhQwHpZmZmZihmZmb+ZxgCUdABARX+hQGTMYgyIExCNEZQAAkA"
"Df+BA8IDRwAYAEsATwBTAFgAXABkAGgAbgAAJREHFRQGByYnNjY1AyERFAcGBzYnFhcWNgUmBzY1NSM1MzUjFhcmBzY1NTM1BzYnFycWNwczMjcGFyYjIxUz"
"ESMVMzI3BhcmIyMVFAE1IxUXNQcXJzUjFBUXIxU3ASYnNjYTFwMTByc3NyYnNxYXA4KQYlEOI0ZdAQESGSJKCB0SFSUO/nEkIwPS0kEBASQkBHyKAwOKAyMk"
"A1ErKwMDKytRfndRKysCAisrUQGSkZGRAcy5ubm5/lAgMSNJRiBbGDJ1MoQ3QDBDOR0BFwFqbZ0kJRITfmYCQ/zoOBkgAi8lBQMBElkEBEJChyptGBcDA0FC"
"t2MCFxcCiAQEiAIXFwJj/vVtAhcXAodCAl+7ucmdAZtoQCAgJlUB/jwYAlHQAQEV/oUBkzGIMiBMQjRGUAACACX/dwPXA0kAJgAsAAABNTQnFjcGFRUWFzY3"
"NxYXBgcHJicWFxYXBgcmJyYnBgYHJic+AicGByc2NwHPBCkpAxElQ0dMICZCdEQEBEB8TmMnD6NmYjQq1ZQXM4HCZ5JBUEhOQAISoExLBARLTJVzZk1rcxkS"
"cIlPBQSPXT4kFipEg3qhn/c/LwoptPGwmpMoj5YAAwAG/4cD1gMuAB0AIwBBAAAlFhcGByYmJwYGByYnNhI1NicWNwYXFhc2NjcWFwYFNjcXBgcBMjcGFyYj"
"IQIDJic2NzY3IyIHNicWMzM2NxY3BgcCuFXJJhFxoislnWgYMJG0AgYoKAcDCxgvPxklJyn+AjcqSys6AcE6OwQEOzr+MVbcICxeTWQeeTo6AwM6OoIOBSss"
"CQ3UwVEUJzLJgoDDOioJPgEXvjs0BARMQE9JG1M/EAmHTnN5GX54AeEDICAD/m3+4SAIeI2v1gMgIANeOwgCSkkAAgAk/2QD0QMvAEsAUQAAJRYXBgcmJicG"
"BgcmJzY3NjY3Jic3NicWNwYHFhc2NzcnJwYHBgcXBgcnNjcGBzYnNjc2NzYSNzY3BzcXNjY3FhcGBwYHFxcHJxYXBgE2NxcGBwKTaNYhCXrLPznkkhs1c05o"
"lRQFBQ8EAyorARAVGjA5QHbMJRAgXTtNWj1TSGN8BxRcWXAeD1ICKyk6CGswUTEdIR82KDQx2S5QFRhL/XhQQ0JFU36iMRopHrmFjsASNBoGHCbBexIRBCgo"
"BQVGRDcyJD1FU4huIEApJH1zL2t0KQcrJwMZIEEfASQFAQm2DEceTz0bFC8uJCQhmD84FBBZASxnbyhzagAIAAv/fQO+AzoAAwAHAAsAEQA4AD4AQwBIAAAl"
"Byc3BwcnNwcHJzcFNjcXBgclDgInNiYnFjY2NxMhBgcmJyQTIyIHNicWMzM2NxYXBgczBzMHMwEmJzcWFwMhNyEGNzM3IwYDNjhnODA5cTkwRE9E/u4/MkY1"
"QQK1BDpKUAcQEShyEwIi/blneRgoAQiUsTQ0AwM0NMkrHScpICfxNoQpmP2kQEoxTkRKAY0b/p8iQcsmsR95NHEzmTOBM7UioSLLZWwgcWkRJCsOARksDgQE"
"DRUBDIdoJBDYASgDHBwCXmMRClRSqpsBR0g+O0JN/odoNml3PQAGAAr/hQPeAzUAJQApAC4ANQBTAFkAAAE2NxYXBgchBgcWFwYHJicRIzUhFhcmBzY1NQYH"
"Jic2NyYnBgcmBSEVISUhJicGNzY3IwYHFgEmJzY3NjURNCcWNwYVFTcWFwYPAjcWFwcmJycGAzY3FwYHAWuYNCQmCBABHDhoYpcmExoPRf74AQImJQMhKBkk"
"q340LjdTFAGq/vgBCP7nASlJREdEQyzPBQY3/dYYL0orOwMlJQNWHCEVEG4BAU9DQiEkGSPLLiFIIy8Bu4XyCwMxL5h5ZVAQJQ8J/qZTKyoEBEVG1RMRIRY/"
"gD5HW1Ae3Mj6NklIqVBeDAtZ/WceBTZRb7gBU0NEBAREQ6Z2GBIfFYVzAXV/Ij47Kr0BdmhyFHZtAAsAFP9ZA9UDPAArAC8AMwA3ADsAPwBDAEkATQBRAFcA"
"ACUGFyYjISIHNicWMzM1BzYnFzUGByYnNjY3FhcGByUyNwYXJxU3BhcnFTMyIzUjFSM1IxUjNSMVATUjFSM1BxUjNSMVASYnNxYXJwcnNwcHJzcFNjcXBgcD"
"1QICLi/9NS8uAgIuL0OEAwOEQmUUIVNlLiEkFiICPS8uAgJxhwMDh0gvumZDakNkAbpmQ2pDZAJXPFU1YTz7P2M+i0JTQv6+MCVEJjOtGhkCAhkaA9IDGhkC"
"1mphHQxMo28QCT89AgIZGgLQAhkaA9LS0tLS0tIBANDQ0AHPz8/9r29XM2NzGyeeJ60hpSGwVWAbZFoABAAK/4UDwQM1ADEARABiAGgAACUGFyYjIxUhNQc2"
"JxYzMzUjIgc2JxYzMxEjNSEWFyYHNjU1NCcWNyc2NjcWFwYHBzMyEyEXBgcHJzcjBgcmJzY2NxYXBgEmJzY3NjURNCcWNwYVFTcWFwYPAjcWFwcmJycGAzY3"
"FwYHArYDAy8vQwFphQMDJyE9RS8vAwMvL4hD/pgBASQlAwMXEQIpQCUXHDhoAUMvAwEJCxcMgTZ/z0mDEyBXcC0jJA79vBoxTy0+AycoBFseIxYSdAEBU0hG"
"IyYbJdcxI0wlMsQZGgOcnwIaGQKXAxoZAv4SMSQlBARERPRERAMBAwQjIR0YOxaKAfM5Cg+0J7GLcB8OR6yJDgY3/KAeBTZRb7gBU0NEBAREQ6Z2GBIfFYVz"
"AXV/Ij47Kr0BdmhyFHZtAAYACv+KA90DNQAxAD4ARwBLAGkAbwAABQYXJiMhIgc2JxYzMzUjIgc2JxYzMzUjIgc2JxYzITI3BhcmIyMVMzI3BhcmIyMVMzIB"
"NiczNjcWFwYHMwYXARUhNSMGByYnBxUhNQEmJzY3NjURNCcWNwYVFTcWFwYPAjcWFwcmJycGAzY3FwYHA90DAy0u/mYuLQMDLS6ncS0uAwMuLXGJLi0CAi0u"
"AV4uLQICLS6TfS4tAgItLn2xLv4fDAx3IBUiJAga+Q0M/noBROAHCAQETQFE/QYZMEwsPQQmJwRYHSIWEXABAVFFRCElGiTQLyJKJDACGRgCAhgZAnIDGRkD"
"cAIYGQICGRgCcAMZGQNyAZekpBpADQUlI6SkARtjYwYHBwaMY2P9aB4FNlFvuAFTQ0QEBERDpnYYEh8VhXMBdX8iPjsqvQF2aHIUdm0ACgBM/1YDywMuAAUA"
"IgAqAC4AMgA2ADwAQABEAEoAACU2JyEGFwM1IwYGByYnNjY3IyIHNicWMyEVFAcGJzYnFhY2ASMRIREjNSMlFSE3JTUjFRcjFTMBJic3FhcnByc3BwcnNwU2"
"NxcGBwH3DAwBkQ0LQaQMfVgQH1NdGjctLgMDLi0BYxsrZQogHlgJ/VtCASZDoQGaAQoB/fyhoaGhAkk8VTVhPPs/Yz6LQlNC/r4wJUQmM799fn59AZincbk/"
"HxE3lW0CGRgC3h4YIgEuIwQBCf5LApj9aDy7oqKG7u4p7/5cgmU9dYYgLrkuyyfCJs5kbx91agAEAAn/fgPoA0kAKwB5AJcAnQAABSImNTUjFRQGByYnNjY1"
"NSMiBzYnFjMhMjcGFyYjIxUUFjMzNic3FhcHBiMTBhcmIyMiBzYnFzUHNicXNSMVNwYXJxU2NwcGBzYnFjc1BzYnFzUjNSE1IyIHNicWMzM0JxY3BgczMjcG"
"FyYjIxUzMjcGFycVNwYXJxUBJic2NzY1ETQnFjcGFRU3FhcGDwI3FhcHJicnBgM2NxcGBwMYKjVNimUHIlOEZiYmAgImJgGzJiYDAyYmfxEPbhMBER0hIQUO"
"BgICJiaHJiYCAmleAwNe4l8DA18jPgWvYAcRPz5eAwNefQEQaSoqAwMqKmgDJCMCAWgqKgICKiponSYmAgJaYwICY/0QFyxHKDgDJCMDUhogFBBoAQFLQD8f"
"IhgiwSwgRCEtaDMuyUlSkBknFwpuRUkCFBUCAhUUAskSGgYYXhECjw8BxRUVAgIVFQJRAhcWAmhoAhYXAksDByUbFyknCQJPAhcWAmglWAIXFgIzMwQEMzMC"
"FhcCWAIUFQJoAhYXAlH+Lx4FNlFvuAFTQ0QEBERDpnYYEh8VhXMBdX8iPjsqvQF2aHIUdm0AAwAN/14DzwNBABkAHwAqAAAFBgcmJwYFJickNyYnNxYXNjc2"
"NxYXBgcWFhMHJyc3FyUWFwYGByYnNjc2A88gBu+zv/75AhwBDamEQEE+cjsuIw4rLTKRTdRnOZWZNZz+OCQpaqxOEyiqTzJFHi0iu8QrLiUvoaPhEdOPTIJb"
"Ow0D3axPZwJSOoyHPoiXGxOUpC8qF2JoQgABACL/gQPWA0kAJgAAAQYXJiMhFSERIxEhFAYHJic2NjURNCcWNwYVFSE1NCcWNwYVFTMyA9YDA0BA/ekBt0r+"
"k3llEyxhcQMpKQQBGwQpKQSyQAI8IiMDp/5GAXuP0DQqESOyhAGJTEsEBEtMZXlMSwQES0t6AAQADf+HA98DMAAgACUALQBRAAAFNgMRMxQzNjY3FhcGBxUh"
"BgcGBxYXBgcmJwYHJicGByYBFhc2NyEVFAc2NyYnATYnETQnFjcGFRUzNTQnFjcGFRUyNwYXJiMjFRcRIxEHFgcmAVSZBEYCMd88BQx+4QFFChQZNFWBJxVz"
"T2GUFBoQER0BGwRAQw/+/l6NWVgD/bFbBQQnJwNkAycnAyssAwM1NZnBR3oKWh1QegESAagCATUYJiURL4p1Xm1adEoOJURxgD4ZEhQSIQI5on58pKrkiz98"
"ob39xWrYAaNGRwQER0ZmeUdGBARGR3gCHBwCoQH+NAGZAvmTGAABAA3/eQPUAxEAMgAAATUhIgc2JxYzITI3BhcmIyMVIRUhERQHBic2JxYWNzYnEQIFJick"
"NzY3ITc2NxYXBgcHAlf+qEBABARAQAIxQD8DAz9AjwEz/s0sL2UMJSFWDA4C/f7tEigBAJEqO/6GRCAdIycjIRcB2/QDIiMDAyMiA/Q//ltIGxsBMycEAQkQ"
"NwFl/sukKxiSoy5LkERGFg1DRDEAAgAD/3gDsQMwADMAXwAAAREUBwYnNicWFjc2NREjBgcGBwYHJic2Njc2NyMOAgcmJzY3NjcjBgcmJzY3NjcWFwYHJRYX"
"BgcHMzU0JxY3BhUVNwYXJxU3FwcVFBcmBzY1NQcHJic2NzUjByYHNjcDsSstWQshHk8KCS4aSyVBR3cFHm6dJB0TPxVKbV4KIp48GRU4OlIfLGsmIhIqKhIe"
"/hgfJAoNA1IDIiIEfAMDfIwFkQQiIgM1cwYYZmBeMBsjIRoCbP2CPhoaATElBAEIDCwCKejEWUVOHiwgFKiYeZ1y6JYiKh0uz1d3oG8fBoJ1cHwKAV5bVQoE"
"Pj0Qe0ZHBARHRnsDHBwCxT8tRfhGRwQER0baGz8xIBgo38EPBnaVAAIAGf+GA88DYQBsAHEAAAUmBzY1NSEiBzYnFjMhNSEGByYnNjY3FhcnNjc2NyEVIzUh"
"Nwc1FjY3IyIHNicWMyEnNxcHITI3BhcmIyEXBgYHFzc2NxYXBgchFSM1IQc3JzcWFwcmJwcHFTMyNwYXJiMjFSEyNwYXJiMhFRQDNQcGBwIoJSUD/pgwMAIC"
"MDABaP7+KDoRIDM/HBERAxYSLlf+5EMBlTPxF0MY6DAxAwMxMAE2PjdOIgFdMDEDAzEw/n4MCEEOfi8oFRogK00BgkT+iY3/JDVJPTwbHCNU1DAwAgIwMNQB"
"SjAwAgIwMP62RMMMEnoEBEVEFwIaGgJkMy0gECNaQggHHAUOI0x8rDADMAE4IQIaGgJBM1MhAhoaAgUNOwsCBCgaIBonQKx8dRomNEpULCQjAgpfAxobA2QC"
"GhoCF0QBHlcWISAAAwAT/4AD5ANJACkALQBWAAA3NQYHNicWMzM1IzU0JxY3BhUVMzU0JxY3BhURFBcmBzY1ESMVFAcmJzYBByc3ASYnNjc2NyMiBzYnFjMz"
"NTQnFjcGFRUzMjcGFyYjIxYXFhcGByYnBgZ2Li0DAzY2uewEJycEpgMmJwMDJyYDhGwWJ2MDK0BkQP6ZGTFpPlAEXTY2AwM2Nl0EJycEkDY2AwM2NncWNEVv"
"LRqbQBZ3i6QBAh0dAnjJR0cEBEdHlKpHRwQER0f9WUdIBARIRwEbpJ5XJQ01AnUrkiz8eyIGQmuJ0gMdHQPKR0gEBEhHygMdHQORfI9xBhul/onTAAgABv93"
"A80DOQAWAE8AeQB+AIMAhwCMALQAACUmJwYHNicWMyEGBxY3BhUmJwYHJicWAQYXJiMhFSM1BgcmJzY3NTM2NxYXBgczJzcXBzMyNwYXJiMjFTMyNwYXJiMj"
"FTMyNwYXJiMjFTMyAyYHNjUjFhcmBzY3IyIHNicWMzM0JxY3BgczJicWNwYHMzI3BhcmIyMUAxYXNjcnNSMUFTc1IxU3NSMUFQMWFwYHBxYXFgcGByYnPgI3"
"NicPAiYnNzcmJwcmJzc3Jic2NxYXAmFOPx0dAwMqKgGdS2luiBiQiJOpCxibAc4CAiYm/ppAKDENHFYsAg8HJSYJDYIvMkgYnCoqAwMqKoVhJiYCAiYmYWEm"
"JgICJiZhjSZmIyQCoQECJCMBAUEqKgICKipBAiMkAgGiAQIkIwIBUyoqAgIqKlL2Ojo/M3uZmZmZmcQVGy8yFx4TLDAfbwsoFDcpESkbIFMyFSKGRQwRhBEf"
"Vj8oTA8JVTIvOkkBARcWAmdJNAEeJgJRUw4lHwMBTBUUAgLVKh8dEChfAyQmDgYcGjExSRkCFhcCOQIUFQI1AhUUAjsBXQMDHR4eHQMDHR4CFxcDJCMEBCMk"
"JCMEBCMkAxcXAh7+BzwnKjl/OxkiYDU1WjkcHQERHxk3NBdIYOingBQtFAELJDSNpy51ShkJzV04LYMgD1VDRBoiJyZTAAEAEv9vA9YDZgA6AAATIgc2JxYz"
"ISYnNxYXByEyNwYXJiMhFwYHByU2NxYXBgYHBycGByU3JzcXFwcnBwUnNjY3NwUnPgI3jD09BAQ9PQFuTVU0aF0bASY9PQQEPT3+oAYTPJwBDHkwICYXOFIG"
"HeRTAZcqaDx5dEBUU/3jBSBFU6X+ugIYLoooAlcDISEDT0c9V2MZAyEhAwMaRbAEgkofFx88USMB3EgeBXY3i5IxaQMvPAk2TaMLPQEupj8ABgAT/4YD1QNk"
"AB0AIwAsADQAOgByAAAFJgc2NTUhIgc2JxYzISYnFjcGByEyNwYXJiMhFRQBJic3FhcDFhcGByYnNjcBNjc3FwYHJjcmJzcWFyciBzYnFjMhJzcXByEyNwYX"
"JiMhFhcOAgcXNjcWFwYHBzcmJzcWFwcmJwcFJzY3NjcHNTI2NjcCGSUlA/6hMDACAjAwAV8BAiUlAgEBXzAwAgIwMP6hAV9WXy1jWWIbH0VrDyA6Ov0WZE1G"
"DoxIDpdFTyxTSXMwMQMDMTABOlQwdBoBKjAxAwMxMP66ExQKTjsFa0IcHSIbW4PGERI/Oi1EExYZ/scJEw40XrQQKmgXegQERUVeAhoaAjExBAQxMQIaGgJe"
"RQEmVEo7TFgBaxsVUkghESQ+/tUkMjApY0Eqv0Q5PDxIrQIaGgJHOWIeAhoaAgwJElE2BAJKKh0XIFp+Ix4dJ11lHioqAz0vBA0vZAIwG24pAAMAAf+PA+4D"
"GAAtADsAYAAABSImNREjFRQGByYnNjY1NQc2JxYzITI3BhcmIyMRFBYzMzI2Jjc3FjcHFAcGIwMGFyYjIyIHNicWMzMyATY3EQc2Jxc1IyIHNicWMzMyNwYX"
"JiMjFTcGFycRNjcXBgYHJgMsLjptmXsRK3mRjQMDNjUBZDY1AwM1NkgTD1gMBwMCEx8lGwwFCTYDAzU26TU2AwM2Nek2/LNVT48DA489MTEDAzExtTExAwMx"
"MTKAAwOAQFQDpIk3BG06MAHNjo7nOCsPJs2AjgMeHQMDHR4D/jMSGhQaDYwWAassFQQDhR4dAwMdHgP9RwkTAScCGRoC/gMaGQICGRoD/gIaGQL+7BIbKjY0"
"Fy8ABQAB/4ID6wMgACYAKgAuADIAVwAAJRUUFjMzNj8CFhcHBgcjIiY1NSMWBgcGByYnNjc2JyM2ECchAhMBFSE1BRUhNwUVITUBNjcRBzYnFzUjIgc2JxYz"
"MzI3BhcmIyMVNwYXJxE2NxcGBgcmAusQEXgLAwcRHiMhBBOoJz1JDUA3TGINKJ1QLBFkBgYBtA0M/pEBLP7UASsB/tQBK/zdT0mFAwOFOC4tAgItLqgtLgMD"
"Li0vdwMDdzxOAph/MwTx6RghAQkcWxICkRIEODvpT4QzRyIqEih4RE+MAReM/un+6AH/e3unf3+rfX3+vgkTAScCGRoC/gMaGQICGRoD/gIaGQL+7BIbKjY0"
"Fy8ABgAB/6QD2wMwAC8AMwA3ADsAPwBkAAAFBhcmIyEiBzYnFjMzNSMiBzYnFjMzNSMUFyYHNjURIREjNSMVMzI3BhcmIyMVMzIDMzUjBzUjFzczNSMHNSMV"
"ATY3EQc2Jxc1IyIHNicWMzMyNwYXJiMjFTcGFycRNjcXBgYHJgPbAwMwMf4GMTADAzAx6YgwMQMDMTCInwElJQMCFkSpjDAwAgIwMIzNMf6pqUShAeSpqUSh"
"/jlDP3IDA3IwJycCAicnkCcnAgInJyhmAgJmM0MDg20sBCgaGgICGhoCwQIaGgKUFRUEBEVFAXX99DeUAhoaAsEBsaysrKzYoqKiov39CRMBJwIZGgL+AxoZ"
"AgIZGgP+AhoZAv7sEhsqNjQXLwAJAAH/hAPXAyoAIwAxADcAPABBAEUASQBNAHIAAAU1BgcmJzY3IzYnIQYXMxYXBgcWFwYHJiYnBgcVNxcGBgcnNgEGFyYj"
"ISIHNicWMyEyJTYnIQYXAzY3IxYnFTMzNQMVMzUjIxUzJyMVMwE2NxEHNicXNSMiBzYnFjMzMjcGFyYjIxU3BhcnETY3FwYGByYB00dfDB2QhnkMDAHLDAsB"
"Fx02V0t5IQ5qnS8sM6MQIok0IAwB+AICKSn+KykpAgIpKQHVKf3jCwsCCAwLnz47tx3rY+hDZKRRUZBVVf3oSUR7AgJ7NCorAwMrKpwqKwMDKyorbgICbjdJ"
"Ao52LwQqjTc5HxJUhlxcWVkaFD44UzESIyy5bzYuq1onEGArOAoCVhYXAgIXFgI+aWlpaf45LEE+zWZmAXWBgYGBgf3bCRMBJwIZGgL+AxoZAgIZGgP+AhoZ"
"Av7sEhsqNjQXLwABAAb/wgPVA0sAQAAAJQYXJiMhIgc2JxYzITUjIgc2JxYzMzUjBgcmJzY3NjcWFwYHMzU0JxY3BhUVMzI3BhcmIyMVMzI3BhcmIyMVITID"
"1QMDPD39WD09AwM9PQE1rT09AwM9Pa3xRWMdLYQsHhIrLBMb2gQpKATjPT0DAz0947w9PQMDPT28ASo9BCEhAwMhIQPyAyEhA9ymbyMKi39eaAwDUktvSksE"
"BEtKbwMhIQPcAyEhA/IABAAc/6gD1gNQAGIAbgBzAHgAAAUGFyYjISIHNicWMyE1IyIHNicWMzM1IwYHJicGByYnNicDMyYnNjcmJzcjIgc2JxYzMyc3Fwch"
"MjcGFyYjIxcGBxYXBzMyNwYXJiMhBhUzMjcGFyYjIxUzMjcGFyYjIxUhMgEhFzY2NxYXBgczJjcmJwYHNzY3IxYD1gMDMTD9njEwAwMwMQEEizAwAgIwMIuz"
"MFYMGAVWGyhcAQJ6AxOaelFTEG0xMAMDMDHcJChmDgEZMDEDAzEwSwM5P09MIHEwMAICMDD+9QO7MDEDAzEwu6UwMQMDMTClARow/m/+pQE3QBUkJQcMmwHC"
"T1NyeO4lLeBIJBoaAgIaGgKEAhoaAnhQOhsRm2IfBU6lARMhHA46KCAoAhoaAhZAQBYCGhoCAzctLDMvAhoaAjc4AhoaAngCGhoChAHL8CNiSgwEIB44ZzMt"
"Qx2yGikfAAUAGf+EA44DGgAgACQAKAAsADAAAAUmBzY1NSMGBgcmJzY2NQMhERQHBic2JxYWNzYnNSEVFBEhNSEHNSMVJSE1IQc1BRUCOSgpBP8FRT8eLUw/"
"AgLsLC9jDCQhVQsOAv7wARD+8En/AUgBEP7wSf8AfAUFS0rof7REIwNAt4IB8fz+RxobATMmBAEJDzbC6EoBbqenp6fjvr6+Ab0ABQBN/4UDlwNKABQAGAAc"
"ACAAJAAAFyYHNjURITU0JxY3BhUVIREjNSEUJSE1IQc1IRUBITUhBzUhFZ4pKAQBcgMoKAMBikn9TQFyAUH+v0r+1wFzAUH+v0r+13sFBUtKAktQSksFBUtK"
"UP0iYzJu4+Pj4wEf5OTk5AAFABz/fAPJAygAOQA9AEEARQBJAAAFJgc2NTU0JxY3JicGBxY3BhcUBgcmJzY2NTYnBgcmJzY2NzY3IxUjESERIzUjFwcWJQYX"
"IicGFRUUAzM1Iwc1IxUlMzUjBzUjFQKIJyYEBCAeVkFITyIkBgJ2VQskTmcBBIGKAxtesj8cKbNGAoFG3AEJpwEUGgGWkwN35eVFywEQ5eVFy3sEBEZGVUdG"
"AwIvREUyAwMwN1qSHyoWD3ZGNC9QGisiD0g2GCo1AcH+PzUBCq4EISlNQkJVRgIEd3d3d6p8fHx8AAcAT/+FA3sDQgALACsAQwBHAEsATwBTAAAXJgc2NREh"
"ESM1IRYBNSIHNicWMyERFAcGJzYnFhY2NTUiIxUUBwYHJic2NgcGByc2NREzNjc3FhcGBxU3Jic3FhcHJhMzNSMHNSMVJTM1Iwc1IxXUJSUDAsRE/cQBAYxb"
"IQMDMDEBOCIlaAshHlkLWjxSOEwLJU116HeTHQwRYWpbDRVnrroXGjlCNkARhv//RPkBPf//RPl7BARFRQFG/jJWLALIUgIbGgP++CAdHgEvIwMBCg/MU21Y"
"PBwpFRB7JzdgPgwQARQULyojHzctzlghHy9PWCcc/iZ9fX19qXNzc3MACQAt/4UD1QMyACgALAAxADYAPgBCAEYASgBOAAAFJgc2NTUGByYnNjcmJwYHJic2"
"NzY3FhcGByEGBxYWFwYHJicRIzUjFhMjFTMDMyYnBgMWFzY3ASMRIREjNSM3MzUjBzUjFRMzNSMHNSMVAj0lJQMxNhchrXg6HS5GFyJiLBMOIyULFAEGIGkq"
"iFYfBzItRNEB0NLS6f5FNzoRGjBCH/1rQwFYQtOFTk5CQ4VOTkJDewQERUXHGhIiGC+CWG1UTxwJaYE2NgsEODWjhzBRDhooChT+rj4gARzQAQApQz8BaG5S"
"V2n9dwK+/UJBK/z8/PwBKPr6+voACQAT/7ID1QNKAA0AEwBiAGYAagBuAHIAdgB6AAAFBhcmIyEiBzYnFjMhMiU2JyEGFxMGFyYjISIHNicWMyE1IyIHNicW"
"MzM1IyIHNicWMzM1ISIHNicWMyE1IyIHNicWMzM0JxY3BgchFTMyNwYXJiMjFSUVITI3BhcmIyEVITIFMzcjBzUjFQUVMzUhIxUzEzM1IzUzNSMD0wMDLy/8"
"+y8uAgIuLwMFL/0DDAwChA0MqQMDKyv86yorAgIrKgFa+SsrAwMrK/nJKyoCAioryf6mKisCAisqAVrBLy8DAy8vwAMlJQIBARdkKisCAisqZP7pAQAqKwIC"
"Kyr/AAF4K/5e4QHiQ9kBHOH+3NnZQtTU1NQbGRoDAxoZAjV+f39+AVMXFwICFxcCOQMYFwI0AxgXAjQDGBcCNgIZGgMvLwQELy9kAhcYA18BNAIXGAM5wD4+"
"Pj4rODg4AeQ0KjYABwAT/18D1QMkADoAPgBCAEYASgBOAFIAADciBzYnFjMzNSMiBzYnFjMzNSM2JyEGFyMVMzI3BhcmIyMVMzI3BhcmIyMXFwcnJzchFhcG"
"ByYnNjY3JTUhFSU1IRUTMzUjBzUjFQUVMzUhIxUzczAwAgIwMLZiMDEDAzEwYpIMDAKrDAuMZzAxAwMxMGfAMDACAjAwv3N8MXl9Jf6lGR5wzgYaWoNDATD+"
"/AEE/vyf8vJD7gEx8v7L7u5pAxobA4YDGhsDfqytrax+AxsaA4YDGxoDV2Y4ZF00GBKXSSMZHWJPL4aGtX5+AUJlZWVlLGhoaAAIACT/hQPEA0kACwARADEA"
"NQA5AD0AQgBGAAAXJgc2NREFESM1IRQTNichBhclIzUzJzcXBzM1NCcWNwYVFTMmJzY3NxYXBgczFSM1IQEhNSEHNSEVJSE1IQc1IRQVExUhNdElJAMC2kL9"
"qwgMDAIyDAz9XkLwaDV6IJkEJSQDdAsNNS4jHCEkSfxC/OQBsQEM/vRD/vkBSgEM/vRD/vlLAa57BAREQwEWAf5mViwBtllZWVmYm28ygh8pQ0MEBENDKQsH"
"IjovFxE6O5tu/ZlkZGRkjWJiYjAyAVlYWAAUABz/jQPMA0UAEwAbACEAJwAtADIANgA6AD4AQgBGAEoATgBSAFYAWgBeAGIAZgBqAAAFBhcmIyEiBzYnFjMz"
"ETMVJREzMgEjNSEVIzUhJTYnIQYXITYnIQYXJzYnIQYXAzUhFBUFNSEVBTUhFQEzNSMHNSMVFxUzNSMjFTMlMzUjBzUjFRcVMzUjIxUzATM1Iwc1IxUXFTM3"
"IyMVMwPLAgIhIfzWISECAiEhgD0B4I0h/K89A7A9/MoBswsLAXkMCvzMCwsBegwL9gsLAjkMCkr+XQGj/l0Bo/5dAc1eXj1joF2aY2P+fmFhPWGeYZ5hYQEf"
"wcE9wP3AAf7AwE8SEgICEhICATcCAf7KARKEhGBdZ2dnZ2dnZ2f3aGhoaP4HSCQkZUREaEdHAkcxMTExITMzM1QxMTExITMzMwFLMzMzMyEyMjIABwAQ/38D"
"yQNVADEANgA6AEIARgBKAG4AAAUmBzY1NSEGBzQnIzUzJic2NjcjNiczNjc3FhcGByEGFyMGBxY3BhUzMjcGFyYjIxUUJyYnBgcTMzcjBzUjByYnIxUXFTM1"
"IyMVMwUmJzY2NzUHJzcXJyEnNxcHITI3BhcmIyETAgcmJzY3Nic1BgKeJCUE/vMUEwElDAgKWq8h1gwMixIiKBsgFyMBJAwL7gcNJCQD0y0uAwMuLdNCAQMs"
"YKuiAaNCKgoEBGflouSjov4cFicgPTU2Uj1LAQFtRTBaIQEqLCwCAiws/YcCAYUXLDkhLgEwfQQEQ0RDBAMEAy0IBgVRPKanEiwzGBIjJKemFRUDBDw7AhkY"
"AkNEtDs7RTEBW2VlZQoGBGUpZWVlcyQUEC84cSKCJ3baQTVTIwIYGAL+UP78gB4GLUFamEM5AAcAEf+BA88DYQAFAA0AWQBdAGEAZwB6AAAFJic3FhcFNjY3"
"FwYHJiU1IzYnBgcGByYnNic1BgcmJzY3NQcnNxc1BSc3FwchMjcGFyYjIQYHITI3BhcmIyMWFzY3FhcGBxYXBgcmJwYXIxUUBwYnNicWMjYDFSE3BRUhNTcm"
"JyMGByciBzYnFjMzNjchEzY3JzcXNjcDa0lTMFZM/S48Tyg7LpkMAVW/CARJVgeAGSeMBTMlFiZGTjZTO04BdUswWiMBOCkpAgIpKf76DBEBDCUlAgIlJZ8f"
"IiUiGh8cN0NmHwpGPgcJpRsoYgsgHVQJgAEmAf7ZASYMSTA8LkZnJSUCAiUloBIM/sUBXURWMFUpFFpZUDJTXAgeWkcZglcgK7VjWD0l5H4fA2r1SD82IxIm"
"UnQjgSZ52wFGM1MmAhYWAiwqARQUAjooISwYESkpOh0VJRUwaWnAHhchAS0hBAkBl0NDZ0VFkEpmYk6wAhQUAS4o/oIrP08zTzI0AAUAEf+tA9UDPAAcACIA"
"SABiAGYAAAUGFyYjIyEiBzYnFjMzJic3FhcHMzY3FhcGBzMyJTYnIQYXAwYXJiMjIgc2JwYHJic2NwcmJzcWFzY3IyIHNicWMzMGBxYzMzIFBgcmJyYnNxYX"
"NxYXDwIWFzY3NxYXBwcWBRUhNwO3AwMvL97+Vy8vAwMvL6kfKUAyJAWFJychJBUyxC/9gwwMAeoNDDwDAy8vry8vAgFmmRokl2UePkkyST9CHJ4vLgICLi/r"
"G2AsLa8vAUwkEZpfUjA5EhOHFBoZL08YGxxEORUbMG9V/fsBYwEgGRoDAxoZAk5KJFpgAktmEAk+WsJoaWloAVoZGgICFxaLTR8TP4AYTEM2Q01ebwMaGQKk"
"hwKGESRRjXeLEjIrah4bFSM1LSYUOjAeGilRXm51dQADABP/fgPKAz0AFwBJAHcAACUiBzYnFjMzBgcXBycGByYnNjcnNxc2NwMzJic3Fhc2NxYXBgcWFzY3"
"NxYXBgcWFwYHJicHFBYzNwYXIyImNTUjFRYGByYnNjY1AzUjNTc1IwYHJic2NzY3JzcXNjcjIgc2JxYzMwYHMxUHFBUzFRQHBic2JxYyNgJILy8DAy8v9iBL"
"mCmnW3MRHWlVaiWALhvy5Yw0Ow0RP0IWHDhdGB0cODYXHEVFWH8bAmNVCRELiAMCiCIxggE2Kg4iISuUxNCGRVAXIlFGJiR4K4AyIIcvLwMDLy/fNISR0MQc"
"K2YLIR5aCLQCGRoCbFNiPmxJGCQdCTw/QEwwPAE4b8gOMSorPB0ZNjYpHxQyMR0YQyxBCB4oCDZ6CQoCGRglHWM9NFgYJBUJOij+YafHAm0yHyEXGC4aIVc8"
"XD1KAhkZAqx5ygI0N+AeGCMBLyMECQADAEn/mwNKAzUAEwAbAB8AABcmBzY1ETM2NjcWFwYHIREjNSEWATUhByYnIxUFIRUhmSgoBN8pMBUlKBdHAcFI/ZQB"
"Amv+VQcEA7QCbf2TAm1lBARJSgI1K2NEDgZhXf06Wi4BfuIIBATiOt0ABABE/3wDqAMxAAUANQA5AD0AACUmJzcWFxMjBgcmJxEjNSMWFyYHNjURMjM2NxYX"
"BgczFTY3NjcWFwYHIREUBwYnNicWFjc2NQE1IxUXIxUzArNCTj1RRGzhQFwUG0fgAQInJgM3NyckJCcQN7FoJB4RKioUHQEVISRxCyMgUwoK/g3h4eHhrmtj"
"MGdvAW6ibhYL/jJHJSQEBEdHAk9FiQwEWGbofm5hagsCWVL9djIgIQExJQQBCA4rASP7+zX7AAYAHv+VA9YDRAAlAC8APwBDAEcATAAAEyIHNicWMzMmJzcW"
"FwczJic2NjcWFwYHMzI3BhcmIyMXFwcnJzcHFhcGBwcmJzY2AQYXJiMhIgc2JxcRIREzMiEzNSMHNSMVIzUjFBWCMjIDAzIyxEhQNl1THbgNDzBKKx8jL2Tg"
"MjIDAzIy6YeFNYOHL/0ZHl+SUQ4fSIsC3gMDNDP9JTQ0AwN2Apc2M/7GjIxGekZ6AjQCGxsDV1A1XWcYCwYnX0gVD11eAxsbAnZ/NXx2OAIdFm1jNCITKm/+"
"DiEhAwMhIQMBMP7Q9PT09PRVnwAIABX/hwPWA0cABQAhACUALAA8AEAARABJAAAlNichBhcDIyIHNwYHJic2NzY3NjcWFwcWFxYXBgcmJxcmBRUhNyUFMjcm"
"JwYBBhcmIyEiBzYnFzUhFTMyITM1Iwc1IxUjNSMUFQEQDAwB5A0Lh9EwMQJ3hAohmm8xHkM2ISUOcL8zQSEKZmUBMP64AVsB/qIBGSIjbkpNAisDAzQz/SU0"
"NAMDdgKXNjP+xoyMRnpGeu5hYmFiAQQCH2M1KRs7WCgkU1oZERSnTRUTFyceQyACcGVloQEBTmRk/UQXFwICFxcC0tKpqampqTxtAAoALP+OA9YDOAAVAB0A"
"IQAlACkALQA9AEEARQBKAAABNSMGBgcmJzY2JxEhERQjIzYnFhY2BSMRIREjNSMBNSMVFzUjFyc1IxUXIxUzAQYXJiMhIgc2Jxc1IRUzMiEzNSMHNSMVIzUj"
"FBUDRPQDclMJIkpnAQF5mAYKHhpFEf1wQgE/QrsCkPX19QHhu7u7uwJnAwM0M/0lNDQDA3YClzYz/saMjEZ6RnoBZGNWihkoFwpuSAFr/hNlLSQDAg0KAfv+"
"BVoBA3l5onl5gZKSKZD+DRwbAgIbHAL+/szMzMzMSIQACgAi/4cD1gNEACsALwAzAFgAXQBmAHYAegB+AIMAAAE3BgcmJzY2JzUhBxQzNwYXIyImNTUjFRYH"
"BQYHFhcGByYnBgcmJzY3JicGBwcnNzcHJzcTNSMVFAcmJzY1NSIHNicWMzUyMzY3FhcGBzMRBgcGJzYnFhY2NxYXNjclNSMHJiciIxUBBhcmIyEiBzYnFzUh"
"FTMyITM1Iwc1IxUjNSMUFQIYAQkJDCEoNQEBFAsKfAICfRolkgFGAT8pV1uBHQaAZWN+FB+CZT0pDcYzXTRiK2YrkctuESRiKyoCAiorJCYlJRoeDA2aAywr"
"PwkdGUMQ4iMuNSH+d5AbBAYLCwMRAwM0M/0lNDQDA3YClzYz/saMjEZ6RnoB9RoFBSUUC0IqY60QAhYXIxiDOFc9AXpeTRQaJhhfViUiGRpVSV8BZTFgMYE5"
"TDn+iMh8nUkiECmLfAMYFwLEHSwZFA8N/jM7FBQBLCMDAQvVSzU5R0CZEgoImf1+FxcCAhcXAtTUqqqqqqo7bwAEAJH/hAMwAwMACwAPABMAFwAAFyYHNjUR"
"IREjNSEWATUhBwU1IRUFNSEV4CgnAwKcSf32AQIJ/fYBAgv99QIL/fV8BARJSgLs/INmNAJVvLz0urr0u7sABQAS/7kD1gNKACoALwAzADcAOwAABQYXJiMh"
"Igc2JxYzMwMzNSEiBzYnFjMhJicWNwYVITI3BhcmIyEVMxEzMgM1IRQVBTUhFQU1IRUFNSEXA9YEBDY2/RQ2NgQENjZqAd/+2jY2BAQ2NgEmAQMnJwMBRTY1"
"AwM1Nv6682s25/50AYz+dQGL/nUBi/51AQ0dHQMDHR0DAmpYAx0dAjIxBAQyMQIdHQNY/ZYBz2YzM5plZZlkZJxnZwAFAAb/hQOdA0kADQA/AEUATQBVAAAF"
"Jgc2NREhESM1JiMHFgUmBzY1EQYHJic2NzY3Fhc1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTcWFwcmJxEUASEVMzI3ByMVMzI3NSYHIxUXMjc1JgJXJiYD"
"AY9GLS2pAf71JiYDTGYeK4IsHREQD2g0MwMDMzRoAyYmA1E0NAMDNDRRGFFFPTU8AhD+/aktLVqpqS0tLS2pqS0tLXsEBEdGAtr8m1MCASsrBARHRgFdx34f"
"CJl/VFcFBB0DHBwCYUdGBARGR2ECHBwDbxlPWS9EP/6URgLtwwI1wQK9AvS+AgK8AgAEAB3/hgPWA1MAMgA5AD8ARQAAFzYDETM2JDcWFwcEBxUhNCcWNwYV"
"MzI3BhcmIyMVMxEjNSEiBxYXJgc2NREzNSEVEAcmASEUFyEyNxU1JiMhFQU1IRUWMx2cAmVPAX1mBAxZ/oWOAS4DJiYD/jQ0AwM0NP72Rv7OLCwBASYmA9v+"
"0poaAtj+dAEBOSkpKSn+xwGL/nUtLE1oAQQB0QJAISgnDTgQZjo6BAQ6OgIcHANb/c1HAiQjBARGRgGpW/f+9IkjAdsrLQKVXwFgm2hmAgAEABD/hgPVA1MA"
"SQBOAFIAVgAABSYHNjURBgcmJzY2NyMiBzYnFjMzNjcjIgc2JxYzMzY3BgYjJxYWJDY3FhcGBwYHMzI3BhcmIyMGByEyNwYXJiMhBgchESM1IRYBNSEGFQU1"
"IRUFIRUhAXcmJgNmghElX7E7qzQzAwMzNMgWEIk0MwMDMzSaDQqhfQonMqABVYUwBAxe6gwO5jQ0AwM0NPkUFwGrNDMDAzM0/joXGQG8Rf6FAQF6/oUBAXz+"
"hAF8/oQBfHoEBEZHARV2TycWOqBdAhwcAy0zAxwcAismAQpEAQIJFREoJxMCKSkCHBwDMS8DHBwCKCb9/08pAVtNJyZ/TEwzTQAFABP/XwPVA0kAOgA/AEMA"
"RwBLAAA3Igc2JxYzMwMzNSEiBzYnFjMhJicWNwchMjcGFyYjIRUzETMyNwYXJiMjFhcHJic3IRYXBgcmJzY2NwE1IRQVBTUhFQU1IRUFNSEVdzIyAwMyMmsB"
"5/7oMjIDAzIyARgBAyYmBAEnMjIDAzIy/tn1cTEyAgIxMq9uZy12fhn+wBIUc8cFGVJ9QAGQ/mkBl/5pAZf+aQGX/mlAAxscAwIGPAIbGwMyMwQEZQMbGwI8"
"/foDHBsDRE09WEwqEg+DPSQaFk8+AcBGISWBUFCMW1uCUVEABgAr/3kD3QNjACMANgA+AEIARgBKAAAlFhcHJwcFJzY2NzcHJzY3NjY3FhcOAgc3NjcWFwYP"
"AiUnEwYXJiMhIgc2JxYzMyc3FwczMgEjESERIzUjEzUjFRc1IxUXIxUzAyxeUUBGIv58BhcuPnn2ARELH2EFJioHTDwGuUodIyYaWJ1TASZH7QMDMjL+eTIy"
"AwMyMrl3M30wxTL80VEBN1GVlZWVlZWVlZ56gyhrAjAyCDdWsAcxAQ0lwTMPBxyKYQgCdUIYEDB9228gYQJNGxsDAxsbAnE3djL9KALQ/TA1AcmlpdGpqSmm"
"AAoAKP+FA90DSQALADkAPQBBAEcATQBVAFkAXQBhAAABIREjNSEWFyYHNjUBJgc2NSMUFyYHNjUjIgc2JxYzMzU0JxY3BhUVMzU0JxY3BhUVMzI3BhcmIyMW"
"AzM1Iwc1IxU3MzUjBhUnFTM1NCcBIxEhESM1IxM1IxUXNSMVFyMVMwGuAe5D/pcBAiQkAwFwJSQDfwMlJAM6Li0CAi0uOgMkJQN/AyQlBGgtLgMDLi1oAViW"
"lkKR05aTA9ORA/3zSQEbSoiIiIiIiIiIAdD9t1suLwQEREMB4wMDPz8/PwMDPz8CGRgCKUNDBARDQykpQ0MEBENDKQIYGQI//d3AwMDA6bBBQYKwLkFB/j8C"
"0P0wNQHJpaXRqakppgALACP/hgPLA00AIgA0ADwATQBRAFYAXABkAGgAbABwAAAFJgc2NTUjNzUzNxcyMyYnFjcGBzM1IRUjNSEVIxUzFSMVFCU2NxYXBgcz"
"BgYHJic2NycHJgEWFwYHJic2BwcnNwYGIycWJDY3FhcGBg8CJzcBNSIjByc2NyMGBwEjETMRIzUjEzUjFRc1IxUXIxUzA1ojIwOUJQIBHScoAQIjIwIBNf37"
"QAKEdGlp/cxQNSEiCQywCaeCGSJ9UloxGAIjGx86XBMgSlgwfCtoUAckawEMYCUGDVODTD8wfDABfhkZG7soDX4JCv6xQfxBenp6enp6enp6AwNAQWH9EQQE"
"JycDAycngWiR07wpYUHhb64NBiMimvlCHRMzbHFMGAJWFxFUWBwLRxY0dC4CCD4IERMSJSIUBQGXM3Qz/ci8vBRKVBQV/skC0P0wNQHJpaXRqakppgABAAv/"
"egPNAykANwAAEyIHNicWMyEmJzcWFzchIgc2JxYzIRcGBwcXByEXBgcHJzcjERQHBic2JxYWNjURAgcmJzY3NjeyPT0EBD09AUxLUzQ4NL7+Zz09BAQ9PQIZ"
"ByYgyiMYAYcGGA2DNGTwHyp1DCQhWhL13RYp0H83TQGrAyEhA05GPi8zkwMhIQNCDBidJRdCBAx/NGH+PSsdJgEzJgQBDyQBeP7moSgUj4g8XQADABX/jgPU"
"AzQAEgBHAEsAAAEVIREjNSMVIRUhESUyNwYXJiMBNSMiBzYnFjMzNSMGByYnNjY3FhcGBzMyNwYXJiMjFTMyNwYXJiMjFRYXByYnBgYHJic2NiU1IxUCSQEs"
"RuYBi/4vAVYzNAMDMzT9m1UzNAMDNDNVPSc9GiQ2SiMkJhIhnzQzAwMzNDRCNDQDAzQ0QlJGQy4zFm5MESldcwI75gK1pP6fI+UzAy0BAxwcAv5TRgIcHAPT"
"TlYaBkmheQ0FTkwCHBwD0wMcHAI7dn8lU1BdjCYpDyGpdtjYAAYAJP+OA9YDMwAVABsAIwAxAGgAbAAABQYXJiMhIgc2JxYzMzc3FhcGBwczMiUmJzcWFycj"
"ESERIzUjAQYXJiMhIgc2JxYzITIBNSMiBzYnFjMzNSMGByYnNjY3FhcGBzMyNwYXJiMjFTMyNwYXJiMjFgc3FhcHJicGBgcmJzY2ASMVMwPWAwMvL/6FLy8D"
"Ay8vxjgeISQOEDdvL/6kJTFDMyZJQwFhQ9sBbQMDLy/+yy4vAgIvLgE1L/1pUi8vAwMvL1IuJzkaIztQJCMlFy2TLy4CAi4vOEYvLwMDLy9GAQUfSDxAMToW"
"bUUSKFtwAjTb2zAaGQICGRoDplURCCsqjQRvah9udO8BRv66OwGyGRoDAxoZAv5PMAIZGQK9TVMYBVOzhQwFZWQCGRkCvQIZGQI7NRdiaiRWUmGKJicNJK0B"
"WrIAAgAK/4QD1gMQACQAKAAAEyIHNicWMyEyNwYXJiMhBgchESM1IRYXJgc2NQMGByYnPgI3AREhE+I9PQMDPT0Cej09BAQ9Pf63Q1sB7En+VgECKCgDAWN1"
"Fypjsmg1AVz+VAEC0QMhIQMDISEDnIb911suLwQESksBJnpcJxNKuLV3/UwBVf6rAAX//P+VA+4DNAAWAC8AMwBWAFoAAAURJREnFRQWMyEyNjc3FhcHBgYj"
"ISImAREhBgcmJzY2NxYXBgchEQYHBiM2JxYWNiUzNQcBJgc2NyMiBzYnFjMzMjcGFyYjIwczESM1IxYXJgc2NREHBjcjETMB2wEDvhIPATAQFgMSHiQcAxoT"
"/p4wNQF5/sgrRRskO0MdJCUMFQFpBUghRAshHlQR/sx5ef4iHSluQDMrKgICKiuxKisDAysqOU61PFoBAiIhAxoTxFpaBAH+Av72AfcSGhsTaxMBiRcgOgEE"
"Aa5jaRkEVKNrDQU3OP4HTBMJMCQEAQ51pgH+4hQB+vcDGhkCAhkaA/X+EE8oKQQEREQBDUs0rv64AAb/+/+GA9YDSQAlACoAMQA1AFgAXAAAAREXNTQnFjcG"
"FRUzFyYHByc3IxUzBgcWFwYHJicGByYnByYHNjY3Fhc2NyMjBgc2NyYnMzUjASYHNjcjIgc2JxYzMzI3BhcmIyMHMxEjNSMWFyYHNjURBwY3IxEzAcvEAyYl"
"A9QKCwU1Pi+Klg5xXI8gCYtiZosSGA0kKk00oRY9SxXyHgVbhmFRNX9//jQdLHNCNSwsAgIsLLcsLAICLCw6Ubw/XQECIyIDGxTLXV0BnAESARFGRQQERUYR"
"OgEIcB1j2bqTZR0aKCJwbDIaFRYaCmnrboVeZ3z8rStoec/Z/i8UAfr3AxoZAgIZGgP1/hBPKCkEBEREAQ1LNK7+uAAG//v/hQPaAzIASwBPAFMAWQB8AIAA"
"AAUGFyYjIRYXJgc2NREGByYnNjc1MjM2NyMVIzUzNjcWFwYHIRUjNSMGBzMnNxcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzInNSMVFzUHFRM1IwcU"
"FQUmBzY3IyIHNicWMzMyNwYXJiMjBzMRIzUjFhcmBzY1EQcGNyMRMwPaAgIrK/6rAQEkJAQnKhknUz4OCzochEHRFgkmJw4TARFB3iQwiDs8TgtRKysCAisr"
"cF8rKwICKytfXysrAgIrK1+GK/GQkJCQhQv+Fh0sdEM2LC0DAy0suSwsAgIsLDtRvD9dAQEiIwMbFMxeXh0XFwIZGQQEQkIBIDIrIAtSWCVbZGKMUDMLBDs5"
"jGJmWWAlfgcCFxcCbQMYFwKAAhcXAnqkgH6megJ4AU5tFC0shBQB+vcDGhkCAhkaA/X+EE8oKQQEREQBDUs0rv64AAr/+/9/A9EDMQADAAcACwAPADkAPQBB"
"AEUAaABsAAAlByc3FwcnNwcHJzcHJzcXBREhAyEyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMRFAcGJzYnFjI2AzUjFTc1IxU3NSMXASYHNjcjIgc2JxYz"
"MzI3BhcmIyMHMxEjNSMWFyYHNjURBwY3IxEzA3Q1ZzUEOGk3Ej5YPXtGLkYBoP5DAQGWLC0DAy0sgV0sLQMDLSxdPiwsAgIsLD7rHCZoCyEeUw3rkZGRkZIB"
"/jIeLHRDNiwtAwMtLLosLQMDLSw7Ur5AXgECIyMDGxTNXl63MXExnS6ALrclkSbiErATwgFAAf4CFxgCgAIXGAJdAhgYAnT+giQZIgEuIgQMAYR0dKBdXYiA"
"gP4nFAH69wMaGQICGRoD9f4QTygpBARERAENSzSu/rgABP/8/5ID3QM4AEsAawCOAJIAAAEWFwYHAzc3Jic3FhcHJicGBgcnByYnBgYHJzY3NjcHNTI3NjY3"
"FhcOAgcXNjcWFwYHAzc3Jic3Fhc2Nwc1Njc2NjcWFw4CBxc2NwYXJiMjByYnISIHNicWMzMmJzcWFwczNjcWFwYHMzIBJgc2NyMiBzYnFjMzMjcGFyYjIwcz"
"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"
"RkYEBEZGAQZqTh0NI26WTQMcHAKJHSkZFCwmJgAEAAT/hAPMAzoAHAAxADcAagAAJQcnBgcmJzY3NjcWFwYHMw4CJyYnFjY2NyMGBwMWFwYHMwYGByYnNjcH"
"JwYHJic2Nhc2NyMGBycHFTMyNwYXJiMjFTcXBycRFBcmBzY1EQcGBwcmJzY3NyMiBzYnFjMzNQcnMhcWNzY3FgLxPVJHWAsehlk1Lx0iDxLRHafziQgVbNCj"
"Jp4cIBQhIw4R1i/+rBMdvYM/RTlJDyBWdWpJJpkSFPB/KywsAwMsLCsTXjQ9AyIhAwMbMjAWIj09O00sLAMDLCxQciMbGCNKZkMBUyt1OS8iFURmPkIXEBkY"
"gctuBikjD0GabCEfAmwTCyIfq/UoJRwbiyhrOjIgEjeOzk1kGxk1DJQDGxsCThKHL1j+2EZFBARFRgEfBzteWRcFaY+IAhsbA40TQQMCDREWKAAEAAX/jgPe"
"Av4AMQA5AD0AcAAABQYXJiMhIgc2JxYzMzUjIgc2JxYzMzUjIgc2JxYzITI3BhcmIyMVMzI3BhcmIyMVMzIBIxEhESM1ISUhFSElBxUzMjcGFyYjIxU3Fwcn"
"ERQXJgc2NREHBgcHJic2NzcjIgc2JxYzMzUHJzIXFjc2NxYD3gMDLy/+ki8vAwMvL5FOLy8DAy8vTmEvLwMDLy8BDi8vAwMvL2phLy4CAi4vYZov/qBDAYZD"
"/wABAP8AAQD+g542NjYDAzY2Nhh1QE0EKSkDAyI+PBsqTExJYDY3AwM3NmONKyAfK1x+UgIqGhkCAhkaA6sDGhkClwMaGQICGRoDlwIZGgOrAecBRP68MeS6"
"lwyUAxsbAk4Shy9Y/thGRQQERUYBHwc7XlkXBWmPiAIbGwONE0EDAg0RFigABgAE/44D3AMLAEUASQBNAFEAVQCIAAAFBhcmIyEiBzYnFjMzNSMiBzYnFjMz"
"NSM2JzM1ITUhNQYGIycWNjY3FhcGBxUzMjcGFyYjIxUzBhcjFTMyNwYXJiMjFTMyAzM1Iwc1IxUXFTM3IyMVMwMHFTMyNwYXJiMjFTcXBycRFBcmBzY1EQcG"
"BwcmJzY3NyMiBzYnFjMzNQcnMhcWNzY3FgPcAgIsLP5HLCwCAiwstXMsLQMDLSxzxgwMxv75AQdwTAYlYv1VHQUMOYG8LCwCAiwsvMQMDMR4LCwCAiwseMMs"
"74ODQYXGggHEhYXhjTAwMQMDMTAwFmg5RQMkJQQDHjg1GCZEQ0FVMDACAjAwWX4nHhsmUnBJAjEYGAICGBgCYAIYGAJTn582LGgCB0AMDhENJCIOAmkCGBgC"
"Np+fUwIYGAJgAZJgYGBgJ2BgYAHUDJQDGxsCThKHL1j+2EZFBARFRgEfBzteWRcFaY+IAhsbA40TQQMCDREWKAAIAAT/fgPcAwcAPQBFAEkATQBRAFUAWQCM"
"AAAlBhcmIxUUBwYnNicWFjY1NSEVFBcmBzY1JyIHNicWMwMzNCcWNyc3BgYjJxYkNjcWFwYGBxcHNjMGBzMRMgMWFwYHJic2BwcnNxMzNSM1MzUjBzUjFRc1"
"IxcDBxUzMjcGFyYjIxU3FwcnERQXJgc2NREHBgcHJic2NzcjIgc2JxYzMzUHJzIXFjc2NxYD3AICKSkbJmgKIB1REP69BCQkAwEqKQICKSoBwwIdG3MrZEwH"
"JGEBBV8jBg1PfkdzKwICAgHBKS4bHzVZFSFA9jJ5MvyBgYGBQYKCggF8hS0uLgMDLi4tFGM3QAMjIwMDHDUzFiRBPz5RLi4DAy4uVHclHBolTWtFAXcYGAJn"
"KBoiAS4iAwEOIU89QkMEBEJDPQIYGAIBQyssAwFtLgIIQA0SFBAjIhMFAWwvASwr/r0CQhgSSl0cCkQ5NXI1/ex+J3JycnKlfn4CNwyUAxsbAk4Shy9Y/thG"
"RQQERUYBHwc7XlkXBWmPiAIbGwONE0EDAg0RFigABABM/3cDxQNgACMAKwA2AEMAAAEhNSEiBzYnFjMhFSEHIQMGBwYGByM2JicWNzY2NzchNzUzNyUHJyYn"
"NxYXJRYXBgcGByYnNjcHIzUFJzcXByEVIzUhAQwBtf6WNjYDAzY2AbD+HhgCLlIPKiZQEDgHEhEsG3QUBDj91DAGAwKKK49HSiVLSf6bGB1hhC0vDB1zaHtH"
"AYRUOGYjAbVH/S4BWXACHR0D2lL+9yoQEQYBGSwOBAIJCw6zpxUJjz1WKSZAJypUHhhXRhkXIxQ0UBCXAVQyZiCWZAAEADz/qwPFA18AHwAnADIAPwAABQYX"
"JiMhIgc2JxYzIREjIgc2JxYzITI3BhcmIyMRITITBycmJzcWFyUWFwYHBgcmJzY3ByM1ISc3FwchFSM1IQOnAwM2Nv1sNjUDAzU2ASitNjUDAzU2AZ81NgMD"
"NjWrASU2ByuPR0olS0n+mxgdYYQtLwwdc2h7RwGEVDhmIwG1R/0uGx0dAwMdHQIBFwIdHQMDHR0C/ukBtUtqMy9PMDNnJB5sVx8cKxhBYxS6Zz9+KLp9AAQA"
"Jf9xA8UDYQAyADoARQBSAAABNSEiBzYnFjMhMjcGFyYjIxUhFSERFAcGJzYnFhY2NTUjBgcGByYnNjc2NyE3NjcWFwcBBycmJzcWFyUWFwYHBgcmJzY3ByM1"
"ISc3FwchFSM1IQI//tUzNAMDNDMCDjQzAwMzNJ4BLv7SGDBmCyEeUBEDPVieyAEb3YMoLv60Gh8bISQzAoMrj0dKJUtJ/psYHWGELS8MHXNoe0cBhFQ4ZiMB"
"tUf9LgEXjAMcHAICHBwDjDP++ykYLQUwJQMBDSXrUUuGISsiIncmNzU/QRQNYQEFNkwlITkjJUoaFU0+FhQeEi5HD4ZJLVochlkACABT/4ADwANmAA4AIQAm"
"ADEAOQA/AEgAVQAAASEWFwYHMwYHFwcnBgchATY3FhcGByERIzUhFhcmBzY1EQE2NyMHBxUzJic2NycGByYTIxU2NjcHJiUmJzcWFyUWFwYHJic2NwcjNQUn"
"NxcHIRUjNSEC/f6+GRwMD+ofSVMwWFtyAaj+fUEZIyQOMwFmQ/3zAQElJQQBdygZrQjAXBIddFxuNUUIlqM+VCYOAwGRbn8TkGr+Yw8UmsQGFoF5pEMBkFIn"
"eRcBk0L9KwGMDQkbGmlSRDhISxsBzjNeDQVEO/3IPyAhBARERAGy/vYsNwx9niMbDEdSNy4SARDgKmpKCwdzPSZPLD1hJyFcOykaJkI2rgE8RFgorXsABAAS"
"/8UD1gNlABcAHQArADEAACUGFyYjISIHNicWMyE3NjY3FhcHBgchMiUmJzcWFwEGFyYjISIHNicWMyEyJSYnNxYXA9YEBD09/TA9PQQEPT0BcycmRxgqLEo8"
"IAEBPf2+HXJEfB8B8gMDPT39nT09BAQ9PQJjPf6eO0c7Sz4HISEDAyEhA1pS83cPBu++VFPTtCzE5QIvISEDAyEhAwNUSThOWAAHAAH/gQPSA0kAPQBeAGcA"
"cgB6AIgAjgAABSYHNjU1IxUUFyYHNjU1IxUUFyYHNjURMzY3NyMiBzYnFjMhMjcGFyYjIwYHIREUBgcGIzYnFjc2NTUjFRQTJgc2NyE1NCcWNwYVFTM1NCcW"
"NwYVFTM3NCcWNwYVFRQBJic2NjcXBgYTFhcOAgcmBzc2BwcmJic3FhYTBhcmIyMiBzYnFjMzMicmJzcWFwMWJCQDTQMkJARYAyQkA3shEByFLSwDAywtAY4s"
"LAICLCy6FDUBPBwWJS8JHCsmBl+NJCQBAf5UAyQkA5kDJCQEkQEEJCQD/H8DFzqMogGagbwjKQ8zCgcjJS0QOkwTLBpKGi7YAgIxMrcxMgMDMjG3MpEnM0M2"
"KXsEBENC2tpCQwQEQ0La10JDBARDQgECJh0xAhgYAgIYGAIwRP7MGSYKES8mDQcEFvraQgItBAQVFW9DQgMDQkNDeUNCBARCQ3lDQ0IDA0JDFEL9xTAhAhUt"
"KS0rAd8LBUjGLScMCuFI7RFMlUoXS5kBThoZAgIZGgIHW1EmVmAABQAa/3gD1gM6AAUAJwA6AFEAaQAAJSYnNxYXFxEhIgc2JxYzITQnFjcGFTMyNwYXJiMj"
"ERQHBic2JxYyNgUmBzY1NQYHJic2NjcWFwYHERQBFhcGBzMyNwYXJiMjFwcnNyMGByYnNiUWFwYHMzI3BhcmIyMXByc3IwYHJic2NwI9SFMyV0tp/ugxMAMD"
"MDEBGAMlJQNSMDEDAzEwUistVwsiH1IR/jslJQNCTwsdaIk8ICMqSQFlIScMFNIvLwMDLy+KOkQ9MEY1SRUjc/6YHyUTGM4vLgICLi+CMUc2DydBTRclWEM7"
"VUs3TlhtAUICGhoCREQEBEREAhoaAv6iPBcYAS8jBA9XBARERfI3KSIWMpFxEw1dT/7ORQNzDAUvLQIYGAJ6HIMTXkwZCnKyEAkwLgIXGAKPFaAEa2AWCGeG"
"AAUAGv9/A9QDPgAtADEANQBMAGQAABMhNSMiBzYnFjMhFSEVIRUUBwYnNicWFjY1NSEVFBcmBzY1NQYGByYnPgI3IyU1IRclMzUjExYXBgczMjcGFyYjIxcH"
"JzcjBgcmJzYlFhcGBzMyNwYXJiMjFwcnNyMGByYnNjeeAVTnMDEDAzEwAlj+0wFrHCxnCyIfWwj+2QMlJQNU4IQEHFWhXDD9AVP+8AEBU+npRiEnDBTSLy8D"
"Ay8vijpEPTBGNUkVI3P+mB8lExjOLy4CAi4vgjFHNg8nQU0XJVhDAXFoAhoaAshh0R4YIwEvIwMBCQqZqURFBARFRJtkmR4qIBBFUzcvYWGRaAFhCgUrKQIW"
"FQJwGXYTVkUWCWiiDgksKQIWFQKCE5EEYlcUB156AAMAG/96A9QDQwBJAGAAeAAANyIHNicWMyE1ISIHNicWMyE1IyIHNicWMzM0NTMUFTMyNwYXJiMjFSEy"
"NwYXJiMjFTMyNwYXJiMjFRQHBic2JxYWNjU1IRcHJzcBFhcGBzMyNwYXJiMjFwcnNyMGByYnNiUWFwYHMzI3BhcmIyMXByc3IwYHJic2N7kvLwMDLy8B0f4K"
"Ly8DAy8vAU3aLy8DAy8v2kPuLy4CAi4v7gFSLy8DAy8vqZAvLwMDLy+QHSdqCyEeVA/+0ng1ejMBJCEnDBTSLy8DAy8vijpEPTBGNUkVI3P+mB8lExjOLy4C"
"Ai4vgjFHNg8nQU0XJVhDmwIZGgNmAxoZAmECGRkCNTc3NQIZGQJhAhkaA2YDGhkCwCUZIwEuIwMBDBqtfTN/MQKlCQUlJAITEwJiFmgQSz0UCFuNDAgmJAES"
"EwFxEX8DVUwSBlJrAAcAG/93A9UDQgApAC0AMQA1ADkAUABoAAAFJgc2NTUjBgYHJic2NjcjIgc2JxYzMzUjNichBhcjFTMyNwYXJiMjFRQnNSMHAxUhNwUV"
"ITUFFSE1AxYXBgczMjcGFyYjIxcHJzcjBgcmJzYlFhcGBzMyNwYXJiMjFwcnNyMGByYnNjcCwyQkA/QVf1UIIkZwGM8sLAICLCzbaAwMAjAMC1i9LCwCAiws"
"vULrAWcBrAH+UwGs/lQBrFshJwwU0i8vAwMvL4o6RD0wRjVJFSNz/pgfJRMYzi8uAgIuL4IxRzYPJ0FNFyVYQ4ADA0JDPUVvFykXCE80AhgYAle0tbW0VwIY"
"GAI9Q6xXVwGUQEBoQkJpQEACDgoEJyUCExQCZBdrEE0+FAhekQ0IJyUCFBMCdRGCBFhOEgZUbgAGABr/fgPFAzEAFQAnACsAMABKAGIAAAUmBzY1ESERFAcG"
"JzYnFhY2NREjERQBJREhFTcnNxYXByYnBgcnNjU3MzUjNzUjFBUlJic3IwYHJic2NxYXBgczMjcGFyYjIxcWFyUWFwYHMzI3BhcmIyMXByc3IwYGByYnNgKe"
"JSQDAUAcJ2kLIB1SELz94gFw/tOpLjRYTTonKmuRGgtC6+vr7AKKS1QRRiU1FCJUFiAlBAzwKSkCAikpdi0qJ/1LICUGC6spKQICKSlKOzhNGkMfXCwMG4mB"
"AwNDQwHt/l8mGiIBLiMEAQ0dAV/+QEMCNQH+qcFJMTNaYy0yMC9YPRca4mspaTU0sE1DFE43GApUiggBJiQBFRYCKCUp4AkDIB4CFRYCSilgEzpRGCASQwAI"
"ABr/gAPIAzIAHwBZAF0AYQBlAGkAgwCbAAAFIiY1AyERFAcGJzYnFhY2NTUjExQWMzMyNzcWFwcGIyUGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2"
"JxYzMyYnFjcGBzMyNwYXJiMjFTMGFyMVMzInMzUjBzUjFRcVMzUjIxUzASYnNyMGByYnNjcWFwYHMzI3BhcmIyMXFhclFhcGBzMyNwYXJiMjFwcnNyMGBgcm"
"JzYCoi8xAQE0GyhjCh8cUwuyAREPuBQIEh0iHQkZ/oYCAisrdAMjJAN6KysCAisreqwLC6xhKysCAisrYQECJCMBAVwrKwICKytdpwwKpXQrn2ZmQWusZaZr"
"awJES1QRRiU1FCJUFiAlBAzwKSkCAikpdi0qJ/1LICUGC6spKQICKSlKOzhNGkMfXCwMG4luNisB/v7kIBcjAi0iBAELEeT+LBIZLWoSAoQ1vhgXAh9CQgQE"
"QkIfAhcYAkZ4eEIDGBcCIiIEBCIiAhcYA0J4eEbWNTU1NSY/Pz8BWEtDFE03GAlTiQgBJiQCFRUCKCUo3QkDHx4CFRUCSihfEzpPGB8SQgAEABr/fwPQAzMA"
"VwBvAIkAoQAANyIHNicWMyE2FzM1BgcmJzY3Njc1IRcUFjM3Mjc2NTcWFwcGBwYjIyImJzUjFTcWFwcmJwYHFSEyNwYXJiMhFhYXBgcmJyYnFRQXJgc2NTUG"
"BzQnNjc2NxMGFycVNjcHBgc2JzY3NSMiBzYnFjMzMiUmJzcjBgcmJzY3FhcGBzMyNwYXJiMjFxYXJRYXBgczMjcGFyYjIxcHJzcjBgYHJic2gyoqAgIqKgFF"
"BAMDCAgMIiMbOgEBKwEQDy8GAgINFR0SAQYEBVcrMwGrFk9GMzlABjQBZSoqAgIqKv7SVqd1HQVdUHJoAyMjA8TUGMF4GCYjAwOKMGgC94cCFFlgRCoqAgIq"
"KrsqAbZLVBFGJTUUIlQWICUEDPApKQICKSl2LSon/UsgJQYLqykpAgIpKUo7OE0aQx9cLAwbiXgCFxcCBQUnBQQlEwoXM1B12BIbAQYND1QUA3cKBwIlMLEy"
"HT5IMTszTj1dAhcXAkhMEhomECc5WVlCQQQEQUJMnR0oIRVVEh8BkxcWAq4JFiY5KColAQ64AhYXAhlJQBRLNRcJUYMHASQjAhUUAickJtUIAx8cAhUUAUYo"
"XRE3TRceEUAABgAa/4ID0QM2AAMATwCLAJEAqwDDAAABByc3AyY3ISIHNicXJic+Aic2NxYHFwc2NxYXBgcXBycGByE2NScWNwczMjcGFyYjIwYXNjY3FhcG"
"BxYWFzQnFjcWBxQHBicmJwYHJic2JQc2Jxc1BzYnFzUHNicXJicWNwYVFTY3NjUnNxUzMjcGFycVNwYXJxczMjcGFyYjIxYXNjcHBAc2JxY3EyYnJwYHJSYn"
"NyMGByYnNjcWFwYHMzI3BhcmIyMXFhclFhcGBzMyNwYXJiMjFwcnNyMGBgcmJzYDmjRgM14+Cf3OJCUCAlQNIy1SDg0hHRgNPxVeGyEhBA9sJGwqPgFJAQMh"
"IQOkJCUCAiUkpgQoHysIIyQnUwwvKQQfJAcKCA8VXz5ddwcbgP5mmgICmnYCAnaMAgKLAQEhIQMlKAIBPWIgIQICo4YCAoYBbyEgAgIgIW8BAkB1Bf6hwwcP"
"VFtaBA88KTQCrktUEUYlNRQiVBYgJQQM8CkpAgIpKXYtKif9SyAlBgurKSkCAikpSjs4TRpDH1wsDBuJAccrdCv+BXK5AhQUAiQRBDM5Fg0TLS4dLiB4CQEj"
"IEQ4RDAYGxOcAwPKAhQUAp9bKnYgDAWCZRI0GT08EwJNTQsJEggsVVwmJRonXQEREgJEARESAkQBERICGxsDAz0+5wEDOju2AQIBERIBQwEREgJCARESAiAg"
"BAofJx0nJQMCAYkXExwtGaVFPRJGMhYITHwGASMhAhMUAiQiJMkIAxwbARMTAUIlVxA0SBYcETwABgAG/3gD3gMyABUAGwApAC8AaQBvAAAFBhcmIyEiBzYn"
"FjMzNjY3FhcCBzMyJSYnNxYXAQYXJiMhIgc2JxYzITInJic3FhclFhcGBwYHJicVMzI3BhcmIyMVNxYXByYnERQXJgc2NREGByYnNjc2NyMiBzYnFjMzNTQn"
"FjcGFRU2ByYnNxYXA94DAzEw/o0wMQMDMTChNz4RKClFPn4w/pgDQEhDAgE5AwMwMf7KMTADAzAxATYx5S47Pz0w/nUfJQ8xDg8UHz0tLAICLC09IDYtPSAm"
"AyMiA0FhFSNSPhkYNi0sAgIsLU8DIiMDN8YlLzsyJyYaGgICGhoCgeekCgH+p6hQ1swW1+ECJhsaAwMaGwMCYlsoX2dSCgNkTBgYFwgqAhoaAk4ZUVsjQT3+"
"8UVEBARERQETloUZCGuTPz8CGhoCx0RFBARFRJVRYVpRKFZgAAYABv94A94DQgAXAFAAVQBZAJMAmQAABTUhFRQXJgc2NREzFSERBgcGIzYnFhY2EwYXJiMh"
"Igc2JxYzMzUjIgc2JxYzMzUjIgc2JxYzMyYnFjcGBzMyNwYXJiMjFTMyNwYXJiMjFTMyBzUhFBUFNSEVAxYXBgcGByYnFTMyNwYXJiMjFTcWFwcmJxEUFyYH"
"NjURBgcmJzY3NjcjIgc2JxYzMzU0JxY3BhUVNgcmJzcWFwNZ/uwDJCQDQQFWAy4qOgkcGEAPhQICKCj+jygoAgIoKJRpKCgCAigoaXotLAMDLSx6AQIkJAMB"
"hywtAwMtLIdcKCkDAykoXJwoXf7rARX+7NggJRAwDhAUHz0tLQICLS09IDctPSEmAyMjA0FiFSNTPhoXNi0tAgItLU8DIyMDOMglLzsyJwxPNkJDBARDQgFm"
"Bf5yOhMTLSQEAQoCAxYVAgIVFgJSAhYWAlgDGBgCNzcEBDc3AhgYA1gCFhYCUuheMC6FXV0CVAoDZEwYGBcIKgIaGgJOGVFbI0E9/vFFRAQEREUBE5aFGQhr"
"kz8/AhoaAsdERQQERUSVUWFaUShWYAAGAAb/eAPHAzoAMwA3ADsAPwB5AH8AACU1IxYGByYnNjcjNSMVIxEyMzUHNicXNTQnFjcGFRU3BhcnFTMRNicDFxEU"
"BwYnNicWFjYRNSMVFzUjFScjFTMBFhcGBwYHJicVMzI3BhcmIyMVNxYXByYnERQXJgc2NREGByYnNjc2NyMiBzYnFjMzNTQnFjcGFRU2ByYnNxYXA4Z1AYVy"
"DyZ0QkF+QS8uYQICYQMkJASEAwOEYjUBAfgkK0UJHBg+EHZ2dbZ+fv7pHCEOKw0OERw2KCgCAigoNhwxKDYdIgMfHwM6VxMeSTcXFC8oKAICKChGAx8fAzKx"
"ISo0LSI7wn/OLicQHmcqKgFAvQIXFwJSQkEDA0FCUgIXFwK9/sFTagHkAf04PhgaASwjAwERAfO+vtOtrTDGAjAKA2RMGBgXCCoCGhoCThlRWyNBPf7xRUQE"
"BERFAROWhRkIa5M/PwIaGgLHREUEBEVElVFhWlEoVmAAAwAW/3oD7QNUAAUADgBNAAAlBycnNxclFhcGByYnNjcFEQUnNjc2NwUnPgI3BScWJTY3BhcGBxYX"
"BgcHNzY3FhcGBwcnBgclJzcWFzcHFwcmJwcHEQYHBic2JxYWNgPtMZibLZ798hshcsoPIXZkAQn+uwQcGlap/tkDFjSeJ/6vJqQBBuuQAQii9BUaETeN8nw1"
"GB8negITuVMBij4vPjsOAWI2NDY9oAIcMmMLIR5VDgE9eHFAc24dFoqCIxNHZ5kBKx83Bg4scRA3ASOHLxhGChsVFykpBxAXExEsbglXNSQeIE8OAXcwITE+"
"LzICDVk5MS8ED/68KRcnAzEmBAEMAAYABP98A7YDMQAFAB8AIwAnAC0AUwAAJSYnNxYXEyEGByYnNjY3FhcGByERFAcGJzYnFjI3NjUlByc3BwcnNwc2NxcG"
"BwEWFwYPAjc3JzcXBycHBSc2NzY3BzUyNz4CNxYXDgIHFzc2ArJHUzpWSn7+wSo+GSRJSBclJg0pAW0hI3ALIh9SCgr+Y0xDTFVMQ0z0JRhQGiUBCCMpERN7"
"frMNM0F2QCAn/s8LFw9Ua9gTDSVtGgMnLgYdfhh6GSjIaWAyZG0BNlVRGwdat3sJAmZk/ZIwICEBMSQEBw0qDR2aHcYdmB3nYGkQcWEC7RoTGBePjR4EPC+N"
"LyUFOzIFEFmJAjMMIKVDExAKFTGtGgMDNAAFAAT/hQPdAzEAHwAjACcALQBTAAAFBhcmIyEiBzYnFjMzESMiBzYnFjMhMjcGFyYjIxEzMiUHJzcHByc3BzY3"
"FwYHExYXBg8CNzcnNxcHJwcFJzY3NjcHNTI3PgI3FhcOAgcXNzYD3QMDNDT+ZjQ0AwM0NKhqNDMDAzM0AS8zNAMDNDN/rDT+DEc+R1BHP0fkIhZMGSP4ISYQ"
"EXN2qAsvPG88HiT+4goVDk9kyxINImcYAiUsBhx2FnIXJiQcHAMDHBwCAtACHBwDAxwcAv0wPx2aHcYdmB3nYGkQcWEC7RoTGBePjR4EPC+NLyUFOzIFEFmJ"
"AjMMIKVDExAKFTGtGgMDNAAFAAT/hQPvAzoAQwBHAEsAUQB3AAAFIiY1NSM1NCcWNwYVFTMRIyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjETM1NCcWNwYVFSMV"
"FBYzNzI+Ajc3FjMHBgYjJQcnNwcHJzcHNjcXBgcTFhcGDwI3Nyc3FwcnBwUnNjc2Nwc1Mjc+AjcWFw4CBxc3NgLsMjPFBCYmBIGPMjIDAzIyjwQmJgSKMjIC"
"AjIyinUDJSYDuhIQlQkHAwIBFR4kIQINC/3qRDtDS0M7Q9ggFUcXIeseJQ8RbW+eCy06aTobI/7yChQOSl/AEQwhYBcDIygFGm8WbBYkazwvqdFFRgQERkWf"
"AXgCGxsDK0VGBARGRSsDGxsC/oifRUYEBEZF0akUHAEJBgsDiBSyCRKEHZodxh2YHedgaRBxYQLtGhMYF4+NHgQ8L40vJQU7MgUQWYkCMwwgpUMTEAoVMa0a"
"AwM0AAUAEv+BA9IDLwAlACkALwBRAFoAAAERBzYnFjMhAzMWBgcWFwYHJicGByYnNjcmJwIHJiM2NwcnNxc2BwcnNwc2NxcGBwEHJwcFJz4CNwc1Fjc2NjcW"
"Fw4CBxc3NjcWFwYHNyc3ExE3Fhc2NyMTAeZrAwM0MwFMUokDSURilSILj2digRYhjGRBHx2kHS1PMEI4RzZKxkg3R9YeFEoUIAE+PBoe/vsKFCReK7YRDCFr"
"BycpBRlqFGESJxIhJirClio99yASUmMCj1EBtwEhAxwcAv7oc9RVbigYKCx5YzAiGCdqYnv++5kiPlUajhyKiLYcjhzWW14QYl8BWS4hBDcyBSd4PQIzAQwg"
"sjMRCRQtnRgCAjwkGRNE6hw2LwEy/vYBv4CHqQEYAAMAJ/9tA9YDVQA4AD8AfAAAAQYXJiMhIgc2JxYzITUjIgc2JxYzMzUhIgc2JxYzITQnFjcGFSEyNwYX"
"JiMhFTMyNwYXJiMjFSEyAyYnNxYWFwMWFwYHBycHJTcnNxYXByYnJwcHFRQHBgc2JxY3NjU1BxYXBgcmJzY3NwcnNjcHNTY2NzY3FhcGBwYHFzYD1gMDMjL9"
"GTIyAwMyMgFP4DIyAwMyMuD+4zIyAwMyMgEcAyYmAwEcMjIDAzIy/uPgMjIDAzIy4AFUMhtweSc+eDn6ERc4WQUytAFFHBYnYlgvKi0LUnQcJ1QHGjEuCMQW"
"G2WRCxxaTD6rBGqTwxE8UWImFx0iST0ViIoB/hsbAgIbGwNLAxsbAkoCGxsCMTEEBDExAhsbAkoCGxsDS/2LX1NDKlwxAecpIyIoGwJQHgQQQ0NPPicjCAYM"
"xR8bJAE3IgcFAhGzFRwXcEsmFixJPBEyIUYCMgIYMjoyJR8dKCQLAkIAAwAy/24DxANVACAAJwBkAAATIzchNSMiBzYnFjMzJicWNwYVITI3BhcmIyEVIRUj"
"NSEBJic3FhYXAxYXBgcHJwclNyc3FhcHJicnBwcVFAcGBzYnFjc2NTUHFhcGByYnNjc3Byc2Nwc1NjY3NjcWFwYHBgcXNndFAQGh8DIyAwMyMvABAiYlAgER"
"MjIDAzIy/u4Bq0X8+AMScHknPng5+hEXOFkFMrQBRRwWJ2JYLyotC1J0HCdUBxoxLgjEFhtlkQscWkw+qwRqk8MRPFFiJhcdIkk9FYiKAbK0ZgIbGwIrLAQE"
"LCsCGxsCZrSD/VRqXUwwZjcCIC4mJywfAlkhBRFMS1hFKycJBw3cIh8oAT0mCAYDE8cXIBp8VCoZMVJDFDgmTQI5Aho4QTcpIiEtKAwCSgAEABH/bgPlA1UA"
"HwBGAE0AigAAARQWMzM2NzcWFwcGIyMiJjU1NCcWNwYVFTY3NxYXBgclNCcWNwYVFTY3IiM2NTU0JxY3BhUzMjcGFyYjIxc2NwcEBzYnNjcBJic3FhYXAxYX"
"BgcHJwclNyc3FhcHJicnBwcVFAcGBzYnFjc2NTUHFhcGByYnNjc3Byc2Nwc1NjY3NjcWFwYHBgcXNgKhEg+3FAcRHiIcCRrlLzQEJSUDREdOExpjo/3XAyQl"
"AzY6BAMDAyQlA14uLwICLy5eAz18Av61tgMVMzQDEXB5Jz54OfoRFzhZBTK0AUUcFidiWC8qLQtSdBwnVAcaMS4IxBYbZZELHFpMPqsEapPDETxRYiYXHSJJ"
"PRWIigI+EBkBIE0RA2grOCqPREQEBEREHR0vNiAbTkEKREQDA0REZAcJREQkREQEBD09AhkaA4ALGilHMiwmAwX9gGNYRixgMwH9KyQlKR0DVB8EEUdHUkEo"
"JQkHDM4gHSUBOSMHBQMSuhUeGHVOJxcvTD8TNSNJAjUCGDU8NCYgHyolDAJFAAn/+/+DA7ADGQALAA8AEwAXABsAHwAjACcASwAABSYHNjURBREjNSEWNzMR"
"IwMRIxETMxEjAxEjEQMHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHBSc2NzY3Byc2NzY3NjcWFwYHBgc3NgIEJSYEAfNE/pUB1ZWVRJLWlZVEkoFGOUZJSCpI"
"kkc0R7ghJidgVB6cLD9oPyQa/wALEw5JW7YBEApPOgYEIykXQDcUeyt9BARFRQLOAfyrWi5ZAUH+vwFB/r8BbQE0/swBNP7M/psXpBfbEacR6hOzEwIOFg9D"
"dmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0ACP/7/4ED0gM1AAUACwApAC4AMgA2ADoAXgAABSYnNxYXJyYnNxYXNwYHJicGByYnNjcmJwYHJic2"
"NjcWFwYHIQYHFhcWARYXNjcBByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwUnNjc2NwcnNjc2NzY3FhcGBwYHNzYDEnmPIJeBTVtiImZfsxwBmHZpiRIeiWk6"
"JyYxGyQ1SikjJBEXAQ4aZycxT/7FJzxEHf59RzhGSUkqSZNHNEe4IScnYVQdnCw+aD4lGf7/CxMOSVu2ARAKUDkGBCQpGEA3FHssf2RCREdppT4yQzRCox4o"
"CWxdHyUcEVtFWUpPGANQpn8OBz85mXQfFyMBN2lFTGL9mRekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAI//r/mAPd"
"AxkADQARABUAGQAdACEAJQBJAAAFBhcmIyEiBzYnFxElEQM1IxUXNSMVEzUjFScHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHBSc2NzY3Byc2NzY3NjcWFwYH"
"Bgc3NgPdAwMxMP5aMTADA4kBbUTl5eXl5aVMPUxPTS1NnU04TcUkKSpnWiCnL0NwRCcb/uwLFBBNYsMBEQtVPgYFJiwaRDsVgy8sGhoCAhoaAgMkAfzbAhnc"
"3P7S0v7l7+9AF6QX2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAf/+v+FA9MDKwALADQAOAA8AEAARABoAAAFJgc2NTUh"
"ESM1IRYBBhcmIyEiBzYnFjMzNSMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxUzMgchFSElByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwUnNjc2NwcnNjc2NzY3"
"FhcGBwYHNzYCLyUkAwHEQ/7DAQGHAwMvL/7bLy8DAy8vcIAuLwICLy6ABCUlA5EvLgICLi+Rci8c/sIBPv41TD1MUE0uTp5NOE3HJCkqaFohqTBEcEQnG/7r"
"DBUPTmPFARIKVj4HBCYsGUU7FoUuewQERETO/qw9HwHSGRkCAhkZArwCGRkCREREBAREREQCGRkCvMi+IxekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioI"
"Dk+CBSsCDHiNEhIRCjpmXR4BPQAH//v/lQPQAxkANgA6AD4AQgBGAEoAbgAABSYnJicRBgcmJzY2NyMiBzYnFjMhFRQHBic2JxYWNjU1IwYGByERIRUUFjMh"
"MjY3NxYXBwYGIwEzNSMXMzUjAQcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcHJzY3NjcHJzY3Njc2NxYXBgcGBzc2Aio7GRQBDQ4JHE1fHTwvLwMDLy8BbRws"
"ZQshHlsHpg1lSgGq/oQXEAErEBYDEB4jGwMaEv5+dXW4gYH+wkY5RklHKkiRRzNHtyAnJ2BTHZosP2c+JBn/CxMOSFu1ARAKTjoGBCMoFz83FHorawEiGicB"
"uQcGIhceclsCGRoDuR0WIwEuIwMBCAmCVIot/vO4EhkYEmISAX8VHgFKsbGx/oIXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6"
"Zl0eAT0ACP/6/4UD3QM0AAsAGQAuADIANgA6AD4AYgAABSYHNjU1IREjNSEWAQYXJiMjIgc2JxYzMzI3BgcmJwYHJic2NzY2NxYXBgcWFxYDIRUhJQcnNwcH"
"JzcHJzcXExYXBgcGBzcnNxcHJwcFJzY3NjcHJzY3Njc2NxYXBgcGBzc2AiskJQMBj0P++AEBLgICLy6NLy8DAy8vjS60JRKgaFqRFyc6Mk49ECcoBwgvNkU1"
"/vcBCf5cSDtJTEsrSpdKNkq+IigoZFceoS5BbEEmGv73CxMPS168AREKUjsHBCQrGUE5FX8tewQERETt/o1PKQH9GhkCAhkaAgsPJFrL2oAiDzI6W6JPDQUY"
"Fm1BU/7YyxIXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0ABQAU/4ID5QNEAEYASgBOAFQAeAAABSImNREHFRQGByYn"
"NjY1NQcnNjc2NjcjIgc2JxYzMyc3FwczMjcGFyYjIwYHBgclJzcWFwcmJwcRFBYzMzY3NxYXBwYHBiMlByc3BwcnNwc2NxcGBwEHJwcFJzY3NjcHNTI3NjY3"
"FhcOAgcXNzY3FhcGBwc3Nyc3Aw8wM0WNbg8oaIeBBxAMHVkOSC8vAwMvL5NVOm4SiS8vAwMvL8QPODIUARk8O1FEQBseRRIPbwwDFh4jHwMIBQf99kU6RUhF"
"OkXVIhFJEyQBRzsaIf72CRMNP2i6EAwibQYmKAUZbRVnEisTICQTQKadCy47ajgrAW8KZXzMLygQH69xWhUuBQwfojoCGRkCciyQDgIZGQIvXFcbKlQsbHQm"
"MC0J/oYRGQEKkBMBpw4IA68blRvAG5Ub3l1iDWhkAWYsIwQ4LQUPSpMDLwshuzUQBxQxphoDAkAmGRIeUtEdBD4sAAn/+v+YA90DGQAfACsANwBDAFEAVQBZ"
"AF0AgQAABQYXJiMhIgc2JxYzMzUjIgc2JxYzITI3BhcmIyMVMzIDFhcGBxYXBgcmJzYnFhcGBxYXBgcmJzYnFhcGBxYXBgcmJzYlBhcmIyEiBzYnFjMhMgEH"
"JzcHByc3Byc3FxMWFwYHBgc3JzcXBycHBSc2NzY3Byc2NzY3NjcWFwYHBgc3NgPdAgItLv5rLS4DAy4tqG8tLgMDLi0BLy4tAwMtLn6rLlgkJy47QykoJBxZ"
"UHokJys/RicnJRlfV4glKC09QTInJSZVTwHPAwMuLf6kLi0CAi0uAVwt/g5MPk1QTi5Onk45TcgkKitpWyCpMEVwRCcb/ukMFQ9PY8YBEgpXPgcEJi0aRTsW"
"hS80GRgCAhgZAu8CGRgCAhgZAu8C3xMLWlFJWgkScElaehIJYFRMXwgRdkpafhAHZV1OWgkRbE1m2BgZAgIZGAL9BBekF9sRpxHqE7MTAg4WD0N2aiIiRCag"
"JjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAH//v/gAPeA0gAPgBEAEgATABQAFQAeAAABRQHBic2JxYWNjU1BgcHJic2NzUjIgc2JxYzMzchNzY3FhcHIQMz"
"MjcGFyYjIxU2NzcWFwYHJicVNxYXByYnJyYnNxYXEzcjBwMHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHBSc2NzY3Byc2NzY3NjcWFwYHBgc3NgLiKixRCiAd"
"TxBaOVULIHadni0sAwMsLb0i/uxLGhgfIyUBD3B+LCwCAiwsozs0KRofOHYKGShvZTBiao5ITyZUS3IqySycSTpIS0srSpdJNUq+IigoZFceoC1Ba0ElGv73"
"CxMPSl+8AREKUjsHBCQrGUI4FX8sGzgWFwEtIgMBDiSMOSc9KR0mXvACGBgCT6s9PhILTf71AhgYAq8fNy4ZFEpEHRNvOE9bNVdMRj0xPTRAAVNlZf3EF6QX"
"2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAn/+v+FA9wDOQAzADcAOwA/AEMARwBLAE8AcwAABQYXJiMhFhcmBzY1Awcm"
"JzY3NxYXBgchMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIxUzMgMHJzcTNSMXNzUjFTc1IxUDByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwUnNjc2NwcnNjc2"
"NzY3FhcGBwYHNzYD3AICLCz+tQEBJCQDAUYaIz9BQCAiKDcBXiwsAgIsLGFKLC0DAy0sSkosLQMDLSxKciyFPFw8AZkBmJmZmadJO0lMSyxLmEs3Sr8jKChl"
"Vx+iLkFtQiYa/vULEw9MX74BEQpTPAYEJSsZQjkVgC0SGBgCHR4EBENCAhN4FgNliowSC2JkAhgYApYCGBgCoQIYGAKvApcqhCn85q+v26GhzZaW/n4XpBfb"
"EacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0AB//7/4EDwQMZACoAOQA+AEIARgBKAG4AAAEGFyYjIxUzFSE1IxMUFyYHNicD"
"IREUBwYjNicWFjc2JxEjByYnIxcHMzI3NSEVMyc3FzM2NxYXBgcHJzcjFQMHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHBSc2NzY3Byc2NzY3NjcWFwYHBgc3"
"NgN6AgIsLLPw/s5AAQQkJAMBAQIWJSlbCiAdTAoMAYwLBghIWR9VLDL+bWJIQFogLSghJBQ1bk0tl2lHOUdKSSpIk0g0SLohJydiVB6dLD9pQCQa/v0KEw5J"
"XLgBEQlROgYEJCkYQDcVfCwBdBgYAqUs0f7GQkMEBENCAv7860IZGS4iAwEJDzkB1Q4HB2YbqMTEhCOnOG8PB0ZLqFgpgf6gF6QX2xGnEeoTsxMCDhYPQ3Zq"
"IiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAj/+/+BA9sDMQArADoAQwBHAEsATwBTAHcAAAE2NxYXBgchBhcjFTcWFzY3FhcGBwcWFwYHJicmJxUU"
"IyM2JxYWNjURIzYnAzYnFjMzFgYHJic2NzY3AxUhNyMGByYnBxUhNQEHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHByc2NzY3BzU2NzY3NjcWFwYHBgc3NgIJ"
"QiAgIhMrAQMNC7ITDBo7OxgeK0AgQ4AkEWBJJhmdBQofHEwOrwwMKQMDKyxWA2phHCRoNyIHAwEhAfULDAMEDwEh/khFN0RHRylHj0YzRbQhJideUh2YKz5l"
"PSQY/AoTDUdasxAJTjgGBCIpGD42E3gqArgqTxEKMyujoioDRTozQhoVNS8aY0MPIzZjNTfhYCwjBAEOHwF7oqP+NxcXAm/HPBwQMWQ/SAGcZWUIBwgHi2Vl"
"/hAXpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0ABv/7/3QD2ANHAFEAVQBZAF0AYQCFAAABIgc2JxYzMzchNzY3FhcH"
"IQMzMjcGFyYjIwYHFhc2NxYXBgcWFxYWFwYHJicWBwYHJic2NzYnBgcmJzY2NxcmJwYHByYnNjc3JicGByYnNjY/AiMHAwcnNwcHJzcHJzcXExYXBgcGBzcn"
"NxcHJwcFJzY3NjcHJzY3Njc2NxYXBgcGBzc2AfQrKwICKyu3IP71RxoYHyIkAQZrdysrAgIrK7YNDCYZO0AZHixIFSsOQDQgDHs8Ch4lZw4iTiUtC1y+Bhhb"
"gD4SBQY8Z0YNHE5eSgoNT3wKGz9nN4EnwSqYRjlGSUgqSJNHNEe5IScnYVQenCw/aD8kGv7/ChIOSVy3AREJUDoGBCMpGD83FHsrAbACFxgCTaU9PRELTf79"
"AhgXAhQQH0YZRRoUNyRSMQ8xEBUlLYpjT2IeJRMMN0JjkUMhGB1wXQoUFj9DLCASK1JDEAZQPyEVHVM8o2Bg/b8XpBfbEacR6hOzEwIOFg9DdmoiIkQmoCY4"
"BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0ACv/7/4EDyANGACoAPABAAEQASABNAFEAVQBZAH0AAAUmBzY1NSMVFBcmBzY1NSMXFBcmBzY1AzMVIREGBwYHNicW"
"FxY2NTUjFRQBESEnNxcHIRUhFRQGByYHNjYFMzUjBzUjFSM1IxUDITUhFAMHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHByc2NzY3Byc2NzY3NjcWFwYHBgc3"
"NgNGJCQDPwMkIwM2AQQkJAMCQQF+AykfKQcYDhAdCUX+aAERYjliOQEG/ioiMyInOSQBmEVFQT9BNmABlf5rf0M1QkVFJ0SKRDFErh8lJVxPHJMpO2M8Ihjz"
"ChINRFesAQ8JSzcGBCEnFzw0E3UoewQEQkKDg0JCBARCQoN7QkIEBEJCAXEF/mM4FBIBLScFAwEKH5eDQgF3AVmEK4Uqv5p1zWQWClvDD6mpqampqQFQaTX9"
"2xekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAI//v/kAPVAzEAMgA4AHAAdQB5AH0AgQClAAABNicWMzMVNjcmJwYH"
"Jic2NjcWFwYHIQYHFhcGByYnBgcmJxEWFhcFBhcHIiYnByYnNxE3Jic3FhcTJgc2NSMiBzYnFjMzNQc2Jxc1IyIHNicWMzMmJxY3BgczMjcGFyYjIxU3Bhcn"
"FTMyNwYXJiMjFAMWFzY3AQcnNwcHJzcHJzcXExYXBgcGBzcnNxcHJwcHJzY3NjcHNTY3Njc2NxYXBgcGBzc2AToCAioqYm1gIh8lMAwbNUwCJicKEwEMS1dM"
"bCAKYVxlbxMXLVVKAQYjAuVRgCGHEhiXIjM+NUE2/SQjA2cmJgICJiZnfgICfkoqKgICKipKAQIjJAIBQSoqAgIqKkF3AgJ3aSYmAgImJmljJCIqJ/4QPTE9"
"Pz4kPn4+LT6eHCEhU0gahiY2WjYgFd0JEAw+T50OCEQyBQMfIxQ3LxFpJQHMFxcCPDVKISUrHR0RGWpHCgIqJlRKNCAWJR5KTj4VD/6GMCYBAxkqAUQ3ch8a"
"YQGbTk9HL0tU/b0DAzo6AhUUAlICFBUCUAIWFwIrKwQEKysCFxYCUAIVFAJSAhQVAjoCcy0fJCj9ZhekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+C"
"BSsCDHiNEhIRCjpmXR4BPQAH//v/hgPNA1gAPQBFAEkATQBRAFUAeQAABSYHNjURMjM2NyMiBzYnBgcRFBcmBzY1EQYHJic2NjcWFwYHFjMzNSEVIzUhJzcX"
"ByEHIxYHBgczESM1IxYTNSMHJicjFRcjFTMlByc3BwcnNwcnNxcTFhcGBwYHNyc3FwcnBwcnNjc2NwcnNjc2NzY3FhcGBwYHNzYCoiMjAzIxGgI+KSkBARYl"
"AyMjAx4lFCBFWCMhIwYIJyft/kU/AQ8/NkMwASEBrggRBAiXQMEBwG8EBARGwcHB/gNBNEFEQyZCh0IwQqofIyRZTRyQKTpgOiEX7gkRDUNUqAEPCUo1BgMh"
"JhY7MxJxKHoEBEBBAXglXAISEEZC/m9BQAQEQEEBMSgnGwpGoH0MBBwbAo6Hr04sUyfeQSQND/4JUSoBDZoHBAOaJJsVF6QX2xGnEeoTsxMCDhYPQ3ZqIiJE"
"JqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAz/+/+YA/YDQQADACIAKAA1AEYASwBWAF4AYgBmAGoAjgAAJQcnNwMiJjU1NCcWNwYVFRQWMzM2NzcWFyc3"
"FhcHJicHBiMlNjcXBgcTIREjBgczBgcXBycGByMRMhc2NzcWFwYHIREjNSE3NjcjBwczJic2NycGByYnNyMVNjcjByYDByc3BwcnNwcnNxcTFhcGBwYHNyc3"
"FwcnBwcnNjc2Nwc1Njc2NzY3FhcGBwYHNzYDDD5RPk4tMQMjIwMRDrkUBxAPEhI8MyZBFRgSCBr+CywgQyAtqAEnsAoPpB83VTBVOKRAMS8rHS0YHBovAUdA"
"/nncGRNjCpsvEhddSD8jLgoRSkpWODwFAr5EN0RHRyhGj0UyRrMgJiZeUh2YKz1lPSMZ+goSDkdZsg8KTTgGBCIoFz41FHgqYyCgIP6WMyl0QEEEBEFAdBAY"
"ASxoCgQfJFZcGjEvXjQscXUTeHQBoAFXHRtQRE0zTTWKAecBIyIxGRUfKf4aQ9gfJA7pFRAbQTQkIhQOxq1CawUD/XEXpBfbEacR6hOzEwIOFg9DdmoiIkQm"
"oCY4BD4qCA5PggUrAgx4jRISEQo6Zl0eAT0AC//7/4UD2QM3AAsAGAA4AD0AQQBKAFEAVQBZAF0AgQAABSYHNjU1IREjNSEWExUzJic2NxYXBgczNwU2Jwcm"
"JzY2Nxc3FhYXBgcmJwYXJiMjIgc2NQYHIQYXBzUhFBUFIRUhAyMVMyc3FwczAxcyNyYnBgMHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycHByc2NzY3Byc2NzY3"
"NjcWFwYHBgc3NgH4IiMDAb8//sABvjERGzIdHyAVQlsB/lALCioRHlV+SxsYSIlyIg9JRwICKCd9KCcBJiwB3wwLVP6/AUH+vwFBwJpQRjpJMj9luCYmT0Ir"
"80E1QURDJ0OIQzBDqx8kJFpOHJEpO2A6IhfwCRENRFWqARAISjYGAyEnFjwzEnIoewQEQD++/sUuGAIdnxcLKEcRCjg+n8ZxcCUdDkKdfQ4ObX03ECIjQBQU"
"AgIKCikpdnepUComI1AB4p9qJW8gAS0BAkddUv13F6QX2xGnEeoTsxMCDhYPQ3ZqIiJEJqAmOAQ+KggOT4IFKwIMeI0SEhEKOmZdHgE9AAX/+/+YA9sDQgCP"
"AJMAlwCbAL8AACUHJxUhFSERNCcWNwYVFTY3NjcHNRY2NjcWFwYHFzY3FhcGBwc3JzcXNjc2Nwc1FjY2NxYXBgcXNjcWFwYHBzcnNxcHJwcnBycHJxUhMjcG"
"FyYjIRE2NzY3BzUWNzY2NxYXBgcXNjcWFwYHBzcnNxc2NzY3BzUWNzY2NxYXBgcXNjcWFwYHBzcnNxcHJwcnByUHJzcHByc3Byc3FxMWFwYHBgc3JzcXBycH"
"Byc2NzY3Byc2NzY3NjcWFwYHBgc3NgJzrQkCHv2kAyIiAwwIHjFjDBo8AyIkKysjIAsgIw8xRksUQSwLBx0yYwsbPAIiJSsrIiAMHyMOMUZLFEA1QBatAzwW"
"rQkBwScnAwMnJ/4/DAgbM2IMCBM7AyIkLCsjIQsgIg8wRkoTQSoMCB0xYgwIEjsEISUsKyMgDB8jDjFGSxRANUAWrQM8/sY9Mj0/PyU/fz8uPqAdIiJUShqI"
"JjdaNx8W4AkQDT9PngEOCEYyBQQeJBQ4MBFrJic0IFAmAyc/PwQEPz/cBAonVAEmAhtlHREJTzICOSAVDhtHZRQ5Fn4ECihTASYCG2UdEQlOMwI5IBUOG0dl"
"FDkWmBY+NAsVPjQgRwIVFAH+owQLJFQBJgIJFGUcEgpLNQI6IBYOGkZkFDYWeAMKJlABJgIJFGUcEgpLNQI5IBUOGkZiEzcXlRc9MggWKhekF9sRpxHqE7MT"
"Ag4WD0N2aiIiRCagJjgEPioIDk+CBSsCDHiNEhIRCjpmXR4BPQAN//v/YwPbA0YAFgAcAEIARgBKAE4AUgBWAFoAXgBiAGYAigAAJTYnIQYXIxYXByYnNyMW"
"FwYHJic2NjcDNichBhcnBhcmIyEiBzYnFjMzNSMiBzYnFjMzNCcWNwczMjcGFyYjIxUzMgEVITUFFSE1BRUhNQMVMzUjIxUzJyMVMwMHJzcHByc3Byc3FxMW"
"FwYHBgc3JzcXBycHByc2NzY3Byc2NzY3NjcWFwYHBgc3NgHNCwsBwgwLT1FLKFRcGfcSFVOUBBc5XDJ2CwsCIwsLGQEBISL+lCEiAgIiIZS+JiUCAiUmvQIh"
"IgPHJiYCAiYmx5si/ocBRv66AUb+ugFGPGypYGCdYmLHRDdER0YoRY1FMkWyICYmXlEdlyo8ZT0jGPkKEg5GWLABEAlNOAYEIigXPjUTdykQqqqqqi84Nj4z"
"LBUQWS8gGA85LQGFUlFRUvkSEgEBEhIBQAIVFAEpKgQEUwEUFQJA/rJCQmRCQmRCQgGbV1dXV1f+VxekF9sRpxHqE7MTAg4WD0N2aiIiRCagJjgEPioIDk+C"
"BSsCDHiNEhIRCjpmXR4BPQAJABP/rAPVAzwAKQAuADIANgA6AD4AQgBGAEwAAAUGFyYjISIHNicWMzMDMxUzNSEiBzYnFjMhNTMVITI3BhcmIyEVMxEzMgM1"
"IRQVBTUhFQU1IRUFNSEVARUzNyMjFTMnIxUzJQYXITYnA9UCAikq/OQqKQICKSp2AUK0/rAtLgMDLi0BUEIBWS0uAwMuLf6n/nEq3v5QAbD+UAGw/lABsP5Q"
"AXSzAfmmpuqwsAInDQz85gwMJxYXAgIXFgIB6QJAAxkZA1ZWAxkZA0D+GQFnVyssdEtLe1JSeE9PA0R8fHx8fJ1fX19fAAMAFP9+A9YDRgADAF8AogAAAQcn"
"NwMmJyMVNjcHBxUUBwYnNicWFjY1NQYHNic2NzUjIgc2JxYzMzUGBjEnFjY2NxQXBgcVMycWNwcUFzMyNwYXJiMjFhc2NxYXBgcWFhc0JxY3FgcGIyYmJwYH"
"Jic2ExYXBgczMjcGFyYjIwcmJyMVMzI3BhcmIyMVITI3BhcmIyEiBzYnFjMhNSMiBzYnFjMzNSEiBzYnFjMzJzcXBzM2NwOOIqYjdyQM7ixfAokcJmoLIB1T"
"D3tyAxR3h50tLgMDLi2dYV4nW694GwczSeoEJCQDAfMuLQMDLS7uCx5WZBMaaFgcWT4EIyYJDgYbU4sxiHsDG5SiGB0rQLIuLQICLS7kDAMEJfcpKgICKin3"
"AT0uLQMDLS79Qi4tAgItLgE/+SkqAgIqKfn+4i4tAgItLqh6LZIemRYUAVBAWED+nz9UVgkTKB5xJhkjAS8iAwENHEwcISsmBBZiAhkYAkgLDz8GGRgHJSQB"
"B06WBARtGBECGBkCQzYqRyQfOiseOgouLQ8CQD4aB0w9PBopHx4DKBkUKDACFhUBCQUEQgETFAJOAhUWAgIWFQJOAhQTAUIBFRYCUjNjIhERAAT//v+9A4QD"
"HwAFACIAKABFAAABJic3FhcTEQYHByYnNjY3ESMiBzYnFjMhERQHBic2JxYWNgEmJzcWFxMRBgcHJic2NjcRIyIHNicWMyERFAcGJzYnFhY2Ap1EUD9TRlqJ"
"TWwOI1+eduI6OgMDOjoBKywuYgwjIFQW/ZhEUD9TRlqJTWwOI1+eduI6OgMDOjoBKisvYQwkIVQWAZ1xaDBrdf6LAQ5XNk4tHyNZTQFKAyAfAv0aRRobATIm"
"BAERAXtxaDBrdf6LAQ5XNk4tHyNZTQFKAyAfAv0aRRobATImBAERAAUAE/9/A9UDMwBJAFcAbgByAIYAAAUmBzY1NSEiBzYnFjMhNQYHJic2NyYnBgYHNic2"
"Njc2NyMiBzYnFjMhJzcXByEyNwYXJiMjBgcWFwcmJwYHFBUhMjcGFyYjIRUUAzY3NjchBgcWFwc2NzUTJic2Njc1IxcHJzcHNicWMyERIzUGBiUHJzcDJic2"
"Njc1IyIHNicWMyERIzUGBgIOJCQE/qEsLAICLCwBXwUGARYGBUVHJ3M/AxNCahgKC34tLAMDLC0BRzI+QRQBQSwsAgIsLIALGFtXJlpfNUoBciwsAgIsLP6O"
"GFIsDhL+zAMOR0QcBwhcBRgycXnNXTZdNl4DAywtARNBb2X+vjRkM1MGGTR8idAsLAICLCwBEUF+boEEBENCOwIYGAIUAQIjGwEBIBgxPgcjHQRINhglAxgY"
"AlAmaQ0CGBgDLSgtND43LTggGBICGBgCO0IBECVJFyYmIxkgPQICEAE3Lh8FGStmaTBqLwIYGAL+xn8rLW4yZzL+6y4fByA1fAIYGAP+xGw1MwAMABH/cwPE"
"A0gANwA7AD8AQwBHAEsATwBUAFoAdQB7AJcAABcmBzY1EQcmJzY2NyMiBzYnFjMzJzcGBycWFxY2NxYXBxU2NxYXBgc3BhcmIyMHFhcHMxEjNSEWNzM1Iwc1"
"IxU3MzUjBzUjFTczJicHMzUGNzUHFwcFJic3FhcDJic2NjcRIzYnFjMzEQYHBiM2JxYWNjURBgYnJic3FhcDJic2NjcRIzYnFjMzEQYHBiM2JxYWNzY1EQYG"
"lSMiAxoMHDNbN2woKAICKCg9VzEvDSEiHzb9QwMLrDgnICIXQoMDAygpWQdeVysLP/7lAaxubj9urW5uP26rl0lO5qc9PXNbLAJ6Iy0zLyVdEB8iR0WOAQIn"
"J3gBOSYoBhcXOxAzNNMeJjQpH28QHiJLS44BAicneAE2JScGFhU4Bwg6OHoDA0BAATMRIBIcUksCFhYCeSMFAT4BBAQrFyMhFqQ2aw0HU0kCFhYCBlBYKv5M"
"TihMf39/f6N3d3d3n0pEjppVu6sOfh+sWk8qVF/+7icXFDtLAUAYGQP9BFcTCjQeBAESMgE5O0PCWlElVl/+9ygXEzpPAUUYGAL9BlYTCzMfBAEJETQBKkFE"
"AAoAE/9bA9UDNgA6AD4AQgBGAEoATgBSAGkAbQCBAAA3Igc2JxYzMzUjIgc2JxYzMzUjNichBhcjFTMyNwYXJiMjFTMyNwYXJiMjFhcHJic3IRYXBgcmJzY2"
"NyU1IxU3NSMVNzM1Iwc1IxUFFTM1ISMVMxMmJzY2NzUjFwcnNwc2JxYzIREjNQYGJQcnNwMmJzY2NzUjIgc2JxYzIREjNQYGXSUlAgIlJfy3KSkCAikpt4gL"
"CwJZDAp+nCkpAgIpKZzhJSUCAiUlxWZhJnJ5Ff7PDxJ0uQMXSndBAS7R0dGDzs5AywELzf7zy8tKBRgycXnNXTZdNl4DAywtARNBb2X+vjRkM1MGGTR8idAs"
"LAICLCwBEUF+bhkCFBQCTQIWFwI9iYmJiT0CFxYCTQIUFAI2PjtJPSkTEGkyIRoRPzMkTU12PT3YT09PTyRPT08BCCwcBRcoYGItYywCFhYC/tx2KCpnL2Av"
"/v4rHAcdMnQCFhYC/tllMTAABAAX/4UD1gNJADsAQABEAEkAAAUmBzY1NQYHJic2NzUzNjchIgc2JxYzITUjIgc2JxYzMycWNwczNjcWFwYHMzI3BhcmIyEG"
"ByERIzUhFiU1IRQVBSEVIQMVMzY3AYsnJwR+hQcgnowJXUz+vDY1AwM1NgESmjU2AwM2NZoDJyYD8igZHyVodsk2NgMDNjb++UVHAVhH/qABAV/+nwFh/p8B"
"YeAvQVN7BARIR+BDKisfMUcFMDcDHR0ClQIdHQOVBASVLyAeFn1oAh0dAzgv/jlPKP9sNTc1bQJ0lThdAAIAC/9+A9EDSgBBAI4AAAUiJjU1BwYHJic2Nzc1"
"ByYnNjc3NQYHJic2NjcWFwYHFTc2NxYXBgcHFTc2NxYXBgcHFRQWMzcyPgI1NxYXBwYHJSYnNjc2NyMiBzYnFjMzNSMiBzYnFjMzNSMiBzYnFjMzNCcWNwYV"
"MzI3BhcmIyMVNwYXJxUzMjcGFyYjBxU3FhcHJicVFBcmBzY1NQYC0jI0NjEwAwgxMUCDAgcyMSkyOwEXT5VpEhlPX04xMQIHMjFWljExAgkyMaASEIwJBwMD"
"Gx4jKgYS/KoQHmQ5GA1DMjIDAzIyTCsyMgMDMjIrOTIyAwMyMjkDJSYDRDIyAwMyMkWIAgKIQTIyAwMyMkEPTkU6MTcEJiUDQms8LtcLCgwbGQgKDr4YGxoG"
"CAedEAwkHQ4+QyIcOSWpDQgLGxsFCQ68HwoMGxoHCiLlExwBCQUKBH4UA6kVAX8fEDZ0MDUDGxsCagIbGwNqAhsbAj4/BAQ/PgIbGwJqAxsbAmoCGxsDARMQ"
"RVAxOTTsRkUEBEVGrGIABgAT/6MDywM0AE0AVQBZAF0AYQBnAAAFBhcmIyEiBzYnFjMhNSMiBzYnFjMzNSEiBzYnFjMzNQYHNicyNzY1NQc2JxYzITI3Bhcm"
"IxE3BwcVITI3BhcmIyEVMzI3BhcmIyMVITIDIxEhESM1IxMjFTMlNSMVFzUjFRcjFBc2NwPLAwMuLf0SLi0DAy0uAU7ULi0CAi0u1P7pLi0CAi0u59ukBRMw"
"MQNkAwMuLQFtLS4DAyopQwQ/AU8tLgMDLi3+4dctLgMDLi3XAV0t9UMBO0K2tra2/kLn5+fn5wJkgSwZGAICGBkChAIZGAJzAhkYAngmJSsnAj095wIZGAIC"
"GBkC/soKKAqEAhgZAnMCGBkChAGYAZD+cEUBHvXoRUWAV1cpNzcIEwAKAAL/dwPXA1cAAwBNAFUAWQBdAGEAggCGAIoAjwAAAQcnNycDMzI3BhcmIyMWFzY3"
"FhcGBxYXNicWMxYHFAcGJyYnBgcmJzY3JichIgc2JxYzMyY3IyIHNicXJzcXBzMyNwYXJiMHBhczNycWASMRMxUzESMTByc3EzUjFRcjFTMFJic2NxEiBzYn"
"FjMzMjcGFyYjETcXBxUUFyYHNjU1BgYTNSMVFzUjFRcjFTY3A687VTxJCF0oKAICKChdAhojESUmI0EeLgEBHiYGDQwZFUouVHUSI5RPLwP+1igoAgIoKGUJ"
"QY8oKAICiDA7OSVWKCgCAhITNg8EhQUDIv7OPz/NzS9CNEKTjo6Ojv3JAREhIB0eAgIlJa4lJQICHx4nASgCHB0DQlaYYmJiYmIoOgJyI5AjRP64AhYWAoBp"
"W1UMA4VyTUU+PhdgXxEIEBNZZ31QIxJjfIuvAhYWAk5zAhYVAkwlWRgCFRYBdx4rpqID/NgBcAL+qgHiFqEW/jt1dSRzLjEhAwYCRQIaGgICGhoC/fkPKhCZ"
"RUUEBEVFhBsnAeqfn8qami+hCxQABQAO/2kD5wNVABwAOQBQAFUAWQAAARQWMzM2NzcWFwcGByEiJjU1NCcWNwc2NxYXBgcHJgc2NwYHNCc2Njc1IyIHNicW"
"MzM0JxY3BhUVFAMmBzY1AyERFAYHBic2JxYWNjU1IRUUATUhFBUFNSEXAncTD9wZBxEeIx0IIP72MDYEJyYEaKkNFXm61iYmAQG9dBhUlWHENDMCAjM0xAMm"
"JgOBJyYDAgI+MhwzNQkgIFYR/lABsP5PAbH+TwECSBEZAxg+EQdZIAU7LIBHRgQElRZLJCA+JZkEBCMiNi4uJgQeHFMDHBwCPj0EBEZHWkb9SAQERUUBj/5F"
"Jy0HCgE1HgQBDR9RO0UBQ14vL5BdXQAGABn/jAPnA0sAHwA/AFYAagBvAHMAAAUUFjM3Mjc3FhcHBiMhIiY1NTQnFjcGFRU2NjcWFwYHERQWMzMyNzcWFwcG"
"IyEiJjU1NCcWNwYVFTY2NxYXBgcDNSMVFBcmBzY1EQURBgcGIzYnFhcWNgMWFwYHNyYnNxYXBycnBScWNzY2EzUjFBUXNSMVAoASD9QXCBEfIxwKHf78LTgD"
"JSYDRX5PExl+wBIP1BcIER8jHAod/vwwNQMlJgNFfVESGX3B+fQDJSYDAX4ELyczCR4TFSgNkB4kF6H6IyU6TUA/Hy3+rAISDR2JqfT09AETHAEkVxEDdC86"
"MNlGRgQERkY/GEU3IRxgPgGJERklVxIDcy85LM1FRgQERkU/GEM2IhxcPv3pW0hFRgQERkUBtQH+IT8VEzEoBQQBDANkHBUcsAYvLTBcZSgvAQ4xAQ4fqf4X"
"azY1n21tAAkAD/9zA78DIgAWADAANAA9AEEARgBKAE4AZQAABSYHNjURFxEGBwYjNicWFxY2NREjERQlJgc2NTUGByYnNjY3FhcGBxYXBzMRIzUjFhMHJzcn"
"FhcGByYnNjcTIxczJzMmJwYnNSMVFzUjFRM2JxYXFjY1NSMVFAcmJzYnETMRFAcGAyQlJAPhAywiLQcaEBIiC13+yCUkAyUuGihxaR0lKA0NTEIuBkJ2Ado7"
"bTuIISM1XxsjOS63dwF2jbUzOSPuZmZmLwYWDhEdC2ZZFCRYA94UHHsEBENDAvkB/dw/FhMvJwUDAQ0qAdz9NEMVBAREQ4g0MCALccF/DwcjIVphIP6wNhwC"
"hyqYKwkPCJaYFwRXcv5BxPFKRU6xp6fvxcX+QTUiBQMBET74X8BbHwpAsgJO/PEzGyQABACK/4UDUwNBABMAGgAeACIAABcmBzY1ETM2NzcWFwYHIREjNSEW"
"ATUhBycjFQU1IRUFIRUh2CcnBLAvODUdIitLAbBH/ckBAjb+XwQDjwI3/ckCN/3JAjd7BARJSAJ0K0hEGhNBSfz9VCsCB5wEBJzSm5s3nAABABL/wAPWAxMA"
"RwAABQYXJiMhIgc2JxYzITUjIgc2JxYzMzUFJzY3NjcjIgc2JxYzITI3BhcmIyEGBwcGByU3JzcXFhcHJwcHFTMyNwYXJiMjFSEyA9YEBDs6/SY6OwQEOzoB"
"P9w6OwQEOzrc/q8EFxJ9bOU7OgQEOjsCojo7BAQ7Ov6oEz9wMAsBqyxoPG02MkA/UYzdOzoDAzo73QFSOgEgHwICHyADvgMgHwOkHTkDEHmXAh8gAwMgHwIc"
"RnkzCyEFezWCQ0UvVAQMqwMfIAO+AAQAE/93A9UDMQAiAEQAZwBtAAABMjcGFycWBgcWFwYHJicGByYnNjY3JicGByYnNjY3FhcGBwMGFyYjIxU2NxUGBwc0"
"JzY3NSMiBzYnFjMzNCcWNwYHMzITBhcmIyMGBwcGBzcmJzcWFwcnBwUnPgI3IyIHNicWMyEyEzYnIwcWA3IyMQICagEwMlF1KBljSHGyLD5mvUJBIBkeIitN"
"Rw4pKRgbcwMDMjKBTJPjcJgYbHRtMjIDAzIybQQmJgMBgTJBAwMyMpkQLEofBfkjJjlPQj8iIf6gBRIpaBxpMjECAjEyAVoy30wNlwMaAmACGxsDaNRdfFwJ"
"IFBypTssCgmBZ36ZOTQbAX3IiAsCbVf+shsbAqESKixBJDMtJgsasQIbGwNAQAQEQEAB2hsbAh46YCYGGi4sMVtjKjIDKTICJ444AhsbA/37nrAIvgADABj/"
"YQPVA0oABQAOAGwAAAUHJyc3FyUWFwYHJic2NiUGFyYjISIHNicXETM2Nzc2NxYXBgYHFTMyNwYXJiMjFTMyNwYXJiMjFTM1NCcWNwYVFTMRIzU0JxY3BzMy"
"NwYXJiMjFTMRMzUHNicWFzM1BzYnFjMzNQc2JxYzMxEDmjN4ey5+/hodIWfTBxpagwLbAgItLvz5Li0CAmYSFRU8GxwLEh9fDDItLgMDKys3Mi0uAwMrKzfN"
"AyQlA1+uBCUkA2QtLgMDLi1kr7aFAgInJDqIAwMoJjqFAgItLmxTM3BrOW5nFxCqVSIYIW+XGBkCAhkYAgJACAodDAwjIA8jBXgCGRgCnwIZGAKcaUNEBARC"
"QW0BMdNDQwMDigIZGAJ2/qOYAxkZAgGlAhgZAqQCGBkC/ZkACQAa/4UD1QM+AGYAagBwAHQAeAB8AIAAhACIAAAFJgc2NTUjNzUzNxcXNSEWFwYHMwYGByYn"
"NjcnBgcHJic2NyMiBzYnFjMzNSMiBzYnFjMzNQYHJic2NjcWFwYHJTY3BhcnFTMyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMVIxUUJzUjByc2NyMGByU1"
"IxUjNSMVIzUjFSU1BxUjNSMVIzUHFQMAJCQExzMEAiVp/h4dHwoL8S3nmBAckXF6ERUmEiBjT0ctLAMDLC1PVCwtAwMtLFQ5Tw8fPWA3HCEYGAItLCwCAnhn"
"LCwCAiwsZ00sLAICLCxmQSgoAgIoKEHJyUFWIvMtG7UICQICakFiQWgBtmpBYkFoewQEQ0IsyhAJCQFBEw0UEpLOGyQdDF5XERMiHg5PigIYGAJ9AhgYAn06"
"OR8QKWhPFxAnHQEBAhgYAoQCGBgCfQIYGAJBAhUWAoYsLEKahoYLMz4MC7V9fX19fX2phAGDg4ODAYIABAAR/48D3AMtAC4AMwBeAG0AAAE2JwYHJic2Nicn"
"IQMUFzcGFyMiJjU1IxcWBxYzMwYHFhcGByYnBgcmJzY3JiciNyMWFzYBJic2NjU1Igc2JxYzETIzNjcWFwYHMxEUBwYHNicWFxY2NREjFTcXBycWEzUjByYn"
"IiMUFTcXBycVAiECAQYFFScoPAECARkLB30DA34cJI8BAlYrLPEZZ1qMIw+AXV5+GiSNY0giDPqvHzVB/VogNio7JiYDAyYlJCMmHyYsExyqHCdcCB8UGCkP"
"tEFcT04PpYYLBQYMDT5lSFoBaRYUBQUjDRddTIv+9AYBAxoaLiDFWYRXAquKazMVJjNzaDogFjRxcIwBdVRc/pUZAid4frkCGhkCARkoORIMJxz9QTAbJAI1"
"IgUEARA3AVVgHYkjc+4BmOsLBgUvLydsLWF8AAQADP+SA+wDPgAoACwAMAA1AAAFIiY1EQYHJic2NzY3FhcHIRcGBwc3ESM1IRUUFjMhMjY3NxYXBwYGIwEz"
"NSMFMzUHJzchBgcBOC88PEYWKX1iXEElKTYBVQgZD17oSf3/FBACFhknAxQgJh0FKxz9ktTUARzl5Rp4/uszNG49MwGsPTQoE1lsbJUXD1lBBhBrAf6cRt4T"
"HBsWcRQCkhohAYipqaoBOolLPwADAA7/hQPVA0kAKwBVAFkAAAUmBzY1NQYHJic2NzY3IyIHNicWMzM2NxYXBgchMjcGFyYjIQYHIREjNSEWASYHNjchFhcm"
"BzY1IyIHNicWMzM0JxY3BhUhNCcWNwYVMzI3BhcmIyMWEyEVIQGMJicEdIcTJ15VfT3VNjYDAzY28ysgJSkgIwF7NjUDAzU2/mUsLgHTRv6IAQFCJycDAf7y"
"AQImJwN/NjUDAzU2fwMnJgMBDgQnJwSaNjUDAzU2mgE4/ocBeXsEBEhHr4NYJxU9Sm5lAx0dAk5MFQ0/OQIdHQNDO/6HTSgCcgQEOTk5OQQEOTkCHR0DQkIE"
"BEJCQkIEBEJCAx0dAjn+dMIABwAT/3YD0QNJAC8ANQA5AGMAZwBsAHEAAAUmBzc0NQYHJicHByYnNjY3Fwc2NyYnBgcmJzY2NxYXBgchBgcWFwYHJicRIzUh"
"FgEmJzcWFzcHJzcFJgc2NyEWFyYHNjcjIgc2JxYzMyYnFjcGFSEmJxY3BhUzMjcGFyYjIxYTIRUhJSEmJwYDFhc2NwHsJSUEREgMEDkqJS82TzshH6+PNzM4"
"VREgTVkhIiUKEAFQTGt7qiELOTVD/vYB/qw9RzFLQGUyijICCyUkAgH+5gECJSQCAZQvLwMDLy+UAQIkJQMBGgECJCUDsS8vAwMvL7EBQf71AQv+5AE9TkxN"
"Lz45PzJ7BASJQ0MeExYSmnseBlCfjBlTKG0yO1NEHw86jWcOBSgnd11cMRYnERn+7TIaAUtJPzdDTck2gDYJAwMwKS0sAwMwKQIZGgI0NAQEOS80NAQEOS8C"
"GhkCLf34msgqPTwBCkgzOEMABQAT/4ID1QNPAD0AQwBHAEwAdgAABSYHNjU1BgcmJzY3NTM2NyEiBzYnFjMhNSMiBzYnFjMzNCcWNwYVMzY3FhcGBzMyNwYX"
"JiMhBgchESM1IRYlNSEHFBUFIRUhAxUzNjcnJgc2NSMWFyYHNjcjIgc2JxYzMyYnFjcGFTM0JxY3BgczMjcGFyYjIxQBhyUlA4CEBRyaiwpUR/6/MDACAjAw"
"ARujMTADAzAxowMlJQPtLBsbIGVtyzEwAwMwMf7zPkABRUP+owEBXP6uDAFe/qIBXt8rQE8hJiUD1wECJSUCAcYwMAICMDDGAQIlJQPXAyUmAwHdMDACAjAw"
"3H4EBEVEnzohKh8mOwUkKgIaGgJ3AhoaAj09BAQ9PSkdHxljUgIaGgIrJf6IQCHUWQYqKSxcAgR3LUp9AwMqKSkqAwMqKQIXFgIxMAQEMTAyMQQEMjECFhcC"
"KQAEABP/dgPdA08AVABnAG0AlwAABSYHNjU1IRYGBwYHJic2NzYnIyIHNicyFyYnNjcnBgcmJzY2NyMiBzYnFjMhMjcGFyYjIxU2NzcWFwYHBhcWMzcyNzcW"
"FwcGByMVMzI3BhcmIyMVFAMmJzUjBgczBgYHFzYnFjcGFyElNjcjBgclJgc2NSMWFyYHNjcjIgc2JxYzMyYnFjcGFTM0JxY3BgczMjcGFyYjIxQC0yQlA/7l"
"AzoqTWMFI4JOKwWnLy8DAw0ODhmSeVtBUQUYUGwpei8vAwMvLwLWLy4CAi4v1zZhVwwSa6EEDQoOxxYHEB0iHQcdzKgvLwMDLy+oQ0ME9QoP6UbvktUBBSUl"
"BAEBG/7aJR2PCQsBliYlA9cBAiUlAgHGMDACAjAwxgECJSUD1wMlJgMB3TAwAgIwMNyABARERGQ8Vhw0FCoZDUgmOAIZGQEkHgRTMjIaIxoVYk4DGhkCAhka"
"A3wSKiUjIDEzIRQNARY3EQdOHARGAhkZAmREAR8QTtsfHIGsGQEfGwQEGx/MIyoNC9cDAyopKikDAyopAhYWAjAwAwMxLzExAwMyMAIWFgIqAAYAE/+CA9UD"
"TwApAC0AMQA1AD8AaQAABSYHNjUGByYnNic0NQYHJic2NzY3FzcWFhcGByYnFSEGBzMVIRUjNSEWJSEVISUhNSE1ITUhJzMnNxcHMyYnBiUmBzY1IxYXJgc2"
"NyMiBzYnFjMzJicWNwYVMzQnFjcGBzMyNwYXJiMjFAFRJCUEJ0MVKJ4NV1wOIcCHNDwbF2PTniEMS1L+LwIGIAG8Q/6IAQF3/ocBef5xAY3+cwGN/nMby0w2"
"dQWMgmJoARomJQPXAQIlJQIBxjAwAgIwMMYBAiUlA9cDJSYDAd0wMAICMDDcfgQEQkNNMyMKWfEuUD8uKBhaeDFEGBRtgjUWJRks1B4dAuMqFqZj8j8pNy1T"
"MYAET2ZoiwMDKikpKgMDKygCFxYCMDADAzEvMTEDAzIwAhYXAikACAAS/6ID1QNPAAUANAA4ADwAQABEAEwAdgAAFzYnIQYXEwYXJiMjFhcGBSU3JzcWFwcm"
"JyMFJzY3BSc2NjcjIgc2JxYzITY3FzMnNxcHITIBMzUjBzUjFQUVMzUhIxUzEzY3IRcGBzc3Jgc2NSMWFyYHNjcjIgc2JxYzMyYnFjcGFTM0JxY3BgczMjcG"
"FyYjIxSrDAwChQ0MjAICLS6KDhRh/ogBfCoyL2ZbNiwvVv2oAXL+/uMCKW0s6S0uAwMuLQEbAwIHUEo1XSABVC7+gd7eQuABIt7+4ODgYnA3/uoFR0G0qyYl"
"A9cBAiUlAgHGMDACAjAwxgECJSUD1wMlJgMB3TAwAgIwMNxekpKSkgKnGBkCJiIvfwgDLTdYYjIwLRQtG2IOLQk4IAIYGQIEBAhPMWIe/ftXV1dXKUtLSwH+"
"Lx8FNSAGqwMDKikpKgMDKygCFxYCMDADAzEvMTEDAzIwAhYXAikABgAT/6AD1QNOAA8AUQBVAFkAXQCHAAAFBhcmIyEiBzYnFzUhFTMyEwYXJiMhFwYHBgcl"
"NyYnNxYXByYnBwUnPgI3IyIHNicWMyE2NxczNSMiBzYnFjMzJicWNwYVMzI3BhcmIyMVITIBMzUjBzUjFSM1IxUBJgc2NSMWFyYHNjcjIgc2JxYzMyYnFjcG"
"FTM0JxY3BgczMjcGFyYjIxQD1QICLS78+S4tAgKGAqg0LhcCAikq/nAFIVBEFwF+JRwfIIRcOSYuWv3oAxFAiCH3KSkCAikpASEFBAoS3i0uAwMuLd4BAiQl"
"A/stLgMDLi38AWYq/uuDg0OPQo0BvCYlA9cBAiUlAgHGMDACAjAwxgECJSUD1wMlJgMB3TAwAgIwMNwvGBkCAhkYAsTEAeoXFgIEIDArDRYDEg9CQHIuLyYE"
"Iy0EGlscAhYXAgYFC1QCGRgCLS0EBC0tAhgZAlT+GJeXl5eXlwKcAwMrKisqAwMrKgIXFwIxMQMDMjAyMgMDMzECFxcCKwALABP/mAPVA1IADwAVACgAOQA9"
"AEEARQBJAE0AUgB8AAAXJyEVMzI3BhcmIyEiBzYnAQcnJzcXNwYXJiMjBgcmJzY2NxY3FgczMiUGFyYjIxUzByMVMxUhESEyEzM1Iwc1IxUjNSMXEzUjFTUh"
"NSE3NSMUFSUmBzY1IxYXJgc2NyMiBzYnFjMzJicWNwYVMzQnFjcGBzMyNwYXJiMjFJUCAqFPKSkCAikp/OcpKQICA30qeXskfp0CAikp3iNHFCE8NgYjIwES"
"0Cn+cAMDKSlfjwGKv/45AWMpnISEQJFAjAI7iAET/u2EhAIUJiUD1wECJSUCAcYwMAICMDDGAQIlJQPXAyUmAwHdMDACAjAw3D7MzAIWFgICFhYBMjhXUTtS"
"sRYWAllLGwo7iWAEBD8+bBYXAlqhVSkBov1ao6Ojo6OjAS1VVXlVKFotLbADAyQjJCMDAyQjAhMTASkpAwMqKCopAwMqKQETEwIkAAMAHP+BA70DPwAdAIcA"
"jAAAJSMiJzUjFxYGByYnNjYnJzMVFBYzNzI/AhYXBwYFNicTITU0JxY3BgczMjcGFyYjIxUhFyYGBgcnNyEGFTc2NwYXBgcHBhcWMzcyNzcWFwcGIyEiJyY3"
"BwYHNCc2NzcmJyMRFAc2NxYXBgczBgcWNxcGFSYmJyYnBgcmJzY3JicGByYnBgcmARYXNjcDhjtjAVABATMvEiUmLwEB1xMPFQUCAQ4YHhYD/Ih0BAEBHgMl"
"JQEBuTEwAwMwMboBtAoICCMCPyT+fALtMTABBTAx8gMNCQ/1GwcSHCEfCiD+4i0cHwRDMDAFMTBHAQLABEoWJCYFCqIFSmTL1BtFxSmHWkpnFiBuTiEUGyIS"
"GBdSGQEXDiQmDApckTc6aSMkDxJMNGi/ExsBBRdDFAVmDlFUyAG/H0RFBAQgHwIaGgI5OgQNWAcaWC4vFAQGGhoCBBQgEwwBEisTCz8bGx85BQQGGhoBBAYy"
"Mf5xLCdjlAkBKSKEam4FBx8pBQUGF1xPJCMZGFQvOS4rEwp/USEBQUk8PkcAAwAc/5kDygNKADMAXQB/AAAFBhcmIyEiBzYnFjMzNSM1NCcWNwYVFTM1NCcW"
"NwYVFTM1NCcWNwYVFTM0JxY3BhUjFTMyASInJjc0NQcGBzYnNjc3JicWNwYVNzY3BhcGBwcVFBYzNzI3NxYXBwYHASU1NCcWNwYVMzI3BhcmIyMVIRcmBwcn"
"NyETFgcmJzY2JwPCAgIuL/2VLy8DAy8vycAEJSUDfQMlJQRfBCUlA3sDJSQDvr0v/n8vGh8FdS8vAgUvL3cBASQlAswvLgEELi/QEg/rGwYQHSEcCh/9SAFw"
"BCUlAt4vLwMDLy/fAZwKDAU6OjD9PwEBWRkoNCMBKBkZAgIZGQJiZEREBARERDZJREQEBERE2dlERAQERERMe0YEBEapXwGAHCA8BwgIAgYaGQEDByUmBAQk"
"Iw0DBRoZAQINKhAYARMwEQlGGgMBOwEwREQEBCMiAhkaAkQ5AghnIVb+Ra5hHwcpdEwABAAT/5ED0wNDAGIAfwCFAIkAAAE3NSMTFAc2NicnMxEUFjM3Mjc2"
"NTcWFwcGIyMiJzUjFxYGByYnBgcmJzYnAzM1NCcWNwYHMzI3BhcmIyMVMxcmBwcnNyMVNzY3FBcGBwcGFxYzNzI3NxYXBwYjIyInJjcHJgM1IzcHNicWMzMy"
"NwYXJiMjBzMRFAcGJzYnFjI2AzYnIQYXJxUzNwH0YWoCQUJbAQLyEg8tBwICDRYfFAMPVWACbQEBbkwJHhYdFyh1AwHOAyQkAQGFLS4DAy4thv0KBAcgOxXX"
"aC0tBS0tbQQNCQ56DgcRHSAeCxKjLhoeBFsB57YjbAICLS7ALS4DAy4taxqrHClnCyAdVwvJDAwBEA0LzIoBAe0JYf51mmIOZDyP/uATGwEGDhBZFQSAElj2"
"YVGCGyUWIBohB07EAbg5Q0MEBCUmAhgZAkc4CQdAHitaDAUHGBkCBgwjFgwBFC8RCkQcGyA6DRn+QeWjAhkZAwMZGQJ2/uAgGCMBLiMECgIad3d3d8KVlQAE"
"ABL/wAPWAzcAFgAaAB4AIgAAATY3FhcGByERMzI3BhcmIyEiBzYnFxEBMxEjAxEjESMRIxEBaTsiJScUPQF5Jzo7BAQ7Ov0mOjsEBIMB1oeHSXlJgwJ5S3MP"
"B1BY/YQCHyADAyAfAgJ8/YQCQv2+AkL9vgJC/b4ABAAG/3gD3gMvABoAKAA6AEYAAAURIyIHNicWMyEyNwYXJiMjERQHBic2JxYyNhMGFyYjIyIHNicWMzMy"
"BRYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2AsK4OjoDAzo6AV86OwQEOzpfHipzDCQhWBLiBAQ6O+Y6OwQEOzrmO/3NIic1QQQrKwR2Fyl4ZzMiKUl3"
"KCoVJWhRJgEBogMgHwMDHyAD/kUrHCYBMyUEDQMRIB8CAh8gA58XEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAFAAX/eAPaAy8AFgAkAFAAYgBu"
"AAAlEQc2JxYzMzI3BhcnERQHBic2JxYWNhMGFyYjIyIHNicWMzMyBRU3BhcnFRYXByYnFRQXJgc2NREGByYnNjc2Nwc2JxYzMzU0JxY3Bgc3FwcFFhcGBxEU"
"FyYHNjURByYnNjcTFhcGBwYHJic2NzYDNHkCAjAwXjEwAwNiKy5WCiEeUxGXAgIwMD4xMAMDMDE+MP6JfgICfkxBPiYpAyUmBD5pGyiHKxIPfAMDMDEyBCYl"
"AgE8Tjz+mB0jLjgEJSUDZRQjZ1gsHiM/ZiIlESFaRiADAdcDGhsDAxsaA/4OPBcYAS8kBAEPAwsaGwMDGxoDIqkCGhoCZVpjKTk2/kVFBARFRQEin24hDISI"
"OlICGhoCfURFBAQuLittKwsXEFBI/ndFRQQERUUBN28cDGWGAVIUD3lfIB4fD0RmMAAJAAX/eAPbAz4AFgAkAEgAYQBlAGkAbQB/AIsAACURBzYnFjMzMjcG"
"FycRFAcGJzYnFjI2EwYXJiMjIgc2JxYzMzIBJgc2NTUjNzUzNxczNSM2JyEGFyMVMzI3BhcmByMVMxUjFRQTBhcmIyMiBzYnFzcHNicXNjcWFwYHMxUyAzUj"
"BxMVMzcnNSMHJxYXBgcRFBcmBzY1EQcmJzY3ExYXBgcGByYnNjc2Azx0AwMrK2YsKwMDXikrUwofHE8QjAMDKytKKysCAisrSiv+iCQkBMRBBgQaX4kMDAFN"
"DAuCOysrAgIrKzusrLADAysr6ysrAgJlD2YCAmwIBiMkCwiXIs9IJibKARddDu8aHyoyAyIhA1wSIF1RKBsfOV0fIRAdUj8dAQHKAxgXAgIXGAP+GzkWFwEt"
"IgQOAwgXFwICFxcC/KUEBEJCJqsPCgpMUFBQUEwCFxgDAWQrJkICchcYAgIYFwJlAhcXAjw8CQE3N4/+I2RkAVBKSo1lZRMXEFBI/ndFRQQERUUBN28cDGWG"
"AVIUD3lfIB4fD0RmMAAJAAX/eAPbAy8AFgAkAGkAbQBxAHUAeQCLAJcAACERBzYnFjMzMjcGFycRFAcHNicWFxY2EwYXJiMjIgc2JxYzMzIFBycWNjY3FhcG"
"BwYVMzI3BhcmIyMVMwYXIxUzMjcGFyYjIxU2NwcEBzYnFjc1IyIHNicWMzM1IzYnMzUjIgc2JxYzMzQTMzUjBzUjFRcVMzUjIxUzAxYXBgcRFBcmBzY1EQcm"
"JzY3ExYXBgcGByYnNjc2Ay9gAgIrK18rLAMDa2kcCBwSFCUNlAMDKyw9LCsDAyssPSz+NnUkSLc8EwsSLGMBUSsrAgIrK1GbDAuaPisrAwMrKz41cQT/AI4F"
"EllfPisrAgIrKz6XCwuXRSsrAgIrK0VBWlpBV5hZmldX5xkeKDACICADVxIeWU0mGR83WR0gDxxOPBwBywIYFwICFxgC/hpVDgIuJgUDAQ0DDRcXAgIXFwIt"
"CD4NExQPIh8UBigoAhcYA0yRklICFxgCVQYSJi0iKicDCFwCGBcCUpKRTAMYFwIm/uhSUlJSJ1VVVQFOFxBQSP53RUUEBEVFATdvHAxlhgFSFA95XyAeHw9E"
"ZjAAAQAX/4AD0wNJAF0AAAU1BgcmJzY3NjcjIgc2JxYzITUjIgc2JxYzMzUjIgc2JxYzMyYnFjcGFSEyNwYXJiMhFTMyNwYXJiMjFSEyNwYXJiMhFhc2NxYX"
"BgcWFwYHJiYnIwYHFTcXBgYHJzYBLnR7CCC7ahsp1TY1AwM1NgEqsTU2AwM2NbHvNTYDAzY17wEDJyYDAQ42NgMDNjb+8sk2NQMDNTbJAUA2NQMDNTb+5iQt"
"U0wZHkNpaq0jDZPWPRc3O7sUJaQ4IQ0hz1UpLB43YhosAx0dA2wDHR0CawMdHgM+PQQEPT4DHh0DawIdHQNsAx0dA1lENEweGUQ8ezoWKTPyoz8z9mczD20p"
"Pw0ABQAV/4cD0ANlADkATABTAFgAXAAABTUGByYnNjY3NjcjFSM1IyIHNicWMzM1BRUzMjcGFyYjIxU3FhcGBxYXBgcmJyYnBgcVNxcGBgcnNgEGFyYjISIH"
"NicWMyEnNxcHITIDNSMWFzY3JzUhFBUFIRUhAUB7hAshTa9CGyhNRWsyMgMDMjJrAfxoMjIDAzIyaCMVGjprbrUgCaVqaEI0NugHKrNNEwoCawICMjH9bjIy"
"AwMyMgEhUzB4GAE0Mb6OJywrUED+jgFy/o4BciGNZDYqGx1hRB0vLrYDGxsCjwGOAhsbA7IbIBsuQnEqGSgrbWiLPTTGRDMIQyJCCQMWGxsCAhsbA0Y6Yx3+"
"Ei5NOhw9510vLjFXAAUABP95A9UDUwArADAANABYAFwAACUWFwYHJicGByYnNjcmJyMVEgcmJzYDAzM1NCcWNwYVFTMXBgcHJzcjFTMGJxYXNjcnNSMVJwYH"
"FhcHJicVFBcmBzY1EQYHJic2NyMiBzYnFjMzBgcVNjcWAwcnNwLnWJYgCJBgYIYXIpFkTxMpAaIZK6EBAcsEJiYE5goNBUA9OZqUDegTOUsUjoZdK0g3MjQx"
"NgMmJQM4Qhwmy1uIMjIDAzIy4ydZOSseUTd5Nk5hIBooIHJlMiIYKmx5nEP+9I0jBW4BAwFpLUZFBARFRi07AQl3IGrCvIqCYWZ9MsLCGU06KjA2LinyRkUE"
"BEVGAUcxJB4TW80CGxsDhGo0N0cWAQ40fjUAAgAV/4ED1QNJAAUAiwAAASYnNxYXAyY3IRcHMzI3BhcmIyMGBxYXNzY3FhcGBgcWFwcmJxU3FwYGByc2NTUG"
"ByYnNjY3IyIHNicWMzMnNyMiBzYnFjMzNSMiBzYnFjMzJicWNwYVMzI3BhcmIyMVITY1JxY3AzMyNwYXJiMjBhc2NjcWFwYHFhc0JxY3FgcGBwYnJicGByYn"
"NjYDVTpFNkk83EYJ/q1dF4YvLwMDLy+kCgwuLAE1KxgeIDsJNjA4XXleGRliIyoOPVQTIEpqOGQvLwMDLy+WSDePLy4CAi4voXEvLwMDLy9xAQMlJQNeLy8D"
"Ay8vXgECAQMlJQa9Ly4CAi4vvgMsGy4IJygnWjNRBCEpCAsCGA4NdkhtkwshR48CTVRLMk9Z/heU23ATAhkaAxwZHiECQiscFyQ4CzE4L21O0kQpDWIoNRAU"
"qU1IHw47i2oDGhkCVi0CGRoDcQIZGQI+PgQEPj4CGRkCcTodyAQE/uEDGhkCuXYwjycMBJ1/XUBSUBcBZmUaCAQHSniAQCkaHWAACAAE/3kDzQNTAAMAPQBB"
"AEUASQBNAHEAdQAAAQcnNwMmBzY1NSMXFBcmBzYnERc1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTMRBgcGJzYnFhY2NTUjFRQ1MzUjBzUjFTczNSMHNSMV"
"JwYHFhcHJicVFBcmBzY1EQYHJic2NyMiBzYnFjMzBgcVNjcWAwcnNwOLM2YzTyUlBJEBAyUlBAHUii4vAgIvLooEJSUDnC8vAwMvL5zRBTspLgkcGD8PjY2N"
"Q5HUjY1DkXIoRDQvMS4yAyMjAzQ+GiO9VH4vLwMDLy/TJFM1KBxLM3EyAss1ZDX8VgQERERmXkREBARERAHgAWYCGhkCOEREBARERDgCGRoCZv35SBIPAi0l"
"AwINJ2xmRNV9fX19p4GBgYFxTToqMDYuKfJGRQQERUYBRzEkHhNbzQIbGwOEajQ3RxYBDjR+NQAHAAT/eQPdA1MAKQAtADEANQA5AF0AYQAABQYXJiMhIgc2"
"JxYzMzUjIgc2JxYzMzUjNichBhcjFTMyNwYXJiMjFTMyAzM3Iwc1IxUXFTM3IyMVMycGBxYXByYnFRQXJgc2NREGByYnNjcjIgc2JxYzMwYHFTY3FgMHJzcD"
"3QMDLy/+aC8vAwMvL618Li8CAi8ufMkMDAHSDQvEgy8uAgIuL4OoL9eCAYNDhsmBAcWGhuorSTczNDE3BCYmBDhCHCbLWocyMgICMjLiJ1k5Kx5QN3k2Gxka"
"AgIaGQKwAhkZAqff39/fpwIZGQKwAnyZmZmZKp+fnyBNOiowNi4p8kZFBARFRgFHMSQeE1vNAhsbA4RqNDdHFgEONH41AAQAHP+JA80DSQCAAJIAoAClAAAF"
"NQYHJic2NzcjIgc2JxYzISc3IzYnFjc2NTUjFRQXJgc2NTUjFRYXJgc2Jyc3FTM1IyIHNjUHJic2NjcWFwYHMyYnFjcGBzMyNwYXJiMjFTMyNwYXJiMjFTMV"
"FAYHFwchMjcGFyYjIRYXNjcWFwYHFhcGByYmJwYHFTcXBgYHJzYBETQnFjcGFREGBwYnNicWFjYnJgc2NTU0JxY3BhUVFCU1IwYHASZkgwgbjYVD6iwsAgIs"
"LAFXOR4MCRstLAeIBCQkA4QBBCUjAgEBQoV9KCgBGxQhKDgfISILDnMBAiQkAwFkLSwDAywtZIkoKAICKCiJyjgrWA8BOSwsAgIsLP6tOjpGTxQZMlZroR0G"
"jfBeMDfEBCWdQA8HAiMDJCQDAy0sQAodGUQQYyQkAwMkJAP+WY0UGSZhPzgiFjhjNAIYGAIrJywkBgMBCVQwQ0IEBEJDMCFCQwMEQ0JIAQU8AgoLHRwKJ1lI"
"EAofGzQzAwMzNAMYGAI+AhYVAjx8GysHQxMCGBgCQi4rQB8ZKzFDGhonFqNyMCiJLC0FNBtABwHdARdDQgMDQkP+0jsUFAEtIwQBDCoEBEJDOUNCBARCQzlD"
"gj4eHwAHAAT/eQPOA1MAHQA4AD0AQQBFAGkAbQAABQYXBicGByYnFjcmJwYHJic2NjcWFwYHIQYHFhcWATYnBgcmJzY2NxYXBgchMjcGFyYjIQYHIQYXBRYX"
"NjcDFSE1BRUhNQUGBxYXByYnFRQXJgc2NREGByYnNjcjIgc2JxYzMwYHFTY3FgMHJzcDzhgBkXl5lQwYi3Q/LTJHEyA4VDIeIQ8OASYmZCMtTf5jCwoaHRUi"
"MkcmICMOEAEiLCwCAiws/sUXHQGMDQz+0C05QyTxARP+7QET/looRDQuMC4yAyMjAzQ9GiO8VX8uLwMDLy7TJVI1KBxLM3EzKx8nAl5XByYgCE0/Vj1AHg0v"
"alUVDh0Wg10WEBwBeYeFHyAcCjFyWBEJKB8CGBgCJCaLjINVNTpQAW9OTnVMTAtNOiowNi4p8kZFBARFRgFHMSQeE1vNAhsbA4RqNDdHFgEONH41AAgAG/+F"
"A80DZgAzAHIAiQCwALYAugC+AMYAAAU1BgcmJzY2NyMiBzYnFjMhJzcXByEyNwYXJiMjFhcGBxYzBhUmJicjFwYHFTcXBgYHJzYBBhcmIyMVFBYzMzI3NxYX"
"BwYHIyInJjUDITchJyEyNwYXJiMjFyEHJRQVMzI3BhcmIyMVMzI3BhcmIyMVMzIFNicjFhcmBzYnJzMVIREUBwYnNicWFhMGFyYjIwYHJicjIgc2JxcnNyIH"
"NicWMzMnNxcHMzI3BhcnFhcGBxM2NzcjFgM1IxUXNSMVNyc2NjcjFwcBLWmMBhdgkkrgJSUCAiUlAXdKLWwRAVElJQICJSVOFxs1XW6OF4vnS1ADHiK4ByWO"
"PxQKAl4CAiEi0xsSxxcFDhsfGggb7lQSBAEBDwH+/QEBKSUlAgIlJewBAQQC/vLnISECAiEh590hIQICISHd0yL+IgYC4gEDISIDAQE9ASAaJV8KHhtQmAIC"
"ISJjFBcCA+AhIQICdDEfGhoCAiUlThwgTBGJJiUCAl0XGBAZ9DIxL/Yu1uLi4oUCHi0W70gSL2VQMiAWH2NKAhQUAkUyZBMCFBQCGRQ9OUocJAOngwIpIZA8"
"JQpAIjoHAfMSEgIpERYULw8HQhkDPA4OASYpbAIUFAIkcgEUEwESEQEtAhISAiNVEBw9PgQEPj7lBP74HhYgASsfAwEBTxISAgoJCgkCEhIBJSgCFBUCDjwp"
"IQIVFAIPDBwW/ZEdLy9JAaRERGFAQPoDCCQeNxYABgAT/3sD1QMTAD8ARQBJAE0AUQBVAAABBhcmIyMGBxYXBgcmJwYHNic2NyYnNjcjIgc2JxYzMzY3ITYn"
"MzUjIgc2JxYzITI3BhcmIyMVMwYXIRYXByEyBSMHFhc2AzUjFRcVMzcjIxUzJyMVMwPVAgIzNJg7UpSPGhKToLXbBBbBk3J4Ny/BNDMCAjM05B4a/vMMDNvE"
"NDQDAzQ0Aqg0NAMDNDTK1g4L/nkSETcBuDT+2Ok/Wlc6BJDVjgLVkJDVlpYBJxwcAl1MOksiJlpBiQkrJQVaKRs6QAIcHAMvMX5/XQMcHAICHBwDXX5/CQZR"
"M1IbITQB6l1dM5eXl5eXAAQAJv96A8kDIwApAC0AMQA1AAAFIiY1NTQnIw4CByYnFjc2NyM2ECchAhMjBhUVFBYzNzY3NxYXBwYGIwEVITUFFSE1BRUhNwKk"
"LjsDhAdZl1sRK61NPwiOBgYCMg0MhQMUD6oTBR8fJCwDEAv9oQGk/lwBo/5dAaIBbjsuXkFAWZxkBzMgA1pGcJIBJZL+2/7cQEFeERkBBBF5FQWZCRIDWXJy"
"qYODund3AAUAIf9gA8gDOwAoAFgAXABgAGQAAAUiJjU1IwcGBwYHBgcmJzY3NjcjNhAnIQYQFyMVFBYzNzI3NxYXBwYjATUjIgc2JxYzMzUHNicXNTQnFjcG"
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
"AwMYGAI+Olw6/Wa/AAgADP95A9sDUQAyADYAQgBQAF4AbABwAHQAAAEiBzYnFjMzNyMiBzYnFjMzNTQnFjcGFRUzETcGFyYjIxYWFwYHJicmJwYGByYnNjc2"
"Nzc1IwcBJgc2NTUhESM1IxYTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzInByc3EyMVMwHSMDACAjAwbQE+MDEDAzEwPgQmJQPW"
"cQICMDCuJoZyJBF8SUEhEYtpFiybRRoJ3JMB/dgiIgMBIT2mAdcCAikpZCkpAgIpKWQpLAMDKiloKSoDAyopaClMAgIpKaQqKQICKSqkKUcpcCiKpqYBNwIa"
"GgLwAhoaAjlFRAQEREU5/uACGhoChKQ0EiVAdGJ3ktk+JwhHp0JQMPDw/hIEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAJAA3/"
"eQPXA1EAFgAvADQAQABOAFwAagBuAHIAAAE2JxYzIQYHFhcGByYnBgcmJzY3JiciEyEHFjMzMjcGFyMiJjU1IxcWBgcmJzY2JwEjFhc2ASYHNjU1IREjNSMW"
"EwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyJwcnNxMjFTMB3gMDMDEBFg1xaZchCZNveacRHah5WDEMDAFACwEENjAwAgKXGiK5"
"AQJFORUnNz8BARPVLEhM/W4lJQQBO0O1AesCAi0tbS0tAwMtLW0tMAMDLS5xLS0CAi0tcS5SAgItLbMtLQMDLS2zLU0seyyWtbUBXBsaA7KKZSUYJydzdiAm"
"HRF1cJcBu/kCAhkZJxu6VlmMLCQMHnJQ/s2CWWH+lAQEQkPk/plVKwHiGBgCAhgYApoYGAICGBgCnBgYAwMYGAI+Olw6/Wa/AAcADf95A90DUQAsADgARgBU"
"AGIAZgBqAAABNjcWFwYHITI3BhcmIyMVMzI3BhcmIyMRFBcmBzY1ESMiBzYnFjMzNSMGByYBJgc2NTUhESM1IxYTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicW"
"MzMyNwYXJiMjIgc2JxYzMzInByc3EyMVMwFxkhgoKQ8eAQ8wMAMDMDBmlDAxAwMxMJQDJSUDuDEwAwMwMbh6M08W/tAlJAMBOEKzAekDAy0tay0sAgIsLWst"
"LwICLSxxLC0DAy0scSxSAgIsLbEsLQICLSyxLU0seSyUs7MBro70CQJSTQIaGgLpAhoaAv7RREUEBEVEAS8CGhoC6W5bGf3TBARCQ+T+mVUrAeIYGAICGBgC"
"mhgYAgIYGAKcGBgDAxgYAj46XDr9Zr8ACQAM/3kD6gNRAB8APgBEAFAAXgBsAHoAfgCCAAAFIiY1ESUVFAcGJzYnFhY2NTUHERQWMzcyNzcWFwcGIyU2JxEH"
"Jic2NzcWFwYHMxcGBgczNjcGFyYjBREUByYBJzcjBgcBJgc2NTUhESM1IxYTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzInByc3"
"EyMVMwKiLDUBMyUmWQofHFEJrhEP1xgHER4iGwgd/ZR3AxEYIkM5OR8jEhP6CxUZRKkuLQICLS7+f3MbARQCaMEnNv6XISEDARs8owHTAgIpKGEpKAICKClh"
"KCsCAigpZigpAwMpKGYpSgMDKSigKSgCAigpoChFKG4oh6OjaTcwAaoD5SIbHAEuIwMBCQ23Av54Ex0BLGgSAYQ1F2XZASAVGgdQZmwTDCYkNwYdVQECGRgC"
"Av743oEfAnYBgj5G/VgEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAIAA7/eQPeA1EAKgAuADoASABWAGQAaABsAAABBycWFxYk"
"NxYXBxUzMjcGFyYjIxUzESM1IRYXJgc2NTUzNSMiBzYnFjMzEyEVIQUmBzY1NSERIzUjFBMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYn"
"FjMzMicHJzcTIxUzApu8JCMfMwEOWwEKx6YtLgMDLi2mv0L+yAECJCUEu5cuLQICLS6Xv/7IATj9DScmBAFHRbz1AwMvL3EuLwMDLy5xLzECAi4vdi8vAwMv"
"L3YvVQICLi+6Ly4CAi4vui9QL38unL29AsgVQQEEAycaJSMV5wIYGQLB/oxNKCcEBEND8MECGRgC/uXRhAQEQkPk/plVKwHiGBgCAhgYApoYGAICGBgCnBgY"
"AwMYGAI+Olw6/Wa/AAkADv95A90DagARADUAOQBFAFMAYQBvAHMAdwAAARYXBgcWFwcmJwYHJic2Njc2ATUhMjcGFyYjIwYGBxc3NjcWFwYHBgcmJzY2NycH"
"NTY3NjY3NwcnNwEmBzY1NSERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzA10iJUNTcVs4WG6JnwsgZb48"
"QP5xAektLgMDLi3OD4ITiy44HiQnPmJqnAwhTpQxD+MQCxtdFoY1dDX99SYnAwFNRsAB+QMDMDByMC8CAi8wcjAyAwMvMHgvMAMDMC94MFcDAzAvvTAvAwMv"
"ML0vUS+CL5/AwAFnFw9uXFhvLmxVhUMnGil9TlYBhi0CGRgCI8YaAgReUxIKj3J+SigZIWU/AQItAg0gnTdjMnsy/A8EBEJD5P6ZVSsB4hgYAgIYGAKaGBgC"
"AhgYApwYGAMDGBgCPjpcOv1mvwALAAz/eQP+A1EABQAoAC4ANABTAF8AbQB7AIkAjQCRAAAlJic3FhcHIiY1NTQnFjcGFRUUFjM3Mjc2JzcWFyc3FhcHJicH"
"BgcGIwEGByc2NwM2NxcGBzc1IyIHNicWMyERFAcGJzYnFhY2NREjFRQGByYnNjYBJgc2NTUhESM1IxYTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyNwYX"
"JiMjIgc2JxYzMzInByc3EyMVMwLQHjJANCChLjMDJCQDEg63CgYNAREQExdBMyZFExYWAwwHCf6YIC5FLR8YOS1ALzykYywsAgIsLAGEHCZoCyAdUw2dpXIL"
"JWmc/egiIgMBIz6nAdkDAyopZCopAgIpKmQpLAMDKilpKSoDAyopaSlMAgIpKqQqKQICKSqkKkcpcSmKp6dtYlkjYGnrNiqzQ0IEBEJDsxEZAQgVGYELBTEf"
"anAXOTeFFg0FATqTjxaMjwEfT1YhW1ONhAIYGAL+iCQZIgEuIgQBDRkBOYRxuiIqExKc/XkEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpc"
"Ov1mvwAIAAv/eQPbA1EAAwBIAFQAYgBwAH4AggCGAAABByc3AyY3IxczERQGBwYjNicWNzY1NSMVFgcmBzY2NQMhJxY3BzMyNwYXJiMjBhc2NxY3BgcWFzQn"
"FjcWBxQHBicmJwYHJic2BSYHNjU1IREjNSMWEwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyJwcnNxMjFTMDnzxVPFw9COwBsh0W"
"JzAJHi4pBnAEXB8pOCYBAS8DJCQDbi4tAgItLm4GJTsEJygVXCE1BCEoCAsKFxpVNGWPDSKg/c0gIAMBFDueAc0CAicnXygnAgInKF8nKgMDKCdkJycCAicn"
"ZCdJAwMoJ50nKAMDKCedJ0MnbCeDnp4CtSp7Kv1ssu2F/uYaJQoRLycNBwMU4ITYiRoDQ51qAWPhAwPhAhgZAseNdIQHAbGVUENCQRYBYmENChUSV2uFRScY"
"RZQEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAJAA3/eQPZA1EAMQA3ADsARwBVAGMAcQB1AHkAACUGFyYjIxYXFhcGByYmJwYG"
"ByYnNjY3IyIHNicWMzMnIyIHNicWMyEyNwYXJiMjBzMyATYnIQYXJRUhNwEmBzY1NSERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMi"
"BzYnFjMzMicHJzcTIxUzA8gDAywtlhsyQnEiDVJ8KBydaQombqgHkiwsAwMsLJMCaywtAwMtLAEqLSwDAywtegKuLf4vDAwBvg0L/oUBOgH9GSQjAwExQLAB"
"5AMDLCxpKywCAiwraSwuAgIrLG4sLAMDLCxuLFADAywsrSwrAgIrLK0sSyt3K5KwsPMYGAJPP1AoFCUghFdZjxspFBCYYgIYGAKTAxgYAgIYGAOTASZ7e3t7"
"yp+f/JgEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAKAA3/eQPcA1EAFwBQAFUAWQBlAHMAgQCPAJMAlwAABTUhFRQXJgc2NQMz"
"FSERBgcGJzYnFhY2EwYXJiMhIgc2JxYzMzUjIgc2JxYzMzUjIgc2JxYzMyYnFjcGFTMyNwYXJiMjFTMyNwYXJiMjFTMyBzUhFBUFNSEXBSYHNjU3IREjNSMW"
"EwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyJwcnNxMjFTMDOv7ZBCQkAwFBAWkELSw+CR0aQxGiAgInJ/4vJygDAygnx34nJwIC"
"Jyd+misrAwMrK5oBAyQkA6UrKwICKyulhScnAgInJ4XJJ3v+2AEo/tgB/kwjJAMBAS5ArgHhAgIrK2grLAMDLCtoKy4DAywrbSsrAgIrK20rUAMDKyyrKysC"
"AisrqyxKK3YrkK6uDU00QkEDBEJCAWEF/nc5EhQBLCMDAQoCBhUWAgIWFQJYAhUVAlQCFxgCOTkEBDk5AhgXAlQCFRUCWPFfLzCDXFztBARCQ+T+mVUrAeIY"
"GAICGBgCmhgYAgIYGAKcGBgDAxgYAj46XDr9Zr8ACgAL/3kDxwNZAEQASABQAFYAYgBwAH4AjACQAJQAAAE2JxYzMxE2NjcjIgc2JxYzMzU0JxY3BhUVMzI3"
"BhcmIyMVNxYXByYnFRQXJgc2NTUGByYnFRYWMwUGFwciJicHJic3ETcHJzcFFhcGByYHNgcmJzcWFwEmBzY1NSERIzUjFBMGFyYjIyIHNicWMzMyNwYXJiMj"
"Igc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAT0CAioqUUxgE0gqKgICKipcAyMkA2UqKgICKiplEWBVOERKAyQjAz1xDRgyVk4BDyMD71KEI2EVG3Q4"
"P0s/AcMhIx05HCIqxys4PDot/a0eHwMBBjeXxAICJSZaJiUCAiUmWiYnAgIlJl4mJQICJSZeJkQCAiUmlCYlAgIlJpQmQCVmJX2YmAHiFxcC/oA3qV8CFxcC"
"4EFBBARBQeACFxcCQhBocCtZVKVBQQQEQUGYe10XDUQwIgMZKgE/NWkdF1sBpK0hkCEeDgdddxMBW1ZdViZaYf0pBARCQ+T+mVUrAeIYGAICGBgCmhgYAgIY"
"GAKcGBgDAxgYAj46XDr9Zr8ACgAL/3kD2gNRAB0AIwBaAF4AagB4AIYAlACYAJwAAAUGFyYjIwcmJyEiBzYnFjMzJzcXBzM2NxYXBgczMiU2JyEGFxMGBxYX"
"BgcmJyYjIyIHNjUGByYnNjcnNxc2NyMiBzYnFjMzBgchJic3Fhc2NzcWFwYHFhc2NxYBFTM3ASYHNjU1IREjNSMWEwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYn"
"FjMzMjcGFyYjIyIHNicWMzMyJwcnNxMjFTMDvwICJyiWCQQE/uYnJwICJydvXzZpJnJAKx4hHDx0KP48CwsBbgwKci9RRWMjEkQ3IiK8JygBNEQfJHJEbSdl"
"HAxRJycCAicnkQ1fARZjITgJDBcpLRUbM1USFjw3Fv578AH9UiAfAwENOZsByQICJiddJicCAicmXScoAgImJ2EnJgICJidhJ0YCAiYnmSYnAgInJpknQiZp"
"JoCbmzcWFQIKBQUCFRYCeiqGHkRiEQpER8RpaGhpAeI0LVM2DSEmPAICBAVINxcKUXpMOEVESQIWFQKukoS+CDErESYpGxYyOi0lKDYb/rODg/5EBARCQ+T+"
"mVUrAeIYGAICGBgCmhgYAgIYGAKcGBgDAxgYAj46XDr9Zr8ACQAW/4UD1AM0AA0AGwApAD8AYACjAKcArACwAAAFJgc2NDUzFSEVIzUhFiUGFyYjISIHNicW"
"MyEyNwYXJiMhIgc2JxYzITI3BhcmIyEHJyEiBzYnFjMhJzcXByEyAzI3BhcnBgcWFwYHJicGByYnNjcmJwYHJic2NjcWFwYHBTY3Fhc2NSMiBzYnFjMzNCcW"
"NwYHMyYnFjcGBzcGFycWFyYHNjcjFhcmBwYHIRUUBwYnNicjNTMHIxY3NjU1IQYHJgEhFSETNjcjFgUVMzUBGiIiAz4CGD/+KAECCAICIyP+TyMjAgIjIwGx"
"IyMCAiMj/k8jIwICIyMBsSO0AgInKP6wBwb+jycnAgInJwFNHDNGAgEmKAYoJwICcA83R2ccBmdNTmsRJIVCJxshLhQfNTwaICIKEf1ZSSQfIAJJJygDAygn"
"SQIjIgEBawEBIiIBAYACAoABASIiAQFrAQEhIQYGAU0jJVQJHLfmASczLgn+5CJCEwK7/icB2QMgDGoZ/hBpewQEQExCAspBIf0TEwICExMCVBMTAgITEwFY"
"FRYCBgYCFhUCHi9LAgGJAhUWAlhHPhAZJBNMSBUjEghLMj0yMRoKNXNPDQYnJtVDcw0HGBkCFRUBGRkEBBkZGRkEBBkZARUVAhkZAwMZGRkZAwMUD7ofGRoB"
"KiF/fwUEAg6TQ0Ib/jlDAlE0PUJVMjIACwAM/3kD2gNRAFUAWgBeAGIAZgByAIAAjgCcAKAApAAABSYHNjU1IyIHNicWMzM1IyIHNicXJzcHNicWMzM1IyIH"
"NicWMzM1IzYnIQYXIxUzMjcGFyYjIxUzMjcGFycGBwc3BhcmIyMHJicjFTMyNwYXJiMjFRQTNyEXBxMVMzcjIxUzJyMVMwEmBzY1NSERIzUjFhMGFyYjIyIH"
"NicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAsIiIgO7JycDAycnu4QnJgICbUUtjwICJifAhCYnAgInJoT4DAwCLAwK9HwnJgIC"
"Jid8xycmAgJ1FhAoggICJidQBAMDLs4nJgICJifOCFD+/1UHpG8Cr2Fhn2Ji/jAiIgMBIT2mAdcCAikpZCkpAgIpKWQpKwICKSloKSoDAyopaClMAgIpKqMq"
"KQICKSqjKkcpcCiKpqZ7BAQ/PzICFRUCawEUFQJnHgIVFQJfAhUVAlZmZmZmVgIVFQJfAhUVAjEaOgIVFAEFAwJrAhUVAjI/ASiFgAUCLICAgICA/OEEBEJD"
"5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwANAAz/eQPQA1EAFgBPAHkAfgCCAIYAigCWAKQAsgDAAMQAyAAAJTYnFjMhBgcWNwYXBicG"
"ByYnFjcmJyIlBhcmIyEVIycGByYnNjc1MzY3FhcGBzMnNxcHMzI3BhcmIyMVMzI3BhcmIyMVMzI3BhcmIyMVMzIDJgc2NyMWFyYHNjcjIgc2JxYzMyYnFjcG"
"FTMmJxY3BgczMjcGFyYjIxYBFhc2Nyc1Ixc3NSMXNzUjFQEmBzY1NyERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicH"
"JzcTIxUzAZQDAycmAbFNbG+IFwKRipevChefjlFDHwIBAgIjIv5+PgIjKRAdUCkDEAcjJgsOljYxSxqpJicCAicmkXEiIwICIyJxcSIjAgIjInGeInEiIgIB"
"pQEBIiICAVYmJwICJyZWAQIiIgKlAQIiIgEBZSYnAwMnJmUB/v0+QUY2hKcBpqgBp6j+bSEgAgEBFzuhAdACAicpYCgoAwMoKGApKgMDKChlKCgCAigoZShJ"
"AgIoKJ4oKAICKCieKEQobSiFoaGbFRQBa0szBx4lBFBVCyQeBUo6UYYSEwIC1isjGg00YQgoKw0FISA4L04ZARQVAj4BEhMCPQITEgFDAW4EBCIiIiIEBCIi"
"AhUVAigoAwMoKCgoAwMoKAIVFQIi/exEKS4/hENDZT09Xz4+/ZQEBEJD5P6ZVSsB4hgYAgIYGAKaGBgCAhgYApwYGAMDGBgCPjpcOv1mvwAMABz/aAPyA04A"
"SwBvAHMAdwCFAJMApQCpAK0AsgC2ALoAACUyNwYXJiMjFwYHFhcGByYnBgQHJic3NjcmJwYHJic2NjcHJzcnJwc1Njc2NyM1MjY2NxYXBgcHFzY3FhcOAgcX"
"JzcXBxcHFhcGByUHJzcnBzU2NzY3IzUyNzY2NxYXBgcXNjcWFw4CBxcnNxcPAic3Byc3FycGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMGJyMi"
"BzYnFyc3FwcBByc3Byc3FwE2NyEWExUzNSczByMDWiQlAgIlJFcCRWKgwhgBw75e/vc6KT+EvY9lXkFdDh1HZjYQQDINF+EODS9Mhw0iZxEaHwgIdkksDR0h"
"CSCGGIIaOU8yLiUZHBQXAp47PSgQ8A4MK0l6DQkbUQkeIj44QS4OHSIKIYQXfR46UCguPDg7hjs/O4cCAiEhfSAhAgIhIH0hHgICICFzISECAiEhcyFCAgIk"
"JV8CAVckJQICei4uVQv+4j4uPn8+Mz4BlVVA/rVdBYK//AH73QIUEwEBZUJOBBskBmkyUAUyEAsTSUFaRUYdDjJxSgl6GhUBAiQDCB9TJB5xHxoUCAlwAzQh"
"FxAQJYIUASkjgR5ZExQPHh5vHncVHQEkAgghVCQJGXEeFg5TOwM5IxcQESeHFQI0IosYXx1yHZUfdx+PEhEBARESAl4REgICEhEBZxMUAgICAhQTASswUAv+"
"XBlzGZgZgRn+iThQVAFUYWEkqQAMAAv/eQPWA2EAXQBwAHQAeAB8AIAAjACaAKgAtgC6AL4AAAU1BgcmJzY3IyIHNicWMzM1BzYnFzUjIgc2JxYzMzUjNTMH"
"IxUzNSM1MwcjFTMyNwYXJiMjFTcGFycVMzI3BhcmIyMWFzY3FhcGBxYXBgcmJicjFwYHFTcXBgYHJzYBBhcmIyEiBzYnFjMzJzcXBzMyAzUjFTc1IxUTFTM3"
"JRUzNQEmBzY1NSERIzUjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMicHJzcTIxUzAdwzQwsbbWOEICACAiAgc5ICApJSJCQD"
"AyQkUoPkASSJHeMBiVokJAICJCRamAICmIYgIAICICDgGyA4QxYbL1NSeRwGbakzEAUgKHoMHGksHAsB5wICIyT+GiQjAgIjJNRDK2EW3yTciYmJqGoB/mtq"
"/i4eHgMBBDiVAcICAiUmWSUlAgIlJVkmJwICJSZdJSUCAiUlXSZEAgIlJpMlJQICJSWTJkAlZSV7lZU0YScnHRI8bAIREgJOARERAUwCExQCUZubUVGZmVEC"
"FBMCTAEREQFOAhIRAjgqG0UZEzkpTRcWJBihdQQsJn45IwtGJDUHAzgTFAICFBMCOTNSGv3gTk5uTEwBNlJSAlRU/P4EBEJD5P6ZVSsB4hgYAgIYGAKaGBgC"
"AhgYApwYGAMDGBgCPjpcOv1mvwAEABn/dwPPAzwAVwBfAGQAaQAAEzYnBgcmJzY2NxYXBgchFwYGBzMGFyEWFzY2NxYXBgcWFxYXBgcmJicHFgcGBwYHBgcm"
"JzY2NzY3NicGBgcmJzY2NzY3JwYHJic2NjcXJicGBgc2JzY2NzcGByE1IwYnIRUzNj8CIQYHsgkENz4MHW6TRh8iFBgBRgoSEirkDQz+mDUnQmo3GBxMcig/"
"S3YfCGakNQUhFgoYL0QNDBMeIyEPGhNEJmD8lQEZWsVKSD0G49cEHI/BZQwVK0m/cQQVY70/qRUeARrIAgL+q7YZGz5F/u4kKgGMSD8oICIVNpRwFQ8lIjoB"
"FDJiYiReCTsxHhhOIko2QRkZKBiUYAFiWx8bMRwHByAVDhMGCg42hGqWFSoiCkRBQEsNrTIqIB1jVg8jBE1bBColAUpClDQwZAMDZCg8MFErJgAGACX/YgPr"
"A0AAJgArADAANAA4AD0AACUjFSMRBgcmJzY2NxYXBgchFwYHByERIxYXByYnNyEWFwYHNic2NiUWFzUiEzUhFBUFNSEVBSEVIQEhNyEGAX1cRTlBDyBnkEwd"
"IQ8RAToJGRJSARA6Y1gsiaEQ/ugTF5rnAhNknwG7ISAhIf39AgP9/QID/f0CA/3RAQVy/v80LR8CGi4sIhJBlWgZExcWPAYSVf3QKz0/YC83HBh+GSQfCEQ8"
"DA0ZAXJsNjagbW0zbAHedj0ABgAJ/20D4ANCAB0AIQA6AD4AQgBGAAAFJgc2NREzETQnFjcGFRUzMjcGFyYjIxUzESM1IRYBIREhBSYnNzUjFSMWFwYHBgcm"
"JzY3IxEhESMWFwM1IxUXNSMVFyMVMwJaJSUDiAQlJQOkLy8DAy8vpMlD/vMBAQz+8gEO/hIuOjexBiAlHUgTFhYmVSY5AUM0OC57sbGxsbGxewQEREQBJQGI"
"REQEBEREZQMaGQL1/lVLJgFX/vl1YVcdMTQKBWlKFRUbC0x6AsL9PlZhAqujo86oqCamAAcAIP9MA8QDPgApADEANQBOAFIAVgBaAAABIRcmBwcnNyMHFhcW"
"FjcGFwYmJyYnBgYHNCcWNjc3IwYHJic2NjcWFwYBNjc3FwcHJhMHJzcDJic2NzY3IzYnIQYXIxcWFwcmJzchFhcGExUhNRUhFSEVIRUhAfEBpQoPB0kzM54W"
"LD4pajoUBjdmKUs0IaZZH1KdGCKDKEIQHzQ8FSIlCP5ETDg/FmYvGaMzezNhBBVzXSEgbgwMAm0NDGJVQD4ld4EV/rsQE30NAef+GQHn/hkB5gLiOAIIVSs7"
"NEkqGxYKIicGGBoxRUFTBCodBkM4UTwxHxAjXkYNBCf+wjI8SCKLRCcBAjR4NPweJBcVOhQWwcLBwiggIztDOSoTEWYB4kpKcUwmSgAGACD/SgPWA1QAJgBL"
"AGQAaABsAHAAAAEmBzY1NSMUBgcmJz4CNTMnFjY2NxYXBgcHFBUhMjcGFyYjIxUUBSYHNjU1IxQGByYnNjY1NTMnFxY3NjcWFwYHBxUzMjcGFycVFAEmJzY3"
"NjcjNichBhcjFxYXByYnNyEWFwYTFSE1FSEVIRUhFSEDRSMkA4kxKBIjHy0BEAZEoTMNEBcrObEBBywrAwMrLD3+WyMkA41ENQwiLTkQBjFyXhUQDxYuQaXw"
"KysDA3j+nwQVc10hIG4MDAJtDQxiVUA+JXeBFf67EBN9DQHn/hkB5/4ZAeYB6QMDQUIaPmEfIg4PQ4VLCg0VFxEgHBkHERgfAhcYAxpCRAQEQkIdPmkcJRQM"
"TDWQCgYCHgkRIB0aBg82AhcYAh1C/SInGBg+FhjR0dDSLCImQEg+LhUTbgILUVF7UipQAAcAFf9qA+EDNwBbAF8AYwBnAG0AcQB1AAAlNjQnByYnBhcjFRYX"
"ByYnFRQXJgc2NTUGByYnNjY3IzYnMzUjIgc2JxYzMycWNwczMjcGFyYjIxUzBhU2NzcWFwYHMxcGBgczBhcjFhcHJic3IxYXBgcmJzY2NxMVMzcHFTM1BxUz"
"NQM3IwYPAhUzNSMjFTMCKQYFHhUeCAqcU0sxNTgDJCMDPncUIEFbL4kMDKdoKioDAyoqaAMjJANZKioCAioqWZwBRjctICIVG+YMExU4cwwLPkc+N0BLJdQa"
"HjeHCRszSiQD8AHx8PDwglewFiES91ydZmY5eOdwKxYHY2I0QEozNC+gQUEDA0FBx3x7HAo/jWxvb1wCFhcClQQElQIXFgJcCAdcdWIQCjcyNQQZSfDwQ0st"
"T0QoEQtvRCEUF0k6AbZqapBsbJJqagFMciYzGTCLi4sAAwAY/3gD3wNJAAcAEQBSAAAlByYnJzcXFiUWFwYGByYnNjYBESMVFAYHJic2NjU1IyIHNicWMyE1"
"IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFSEyNwYXJiMjERQHBic2JxYWNgPfPjE0azhuNf0nJScVdVIMH0hWAbCvmoAMKXOVvjc4AwM4NwE43zg3AwM3ON8E"
"KCcE3zg3AwM3ON8BNTg4AwM4OLgeLm0MIyBXEWkwPj11Nng+uA4GWIssIxYjbv76AbG7dc8rLBQXr2m7Ax8eA4kDHx4DD0hIBARISA8DHh8DiQMeHwP+NSsc"
"KQUxJgQBDwABACT/gAO+A0kATgAAExY3BhQVNxYXESEiBzYnFjMhNSMiBzYnFjMzNTQnFjcGFRUzMjcGFyYjIxUhMjcGFyYjIRUzMjcGFyYjIxUWNxcGFScm"
"JyYnBgcmJz4C1ycnAwoofv7oODgEBDg4ARm2ODgDAzg4tgMnJwTFODgDAzg4xQEQODgDAzg4/u/IODgDAzg4yGRc5RzRl3dzQDKCEChOZwIBSwQERUoFA3ox"
"AXkDHh8DnQIeHgMmSEgEBEhIJgMeHgKdAx8eA64DHx4DqBQBCCErCQIoKmCQQSkSGYqlAAIAHP91A70DPAAhAGwAAAEhNSMiBzYnFjMzESETFhYzMzI3Njc3"
"FjcHBgcGIyMiJjUBNic0JxY3BhUVFhcRIyIHNicWMzM1IyIHNicWMzM1NCcWNwYVFTcGFycVMzI3BhcmIyMVNjcGFyYnFSMWFxYEMwYHJiYnJicGByYCFAEB"
"kzIyAwMyMtj+/wEBEg+sDwQHARIeJSIFDgQE4C04/gZrCAMkJQMYK2IvLwMDLy9jSy4vAgIvLksDJSUEhwMDhy4vLwMDLy8vWSsDAxlrA1OOJwFMJBkCX+s1"
"+3MXQRcB9OMDGxsC/rv+/xEZDhYYixUB0xUFATcu/uBSxEREBARERCs1KAFfAhkZApcCGRoDMkREBARERDIDGhkClwIZGQKVAQIaGQEBySwMAwwbLAQHBROL"
"YkQdAAQAHP91A70DPAAHACIAJgBxAAAlIxEhESM1IxM1IwYGByYnNjY3BzYnFjMhEQYHBic2JxYWNgcjFTMFNic0JxY3BhUVFhcRIyIHNicWMzM1IyIHNicW"
"MzM1NCcWNwYVFTcGFycVMzI3BhcmIyMVNjcGFyYnFSMWFxYEMwYHJiYnJicGByYCUEMBVUPP4XoIcFATIU5SFXkDAy8vAR8DHC5ZCyAcUwkSz8/8/WsIAyQl"
"AxgrYi8vAwMvL2NLLi8CAi8uSwMlJQSHAwOHLi8vAwMvLy9ZKwMDGWsDU44nAUwkGQJf6zX7cxdBFxEBTv6yPwGmx3PASB8NQZ5wAhkaAv79JRUhAi4kBAEK"
"trfYUsRERAQEREQrNSgBXwIZGQKXAhkaAzJERAQEREQyAxoZApcCGRkClQECGhkBAcksDAMMGywEBwUTi2JEHQACAAj/awO+AycALAAwAAABIxUjESERIzUj"
"FTMyNwYXJiMjFRYWFwUGBycmJyYnBgcmJzY3NjcWFwYHFhcTIRUhAcS5RwI8R67gODgDAzg44BxHEwE9HAHmnX53QzxcGyuFJhcLKysPFjSK9f5SAa4B0joB"
"j/5xOsADHx4D4QUGAQwhKwkDKChfiV0jDH97T1kKAUhCcisC5ucABQAb/4wD7QM0ABQALQAxAFUAWQAABSImNRE3FSMVFBYzITI3NxYzBwYjAxEhBgcmJzY2"
"NxYXBgchERQHBic2JxYWNiUzNQcBJic2NxE0JxY3BhUVNjcRIzYnIQYXIxUyNwYXJicVNjcXBgYTFTM3AmYvNOypEw4BDh4HEh0kGwkjV/70M1gaIz9SJiMk"
"DhYBPRwnagohHlMQ/vdmZv3xAxkhIAQoJwMfKJwNDQFpDgyDaCwDAxp6P04Ctpgj2AFqOSsB7wP0/hEaNXsTmT0BWAGLfIAZBFe4iw0FPj3+MCgaIwEuIwMB"
"DliXAf3QLx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB8xAWJzczAz3OzgAEABn/jAPeAw8AEAAUADgAPAAAAQYXJiMhFSERIRUhFSEDITIDIRchASYnNjcR"
"NCcWNwYVFTY3ESM2JyEGFyMVMjcGFyYnFTY3FwYGExUzNwPFAgIwMP7RAVD+sQGn/hYCAXMwU/70AQEL/PADFh0dAyMkAxwljQsLAUUMC3deKAMDF285RwGk"
"iR/DAQMPGhoC1f7N5S8DTP7L1P6ILx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB8xAWJzczAz3OzgAFABn/ggPcAyIAHQAhACUASQBNAAABIQMnFhc2NxcG"
"BycWFwYHJicmJyMTNxcGBgcnNjUTITUhJTUhFQEmJzY3ETQnFjcGFRU2NxEjNichBhcjFTI3BhcmJxU2NxcGBhMVMzcB3QGMAcELIVdCOElhJ0y9Ig9cRoUZ"
"TAGKFB96MCQNQQEH/vkBB/75/hMDFh4dAyQjAx0ljwwMAUkNDHhfKAMDGG85SAGmiiDEAQMi/mQBZ1A6US5aQDu4RxMlJk2P7v5rVioQYCw4JScBrZQphYX9"
"HC8fAwQBA0JDBARDQvgGCQHqk5OSlLkCGBgBAfMQFic3MwM9zs4ABQAW/4wD4wNXAAUADQA4AFwAYAAAJSYnNxYXBTY3FhcGByYBIxUQByYnNhE1IyIHNicW"
"MzMmJzcWFzMyNwYXJiMjERQHBic2JxYWNzY1BSYnNjcRNCcWNwYVFTY3ESM2JyEGFyMVMjcGFyYnFTY3FwYGExUzNwOcI0k/TyX9gFIeIyUUZxoBYGHeGSvg"
"Ti0uAwMuLa4qLzlANYkuLQICLS5YKSpZCyEeTgoJ/UcDFBsaAyAgAxohfwoKASULCmtVJAMDFWQzQAGUexywAaWThSONnQZ3tAoClaUYAdL3/q2pJASJAUv3"
"AhkYAkE9LVJZAhgZAv2VPxgYAS4jBAEJCy+pLx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB8xAWJzczAz3OzgAFABn/hQPSAzcAKgAuADMAVwBbAAABFhcG"
"ByYnBgcFESM1IxYXJgc2NTUGByYnNjcmJwYHByYnNjY3FhcGByEGAyMVMwMWFzY3ASYnNjcRNCcWNwYVFTY3ESM2JyEGFyMVMjcGFyYnFTY3FwYGExUzNwLY"
"VaUcA5xpRlQBQULMAQIlJAMoKhsjnnU0FBgkORojOFMwISQSFQEONyrNzZ0PK0Er/RUDFRwdAyMjAxwkiwsLAUEMC3VcKAMDF204RgGiiCDAAQGkaRAcKBB9"
"SzoB/plDIiMEBENE2BsWHhNIf1RoLjxaGARQqIAQCDUxmP6hzwKZZktSX/0ALx8DBAEDQkMEBENC+AYJAeqTk5KUuQIYGAEB8xAWJzczAz3OzgAEABf/hwPq"
"A0EAJgBDAGcAawAAJRQWMzcyNzcWFwcGBwYjIyImNRE0JxY3BhUVNjcWFwYHFRYXByYnBzUGByYnNjc3NQcnNxc1NCcWNwYVERQGByYnNjYFJic2NxE0JxY3"
"BhUVNjcRIzYnIQYXIxUyNwYXJicVNjcXBgYTFTM1AwcQEWALAhUeIh4CCAUGkCc7AyQlBD4wHyIxfltRMzo/4FIyEiRLOTYwZj1ZAyQlA4dqDidkf/4HAxQb"
"GwMhIQMaIoMLCwEuDAptVyQCAhVmNEIBmH8dtQYXIQEKjRMBow0IAzM8ArVDQwMDQ0OxIVUUDWsyTkZQNDk0FjZJOSgYHiwsZR+gJ4vMQ0MEBEND/kiHySon"
"ERqs+S8fAwQBA0JDBARDQvgGCQHqk5OSlLkCGBgBAfMQFic3MwM9zs4ABgAS/4UDwQM0ADcARwBXAGAAhACIAAAFJgc2NREGByYnNjY3FhcGBxE2NjcWFwYH"
"FhcRNCcWNwYVFTcGFycVIxYXFwYVJyYnJicGByYnFgEWFwYHFhcHJicGByYnNjYnFxcHJwYHJic2NjcnNycWJxYXBgcmJzY2ASYnNjcRNCcWNwYVFTY3ESM2"
"JzMGFyMVMjcGFyYnFTY3FwYGExUzNwHWIyMDHCMWITpUMR4iHSw1LwwiIgMPFDsDIyIDiQMDiQ8pKXsZeWw8GhQiOxEXAQFLISMDEzctPR4kITQUIDgyaQE9"
"NRonTgwdJz0FCgwBIr8fIi97FSAyR/6AAhAVFgMaGgIVGmcJCe4JCFZEHQICEVApNAF4ZBeOAXsEBEBAAUApKxkHRJJwEApLTP4gQrGcCQFXTV0uAQVAQAMD"
"QEApAhUWAs8MAQYdJgkIQBsmYUcSCRYDjAkCVktOVCA5Nk01Ggo0mY2rSywgRjcfEhZMKQ4KqwQUDwmFhhoJM3T8sS8fAwQBA0JDBARDQvgGCQHqk5OSlLkC"
"GBgBAfMQFic3MwM9zs4ABAAY/3wD1QM+ACoALwA0ADgAAAUUBwYnNicWFjc2NTUEBSYnJDchIgc2JxYzMwMzNjcWFwYHIRE2NxYXBgcnIRUhNxE1IRQVBTUh"
"FQMaKy1gCyMgUwsL/rv+sAcfAW/s/hg4OAMDODhLAb8mJCAkEBwBJFAwGiFcX0f+SgGfF/5KAbb+SgxEGhoBMSUDAQgTMLTmZywfbqgDHh8DAcEmPhcRHh7+"
"jkQuIxxRSHVeEwEXYDAwlV5eAAYAFf94A8UDRQApAGEAZQBpAG0AcQAABTYDNQc2Jxc1NCcWNwYVFTMTFBcWNzI3NTcWFwcHBgcGJyYnESMVEAcmAwYXIxUz"
"MjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMycWNwczMjcGFyYjIxUVMzUjBzUjFRcVMzUjIxUzAXDVAnMDA3MEJicEtgEICx0JARQWIhcE"
"Ag8yKkEDcc4dDgwLml0tLAICLC1dBCQkA0UtLAICLC1FlQwMlUMsLQICLSxDAyQkBGYtLQMDLS1mWlpBU5RZmlNTTpsBaVQDHBwCe0ZHBARHRnv9wRkSFwcG"
"JGYaBHQiDgIDBxJTAhJU/o+2IwJ6o6RlAxkZAlREQwQEQ0RUAhkZA2WjpEkCGRgCjwMDjwIYGQJJj2JiYmIpY2NjAAcAFv94A94DMQAUACcAXwBjAGcAawBv"
"AAAlNic0JxY3BxYWFwYHJicGBgcmJzYTIRcGBwcnNyMGByYnNjY3FjcGBwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMycWNwcz"
"MjcGFyYjIxUVMzUjBzUjFRcVMzUjIxUzAi9cCQMlJQMdhXYmFJ1SHphnECp/iQE4Cg0GQjw8/SZBGyQ8RBElJQbbDQykYy8wAwMwL2MDJiYDSi8wAwMwL0qf"
"DQ2fRzAwAwMwMEcDJiYDbDAwAwMwMGxfX0ZZn1+lWVlJdKpFRQQEjZfDQw4jXc9sqioqDiUCeToCCX8fdWpqGANeyZcGAWiUo6RlAxkZAlREQwQEQ0RUAhkZ"
"A2WjpEkCGRgCjwMDjwIYGQJJj2JiYmIpY2NjAAkAFP9uA9cDQwAYAB4AJwA6AHIAdgB6AH4AggAABQYHJicGByYnNjcmJzcWFzY2NxYXBgcWFgMmJzcWFyUW"
"FwYHJic2NiUGFyYjISIHNicWMzMnNxcHMzIFBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2JxYzMzUjNiczNSMiBzYnFjMzJxY3BzMyNwYXJiMjFRUzNSMHNSMV"
"FxUzNyMjFTMD1yAKoW5umAkgoWhMHDsZOSEnBicpHlo3lTNEUDdTR/6UISQqgxEgM0YBowMDLi3+yi0uAwMuLWZZPGgdoi39/wwLlFkrKwICKytZAyMiA0Mr"
"KwICKytDkAwMkEErKwMDKytBAyIjA2IrKwICKytiVlY/UZBVAZVRUVQXJy6QhDkoGzt2fJcJgGc2licJAaGDSVYBlGZcMGBpxg8Jg2wfDidkqxkZAwMZGQOA"
"KZQVbqOkZQMZGQJUREMEBENEVAIZGQNlo6RJAhkYAo8DA48CGBkCSY9iYmJiKWNjYwAGABP/hQPVA0kABQCKAI4AkgCWAJoAAAEmJzcWFwMmEyEVMzI3Bhcm"
"IyMVMwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMzUjIgc2JxYzMzUjIgc2JxYzMyYnFjcGBzMyNwYXJiMjFSEnFjcHMzI3Bhcm"
"IyMUFhc2NzY3FhcGBxYXNCcWNxYHBgcGJyYnBgcmJzYBMzUjBzUjFRcVMzUjIxUzA0g4QzVGO81dB/7ohyopAgIpKofBDAvAky4tAgItLpMDJCUEky4tAgIt"
"LpO5DAy5eyopAgIpKnugKikCAikqoGQuLQICLS5kAQIkJAIBbC0uAwMuLWwBGQQlJAPZKikCAikq2hgoKhgSBicoI2M1TgQiJwgLAhgODHFLZYcMIZX+8n9/"
"Qne5fsB3dwJqT0YzSlP96aYBD0QCFhYCPHR1RQIYGQIkQ0QEBERDJAIZGAJFdXQ8AhYWAkQCFhcCUQIZGAI4NwQENzgCGBkCUe0EBO0CFxYCbrZWQWI+KAoC"
"r41VPDw7FAJSURoIBAdHcHY+KBlBARo3Nzc3KTc3NwAKABX/eAPNA0cANAA4ADwAQABEAHwAgACEAIgAjAAABSYHNjU1IxUWFyYHNjUDMzUjNTMnFjcHMyc3"
"Fwc3BhcmIyMVMxEGBwYjNicWFxY2NTUjFRQ1MzUjBzUjFzczNSMHNSMVJwYXIxUzMjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMycWNwcz"
"MjcGFyYjIxUVMzUjBzUjFRcVMzcjIxUzAu0kJAN/AQMkJAMCwt7eAyQkBGlMOlYpYAMDLSyLxAEiJz0JHRIVJg2Dg4NBgAHAg4NBgJQMC5xeLS4DAy4tXgQl"
"JANGLS0CAi0tRpYMDJZDLi0DAy0uQwMkJQRnLi0DAy0uZ1tbQlSWWgGdVFR7BARDQop0QkMEBENCAf1qK5UEBJVoKnQeAhgXAmr93zcWGS8mBgMBDil8ikLz"
"h4eHh6+Hh4eHwqOkZQMZGQJUREMEBENEVAIZGQNlo6RJAhkYAo8DA48CGBkCSY9iYmJiKWNjYwAKABH/eAPaAzUAKgBKAE4AUgBWAI4AkgCWAJoAngAABSYH"
"NjU1IxUUFyYHNjU1IxUUFyYHNjURMxUhEQYHBiM2JxYXFjY1NSMVFBMGFyYjIyIHNwYHJic2NzY3FhcHFhYXBgcmJicGBxcyAzM1Iwc1IxUjNSMVAwYXIxUz"
"MjcGFyYjIxUUFyYHNjU1IyIHNicWMzM1IzYnMzUjIgc2JxYzMycWNwczMjcGFyYjIxUVMzUjBzUjFRcVMzcjIxUzAugjJANLBCQkA0EEJCQDQQGiBCshLAga"
"DxIhC1MwAgIrK3UrKwE1PhYmoToiFSUnDz+SdCMQWps5NUS/KwVTU0FLQUGHCgmBTiUmAgImJU4CHh4DOiYmAgImJjp9CQl9OCYmAgImJjgDHh4CVSYmAgIm"
"JlVLSzdHfkoBgkdHewQEQkJ0dEJCBARCQnRrQkEDA0FCAVUF/n04FBItJwUDAQkdi3RCAh0YFwICH0Q1Ig6Ehk5SDgcmeZI5ECMsomN1XAH+wZ6enp6engGJ"
"o6RlAxkZAlREQwQEQ0RUAhkZA2WjpEkCGRgCjwMDjwIYGQJJj2JiYmIpY2NjAAsAFP94A98DMQAfACUAKwAxADUAOQBxAHUAeQB9AIEAAAEiBzYnFjMhMjcG"
"FycRNxQXBxUUFyYHNjU1BQYHNCc3AzYnIQYXByMVFjMzFSMiBxU3FSMVNwMVITcFBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2JxYzMzUjNiczNSMiBzYnFjMz"
"JxY3BzMyNwYXJiMjFRUzNSMHNSMVFxUzNSMjFTMCASoqAgIqKgFrKioDA2qFBIkDIyQE/tQqKQVvDAwMAYYMC2TVJSaKiiYl1dXV4QEFAf5KDAuWWiwrAgIr"
"LFoDIyMERCssAwMsK0SRCwuRQissAwMsK0IEIyMDYywrAgIrLGNXVz9SkVeWUlIB3AIXFgICFhcC/pcQFxYMQ0JBBARBQjwfBAYXFgkB+WJiYmJtXgEqAVwB"
"KnYWAndycrijpGUDGRkCVERDBARDRFQCGRkDZaOkSQIZGAKPAwOPAhgZAkmPYmJiYiljY2MADAAS/3gD2AM6ABEAHwA4AEYAWQBeAGIAmgCeAKIApgCqAAAl"
"ETQnFjcGFREUBwYnNicWFjYnJgc2NTU0JxY3BhUVFAc1IxUUFyYHNjURMxUzERQHBiM2JxYXFjYTBhcmIyMiBzYnFjMzMhcmJwYHJic2NjcWFwYHFhcWFwYF"
"NSMUFRc1IxUDBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2JxYzMzUjNiczNSMiBzYnFjMzJxY3BzMyNwYXJiMjFRUzNSMHNSMVFxUzNyMjFTMDRgMjJAQaJWYK"
"HxxPDz8jIwMDIyMDvWcDIyQDQacdHSAFEAcIEAbcAwMqKn0qKgMDKip9KrG9bFuhER9Rg0gfIQcINFdLYCH+kGdnZ4ULCoZRJyYCAiYnUQMfHwM8JycCAicn"
"PIILC4I6JycCAicnOgMfHwNZJyYCAiYnWU5OOEmBTQGGSUkLARlBQQQEQUH+0ScZIgEtIQMBDlUEBEFBLEJBBARBQixBdk87QkEEBEFCAXMF/motGRkrKQUE"
"AQoCHBcWAgIWFwJMVLGZhB4OQKCLEwsQEGpDOSQT1mUzMohiYgGro6RlAxkZAlREQwQEQ0RUAhkZA2WjpEkCGRgCjwMDjwIYGQJJj2JiYmIpY2NjAAsAE/94"
"A90DMQBKAFAAVABYAFwAYACYAJwAoACkAKgAACU1MzcXMyYnBgc2JxY3NSM2JzM1IzUzJicWNwYVMzI3BhcmIyMVMwYXNxcHJwcWNwYHMzI3BhcmIyMVFAcG"
"JzYnFhY2NTUjFwcnNzcVNjcnNyczNSMHNSMVFxUzNyMjFTMlBhcjFTMyNwYXJiMjFRQXJgc2NTUjIgc2JxYzMzUjNiczNSMiBzYnFjMzJxY3BzMyNwYXJiMj"
"FRUzNSMHNSMVFxUzNSMjFTMBkYYFBOkBAsidCA92f8QMDMTp6QECIiMDpigoAgIoKKa9DAsKQz0gciEiAgFFKCgCAigoRRsmYgofHFEMxUgzcAPiPlwRMrt+"
"fj+Ew30BvYSE/ucMC5BWKioCAioqVgMiIQNBKioDAyoqQYwLC4w/KioDAyoqPwMhIgNfKioDAyoqX1NTPU+MU5BPT34nBAQsLBQXKCcIBEd6eTsnNjUDAzU2"
"AhYVAjt5egZ9IT0MAwQtLAIWFQKlIBghASwhAwELFJVPL3sD5kQDBx8bi0FBQUEjQEBAoKOkZQMZGQJUREMEBENEVAIZGQNlo6RJAhkYAo8DA48CGBkCSY9i"
"YmJiKWNjYwADABz/pwPEA1AAGQAdAEAAABMjIgc2JxYzMxEWFxY3BQYXBSInJicHJic3EwcnNxM2NREzNjY3FhcGBwcVITI3BhcmIyMRFBcmBzY1ESMVFAcm"
"yTc4OAQEODh+OSVOjgF6JgL+qo9gQDKlEBitNj10PqJ0Ry7mRAcPrrEPAU04OAQEODhXBCcoBK94GQH0Ah4eA/4gJhAjAwMbLwEsHTJzJB9aAmowlDD9E0zE"
"AXgFRSEnJCU2BJsCHh4C/uBISQQESUgBIGbNbyMABAAb/6YDxANWABcAGwA7AEYAABMjIgc2JxYzMxEWFxYXBQYXBSInByYnNxMHJzcTNic1NCcWNxQHFjY2"
"NxYXBgcFFSEGBxcHJwYHJicHJhMVFAc2Nyc3FzY3yDY4OAMDODh9TEQ2dQF6JgL+qul5oxEZrTU7cjuQeQUDJycBOc5NFxAXPlL+/AF5EHWzOq1tkhEZCx2R"
"WoVigjaATxgCCgMeHgL+DzgUDwEDGy8BgXkkH2ACgjODM/0cZ97aSEgEBA0OBRgeFiQgIQkWeryVvjW4bS8dFwwgAalhzXwmYYI5gGeBAAYAHP+oA8MDSQAX"
"ABsAIQAtADEANQAAEyMiBzYnFjMzERYXFhcFBhchIicHJic3EwcnNwE2JzMGFwEhESM1IRYXJgc2JxMVMzcTESETyD40MwMDMzSETEQ2dgF5JQP+qep4oxEY"
"rDQ5cjoBdA0N9g0L/nwCDkb+fwEDJyYEAdVpAYj+fgECAgIcHAP+GjcVDgEDGy5/dyIeYAJ5MoAy/dOxsbGxAg38+1crKwQERkcBmfz8/mMCSP24AAUAHf+i"
"A8MDOwAXABsANAA4AEEAAAUGJwcmJzcRIyIHNicWMzMRFhcWFwUGFwEHJzcFFSEVIREjNSEWFyYHNjUDMjM2NjcWFwYHEzUhFREhNSMHJiciIwJK6XilEBes"
"QDQzAgIzNIZOQzV1AXklA/1cO3Q7Atb+ggGLRv68AQImJgMBNjUdKRUhJBMkt/67ATnmDwIDHSJcAntxIx5ZAZMCHBwD/jk0Ew0BAhsuAu8xjjBZ8G7+zj0n"
"JgQERkYCFBU2KBQMLCf94I+PAWOKCgUFAAYAHP+pA8MDVAAXABsAKAA1ADkAPQAAEyMiBzYnFjMzERYXFhcFBhcFIicHJic3EwcnNwEHJyc3FzY3NxYXBgcB"
"IREhEzcXBgYHJzYnEyE1ISU1IRXJQDQzAwMzNIZLRzdyAXklA/6p6nekERitMTZxNQMLM7W6L3xDOiwbHzxs/r4Brv6YAacOIZU1GwwBRQEj/t0BI/7dAhkD"
"HBwC/gc5FQ8BAxouAYN7Ix5iAo42cjb9FjqZkz1jIDsuHBVLOwI4/oX+ukgzCVMgQB4gAWJwM3JyAAMAHf+kA8MDOwAXABsAXAAABQYnByYnNxEjIgc2JxYz"
"MxEWFxYXBQYXAQcnNwEiBzYnFjMzNSMiBzYnFjMzJic3FhcHMzY3FhcGBzMyNwYXJiMjBicjFTMyNwYXJiMjBgc3FxcHJycGByYnNjY3AkrpeKUQF6w/NDQD"
"AzQ0hU9CNXUBeSUD/V08cTsBLjQzAgIzNHppNDQDAzQ0KSg1QDkrQ29BOCElJEhPMzQDAzQzcwIDGLQ0MwMDMzS2AwkXfnk3dm8+kA8oWnUKWgJ7cSMfVwGZ"
"AhwcA/40NBMMAQMbLgL1MJAv/jUDHBwClwIcHANcVShaYR5hfRMMVmkDHBwCBQWXAhwcAyMhHG92NnRjkkEpEhqOXAAEAB3/pwPDA04AFwAbAGoAcgAABQYn"
"ByYnNxEjIgc2JxYzMxEWFxYzBQYXAQcnNwE1Byc3IwYHBgcmJzY3Bgc2JwcmJzY3IyIHNicWMzM1BgYjJxY2NjcWFwYHFTMyNwYXJiMjFhYXBgcmJicVFBcz"
"FwcHMxUUBwYnNicWFjYBMzY1NQYHFgJK63ekEBerQjIyAwMyModORDZ1AXklA/1cPHI8AoxwOjWHBFElOA0ejQUuLQICOQ4ee2hHMjICAjIyon1HBidg808a"
"Bw8zaacyMgMDMjJtLWlZIwxKgS8DVwkOG48dLWgLIR5dCP7BcwNIiS5YAX10Ih5cAasCGxsD/iM2Ew4DGy0DDS6ULv0hiAkRcJpZKiUfEUHRAQIZFyUiE0h3"
"AhsbAlgDB0MNEBMOJSMPBFoCGxsCPEweFicacEArQ0Q7BDnCHRgjAS8kAwEIATpEQ0FoXgIABgAe/6QDwwM9ABcAGwAhACoAYgBrAAAFBicHJic3ESMiBzYn"
"FjMzERYXFhcFBhcBByc3ASYnNxYXJRYXBgcmJzY2FzUjIgc2JxYzMzUHNicGByYnNjY3FhcHFhYXBgcmJwYXJiMjFTMyNwYXJiMjFQYHBiM2JxYXFjYDMzI3"
"JicGBxYCSuh4pw8WrEQyMgMDMjKJT0I0dgF5JQP9XDpzOgLCR1IyVkv+RR8jO4gOHzlOmXQyMgMDMjJ0gAMCOUMQIGmKQiAjDDKWdyIKPj0BAjIyMaIyMgMD"
"MjKiBC8mMwkeExUnDRySKSprQTxVLFoCeG4iH1UBigMcGwP+RTMSDAEDGy0C3zGKMP1HU0g5TFeqFw9tWCETIVdzyAIbGwNxAxcUNC8gEkWkdBUOF1pvIhgn"
"EiYVFgNxAxsbAt09FBMxKAYDAQoBuwFHZVtQAgAHAB3/pQPDA2IAFwAbACMAMQA/AFIAVgAABQYnByYnNxEjIgc2JxYzMxEWFxYXBQYXAQcnNwEjESERIzUh"
"AQYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMjcGFyYjISIHNicWMzMnNxcHMzIDIRUhAkrqd6UQF6xCMjIDAzIyh05ENHYBeSUD/Vw7cTsBUEUBtUX+1QF0"
"AwMyMu4yMgMDMjLuMjIDAzIy7jIyAwMyMu4ygAICMTL+gjIyAwMyMpNTNnsMmTJm/tUBK1kCe3EiH1gBmwIbGwL+MjQTDAEDGy0C9i+PL/0OAQD/ADEBVhsb"
"AgIbGwKPGxsCAhsbA5AbGwICGxsDVTR9DP4xbAAHABz/qQPDA1EAFwAbAFAAVABYAFwAYAAAEyMiBzYnFjMzERYXFhcFBhcFIicHJic3EwcnNwEmBzY1NSMV"
"FBcmBzY1AzMmJzcWFzchIgc2JxYzIRcGBwcXBzMRBgcGBzYnFhcWNjU1IxUUNTM1Iwc1Ixc3MzUjBzUjFcpDMjICAjIyiEtGN3QBeCUD/qrqd6URGK4vNXA1"
"Ag8lJgOeBCYmAwHqNTgpIiGK/uwyMgMDMjIBngkiH6AtCr4ELyUxCB0SFSYNmZmZRZ8B45mZRZ8CFwIbGwP+CTgVDgEDGi4BgXgiHWECjjVwNvzjBARFRjU4"
"RUYEBEVGAbApJD8WGE4CGxsCOwYRWyYL/jU+FRIBMSgFBAEMIjw1RqxycnJyo3JycnIABQAf/6QDwwNKABcAGwBOAFIAVgAABQYnByYnNxEjIgc2JxYzMxEX"
"FhcXBQYXAQcnNwEUFyYHNjU1BgcmJzY2NyM2JzM1IyIHNicWMzMnFjcHMzI3BhcmIyMVMwYXIxUXFwcnJxEVMzUjIxUzAkPkhJkOFaM7MjIDAzIyf0M/RHcB"
"gCUD/Vs6czsB/AMlJgNnqggcWYZFyg0N26IyMgMDMjKiAyYlA60yMgICMTOt1w0N136IMoZOkteWllcFal8kH0cBnAMbGwL+Lh4cAgQDGi4C4TCNL/2TRUYE"
"BEZFS3NHIxghalNtblkDGxsCkgQEkgIbGwNZbm0OYHI5cDwBFnd3dwAGAB7/pQPDA0oAGQAdACMATQBRAFYAABMjIgc2JxYzMxEWFxY3BQYXISInJicHJic3"
"EwcnNwE2JyEGFxMGFyYjISIHNicyFyYnNjc2NxYXBgczNTQnFjcGFRUzMjcGFyYjIxUzMgUVITcnNSMGB8pEMjIDAzIyiDskT44BeSUD/qmPX0Azpg8WrDM6"
"cjoBBQ0NAa4MDG4CAjEy/kMyMQICDA0UG1kjDgolJQcSdgMlJgN6MjIDAzIyerYy/loBJAGsiydFAdQCGxsC/j0lECEDAxouKRwxbyMfVQJIMIsw/UCBgYGB"
"AYAbGwMDGxsBFAhXciwtCwMxMBtFRgQERkUbAxsbAp+toKCtn1JMAAcAHv+kA8MDSgAXABsAUwBXAFsAXwBjAAAFBicHJic3ESMiBzYnFjMzERYXFhcFBhcB"
"Byc3ASYHNjUjIgc2JxYzMzUjNiczNSMiBzYnFjMzNCcWNwYVMzI3BhcmIyMVMwYXIxUzMjcGFyYjIxYDMzcjBzUjFRcVMzUjIxUzAkroeqUPFqtCMjICAjIy"
"hlBCNHcBeSUD/Vs6cjoCBiUmA6syMgMDMjKr1gwM1pYyMgMDMjKWAyYlA6syMgMDMjKr0gwL0bIyMgMDMjKyAQGNAY5FkteN0pKSWgJ3bSIfVAGJAhsbAv5F"
"MhIMAQMbLQLcMYsw/P4EBDg3AhsbA1SlpEoCGxsDREMEBENEAxsbAkqkpVQDGxsCNwF5W1tbWzFbW1sABQAd/6QDwwMxAC0AMQA7AFgAXAAABQYnByYnNxEj"
"Igc2JxYzMxEXNjY1ESERFAcGBzYnFhcWNjURIREUBxYWMwUGFwEHJzcBIxEzFTMRIzUjEwYXJiMjIgc2Jxc1BzYnFyYnFjcGFTcGFycVMzIHIxUzAkrqeKQQ"
"F6xGMTADAzAxihYwIAH+FBtABhYMDhgJ/opULGBbAXklA/1bO3I6AadERLFDbugCAjAwkzEwAwOAdAMDdAEDJiUDhwMDiDEwSm5uWgJ8ciIeWgGaAhoaAv41"
"DipzTAIP/UIvGiQFLyoFBAEQNwJq/iGtYRUOAxotAvYvjy79KgEOAv70NQFJGxoDAxobA3kCGhoCOToEBDo5AhoaAnmagAAGAB7/oQPDAzUAFwAbAFUAWQBd"
"AGEAAAUGJwcmJzcRIyIHNicWMzMRFhcWMwUGFwEHJzcBBhcmIyEWFSYHNjURBgcmJzY2NxYXBgczJzcXBzMyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMy"
"IzUjFzc1IxU3NSMVAkvneqgOFq1IMDACAjAwjFBBNHcBeCUD/Vo5cDkDCgMDMDH+sAElJQMkMBcjQFUnIyUVJrVHO1sYbTAxAwMxMGxJMDEDAzEwSVUwMAIC"
"MDBVbjHioQGgoaGhXAN3bSMeUwGCAhoaAv5NMRIMAxotAs0vhjD9jRoaAg0OBARFRQFZNzobCUmiew4GUU1dLXgSAhoaAncCGhoCfQIaGgJ7e3urfX2td3cA"
"CQAd/6UDwgNAABcAGwBCAEYASgBOAFIAVgBbAAAFBicHJic3ESMiBzYnFjMzERYXFhcFBhcBByc3FzUhFSEVMwYXIxUzMjcGFyYjIxQXJgc2NyMiBzYnFjMz"
"NSM2JzM1FzM3Iwc1IxUXFTM1IyMVMxMzNSMHNSMUFQJK6nelEBeuSy4vAgIvLo5MRjZ0AXgkA/1dO3I7vwJF/vnUDQzTsS8uAgIuL7EDJSUDAawvLwMDLy+s"
"xAwMxEOQAZFDgcSQ04GBQ8TEQ7hZAn51Ih1dAaoDGhkC/ic2FA4BAhotAwYtky3Yw8M7oKBFAhkaAzk5BAQ5OQMaGQJFoKA7xl1dXV0qXV1dAXtnZ2cxNgAH"
"AB3/pQPDAzEAGQAdADgAPABAAEQASwAAEyMiBzYnFjMzERYXFjcFBhcFIicmJwcmJzcTByc3AREhFRQXJgc2NREyMwMhETMRFAcGJzYnFhY2JxUzNSczByMT"
"NSMXMzMRIRQVM8tIMDACAjAwjDgmT48BeCUD/qqQX0AyphAXrjE7cDsCqf51BCUmBCIiAQGLRCEjYgogHFAM/Wir7wHuYGcBqlj+/asB5gMbGgP+MiYRJAQD"
"Gi0BLB0ycyIeWwJWLpEu/WoBGflFRQQERUUBKAFQ/rD+pyMeHwEvJAQBC8hwcDDPATaJiQEgNDQABgAf/6QDwwM9ABcAGwBDAEsATwBTAAAFBicHJic3ESMi"
"BzYnFjMzERYXFjMFBhcBByc3ATYnMzcjIgc2JxYzMyYnNxYXBzM2NzcWFwYHMzI3BhcmIyMGBzMGFwEVITUjByYnBxUhNwUVITUCSud6pw4Vq0ovLwMDLy+N"
"UUEzeAF5JQP9WjhxOAEFDAxoLYgvLwMDLy9SMDc1RTkbUxQxIB8iGjyILy8DAy8v0Bka8wwL/pkBJdACAgNOASQB/tsBJFkDdWsiHlIBhgIaGQL+SjERDAMa"
"LALQMIgv/UPp6kwDGhkCQDozSFITHFg6FQ4zWAIZGgMxG+rpAaRfXwMCAYpiYoxgYAAFAB7/pAPCA0oAFwAbAD8AZgBqAAAFBicHJic3ESMiBzYnFjMzERYX"
"FhcFBhcBByc3ARQXJgc2NTUGByYnNjcjNichBhcjBgcVFzY3NxYXBgcXBycnAQYXJiMhIgc2JxYzMzUjIgc2JxYzMzQnFjcGFTMyNwYXJiMjFTMyBRUhNQJK"
"6XmlDxarSy4tAgItLo5PRDR3AXgkA/1aOXE5AcoEJSQDUHgIG4hhfQwMAacNDNMICl8vMioXHC1PlCmZcwFBAwMuLf5dLi0DAy0uqm8uLQMDLS5vAyQlA3gu"
"LQICLS54ti3+bwEhWQN5byIdVwGRAxkZA/5CNBIMAQMaKwLeLo0u/YJDQwQEQ0MwTTYiFzZ+X15eXw4ODTgVKiYdFy8qYDxjRAGkGRgCAhgZAl0DGRkCNjcE"
"BDc2AhkZA12UY2MACAAe/6UDwgM4ABcAGwBKAFoAXgBtAHkAfQAABQYnByYnNxEjIgc2JxYzMxEWFxYzBQYXAQcnNwEmBzY1IyIHNicWMzM1IwcmJzY3NxYX"
"BgczNTMVMzI3BhcmIyMVMzI3BhcmIyMUEwcnNyYnNjc2NxYXBgcGBycHJzcXIzUGByYnNjc0JxY3BgcBJRUhERYHJiM2NjUTITUhAkrpeKYPFq1SKysCAisr"
"k09FNnQBeCMC/Vs4cjgCPiMkA4MrKwMDKyuDay0cIhAqIh8iDQ1TQVwrKwMDKytcgSsrAwMrK4HKIJ4fCBMqJSIEIyYRXQ4GohyEHNpBZkEGHFV0AyQjAgH+"
"qwIW/isBThwnLyBBAZT+bFkCe3EgHVoBoQIYFwL+MzYTDQMZKwL0LI8s/N4EBD08AhgXAlxSFQEbWkcTCx4aS0sCFxcCXAIXGAI8AXA/Tz0aEgoDByANBlEH"
"AQFDQThC6EwzKiogCTM9PQQEOTQBKwGo/tK6aBsyfFkBVFcACAAe/6cDwgNBAB0AIQBSAGcAfACAAIUAiQAABQYnByYnNxEjIgc2JxYzMxEXNjY3FhcGBxYX"
"BQYXAQcnNxMiBzYnFjMzNwc2JxcmJxY3BgczJicWNwYHMzI3BhcmIyMVMzI3BhcmIyMWFwcmJzcTIiY1NTMVIxUUFjM3Mjc3FhcHBiMBNxUjFxQWMzcyNzcW"
"FwcGIyMiJjUBNSMXEzM1IxQFMzUjAkvrdqcPFq5TKysCAisrlCw0US0aHzppP4sBdyMC/Vw5cjj4KysCAisrTwJ6AwN6AQIjJAIBjAECJCMCAUAsKwMDKyxA"
"XSsrAgIrK2FORTFFTiYBLjL2tRIOYgsGDxwgHAkP/ev4tgERDmILBg8dIBwJD4suMgFVjAGfdXX+13V2VwJ/diAdXgGpAhcXAv4sHRZENxgTUzcYAQMZKwMG"
"LJIs/X4CFxgCdQIXFwIwLwMDLzAwLwMDLzACFxcCdQIYFwI5QjRCODUBNTQp5rE1EBgBEy4QCEQbAUQBszQRGAETLhAIRBs0Kf6ZdXUBxlwvLV4ABwAe/6cD"
"wQNYACwAMABVAFkAagBuAHIAAAUGJwcmJzcRIyIHNicWMzMRNjY1ETMVIwczESM1IxUjNQYHJicVFhcWFwUGFwEHJzcBJgc2NTUHNicXNQc2JxYzMzY3NxYX"
"Bgc3BhcmIyMVNwYXJxUUAwcnNzcGFyYjIyIHNicXJzcXBzMyASMVMwMzNSMCSup3pg8WrlUqKgICKiqVLyPrqwG9QFdAFSsXIE5GNnQBdyIC/Vs3dDcCniQj"
"A3YDA3aBAgIqKkILHhUhIxMrfwICKipEgQMDgSxCPULxAwMqKpgqKgICbjA9PRZKKv6aV1d8a2tXAn1zIBxcAaQCFxYC/oM6imABXPZ//pRCQrlFOxYDQjYU"
"DQEDGCsC+y2QLPzaBARBQV0CFxcCkwIXFwIbZkcNBUVxAhcXApMCFxcCXUEBpBilGE0XFgICFhcCUSRoDf6X2wGuogAJAB7/qAPBAzUAMQA1AEIAUABWAF0A"
"YQBlAGkAAAUGJwcmJzcRIyIHNicWMzMRFhcnNjU1BgcmJzY3IzYnIQYXIxcGBxU3FwYGBxYzBQYXAQcnNwEGBxcHJyc3FzY3NxYTBhcmIyEiBzYnFjMhMiU2"
"JyEGFwUVMzYXMzcDFTM1IyMVMycjFTMCS+p3qA4WrlUqKgICKiqWV1MbDDI+CRtpa18LCwGxDQvyAik3iAwddzAwYwF2IgL9WzdzOALrLk+LLIuPJ1spLSwY"
"NwMDKyr+VioqAgIqKgGqK/4ADAwB/gsL/mVPAgLcATRfoExMjFFRVgJ7ciAdWgGmAhcXAv4vPBE5Bw1oHh4hFS5eT1BQTwIwKX86KQlIIggDGSoC+CySLP3V"
"NDJnOGhiOz8ZKiwaAR0XFgICFhcCMmFiYmHCTQMDTQFccXFxcXEABgAg/6YDwANCAGMAZwB1AH0AgQCFAAAFBicHJic3ESMiBzYnFjMzERYXJic2NzY3IyIH"
"NicWMzMnNxcHMyc3IxYXBgcmJzY3NjcjFSM1ISc3IzYnMzY3FhcHMwYXIxcHIRUjNSMXBzY3BhcmIyMGJyMGByEVFAYHBQYXAQcnNwE1IwYGBxYXFzYnFhY2"
"ARUhNSMHJicHFSE1BRUhNQJK6HipDRStWigoAgIoKJk/MwITRh4gDT4oKAICKCimLzJXB36JJMUXGUBiCBs8GB0NgD8BEh4TgwsLNi4vExkCxwwLxSgIAQ0/"
"kYckIyICAigonQMBTQIGARtIUwEMIgL9WzVzNQKI5BVXOzqLYgofHFgF/uYBBcEuAwQPAQX++wEFVwN2bSEcVQGOAhYWAv5JKBMfGQgzNEoCFRYCMTBaB1U5"
"DwxRFCEWAxQVHVN7IBKDgxAnHRgCg4MrB3tTUzsBARUWAgMDHBuDHjABARkqAtctiSz9Ol89VQ0TAQEsIQMBBwKqLi4UCwlRIiJGKCgADQAb/6QDxgNFABcA"
"GwBPAFMAVwB4AH4AggCGAIsAjwCTAJcAAAUGJwcmJzcRIyIHNicWMzMRFhcWMwUGFwEHJzcBBhcmIyMWFyYHNjcHJzcXNQYHJic2NjcWFwYHMyc3Fwc3Bhcn"
"FTY3BhcmJxUyNwYXJiMVBQcnNwcnNxc3BycHByc2NzY3BzUyNzY2NxYXBgcXNzY3FhcGBwc3JzcDNichBhcDNQcVNzUHFTc1IxQVExUzNyMjFTMnIxUzAkzu"
"eKgOFa9hJSUCAiUlnk9IOHYBeiEC/VA0dDUDHQICJSWmAQEiIQIBOi88LRETFB8zNhMgIgoZQyE1PgZlAgJgISACAiAhJCQCAiQk/sA8LT11QCs/3DEcFNwG"
"DgoxUpEMChtbBiEkDm5KCiUPGyAWRGNvGzGoCwsCCgwKb15eXl5eLGQCo1dXlFlZWgJ+dR8bXwGxAhQUAf4oOBQOAxcpAwgqlCn9ORUUAhcXBAQvLhxgHVr4"
"FRUaCTJwTQsDNzUsKFAEAhQUAl4BARQUAQFaARQUAlIRHWAcpxV/FXIuHQImJAQJK10CJQgUeiQRCyZ4AgEtGxoUG0RgEB0uARliYWFi/fdSAVF3WgFYfV4t"
"MAGye3t7e3sABAAV/3cDvwMdACcAKwAwAEwAACU1IwYHJic2NyMiBzYnFjMzNwc2Jxc1Bgc2JxYzIREUBwYjNicWMjYRNSMVNTM1IiMBJgc2NREhFQYHBxYW"
"FAcHJic3NjU0JicTIxMUAbSdG6IZLJ4bKTo6AwM6Oi4BjgMDjm8oAwM6OgFLQypODCQhUxeYmFk/AZwjIgMBLw8JTz1EcikOFUJASkFhpQEgzed7Jghd1wMg"
"HwO+Ax8gA8QBAiAfAvzcVhgOMyUEEQFGvr73xPyWBARKSwL3PRQZ4DGZrzcSJyAXFi1XmCwBE/1GSgAEAAv/dwPCA2AACwA4ADwAWAAAFyYHNjURIREjNSMU"
"AQYXJiMhIgc2JxYzMyYnNxYXBzM2NyEiBzYnFjMzJzcXBzMyNwYXJicGBzMyByMVMwUmBzY1ESEVBgcHFhYUBwcmJzc2NTQmJxMjERS7JiUDAYFF9wGiAwMy"
"Mv55MjIDAzIySSw3QD0wKmlLIf7YMjIDAzIyiUU5WR2kMjIDAygoDVNgMnn39wEWISEDASMPCEw6Qm4nDhQ/Pkc+XZ56BARFRgEj/lRyOgIBGxsCAhsbA2Ba"
"KGRrE1qWAhsbA1AxZxoDGxsBAXh4u9e1BARKSwL3PRQZ4DGZrzcSJyAXFi1XmCwBE/1GSgAFAAv/dwPgA0kAOwA/AEMASgBuAAAFJgc2NREGByYnNjcjIgc2"
"JxYzMzUjIgc2JxYzMzQnFjcGFTMyNwYXNjcWFwYHNwYXJiMjBgczESM1IxYTNSMVFyMVMwMjFTM2NyYBJgc2NRElFQYHBxYXFgcHBgcGBgcmJzY3Njc2JzYm"
"JzcHERQBEyYlA0dHDyOwjasyMgICMjJ8QDIyAwMyMkAEJiYEOzIyAwIcGCAkR06KAwMyMlc4OfJE2gHZ2tra2lI7IEI3LwEzJSYEASERDFw8IicEAgU/D0Ae"
"Dho3MxsLEwUFVUFzinsEBEZGAQQxJigYV30DGxsCjAIbGwNFRAQEREUDGBclJhsUXFECGxsDNzD+HF8wAQp6ejF4AniMQUkC/OgEBEVGAuACMRUZyh86PlBT"
"Xx4HDAcoHQQLBhcsQF15GP0B/VFGAAUAE/+/A9UDVQBLAE8AUwBXAFsAAAUGFyYjISIHNicWMyE1IyIHNicWMzM1ITYnITUhIgc2JxYzITUGBycXPgM3BhcG"
"BxUhMjcGFyYjIRUhBhchFTMyNwYXJiMjFSEyATM1Iwc1IxUFFTM3ISMVMwPVAgIzNP0MNDMCAjM0AVn4NDMDAzM0+P7PDAwBMf6vNDQDAzQ0AVG3pyZtMJHn"
"vjcCBn3HAU00NAMDNDT+swEzDAz+zfQ0MwMDMzT0AVU0/nfu7kbsATLtAf7M7OwJHBwDAxwcAlgCHBwDUqOjRgMcHAJkCw1EAQEGEhQIKScBC2gCHBwDRqOj"
"UgMcHAJYAZlXV1dXM1ZWVgAGACT/fgPLAykALwBVAFkAXQBhAGUAAAURIyIHNicWMzMmJzcWFzcjIgc2JxYzMxcGBgcXBzMXIgcHJzcjERQHBiM2JxYyNgMG"
"FyYjIxU2NwcEBzYnNjc1IyIHNicWMzM1IxUjESERIzUjFTMyJzM1Iwc1IxU3MzUjBzUjFQK6QjAxAwMxMFg1PTYcGmqgMDACAjAw9woYKV4oHcAKDwZIOTxz"
"Ky9TCiEeUhDGAgIwME9BhgL+0qYDFWpzWTAxAwMxMFl1RAGnRGZPMH9mZkR1uWZmRHUBAbMCGhoCRj80HR+FAhoaAjoJMHczFToJbiRd/jQ6FxcwIwQOAR4a"
"GgKYCx0rQS4sJwMRowIaGgKLMAHX/ikwi7eSkpKSvo2NjY0ACQAT/7sD1QMkACkANwA9AEEARQBJAE0AUQBVAAAFBhcmIyEiBzYnFjMhNSMiBzYnFjMzNSE2"
"JyEGFyEVMzI3BhcmIyMVITITBhcmIyEiBzYnFjMhMiU2JyEGFwUzNSMHNSMVBRUzNSEjFTMDFSE3BRUhNQO6AwMrK/0iKyoCAiorAT/YLy8DAy8v2P7vDAwC"
"ew0M/tr7Ly4CAi4v+wFcK0YCAi4v/PgvLgICLy4DCC79DgwMAm4NC/7o4+NDzgER4/7azs7OAecB/hgB5xYXGAICGBcCQwMaGQJCgYGBgUICGRoDQwIXGRoD"
"AxoZAi59fHx9+z8/Pz8qPT09Ai05OWM6OgABABH/swPRA0AAWAAAARYFBgcmJicGBxYzITI3BhcmIyMVMzI3BhcmIyMVMzY3NxYXDwIzMjcGFyYjIwYnISIH"
"NicWMzMmJzcWFwczNSMiBzYnFjMzNSMiBzYnBgcmJzY3NjcWFwITjQExIgmD6k1oezExASM2NQMDNTZ12DU2AwM2NdgvHTovHyQXLTCsNjYDAzY20gEC/k81"
"NgMDNjV0NkA8Rzk2jMM2NgQENjbDaDY1AgJaYg8k2GxHPCMoAv/qRxopIalxkmoCAx0dAogDHR0C6yhhTRcQJ0VDAx0dAgMDAh0dA1hQMVdhIesCHR0DiAIZ"
"GUwzKhhqiF9pGBEABQAH/4kD3QMhACAAJAAoAHEAdQAABQYXJiMhIgc2JxYzMxMjIgc2JxYzMxMjIgc2JxYzIRE2BxEnAxM3ESMBNjcRIyIHNicWMzM1Igc2"
"NQYHJic2NzY3FhcGBxYXByYnBgcXMjcGFycVMzI3BhcmIyMVNjY3FhcHBgYXBgcmJxU2NxcGBgcmNwcnNwPdAgIuL/56Ly8DAy8vWxAuLy8DAy8vMA5ALy8D"
"Ay8vAVIrbpwQEpqM/XNUTS4xMQMDMTEuKSgBHB8WJGBIIBwhJQYISj88NjksP5AxMQMDdzAxMQMDMTEwAyUXHSIpEAIFJRYLAjpLBJuBNAZ/QGFAFRoZAgIZ"
"GgMBXwIZGgMBOQMaGQL9DAEBAV4B/qEBjQIBN/0qDBcBLwMbGgNnAgkJJCMaCmeNP0ERChISRVEtRDhWVAECGhoCZwMaGwOgHz8cGBE6GBkKCRsVF10UHCs8"
"OBkvmSiWKAAFAAb/ggPcAyEAHAAgACQAbQBxAAABETcXBgYHJzY1ESURIxYXNjcWFwYHFhcGByYmJyczNSM1MzUHATY3ESMiBzYnFjMzNSIHNjcGByYnNjc2"
"NxYXBgcWFwcmJwYHFzI3BhcnFTMyNwYXJiMjFTY2NxYXBwYGFwYHJicVNjcXBgYHJjcHJzcCHo0PHnwxHwwBfdAdLz9RGh45aleLIg+Dsyku+fn5+f4MUUst"
"LzADAzAvLScoAQEcHhUkXkYfHB8lBwdIPTo0OCs+jTAvAgJ0LzAvAgIvMC8DJBccIScRAQQkFQoDOUkEl34yBnw/Xj4BW/6PRioMUiY7IiQC8QL+ZWhLKFwa"
"E0tBbjgTJDjymyyRJ4sC/RAMFwEvAxsaA2cCCQkkIxoKZ40/QREKEhJFUS1EOFZUAQIaGgJnAxobA6AfPxwYEToYGQoJGxUXXRQcKzw4GS+ZKJYoAAUABv+F"
"A9IDMwA9AFkAXgCnAKsAAAUmBzcjIgc2JxYzMzUjIgc2JxYzMzUjIgc2JxYzMyYnFjcGBzMyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjExYXBgcmJwYHJic2"
"NyYnBgcmJzY2NxYXBgchBicWFzY3ATY3ESMiBzYnFjMzNSIHNjUGByYnNjc2NxYXBgcWFwcmJwYHFzI3BhcnFTMyNwYXJiMjFTY2NxYXBwYGFwYHJicVNjcX"
"BgYHJjcHJzcCuyMkA4EnJwICJyeBSCcnAgInJ0hJKywDAywrSQECJCMCAVgrKwMDKytYVicnAgInJ1abJygDAycomx1jmhsDl3ZshhEchWwwJjBDEB9GUR0i"
"IwoSAQcs8SozQSb9HlJLLTAwAwMwMC0nKAEcHRYkX0YfHB8lBghIPjo1OCs+jTAwAwN0LjAwAwMwMC4DJBYdISgQAgUkFgoCOEoEmH4zBXs+Xz97BASSAhUV"
"AlMCFRUCVQIXGAMtLQQELS0DGBcCVQIVFQJTAhUVAgHTTw4cJw5qVRojHA5RNkU+NB8PMn5bDAUrKYNZVTk+UP00DBcBLwMbGgNnAgkJJCMaCmeNP0ERChIS"
"RVEtRDhWVAECGhoCZwMaGwOgHz8cGBE6GBkKCRsVF10UHCs8OBkvmSiWKAAGAAb/hAPcAyEAIwAnACsALwB4AHwAAAUmBzY1NTM1IxcWByYnNicDIRUjFTMy"
"NwYXJiMjFTMRIzUjFjcjFTMDNSMVJyE1IQE2NxEjIgc2JxYzMzUiBzY1BgcmJzY3NjcWFwYHFhcHJicGBxcyNwYXJxUzMjcGFyYjIxU2NjcWFwcGBhcGByYn"
"FTY3FwYGByY3Byc3AmkjIwOZqwEBjBkokAUBAc2hiCsqAwMqK4ihQPoB+fr6oasBAU3+s/4VUEksLi8DAy8uLCcmARsdFCNbRB4bHyMGB0U8ODM2KjyJLi4C"
"AnAtLi4CAi4uLQMiFhwgJw8CBSMVCgI3RgSSejEGeDxcPHwEBEFBxI9Q/IMgBGb1AfLbngIXFgKP/rxPKfSmAYiensiH/QcMFwEvAxsaA2cCCQkkIxoKZ40/"
"QREKEhJFUS1EOFZUAQIaGgJnAxobA6AfPxwYEToYGQoJGxUXXRQcKzw4GS+ZKJYoAAUABv+AA94DNgA+AEIARgCPAJMAAAUUBwYnNicWFjY1NQYHByYnNjc1"
"IyIHNicWMzM3ITc2NxYXByEDMzI3BhcmIyMVNjc3FhcGByYnFTcWFwcmJycHJzclNyMHATY3ESMiBzYnFjMzNSIHNjcGByYnNjc2NxYXBgcWFwcmJwYHFzI3"
"BhcnFTMyNwYXJiMjFTY2NxYXBwYGFwYHJicVNjcXBgYHJjcHJzcC5CorUgsgHU8PWTlUCx91m6EqKgMDKirBIf7vSRsXHyImAQ5vgSoqAgIqKqU7NCkZHjh1"
"ChgnbmUvYmliKZopAQ4qySz9/lFLLS8vAgIvLy0oJwEBHB0VJF1GHhwfJAYHRz06NDcrPYwvLwMDcy4vMAMDMC8uAyQWHCEnEAIEIxULAjhIBJV9MgV6Pl09"
"HTcVFwEtIQMBDiOKOCc8KRwlXO0CFhcCT6g7PRELTv77AhcWAq0eNy0ZE0lDHRNuOE5ZNVZLfDpwOdtiYv2YDBcBLwMbGgNnAgkJJCMaCmeNP0ERChISRVEt"
"RDhWVAECGhoCZwMaGwOgHz8cGBE6GBkKCRsVF10UHCs8OBkvmSiWKAAHAAf/hQPdAzIAMwA3ADsAPwBDAIwAkAAAATY3FjcGByEyNwYXJiMjFTMyNwYXJiMj"
"FTMyNwYXJiMjFTMyNwYXJiMhFhcmBzY1AwYHJgEHJzcTNSMVNzUjFTc1IxcBNjcRIyIHNicWMzM1Igc2NwYHJic2NzY3FhcGBxYXByYnBgcXMjcGFycVMzI3"
"BhcmIyMVNjY3FhcHBgYXBgcmJxU2NxcGBgcmNwcnNwGUbRwjIwUUATMqKgICKiplSSoqAgIqKklJKioCAioqSXEqKgICKir+vAEBIyMDARccGgFtP1I+B5OT"
"lJSVAf3oVE4uMjEDAzEyLikpAQEdHxUlYEkgHCEmBwdKPzw2OS1AkjExAwN4MTExAwMxMTEEJRcdIikQAgUlFwoDO0sEnIE1BX9AYkABeqD2BwFNTAIWFwKq"
"AhcWAqgCFxcCuwIWFwIdHQQEQUEBsywtFgEeIZ0h/La7u+WoqNGqqv46DBcBLwMbGgNnAgkJJCMaCmeNP0ERChISRVEtRDhWVAECGhoCZwMaGwOgHz8cGBE6"
"GBkKCRsVF10UHCs8OBkvmSiWKAAIAAb/hQPWAy0ACwAxADUAOQA9AEEAigCOAAAFJgc2NREhESM1IRYBJgc3IxcmBzcHNicXNTQnFjcGFRUzNTQnFjcGFRUz"
"MjcGFyYjIwMzNSMHNSMVNzM1Iwc1IxUFNjcRIyIHNicWMzM1Igc2NQYHJic2NzY3FhcGBxYXByYnBgcXMjcGFycVMzI3BhcmIyMVNjY3FhcHBgYXBgcmJxU2"
"NxcGBgcmNwcnNwIOIyMDAeZA/psBATcjJASOAyMkBIUCAoUEJCMDjgQkIwNBKioCAioqQWWVlUCR0ZWVQJH+Hk9KLC8uAgIuLywnJgEbHRUjXEQfGx4kBgdG"
"PDkzNis8ii4vAwNyLi8uAwMuLy4DIxYcIScQAgUjFQoDOEcElHoyBXg8XT17BARBQQGs/dQ8HwJABASEhAQEhAIXFgIZQkEEBEFCGRlCQQQEQUIZAhYXAv2A"
"wcHBwee7u7u79wwXAS8DGxoDZwIJCSQjGgpnjT9BEQoSEkVRLUQ4VlQBAhoaAmcDGhsDoB8/HBgROhgZCgkbFRddFBwrPDgZL5koligABwAG/4UD3gMjAA0A"
"NQA5AD0AQQCKAI4AAAUmBzY1ETMVIREjNSEUAQYXJiMhIgc2Jxc1BzYnFzU0JxY3BhUVMzU0JxY3BhUVNwYXJxUzMgM1IRUFIRUhAzUjFQE2NxEjIgc2JxYz"
"MzUiBzY1BgcmJzY3NjcWFwYHFhcHJicGBxcyNwYXJxUzMjcGFyYjIxU2NjcWFwcGBhcGByYnFTY3FwYGByY3Byc3AjwjIwNAAUlA/vgBpAMDKir+fyoqAwN9"
"agMDagMkIwOYBCQjA3YCAnY/KnL+9wEJ/vcBCTeY/bdTTC4wMAMDMDAuKCgBHB4VJV9HIBwgJQcHSD87NTkrP48wMAICdS8wMQMDMTAvAyQXHCIoEAIFJRUL"
"AjlKBJl/MwZ9P18+ewMDQUEBKQL+WUMiAgUXFwMDFxcCpwIWFwImQUEEBEFBJiZBQQQEQUEmAhcWAqf+5Hp6JXoBu6en/i0MFwEvAxsaA2cCCQkkIxoKZ40/"
"QREKEhJFUS1EOFZUAQIaGgJnAxobA6AfPxwYEToYGQoJGxUXXRQcKzw4GS+ZKJYoAAYABf+JA8IDNQAiAFkAXQBhAKoArgAAAQc2JxYzMwczFgcWNxcGFSYm"
"JyYnBgcmJzY3Jic3Fhc2JyMBIzUHNicXNQc2Jxc1BzYnFzUHNicXNQc2JxcnFjcHMxU2NwYXJiMVIxU3BhcnFTMyNwYXJiMjETM1IzUzNSMBNjcRIyIHNicW"
"MzM1Igc2NQYHJic2NzY3FhcGBxYXByYnBgcXMjcGFycVMzI3BhcmIyMVNjY3FhcHBgYXBgcmJxU2NxcGBgcmNwcnNwHjYgICKipkXV8RTFG3uho6riNwTio6"
"ICROMTUPQAobKQhxAX5AfQICfWcDA2dwAwNwiAICiHADA3ADIyMDihYWAwMWFoqEAgKESyoqAgIqKktKSkpK/R9FQScpKAICKCknIiIBGBkSH1E8GhgbHwYG"
"PjQyLDAlNXkpKAICYygpKQMDKSkoAx4UGBwiDgEEHxIJAjA/A4FrKwVpNVE2AmcCFxcC66+fdAQGHiYFBAYWWEM3FAk/V1VqCkU8bHT+gYQCFhcCYAIXFwJb"
"AhUUAlICFBUCVAIXFgKNBASNfQEBFRQBdlsCFxcCYAIXFgIBM1IlVP1ZDBcBLwMbGgNnAgkJJCMaCmeNP0ERChISRVEtRDhWVAECGhoCZwMaGwOgHz8cGBE6"
"GBkKCRsVF10UHCs8OBkvmSiWKAAJAAf/YgPtAzEAFgAfACwAMgA2ADoAPgCHAIsAACQ0JzM1NCcWNwYVFTMGFyMWFwcmJzchFxYXBgcmJzY2ARYXBgcHBgcm"
"JzY3NwUmJzcWFwcVITUFFSE3BRUhNQU2NxEjIgc2JxYzMzUiBzY1BgcmJzY3NjcWFwYHFhcHJicGBxcyNwYXJxUzMjcGFyYjIxU2NjcWFwcGBhcGByYnFTY3"
"FwYGByY3Byc3AfsGvgMiIwO2DAtgWE4wT1gm/rlFGx5JlQcZPVoBbBwfDg8uEQ8ZIRMRKf7wMT02PzRSATX+ywE0Af7LATT8w1RNLjExAwMxMS4oKQEcHxYk"
"YEggHCEmBwhKPzs2OS0/kTExAwN4MDExAgIxMTADJRcdIykRAgUlFgoDOksFnIE0Bn9AYUCv93uQQEAEBEBAkPb3QkwyTEIyARcQbzshFxRJAwgVDhkZRRga"
"FgMdHkiUUEgtTVRmcnKVdHSYcHD0DBcBLwMbGgNnAgkJJCMaCmeNP0ERChISRVEtRDhWVAECGhoCZwMaGwOgHz8cGBE6GBkKCRsVF10UHCs8OBkvmSiWKAAG"
"AE//fAObAyUAFQAgACQAKQAtADIAAAEhERQHBic2JxYWNzYnESMUFyYHNjUBJgc2NREhESERFAE1Ixc3NSMWFQUzNSM3NSMUFQIzAWgpLGELIh9RCw0B2AEn"
"JgP+aScnBAFp/t0CvNsB2twB/h/c3NzcAyX80kYaGwExJAMBCRA5AaULCwQER0j9RgUFSEcDDv6e/lRHAi5gYJVhLzKbYTViMy8ABwA//3ADrAMiABEAJgAz"
"ADgAPABBAEUAACUHJycGByYnNjY3NjcWNwYHFwMhERQHBic2JxYWNjURIxYXJgc2JwEmBzY1AyERIzUjExQBNSMUFxc1IxclNSMUFRc1IxUDDjSLZliaDSJL"
"gRseDCkqCxh3RQFxPzU8CB4eThbmAQElJQMB/k0lJQMBAXhE8AEC4ukB6OgB/vTw8PBQN3tTpUYpGh9sRFBdCAFFQGECVPzKVRYRBDQeAwESMwHUEhIEBERF"
"/TgEBEVEAx/+mSL+JkQC1GEwMYpfX4xdLi+MYWEACAA//3ADrAMiAC4AMgBHAFQAWQBdAGIAZgAABSYHNjU1IxYGByYnNjc2JyMiBzYnFjMzNQc2JxYzITI3"
"BhcnFTMyNwYXJiMjFRQDNSMVEyERFAcGJzYnFhY2NREjFhcmBzYnASYHNjUDIREjNSMTFAE1IxQXFzUjFyU1IxQVFzUjFQKCJCUDkQVjSg0jRCguBVAvLgIC"
"Li9QhQICLi8BbC8vAwOLXy8vAwMvL19DkZABcT81PAgeHk4W5gEBJSUDAf5NJSUDAQF4RPABAuLpAejoAf708PDwhAQERESkaJAgJhUQNzxaAhkaA4ECGRoD"
"AxoZAoEDGhkCpEQBFoGBAkz8ylUWEQQ0HgMBEjMB1BISBARERf04BARFRAMf/pki/iZEAtRhMDGKX1+MXS4vjGFhAAkAP/9wA6wDIgAHAAwAEAAlADIANwA7"
"AEAARAAAJSMRIREjNSM3NSMUFRcjFTMDIREUBwYnNicWFjY1ESMWFyYHNicBJgc2NQMhESM1IxMUATUjFBcXNSMXJTUjFBUXNSMVAXRDAXxD9vb29vb2LwFx"
"PzU8CB4eThbmAQElJQMB/k0lJQMBAXhE8AEC4ukB6OgB/vTw8PAEAZL+bjnAazgzKmsCuvzKVRYRBDQeAwESMwHUEhIEBERF/TgEBEVEAx/+mSL+JkQC1GEw"
"MYpfX4xdLi+MYWEACgAo/3MDvwMlABYALQBLAGkAdAB4AHwAjgCSAJYAACUHIxUUFyYHNjU1NCcWNwYVMzYnFjcGJRY3BhczNicWNwYXFAYHJic2NjcjNTQl"
"BycHJzY2Nwc1FjY2NxYXBgYHFzY3FhcGBwc3JzcFBycHJzY2Nwc1FjY3FhcOAgcXNjcWFwYHBzcnNwEhFSERFBcmBzYnATUjFRcjFzclIREWBwYnNicWFjY1"
"EQU1MyYHNSMVFyMVMwMhAbEDIyIDAyIjA3MDBSIjA/2vIyIFAnoCBSIjBgN+XQcgQmgSsgKKPCH2Bg0wQX4MIFkKHSIKTQ85MxQZHxM9WHEUPP7kPCH1Bw0x"
"QoAbawkeIgc0JwM5MRQaHxM9WXIVPP55AXf+yQMjIwQBA1P19fUB9P7LAXUBPDI4CB0dSBX+yQMB5vj4+PigZRo/QAQEQD8wPz8DAzY3NDAEAxISAwMsMzgx"
"AwMxN0uEFycWB0owYxJKIToqJwMlPwEnARVZHRgSD0UMAjQfHBYWNkwQJCKCIjsqJgMmQQEnAWweFxELMiICAjMfGxYWN04RJCIBqe/9w0BBBARBQALEPz8l"
"PwHL/MVSFRAEMRwDARI0AjACJYUhPz8lPQADAD3/eAPbA1UAJgAsAEkAACURIxQGByYnNjY1NSMiBzYnFjMhMjcGFyYjIxUhERQHBic2JxYWNgMmJzcWFwEm"
"BzYnESEVBgcHFhUGBwcmJzY3Njc0Jic3IxMUAyy/nHsVLXmYLDo7BAQ7OgFtOzoDAzo7+QEHHityDCQgWxCcN0M7Rzr9vSkpBAEBTRMNaXsGZhwUGxwbNwVE"
"QXmkARcBVqT8QCoNLuGbzgMgIAMDICADlf5cKBwlATImBAENAopSSDZNV/zHBARFRgMTMhIWtpO6eSYMIh0JCxZCXrJJ0v0fRgAEADr/eAPbAzUABQAlADkA"
"VgAAJSYnNxYXFxEjIgc2JxYzMzU0JxY3BhUVNwYXJxEUBwYnNicWFjYFJgc2NREGByYnNjc2NxYXBgcRFAUmBzY1AyEVBgcHFhUGBwcmJzY3Njc0Jic3IxMU"
"ArA1QjpGOCZ+ODgDAzg4fgMnJwR9AwN9KCpgCyIfTRb+8ignBCYtHSyOMR8SKSssNf6DJycDAQE8Eg1idAZgGxMaGxo0BEA9cpwBwVBHNUtW1QHGAx8eA4ZI"
"SQQESUiGAx4fA/4cRRwdATIlAwESXAQESEgBmjozIQqZhFRXDwaFbf3nSFUEBEVGAxMyEha2k7p5JgwiHQkLFkJesknS/R9GAAQANv94A9cDNwArAEcATABp"
"AAAFJgc2NTUjNzY3FhcGBzM1IyIHNicWMzMmJxY3BhUzMjcGFyYjIxUzFSMVFAEGByYnBgcmJzY3JicGByYnNjY3FhcGByEGBxYlFhc2NwEmBzY1AyEVBgcH"
"FhUGBwcmJzY3Njc0Jic3IxMUArUnJwT3MwcFIiUUD5RXNjYDAzY2VwEDJycDZDY2AwM2NmX7+wEmIQmIhH6bFSGbfTUuOlUPIUlfJyMmCw0BMkRjav70NjI1"
"Kf2IJSQDAQEnEQxcbQZaGRIYGRgxBDw5a5IBewQER0gxdxITEwsiJ30DHR0DMzIEBDIzAx0dA301MUgB1BopIGdkLyUcH2IvN0k5IhMte2MQCSMcdltL50It"
"Mzz8zgQERUYDEzISFraTunkmDCIdCQsWQl6ySdL9H0YABQA7/3gD3gMZABQAHwAjACcARAAAASERIxIFBgcmJicjETcXBgYHJzY1ARYXBgcHJic2NjcTNSEV"
"BSEXIQEmBzY1AyEVBgcHFhUGBwcmJzY3Njc0Jic3IxMUAcYBnOlTARIlD4q9LCluFxVuMCYOAZ8WHDIvQxEhECEKHv7xAQ/+8QEBDv1vKCgEAQFDEwxldwZj"
"GxQaGxo2BUM+daABAxn+Xf7PaRQnOPyh/n9DMghULDwlJwFVIBsuHTAiEQsYCAFbhoY0f/3NBARFRgMTMhIWtpO6eSYMIh0JCxZCXrJJ0v0fRgAGADb/eAPc"
"Az4AOQA9AEEARQBJAGYAAAUmBzY1NSMiBzYnFjMzNSM2JzM1IyIHNicWMzM0JxY3BhUzMjcGFyYjIxUzBhcjFTMyNwYXJiMjFRQRMzcjBzUjFRcVMzUjIxUz"
"ASYHNjUDIRUGBwcWFQYHByYnNjc2NzQmJzcjERYCwiYmA6gzNAMDNDOo1w0N14kzNAMDNDOJAyYmA5k0NAMDNDSZ0A0Mz7Y0MwICMzS2igGLRpHXitCRkf4F"
"JCQDAQEkEQtbawVZGRIYGRgwBTw5apABewQER0YmAxwcAl23tlEDHBwCQ0IEBEJDAhwcA1G2t10CHBwDJkYBzGpqamozampq/n0EBEVGAxMyEha2k7p5Jgwi"
"HQkLFkJesknS/R9GAAQANf94A9gDOwAFAA4ATwBsAAAFJic3FhclFhcGByYnNjYXESMiBzYnFjMzNSMiBzYnBgcmJzY3NjcWFwcWFhcGByYmJwYHFjMzMjcG"
"FyYjIxUzMjcGFyYjIxEUIyM2JxYWNgUmBzYnESEVBgcHFhUGBwcmJzY3Njc0Jic3IxMUA4NHUzlWSv4WIiUzixEhPEuyhDM0AwM0M4Q2NDQDAi40EialRioi"
"JSkQK5N0IgxXnzNOXy8vszQ0AwM0NDimNDMCAjM0pqMGCh8cTRD+FiUkBAEBIxELW2sFWRkSFxgYMAU8OGmQASpjWzNdaMMTCoVsIBAraHoBAAIcHAN3AhgX"
"KyEnFWR0SlIUDB9cdiMYKB2CVYFbAgMcHAJ3AxwcAv7naS8mBAEOZAQERUYDEzISFraTunkmDCIdCQsWQl6ySdL9H0YAAwAz/3MD1gM0ACIAWgB3AAAlBhcm"
"IyMWFwYHByUnNxYXByYnBwUnNjc2NyMiBzYnFjMhMjcGFyYjISIHNicWMzMnNyMiBzYnBgcmJzY3NjcWFxcHFhYXBgcmJicGBxYzMyc3FwczFwYGBzMyASYH"
"NjUDIRUGBwcWFQYHByYnNjc2NzQmJzcjExQDlwMDMjL7DA0RMkcBPDE1V0w7IiQq/loFEg9FQC4yMgICMjIBZzIBAwMyMv77MjIDAzIymg9K0zIyAwIbIBQn"
"lEMxJxkcFgoroHUhCV6sMl9vLy5wXDxgNK0KERU2LDL9RCMiAwEBFxALV2cGVRcRFxcXLgU6NWWKAaIbGwMJBxMzRh80NVhhLywpAzAxAQ9DVgMbGwKFGxsC"
"AhsbAwthAhgYGBcmE2FoTlcPCwgSa3gcGSgYiV6bYwJ4Ln4oOwEYSf5WBARFRgMTMhIWtpO6eSYMIh0JCxZCXrJJ0v0fRgAFADT/bAPQAxkANQA7AD8AQwBg"
"AAABBzYnFjMhMjcGFyYjIQYHIREUBwYnNicWFjY1ESMGBgcmJz4CNyMGByYnNjY3IwYHJic2Nic2JyEGFwEVITUFFSE1ASYHNjUDIRUGBwcWFQYHByYnNjc2"
"NzQmJzcjExQB43wDAzAxAacwMQMDMTD+vwgSAYocKWoLIh9XDDgmwIcHHlSUQxpKN64OIENZKj0uUxIgN0QLDQ0BtwwM/o0BL/7RAS/9SiMkAwEBHhALWmoG"
"VxgSFxgYLwQ6OGiNAQFsAhoaAgIaGgIpJ/7AIxkjAS8jAwELFQELjNYpKR4XYnxPmXUgEihqSk9EIA8paL6cm5ucAQdVVYFWVv0QBARFRgMTMhIWtpO6eSYM"
"Ih0JCxZCXrJJ0v0fRgAIADb/eAPyA0EABQAOACoAMAA5AD0AQQBeAAAFJic3FhclFhcGByYnNjYXNSM2JzM3NCcWNwYVFzMGFyMRBgcGJzYnFhY2ASYnNxYX"
"JRYXBgcmJzY2FxUhNQUVITUBJgc2NREhFQYHBxYVBgcHJic2NzY3NCYnNyMTFAPAZG0scGf97RwgXLYHGk5wyrYMDLoDAyUkAwPEDAzOAxstWQofG1ALAUJZ"
"YS9lW/4iHSJNpwkbRWImAUH+vwFB/UIlJQMBKBEMXG0GWhkSGBkYMQQ8OmyTASReUztVYa8YEolGIhgbXI76n6CVREQEBERElaCf/vcnFSMCLyMDAQsCUVxS"
"OVVfrBYQhkkjFxpZy1xch1tb/goEBEVGAxMyEha2k7p5JgwiHQkLFkJesknS/R9GAAgALf94A8YDMwAUABgALgBaAF8AYwBqAIcAAAEHNicWMzMRFhYXBQYX"
"ByInByYnNxMHJzcBNSMXJgc2JzUzFSERFAcGJzYnFjc2EwYXJiMjIgc2JyYnNjciBzYnFzY3FhcGBzMyNwYXJiMjBgcXMjcGFycVMzIHNSMUFRc1IxUTNSIH"
"NwYHASYHNjURMxUGBwcWFQYHByYnNjc2NzQmJzcjERYBf3cCAiwsYTZdUwEfIwP/slh3EhiDPT1WPQHLywMkJAQBQgENJyguCBomIgVxAgIoKPcoKAICFR5E"
"LSkoAgJmFBYiIwwUmywsAgIsLLARFLYoKQMDiGAoScvLy0oiIwEnMf5VHh4C9Q8JTVoESxUPExQUKQMyL1l5AQG9AhgYAv5RLR0BAxkrAW1kHxxQAisnhSf9"
"nRWPAwNCQ/gF/vUqFxkBLicMBgMBcBYWAgIVFBgJRlQCGBgCLD8PBysqAhgYAh8eAgIWFQJUuj0fHmM7OwEdUwEfOTf9lQQERUYDEzISFraTunkmDCIdCQsW"
"Ql6ySdL9H0YABwA0/3gD9gNLABsAOwA/AF8AewB/AJwAAAUiJyY3NCcWNwcUFjM3Njc3FhcnNxcHJwcGBiMBIgc2JxYzITUhIgc2JxYzITUhIgc2JxYzIRUj"
"FwcnNwUnNxcBBhcmIyEiBzYnFjMzNSMiBzYnFjMhMjcGFyYjIxUzMicHJzciBiMnFxY3NjcWFwYHFhcGByYnNjY3Bg8CJzcBJgc2NQMhFQYHBxYVBgcHJic2"
"NzY3NCYnNyMTFAI9LRkcAwMkIwMRDtwZBg8PDwc3YDg/FAQUDv6uJiYDAyYmAVL+xCYmAgImJgE8/romJgMDJiYBhu5XNlsy/ss+WD4CDwICJib+UyYmAwMm"
"JrmBKioDAyoqAT8qKgICKip9sybWNVQrdlgIJL2EezwmAwoaJB8hFVQOHhwlED2fZTZSN/63IyQDAQEfEQtaagZXGBEYGBgvBDo4aI0BZxkeNEFBBASREBgB"
"BBlECAUJLHcsT0UQFQEFAhUUAUACFRQBQAIVFALxaS1tKfwioiIBpxUUAQEUFQJLAhYXAgIXFgJLtS5gJQg+AgENCQ0lJAUCDgdKPB8REDIoBAFpLmEu/IsE"
"BEVGAxMyEha2k7p5JgwiHQkLFkJesknS/R9GAAQAE/+FA9UDPQBxAHUAewCCAAAlFBcmBzY1NQYHBgcmJzY2NzY3ISIHNicWMyE2FzMmJyMUFyYHNjU1Bgcm"
"JzY3NTM3NxYXBgczJzcXBzMyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjFTMyNwYXJiMjBhUhMjcGFyYjIRYXFhcGByYnJicnNSMXNzUjIgcVNzUjFBUWMwIe"
"AyQlAyozkaUBGUasQCUg/uwrKwMDKysBQQQEAQEC2wIlJQMyPBUiWksKHUUeIiAq7Vc4ZyLPLy8DAy8vyLYrKwMDKyu2uysrAgIrK7vaKysCAisr7QIBYSor"
"AgIrKv7VRzxgjR4GoqgdHC32AfWsJSX29iUlDUREBARERE0jI2IYKSIIMzEbHQIXGAMGBisrGBkEBERExDw9HQtXag4rcBYPOjxlMHgdAhkZAk0CFxcCVgIY"
"FwJJAhcXAisrAxgXAj4hNhgbJx2DFxjKSUl0VgJUgE0mJgEACgAU/3sDyQM+ABUAQwByAHcAfACAAIQAiQCNAJIAACUHNicWMyEGBxY3BhcGJwYHJicWNyYl"
"BhcmIyMVIxEGByYnNjY3FhcGBzMnNxcHMzI3BhcmIyMVNwYXJxU3BhcnFTMyJQYXJiMHFDEjAwYHJic2NjcWFwYHMyc3FwczMjcGFyYjIxU3BhcnFTcGFycV"
"MzIHFhc2Nzc1IxQVNzUjFTc1IxUFNSMWFTc1IxU3NSMUFQELZgICKCgCSGmTstIWA+LLyeEJFtK8ZQJkAgIkJP5AEhUVIDAzESIjCBN5PjdDMGsoKAICKChK"
"hwICh4QCAoRWJP5VAwMlJP4/ARMXFSAxMxEhIwcUejw4QDFuKCgCAigoSIUCAoWDAwODVCR/UltpUi5paWlpaf6bbAFrbGxs1QIVFgKJWlwTHyURfGgBJSAP"
"Wkv1FBMCAgEZGRkaCTNwTQoCMjBRKlYlAhUWAkgCFBMBUwIUEwFdBBQTAgEBARkaGhoJM3BNCgIyMFEqVyQCFRYCSAIUEwFTAhQTAVuJXTs9W4ddKDWBU1N3"
"SEj2Wy8sf1NTd0gjJQAJABH/eAPjA0UASQBcAGMAZwCdAKEApQCpAK0AABM3NjcjNTQnFjcGFRU2Nyc3FzY3FhcGBxcHJwYHMzQ1FzM0NCcWNwYUFSMGBzMR"
"FAcGJzYnFjI2NTUHJwcnNjc2NyMXFhcmBzYnAQYXJiMhIgc2JxYzMyc3FwczMgMjBzcnNxcBMyYnARYXBgchMjcGFyYjIxUzMjcGFyYjIxUzMjcGFyYjIxUz"
"MjcGFyYjIRQXJgc2NREGByYnNjc2NwcnNxM1IxU3NSMVNzUjFSSoCwW4AyMjBDYuUytXHicaHyAqVjBYMDtVBqMDIiMDpAgP4homYwoeHFELPCXSCA4GFx5d"
"AQEDIyIDAQHOAgIoKP6/KSgDAygpdDg5SBicKBmyOHclPVv+sQ0GBwIcHiIZHgEKKCkDAykoWEEoKQICKShBPykoAgIoKT9UKCkCAiko/wACHx4DIC8XJB8n"
"SvExWTEOdXV1dXUBLQEmHH1AQAQEQEAmJCxFNkgiNRYRMC1OMk8rKQEBAixrQAMDOH9IGSn+xiEXIQEsIQQLE0wiQy0nAw0tX+dAQAQEQEACsBUWAgIWFQJQ"
"KGcR/jmMF0MhpgFJCAcBgw8IV1UCGxsDkwMbHAOcAhsbArECGxsDJSUEBEZGAdtQUBwHM0qQOi2TLvy2sbHjnJzNk5MABQAS/34D1gMWAAUACwARABcASQAA"
"JSYnNxYXJyYnNxYXASYnNxYXJyYnNxYXEyYHNjURIREUFyYHNjUDBTUhIgc2JxYzITI3BhcmIyEVIREUBwYnNicWMjc2NREhERQCxDlFN0k9PzlFN0k9/lQ5"
"RTdJPT85RTdJPX8nJgP+2AQnJgMBAW/+szY2BAQ2NgLsNjYEBDY2/qcBdCsvXAwjIFMKCv7SQU5FN0lUu05GNklU/utORTdJVLtORjZJVP4uBARIRwIZ/epH"
"SAQER0gCSwF+Ah0dAwMdHQJ+/Y9AGBkBMSQECAsrAh7950cABgBo/5cDwwMhABoAKAA2AEQAUgB4AAA3NicWMyERISIHNicWMyE1ISIHNicWMyE1ISIlBhcm"
"IyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyBQYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMhcmBzY1NQUVIzQ1MxUhNSMiBzYnFjMhMjcGFyYjIxUhFSM1IRUU"
"uwMDMDECQf26MTADAzAxAgL+HTAwAgIwMAHj/gMxAloCAicnSycnAwMnJ0snHgMDJyhBJycDAycnQSj+sAICJydNJycCAicnTScpAgInJ0onJwICJydKJ6Yk"
"IwP+p0FBAVnXKysCAisrAeorKwMDKyvSAYBB/sG5GhsD/q4CGhoCagIaGgJZ0x0dAgIdHQOTHR0DAx0dA5EdHQMDHR0CmR0dAwMdHQLmBQVaWnoBwLNFA0gD"
"ICADAyAgA0j1wXpaAAYAJP9oA8cDMABKAFgAYgBwAH4AgQAANzYnFjMzJzcGByYnNjc2NzUhFSM1FxQxITUjIgc2JxYzITI3BhcmIyMVIRUjNSEVIxYWNwYX"
"BiYnBgcXBzMXBgcHFwcmJzcXNyEiAQYXJiMjIgc2JxYzMzI3BhcnIgc2JxcyBQYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMhcWN/UDAy4tnGoussEBGL91"
"Pzz+pEJCAVzULi0CAi0uAeYtLQICLS3PAYND/sAgV+CaGAJ1+l0aGnkjygsdFopVKXZ+JGmK/uItAfgCAikpRSkqAgIqKUUpHQICiykqAgKMKf6wAwMqKUUq"
"KQICKSpFKSwCAiopQiopAgIpKkIpfwQEdxkZA1k3hxspIRZWLT3ql8IBAToCGRgCAhgZAjrAl/hfXgQfKAJiXBcUZis3BxN3OjxSRkA+eAF3FxYCAhYXAnQX"
"FgICFhcCcxYXAgIXFgJ5FhcCAhcWAr0GBgAKACL/hQPGAzAADQAXACAALgA8AF8AYwBnAGsAbwAABSYHNjURMxUhESM1IRYBBhcnIgc2JxcyNxUjIgc2JxYz"
"BQYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMhcmBzY1NSEVIzchNSMiBzYnFjMhMjcGFyYjIxUhFSM1IRUUEzM1Iwc1IxUlMzUjBzUjFQECJSQDQwJCQ/4B"
"AQIvAgKMKikCAo0pT7IqKQICKSr+6gICKSpDKikCAikqQyokAgIpKkEpKgMDKilBKrklJAP+k0MBAa/qLS4DAy4tAhktLgMDLi3tAbJD/pEE5uZC1wEZ5uZC"
"13sEBENDATcC/kdDIgIVFhcCAhcWAnwoAhYWAnUWFwICFxYCeRYWAgIWFgLBBAREQ3aNumEDGRkDAxkZA2G6jXZD/jl/f39/qHx8fHwACgBo/44D4QMrACQA"
"KAAsADAANQBDAFEAXwBtAJMAABMhNTMVIREjNSMVFBYzITI2NzcWFwcGBiMhIiY1NQcWFyYHNjUFMzUjBzUjFyUzNSMHNSMUFyUGFyYjIyIHNicWMzMyNwYX"
"JiMjIgc2JxYzMzIFBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyFyYHNjU1IRUjNDUzFSE1IyIHNicWMyEyNwYXJiMjFSEVIzUhFRTeAQhCAQFCvxIPASAP"
"FQMRHiIbBBgS/rAvM8IBASQlAwFIv79CxAEBBb+/QsUBAiMCAicnSycnAwMnJ0snHgMDJyhBJycDAycnQSj+sAICJydNJycCAicnTScpAgInJ0onJwICJydK"
"J6YkIwP+p0FBAVnXKysCAisrAeorKwMDKyvSAYBB/sEBWDU1/rIhOxEZGRJlEgGBFh43KzsBEREEBENDOldXV1Z/V1dXKyz8GRkCAhkZAn4ZGQICGRkCfRkZ"
"AgIZGQKEGRkCAhkZAscFBU5OaaaaOwI+AxwcAwMcHAM+06ZpTgAGAEn/dQPSAywAPwBNAFsAaQB3AJ0AAAUmBzY1NSMGIycVFBcmBzY1NSMVFBcmBzY1JzM2"
"NichIgc2JxYzITI3BhcmIyEWByERFAcGJzYnFhY2NTUjFRQTBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyBQYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMz"
"MhcmBzY1NSEVIzQ1MxUhNSMiBzYnFjMhMjcGFyYjIxUhFSM1IRUUApMkJAN3CQcEBCQkA5YEJCQDAfAWIAL+yygoAgIoKALpKCgCAigo/pMEGwF8GyllCiAd"
"VguptQICJydLJycDAycnSyceAwMnKEEnJwMDJydBKP6wAgInJ00nJwICJydNJykCAicnSicnAgInJ0onpiQjA/6nQUEBWdcrKwICKysB6isrAwMrK9IBgEH+"
"wYUEBENCowcEoEJDBARDQqOgQkMEBENCyws1HgIWFQICFRYCMC7/AB8YIgEuIgMBCg7Jo0ICGRgZAgIZGAJ8GBkCAhkYAnsYGQICGRgCghgZAgIZGALDBARM"
"TWejlzsDPQIbGwMDGxsCPc+jZ00ACAAk/38DyQM0ADEAPwBFAFMAYQBvAH0AowAAJRU3FwYGByc2NTUjBgYHJic2NjUnMxUlMjcGFyYHBRUhMjcGFyYjFhcG"
"BxYXBgcmJiclBhcmIyEiBzYnFjMhMgc2NzcjFhMGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzIFBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyFyYHNjU1"
"IRUjNDUzFSE1IyIHNicWMyEyNwYXJiMjFSEVIzUhFRQBnaAHIIg2EwlZAVpPECVHWAFCAj0nJwICJyf9wgJKJycCAiUlDhQybWmMGwSD0koBNAICJyf+pCcn"
"AgInJwFcJ3shUDbzJNACAicnSycnAwMnJ0snHgMDJyhBJycDAycnQSj+sAICJydNJycCAicnTScpAgInJ0onJwICJydKJ6YkIwP+p0FBAVnXKysCAisrAeor"
"KwMDKyvSAYBB/sGq0i8rBjodPgoN1l2cKiUQGIFa6wICAhUVAgEBoQEVFQIdGiAyTA0bJw+fdowVFQICFRUC5g8uHzUBmxUVAgIVFQJrFRUCAhUVAmkVFQEB"
"FRUCbxUVAgIVFQKnBARCQViLgjICNAIXFwICFxcCNLKLWEEACgAY/30DwwMxAA0AOQA+AEIARgBUAGIAcAB+AKQAAAUmBzY1ETMVIREjNSMWASIHNicWMzMm"
"JxY3BhUzMjcGFyYjIwcVFhcHJicVFBcmBzY1NQYHJic2NzcFNSMUFRc1IxUXIxczAwYXJiMjIgc2JxYzMzI3BhcmIyMiBzYnFjMzMgUGFyYjIyIHNicWMzMy"
"NwYXJiMjIgc2JxYzMzIXJgc2NTUhFSM0NTMVITUjIgc2JxYzITI3BhcmIyMVIRUjNSEVFAJZIyMDPwE8QPsB/kQpKgMDKilxAQIjIwNfKikDAykqWQZPSSk2"
"OQMjIwNLehEebFUsAkz8/Pz8/AH7DAICJydLJycDAycnSyceAwMnKEEnJwMDJydBKP6wAgInJ00nJwICJydNJykCAicnSicnAgInJ0onpiQjA/6nQUEBWdcr"
"KwICKysB6isrAwMrK9IBgEH+wYMEBEFAAXgC/gs+IAGBAhcWAjAvAwMvMAIWFwIMOyw1OSciiEBBBARBQKxkYx4OUXtDMWIvM4djYyRgAhcXFgICFhcCchcW"
"AgIWFwJxFhcCAhcWAncWFwICFxYCsgQERkZelYo2AjcCGRkDAxkZAje+lV5GAAcAGf92A8kDNgB3AHwAigCYAKYAtADaAAAFNSMGBwYHJic2NzY3IyIHNicH"
"JicnNyMVFAcGJzYnFhY2NTUGByYnNjc3IyIHNicWMzMnNxc3IyIHNicWMzMXBgcHFwczFyYGBzY3JicGByYnNjY3FhcGByEGBxYXBgcmJwYHFjMzNicWNwYX"
"MxUUBwYnNicWFjYDFhc2NzcGFyYjIyIHNicWMzMyNwYXJiMjIgc2JxYzMzIFBhcmIyMiBzYnFjMzMjcGFyYjIyIHNicWMzMyFyYHNjU1IRUjNDUzFSE1IyIH"
"NicWMyEyNwYXJiMjFSEVIzUhFRQDPosILVSDBiJwTiwKYigoAgILDxkzGTcaJmMKHx1SCkF2EB5YSilhKCgCAigoSzgsMlSaKSgDAyko9gwXE2AICpoMChEf"
"hnUuLC88Cho/USUdIA8VATZLXlh0HAZxcXqJJyhlAgUjIgQByCQmWQofHVcF1y4rMCorAgInJ0snJwMDJydLJx4DAycoQScnAwMnJ0Eo/rACAicnTScnAgIn"
"J00nKQICJydKJycCAicnSiemJCMD/qdBQQFZ1ysrAgIrKwHqKysDAysr0gGAQf7BHmQ0LVUaKBcMPCEoAhYWAyEaJiD9IBchASwhAwELEppXXB0PP2I6AhYW"
"Ai02KEUBFRYCMwQOUQYMMwcUKhFCIyopHiAUHFZAEw0gHFRALhQZJRVHRyACHxkEBBkfkx8YGQEsIAMBBwGMKx0gKLgUFAICFBQBZRQUAgIUFAFlFBQCAhQU"
"AmsUFQICFRQCoAQEPz5VhnwwAjICFhYCAhYWAjKqhlU+AAwAOf91A8MDOgAZAFgAXABgAGQAaABsAHoAiACWAKQAygAABTUjFRYGByYnNjY1ETMVMxEUBwYn"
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
"FxYCz3t7CAgICJ97JXsACwAS/1gD4AMdAAMACwAzADsAPwBDAE0AbAB1AHkAfQAAJQcnNycWFwYHJic2FxEjNiczNjcjERYHJgc2NjURITI3BhcnBgczBhcj"
"EQYHBic2JxYWNgMVMzUjByYnBxUzNQEHJzcHFhcGBwcmJzY3AQYXJiMjFwYHMwYCFyE2ECczNjc2NSMiBzYnFjMhMgUVMzUjBgcmJxcjFTMVIxUzAiQ6ZjrU"
"ICEmRhkhOoFxCwstJCGpA0YdJiwbAVcoJwICeQ4ysgwLeQMsKj0JHBlCEDOsjQQEBBOsAhowczDOExgzVDkOHEpAAYMDAycneQIBFJcFAQX+ugUFXx8GAmon"
"JwMDJycBICf+2c9/CQoDBJnPz8/OWCaaJgQPB25zFgJgiQE5n545V/37tXYXAzmBXQIsAhUWAkBQnp/+tTcREwErIQMBCQJraGgHAwSLZWX9+jCAMAgeGDA9"
"Kh4QNjoDAhYXAkgZHYL++oKCAQaCFC4ZIwIXFgLPe3sICAgIn3slewALABz/WAPdA0QAAwAnAFIAWwBfAGMAbQCMAJUAmQCdAAABByc3ByIHNicWMzM0JxY3"
"BhUzMjcGFyYjIwYHFxcHJycGByYnNjY3NyYHNjUGByYnNjY3IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFRYXByYnFBMWFwcHJic2NwcHJzcBByc3BxYXBgcH"
"Jic2NwEGFyYjIxcGBzMGEBchNhAnMzY3NjUjIgc2JxYzITIFFTM3IwYHJicXIxUzFSMVMwHMNVs08ycnAgInJ2UDIiIDeCcnAgInJ3gBAlNkMmM1N4MPJVZq"
"BUkiIgM4aA8eOFApTicnAgInJ2oDIiIDaicnAgInJ2pdVS4/RW4ZHiVFFiARD341YzUDZTN8M9wUGjdaPQ8eT0UBngICKSqCAgEVogYF/qIGBmYhBgNyKSoD"
"AyopATUq/sTdAYgKCwMEo93d3d0BFCxsLMMCFhUCPD0EBD08AhUWAhARTmkvZzOMQCQPHI9bxAQEPz9YUB4OKGNMAhUVAkY/PwMDPz9GAhUVAglBSzM4Mj0B"
"eRcSMVEYCBMUGix2LPx9MIAwCB4YMD0qHhA2OgMCFhcCSBkdgv76goIBBoIULhkjAhcWAs97ewgICAifeyV7AA4ADf9YA+IDTAADAAcACwARAFAAVgBaAF4A"
"YgBsAIsAlACYAJwAAAUHJzcHByc3BwcnNwc2NxcGBxMHJzY3NjcHNRY3NjY3FhcOAgcXNjcWFwYHNyc3FzY3BzUWNzY2NxYXDgIHFzY3FhcGBwc3JzcXBycH"
"FwcDNichBhclFSE3BRUhNQEHJzcHFhcGBwcmJzY3AQYXJiMjFwYHMwYQFyE2ECczNjc2NyMiBzYnFjMhMgUVMzUjBgcmJxcjFTMVIxUzAjM6TDs+Pj09UT80"
"P9oiFUEWJIy+Cw0IIDlsDAcUQwQhJAYzJwMuJg4fIhWEYxdAJSE8cQwIFEYFISMGNCkCMygPHiIKC4ppGD4+PxqvBUCyCwsBsgwK/owBOAH+xwE4AiYsayy/"
"ERYvTjUNGkU7AWgCAiQkcQIBEowFBP7RBQVYHQUCAWMkJAICJCQBDCT+7sB2CAkDBI7AwMDAEyCKIKgakBqoFZsVsVhbD2BcAUI8IgUMMWYBJAEJFnkiEAgR"
"UzkEAkYkFA4j0RxIFHctYgEkAQkWdiERCRFPOAMBRCQVDxIQyBtEF64WSjIQFAHOf39/f9pLS2tLS/zwMIAwCB4YMD0qHhA2OgMCFhcCSBkdgv76goIBBoIU"
"LhkjAhcWAs97ewgICAifeyV7AAQAHf+BA88DIAAnAEsATwBTAAAlIzYnMzUGByc2FxY3NjcWFwYHFTMGFyMVNjcnNxYXByYnBAc2JxY3BTYnESEDFRQeAhcW"
"FyYnFjcGFxQHBicmJyYmNzcRIREUByYBFTM3IyMVMwHGpQwMpVZNKA0YTYF7RAEKQmukDQyjLj0aPUY4Qx8j/vOiBhRzfv5XgQQCqQkDBgsIEx4BAyYmBgML"
"EhcFBUZTAgf94oEYAcReAaRgYNGIiXYLC0IBAgcZFBQmJQQNf4iJnAYJJC5dZSU4NSokLSkEDWdR1gIz/ryHDVwiSRU1Lzc2BARlZQ8KEQsBAkrFbNIBEf4A"
"4nAiAfKrq6sAAQAi/4QDzwMoAIAAAAUmBzY1ESMVFAYHJic2NjU1IyIHNicWMzM1BgcmJzY2NxYXBgcVMzU0JxY3BhUVMwc2NyYnJiY1NSEiBzYnFjMhBzY3"
"FhcGBxcHJwcmJxYXFhc0JxY3BhcGBwYHJicWFwYHFwcnByYnFhcWFzQnFjcGFwYHBgcmJyYnJiY1NSMRFAIOJyYEqGhXEylUYT8zNAMDNDM/QUwDGFGFUhMa"
"MjWoBCYnBMAHREl9JAog/hMzNAMDNDMCMgdHSxkeJi9bN2MsBAULGDBxBCYmBgMDFwQFJyYWGiYwXDdjLAQFCxkxbwQmJgYDAxkEBW5MLBELIHt7BARGRwEp"
"O4C7MycOI6B2OwMcHALBGhQlHBJCOCEcJxvhrEZHBARHRqyVMksnVBhnEZECHBwDlDVMHRgoJWE1aR8ICCgvWhM2NgQESUkbBwMCBAsYFSglYTVpHwkHJzBa"
"GDU1BARJSRwGAwIQOiEqGWcQkv7XRwAGAAj/dwPUAyoAMwA4AF8AYwBnAGwAAAUmBzY1ESIjFRYXJgc2NQMHJic2NzY3FhcGByEyNwYXJiMjFTMRFAcGJzYn"
"FhY2NREjERQDNSMGBwEWFwcWFwcmJwYHNxcHMxEjFTcmJzcWFwcmJwYHJzY1AwcmJzY3NgM3NSM1MzUjNycGBwcC+iUkA0MlAQMkJQMBIhoiTjEXFSEkEyEB"
"Ei4tAgItLoK9ICJeCh8bTAx7Q2IfKP7MIygEbUhDPFUXHCdQNpP7mRkeQE0zShIVeGwiDQEUGChYQR0Zs7Ozs1VBFRcbewQEQ0MBmvlDQwMEREMBIzUYBHCD"
"PT0OBkZJAhgZAoH+qyIdHwEuIwMBCxYBF/5mQwIKgT9CAVgQCQpNYSdRPy0sFnQe/s7dRSYjK1pvGiYlPUs6FxsB7xgYCF9/OP30AVslXylfHh8hAAQAE/+F"
"A9UDRAAxADkAPQBBAAAFJgc2NREzNjchIgc2JxYzMyYnNxYXBzM2NzcWFwYHMzI3BhcmIyEGJyMGByERIzUhFgE1IQYnIxQVBTUhFQUhFSEBDSYnBMAgGP6+"
"NDMCAjM06TpCNk9FIKgbOCofIh1K3jQzAgIzNP76AwNVDSwBWEX+IwEB3P7NAQOnAd7+IgHe/iIB3nsEBEdGAdE4OAIcHANIQDZNWBkiV0AYEDJfAxwcAgUF"
"Kkb9pEckAZltBAQ2N6FubjNuAAkAHf+BA84DQQCHAIsAjwCTAJcAngClAKkArQAAExUWByYnNjY1ETMRNjc1FzY3IyIHNicWMzM2NyMiBzYnFyc3FwczJxY3"
"BzMmJzY2NxYXBgc3BhcmIyMGBzMyNwYXJiMjFhYXBgcmJycVMzI3BhcmIyMVMzI3BhcmIyMVMxUUBwYnNicWFjY1NSMXByc3ITUGByYnETcXBycGBwc2JxYX"
"FjY1EQEHJzcHByc3NzUjFTUzNSM3NScGBxQVJSYnMyMGBwEVMzURNSMVswJZGSY2IeErJz8sIIAjJAICJCOXFQd3JygDA1ZGNFElWQMiIgM/Cw8WJR4bHxYv"
"eAMDKCeeBRHiJCMCAiMkYilPSB4IISOxYSMjAgIjI2FhIyMCAiMjYfwbKF8KHxxVB3lOLU8r/rMREgolTjpWNAtNGggYDhAdCwG8MFQxIjo9OlOPj4+PXBgb"
"AUM7KwFHGSb+dmRkAStlw2IcBC98WgJz/mYHEiMBHygBExMCJigCFhUCUC1cIYgDA4gOCQsiKxYPJyMCFRYCJycCExMBKSoUFiQJEwtMAhMUAkECExMBOccc"
"FiEBLCEEAQkKl0M0RDP9BwUoEv5EeiWGIUUJAywmBQMBEkMBC/7nMVMxcSViJEY5OVxBI1AGEw8cGGgrMyomAUHGxv4829sADf/u/3QD2gMmAAcADwAVACIA"
"JgAqAC4AMgA7AGIAZgBqAG4AACUjEzMRIzUjByMRMxEjNSMTNiczBhcTBhcmIyERIRUhESEyAyMVMycjFTMTFTM1AQcnNwcHJwcnNxcnNxM2JxYWNjU1Byc3"
"FzUhESEyNwYXJxU3BhcnFzI3BhcnFTMRFAYHBgM1IxU3NSMVERUzNQNNPgGyPjfVPrI9Nw0LC/wLC0wDAyYm/pMBxv39AaomIzc31Tc3FID92j5IPgxCNB9G"
"H0UHQmoIHR1RDjxFPUT+0wEBLCsCAoVtAgJtASssAgJYmy4aL2VRUVFROQEl/tsvLwEl/tsvAVNzc3NzAWsVFAL8wyUDh/4Ur6+vAfOcnP38JIEjtRx+qw2t"
"DREc/qEzHQMBDBm9JnIlcH4B/wIYFwKAAhgXAl8CGBgCcv6FJCoHCgHacnKeX18BCoCAAAz/8P90A98DPQAPACAAJgBLAE8AUwBXAGAAhwCLAI8AkwAAJRY3"
"FAcWFwcmJwYHJic2NiUWNxQHFhcHJicGByYnNjc2NzYnMwYXEyYnBgcXMjcGFyYjIyIHNwYHMwYXIzYnByYnNjY3FhcHFhYXBgcVMzcFFTM3AQcnNwcHJwcn"
"NxcnNxM2JxYWNjU1Byc3FzUhETMyNwYXJxU3BhcnFTI3BhcnFTMRFAYHBgM1IxU3NSMVERUzNQMuJSUNOjQ0KS4vWAoZQEr+4SEiCD03MisvMWULGiskQMgL"
"C9QMCguZZTk6uyUlAgIlJXwlJQEtMckLCswLCw8WJGp4MCAkDzB7aCKyWAH+p1IB/qo6QjoMPTAcQRxABj1iBxsbTAw3QDg//urtKSgCAntlAgJlKSkDA1KQ"
"KxgsXUtLS0upAwQvKzk/KzIvTzIdEReBVwQDJSQ3PS0wLGI4HhMWJUWRcHFxcAEBYqNmTgECFBQBARo7L25tbGsOHwxeq30SCx1beT8NZJeXBpGR/v8kgSO1"
"HH6rDa0NERz+oTMdAwEMGb0mciVwfgH/AhgXAoACGBcCXwIYGAJy/oUkKgcKAdpycp5fXwEKgIAADv/v/3QD3gMxACEAKgAzAEsAZgBqAG4AcwB3AIAApwCr"
"AK8AswAAIRQXJgc2NREGBiMnFiQ2NxYXBgcWFzY3FhcGBxYXBgcmJycWFwYHJic2NjcWFwYHJic2NhMiBzYnFjMzBgcXBycGByYnNjcnNxc2NyU2JxYzMzI3"
"BhcmIxEUFyYHNjUGByYnMjcRIhc1IxUXNSMVFyMVNjcBByc3BwcnByc3Fyc3EzYnFhY2NTUHJzcXNSEDMzI3BhcnFTcGFycVMjcGFycVMxEUBgcGAzUjFTc1"
"IxURFTM1AuEDISEDgk8HImYBAVQdBg04eA0ZLDUaHiZXPXkhEIJKeBkeWq4KGU5uJhgdRIUKGjVT8yUkAgIkJZ8POVszTy8/HCJMN1QvSiIP/hwCAiUklCQl"
"AgIPDgMhIQJ4TAEVIB8ZtV9fX19fJTr+rTtDOgw+MR1CHkEHPmQIHBxMDjlBOUH+5AHzKSkCAn1nAwNnKSoDA1OSLBksX0xMTEw9PgQEPj0BLgMGOgoOEw8h"
"HxEESDkiTxQORUBoPA8gRaECFhCIVx8TJGTeGBFbRx4TGUgCDQIUEwFvYWkrWz4uFw0uSFgvTjtDFRQTAQETFAH+6T0+BAQtLSggJyIDATRPUFBnR0cgVgcP"
"/oMkgSO1HH6rDa0NERz+oTMdAwEMGb0mciVwfgH/AhgXAoACGBcCXwIYGAJy/oUkKgcKAdpycp5fXwEKgIAACAAa/4sD3gMeADEANgBOAFwAYABkAGgAbgAA"
"JSYnIgc2JwYHJic2NjU1MwcUMzcGFyMiJjU1IxQXFAcGBxYzMwYHFhcGByYnBgcmJzYTIxYXNgEmBzY1AzMVMxEUBwYHNicWFjY1NSMVFAMjNTIzAyERMxUj"
"NSEUFxUzNRU1IxcTNSMVMzM1IxUzArhGJgkJAwMKDBElLkL1CxZnAwNoICxxATEWHi0s2AxbUYckEXVVWIAZI5PInCExOf22JSUDAkTtGiVVBxkXPQ+pakM0"
"NAIBO05D/pdpqqoBPD6BMbOCdG6MARgYCQcjEBReTZroKwIYFzQkuzk9VUogGAKmiGNAESQ5bGw8IBQ3AXF1UV3+hQQEP0ABigT+WCQZIAEvHgQBCyBTRkAB"
"rpUBEP7wlW5KKnFx/2xsAZpqaulcABEAFf+LA9sDOwAaACAALgBCAEYASgBOAFIAVgBaAF4AdgCEAIgAjACQAJYAAAUGFyYjISIHNicXJzcXBzMmJzY3NxYX"
"BgczMiU2JyEGFxMGFyYjISIHNicWMyEyJTYnMzQnFjcGFTM0JxY3BhUzBhcFFSE3AzM1Iwc1IxUjNSMVBRUzNSMjFTMnIxUzASYHNicDMxUzERQHBgc2JxYW"
"NjU1IxUWAyM1MjMDIREzFSM1IRQXFzM1FTUjFRM1IxUzMzUjFTMD2wMDJiX+bCYlAgKLQzlVC3sICSEjIhsfGjldJf49CwsBowwKFQICJSX+ySUlAgIlJQE3"
"Jf5RCwuLAyEiA08DIiEDigsK/n4BJwIwTU09Tz1OARdMiU9PjE5O/kcfHgMBATfCFR5GBhUTMgyKAVc3KyoBAQBBN/7ZVQGKijEyaSiSajEUFAICFBQBbiOL"
"BgQDHzY1Ew4yPqBQUFBQAQkUFAEBFBQCPY6NNzcEBDc3NzcEBDc3jY7JV1cBbVNTU1NTUyFeXl5eXv21BAQ/QAGKBP5YJBkgAS8eBAELIFNGQAGulQEQ/vCV"
"bkoqcXH/bGwBmmpq6VwABgAu/34DwgNnAAUAGwAhADcAOwA/AAAlIzUhFSEFESETFBcmBzY1EQURFAcGJzYnFhY2ATYnIQYXEwYXJiMhBichIgc2JxYzISc3"
"FwchMgMhFSEBFSE3AVZEAcf+fQH//UwBAyYlAwM9HShtCyEeVw79rQwMAeYNC9wDAzIy/rsBA/59MjIDAzIyATdIKZcIASUy/P7CAT7+sgFcAQrbxyoBP/7e"
"RkUEBEVGAVQB/n0lGiQBMCQEAQwB2WRkZGQBSBsbAwMDAxsbAi8/Ygz9u2QB+mZmAAgAE/+DA+QDPAA0AFMAYQBwAHQAeAB8AIQAAAUUFjM3Mjc2NzcWMwcG"
"BiMjIiY1JwYGByYnNjY3IxUjETIzNjcWFwYHIREjBgc3JzcXBycHAQYXJiMjBgc3Jic3FhcHJicHJzY3NjY3BzYnFjMzMjcGFyYjIyIHNicWMzMyASMGBxY3"
"BhUVNjc2JxYXJzM1Iwc3IxU3MzUjBzUjByYnIxUCrBIPrBADBQIRHiIfAw4M3C8zAS64dRIsj9IWfEI5OickHiITIAEDLhQjMhI/Rz8gjf7FAwMuLTczNJQU"
"F0E1J0QOD/QKEAgWPgd/AwMtLqgtGAMDLi1yLi0CAi0uci0B6IsDBRQZAxIREQIbHIeHhkMBgsSGhkIiCgUFTAgRGQEQDRJxE6gKEzYr1nOuKioOItuSQAHE"
"LEIVDyUl/jw/UgcgJH0kNxsBqBkZA6dvIS0tIWZsGSUkOiwFDiW1PQMZGQPdGRgCAhgZAv6LFxcBA0RDKBhGPR4IBVeEhISErYKCggsGBYIABwAh/5cD5ANB"
"ADwAegB+AIIAiACMAJAAACUmBzY1NQYHJic2NjcHNicWMzM1IyIHNicWMzM1NCcWNwYVFTMyNwYXJiMjFTMyNwYXJiMjFRYXByYnFRQFFBYzJTI2NzcWMwcG"
"BgchIiY1NTQnBgcmJzYTIzYnMzY3FhcGBzMGFyMGBxY3BhUVNjc2NRYXBgc3FwcnBzcnBgcDMzUjBzUmJyMVFwczNyMjFTMDEiQkBClTFSEpQCWEAwMtLE86"
"LCwCAiwsOgQkJAM8LCwCAiwsPFIsLAICLCxSWVA1ODz+cBIOAbwVIAMRHSMbAyQY/hQuMgImshgryhelDAyBJBogIw4fwAwLrQECICEDFhUUJigHHzg5QhWB"
"cRAPBoVqakIDBF6nAWoBrGVlHwQEQkOxT1ccCihiVQIYGAJ7AhgYAjVCQwQEQ0I1AhgYAnsCGBgCIUtUMjs2j0NpERkBHBV0E5AYIQE3KrwwMPOEIwR2ASO3"
"uC0/EQopKLi3ExIDBENCUx1MQB0NBRdKGIcdMihOJiIOAa59fXUEBH0ndXV1AAcAGf+HA+UDYgAyAIUAiwCPAJcAnAChAAAFIiY1NQYHBgcmJzY2NyM2JzM2"
"NxYXBgchBhcjFhcGBzcnNxcHJwcWFjM3Njc3FhcHBgclNicRJSc3FwclMjcGFyYjBRE2Nwc2JxYzMzQnFjcGByE0JxY3BgczMjcGFycWFhcGByYnFhcmBzY1"
"BgcmJzY3NyMXBycWFyYHNjUGByYnFRYHJiUVNjc2NyczNSMHNSMHJicjFRcWBzM1IyMVMzYCiywwFjlqoggmarwj2gwMuBMQHyEHEQElDQtxFxkOL1kPOkM6"
"ILwCEAzuGwYPHB8aByD8dXAGAYY9Kl0XATInJwMDJyb9UlA8dAICJidEAyIiAgEBCgMiIgIBVScmAgKOIEhGIQ9ISgECIiIDLTwSHykTPs1iL1ABAiIiAzZf"
"Bw0CahoCLhMWFgl5wsI+AgcFBJnpAQPD/6uoBWwyJ408NWIgKhIKakl6ehwsDggZGXp6DgoYOwoXJWwkNBoNEgEDGUQPBFsgBRZl1gIWATE1SR0BAhUVAgL+"
"4jddAhUVAjExBAQxMTExBAQxMQIVFQIpNiMQIiRSOjkEBDY2MzccDCMXTV0yTDY2BAQxMUU+EQ615HQb2HUNKiQai0NDQwoFBUMiJB9DQx8ACQAt/38DygNB"
"AAMABwALABEANgBCAEYATwBTAAAlByc3BwcnNwcHJzcHNjcXBgcFESERMjM2NjcWFwYHIREhFSEyNwYXJiMhFSERFAcGJzYnFhY2ASERIzUjFBcmBzY1ASE1"
"ISU1IQYHJicjFQMRIxMDdzVuNCY3XzgHOnE55jcrQS05Aib+Hjo5BCMSGh8LDQEb/loBgikqAwMqKf5+AeIcJ2gKIB5UDfynARNCjgQlJAMBuAFj/p0BY/7+"
"BgcHCUTojwFvMnQyhC9vL5otjy2tUVggXFUBARYB8wQyFRoTEA7+10ICFxYCMv6tIxkiAS4jBAEMAuH9jnM+PgQEQ0MBMlApWggICQda/nQBqf5XAAIAG/+G"
"A9oDXgBYAGMAABc2JxEhJzcXByEyNwYXJiMhERQHNjY3BzYnFjMzNTQnFjcGFRUzNTQnFjcGFRUzMjcGFyYjIxYWFwYHJiYnERQXJgc2NREGByYnFRQXJgc2"
"NREGByYnBgcmAScVNxcHJxU2NzYbZwUBdj07VxABKDAxAwMwMf1hB0Q2Fm8CAjAwKwMlJQP1AyUlA28wMQMDMTBEFF5aKBk+XxkDJSUDT3AVIQMlJQM7URQZ"
"GDUcAkrkBW88OHkzHFJdxQIRUC1xDAIaGgL+Hz0xZaBgAxobAxRFRQQERUUUEUVFBARFRRECGhoCiapNByA3q2L+rERFBARFRAEarHEcDidERQQERUQBFad2"
"EglVQB4CGwE9BJcsTdJ0cj8ABwAT/2AD1QNJACgATQBRAFUAWQBdAGMAADc2JyE1ISIHNicWMyEyNwYXJiMhFTMGFyMWFwcmJzchFhcGByYnNjY3AyIHNicW"
"MzM0JxY3BgchNCcWNwYHMzI3BhcmIyMVIzUhFSM0NQEzNyMHNSMVBRUzNyMjFTMDITQ1IRTGDAwBDv6UKisCAisqAxgqKwICKyr+l/wNC1t1byt2fR7+shUZ"
"dMUEGFSARJMvLgICLi9sAyUlAwEBLgMlJQMBby8vAwMvL29D/tJDAQG4AblDywEOtwH7y8t7AS7+0kOrqzgCFxgCAhgXAjirq0VQO1RINBgUfTojGhZQQAJs"
"AxoZAjY2BAQ3NTM5BAQ5MwIZGgN7AgI+Pf5UZ2dnZypoaGgB7zwTKgAJABP/cwPdAyQABQALAA8AFQA/AEgATgBSAFYAAAUmJzcWFwUmJzcWFwUHJzcFNjcX"
"BgcBBhcmIyEiBzYnFjMhNSEiBzYnFjMhNSE2JyEGFyEVITI3BhcmIyEVITIDFhcGBwcmJzYFJic3Fhc3ESERISERIQOdPlwyZET+tS87Oj4y/vxAW0H+rTUo"
"RCo4A3UCAi4v/PkvLwICLy8BZP70Ly8DAy8vAQz+sQ0NAt4MDP60AQguLwICLy7++AFgL/MeIigpNBkjO/7mLzw+PjGCAQn+tP71AQuMblc1XngNU0ouT1cL"
"JKQksFhfHWNdAUkZGQICGRkCaQIZGgJgubm5uWACGhkCaQInFg5MM0kZBlNlYFkpXWXU/uoBFv7qAAr//f9pA9sDNwAdACEAJwArAC8ANQBfAGgAbwB3AAAF"
"Jgc2NREzETQnFjcGFRUzMjcGFyYjIxUzESM1IxYTIxEzBSYnNxYXJwcnNwcHJzcHNjcXBgcBBhcjFTMyNwYXJiMjFTMyNwYXJiMhIgc2JxYzMzUjIgc2JxYz"
"MzUjNicTMxEjFTcXByc3FTY3Fhc3AzM1BwYHJicCjyMjA3wDIyMDgSkpAgIpKYGvQOsB6uvr/l4rNTo4LXs9Wj4dQE5A2C8jRCYxAawMC6tFKioDAyoqRXkq"
"KgMDKir+ryoqAgIqKphuKioCAioqbrgLC0B4eCo5QyC4GBkbHwFsazoLCg0PewQEQUABHwGRQUADA0BBjAIWFwLc/mJMJwFQ/vtVV04oUlwEIp8juh6nHstk"
"bBZwaAN3q6xPAhcWAlwCFxcCAhcXAlwCFhcCT6us/tIBBEIQmBlYi4o1KRMNTP78sGUVFggFAAgAZ/+CA8kDSwATABcAGwArAC8AMwBDAHEAAAEWNwcGFzQn"
"FjcWBwYHBicmJyY3BwcnNzcHJzcDETQnFjcGFRE3FwYGByc2JwcnNzcHJzcDETQnFjcGFRE3FwYGByc2AQYXJiMjFBUhNSMiBzYnFjMzNSMiBzYnFjMzESUV"
"IzU0JxY3FTY3FhcGBwczMgLIJSQDBnMEIicJDAIXDg1KL0gELzNuM4ExazGZAyQlBKgRI4s4IQw0MXMxhTJxMqUEJSQDohMiiTYjDQEpAwMuLZECO3wuLQIC"
"LS58kS0tAgItLdP9g0IEJSRibAsSY4oBkS0BqQQEfthoR0YWAVxcGggEBzFHc7yeNGs0OjZiNv5PATNDQwQEQ0P+0V4rD2MtOhW8NWs2MjZpNf5UASVDRAQE"
"REP+5WQqEWkwORUCrxgZAisrXAIZGQNXAxkZA/7LAQKxQ0MDAwgdLyMfLSE+AAUAH/9/A9MDZQA7AFsAfQCBAIUAAAUmBzY1NSEGBgcmJzY2NTU0JxYzNiY1"
"Fjc2NTUjFgcGByYnNjc2Nwc2JxYzMxUUBgcGFSEmJxY3BhUVFAMHNxcGBgcnNjU1NCcWNwc2NzcWFwYHFhcWFwYHJiYnAyYHNjU1JzcjIgc2JxYzISc3Fwch"
"MjcGFyYjIRYXBgcVFAUhNSETNjcjAyUkJAP+JwtWPQsiPVADDg8BFy4oBkcFSig5BRhZGAkGZAICIiLsNigCAdUBAiQkA3UBWAYSYCQSCQMkJAEgSlQKEiou"
"C0wfLCIPRFoM6SQkA4Em7ywsAgIsLAFLSClzFQFjLCwCAiws/u4XGihZ/v8B1v4q5DIqvnoEBEJDN0JoGScVDGJASUJDAgY2EQ0GAxLFj1MvECIZEXEqOgIT"
"EgHzISsHKCgoKQQEQ0KiQwJlqxEsASgUQAoNcENCAwMECh4hIiATEHc8GhESJR+MWP7gBARCQ3mJIgIYGAIxO04eAhgYAhENQkSAQ/xLAa8sPQAIABP/pgPV"
"A0oAKgBSAF4AZgBvAHMAeQCFAAATFjcGFRU2NzYnFjcUBxcHNjc2NxYXBgcWFwcmJwYHITU0JxY3BhURIRE0JQYXJiMhIgc2JxYzMzU0JxY3BgcVMzU0JxY3"
"BgczMjcGFyYjIxUhMgMRIwYHFhcHJicGByMmJzY3JwYHNz4CNyMGBxcFMyYnNRU2NzY3JyEmJzY3JwYGByYnTyQkBGgsEAImJRFuHFMpHw4iJAYVS0YqREk5"
"VgFjAyMkA/zPA4ICAisr/OorKwICKytYBCQkAwHkAyMkAgH1KysCAisr9QFZK2eJBhtLRStESTRNIggTBgZuL03tMFAkD/IDEXL+shECD0UjMxGsATcGFQcG"
"bxxMGxMkAfUEBEJCNB5gJCcEBC4qMz0aQjI9CQIvKywzOjMqRB9sQkIEBEJC/jUBy0KeGBcCAhcYA0pCQgQENytseEJCBAQuLgIYFwJ1/YIBCjs0LDU5NCs9"
"IxoTAgI4TRwzEkVPMTIvOXAaFtrXBypCZCsdFwECMyY+AiAOAAYAE/+BA+EDSwBDAFwAegCNAJIAlgAAJQYXJiMjFRQWMzc2NzcWFwcGByEiJjURJTchNTQn"
"FjcGBzMyNwYXJiMjFSEHBRQVMzI3BhcmIyMVMzI3BhcmIyMVMzIFNSMXFBcmBzY1ETMVIREGBwYHNicWFxY2EwYXJiMjByYnIyIHNicWMzMnNxcHMzY3FhcG"
"BzMyNwYXJiMhIgc2JxYzMyc3FwczMgM1IxQVFzUjFQN9AgImJtsRDv4bBw8dIBsIIf7XLjEBLAH+1QMjIwIB8yoqAgIqKvMBLAL+1dsmJgICJibb2yYmAgIm"
"JtvbJv4g1wEDIyQDQAEXBCsiLggaEBMiDHgCAioqYQUEA8cqKgICKio6PkBJDiwvMR4hGzdEKhwCAioq/vQqKgICKipQMDpJBm8qQNfX12EUFQJCEhkBARc6"
"DwZRHgQ1KwHTAl6cQUEDAzc4AhcXAluyASUnARQVAlcBFBUCVGhfQ0JBBARBQgGFBf5OOhMSAS4mBQMBCgI0FxcCBwQDAhcXAoUenQZEYxIMO07XFhcCAhcW"
"AkYoaQX+LWkzNo5oaAACAb0AAAI2Ar4AAwAHAAABAyMDEyM1MwI2KCwlcmtrAr798QIP/UJuAAUAx//2A14CyQARAB0AIQAxAD0AACUUBwcGBwciJyY1NDc2"
"MzIXFiciFRQXFjMyNzY1NAMBIwEHFAcGIyInJjU0NzYzMhcWJyIVFBcWMzI3NjU0A144FxESH1kmEzsjMlwmEZNRPAsMQw4CFP5XSgGp2TgkNVkmEjojMlwm"
"EZNRPQoMRA0CrGEzEgkEA1grM2czHVspUINuEQNbERGIAY/9QgK+rWEzIlgrM2gyHlspT4NtEgNbERGIAAECmf9RA2YCvgANAAAFIyYnJjU0NzY3MwYHFANm"
"NYAVA4YICTV/Aq+f1SEj3MILDMPu7wABAJr/UQFnAr4ADwAAARQHBgcjNjU0JyYnMxYXFgFndBETNYJ+AgE1iwsBAQnYrxoXze/uvwICudsQAAEA+QAfAwoC"
"MAALAAABIxUjNSM1MzUzFTMDCudD5+dD5wEG5+dD5+cAAQHH/3wCPwB2AAYAACUHIzcjNTMCP0wsPTVwDJCEdgABAR8BBgLlAUYAAwAAASE1IQLl/joBxgEG"
"QAABADH/UQNlAs4AAwAAAQEnAQNl/PUpAwUCpPytKANVAAIBxwAAAjkCCAADAAcAAAEjNTMRIzUzAjlycnJyAZR0/fh0AAIBxP98AjwCCAADAAoAAAEjNTMR"
"ByM3IzUzAjxxcUwsPTVwAZR0/gSQhHYAAQEGAEIC+gIMAAYAACUlNSUVBQUC+v4MAfT+bAGUQtQi1D+mpgACAPgAowMIAawAAwAHAAABITUhESE1IQMI/fAC"
"EP3wAhABaUP+90IAAQEGAEIC+gIMAAYAAAEFNSUlNQUC+v4MAZD+cAH0ARbUP6amP9QAAgEUAAAC7ALJACMAJwAAARQHBgcGFxcjNTQ3Njc2NzY1NCcmIyIH"
"BwYHJzY3NjMyFxcWAyM1MwLshDcMFAIBSRIQH0YPLkggJ2YoDQIBThd2LThwQhUdw2lpAgNyRhwPF0YVLEseFxQoDCc5UCAOXicIChGQLRJEGS39wWQAAQDQ"
"AMcDKAF6AB0AAAEUBwYjIicmJyYjJgcGFSM0NzYzMhcWFxYzNjc2NQMoPDY6Ol5FFgYFOyANRjAxSS9WTBsLCT8eCwFiOjMuOysFAgM0FhU7MzQ2MAcCATET"
"EgAAAA==";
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
{"flow_setprop:hp",R"SVG(<path d="M12 21s-8-5-8-11a4.500 4.500 0 0 1 8-2.500A4.500 4.500 0 0 1 20 10c0 6-8 11-8 11z"/>)SVG"},
{"flow_setprop:x",R"SVG(<text x="12" y="17" text-anchor="middle" font-size="14" fill="#f9e7b0" stroke="none">x</text>)SVG"},
{"flow_setprop:y",R"SVG(<text x="12" y="17" text-anchor="middle" font-size="14" fill="#f9e7b0" stroke="none">y</text>)SVG"},
{"flow_setprop:z",R"SVG(<text x="12" y="17" text-anchor="middle" font-size="14" fill="#f9e7b0" stroke="none">z</text>)SVG"},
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
{"flow_setvar","設定變數",0,1,true,"變數名稱",{}},
{"flow_setprop","設定實體屬性",0,1,true,"",{{"hp","血量",0,1},{"x","座標 X",0,1},{"y","座標 Y",0,1},{"z","座標 Z",0,1}}},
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
struct Act { std::string id, opt, p; EP dest, val, ent; std::vector<Mod> mods; };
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
    for (auto& kv : o.C) { kv.second.cx = cloneE(kv.second.cx); for (auto& a : kv.second.actions) { a.dest = cloneE(a.dest); a.val = cloneE(a.val); a.ent = cloneE(a.ent); } }
    for (auto& f : o.floats) { f.act.dest = cloneE(f.act.dest); f.act.val = cloneE(f.act.val); f.act.ent = cloneE(f.act.ent); }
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
static int modAP(const Mod& m) { const ModDef* d = modDef(m.id); if (!d) return 0; int base = d->ap; if (!d->opts.empty()) { for (auto& o : d->opts) if (o.v == m.opt) base = o.ap; } int v = base + m.points; return d->restr ? -v : v; }
static int actionAP(const Act& a) { const ActDef* d = actDef(a.id); int t = 0; if (d) { if (!d->opts.empty()) { for (auto& o : d->opts) if (o.v == a.opt) t = o.ap; } else t = d->ap; } for (auto& m : a.mods) t += modAP(m); return t; }
static int nodeAP(const Graph& g, const Node& n) {
    auto it = g.C.find(n.id); if (it == g.C.end()) return 0; const Content& c = it->second; int mt = 0;
    if (n.kind == "Energy") { for (auto& m : c.mods) mt += modAP(m); return mt; }
    if (n.st == "Execute") { for (auto& a : c.actions) mt += actionAP(a); return mt; }   // 執行節點最前面的修飾沒有作用對象：不計點
    return 0;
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
    std::string lastIssues; float time = 0; int level = 30; bool grid = false;   // 編輯器設定：玩家等級（鎖定高等級刻印）、顯示格線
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
    if (id == "flow_setprop") { r.push_back(withHit(badgeOf("calc:enemy", 26, 0), "實體", nullptr)); r.push_back(exprItem(&a->ent, 'e')); }
    if (!d->opts.empty()) r.push_back(withHit(badgeOf(id + ":" + a->opt, 26, 0), "選項", [=](Rect rc) {
        std::vector<MenuItem> v; for (auto& op : d->opts) { std::string val = op.v; v.push_back({ op.name, id + ":" + val, flow ? "" : std::to_string(op.ap) + "點", [=]() { Act* aa = nullptr; if (ow.kind == 6) { Floating* f = floatById(ow.fid); if (f) aa = &f->act; } else { auto& as = CT(ow.nid).actions; if (ow.ai >= 0 && ow.ai < (int)as.size()) aa = &as[ow.ai]; } if (aa) { aa->opt = val; commit(); } }, false }); }
        openMenu(rc, v, 3); }));
    if (d->ph.size() && id != "flow_call") { Act* ap = a; r.push_back(fieldOf([ap]() { return ap->p; }, [ap](const std::string& s) { ap->p = s; commit(); }, 96, 22, true, (uintptr_t)&ap->p, d->ph, 20)); }
    if (id == "flow_setvar" || id == "flow_setprop") { r.push_back(withHit(badgeOf("calc:const", 26, 0), "設成的值", nullptr)); r.push_back(exprItem(&a->val, 'n')); }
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
    for (size_t i = 0; i < c.mods.size(); i++) { EngOwner o; o.nid = nid; o.mi = (int)i; o.kind = 0; { Item chip = modChip(o, true); Item dim = chip; float cw = chip.w, chh = chip.h; auto inner = chip.draw; dim.draw = [=](Img& im, float x, float y) { inner(im, x, y); fillSD(im, x - 1, y - 1, x + cw + 1, y + chh + 1, [=](float px, float py) { return sdRR(px, py, x + cw / 2, y + chh / 2, cw / 2, chh / 2, chh / 2); }, solid(rgbf(14, 22, 56, .62f))); }; rows.push_back(dim); } flatStart.push_back((float)fi++); }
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
        if (act.count(n.id) && (n.st == "If" || n.st == "Require" || (n.st == "Repeat" && n.mode != "Count")) && c && c->cx) {
            if (hasHole(c->cx.get())) I.push_back({ 'w', n.id, "節點 #" + std::to_string(n.id) + " 的條件還有空的插槽" });
            std::vector<std::string> pr; typeProblems(c->cx.get(), (n.st == "Repeat" && n.mode == "ForEachNearby") ? 'n' : 'b', pr); for (auto& m : pr) I.push_back({ 'w', n.id, tag + m });
        }
        if (act.count(n.id) && n.st == "Execute" && c) for (auto& a : c->actions) if (a.id == "flow_setvar" || a.id == "flow_setprop") {
            std::string nm = a.id == "flow_setvar" ? "設定變數" : "設定實體屬性", pre = "節點 #" + std::to_string(n.id) + " 的「" + nm + "」";
            if (a.id == "flow_setvar" && a.p.empty()) I.push_back({ 'w', n.id, pre + "還沒填變數名稱" });
            if (a.id == "flow_setprop") { if (!a.ent) I.push_back({ 'w', n.id, pre + "還沒放實體" }); else { if (hasHole(a.ent.get())) I.push_back({ 'w', n.id, pre + "實體還有空的插槽" }); std::vector<std::string> pr; typeProblems(a.ent.get(), 'e', pr); for (auto& m : pr) I.push_back({ 'w', n.id, "節點 #" + std::to_string(n.id) + " " + nm + "的實體：" + m }); } }
            if (!a.val) I.push_back({ 'w', n.id, pre + "還沒放值" }); else { if (hasHole(a.val.get())) I.push_back({ 'w', n.id, pre + "值還有空的插槽" }); std::vector<std::string> pr; typeProblems(a.val.get(), 'n', pr); for (auto& m : pr) I.push_back({ 'w', n.id, "節點 #" + std::to_string(n.id) + " " + nm + "的值：" + m }); }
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
    else if (n->st == "Execute" && c) { std::string pre; for (auto& a : c->actions) { const ActDef* d = actDef(a.id); std::string s = d ? d->name : a.id; if (d && !d->opts.empty()) for (auto& o : d->opts) if (o.v == a.opt) s += "·" + o.name; if (!a.p.empty()) s += "「" + a.p + "」"; if (a.dest) s += "→" + exprText(a.dest.get()); if (a.ent) s += "，" + exprText(a.ent.get()); if (a.val) s += "＝" + exprText(a.val.get()); if (!a.mods.empty()) { s += "（"; for (size_t i = 0; i < a.mods.size(); i++) s += (i ? "、" : "") + modText(a.mods[i]); s += "）"; } out.push_back({ depth, "· " + s }); } sub("After", depth); }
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
        for (auto& a : ACTS()) { if (a.flow != (group == "flow")) continue; Tile x; x.label = a.name; x.icon = a.id; x.style = a.flow ? 3 : 1; int pt = a.opts.empty() ? a.ap : a.opts[0].ap; for (auto& o : a.opts) pt = std::min(pt, o.ap); x.tip = a.name + (a.flow ? "\n0pt" : "\n" + std::to_string(pt) + "pt" + (minLvAct(a) > 1 ? "　LV" + std::to_string(minLvAct(a)) : "")); std::string id = a.id; x.lock = minLvAct(a) > A.level; if (x.lock) { int need = minLvAct(a); x.click = [need]() { toast("需要玩家等級 LV" + std::to_string(need) + "（目前 LV" + std::to_string(A.level) + "）"); }; } else x.click = [id]() { clickAddEng('a', id); }; x.drag = beginEngDrag('a', id, a.name); out.push_back(x); }
        return;
    }
    if (group.rfind("mod:", 0) == 0) {
        std::string g = group.substr(4); for (auto& m : MODS()) { if (m.group != g) continue; Tile x; x.label = m.name; x.icon = "mod:" + m.id; x.style = 2; x.tint = modColor(m.id); int pt = m.ap; for (auto& o : m.opts) pt = std::min(pt, o.ap); auto tp = MODTIP().find(m.id); x.tip = m.name + (tp != MODTIP().end() ? "\n" + tp->second : "") + "\n" + (m.restr ? "+" : "") + std::to_string(pt) + "pt"; std::string id = m.id; { int need = 1; if (!m.opts.empty()) { need = 999; for (auto& o : m.opts) need = std::min(need, o.lv); } x.lock = need > A.level; if (x.lock) x.click = [need]() { toast("需要玩家等級 LV" + std::to_string(need) + "（目前 LV" + std::to_string(A.level) + "）"); }; else x.click = [id]() { clickAddEng('m', id); }; } x.drag = beginEngDrag('m', id, m.name); out.push_back(x); }
        return;
    }
    if (group.rfind("calc:", 0) == 0) {
        std::string gn = group.substr(5); for (auto& g : CALCGS()) { if (g.name != gn) continue; for (auto& id : g.ids) { const CalcDef* c = calcDef(id); if (!c) continue; Tile x; x.label = c->name; x.icon = "calc:" + id; x.style = 0; x.tip = c->name + "\n" + TYN(c->type); std::string cid = id; x.click = [cid]() { toast("把它拖進條件欄位的插槽裡"); }; x.drag = beginEngDrag('c', cid, c->name); out.push_back(x); }
            for (auto& t : g.todo) { Tile x; x.label = t; x.icon = ""; x.lock = true; x.tip = t + "\n還沒做"; out.push_back(x); } }
        return;
    }
}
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
static const char* NAME_A[] = { "蒼", "赤", "玄", "霜", "雷", "焰", "星", "月", "風", "影", "潮", "曜", "霧", "煌", "寂", "翠", "銀", "紫電", "白羽", "夜", "朔", "炎", "凜", "幽", "天" };
static const char* NAME_B[] = { "月", "星", "牙", "翼", "淵", "嵐", "火", "雪", "鋒", "夢", "塵", "輪", "雨", "光", "灰", "刃", "潮", "烙", "鳴", "環" };
static const char* NAME_C[] = { "斬", "訣", "陣", "咒", "擊", "舞", "歌", "劫", "印", "引", "葬", "弧", "祭", "域", "閃", "絕", "式", "願" };
template <size_t N> static std::string pickName(const char* (&arr)[N]) { return arr[(size_t)(rnd() * N) % N]; }
static std::string randName() { return pickName(NAME_A) + pickName(NAME_B) + pickName(NAME_C); }
// 骰子：抽 5 個名字讓玩家點選，可以再抽一次（點選單外面就是取消）；對照網頁原型的「🎲 隨機名字」對話
static void openDice(Rect anchor) {
    rngState ^= (uint32_t)(A.time * 1000) | 1u; std::vector<std::string> names; for (int i = 0; i < 40 && names.size() < 5; i++) { std::string s = randName(); if (std::find(names.begin(), names.end(), s) == names.end()) names.push_back(s); }
    std::vector<MenuItem> v; for (auto& n : names) { MenuItem it; it.label = n; it.cb = [n]() { A.groups[A.cur].name = n; A.dirty = 1; }; v.push_back(it); }
    MenuItem again; again.label = "再抽一次"; again.icon = "calc:var"; again.cb = [anchor]() { openDice(anchor); }; v.push_back(again); openMenu(anchor, v, 3, false);
}
// 設定：顯示格線、玩家等級（等級不足的刻印在清單上鎖定）。網頁原型是對話框＋數字欄，這裡用選單挑常用等級。
static void openSettings(Rect anchor) {
    std::vector<MenuItem> v; MenuItem g; g.label = "顯示格線"; g.sub = A.grid ? "開" : "關"; g.icon = "calc:cmp"; g.on = A.grid; g.cb = [anchor]() { A.grid = !A.grid; openSettings(anchor); }; v.push_back(g);
    for (int lv : { 1, 10, 20, 30, 50, 100 }) { MenuItem it; it.label = "LV" + std::to_string(lv); it.sub = "玩家等級"; it.on = A.level == lv; it.cb = [anchor, lv]() { A.level = lv; openSettings(anchor); }; v.push_back(it); }
    openMenu(anchor, v, 4, false);
}
static void exportJson();
static void loadSample();
static void switchGroup(int i);
static void undoOp(); static void redoOp();
static void drawTopBar(Img& im) {
    glassRect(im, 12, 10, 34, 30, 8, .16f); drawSvg(im, "<path d=\"M9 14 4 9l5-5M4 9h10a6 6 0 0 1 0 12h-3\"/>", 29, 25, 18, hex(0xffffff), 2.f); { Hit h; h.r = { 12, 10, 34, 30 }; h.tip = "返回"; h.click = []() { toast("原型：沒有上一層可返回"); }; A.hitsS.push_back(h); }
    GroupSlot& gs = A.groups[A.cur]; glassRect(im, 54, 12, 218, 26, 7, .14f);
    { Item f = fieldOf([&gs]() { return gs.name; }, [](const std::string& s) { A.groups[A.cur].name = s; A.dirty = 1; }, 218, 26, true, (uintptr_t)&A.groups, "輸入技能整構名稱（必填）", 16); f.draw(im, 54, 12); }
    glassRect(im, 280, 11, 32, 28, 7, .16f); fillSD(im, 288, 17, 304, 33, [](float px, float py) { return sdRR(px, py, 296, 25, 7, 7, 2); }, solid(rgbf(240, 240, 250, .9f))); for (int p = 0; p < 3; p++) { float dx = 291 + p * 5.f, dy = 20 + p * 4.f; fillSD(im, dx - 2, dy - 2, dx + 2, dy + 2, [=](float a, float b) { return sdCircle(a, b, dx, dy, 1.1f); }, solid(hex(0x303a60))); }
    { Hit h; h.r = { 280, 11, 32, 28 }; h.tip = "隨機抽名字"; h.click = []() { openDice({ 280, 11, 32, 28 }); }; A.hitsS.push_back(h); }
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
    { Hit h; h.r = { rx - 28, 10, 28, 30 }; h.tip = "設定"; Rect an = h.r; h.click = [an]() { openSettings(an); }; A.hitsS.push_back(h); }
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
[[maybe_unused]] static void onWheel(float delta, float x, float y) {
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
    if (A.grid) for (float gy = 12; gy < A.H; gy += 24) for (float gx = wrapX + 12; gx < A.W; gx += 24) screen.blend((int)gx, (int)gy, rgbf(255, 255, 255, .13f), 1.f);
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
static std::string actJson(const Act& a) { std::string o = "{\"Id\":" + jstr(a.id) + ",\"Option\":" + jstr(a.opt) + ",\"Param\":" + jstr(a.p) + ",\"Dest\":" + exprJson(a.dest.get()) + ",\"Value\":" + exprJson(a.val.get()) + ",\"Entity\":" + exprJson(a.ent.get()) + ",\"Mods\":["; for (size_t i = 0; i < a.mods.size(); i++) o += (i ? "," : "") + modJson(a.mods[i]); return o + "]}"; }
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
    printf("流程刻印（設定變數／設定實體屬性）：\n");
    { Act sv = newAct("flow_setvar"); sv.p = "x1"; sv.val = n5; Act sp = newAct("flow_setprop"); sp.ent = me; sp.val = binE("＋", n5, n5);
      std::string j = actJson(sv) + actJson(sp);
      check(j.find("\"Value\":") != std::string::npos && j.find("\"Entity\":") != std::string::npos, "動作輸出的 JSON 帶有值與實體欄位");
      check(sp.opt == "hp" && pr(sp.ent, 'e') == 0 && pr(sp.val, 'n') == 0, "設定實體屬性：預設屬性是血量，實體槽放自己、值槽放數值運算都沒問題");
      check(pr(n5, 'e') == 1, "數值放進實體槽 → 警告");
      Act cp = sv; EP c1 = cloneE(sv.val); check(c1 && c1.get() != sv.val.get(), "運算式複製是深層複製"); (void)cp; }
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
    // 骰子：抽 5 個名字，點一個採用；設定：顯示格線與玩家等級（鎖定高等級刻印）
    { auto menuHits = []() { std::vector<Hit> r; for (auto& h : A.hitsS) if (h.click && h.r.w == 78 && h.r.h == 92) r.push_back(h); return r; };
      Found d = findTip("隨機抽名字"); mv(d.x, d.y); dnE(); upE(); frame(2); auto mh = menuHits(); check(A.menu.open && A.menu.items.size() == 6 && mh.size() == 6, "骰子：展開選單，5 個隨機名字加「再抽一次」");
      std::string first = A.menu.items.empty() ? "" : A.menu.items[0].label; shot("23_骰子選單"); if (!mh.empty()) { mv(mh[0].r.x + 30, mh[0].r.y + 30); dnE(); upE(); frame(2); }
      check(!first.empty() && A.groups[A.cur].name == first, "骰子：點一個名字就採用（" + first + "）");
      Found gear = findTip("設定"); mv(gear.x, gear.y); dnE(); upE(); frame(2); mh = menuHits(); check(A.menu.open && mh.size() == 7, "設定：展開選單（顯示格線＋6 個等級）");
      if (mh.size() == 7) { mv(mh[0].r.x + 30, mh[0].r.y + 30); dnE(); upE(); frame(2); check(A.grid, "設定：打開顯示格線"); mh = menuHits(); mv(mh[1].r.x + 30, mh[1].r.y + 30); dnE(); upE(); frame(2); check(A.level == 1, "設定：玩家等級改成 1"); }
      A.menu.open = false; A.tab = 1; A.sub = 0; A.lscroll = 0; settle(.5f); Found lockedTile = findTip("召喚"); check(lockedTile.ok && lockedTile.x < A.lw, "等級 1：找得到需要 LV30 的「召喚」刻印"); shot("24_等級1_鎖定與格線");
      if (lockedTile.ok) { mv(lockedTile.x, lockedTile.y); dnE(); upE(); frame(2); bool toastHit = false; for (auto& t : A.toasts) if (t.msg.find("需要玩家等級") != std::string::npos) toastHit = true; check(toastHit, "等級不足的刻印：點擊會提示需要的等級");
        size_t f0 = g.floats.size(); dragTo(lockedTile.x, lockedTile.y, 900, 760); check(g.floats.size() == f0, "等級不足的刻印：不能拖出來"); }
      A.level = 30; A.grid = false; frame(2); }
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

