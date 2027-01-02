#include "SkEdAnim.h"
#include "DiagLog.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace SkEd
{
	namespace
	{
		struct Key
		{
			float T;
			Pose P;
		};
		Pose Make(float Tx, float Ty, float S, float Rot, float Op)
		{
			Pose P;
			P.Tx = Tx; P.Ty = Ty; P.Sx = S; P.Sy = S; P.RotDeg = Rot; P.Opacity = Op;
			return P;
		}
		Pose Lerp(const Pose& A, const Pose& B, float U)
		{
			auto L = [U](float X, float Y) { return X + (Y - X) * U; };
			Pose R;
			R.Tx = L(A.Tx, B.Tx); R.Ty = L(A.Ty, B.Ty); R.Sx = L(A.Sx, B.Sx); R.Sy = L(A.Sy, B.Sy); R.RotDeg = L(A.RotDeg, B.RotDeg); R.Opacity = L(A.Opacity, B.Opacity);
			return R;
		}
		// 每一段各自套用 easing（與 CSS 相同）
		Pose Eval(const std::vector<Key>& K, float T, float (*Ease)(float))
		{
			if (T <= K.front().T) { SC_EXIT(SkEdExit, "檔案", "T_K_front_T"); return K.front().P; }
			if (T >= K.back().T) { SC_EXIT(SkEdExit, "檔案", "T_K_back_T"); return K.back().P; }
			for (size_t I = 1; I < K.size(); ++I)
			{
				if (T <= K[I].T)
				{
					const float U = (T - K[I - 1].T) / (K[I].T - K[I - 1].T);
					SC_EXIT(SkEdExit, "檔案", "T_K_I_T");
					return Lerp(K[I - 1].P, K[I].P, Ease(U));
				}
			}
			return K.back().P;
		}
	}

	float CubicBezier(float X1, float Y1, float X2, float Y2, float X)
	{
		if (X <= 0.f) { SC_EXIT(SkEdExit, "檔案", "X_0_f"); return 0.f; }
		if (X >= 1.f) { SC_EXIT(SkEdExit, "檔案", "X_1_f"); return 1.f; }
		float Lo = 0.f, Hi = 1.f, U = X;
		for (int I = 0; I < 30; ++I)
		{
			U = (Lo + Hi) / 2.f;
			const float Bx = 3.f * (1.f - U) * (1.f - U) * U * X1 + 3.f * (1.f - U) * U * U * X2 + U * U * U;
			if (Bx < X) Lo = U; else Hi = U;
		}
		return 3.f * (1.f - U) * (1.f - U) * U * Y1 + 3.f * (1.f - U) * U * U * Y2 + U * U * U;
	}

	float EaseSpawn(float T) { return CubicBezier(0.2f, 0.9f, 0.3f, 1.15f, T); }
	float EaseOut(float T) { return CubicBezier(0.f, 0.f, 0.58f, 1.f, T); }

	Pose SpawnPose(const std::string& KeyName, float T, float* OutPivotY)
	{
		float Pivot = 0.5f;
		std::vector<Key> K;
		if (KeyName == "If")
		{
			// CSS：左右由中線展開、55% 達全透明度。近似：橫向縮放 0.05→1，縱向不變
			Pose A = Make(0, 0, 1, 0, 0); A.Sx = 0.05f;
			Pose M = Make(0, 0, 1, 0, 1); M.Sx = 0.6f;
			K = { { 0.f, A }, { 0.55f, M }, { 1.f, Make(0, 0, 1, 0, 1) } };
		}
		else if (KeyName == "Repeat")
		{
			K = { { 0.f, Make(0, 0, 0.15f, -200, 0) }, { 0.7f, Make(0, 0, 1.05f, 10, 1) }, { 1.f, Make(0, 0, 1, 0, 1) } };
		}
		else if (KeyName == "Branch")
		{
			Pivot = 1.f;
			Pose A = Make(0, 0, 1, -45, 0); A.Sy = 0.25f;
			K = { { 0.f, A }, { 1.f, Make(0, 0, 1, 0, 1) } };
		}
		else if (KeyName == "Execute")
		{
			K = { { 0.f, Make(0, -70, 1.12f, 0, 0) }, { 0.5f, Make(0, 8, 1.04f, 0, 1) }, { 1.f, Make(0, 0, 1, 0, 1) } };
		}
		else if (KeyName == "Choice")
		{
			K = { { 0.f, Make(0, 0, 0, 0, 0) }, { 0.6f, Make(0, 0, 1.14f, 0, 1) }, { 1.f, Make(0, 0, 1, 0, 1) } };
		}
		else if (KeyName == "Require")
		{
			// CSS：由上往下展開並位移 -14px。近似：縱向縮放 0.05→1
			Pose A = Make(0, -14, 1, 0, 1); A.Sy = 0.05f;
			K = { { 0.f, A }, { 1.f, Make(0, 0, 1, 0, 1) } };
		}
		else
		{
			K = { { 0.f, Make(0, 34, 0.92f, 0, 0) }, { 1.f, Make(0, 0, 1, 0, 1) } };   // Energy／Define
		}
		if (OutPivotY)
		{
			*OutPivotY = Pivot;
		}
		return Eval(K, T, EaseSpawn);
	}

	void QuakeOffset(float T, float& OutDx, float& OutDy)
	{
		static const float Table[][3] = { { 0, 0, 0 }, { 0.15f, -2.5f, 1.5f }, { 0.30f, 2.5f, -1.5f }, { 0.45f, -1.8f, -1.f }, { 0.60f, 1.8f, 1.2f }, { 0.80f, -0.8f, 0.5f }, { 1, 0, 0 } };
		OutDx = 0.f;
		OutDy = 0.f;
		if (T < 0.f || T >= QuakeDuration)
		{
			SC_EXIT(SkEdExit, "檔案", "T_0_f_T_QuakeDuration");
			return;
		}
		const float U = T / QuakeDuration;
		for (int I = 1; I < 7; ++I)
		{
			if (U <= Table[I][0])
			{
				const float S = (U - Table[I - 1][0]) / (Table[I][0] - Table[I - 1][0]);
				OutDx = Table[I - 1][1] + (Table[I][1] - Table[I - 1][1]) * S;
				OutDy = Table[I - 1][2] + (Table[I][2] - Table[I - 1][2]) * S;
				SC_EXIT(SkEdExit, "檔案", "U_Table_I_0");
				return;
			}
		}
	}

	RingState RingAt(float T, int RingIndex)
	{
		RingState R;
		const float U = (T - static_cast<float>(RingIndex) * RingDelay) / RingDuration;
		if (U < 0.f || U > 1.f)
		{
			SC_EXIT(SkEdExit, "檔案", "U_0_f_U_1_f");
			return R;
		}
		const float E = EaseOut(U);
		R.bVisible = true;
		R.Scale = 0.2f + 1.15f * E;
		R.Opacity = 1.f - E;
		return R;
	}

	void SpinPose(float T, float& OutRotDeg, float& OutScale)
	{
		OutRotDeg = 0.f;
		OutScale = 1.f;
		if (T < 0.f || T >= SpinDuration)
		{
			SC_EXIT(SkEdExit, "檔案", "T_0_f_T_SpinDuration");
			return;
		}
		const float U = T / SpinDuration;
		// 1.1s：旋轉 0→360°(45%)→720°、縮放 1→1.35→1，cubic-bezier(.3,.9,.3,1)
		struct K { float T, Rot, Scale; };
		static const K Keys[] = { { 0.f, 0.f, 1.f }, { 0.45f, 360.f, 1.35f }, { 1.f, 720.f, 1.f } };
		for (int I = 1; I < 3; ++I)
		{
			if (U <= Keys[I].T)
			{
				const float S = CubicBezier(0.3f, 0.9f, 0.3f, 1.f, (U - Keys[I - 1].T) / (Keys[I].T - Keys[I - 1].T));
				OutRotDeg = Keys[I - 1].Rot + (Keys[I].Rot - Keys[I - 1].Rot) * S;
				OutScale = Keys[I - 1].Scale + (Keys[I].Scale - Keys[I - 1].Scale) * S;
				SC_EXIT(SkEdExit, "檔案", "U_Keys_I_T");
				return;
			}
		}
	}

	namespace
	{
		// 0～1 的雜湊亂數：同一個 (Index, Salt) 永遠同一個值
		float Hash01(int Index, int Salt)
		{
			unsigned X = static_cast<unsigned>(Index) * 374761393u + static_cast<unsigned>(Salt) * 668265263u;
			X = (X ^ (X >> 13)) * 1274126177u;
			X ^= X >> 16;
			return static_cast<float>(X & 0xFFFFFFu) / static_cast<float>(0x1000000u);
		}
	}

	// 原型 1176～1195 的白色火星：一半圓點、一半帶尾；上飄、左右擺動、淡入淡出。
	// 原型是逐幀積分（亂數起始），這裡改成「每顆每個週期用雜湊決定參數、位置用解析式算」，同一顆同一刻位置固定，方便測試。
	EmberState EmberAt(int Index, float TimeSeconds, float Width, float Height)
	{
		const float Max = (Hash01(Index, 21) < 0.5f) ? 7.f + Hash01(Index, 22) * 9.f : 4.f + Hash01(Index, 23) * 7.f;   // 週期（原型 life 上限）
		const float Offset = Hash01(Index, 24) * Max;
		const float Shifted = TimeSeconds + Offset;
		const int Cycle = static_cast<int>(std::floor(Shifted / Max));
		const float Life = Shifted - static_cast<float>(Cycle) * Max;
		const int Seed = Index * 977 + Cycle * 131;
		const bool bDot = Hash01(Index, 25) < 0.5f;
		const bool bBig = Hash01(Index, 26) < 0.18f;
		const float R = bDot ? 0.9f + Hash01(Seed, 1) * 3.f : (bBig ? 1.5f + Hash01(Seed, 1) * 1.6f : 0.5f + Hash01(Seed, 1) * 1.1f);
		const float Vx = bDot ? 8.f + Hash01(Seed, 2) * 22.f : 18.f + Hash01(Seed, 2) * 46.f;
		const float Vy = bDot ? -(14.f + Hash01(Seed, 3) * 34.f) : -(26.f + Hash01(Seed, 3) * 80.f);
		const float Sw = bDot ? 6.f + Hash01(Seed, 4) * 16.f : 10.f + Hash01(Seed, 4) * 30.f;
		const float Ph0 = Hash01(Seed, 5) * 6.2831853f;
		const float A = bDot ? 0.4f + Hash01(Seed, 6) * 0.6f : 0.55f + Hash01(Seed, 6) * 0.45f;
		const float Tail = bDot ? 0.f : 0.05f + Hash01(Seed, 7) * 0.07f;
		const float X0 = Hash01(Seed, 8) * Width * 1.15f - Width * 0.1f;
		const float Y0 = Cycle == 0 ? Height * (1.f - std::pow(Hash01(Seed, 9), 0.6f) * 1.05f) : Height + 8.f + Hash01(Seed, 9) * 60.f;
		const float Ph = Ph0 + 2.2f * Life;
		EmberState E;
		E.bDot = bDot;
		E.X = X0 + Vx * Life + Sw * (std::cos(Ph0) - std::cos(Ph)) / 2.2f;
		E.Y = Y0 + Vy * Life + Sw * 0.3f * (std::sin(0.7f * Ph) - std::sin(0.7f * Ph0)) / 1.54f;
		const float Fade = std::min(1.f, std::min(Life / 0.6f, (Max - Life) / 1.8f)) * (0.7f + 0.3f * std::sin(Ph * 4.f + static_cast<float>(Index)));
		E.Alpha = std::max(0.f, std::min(1.f, A * Fade));
		E.Size = R;
		const float CurVx = Vx + std::sin(Ph) * Sw;
		const float CurVy = Vy + std::cos(Ph * 0.7f) * Sw * 0.3f;
		E.TailDx = -CurVx * Tail;
		E.TailDy = -CurVy * Tail;
		return E;
	}

	float FlowDistance(float Length, float TimeSeconds, float PeriodSeconds, float PhaseOffset)
	{
		if (Length <= 0.f || PeriodSeconds <= 0.f)
		{
			SC_EXIT(SkEdExit, "檔案", "Length_0_f_PeriodSeconds_0_f");
			return 0.f;
		}
		float Phase = TimeSeconds / PeriodSeconds + PhaseOffset;
		Phase -= std::floor(Phase);
		return Phase * Length;
	}
}
