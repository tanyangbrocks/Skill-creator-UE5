// 技能節點編輯器的規則層（十）：動畫的時間曲線與數值（出場、擴散環、畫布震動、MP 徽記旋轉、連線流動光點）。
// 純 C++。數值移植自 docs/網頁原型/cpp原型 的 spawnXF／quakeOffset／cubicBezier（網頁原型 CSS keyframes 的對照）。
// 畫面層只需要每一幀問「現在是第幾秒 → 該畫成什麼樣子」，不用知道曲線細節。
// 與 CSS 的差別：這裡沒有「裁切（clip）」，節點出場時的展開效果（如果、使用條件）改用縮放近似，見 SpawnPose 的註解。
#pragma once

#include <string>

namespace SkEd
{
	constexpr float SpawnDuration = 0.85f;
	constexpr float QuakeDuration = 0.42f;
	constexpr float SpinDuration = 1.1f;
	constexpr float RingDuration = 0.9f;
	constexpr float RingDelay = 0.16f;

	// CSS cubic-bezier(x1,y1,x2,y2)：給進度 x（0～1）求 y；兩端回傳 0 與 1
	float CubicBezier(float X1, float Y1, float X2, float Y2, float X);
	float EaseSpawn(float T);   // cubic-bezier(.2,.9,.3,1.15)，會過衝
	float EaseOut(float T);     // cubic-bezier(0,0,.58,1)

	// 一個節點在出場動畫某一刻的姿態：平移（畫布像素）、縮放、旋轉（度；畫面層可忽略）、不透明度
	struct Pose
	{
		float Tx = 0.f, Ty = 0.f;
		float Sx = 1.f, Sy = 1.f;
		float RotDeg = 0.f;
		float Opacity = 1.f;
	};
	// Key：If／Repeat／Branch／Execute／Choice／Require／Energy／Define（其他當 Energy）；T 是 0～1 的進度（已除以 SpawnDuration）
	// 「如果」「使用條件」在 CSS 是裁切展開，這裡用橫向／縱向縮放近似；「分流」以下緣為軸（PivotY 回傳 1），其餘以中心為軸（0.5）。
	Pose SpawnPose(const std::string& Key, float T, float* OutPivotY = nullptr);

	// 連上後畫布震動的位移（畫面像素）；T 為經過秒數，超過 QuakeDuration 回傳 0
	void QuakeOffset(float T, float& OutDx, float& OutDy);

	// 擴散環：第 RingIndex（0 或 1）圈在經過 T 秒時的縮放與不透明度；不在範圍內 bVisible 為 false
	struct RingState { bool bVisible = false; float Scale = 1.f; float Opacity = 0.f; };
	RingState RingAt(float T, int RingIndex);

	// MP 換色時徽記的旋轉與縮放：T 為經過秒數（超過 SpinDuration 回傳 0 度、縮放 1）
	void SpinPose(float T, float& OutRotDeg, float& OutScale);

	// 背景飄散火星（網頁原型約 240 顆，這裡由呼叫端決定顆數）：第 Index 顆在 TimeSeconds 時的位置（畫布內像素）、大小、不透明度。
	// 每顆有固定的起點、上升速度（約 14～106 px/s）、橫向搖擺與壽命（4～16 秒），壽命循環；位置只由 (Index, Time, W, H) 決定。
	struct EmberState
	{
		float X = 0.f, Y = 0.f;
		float Size = 1.f;
		float Alpha = 0.f;
		float TailDx = 0.f, TailDy = 0.f;   // 尾巴末端相對於頭的位移（圓點粒子為 0）
		bool bDot = false;                  // 原型：一半是圓點、一半是帶尾的光絮
	};
	EmberState EmberAt(int Index, float TimeSeconds, float Width, float Height);

	// 沿折線（總長 Length）流動的光點：Phase 為 0～1 的循環相位，回傳距離起點多遠
	float FlowDistance(float Length, float TimeSeconds, float PeriodSeconds, float PhaseOffset);
}
