#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LabNPCGazeComponent.generated.h"

/** Looks back at the participant when the headset is pointed at this person. Ticks on its own. */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class SUTHANALAB_API ULabNPCGazeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULabNPCGazeComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY() TObjectPtr<USceneComponent> trackedView;
	float lookGain = 0.0f;
};
