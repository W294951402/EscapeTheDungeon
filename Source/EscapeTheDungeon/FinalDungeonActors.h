#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FinalDungeonActors.generated.h"

class UBoxComponent;
class USceneComponent;
class UStaticMeshComponent;

UCLASS()
class ESCAPETHEDUNGEON_API ASpikeHazard : public AActor
{
    GENERATED_BODY()

public:
    ASpikeHazard();
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hazard")
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hazard")
    TObjectPtr<UBoxComponent> HazardBox;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard", meta = (ClampMin = "0"))
    float DamagePerHit = 10.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard", meta = (ClampMin = "0.05"))
    float DamageCooldown = 1.f;

private:
    double NextDamageTime = 0;
};

UCLASS()
class ESCAPETHEDUNGEON_API APressureGate : public AActor
{
    GENERATED_BODY()

public:
    APressureGate();
    virtual void Tick(float DeltaSeconds) override;

    UFUNCTION(BlueprintPure, Category = "Pressure Gate")
    bool IsGateOpen() const { return bGateOpen; }

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pressure Gate")
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pressure Gate")
    TObjectPtr<UStaticMeshComponent> GateMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pressure Gate")
    TObjectPtr<UBoxComponent> LeftPlate;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pressure Gate")
    TObjectPtr<UBoxComponent> RightPlate;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pressure Gate")
    TObjectPtr<UBoxComponent> GateFootprint;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pressure Gate")
    TObjectPtr<UStaticMeshComponent> LeftPlateVisual;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pressure Gate")
    TObjectPtr<UStaticMeshComponent> RightPlateVisual;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pressure Gate", meta = (ClampMin = "0"))
    float CloseDelay = 1.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pressure Gate", meta = (ClampMin = "0"))
    float OpenHeight = 200.f;

protected:
    virtual void BeginPlay() override;

private:
    void SetGateOpen(bool bOpen);

    FVector ClosedGateLocation = FVector(0, 0, 90);
    double LastPlateOccupiedTime = 0;
    bool bGateOpen = false;
};
