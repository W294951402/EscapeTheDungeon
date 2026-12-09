#if WITH_DEV_AUTOMATION_TESTS

#include "../EnemyCharacter.h"
#include "Engine/Engine.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "UObject/UnrealType.h"

namespace
{
UWorld* FindCombatTestWorld()
{
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) return Context.World();
    return nullptr;
}

class FCheckCombatLoop : public IAutomationLatentCommand
{
public:
    explicit FCheckCombatLoop(FAutomationTestBase* InTest) : Test(InTest) {}

    virtual bool Update() override
    {
        UWorld* World = FindCombatTestWorld();
        if (!World) { Test->AddError(TEXT("Run CombatLoop in -game on EnemyAITest")); return true; }
        const double Now = World->GetTimeSeconds();
        if (StartedAt < 0) StartedAt = Now;
        if (Now - StartedAt > 16)
        {
            Test->AddError(FString::Printf(TEXT("Combat fixture timed out in phase %d; status: %s"),
                Phase, Enemy.IsValid() ? *Enemy->PatrolStatus : TEXT("missing enemy")));
            Cleanup();
            return true;
        }
        if (Phase == 0)
        {
            auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World,
                FVector(-650, 0, 0), FVector(-650, 450, 0));
            if (!Path || !Path->IsValid() || Path->IsPartial()) return false;
            APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
            UClass* PlayerClass = LoadClass<ACharacter>(nullptr, TEXT("/Game/Player/BP_Player.BP_Player_C"));
            if (!PC || !PlayerClass) return Fail(TEXT("Real player class/controller is missing"));
            Controller = PC;
            OriginalPawn = PC->GetPawn();
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Player = World->SpawnActor<ACharacter>(PlayerClass, FVector(-650, 450, 90), FRotator::ZeroRotator, Params);
            PointA = World->SpawnActor<ATargetPoint>(FVector(-650, 0, 5), FRotator::ZeroRotator);
            PointB = World->SpawnActor<ATargetPoint>(FVector(-650, -350, 5), FRotator::ZeroRotator);
            if (!Player.IsValid() || !PointA.IsValid() || !PointB.IsValid()) return Fail(TEXT("Combat fixture spawn failed"));
            Health = FindFProperty<FNumericProperty>(PlayerClass, TEXT("CurrentHealth"));
            Dead = FindFProperty<FBoolProperty>(PlayerClass, TEXT("bIsDead"));
            if (!Health || !Health->IsFloatingPoint() || !Dead) return Fail(TEXT("Player health/death contract is missing"));
            PC->Possess(Player.Get());
            InitialHealth = ReadPlayerHealth();
            Enemy = World->SpawnActorDeferred<AEnemyCharacter>(AEnemyCharacter::StaticClass(),
                FTransform(FVector(-650, 0, 90)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if (!Enemy.IsValid()) return Fail(TEXT("Combat enemy spawn failed"));
            Enemy->PatrolPointA = PointA.Get();
            Enemy->PatrolPointB = PointB.Get();
            UGameplayStatics::FinishSpawningActor(Enemy.Get(), FTransform(FVector(-650, 0, 90)));
            Phase = 1;
            return false;
        }
        if (!Enemy.IsValid() || !Player.IsValid()) return Fail(TEXT("Combat actors disappeared"));
        const float CurrentHealth = ReadPlayerHealth();
        if (Phase == 1)
        {
            bSawChase |= Enemy->PatrolStatus.Contains(TEXT("Chasing"));
            if (CurrentHealth >= InitialHealth) return false;
            Test->TestTrue(TEXT("Enemy detects and chases the real player"), bSawChase);
            Test->TestEqual(TEXT("First melee hit deals ten damage"), CurrentHealth, InitialHealth - 10.f);
            Test->TestTrue(TEXT("Enemy reaches melee range before damage"),
                FVector::Dist2D(Enemy->GetActorLocation(), Player->GetActorLocation()) <= 121.f);
            FirstHitAt = Now;
            Phase = 2;
            return false;
        }
        if (Phase == 2)
        {
            if (Now - FirstHitAt < .65)
            {
                Test->TestEqual(TEXT("Cooldown prevents damage on each sensing update"), CurrentHealth, InitialHealth - 10.f);
                return false;
            }
            if (CurrentHealth >= InitialHealth - 10.f) return false;
            Test->TestTrue(TEXT("Second attack observes a one-second cooldown"), Now - FirstHitAt >= .9);
            Test->TestEqual(TEXT("Second melee hit deals another ten damage"), CurrentHealth, InitialHealth - 20.f);
            Player->SetActorLocation(FVector(-650, 2000, 90));
            LastPhaseAt = Now;
            Phase = 3;
            return false;
        }
        if (Phase == 3)
        {
            if (Now - LastPhaseAt < .5) return false;
            Test->TestFalse(TEXT("Enemy stops chasing a player beyond the lose radius"),
                Enemy->PatrolStatus.Contains(TEXT("Chasing")) || Enemy->PatrolStatus.Contains(TEXT("Attacking")));
            Test->TestTrue(TEXT("Enemy resumes its assigned patrol"),
                Enemy->PatrolStatus.Contains(TEXT("point A")) || Enemy->PatrolStatus.Contains(TEXT("point B")));
            Player->SetActorLocation(Enemy->GetActorLocation() + FVector(0, 200, 0));
            LastPhaseAt = Now;
            Phase = 4;
            return false;
        }
        if (Phase == 4)
        {
            if (!Enemy->PatrolStatus.Contains(TEXT("Chasing")) && !Enemy->PatrolStatus.Contains(TEXT("Attacking"))) return false;
            Dead->SetPropertyValue_InContainer(Player.Get(), true);
            LastPhaseAt = Now;
            Phase = 5;
            return false;
        }
        if (Now - LastPhaseAt < .5) return false;
        Test->TestFalse(TEXT("Enemy stops chasing/attacking a dead player"),
            Enemy->PatrolStatus.Contains(TEXT("Chasing")) || Enemy->PatrolStatus.Contains(TEXT("Attacking")));
        Cleanup();
        return true;
    }

private:
    float ReadPlayerHealth() const
    {
        return static_cast<float>(Health->GetFloatingPointPropertyValue(Health->ContainerPtrToValuePtr<void>(Player.Get())));
    }
    bool Fail(const TCHAR* Message) { Test->AddError(Message); Cleanup(); return true; }
    void Cleanup()
    {
        if (Enemy.IsValid()) Enemy->Destroy();
        if (Controller.IsValid() && OriginalPawn.IsValid()) Controller->Possess(OriginalPawn.Get());
        if (Player.IsValid()) Player->Destroy();
        if (PointA.IsValid()) PointA->Destroy();
        if (PointB.IsValid()) PointB->Destroy();
    }
    FAutomationTestBase* Test;
    TWeakObjectPtr<AEnemyCharacter> Enemy;
    TWeakObjectPtr<ACharacter> Player;
    TWeakObjectPtr<ATargetPoint> PointA, PointB;
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<APawn> OriginalPawn;
    FNumericProperty* Health = nullptr;
    FBoolProperty* Dead = nullptr;
    double StartedAt = -1, FirstHitAt = 0, LastPhaseAt = 0;
    float InitialHealth = 0;
    int32 Phase = 0;
    bool bSawChase = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyDamageDeathTest, "EscapeTheDungeon.Enemy.DamageAndDeath",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FEnemyDamageDeathTest::RunTest(const FString&)
{
    UWorld* World = FindCombatTestWorld();
    if (!World) { AddError(TEXT("Run this test in a -game world")); return false; }
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(FVector(-650, -650, 150), FRotator::ZeroRotator, Params);
    if (!Enemy) { AddError(TEXT("Could not spawn damage test enemy")); return false; }

    TestEqual(TEXT("New enemy starts with full health"), Enemy->GetHealthFraction(), 1.f);
    UGameplayStatics::ApplyDamage(Enemy, 20.f, nullptr, nullptr, nullptr);
    TestFalse(TEXT("A partial hit leaves the enemy alive"), Enemy->IsActorBeingDestroyed());
    TestTrue(TEXT("Partial damage is reflected in normalized health"),
        FMath::IsNearlyEqual(Enemy->GetHealthFraction(), 2.f / 3.f));
    TestEqual(TEXT("Negative damage is ignored"), UGameplayStatics::ApplyDamage(Enemy, -10.f, nullptr, nullptr, nullptr), 0.f);
    TestTrue(TEXT("Negative damage cannot heal the enemy"),
        FMath::IsNearlyEqual(Enemy->GetHealthFraction(), 2.f / 3.f));
    UGameplayStatics::ApplyDamage(Enemy, 40.f, nullptr, nullptr, nullptr);
    TestTrue(TEXT("Accumulated 60 damage destroys the enemy"), Enemy->IsActorBeingDestroyed());
    if (!Enemy->IsActorBeingDestroyed()) Enemy->Destroy();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyCombatLoopTest, "EscapeTheDungeon.Enemy.CombatLoop",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FEnemyCombatLoopTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCheckCombatLoop(this));
    return true;
}

#endif
