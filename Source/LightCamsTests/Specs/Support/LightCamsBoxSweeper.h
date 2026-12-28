// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsTypes.h"

namespace LightCamsTest
{
	/** Boxes standing on the XY plane, endless in Z: exact sphere sweeps against their rounded outline. */
	class FBoxSweeper final : public ILightCamsSweeper
	{
	public:
		TArray<FBox2D> Boxes;

		virtual bool Sweep(const FLightCamsSweepRequest& Request, FLightCamsSweepHit& OutHit) override
		{
			const FVector2D Start(Request.Start);
			const FVector2D Delta = FVector2D(Request.End) - Start;
			double Best = TNumericLimits<double>::Max();
			for (const FBox2D& Box : Boxes) { Best = FMath::Min(Best, Hit(Box, Start, Delta, Request.Radius)); }
			if (Best > 1.0) return false;
			OutHit.Time = static_cast<float>(Best);
			OutHit.Location = FMath::Lerp(Request.Start, Request.End, Best);
			return true;
		}

	private:
		/** First time in [0, 1] a circle of Radius moving by Delta from Start touches Box; above 1 when it never does. */
		static double Hit(const FBox2D& Box, const FVector2D& Start, const FVector2D& Delta, double Radius)
		{
			const FVector2D Clamped(FMath::Clamp(Start.X, Box.Min.X, Box.Max.X), FMath::Clamp(Start.Y, Box.Min.Y, Box.Max.Y));
			if (FVector2D::DistSquared(Clamped, Start) <= Radius * Radius) return 0.0;
			double Best = 2.0;
			// The box grown along one axis at a time, then the four corner circles: together its rounded outline.
			for (int32 Axis = 0; Axis < 2; ++Axis)
			{
				FVector2D Min = Box.Min, Max = Box.Max;
				Min[Axis] -= Radius;
				Max[Axis] += Radius;
				Best = FMath::Min(Best, Slab(Min, Max, Start, Delta));
			}
			for (const FVector2D& Corner : { Box.Min, Box.Max, FVector2D(Box.Min.X, Box.Max.Y), FVector2D(Box.Max.X, Box.Min.Y) })
			{
				const FVector2D Offset = Start - Corner;
				const double A = Delta.SizeSquared();
				const double B = 2.0 * FVector2D::DotProduct(Offset, Delta);
				const double C = Offset.SizeSquared() - Radius * Radius;
				const double Disc = B * B - 4.0 * A * C;
				if (A <= 0.0 || Disc < 0.0) continue;
				const double T = (-B - FMath::Sqrt(Disc)) / (2.0 * A);
				if (T >= 0.0 && T <= 1.0) Best = FMath::Min(Best, T);
			}
			return Best;
		}

		static double Slab(const FVector2D& Min, const FVector2D& Max, const FVector2D& Start, const FVector2D& Delta)
		{
			double Enter = 0.0, Leave = 1.0;
			for (int32 Axis = 0; Axis < 2; ++Axis)
			{
				if (FMath::IsNearlyZero(Delta[Axis]))
				{
					if (Start[Axis] < Min[Axis] || Start[Axis] > Max[Axis]) return 2.0;
					continue;
				}
				double A = (Min[Axis] - Start[Axis]) / Delta[Axis];
				double B = (Max[Axis] - Start[Axis]) / Delta[Axis];
				if (A > B) Swap(A, B);
				Enter = FMath::Max(Enter, A);
				Leave = FMath::Min(Leave, B);
				if (Enter > Leave) return 2.0;
			}
			return Enter;
		}
	};
}
