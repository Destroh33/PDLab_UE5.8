#include "LabNPCSubsystem.h"
#include "LabNPCController.h"
#include "LabNPCGazeComponent.h"
#include "ElevatorSpots.h"
#include "PlayerNavPresenceComponent.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraComponent.h"
#include "Components/TextBlock.h"
#include "Components/WidgetComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "NavigationSystem.h"

namespace
{
	bool IsCrowdPawn(const APawn* Pawn)
	{
		const FString Name = Pawn->GetClass()->GetName();
		return Name.Contains(TEXT("LabCrowdNav")) || Name.Contains(TEXT("LabCrowdSpline"));
	}

	USceneComponent* ComponentFromProperty(UObject* Object, FName Name)
	{
		FProperty* Prop = Object ? Object->GetClass()->FindPropertyByName(Name) : nullptr;
		if (!Prop)
		{
			return nullptr;
		}
		if (FObjectProperty* ObjProp = CastField<FObjectProperty>(Prop))
		{
			UObject* Value = ObjProp->GetObjectPropertyValue_InContainer(Object);
			if (USceneComponent* Component = Cast<USceneComponent>(Value))
			{
				return Component;
			}
			if (AActor* Actor = Cast<AActor>(Value))
			{
				return Actor->GetRootComponent();
			}
		}
		return nullptr;
	}

	bool TryReadNumber(UObject* Object, const TCHAR* Name, double& OutValue)
	{
		FProperty* Prop = Object ? Object->GetClass()->FindPropertyByName(Name) : nullptr;
		if (FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Prop))
		{
			OutValue = DoubleProp->GetPropertyValue_InContainer(Object);
			return true;
		}
		if (FFloatProperty* FloatProp = CastField<FFloatProperty>(Prop))
		{
			OutValue = FloatProp->GetPropertyValue_InContainer(Object);
			return true;
		}
		if (FIntProperty* IntProp = CastField<FIntProperty>(Prop))
		{
			OutValue = IntProp->GetPropertyValue_InContainer(Object);
			return true;
		}
		if (FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
		{
			OutValue = ByteProp->GetPropertyValue_InContainer(Object);
			return true;
		}
		return false;
	}

	void TryWriteNumber(UObject* Object, const TCHAR* Name, double Value)
	{
		FProperty* Prop = Object ? Object->GetClass()->FindPropertyByName(Name) : nullptr;
		if (FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Prop))
		{
			DoubleProp->SetPropertyValue_InContainer(Object, Value);
		}
		else if (FFloatProperty* FloatProp = CastField<FFloatProperty>(Prop))
		{
			FloatProp->SetPropertyValue_InContainer(Object, static_cast<float>(Value));
		}
		else if (FIntProperty* IntProp = CastField<FIntProperty>(Prop))
		{
			IntProp->SetPropertyValue_InContainer(Object, FMath::RoundToInt(Value));
		}
	}

	double ReadTrialNumber(UObject* Primary, UObject* Secondary, const TCHAR* Name, const TCHAR* FallbackName)
	{
		double Value = 0.0;
		if (TryReadNumber(Primary, Name, Value) || TryReadNumber(Secondary, Name, Value))
		{
			return Value;
		}
		if (FallbackName && (TryReadNumber(Primary, FallbackName, Value) || TryReadNumber(Secondary, FallbackName, Value)))
		{
			return Value;
		}
		return 0.0;
	}

	UObject* ReadObject(UObject* Object, const TCHAR* Name)
	{
		if (FObjectProperty* Prop = CastField<FObjectProperty>(Object ? Object->GetClass()->FindPropertyByName(Name) : nullptr))
		{
			return Prop->GetObjectPropertyValue_InContainer(Object);
		}
		return nullptr;
	}

	void SetWalkAnim(APawn* Pawn, double Speed)
	{
		if (UObject* Anim = ReadObject(Pawn, TEXT("manimBody")))
		{
			TryWriteNumber(Anim, TEXT("walking"), Speed);
		}
	}

	void HaltMovement(APawn* Pawn)
	{
		ACharacter* Character = Cast<ACharacter>(Pawn);
		UCharacterMovementComponent* Move = Character ? Character->GetCharacterMovement() : nullptr;
		if (!Move)
		{
			return;
		}
		Move->StopMovementImmediately();
		if (Move->MovementMode != MOVE_None)
		{
			Move->DisableMovement();
		}
	}

	void FaceFlat(APawn* Pawn, const FVector& Direction, float DeltaTime)
	{
		const FVector Flat(Direction.X, Direction.Y, 0.0f);
		if (Flat.IsNearlyZero())
		{
			return;
		}
		const FRotator Current = Pawn->GetActorRotation();
		const float Yaw = FMath::FixedTurn(Current.Yaw, Flat.Rotation().Yaw, 240.0f * DeltaTime);
		Pawn->SetActorRotation(FRotator(Current.Pitch, Yaw, Current.Roll));
	}

	// The crowd blueprint moves these characters by writing their location. Character
	// movement never leaves the doorway, and it leaves the walk cycle running.
	// A short floor step is the same motion the spline already uses.
	bool StepAlongFloor(APawn* Pawn, const FVector& Target, float DeltaTime)
	{
		HaltMovement(Pawn);
		FVector Loc = Pawn->GetActorLocation();
		FVector Dir(Target.X - Loc.X, Target.Y - Loc.Y, 0.0f);
		const float Dist = Dir.Size();
		if (Dist < 28.0f)
		{
			SetWalkAnim(Pawn, 0.0);
			return false;
		}
		double Speed = 0.0;
		if (!TryReadNumber(Pawn, TEXT("moveSpeed"), Speed) || Speed < 40.0)
		{
			Speed = 130.0;
		}
		Dir /= Dist;
		const float Step = FMath::Min(Dist, static_cast<float>(Speed) * FMath::Max(DeltaTime, 0.0f));
		Loc.X += Dir.X * Step;
		Loc.Y += Dir.Y * Step;
		Pawn->SetActorLocation(Loc, false, nullptr, ETeleportType::None);
		FaceFlat(Pawn, Dir, DeltaTime);
		SetWalkAnim(Pawn, Speed);
		return true;
	}

	void CarryWithCab(APawn* Pawn, const USceneComponent* Cab, FTransform& Pose, bool& bHasPose)
	{
		const FTransform Now = Cab->GetComponentTransform();
		if (bHasPose)
		{
			const FVector Carried = Now.TransformPosition(Pose.InverseTransformPosition(Pawn->GetActorLocation()));
			if (!Carried.Equals(Pawn->GetActorLocation(), 0.05f))
			{
				Pawn->SetActorLocation(Carried, false, nullptr, ETeleportType::None);
			}
		}
		Pose = Now;
		bHasPose = true;
	}

}

void ULabNPCSubsystem::Tick(float DeltaTime)
{
	// The trial Blueprint places the crowd, counts who is aboard, and moves the
	// elevator. This tick runs after those scripts. It only rewrites the settings
	// text and nudges bodies that have already stopped in the doorway.
	RefreshSettings();
	AssistCrowds(DeltaTime);
}

TStatId ULabNPCSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULabNPCSubsystem, STATGROUP_Tickables);
}

bool ULabNPCSubsystem::IsTickable() const
{
	return IsV5Map();
}

bool ULabNPCSubsystem::IsV5Map() const
{
	const UWorld* World = GetWorld();
	return World && World->IsGameWorld() && World->GetMapName().Contains(TEXT("ElevatorPeople_V5"));
}

void ULabNPCSubsystem::BindElevator()
{
	if (elevator.IsValid() && playerPawn.IsValid())
	{
		return;
	}
	playerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!playerPawn.IsValid())
	{
		return;
	}
	UPlayerNavPresenceComponent::FindOrAddToPlayer(playerPawn.Get());
	for (UActorComponent* Component : playerPawn->GetComponents())
	{
		if (Component->GetClass()->GetName().Contains(TEXT("Elevator_BP")))
		{
			elevator = Component;
			break;
		}
	}
}

void ULabNPCSubsystem::TakeOver(APawn* Pawn)
{
	if (!Pawn)
	{
		return;
	}
	UWorld* World = GetWorld();
	Pawn->SetActorTickEnabled(false);
	World->GetTimerManager().ClearAllTimersForObject(Pawn);

	if (!Pawn->FindComponentByClass<ULabNPCGazeComponent>())
	{
		ULabNPCGazeComponent* Gaze = NewObject<ULabNPCGazeComponent>(Pawn, TEXT("LabNPCGaze"));
		Pawn->AddInstanceComponent(Gaze);
		Gaze->RegisterComponent();
	}

	ALabNPCController* Controller = Cast<ALabNPCController>(Pawn->GetController());
	if (!Controller)
	{
		if (AController* Old = Pawn->GetController())
		{
			Old->UnPossess();
			Old->Destroy();
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Controller = World->SpawnActor<ALabNPCController>(ALabNPCController::StaticClass(), Pawn->GetActorLocation(), Pawn->GetActorRotation(), Params);
		if (Controller)
		{
			Controller->Possess(Pawn);
		}
	}
	if (!Controller)
	{
		return;
	}

	const USceneComponent* Cab = ResolveCabFloor();
	const FBox Box = Cab ? Cab->CalcBounds(Cab->GetComponentTransform()).GetBox().ExpandBy(FVector(30, 30, 120)) : FBox(EForceInit::ForceInit);
	const FVector Loc = Pawn->GetActorLocation();
	const bool Inside = Box.IsValid && Box.IsInsideOrOn(FVector(Loc.X, Loc.Y, Box.GetCenter().Z));
	Controller->NotifyActive(!Pawn->IsHidden(), Inside);
}

void ULabNPCSubsystem::ConvertCrowds()
{
	struct FSeen
	{
		APawn* Pawn = nullptr;
		FVector Origin = FVector::ZeroVector;
		FVector Now = FVector::ZeroVector;
	};
	TArray<FSeen> Seen;

	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		APawn* Pawn = *It;
		if (!IsCrowdPawn(Pawn))
		{
			continue;
		}
		FCrowdWatch& Watch = watched.FindOrAdd(Pawn);
		if (!Watch.bHasOrigin)
		{
			Watch.Origin = Pawn->GetActorLocation();
			Watch.bHasOrigin = true;
		}
		if (Watch.bConverted)
		{
			Pawn->SetActorTickEnabled(false);
			continue;
		}
		Seen.Add({ Pawn, Watch.Origin, Pawn->GetActorLocation() });
	}

	FVector Pile = FVector::ZeroVector;
	int32 Best = 0;
	for (const FSeen& Candidate : Seen)
	{
		int32 Count = 0;
		for (const FSeen& Other : Seen)
		{
			if (FVector::DistSquared2D(Candidate.Origin, Other.Origin) < FMath::Square(150.0f))
			{
				Count++;
			}
		}
		if (Count > Best)
		{
			Best = Count;
			Pile = Candidate.Origin;
		}
	}
	const bool bHasPile = Best >= 4;

	for (const FSeen& Item : Seen)
	{
		const bool bFromPile = bHasPile && FVector::DistSquared2D(Item.Origin, Pile) < FMath::Square(200.0f);
		const bool bStillThere = FVector::DistSquared2D(Item.Now, Item.Origin) < FMath::Square(200.0f);
		if (bFromPile && bStillThere)
		{
			continue;
		}
		TakeOver(Item.Pawn);
		if (FCrowdWatch* Watch = watched.Find(Item.Pawn))
		{
			Watch->bConverted = true;
		}
	}
}

void ULabNPCSubsystem::PollDoors(float DeltaTime)
{
	if (!elevator.IsValid())
	{
		return;
	}

	const bool Open = ReadBool(elevator.Get(), TEXT("doorsAreOpened"), false);
	floor = ReadInt(elevator.Get(), TEXT("floorCurrent"), floor);
	if (startFloor == INDEX_NONE)
	{
		startFloor = floor;
	}

	USceneComponent* Cab = ResolveCabFloor();
	const FVector DoorDir = ResolveDoorDirection(Cab);
	const FVector Door = UElevatorSpots::DoorFacePoint(Cab, DoorDir);

	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		if (ALabNPCController* Controller = Cast<ALabNPCController>(It->GetController()))
		{
			Controller->SetDoorPoint(Door);
			Controller->NotifyFloor(floor, Open, Cab, DoorDir);
		}
	}

	UPlayerNavPresenceComponent* Presence = playerPawn.IsValid() ? playerPawn->FindComponentByClass<UPlayerNavPresenceComponent>() : nullptr;
	const FVector Feet = Presence ? Presence->GetFeetLocation() : FVector(FLT_MAX);
	const FBox CabBox = Cab ? Cab->CalcBounds(Cab->GetComponentTransform()).GetBox().ExpandBy(FVector(20, 20, 140)) : FBox(EForceInit::ForceInit);
	const bool PlayerInside = CabBox.IsValid && CabBox.IsInsideOrOn(FVector(Feet.X, Feet.Y, CabBox.GetCenter().Z));
	if (bPlayerWasInside && !PlayerInside && floor != startFloor && floor > startFloor)
	{
		bSealed = true;
		Seal();
		bPlayerWasInside = PlayerInside;
		return;
	}
	bPlayerWasInside = PlayerInside;

	if (bSawClosed && Open)
	{
		ScheduleOpen();
	}
	bSawClosed = !Open;
	bDoorsOpen = Open;

	for (int32 Index = pending.Num() - 1; Index >= 0; --Index)
	{
		FRelease& Item = pending[Index];
		if (!Item.Controller.IsValid())
		{
			pending.RemoveAtSwap(Index);
			continue;
		}
		Item.TimeLeft -= DeltaTime;
		if (Item.TimeLeft > 0.0f)
		{
			continue;
		}
		if (Item.bExit)
		{
			Item.Controller->BeginExit(Item.Goal);
		}
		else if (Item.Controller->GetLabState() == ELabNPCState::Wait)
		{
			Item.Controller->BeginBoard(Item.Goal);
		}
		pending.RemoveAtSwap(Index);
	}

	ApplyHold();
}

void ULabNPCSubsystem::ScheduleOpen()
{
	USceneComponent* Cab = ResolveCabFloor();
	const FVector DoorDir = ResolveDoorDirection(Cab);
	const FVector Door = UElevatorSpots::DoorFacePoint(Cab, DoorDir);
	const float Stagger = ReadStagger();

	struct FPerson
	{
		ALabNPCController* Controller = nullptr;
		float DoorDist = 0.0f;
		bool bExit = false;
	};
	TArray<FPerson> Leavers;
	TArray<FPerson> Boarders;
	TArray<FVector> Occupied;

	UPlayerNavPresenceComponent* Presence = playerPawn.IsValid() ? playerPawn->FindComponentByClass<UPlayerNavPresenceComponent>() : nullptr;
	const FVector Feet = Presence ? Presence->GetFeetLocation() : FVector::ZeroVector;
	const bool HasPlayer = Presence != nullptr;

	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		APawn* Pawn = *It;
		ALabNPCController* Controller = Cast<ALabNPCController>(Pawn->GetController());
		if (!Controller || Pawn->IsHidden())
		{
			continue;
		}
		const float Dist = FVector::Dist2D(Pawn->GetActorLocation(), Door);
		if (Controller->WantsExitOnOpen() || (Controller->IsRiding() && Controller->GetBoardedFloor() != floor))
		{
			Leavers.Add({ Controller, Dist, true });
		}
		else if (Controller->GetLabState() == ELabNPCState::Wait)
		{
			Boarders.Add({ Controller, Dist, false });
		}
		else if (Controller->IsRiding())
		{
			Occupied.Add(Pawn->GetActorLocation());
		}
	}

	Leavers.Sort([](const FPerson& A, const FPerson& B) { return A.DoorDist < B.DoorDist; });
	Boarders.Sort([](const FPerson& A, const FPerson& B) { return A.DoorDist < B.DoorDist; });

	const float ExitSpan = Leavers.Num() * Stagger;
	for (int32 Index = 0; Index < Leavers.Num(); ++Index)
	{
		const FVector Side = FVector(-DoorDir.Y, DoorDir.X, 0.0f) * ((Index - Leavers.Num() * 0.5f) * 70.0f);
		FVector Goal = Door + DoorDir * 320.0f + Side;
		if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
		{
			FNavLocation Projected;
			if (Nav->ProjectPointToNavigation(Goal, Projected, FVector(80.0f, 80.0f, 180.0f)))
			{
				Goal = Projected.Location;
			}
		}
		pending.Add({ Leavers[Index].Controller, Index * Stagger, true, Goal });
	}

	for (int32 Index = 0; Index < Boarders.Num(); ++Index)
	{
		const FVector Spot = UElevatorSpots::PickBackSpot(Cab, DoorDir, Occupied, Feet, HasPlayer);
		Occupied.Add(Spot);
		pending.Add({ Boarders[Index].Controller, ExitSpan + Index * Stagger, false, Spot });
	}
}

void ULabNPCSubsystem::Seal()
{
	if (!elevator.IsValid())
	{
		return;
	}
	WriteBool(elevator.Get(), TEXT("alwaysOpen"), false);
	const bool Open = ReadBool(elevator.Get(), TEXT("doorsAreOpened"), false);
	if (!Open)
	{
		bCloseRequested = false;
	}
	else if (!bCloseRequested)
	{
		if (UFunction* CloseDoor = elevator->FindFunction(TEXT("CloseDoor")))
		{
			if (CloseDoor->NumParms == 0)
			{
				elevator->ProcessEvent(CloseDoor, nullptr);
			}
		}
		bCloseRequested = true;
	}
	GetWorld()->GetTimerManager().ClearAllTimersForObject(elevator.Get());
}

void ULabNPCSubsystem::ApplyHold()
{
	if (!elevator.IsValid())
	{
		return;
	}
	USceneComponent* Cab = ResolveCabFloor();
	const FVector Door = UElevatorSpots::DoorFacePoint(Cab, ResolveDoorDirection(Cab));
	bool Holding = false;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		if (ALabNPCController* Controller = Cast<ALabNPCController>(It->GetController()))
		{
			if (Controller->IsInDoorway(Door, 110.0f))
			{
				Holding = true;
				break;
			}
		}
	}
	WriteBool(elevator.Get(), TEXT("metaHumanAtDoor"), Holding);
}

USceneComponent* ULabNPCSubsystem::ResolveCabFloor() const
{
	if (!elevator.IsValid())
	{
		return nullptr;
	}
	if (USceneComponent* Platform = ComponentFromProperty(elevator.Get(), TEXT("Platform")))
	{
		return Platform;
	}
	return elevator->GetOwner() ? elevator->GetOwner()->GetRootComponent() : nullptr;
}

FVector ULabNPCSubsystem::ResolveDoorDirection(USceneComponent* CabFloor) const
{
	USceneComponent* Left = ComponentFromProperty(elevator.Get(), TEXT("DoorL"));
	USceneComponent* Right = ComponentFromProperty(elevator.Get(), TEXT("DoorR"));
	if (Left && Right && CabFloor)
	{
		const FVector Mid = (Left->GetComponentLocation() + Right->GetComponentLocation()) * 0.5f;
		const FVector Dir = FVector(Mid.X, Mid.Y, 0.0f) - FVector(CabFloor->GetComponentLocation().X, CabFloor->GetComponentLocation().Y, 0.0f);
		if (!Dir.IsNearlyZero())
		{
			return Dir.GetSafeNormal();
		}
	}
	return CabFloor ? CabFloor->GetForwardVector().GetSafeNormal2D() : FVector(1, 0, 0);
}

float ULabNPCSubsystem::ReadStagger() const
{
	if (!playerPawn.IsValid())
	{
		return 0.55f;
	}
	if (FFloatProperty* Prop = CastField<FFloatProperty>(playerPawn->GetClass()->FindPropertyByName(TEXT("time4NextMetaHuman"))))
	{
		const float Value = Prop->GetPropertyValue_InContainer(playerPawn.Get());
		if (Value > 0.05f)
		{
			return Value;
		}
	}
	return 0.55f;
}

bool ULabNPCSubsystem::ReadBool(UObject* Object, FName Name, bool DefaultValue) const
{
	if (FBoolProperty* Prop = CastField<FBoolProperty>(Object ? Object->GetClass()->FindPropertyByName(Name) : nullptr))
	{
		return Prop->GetPropertyValue_InContainer(Object);
	}
	return DefaultValue;
}

int32 ULabNPCSubsystem::ReadInt(UObject* Object, FName Name, int32 DefaultValue) const
{
	FProperty* Prop = Object ? Object->GetClass()->FindPropertyByName(Name) : nullptr;
	if (FIntProperty* IntProp = CastField<FIntProperty>(Prop))
	{
		return IntProp->GetPropertyValue_InContainer(Object);
	}
	if (FFloatProperty* FloatProp = CastField<FFloatProperty>(Prop))
	{
		return FMath::RoundToInt(FloatProp->GetPropertyValue_InContainer(Object));
	}
	if (FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Prop))
	{
		return FMath::RoundToInt(DoubleProp->GetPropertyValue_InContainer(Object));
	}
	if (FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
	{
		return ByteProp->GetPropertyValue_InContainer(Object);
	}
	return DefaultValue;
}

void ULabNPCSubsystem::WriteBool(UObject* Object, FName Name, bool Value) const
{
	if (FBoolProperty* Prop = CastField<FBoolProperty>(Object ? Object->GetClass()->FindPropertyByName(Name) : nullptr))
	{
		Prop->SetPropertyValue_InContainer(Object, Value);
	}
}

void ULabNPCSubsystem::RefreshSettings()
{
	BindElevator();
	if (!playerPawn.IsValid())
	{
		return;
	}

	APawn* Pawn = playerPawn.Get();
	UObject* ElevatorObject = elevator.Get();

	struct FHudField
	{
		const TCHAR* TextToken;
		const TCHAR* AltToken;
		const TCHAR* WidgetProp;
		const TCHAR* TrialProp;
		const TCHAR* FallbackProp;
		const TCHAR* Label;
	};

	static const FHudField Fields[] = {
		{ TEXT("dirAgainstA"), TEXT("StartInA"), TEXT("customDirsagainstA"), TEXT("StartInA"), TEXT("dirAgainstA"), TEXT("StartInA") },
		{ TEXT("dirAgainstC"), TEXT("StartInC"), TEXT("customDirsagainstC"), TEXT("StartInC"), TEXT("diragainstC"), TEXT("StartInC") },
		{ TEXT("dirSameA"), TEXT("startOutA"), TEXT("customDirsameA"), TEXT("startOutA"), TEXT("dirSameA"), TEXT("startOutA") },
		{ TEXT("dirSameB"), TEXT("startOutB"), TEXT("customDirsameB"), TEXT("startOutB"), TEXT("dirsameB"), TEXT("startOutB") },
		{ TEXT("dirSameC"), TEXT("startOutC"), TEXT("customDirsameC"), TEXT("startOutC"), TEXT("dirSameC"), TEXT("startOutC") },
		{ TEXT("dirSameD"), TEXT("startOutD"), TEXT("customDirsameD"), TEXT("startOutD"), TEXT("dirsameD"), TEXT("startOutD") },
		{ TEXT("Time4RedLight"), nullptr, TEXT("customVar1"), TEXT("Time4RedLight"), nullptr, TEXT("Time4RedLight") },
		{ TEXT("TimeInRedLight"), nullptr, TEXT("customVar2"), TEXT("TimeInRedLight"), nullptr, TEXT("TimeInRedLight") },
		{ TEXT("DifficultyLevel"), TEXT("Difficulty:"), TEXT("customVar3"), TEXT("DifficultyLevel"), nullptr, TEXT("Difficulty") },
		{ TEXT("BlockerTimer"), nullptr, TEXT("customVar4"), TEXT("BlockerTimer"), nullptr, TEXT("BlockerTimer") },
	};

	TArray<UUserWidget*> Widgets;
	auto Consider = [&Widgets](UObject* Object)
	{
		if (UUserWidget* Widget = Cast<UUserWidget>(Object))
		{
			Widgets.AddUnique(Widget);
		}
		else if (UWidgetComponent* Component = Cast<UWidgetComponent>(Object))
		{
			if (UUserWidget* ComponentWidget = Component->GetUserWidgetObject())
			{
				Widgets.AddUnique(ComponentWidget);
			}
		}
	};

	for (UActorComponent* Component : Pawn->GetComponents())
	{
		Consider(Component);
	}
	for (TFieldIterator<FObjectProperty> It(Pawn->GetClass()); It; ++It)
	{
		Consider(It->GetObjectPropertyValue_InContainer(Pawn));
	}

	int32 Updated = 0;
	for (UUserWidget* Widget : Widgets)
	{
		if (!Widget || !Widget->WidgetTree)
		{
			continue;
		}
		Widget->WidgetTree->ForEachWidget([&](UWidget* Child)
		{
			UTextBlock* Text = Cast<UTextBlock>(Child);
			if (!Text)
			{
				return;
			}
			const FString Current = Text->GetText().ToString();
			if (Current.Contains(TEXT("seen:")))
			{
				Text->SetRenderTranslation(FVector2D(0.0f, 72.0f));
				return;
			}
			for (const FHudField& Field : Fields)
			{
				const bool bMatch = Current.Contains(Field.TextToken) || (Field.AltToken && Current.Contains(Field.AltToken));
				if (!bMatch)
				{
					continue;
				}
				const double Value = ReadTrialNumber(Pawn, ElevatorObject, Field.TrialProp, Field.FallbackProp);
				TryWriteNumber(Widget, Field.WidgetProp, Value);
				Text->SetText(FText::FromString(FString::Printf(TEXT("%s: %.0f"), Field.Label, Value)));
				Updated++;
				break;
			}
		});
	}

	if (!bLoggedHud && Updated > 0)
	{
		bLoggedHud = true;
		UE_LOG(LogTemp, Log, TEXT("Settings HUD now follows the trial values (StartIn / startOut / BlockerTimer)."));
	}
}

void ULabNPCSubsystem::AssistCrowds(float DeltaTime)
{
	BindElevator();
	USceneComponent* Cab = ResolveCabFloor();
	const FVector DoorDir = ResolveDoorDirection(Cab).GetSafeNormal2D();
	const FVector Door = UElevatorSpots::DoorFacePoint(Cab, DoorDir);
	const FBox CabBox = Cab ? Cab->CalcBounds(Cab->GetComponentTransform()).GetBox().ExpandBy(FVector(15.0f, 15.0f, 160.0f)) : FBox(EForceInit::ForceInit);
	const bool bCabDoorsOpen = elevator.IsValid() && ReadBool(elevator.Get(), TEXT("doorsAreOpened"), false);
	const float CabZ = Cab ? Cab->GetComponentLocation().Z : 0.0f;

	auto Flat = [](const FVector& Value)
	{
		return FVector(Value.X, Value.Y, 0.0f);
	};
	auto InsideCab = [&](const FVector& Pos)
	{
		if (!CabBox.IsValid)
		{
			return false;
		}
		const float Side = FVector::DotProduct(Flat(Pos - Door), DoorDir);
		const bool bInBox = CabBox.IsInsideOrOn(FVector(Pos.X, Pos.Y, CabBox.GetCenter().Z));
		return bInBox && Side < 55.0f;
	};

	struct FAssist
	{
		APawn* Pawn = nullptr;
		FVector Origin = FVector::ZeroVector;
		FVector Script = FVector::ZeroVector;
		FVector Base = FVector::ZeroVector;
		FVector Desired = FVector::ZeroVector;
		bool bParked = false;
		float ScriptSpeed = 0.0f;
	};

	TArray<FAssist> People;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		APawn* CrowdPawn = *It;
		if (!IsCrowdPawn(CrowdPawn) || CrowdPawn->IsHidden())
		{
			continue;
		}
		FCrowdWatch& Watch = watched.FindOrAdd(CrowdPawn);
		if (!Watch.bHasOrigin)
		{
			Watch.Origin = CrowdPawn->GetActorLocation();
			Watch.bHasOrigin = true;
		}
		FAssist Person;
		Person.Pawn = CrowdPawn;
		Person.Origin = Watch.Origin;
		Person.Script = CrowdPawn->GetActorLocation();
		if (Watch.bHasLastScript && DeltaTime > KINDA_SMALL_NUMBER)
		{
			Person.ScriptSpeed = FVector::Dist2D(Person.Script, Watch.LastScript) / DeltaTime;
		}
		People.Add(Person);
	}

	FVector Pile = FVector::ZeroVector;
	int32 Best = 0;
	for (const FAssist& Candidate : People)
	{
		if (InsideCab(Candidate.Origin))
		{
			continue;
		}
		int32 Count = 0;
		for (const FAssist& Other : People)
		{
			if (InsideCab(Other.Origin))
			{
				continue;
			}
			if (FVector::DistSquared2D(Candidate.Origin, Other.Origin) < FMath::Square(150.0f))
			{
				Count++;
			}
		}
		if (Count > Best)
		{
			Best = Count;
			Pile = Candidate.Origin;
		}
	}
	const bool bHasPile = Best >= 4;

	TArray<FVector> Taken;

	for (FAssist& Person : People)
	{
		if (!IsValid(Person.Pawn))
		{
			continue;
		}
		FCrowdWatch* FoundWatch = watched.Find(Person.Pawn);
		if (!FoundWatch)
		{
			continue;
		}
		FCrowdWatch& Watch = *FoundWatch;
		const bool bFromPile = bHasPile && FVector::DistSquared2D(Watch.Origin, Pile) < FMath::Square(200.0f);
		const bool bStillThere = FVector::DistSquared2D(Person.Script, Watch.Origin) < FMath::Square(200.0f);
		if (bFromPile && bStillThere)
		{
			Person.bParked = true;
			Watch.LastScript = Person.Script;
			Watch.bHasLastScript = true;
			continue;
		}

		if (!Watch.bClassified)
		{
			Watch.bStartedInside = InsideCab(Person.Script);
			Watch.bClassified = true;
		}

		const bool bEntered = InsideCab(Person.Script);
		const bool bCabMoved = Watch.bRidingCab && FMath::Abs(CabZ - Watch.PinCabZ) > 150.0f;
		if (Watch.bPinned && bCabDoorsOpen && bCabMoved)
		{
			Watch.bLetExit = true;
		}

		if (!Watch.bPinned && !Watch.bLetExit && !Watch.bStartedInside && bEntered && Cab && Person.ScriptSpeed < 45.0f)
		{
			const FVector Center = CabBox.GetCenter();
			FVector Into = Flat(Center - Door);
			if (Into.SizeSquared() < 1.0f)
			{
				Into = -DoorDir;
			}
			Into = Into.GetSafeNormal2D();
			const FVector Side(-Into.Y, Into.X, 0.0f);
			const int32 Slot = Taken.Num();
			const float Spread = Slot == 0 ? 0.0f : ((Slot + 1) / 2) * 50.0f * (Slot % 2 == 0 ? -1.0f : 1.0f);
			const FVector InsetMin = CabBox.Min + FVector(80.0f, 80.0f, 0.0f);
			const FVector InsetMax = CabBox.Max - FVector(80.0f, 80.0f, 0.0f);
			FVector Spot = Center + Into * 1000.0f + Side * Spread;
			Spot.X = FMath::Clamp(Spot.X, FMath::Min(InsetMin.X, InsetMax.X), FMath::Max(InsetMin.X, InsetMax.X));
			Spot.Y = FMath::Clamp(Spot.Y, FMath::Min(InsetMin.Y, InsetMax.Y), FMath::Max(InsetMin.Y, InsetMax.Y));
			Spot.Z = Person.Script.Z;
			Watch.LocalSpot = Cab->GetComponentTransform().InverseTransformPosition(Spot);
			Watch.bHasSpot = true;
			Watch.bPinned = true;
			Watch.PinCabZ = CabZ;
			Watch.bRidingCab = true;
			Watch.bHasCabPose = false;
			Taken.Add(Spot);
		}

		if (Watch.bPinned && Cab)
		{
			WriteBool(Person.Pawn, TEXT("good2walk"), false);
			if (USceneComponent* Root = Person.Pawn->GetRootComponent())
			{
				if (Root->GetAttachParent())
				{
					Root->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
				}
			}
			if (Watch.bLetExit)
			{
				Watch.bHasCabPose = false;
				FVector Target = Door + DoorDir * 240.0f;
				Target.Z = Person.Pawn->GetActorLocation().Z;
				StepAlongFloor(Person.Pawn, Target, DeltaTime);
				if (FVector::Dist2D(Person.Pawn->GetActorLocation(), Door) > 170.0f)
				{
					SetWalkAnim(Person.Pawn, 0.0);
					Watch.bPinned = false;
				}
			}
			else
			{
				CarryWithCab(Person.Pawn, Cab, Watch.CabPose, Watch.bHasCabPose);
				FVector Target = Cab->GetComponentTransform().TransformPosition(Watch.LocalSpot);
				Target.Z = Person.Pawn->GetActorLocation().Z;
				if (!StepAlongFloor(Person.Pawn, Target, DeltaTime))
				{
					FaceFlat(Person.Pawn, DoorDir, DeltaTime);
				}
			}
		}

		Watch.LastScript = Person.Script;
		Watch.bHasLastScript = true;
	}
}
