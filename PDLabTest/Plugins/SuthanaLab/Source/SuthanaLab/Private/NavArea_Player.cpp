#include "NavArea_Player.h"

UNavArea_Player::UNavArea_Player(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	DefaultCost = 10.0f;
	DrawColor = FColor(255, 128, 0);
}
