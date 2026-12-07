#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Navigation/CrowdAgentInterface.h"
#include "PlayerNavPresenceComponent.generated.h"

class APlayerNavObstacle;

/**
 * Makes the VR participant a Detour crowd agent at the headset feet.
 * Room-scale movement moves the head without moving the pawn root, so NPCs
 * steer around where the person is actually standing.
 * The high-cost nav cutout is off unless affectNavigation is set.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class SUTHANALAB_API UPlayerNavPresenceComponent : public UActorComponent, public ICrowdAgentInterface
{
	GENERATED_BODY()

public:
	UPlayerNavPresenceComponent();

	UPROPERTY(EditAnywhere, Category = "PlayerNav", BlueprintReadWrite) float agentRadius = 40.0f;
	UPROPERTY(EditAnywhere, Category = "PlayerNav", BlueprintReadWrite) float agentHalfHeight = 90.0f;
	UPROPERTY(EditAnywhere, Category = "PlayerNav", BlueprintReadWrite) float agentMaxSpeed = 200.0f;
	UPROPERTY(EditAnywhere, Category = "PlayerNav", BlueprintReadWrite) bool registerAsCrowdAgent = true;
	UPROPERTY(EditAnywhere, Category = "PlayerNav", BlueprintReadWrite) bool affectNavigation = false;
	UPROPERTY(EditAnywhere, Category = "PlayerNav", BlueprintReadWrite) float navModifierRadius = 50.0f;
	UPROPERTY(EditAnywhere, Category = "PlayerNav", BlueprintReadWrite) float navRefreshDistance = 30.0f;
	UPROPERTY(EditAnywhere, Category = "PlayerNav", BlueprintReadWrite) float floorTraceLength = 300.0f;
	UPROPERTY(EditAnywhere, Category = "PlayerNav", BlueprintReadWrite) TObjectPtr<USceneComponent> trackedComponent;

	UFUNCTION(BlueprintPure, Category = "PlayerNav") FVector GetFeetLocation() const { return feetLocation; }
	UFUNCTION(BlueprintPure, Category = "PlayerNav") FVector GetPlayerVelocity() const { return velocity; }
	UFUNCTION(BlueprintPure, Category = "PlayerNav") FVector GetViewLocation() const;
	UFUNCTION(BlueprintPure, Category = "PlayerNav") FVector GetViewForward() const;

	static UPlayerNavPresenceComponent* FindOrAddToPlayer(const UObject* WorldContextObject);

	virtual FVector GetCrowdAgentLocation() const override { return feetLocation; }
	virtual FVector GetCrowdAgentVelocity() const override { return velocity; }
	virtual void GetCrowdAgentCollisions(float& CylinderRadius, float& CylinderHalfHeight) const override;
	virtual float GetCrowdAgentMaxSpeed() const override { return agentMaxSpeed; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UpdateTracking(float DeltaTime);
	void UpdateObstacle();

	FVector feetLocation = FVector::ZeroVector;
	FVector velocity = FVector::ZeroVector;
	bool hasSample = false;
	bool crowdRegistered = false;

	UPROPERTY(Transient) TObjectPtr<APlayerNavObstacle> obstacle;
};
