#include "SwordSwingVisual.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ASwordSwingVisual::ASwordSwingVisual()
{
    PrimaryActorTick.bCanEverTick=true;
    Tags.Add(TEXT("PlayerSwordSwing"));
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SwordPivot")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/FinalArt/M_SwordMetal.M_SwordMetal"));
    auto Part=[&](const TCHAR* Name,FVector Location,FVector Scale)
    {
        auto* Mesh=CreateDefaultSubobject<UStaticMeshComponent>(Name);Mesh->SetupAttachment(GetRootComponent());
        Mesh->SetRelativeLocation(Location);Mesh->SetRelativeScale3D(Scale);
        Mesh->SetCollisionProfileName(TEXT("NoCollision"));Mesh->SetCanEverAffectNavigation(false);Mesh->SetCastShadow(false);
        if(Cube.Succeeded())Mesh->SetStaticMesh(Cube.Object);
        if(Material.Succeeded())Mesh->SetMaterial(0,Material.Object);
        return Mesh;
    };
    Blade=Part(TEXT("SteelBlade"),FVector(62,0,0),FVector(.70,.085,.035));
    Guard=Part(TEXT("GoldCrossguard"),FVector(27,0,0),FVector(.06,.30,.05));
    Grip=Part(TEXT("SwordGrip"),FVector(16,0,0),FVector(.17,.07,.045));
}
void ASwordSwingVisual::BeginPlay()
{
    Super::BeginPlay();StartYaw=GetActorRotation().Yaw-65.f;StartedAt=GetWorld()->GetTimeSeconds();
    if(auto* M=Blade->CreateAndSetMaterialInstanceDynamic(0))M->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.65f,.88f,1.f));
    if(auto* M=Guard->CreateAndSetMaterialInstanceDynamic(0))M->SetVectorParameterValue(TEXT("Tint"),FLinearColor(1.f,.65f,.12f));
    if(auto* M=Grip->CreateAndSetMaterialInstanceDynamic(0))M->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.18f,.07f,.025f));
    SetActorRotation(FRotator(0,StartYaw,0));SetLifeSpan(Duration);
}
void ASwordSwingVisual::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    AActor* Player=GetOwner();
    if(!IsValid(Player)||Player->IsActorBeingDestroyed()){Destroy();return;}
    const float Alpha=FMath::Clamp(float((GetWorld()->GetTimeSeconds()-StartedAt)/Duration),0.f,1.f);
    SetActorLocation(Player->GetActorLocation()+FVector(0,0,12));
    SetActorRotation(FRotator(0,StartYaw+130.f*FMath::InterpEaseInOut(0.f,1.f,Alpha,2.f),0));
}
