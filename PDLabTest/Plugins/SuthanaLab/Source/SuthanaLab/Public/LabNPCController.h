#pragma once

#include "CoreMinimal.h"
#include "CrowdAIController.h"
#include "LabNPCController.generated.h"

class UPlayerNavPresenceComponent;
class USceneComponent;

UENUM(BlueprintType)
enum class ELabNPCState : uint8
{
	Idle,
	Wait,
	Board,
	Ride,
	Exit,
	WalkAway
};

/**
 * Navmesh mover for one elevator NPC.
 * Detour crowd steering stays on while the pawn is walking. This controller
 * does not stop the pawn just because the participant is close.
 */
UCLASS()
class SUTHANALAB_API ALabNPCController : public ACrowdAIController
{
	GENERATED_BODY()

public:
	ALabNPCController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UFUNCTION(BlueprintPure, Category = "LabNPC") ELabNPCState GetLabState() const { return state; }

	/** Standing inside at the start of the leg. Leaves the next time the doors are open. */
	void SetRoleLeaver();
	/** Waiting outside. Boards when the flow says the cab is clear. */
	void SetRoleBoarder();

	void BeginExit(const FVector& ExitPoint);
	void BeginBoard(const FVector& Spot);
	void NotifyFloor(int32 Floor, bool bDoorsOpen, USceneComponent* CabFloor, const FVector& DoorDirectionWorld);
	void SetDoorPoint(const FVector& InDoorPoint) { doorPoint = InDoorPoint; }
	/** Hidden pawns drop a wait role. Becoming visible again takes leaver or boarder from where they stand. */
	void NotifyActive(bool bVisible, bool bInside);

	bool WantsExitOnOpen() const { return bExitOnNextOpen && state == ELabNPCState::Wait; }
	bool IsRiding() const { return state == ELabNPCState::Ride; }
	bool IsInDoorway(const FVector& Door, float Radius) const;
	int32 GetBoardedFloor() const { return boardedFloor; }

	virtual void Tick(float DeltaSeconds) override;
	virtual FPathFollowingRequestResult MoveTo(const FAIMoveRequest& MoveRequest, FNavPathSharedPtr* OutPath = nullptr) override;
	virtual void StopMovement() override;
	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

protected:
	virtual void OnPossess(APawn* InPawn) override;

private:
	void IssueMove(const FVector& Goal);
	void SetCrowdActive(bool bActive);
	void EnterRide();
	void AttachToCab();
	void DetachFromCab();
	void UpdateBlocked(float DeltaSeconds);

	ELabNPCState state = ELabNPCState::Idle;
	FVector currentGoal = FVector::ZeroVector;
	FVector resumeGoal = FVector::ZeroVector;
	FVector doorPoint = FVector::ZeroVector;
	FVector doorDirection = FVector(1, 0, 0);
	TWeakObjectPtr<USceneComponent> cabFloor;
	TWeakObjectPtr<UPlayerNavPresenceComponent> presence;

	int32 boardedFloor = INDEX_NONE;
	int32 lastFloor = INDEX_NONE;
	bool bExitOnNextOpen = false;
	bool bHasGoal = false;
	bool bInternalMove = false;
	bool bSidestepping = false;
	bool bDoorsOpen = false;
	bool bVisibleLast = false;
	float blockTime = 0.0f;
	float shuffleCooldown = 0.0f;
};
