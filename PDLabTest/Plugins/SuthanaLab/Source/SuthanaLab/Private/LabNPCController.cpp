#include "LabNPCController.h"
#include "ElevatorSpots.h"
#include "PlayerNavPresenceComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Navigation/CrowdFollowingComponent.h"

ALabNPCController::ALabNPCController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
}

void ALabNPCController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	presence = UPlayerNavPresenceComponent::FindOrAddToPlayer(this);

	if (ACharacter* NpcCharacter = Cast<ACharacter>(InPawn))
	{
		NpcCharacter->bUseControllerRotationYaw = false;
		if (UCharacterMovementComponent* Move = NpcCharacter->GetCharacterMovement())
		{
			Move->bOrientRotationToMovement = true;
			Move->bUseControllerDesiredRotation = false;
			Move->RotationRate = FRotator(0.0f, 360.0f, 0.0f);
			Move->MaxAcceleration = FMath::Max(Move->MaxAcceleration, 700.0f);
			Move->BrakingDecelerationWalking = FMath::Max(Move->BrakingDecelerationWalking, 900.0f);
			if (Move->MaxWalkSpeed < 10.0f)
			{
				Move->MaxWalkSpeed = 120.0f;
			}
		}
	}
}

void ALabNPCController::SetRoleLeaver()
{
	bExitOnNextOpen = true;
	state = ELabNPCState::Wait;
	bHasGoal = false;
	SetCrowdActive(false);
}

void ALabNPCController::SetRoleBoarder()
{
	bExitOnNextOpen = false;
	state = ELabNPCState::Wait;
	bHasGoal = false;
	boardedFloor = INDEX_NONE;
	SetCrowdActive(false);
}

void ALabNPCController::NotifyActive(bool bVisible, bool bInside)
{
	if (!bVisible)
	{
		bVisibleLast = false;
		if (state == ELabNPCState::Wait || state == ELabNPCState::Idle)
		{
			state = ELabNPCState::Idle;
			bExitOnNextOpen = false;
			bHasGoal = false;
		}
		return;
	}
	if (bVisibleLast)
	{
		return;
	}
	bVisibleLast = true;
	if (state == ELabNPCState::Idle || state == ELabNPCState::Wait)
	{
		if (bInside)
		{
			SetRoleLeaver();
		}
		else
		{
			SetRoleBoarder();
		}
	}
}

void ALabNPCController::BeginExit(const FVector& ExitPoint)
{
	if (!GetPawn() || GetPawn()->IsHidden())
	{
		return;
	}
	DetachFromCab();
	bExitOnNextOpen = false;
	bSidestepping = false;
	state = ELabNPCState::Exit;
	resumeGoal = ExitPoint;
	SetCrowdActive(true);
	IssueMove(ExitPoint);
}

void ALabNPCController::BeginBoard(const FVector& Spot)
{
	if (!GetPawn() || GetPawn()->IsHidden())
	{
		return;
	}
	DetachFromCab();
	bSidestepping = false;
	state = ELabNPCState::Board;
	resumeGoal = Spot;
	SetCrowdActive(true);
	IssueMove(Spot);
}

void ALabNPCController::NotifyFloor(int32 Floor, bool bOpen, USceneComponent* InCabFloor, const FVector& DoorDirectionWorld)
{
	lastFloor = Floor;
	bDoorsOpen = bOpen;
	cabFloor = InCabFloor;
	if (!DoorDirectionWorld.IsNearlyZero())
	{
		doorDirection = DoorDirectionWorld.GetSafeNormal2D();
	}
	if (state == ELabNPCState::Ride && !bOpen)
	{
		AttachToCab();
		SetCrowdActive(false);
	}
}

bool ALabNPCController::IsInDoorway(const FVector& Door, float Radius) const
{
	const APawn* Npc = GetPawn();
	if (!Npc)
	{
		return false;
	}
	if (state != ELabNPCState::Board && state != ELabNPCState::Exit)
	{
		return false;
	}
	return FVector::Dist2D(Npc->GetActorLocation(), Door) <= Radius;
}

void ALabNPCController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	shuffleCooldown = FMath::Max(0.0f, shuffleCooldown - DeltaSeconds);

	if (state == ELabNPCState::Board || state == ELabNPCState::Exit || state == ELabNPCState::WalkAway)
	{
		UpdateBlocked(DeltaSeconds);
	}

	if (state == ELabNPCState::Ride && bDoorsOpen && shuffleCooldown <= 0.0f && presence.IsValid() && cabFloor.IsValid())
	{
		const FVector Feet = presence->GetFeetLocation();
		if (FVector::Dist2D(GetPawn()->GetActorLocation(), Feet) < 70.0f)
		{
			TArray<FVector> Occupied;
			Occupied.Add(GetPawn()->GetActorLocation());
			const FVector Spot = UElevatorSpots::PickBackSpot(cabFloor.Get(), doorDirection, Occupied, Feet, true);
			shuffleCooldown = 2.0f;
			BeginBoard(Spot);
		}
	}
}

void ALabNPCController::UpdateBlocked(float DeltaSeconds)
{
	APawn* Npc = GetPawn();
	if (!Npc || !presence.IsValid() || !bHasGoal)
	{
		blockTime = 0.0f;
		return;
	}

	const FVector Loc = Npc->GetActorLocation();
	const FVector PlayerFeet = presence->GetFeetLocation();
	if (UElevatorSpots::IsAheadOfPlayer(Loc, PlayerFeet, doorPoint))
	{
		blockTime = 0.0f;
		if (bSidestepping)
		{
			bSidestepping = false;
			IssueMove(resumeGoal);
		}
		return;
	}

	const FVector ToPlayer = (PlayerFeet - Loc).GetSafeNormal2D();
	const bool InFront = FVector::DotProduct(Npc->GetActorForwardVector().GetSafeNormal2D(), ToPlayer) > 0.35f;
	const bool Close = FVector::Dist2D(Loc, PlayerFeet) < 90.0f;
	if (!(InFront && Close))
	{
		blockTime = 0.0f;
		return;
	}

	blockTime += DeltaSeconds;
	if (blockTime < 0.35f || bSidestepping)
	{
		return;
	}

	const FVector Side(-ToPlayer.Y, ToPlayer.X, 0.0f);
	bSidestepping = true;
	blockTime = 0.0f;
	IssueMove(Loc + Side * 120.0f);
}

FPathFollowingRequestResult ALabNPCController::MoveTo(const FAIMoveRequest& MoveRequest, FNavPathSharedPtr* OutPath)
{
	if (!bInternalMove)
	{
		return FPathFollowingRequestResult();
	}
	return Super::MoveTo(MoveRequest, OutPath);
}

void ALabNPCController::StopMovement()
{
	if (!bInternalMove)
	{
		return;
	}
	Super::StopMovement();
}

void ALabNPCController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	Super::OnMoveCompleted(RequestID, Result);
	if (!Result.IsSuccess())
	{
		if (bSidestepping)
		{
			bSidestepping = false;
			IssueMove(resumeGoal);
		}
		return;
	}

	if (bSidestepping)
	{
		bSidestepping = false;
		IssueMove(resumeGoal);
		return;
	}

	if (state == ELabNPCState::Board)
	{
		EnterRide();
	}
	else if (state == ELabNPCState::Exit || state == ELabNPCState::WalkAway)
	{
		state = ELabNPCState::Idle;
		bHasGoal = false;
		SetCrowdActive(false);
	}
}

void ALabNPCController::EnterRide()
{
	state = ELabNPCState::Ride;
	bHasGoal = false;
	bExitOnNextOpen = false;
	boardedFloor = lastFloor;
	SetCrowdActive(false);
	if (!bDoorsOpen)
	{
		AttachToCab();
	}
}

void ALabNPCController::AttachToCab()
{
	APawn* Npc = GetPawn();
	if (!Npc || !cabFloor.IsValid() || !Npc->GetRootComponent())
	{
		return;
	}
	if (Npc->GetRootComponent()->GetAttachParent() == cabFloor.Get())
	{
		return;
	}
	Npc->AttachToComponent(cabFloor.Get(), FAttachmentTransformRules::KeepWorldTransform);
}

void ALabNPCController::DetachFromCab()
{
	if (APawn* Npc = GetPawn())
	{
		if (Npc->GetRootComponent() && Npc->GetRootComponent()->GetAttachParent())
		{
			Npc->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		}
	}
}

void ALabNPCController::IssueMove(const FVector& Goal)
{
	currentGoal = Goal;
	if (!bSidestepping)
	{
		resumeGoal = Goal;
	}
	bHasGoal = true;
	bInternalMove = true;
	StopMovement();
	MoveToLocation(Goal, 45.0f, true, true, false, true, nullptr, true);
	bInternalMove = false;
}

void ALabNPCController::SetCrowdActive(bool bActive)
{
	if (UCrowdFollowingComponent* Crowd = GetCrowdFollowingComponent())
	{
		Crowd->SetCrowdSimulationState(bActive ? ECrowdSimulationState::Enabled : ECrowdSimulationState::ObstacleOnly);
	}
}
