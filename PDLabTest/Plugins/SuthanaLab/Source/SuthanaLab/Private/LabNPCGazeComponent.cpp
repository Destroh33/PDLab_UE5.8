#include "LabNPCGazeComponent.h"
#include "Camera/CameraComponent.h"
#include "Kismet/GameplayStatics.h"

ULabNPCGazeComponent::ULabNPCGazeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void ULabNPCGazeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (!trackedView)
	{
		if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			trackedView = Player->FindComponentByClass<UCameraComponent>();
		}
	}

	float Target = 0.0f;
	FVector LookAt = Owner->GetActorLocation() + Owner->GetActorForwardVector() * 100.0f;
	if (trackedView)
	{
		const FVector View = trackedView->GetComponentLocation();
		const FVector ToNpc = (Owner->GetActorLocation() + FVector(0, 0, 160.0f) - View).GetSafeNormal();
		const float Facing = FVector::DotProduct(trackedView->GetForwardVector(), ToNpc);
		const float Distance = FVector::Dist(View, Owner->GetActorLocation());
		if (Facing > 0.82f && Distance < 450.0f)
		{
			Target = 1.0f;
			LookAt = View;
		}
	}

	lookGain = FMath::FInterpTo(lookGain, Target, DeltaTime, 4.0f);

	if (FFloatProperty* Gain = CastField<FFloatProperty>(Owner->GetClass()->FindPropertyByName(TEXT("lookGain"))))
	{
		Gain->SetPropertyValue_InContainer(Owner, lookGain);
	}
	if (FStructProperty* Dir = CastField<FStructProperty>(Owner->GetClass()->FindPropertyByName(TEXT("LookDir"))))
	{
		if (Dir->Struct == TBaseStructure<FVector>::Get())
		{
			*Dir->ContainerPtrToValuePtr<FVector>(Owner) = LookAt;
		}
	}
}
