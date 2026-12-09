#include "ClockworkSpikeTrap.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "../FinalDungeonActors.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float WarningStart = 3.2f;
	constexpr float RiseStart = WarningStart + 1.2f;
	constexpr float ArmedStart = RiseStart + .18f;
	constexpr float LowerStart = ArmedStart + 2.f;
	constexpr float CycleLength = LowerStart + .2f;
	constexpr float RecessDepth = 46.f;
	constexpr float StripLength = 2.82f; // Scale of a 100 cm cube.
	constexpr float StripWidth = .11f;
}

AClockworkSpikeTrap::AClockworkSpikeTrap()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SpikeBedOrigin")));
	SpikeCarrier = CreateDefaultSubobject<USceneComponent>(TEXT("SpikeCarrier"));
	SpikeCarrier->SetupAttachment(GetRootComponent());
	SpikeCarrier->SetMobility(EComponentMobility::Movable);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	WarningStripNorth = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WarningStripNorth"));
	WarningStripSouth = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WarningStripSouth"));
	for (UStaticMeshComponent* Strip : {WarningStripNorth.Get(), WarningStripSouth.Get()})
	{
		Strip->SetupAttachment(GetRootComponent());
		Strip->SetStaticMesh(Cube.Object);
		Strip->SetMobility(EComponentMobility::Movable);
		Strip->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Strip->SetGenerateOverlapEvents(false);
		Strip->SetCanEverAffectNavigation(false);
		Strip->SetCastShadow(false);
		Strip->SetRelativeScale3D(FVector(StripLength, StripWidth, .025f));
		Strip->SetVisibility(false);
	}
	// Keep the lights outside the permanent bronze rim so the warning is readable with audio muted.
	WarningStripNorth->SetRelativeLocation(FVector(0.f, -86.f, 10.f));
	WarningStripSouth->SetRelativeLocation(FVector(0.f,  86.f, 10.f));

	WarningAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("WarningAudio"));
	WarningAudio->SetupAttachment(GetRootComponent());
	WarningAudio->bAutoActivate = false;
	WarningAudio->bStopWhenOwnerDestroyed = true;
	// Calculate falloff from the pawn, since the overhead camera is far above the floor.
	WarningAudio->bAllowSpatialization = false;
	FSoundAttenuationSettings Attenuation;
	Attenuation.bAttenuate = false;
	Attenuation.bSpatialize = false;
	WarningAudio->SetAttenuationOverrides(Attenuation);
	WarningAudio->SetOverrideAttenuation(true);
}

void AClockworkSpikeTrap::BeginPlay()
{
	Super::BeginPlay();
	CycleTime = 0.f;
	if (WarningMaterial)
	{
		WarningStripNorth->SetMaterial(0, WarningMaterial);
		WarningStripSouth->SetMaterial(0, WarningMaterial);
	}
	if (IsValid(DamageHazard))
	{
		DamageHazard->AddTickPrerequisiteActor(this);
	}
	WarningAudio->SetSound(WarningSound);
	UpdateTrap();
}

void AClockworkSpikeTrap::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float PreviousTime = CycleTime;
	CycleTime = FMath::Fmod(CycleTime + DeltaSeconds, CycleLength);
	UpdateTrap();
	if (CycleTime >= WarningStart && CycleTime < RiseStart &&
		(PreviousTime < WarningStart || PreviousTime >= RiseStart || DeltaSeconds >= CycleLength))
	{
		PlayWarning();
	}
}

void AClockworkSpikeTrap::UpdateTrap()
{
	const float Rise = FMath::SmoothStep(RiseStart, ArmedStart, CycleTime);
	const float Lower = FMath::SmoothStep(LowerStart, CycleLength, CycleTime);
	const float Height = -RecessDepth * (1.f - Rise + Lower);
	if (!FMath::IsNearlyEqual(SpikeCarrier->GetRelativeLocation().Z, static_cast<double>(Height)))
	{
		SpikeCarrier->SetRelativeLocation(FVector(0.f, 0.f, Height));
	}

	const bool bArmed = CycleTime >= ArmedStart && CycleTime < LowerStart;
	if (IsValid(DamageHazard) && DamageHazard->IsActorTickEnabled() != bArmed)
	{
		DamageHazard->SetActorTickEnabled(bArmed);
	}

	const bool bLit = CycleTime >= WarningStart && CycleTime < LowerStart;
	const float WarningProgress = FMath::Clamp((CycleTime - WarningStart) / (RiseStart - WarningStart), 0.f, 1.f);
	const float LitLength = StripLength * FMath::Lerp(.22f, 1.f, WarningProgress);
	for (UStaticMeshComponent* Strip : {WarningStripNorth.Get(), WarningStripSouth.Get()})
	{
		Strip->SetVisibility(bLit);
		if (bLit && !FMath::IsNearlyEqual(Strip->GetRelativeScale3D().X, static_cast<double>(LitLength)))
		{
			Strip->SetRelativeScale3D(FVector(LitLength, StripWidth, .025f));
		}
	}
}

void AClockworkSpikeTrap::PlayWarning()
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!WarningSound || !Pawn || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const double Distance = FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation());
	const float Volume = static_cast<float>(FMath::GetMappedRangeValueClamped(
		FVector2D(170., 950.), FVector2D(1., 0.), Distance));
	if (Volume > 0.f)
	{
		WarningAudio->SetVolumeMultiplier(Volume);
		WarningAudio->Play();
	}
}

void AClockworkSpikeTrap::Reset()
{
	Super::Reset();
	CycleTime = 0.f;
	WarningAudio->Stop();
	UpdateTrap();
}

void AClockworkSpikeTrap::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(DamageHazard))
	{
		DamageHazard->RemoveTickPrerequisiteActor(this);
		DamageHazard->SetActorTickEnabled(DamageHazard->PrimaryActorTick.bStartWithTickEnabled);
	}
	WarningAudio->Stop();
	Super::EndPlay(EndPlayReason);
}
