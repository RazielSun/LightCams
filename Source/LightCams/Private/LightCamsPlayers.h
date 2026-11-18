// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"

namespace LightCamsPlayers
{
	/**
	 * A player on this machine: a local controller that a local player owns. IsLocalController alone differs between
	 * engine versions without a net driver: 5.6 calls every controller of a standalone world local (one spawned by code,
	 * nobody's), 5.7 and later ask for a local player. Cameras are for the players on this machine either way.
	 */
	inline bool IsLocalPlayer(const AController* Controller)
	{
		const APlayerController* Player = Cast<APlayerController>(Controller);
		return Player && Player->IsLocalController() && Player->GetLocalPlayer() != nullptr;
	}
}
