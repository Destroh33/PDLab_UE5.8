#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Navigation/CrowdFollowingComponent.h"
#include "CrowdAIController.generated.h"

// ECrowdAvoidanceQuality is not a UENUM, so it can't be a UPROPERTY directly.
UENUM(BlueprintType)
enum class ECrowdAIAvoidanceQuality : uint8
{
	Low,
	Medium,
	Good,
	High
};

/**
 * Detour crowd path following. NPCs steer around each other instead of stopping.
 */
UCLASS()
class SUTHANALAB_API ACrowdAIController : public AAIController
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "CrowdAI", BlueprintReadWrite) float crowdSeparationWeight = 3.0f;
	UPROPERTY(EditAnywhere, Category = "CrowdAI", BlueprintReadWrite) float crowdAvoidanceRangeMul = 1.1f;
	UPROPERTY(EditAnywhere, Category = "CrowdAI", BlueprintReadWrite) ECrowdAIAvoidanceQuality crowdAvoidanceQuality = ECrowdAIAvoidanceQuality::Good;

	ACrowdAIController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UCrowdFollowingComponent* GetCrowdFollowingComponent() const;

protected:
	void BeginPlay() override;
};
