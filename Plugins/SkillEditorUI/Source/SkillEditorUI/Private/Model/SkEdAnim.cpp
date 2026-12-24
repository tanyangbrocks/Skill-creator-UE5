#include "SkEdAnim.h"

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
			if (T <= K.front().T) return K.front().P;
			if (T >= K.back().T) return K.back().P;
			for (size_t I = 1; I < K.size(); ++I)
			{
				if (T <= K[I].T)
				{
					const float U = (T - K[I - 1].T) / (K[I].T - K[I - 1].T);
					return Lerp(K[I - 1].P, K[I].P, Ease(U));
				}
			}
			return K.back().P;
		}
	}

	float CubicBezier(float X1, float Y1, float X2, float Y2, float X)
	{
		if (X <= 0.f) return 0.f;
		if (X >= 1.f) return 1.f;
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

	EmberState EmberAt(int Index, float TimeSeconds, float Width, float Height)
	{
		const float Life = 4.f + Hash01(Index, 1) * 12.f;                 // 4～16 秒
		const float Rise = 14.f + Hash01(Index, 2) * 92.f;               // 上升速度 14～106 px/s
		const float Phase0 = Hash01(Index, 3);
		float Phase = TimeSeconds / Life + Phase0;
		Phase -= std::floor(Phase);
		EmberState E;
		const float BaseX = Hash01(Index, 4) * Width;
		const float Sway = std::sin(TimeSeconds * (0.6f + Hash01(Index, 5)) + Hash01(Index, 6) * 6.2831853f) * (8.f + Hash01(Index, 7) * 16.f);
		E.X = BaseX + Sway;
		const float StartY = Height * (0.6f + Hash01(Index, 8) * 0.5f);
		E.Y = StartY - Rise * Phase * Life;
		E.Size = 1.f + Hash01(Index, 9) * 2.f;
		E.Alpha = std::sin(Phase * 3.14159265f) * (0.35f + Hash01(Index, 10) * 0.55f);
		return E;
	}

	float FlowDistance(float Length, float TimeSeconds, float PeriodSeconds, float PhaseOffset)
	{
		if (Length <= 0.f || PeriodSeconds <= 0.f)
		{
			return 0.f;
		}
		float Phase = TimeSeconds / PeriodSeconds + PhaseOffset;
		Phase -= std::floor(Phase);
		return Phase * Length;
	}
}
