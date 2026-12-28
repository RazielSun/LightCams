// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "CoreMinimal.h"

/**
 * The one critically damped spring every stage and solver steps: the exact closed form of x'' = -2w x' - w^2 x, so
 * the motion does not depend on how frames split the time.
 */
namespace LightCamsSpring
{
	/** w t at which a step from rest has covered half its way: (1 + u) e^-u = 0.5. */
	inline constexpr double HalfWay = 1.678346990016661;
	/** w t at which a step from rest has covered 95 % of its way: (1 + u) e^-u = 0.05. */
	inline constexpr double NinetyFivePercent = 4.743864518;

	/** Moves Position toward Target over Dt seconds at natural frequency Omega (rad/s); Velocity is its rate. */
	template <typename T>
	void Step(T& Position, T& Velocity, const T Target, const double Omega, const double Dt)
	{
		const double Offset = static_cast<double>(Position) - static_cast<double>(Target);
		const double Rate = static_cast<double>(Velocity);
		const double Decay = FMath::Exp(-Omega * Dt);
		const double Carry = Rate + Omega * Offset;
		Position = static_cast<T>(static_cast<double>(Target) + Decay * (Offset + Carry * Dt));
		Velocity = static_cast<T>(Decay * (Rate - Omega * Carry * Dt));
	}
}
