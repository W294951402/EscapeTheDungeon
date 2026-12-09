#include "FinalDungeonActors.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
void ConfigurePlayerTrigger(UBoxComponent* Box)
{
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionObjectType(ECC_WorldDynamic);
    Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    Box->SetGenerateOverlapEvents(true);
    Box->SetCanEverAffectNavigation(false);
}
}

ASpikeHazard::ASpikeHazard()
{
    PrimaryActorTick.bCanEverTick = true;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    SetRootComponent(SceneRoot);
    HazardBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HazardBox"));
    HazardBox->SetupAttachment(SceneRoot);
    HazardBox->InitBoxExtent(FVector(140, 65, 40));
    HazardBox->SetRelativeLocation(FVector(0, 0, 40));
    ConfigurePlayerTrigger(HazardBox);
}

void ASpikeHazard::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
    if (!IsValid(Player) || !HazardBox->IsOverlappingActor(Player)) return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextDamageTime) return;
    // Query the actor once, regardless of how many of its components overlap.
    // Keep the cooldown after leaving so rapid re-entry cannot multiply damage.
    NextDamageTime = Now + FMath::Max(.05f, DamageCooldown);
    UGameplayStatics::ApplyDamage(Player, FMath::Max(0.f, DamagePerHit), nullptr, this, nullptr);
}

APressureGate::APressureGate()
{
    PrimaryActorTick.bCanEverTick = true;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    SetRootComponent(SceneRoot);
    GateMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GateMesh"));
    GateMesh->SetupAttachment(SceneRoot);
    GateMesh->SetMobility(EComponentMobility::Movable);
    GateMesh->SetRelativeLocation(FVector(0, 0, 90));
    GateMesh->SetRelativeScale3D(FVector(.4, 2.2, 1.8));
    GateMesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));

    LeftPlate = CreateDefaultSubobject<UBoxComponent>(TEXT("LeftPlate"));
    LeftPlate->SetupAttachment(SceneRoot);
    LeftPlate->InitBoxExtent(FVector(65, 110, 30));
    LeftPlate->SetRelativeLocation(FVector(-180, 0, 30));
    ConfigurePlayerTrigger(LeftPlate);

    RightPlate = CreateDefaultSubobject<UBoxComponent>(TEXT("RightPlate"));
    RightPlate->SetupAttachment(SceneRoot);
    RightPlate->InitBoxExtent(FVector(65, 110, 30));
    RightPlate->SetRelativeLocation(FVector(180, 0, 30));
    ConfigurePlayerTrigger(RightPlate);

    // This trigger stays at the closed gate position while the mesh is raised.
    GateFootprint = CreateDefaultSubobject<UBoxComponent>(TEXT("GateFootprint"));
    GateFootprint->SetupAttachment(SceneRoot);
    GateFootprint->InitBoxExtent(FVector(20, 110, 90));
    GateFootprint->SetRelativeLocation(FVector(0, 0, 90));
    ConfigurePlayerTrigger(GateFootprint);

    LeftPlateVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftPlateVisual"));
    LeftPlateVisual->SetupAttachment(SceneRoot);
    LeftPlateVisual->SetRelativeLocation(FVector(-180, 0, 5));
    LeftPlateVisual->SetRelativeScale3D(FVector(1.3, 2.2, .1));
    LeftPlateVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    LeftPlateVisual->SetCanEverAffectNavigation(false);

    RightPlateVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightPlateVisual"));
    RightPlateVisual->SetupAttachment(SceneRoot);
    RightPlateVisual->SetRelativeLocation(FVector(180, 0, 5));
    RightPlateVisual->SetRelativeScale3D(FVector(1.3, 2.2, .1));
    RightPlateVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RightPlateVisual->SetCanEverAffectNavigation(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube.Succeeded())
    {
        GateMesh->SetStaticMesh(Cube.Object);
        LeftPlateVisual->SetStaticMesh(Cube.Object);
        RightPlateVisual->SetStaticMesh(Cube.Object);
    }
}

void APressureGate::BeginPlay()
{
    Super::BeginPlay();
    ClosedGateLocation = GateMesh->GetRelativeLocation();
}

void APressureGate::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
    const double Now = GetWorld()->GetTimeSeconds();
    if (IsValid(Player) && (LeftPlate->IsOverlappingActor(Player) || RightPlate->IsOverlappingActor(Player)))
    {
        LastPlateOccupiedTime = Now;
        SetGateOpen(true);
    }
    else if (bGateOpen && Now - LastPlateOccupiedTime >= FMath::Max(0.f, CloseDelay)
        && (!IsValid(Player) || !GateFootprint->IsOverlappingActor(Player)))
    {
        SetGateOpen(false);
    }
}

void APressureGate::SetGateOpen(bool bOpen)
{
    if (bGateOpen == bOpen) return;
    bGateOpen = bOpen;
    if (bOpen)
    {
        GateMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        GateMesh->SetRelativeLocation(ClosedGateLocation + FVector(0, 0, OpenHeight));
    }
    else
    {
        GateMesh->SetRelativeLocation(ClosedGateLocation);
        GateMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    }
}
