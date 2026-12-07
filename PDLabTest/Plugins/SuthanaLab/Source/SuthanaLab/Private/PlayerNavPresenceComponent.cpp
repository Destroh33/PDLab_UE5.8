#include "PlayerNavPresenceComponent.h"
#include "PlayerNavObstacle.h"
#include "Navigation/CrowdManager.h"
#include "Camera/CameraComponent.h"
#include "Kismet/GameplayStatics.h"

UPlayerNavPresenceComponent::UPlayerNavPresenceComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

UPlayerNavPresenceComponent* UPlayerNavPresenceComponent::FindOrAddToPlayer(const UObject* WorldContextObject)
{
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(WorldContextObject, 0);
	if (!PlayerPawn)
	{
		return nullptr;
	}
	if (UPlayerNavPresenceComponent* Existing = PlayerPawn->FindComponentByClass<UPlayerNavPresenceComponent>())
	{
		return Existing;
	}
	UPlayerNavPresenceComponent* Added = NewObject<UPlayerNavPresenceComponent>(PlayerPawn, TEXT("PlayerNavPresence"));
	PlayerPawn->AddInstanceComponent(Added);
	Added->RegisterComponent();
	return Added;
}

void UPlayerNavPresenceComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!trackedComponent)
	{
		trackedComponent = GetOwner()->FindComponentByClass<UCameraComponent>();
	}
	UpdateTracking(0.0f);

	if (registerAsCrowdAgent)
	{
		if (UCrowdManager* CrowdManager = UCrowdManager::GetCurrent(this))
		{
			CrowdManager->RegisterAgent(this);
			crowdRegistered = true;
		}
	}

	if (affectNavigation)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.Owner = GetOwner();
		obstacle = GetWorld()->SpawnActor<APlayerNavObstacle>(APlayerNavObstacle::StaticClass(), feetLocation + FVector(0, 0, agentHalfHeight), FRotator::ZeroRotator, Params);
		if (obstacle)
		{
			obstacle->Configure(navModifierRadius, agentHalfHeight);
		}
	}
}

void UPlayerNavPresenceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (crowdRegistered)
	{
		if (UCrowdManager* CrowdManager = UCrowdManager::GetCurrent(this))
		{
			CrowdManager->UnregisterAgent(this);
		}
		crowdRegistered = false;
	}
	if (obstacle)
	{
		obstacle->Destroy();
		obstacle = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void UPlayerNavPresenceComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateTracking(DeltaTime);
	UpdateObstacle();
}

FVector UPlayerNavPresenceComponent::GetViewLocation() const
{
	return trackedComponent ? trackedComponent->GetComponentLocation() : GetOwner()->GetActorLocation();
}

FVector UPlayerNavPresenceComponent::GetViewForward() const
{
	return trackedComponent ? trackedComponent->GetForwardVector() : GetOwner()->GetActorForwardVector();
}

void UPlayerNavPresenceComponent::GetCrowdAgentCollisions(float& CylinderRadius, float& CylinderHalfHeight) const
{
	CylinderRadius = agentRadius;
	CylinderHalfHeight = agentHalfHeight;
}

void UPlayerNavPresenceComponent::UpdateTracking(float DeltaTime)
{
	const FVector View = GetViewLocation();
	float FloorZ = hasSample ? feetLocation.Z : GetOwner()->GetActorLocation().Z;

	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PlayerNavFloor), false, GetOwner());
	if (GetWorld()->LineTraceSingleByChannel(Hit, View, View - FVector(0, 0, floorTraceLength), ECC_Visibility, Query))
	{
		FloorZ = Hit.ImpactPoint.Z;
	}

	const FVector NewFeet(View.X, View.Y, FloorZ);
	if (hasSample && DeltaTime > KINDA_SMALL_NUMBER)
	{
		FVector Instant = (NewFeet - feetLocation) / DeltaTime;
		Instant.Z = 0.0f;
		velocity = FMath::Lerp(velocity, Instant.GetClampedToMaxSize(agentMaxSpeed * 2.0f), FMath::Clamp(DeltaTime * 10.0f, 0.0f, 1.0f));
	}
	feetLocation = NewFeet;
	hasSample = true;
}

void UPlayerNavPresenceComponent::UpdateObstacle()
{
	if (!obstacle)
	{
		return;
	}
	const FVector Target = feetLocation + FVector(0, 0, agentHalfHeight);
	if (FVector::DistSquared(obstacle->GetActorLocation(), Target) > FMath::Square(navRefreshDistance))
	{
		obstacle->SetActorLocation(Target);
	}
}
