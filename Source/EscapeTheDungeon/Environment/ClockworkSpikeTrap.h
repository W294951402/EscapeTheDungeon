#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ClockworkSpikeTrap.generated.h"

class ASpikeHazard;
class UAudioComponent;
class UMaterialInterface;
class USceneComponent;
class USoundBase;
class UStaticMeshComponent;

/** Cycles a dungeon spike bed and its existing damage trigger together. */
UCLASS()
class ESCAPETHEDUNGEON_API AClockworkSpikeTrap : public AActor
{
	GENERATED_BODY()

public:
	AClockworkSpikeTrap();

	/** Attach spike visuals here in their fully raised pose. The grate stays fixed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Trap")
	TObjectPtr<USceneComponent> SpikeCarrier;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Trap")
	TObjectPtr<ASpikeHazard> DamageHazard;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Trap|Warning")
	TObjectPtr<UMaterialInterface> WarningMaterial;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Trap|Warning")
	TObjectPtr<USoundBase> WarningSound;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Trap|Warning")
	TObjectPtr<UStaticMeshComponent> WarningStripNorth;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Trap|Warning")
	TObjectPtr<UStaticMeshComponent> WarningStripSouth;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Trap|Warning")
	TObjectPtr<UAudioComponent> WarningAudio;

	virtual void Tick(float DeltaSeconds) override;
	virtual void Reset() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UpdateTrap();
	void PlayWarning();

	float CycleTime = 0.f;
};
