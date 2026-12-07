#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PlayerNavObstacle.generated.h"

class UNavModifierComponent;

/** Follows the participant and paints a high-cost nav area. Only spawned when affectNavigation is on. */
UCLASS(NotPlaceable)
class SUTHANALAB_API APlayerNavObstacle : public AActor
{
	GENERATED_BODY()

public:
	APlayerNavObstacle();

	void Configure(float Radius, float HalfHeight);

	UPROPERTY(VisibleAnywhere, Category = "PlayerNav")
	TObjectPtr<UNavModifierComponent> navModifier;
};
