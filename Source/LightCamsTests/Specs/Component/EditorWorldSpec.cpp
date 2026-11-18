// Copyright (c) 2026 Aleksandr Kardakov. Licensed under the MIT License. See LICENSE.

#include "Misc/AutomationTest.h"
#if WITH_AUTOMATION_TESTS
#include "CQTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "Support/LightCamsTestHelpers.h"

TEST_CLASS_WITH_FLAGS(FLightCamsEditorWorldSpec, "LightCams.Component.EditorWorld",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
{
	/** LCR-4: the editor's camera preview of a placed pawn asks for its view; the instance in the level must not change. */
	TEST_METHOD(AViewOutsideAGameWorldLeavesThePlacedComponentAlone)
	{
		const FName Name = MakeUniqueObjectName(nullptr, UWorld::StaticClass(), TEXT("LightCamsEditorWorldSpec"), EUniqueObjectNameOptions::GloballyUnique);
		FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::EditorPreview);
		UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false, Name, GetTransientPackage());
		World->AddToRoot();
		WorldContext.SetCurrentWorld(World);
		ON_SCOPE_EXIT
		{
			World->DestroyWorld(true);
			GEngine->DestroyWorldContext(World);
			World->RemoveFromRoot();
		};
		ASSERT_THAT(IsFalse(World->IsGameWorld()));
		APawn* Pawn = World->SpawnActor<APawn>();
		ASSERT_THAT(IsNotNull(Pawn));
		USceneComponent* Root = NewObject<USceneComponent>(Pawn);
		Pawn->SetRootComponent(Root);
		Root->RegisterComponent();
		ULightCamsTestComponent* Component = NewObject<ULightCamsTestComponent>(Pawn);
		Component->SetupAttachment(Root);
		Component->SetRelativeLocation(FVector(-300.0, 0.0, 100.0));
		Component->FieldOfView = 70.0f;
		Pawn->AddInstanceComponent(Component);
		Component->RegisterComponent();
		ULightCamsModeAsset* Mode = LightCamsTest::MakeMode(5000.0f);
		Component->SetRig(LightCamsTest::MakeRig(Mode));

		FMinimalViewInfo View;
		Component->FrameView(1.0f / 60.0f, View);
		ASSERT_THAT(IsTrue(Component->GetRelativeLocation().Equals(FVector(-300.0, 0.0, 100.0)),
			*FString::Printf(TEXT("the preview moved the placed component to %s"), *Component->GetRelativeLocation().ToString())));
		ASSERT_THAT(IsTrue(FMath::IsNearlyEqual(Component->FieldOfView, 70.0f)));
		// The preview shows the authored camera.
		ASSERT_THAT(IsTrue(View.Location.Equals(Component->GetComponentLocation(), 0.01)));
		ASSERT_THAT(AreEqual(static_cast<uint64>(0), Component->GetLastEvaluationFrame()));
	}
};

#endif
