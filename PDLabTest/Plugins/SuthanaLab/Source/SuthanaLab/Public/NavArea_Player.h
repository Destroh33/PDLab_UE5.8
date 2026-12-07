#pragma once

#include "CoreMinimal.h"
#include "NavAreas/NavArea.h"
#include "NavArea_Player.generated.h"

/** High cost, never blocked, so paths can bend around the participant and still use a doorway. */
UCLASS()
class SUTHANALAB_API UNavArea_Player : public UNavArea
{
	GENERATED_BODY()

public:
	UNavArea_Player(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
};
