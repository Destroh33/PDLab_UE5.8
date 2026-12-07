#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LabNPCSubsystem.generated.h"

class ALabNPCController;
class USceneComponent;

/**
 * Runs only on ElevatorPeople_V5.
 * Reads the elevator and the pawn the options menu already drives, and tells
 * the existing crowd pawns when to board or leave. Player controls are untouched.
 */
UCLASS()
class SUTHANALAB_API ULabNPCSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableInEditor() const override { return false; }

private:
	struct FRelease
	{
		TWeakObjectPtr<ALabNPCController> Controller;
		float TimeLeft = 0.0f;
		bool bExit = false;
		FVector Goal = FVector::ZeroVector;
	};

	struct FCrowdWatch
	{
		FVector Origin = FVector::ZeroVector;
		bool bHasOrigin = false;
		bool bConverted = false;
		bool bAvoidanceSet = false;
		bool bClassified = false;
		bool bStartedInside = false;
		bool bPinned = false;
		bool bLetExit = false;
		bool bHasSpot = false;
		bool bHasLastScript = false;
		bool bRidingCab = false;
		bool bHasCabPose = false;
		float PinAlpha = 0.0f;
		float PinCabZ = 0.0f;
		FVector LocalSpot = FVector::ZeroVector;
		FVector LastScript = FVector::ZeroVector;
		FTransform CabPose = FTransform::Identity;
	};

	void RefreshSettings();
	void AssistCrowds(float DeltaTime);

	bool IsV5Map() const;
	void BindElevator();
	void ConvertCrowds();
	void TakeOver(APawn* Pawn);
	void PollDoors(float DeltaTime);
	void ScheduleOpen();
	void Seal();
	void ApplyHold();
	USceneComponent* ResolveCabFloor() const;
	FVector ResolveDoorDirection(USceneComponent* CabFloor) const;
	float ReadStagger() const;
	bool ReadBool(UObject* Object, FName Name, bool DefaultValue) const;
	int32 ReadInt(UObject* Object, FName Name, int32 DefaultValue) const;
	void WriteBool(UObject* Object, FName Name, bool Value) const;

	TWeakObjectPtr<UActorComponent> elevator;
	TWeakObjectPtr<APawn> playerPawn;
	TArray<FRelease> pending;
	TMap<TWeakObjectPtr<APawn>, FCrowdWatch> watched;
	bool bSawClosed = true;
	bool bDoorsOpen = false;
	bool bSealed = false;
	bool bCloseRequested = false;
	bool bPlayerWasInside = false;
	int32 floor = 0;
	int32 startFloor = INDEX_NONE;
	float pollTime = 0.0f;
	bool bLoggedHud = false;
};
