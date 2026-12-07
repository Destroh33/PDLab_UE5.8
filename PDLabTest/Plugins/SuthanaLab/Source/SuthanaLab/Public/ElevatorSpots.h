#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ElevatorSpots.generated.h"

/** Pure cab queries used by the elevator flow. No ticking, no state. */
UCLASS()
class SUTHANALAB_API UElevatorSpots : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Deepest free point on the cab floor, away from other people and away from the participant. */
	UFUNCTION(BlueprintPure, Category = "Elevator")
	static FVector PickBackSpot(USceneComponent* CabFloor, FVector DoorDirectionWorld, const TArray<FVector>& OccupiedWorld, FVector AvoidLocation, bool bAvoidPlayer, float SpotSpacing = 55.0f, float WallInset = 40.0f, float MinSeparation = 60.0f, float PlayerClearance = 80.0f);

	/** Point on the cab floor at the doorway. DoorDirectionWorld points out of the cab. */
	UFUNCTION(BlueprintPure, Category = "Elevator")
	static FVector DoorFacePoint(USceneComponent* CabFloor, FVector DoorDirectionWorld);

	/**
	 * True when this person should keep leaving: they are closer to the door than the participant,
	 * or the participant is behind them. They steer around the participant instead of waiting.
	 */
	UFUNCTION(BlueprintPure, Category = "Elevator")
	static bool IsAheadOfPlayer(FVector NpcLocation, FVector PlayerFeet, FVector DoorPoint);
};
