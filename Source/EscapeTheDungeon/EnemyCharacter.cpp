#include "EnemyCharacter.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "PaperSpriteComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"

namespace
{
bool IsLivingPlayer(const ACharacter* Player)
{
	if (!IsValid(Player) || Player->IsActorBeingDestroyed()) return false;
	// The playable PaperCharacter owns this flag in Blueprint, without a native player dependency.
	const FBoolProperty* Dead = FindFProperty<FBoolProperty>(Player->GetClass(), TEXT("bIsDead"));
	return !Dead || !Dead->GetPropertyValue_InContainer(Player);
}
}

AEnemyCharacter::AEnemyCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0, 360, 0);
	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);

	EnemyVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EnemyVisual"));
	EnemyVisual->SetupAttachment(GetRootComponent());
	EnemyVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EnemyVisual->SetRelativeLocation(FVector(0, 0, -20));
	EnemyVisual->SetRelativeScale3D(FVector(.6, .6, 1.35));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded()) EnemyVisual->SetStaticMesh(Cube.Object);

	SpriteVisual = CreateDefaultSubobject<UPaperSpriteComponent>(TEXT("SpriteVisual"));
	SpriteVisual->SetupAttachment(GetRootComponent());
	SpriteVisual->SetAbsolute(false, true, false);
	SpriteVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SpriteVisual->SetGenerateOverlapEvents(false);
	SpriteVisual->SetVisibility(false);
}

void AEnemyCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshAppearance();
}

void AEnemyCharacter::RefreshAppearance()
{
	SpriteVisual->SetSprite(AppearanceSprite);
	SpriteVisual->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() + 4.f));
	SpriteVisual->SetWorldRotation(SpriteFacingRotation);
	SpriteVisual->SetVisibility(AppearanceSprite != nullptr);
	EnemyVisual->SetVisibility(AppearanceSprite == nullptr);
}

void AEnemyCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FVector Direction=GetVelocity().GetSafeNormal2D();
	if(bChasing&&ChaseTarget.IsValid())
		Direction=(ChaseTarget->GetActorLocation()-GetActorLocation()).GetSafeNormal2D();
	if(!Direction.IsNearlyZero())
		SpriteVisual->SetWorldRotation(FRotator(SpriteFacingRotation.Pitch,Direction.Rotation().Yaw-90.f+SpriteFacingRotation.Yaw,SpriteFacingRotation.Roll));
}

void AEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();
	MaxHealth = FMath::Max(1.f, MaxHealth);
	CurrentHealth = MaxHealth;
	RefreshAppearance();
	GetCharacterMovement()->MaxWalkSpeed = FMath::Max(1.f, PatrolSpeed);
	bPatrolEnabled = true;
	// Give possession and navigation registration time to finish before the first request.
	GetWorldTimerManager().SetTimer(PatrolTimer, this, &AEnemyCharacter::MoveToCurrentPatrolPoint, .1f, false);
	GetWorldTimerManager().SetTimer(CombatTimer, this, &AEnemyCharacter::UpdateCombat, .2f, true);
}

void AEnemyCharacter::MoveToCurrentPatrolPoint()
{
	if (!bPatrolEnabled || bChasing) return;
	if (!IsValid(PatrolPointA) || !IsValid(PatrolPointB) || PatrolPointA == PatrolPointB)
	{
		StopPatrol();
		return;
	}

	AAIController* AI = Cast<AAIController>(GetController());
	if (!AI)
	{
		PatrolStatus = TEXT("Waiting for AI controller");
		GetWorldTimerManager().SetTimer(PatrolTimer, this, &AEnemyCharacter::MoveToCurrentPatrolPoint, 1.f, false);
		return;
	}
	if (PatrolController.Get() != AI)
	{
		if (PatrolController.IsValid())
			PatrolController->ReceiveMoveCompleted.RemoveDynamic(this, &AEnemyCharacter::HandleMoveCompleted);
		PatrolController = AI;
		AI->ReceiveMoveCompleted.AddUniqueDynamic(this, &AEnemyCharacter::HandleMoveCompleted);
	}

	AActor* Target = CurrentPatrolIndex == 0 ? PatrolPointA.Get() : PatrolPointB.Get();
	PatrolStatus = CurrentPatrolIndex == 0 ? TEXT("Moving to point A") : TEXT("Moving to point B");
	const auto Result = AI->MoveToActor(Target, FMath::Max(1.f, AcceptanceRadius), true, true, false, {}, false);
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
		WaitThenAdvance();
	else if (Result == EPathFollowingRequestResult::Failed)
	{
		PatrolStatus = TEXT("No complete path; retrying in one second");
		GetWorldTimerManager().SetTimer(PatrolTimer, this, &AEnemyCharacter::MoveToCurrentPatrolPoint, 1.f, false);
	}
}

void AEnemyCharacter::HandleMoveCompleted(FAIRequestID RequestID, EPathFollowingResult::Type Result)
{
	if (!bPatrolEnabled || bChasing || IsActorBeingDestroyed()) return;
	if (Result == EPathFollowingResult::Success)
		WaitThenAdvance();
	else
	{
		PatrolStatus = TEXT("Move interrupted; retrying in one second");
		GetWorldTimerManager().SetTimer(PatrolTimer, this, &AEnemyCharacter::MoveToCurrentPatrolPoint, 1.f, false);
	}
}

void AEnemyCharacter::WaitThenAdvance()
{
	PatrolStatus = CurrentPatrolIndex == 0 ? TEXT("Waiting at point A") : TEXT("Waiting at point B");
	// A zero timer rate clears the timer in Unreal, so retain a small positive minimum.
	GetWorldTimerManager().SetTimer(PatrolTimer, this, &AEnemyCharacter::AdvancePatrolPoint,
		FMath::Max(.05f, WaitAtPoint), false);
}

void AEnemyCharacter::AdvancePatrolPoint()
{
	CurrentPatrolIndex = 1 - CurrentPatrolIndex;
	MoveToCurrentPatrolPoint();
}

void AEnemyCharacter::StopPatrol()
{
	bPatrolEnabled = false;
	PatrolStatus = TEXT("Assign two different, valid patrol points");
	GetWorldTimerManager().ClearTimer(PatrolTimer);
	if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
}

void AEnemyCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bPatrolEnabled = false;
	bChasing = false;
	ChaseTarget.Reset();
	GetWorldTimerManager().ClearTimer(PatrolTimer);
	GetWorldTimerManager().ClearTimer(CombatTimer);
	GetWorldTimerManager().ClearTimer(VisualFlashTimer);
	if (PatrolController.IsValid())
		PatrolController->ReceiveMoveCompleted.RemoveDynamic(this, &AEnemyCharacter::HandleMoveCompleted);
	Super::EndPlay(EndPlayReason);
}

void AEnemyCharacter::UpdateCombat()
{
	if (CurrentHealth <= 0.f || IsActorBeingDestroyed()) return;
	AAIController* AI = Cast<AAIController>(GetController());
	if (!AI) return;
	const double Now = GetWorld()->GetTimeSeconds();
	// Spectator pawns in the standalone patrol fixture are deliberately excluded.
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!IsLivingPlayer(Player))
	{
		if (bChasing) ReturnToPatrol();
		return;
	}
	const float DistanceSquared = FVector::DistSquared(GetActorLocation(), Player->GetActorLocation());
	const bool bVisible = AI->LineOfSightTo(Player);
	if (!bChasing)
	{
		if (DistanceSquared > FMath::Square(FMath::Max(1.f, DetectionRadius)) || !bVisible) return;
		bChasing = true;
		ChaseTarget = Player;
		LastSeenTime = Now;
		NextChaseRequestTime = Now;
		GetWorldTimerManager().ClearTimer(PatrolTimer);
		AI->StopMovement();
	}
	else if (ChaseTarget.Get() != Player)
	{
		ReturnToPatrol();
		return;
	}
	if (bVisible) LastSeenTime = Now;
	if (DistanceSquared > FMath::Square(FMath::Max(DetectionRadius, LoseRadius)) ||
		(!bVisible && Now - LastSeenTime >= FMath::Max(0.f, LoseSightDelay)))
	{
		ReturnToPatrol();
		return;
	}
	// Navigation reaches a goal in the ground plane. Different capsule center heights
	// must not leave a gap where MoveTo is finished but melee can never begin.
	const bool bVerticalOverlap=FMath::Abs(GetActorLocation().Z-Player->GetActorLocation().Z)
		<=GetSimpleCollisionHalfHeight()+Player->GetSimpleCollisionHalfHeight();
	if (bVisible && bVerticalOverlap && FVector::DistSquared2D(GetActorLocation(),Player->GetActorLocation()) <= FMath::Square(FMath::Max(1.f, AttackRange)))
	{
		AI->StopMovement();
		PatrolStatus = TEXT("Attacking player");
		if (Now >= NextAttackTime)
		{
			NextAttackTime = Now + FMath::Max(.2f, AttackCooldown);
			UGameplayStatics::ApplyDamage(Player, FMath::Max(0.f, AttackDamage), AI, this, nullptr);
			SpriteVisual->SetSpriteColor(FLinearColor(1.f, .75f, .25f));
			GetWorldTimerManager().SetTimer(VisualFlashTimer, this, &AEnemyCharacter::ResetVisualFlash, .15f, false);
		}
		return;
	}
	PatrolStatus = TEXT("Chasing player");
	// MoveToActor tracks a moving goal. Only retry a finished/failed request, at most once a second.
	if (AI->GetMoveStatus() == EPathFollowingStatus::Idle && Now >= NextChaseRequestTime)
	{
		NextChaseRequestTime = Now + 1.f;
		AI->MoveToActor(Player, FMath::Max(1.f, AttackRange - Player->GetSimpleCollisionRadius() - 10.f),
			false, true, false, {}, false);
	}
}

void AEnemyCharacter::ReturnToPatrol()
{
	// Keep the chase guard raised while cancelling its request, so its abort cannot advance patrol.
	if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	bChasing = false;
	ChaseTarget.Reset();
	bPatrolEnabled = true;
	MoveToCurrentPatrolPoint();
}

float AEnemyCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	if (!CanBeDamaged() || IsActorBeingDestroyed() || CurrentHealth <= 0.f ||
		!FMath::IsFinite(DamageAmount) || DamageAmount <= 0.f) return 0.f;
	const float AppliedDamage = FMath::Clamp(Super::TakeDamage(FMath::Min(DamageAmount, CurrentHealth),
		DamageEvent, EventInstigator, DamageCauser), 0.f, CurrentHealth);
	CurrentHealth -= AppliedDamage;
	if (CurrentHealth <= 0.f)
	{
		PatrolStatus = TEXT("Dead");
		Destroy();
	}
	else if (AppliedDamage > 0.f)
	{
		SpriteVisual->SetSpriteColor(FLinearColor(1.f, .25f, .25f));
		GetWorldTimerManager().SetTimer(VisualFlashTimer, this, &AEnemyCharacter::ResetVisualFlash, .15f, false);
	}
	return AppliedDamage;
}

float AEnemyCharacter::GetHealthFraction() const
{
	return MaxHealth > 0.f ? FMath::Clamp(CurrentHealth / MaxHealth, 0.f, 1.f) : 0.f;
}

void AEnemyCharacter::ResetVisualFlash()
{
	SpriteVisual->SetSpriteColor(FLinearColor::White);
}
