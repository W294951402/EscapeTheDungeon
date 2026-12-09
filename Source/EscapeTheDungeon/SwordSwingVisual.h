#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SwordSwingVisual.generated.h"

class UStaticMeshComponent;

// Cosmetic only: the player's existing Blueprint melee attack owns damage/cooldown.
UCLASS()
class ESCAPETHEDUNGEON_API ASwordSwingVisual : public AActor
{
    GENERATED_BODY()
public:
    ASwordSwingVisual();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Blade;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Guard;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Grip;
    float StartYaw=0;
    double StartedAt=0;
    static constexpr float Duration=.28f;
};
