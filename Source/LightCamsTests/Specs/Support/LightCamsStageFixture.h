// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#pragma once

#include "Components/ActorTestSpawner.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LightCamsRuntime.h"

namespace LightCamsTest
{
	/** A transient-world character plus the context a stage reads. Nothing ticks; stages are called directly. */
	struct FStageFixture
	{
		FActorTestSpawner Spawner;
		ACharacter& Character;
		FLightCamsContext Context;

		FStageFixture()
			: Character(Spawner.SpawnActor<ACharacter>())
		{
			Character.SetActorLocation(FVector(100.0, 200.0, 300.0));
			Context.Target = &Character;
			Context.DeltaTime = 1.0f / 60.0f;
		}

		void SetCrouched(bool bCrouched)
		{
			UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
			Movement->NavAgentProps.bCanCrouch = true;
			Movement->SetMovementMode(MOVE_Walking);
			if (bCrouched) { Movement->Crouch(); } else { Movement->UnCrouch(); }
		}

		const ACharacter& Default() const { return *Character.GetClass()->GetDefaultObject<ACharacter>(); }
	};
}
