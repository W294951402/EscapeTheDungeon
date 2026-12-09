#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Navigation/PathFollowingComponent.h"
#include "TimerManager.h"
#include "EnemyCharacter.generated.h"

class AAIController;
class UPaperSprite;
class UPaperSpriteComponent;
class UStaticMeshComponent;

UCLASS()
class ESCAPETHEDUNGEON_API AEnemyCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AEnemyCharacter();

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser) override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Enemy|Patrol")
	TObjectPtr<AActor> PatrolPointA = nullptr;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Enemy|Patrol")
	TObjectPtr<AActor> PatrolPointB = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Patrol", meta = (ClampMin = "1"))
	float PatrolSpeed = 240.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Patrol", meta = (ClampMin = "0"))
	float WaitAtPoint = .75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Patrol", meta = (ClampMin = "1"))
	float AcceptanceRadius = 50.f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Enemy|Patrol")
	FString PatrolStatus = TEXT("Not started");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat", meta = (ClampMin = "1"))
	float DetectionRadius = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat", meta = (ClampMin = "1"))
	float LoseRadius = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat", meta = (ClampMin = "0"))
	float LoseSightDelay = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat", meta = (ClampMin = "1"))
	float AttackRange = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat", meta = (ClampMin = "0"))
	float AttackDamage = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat", meta = (ClampMin = "0.2"))
	float AttackCooldown = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Health", meta = (ClampMin = "1"))
	float MaxHealth = 60.f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Enemy|Health")
	float CurrentHealth = 60.f;

	UFUNCTION(BlueprintPure, Category = "Enemy|Health")
	float GetHealthFraction() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Appearance")
	TObjectPtr<UPaperSprite> AppearanceSprite = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Appearance")
	FRotator SpriteFacingRotation = FRotator(0.f, 0.f, 90.f);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Appearance")
	TObjectPtr<UStaticMeshComponent> EnemyVisual;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Appearance")
	TObjectPtr<UPaperSpriteComponent> SpriteVisual;

private:
	void MoveToCurrentPatrolPoint();
	void WaitThenAdvance();
	void AdvancePatrolPoint();
	void StopPatrol();
	void UpdateCombat();
	void ReturnToPatrol();
	void RefreshAppearance();
	void ResetVisualFlash();

	UFUNCTION()
	void HandleMoveCompleted(FAIRequestID RequestID, EPathFollowingResult::Type Result);

	TWeakObjectPtr<AAIController> PatrolController;
	FTimerHandle PatrolTimer;
	FTimerHandle CombatTimer;
	FTimerHandle VisualFlashTimer;
	TWeakObjectPtr<ACharacter> ChaseTarget;
	double LastSeenTime = 0;
	double NextAttackTime = 0;
	double NextChaseRequestTime = 0;
	int32 CurrentPatrolIndex = 0;
	bool bPatrolEnabled = false;
	bool bChasing = false;
};
