#include "CrowdAIController.h"

ACrowdAIController::ACrowdAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UCrowdFollowingComponent>(TEXT("PathFollowingComponent")))
{
}

UCrowdFollowingComponent* ACrowdAIController::GetCrowdFollowingComponent() const
{
	return Cast<UCrowdFollowingComponent>(GetPathFollowingComponent());
}

void ACrowdAIController::BeginPlay()
{
	Super::BeginPlay();

	if (UCrowdFollowingComponent* Crowd = GetCrowdFollowingComponent())
	{
		Crowd->SetCrowdSeparation(true);
		Crowd->SetCrowdSeparationWeight(crowdSeparationWeight);
		Crowd->SetCrowdAvoidanceRangeMultiplier(crowdAvoidanceRangeMul);
		Crowd->SetCrowdAvoidanceQuality(static_cast<ECrowdAvoidanceQuality::Type>(crowdAvoidanceQuality));
	}
}
