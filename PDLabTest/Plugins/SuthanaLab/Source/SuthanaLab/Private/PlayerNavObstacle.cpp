#include "PlayerNavObstacle.h"
#include "NavModifierComponent.h"
#include "NavArea_Player.h"

APlayerNavObstacle::APlayerNavObstacle()
{
	PrimaryActorTick.bCanEverTick = false;
	SetCanBeDamaged(false);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);

	navModifier = CreateDefaultSubobject<UNavModifierComponent>(TEXT("NavModifier"));
	navModifier->AreaClass = UNavArea_Player::StaticClass();
	navModifier->FailsafeExtent = FVector(50.0f, 50.0f, 90.0f);
}

void APlayerNavObstacle::Configure(float Radius, float HalfHeight)
{
	navModifier->FailsafeExtent = FVector(Radius, Radius, HalfHeight);
	navModifier->RefreshNavigationModifiers();
}
