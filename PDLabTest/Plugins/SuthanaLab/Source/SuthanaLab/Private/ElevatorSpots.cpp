#include "ElevatorSpots.h"
#include "NavigationSystem.h"
#include "Components/SceneComponent.h"

namespace
{
	FVector Flat(const FVector& V)
	{
		return FVector(V.X, V.Y, 0.0f);
	}

	bool LocalFloorBox(USceneComponent* CabFloor, FVector& OutMin, FVector& OutMax)
	{
	if (!CabFloor)
	{
		return false;
	}
	const FBoxSphereBounds Bounds = CabFloor->CalcLocalBounds();
		OutMin = Bounds.Origin - Bounds.BoxExtent;
		OutMax = Bounds.Origin + Bounds.BoxExtent;
		return !(OutMax - OutMin).IsNearlyZero();
	}
}

FVector UElevatorSpots::DoorFacePoint(USceneComponent* CabFloor, FVector DoorDirectionWorld)
{
	FVector Min, Max;
	if (!LocalFloorBox(CabFloor, Min, Max))
	{
		return CabFloor ? CabFloor->GetComponentLocation() : FVector::ZeroVector;
	}

	const FTransform T = CabFloor->GetComponentTransform();
	FVector DoorLocal = T.InverseTransformVectorNoScale(Flat(DoorDirectionWorld)).GetSafeNormal2D();
	if (DoorLocal.IsNearlyZero())
	{
		DoorLocal = FVector(1, 0, 0);
	}

	const FVector Center = (Min + Max) * 0.5f;
	const FVector Extent = (Max - Min) * 0.5f;
	const float Along = FMath::Abs(DoorLocal.X) * Extent.X + FMath::Abs(DoorLocal.Y) * Extent.Y;
	FVector Local = Center + DoorLocal * Along;
	Local.Z = Min.Z;
	return T.TransformPosition(Local);
}

FVector UElevatorSpots::PickBackSpot(USceneComponent* CabFloor, FVector DoorDirectionWorld, const TArray<FVector>& OccupiedWorld, FVector AvoidLocation, bool bAvoidPlayer, float SpotSpacing, float WallInset, float MinSeparation, float PlayerClearance)
{
	FVector Min, Max;
	if (!LocalFloorBox(CabFloor, Min, Max))
	{
		return CabFloor ? CabFloor->GetComponentLocation() : FVector::ZeroVector;
	}

	const FTransform T = CabFloor->GetComponentTransform();
	const FVector Scale = T.GetScale3D().GetAbs().ComponentMax(FVector(KINDA_SMALL_NUMBER));
	FVector DoorLocal = T.InverseTransformVectorNoScale(Flat(DoorDirectionWorld)).GetSafeNormal2D();
	if (DoorLocal.IsNearlyZero())
	{
		DoorLocal = FVector(1, 0, 0);
	}

	const float StepX = FMath::Max(SpotSpacing / Scale.X, 1.0f);
	const float StepY = FMath::Max(SpotSpacing / Scale.Y, 1.0f);
	const float InsetX = WallInset / Scale.X;
	const float InsetY = WallInset / Scale.Y;
	const float MinX = Min.X + InsetX;
	const float MaxX = Max.X - InsetX;
	const float MinY = Min.Y + InsetY;
	const float MaxY = Max.Y - InsetY;
	const FVector Center = (Min + Max) * 0.5f;

	float BestScore = -FLT_MAX;
	FVector BestLocal(Center.X, Center.Y, Min.Z);

	for (float X = MinX; X <= MaxX + KINDA_SMALL_NUMBER; X += StepX)
	{
		for (float Y = MinY; Y <= MaxY + KINDA_SMALL_NUMBER; Y += StepY)
		{
			const FVector Local(X, Y, Min.Z);
			const FVector World = T.TransformPosition(Local);
			const FVector Offset = FVector((Local.X - Center.X) * Scale.X, (Local.Y - Center.Y) * Scale.Y, 0.0f);
			// Door direction points out. Positive depth is toward the back wall.
			const float Depth = -(Offset.X * DoorLocal.X + Offset.Y * DoorLocal.Y);

			float Penalty = 0.0f;
			for (const FVector& Other : OccupiedWorld)
			{
				const float Dist = FVector::Dist2D(World, Other);
				if (Dist < MinSeparation)
				{
					Penalty += 1000.0f * (1.0f - Dist / MinSeparation) + 200.0f;
				}
			}
			if (bAvoidPlayer)
			{
				const float Dist = FVector::Dist2D(World, AvoidLocation);
				if (Dist < PlayerClearance)
				{
					Penalty += 500.0f * (1.0f - Dist / PlayerClearance) + 100.0f;
				}
			}

			const float Score = Depth - Penalty;
			if (Score > BestScore)
			{
				BestScore = Score;
				BestLocal = Local;
			}
		}
	}

	FVector Spot = T.TransformPosition(BestLocal);
	if (UWorld* World = CabFloor->GetWorld())
	{
		if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			FNavLocation Projected;
			if (Nav->ProjectPointToNavigation(Spot, Projected, FVector(40.0f, 40.0f, 160.0f)))
			{
				Spot = Projected.Location;
			}
		}
	}
	return Spot;
}

bool UElevatorSpots::IsAheadOfPlayer(FVector NpcLocation, FVector PlayerFeet, FVector DoorPoint)
{
	if (!FMath::IsFinite(PlayerFeet.X) || PlayerFeet.ContainsNaN())
	{
		return true;
	}

	const float NpcToDoor = FVector::Dist2D(NpcLocation, DoorPoint);
	const float PlayerToDoor = FVector::Dist2D(PlayerFeet, DoorPoint);
	if (NpcToDoor + 20.0f < PlayerToDoor)
	{
		return true;
	}

	const FVector ToDoor = Flat(DoorPoint - NpcLocation).GetSafeNormal();
	const FVector ToPlayer = Flat(PlayerFeet - NpcLocation).GetSafeNormal();
	// Participant is behind this person relative to the door.
	return FVector::DotProduct(ToDoor, ToPlayer) < 0.0f;
}
