// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "LightCamsRuntime.h"

namespace LightCamsRuntimePrivate
{
	/** Two hand-over capable stages with the same state type and key are the same identity. */
	inline bool SameHandOverIdentity(const FLightCamsStage& A, const FLightCamsStage& B)
	{
		return A.SupportsHandOver() && B.SupportsHandOver()
			&& A.GetStateType() == B.GetStateType()
			&& A.GetHandOverKey() == B.GetHandOverKey();
	}
}
