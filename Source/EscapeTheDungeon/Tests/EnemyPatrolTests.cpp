#if WITH_DEV_AUTOMATION_TESTS

#include "../EnemyCharacter.h"
#include "AIController.h"
#include "Engine/Engine.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "PhysicsEngine/BodySetup.h"
#include "UnrealClient.h"

namespace
{
UWorld* FindPatrolTestWorld()
{
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) return Context.World();
    return nullptr;
}

class FCheckPatrol : public IAutomationLatentCommand
{
public:
    explicit FCheckPatrol(FAutomationTestBase* InTest) : Test(InTest) {}

    virtual bool Update() override
    {
        UWorld* World = FindPatrolTestWorld();
        if (!World) { Test->AddError(TEXT("Run -game on EnemyAITest")); return true; }
        if (!bPrepared)
        {
            AEnemyCharacter* Original = nullptr;
            for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
                if (It->PatrolPointA && It->PatrolPointB) { Original = *It; break; }
            if (!Original) { Test->AddError(TEXT("Test map needs an enemy with both patrol points assigned")); return true; }
            // Ordinary Chaos overlap queries can report boundary contact. Validate
            // positive penetration detection on the actual simple-collision fixture
            // before using MTD to distinguish contact from intersection on its route.
            for(TActorIterator<AActor> It(World);It;++It)
            {
                FVector O,E;It->GetActorBounds(true,O,E);
                if(FMath::Abs(O.X)<.01&&FMath::Abs(O.Y)<.01&&FMath::IsNearlyEqual(E.X,150.,.01)&&FMath::IsNearlyEqual(E.Y,50.,.01)&&FMath::IsNearlyEqual(E.Z,150.,.01))
                    ValidatedObstacle=It->FindComponentByClass<UStaticMeshComponent>();
            }
            auto* Obstacle=Cast<UStaticMeshComponent>(ValidatedObstacle.Get());
            auto* Setup=Obstacle?Obstacle->GetBodySetup():nullptr;
            if(!Obstacle||!Setup||Setup->AggGeom.GetElementCount()==0){Test->AddError(TEXT("Obstacle penetration fixture requires a valid simple collision body"));return true;}
            const float Radius=Original->GetCapsuleComponent()->GetScaledCapsuleRadius();
            const auto Shape=FCollisionShape::MakeCapsule(Radius,Original->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
            const FVector Center=Obstacle->Bounds.Origin;
            for(const FVector Probe:{Center,Center+FVector(150+Radius*.5f,-50-Radius*.5f,0)})
            {
                FMTDResult MTD;const bool Detected=Obstacle->ComputePenetration(MTD,Shape,Probe,FQuat::Identity);
                if(!Test->TestTrue(TEXT("Controlled center/corner penetration must be detected with positive depth"),Detected&&MTD.Distance>0.f))return true;
            }
            const FTransform SpawnAtA(Original->PatrolPointA->GetActorLocation() + FVector(0, 0, 90));
            TestEnemy = World->SpawnActorDeferred<AEnemyCharacter>(AEnemyCharacter::StaticClass(), SpawnAtA,
                nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if (!TestEnemy.IsValid()) { Test->AddError(TEXT("Could not prepare round-trip enemy")); return true; }
            TestEnemy->PatrolPointA = Original->PatrolPointA;
            TestEnemy->PatrolPointB = Original->PatrolPointB;
            TestEnemy->PatrolSpeed = Original->PatrolSpeed;
            TestEnemy->WaitAtPoint = Original->WaitAtPoint;
            if (auto* OldVisual = Original->FindComponentByClass<UStaticMeshComponent>())
                if (auto* NewVisual = TestEnemy->FindComponentByClass<UStaticMeshComponent>())
                    NewVisual->SetMaterial(0, OldVisual->GetMaterial(0));
            Original->Destroy();
            UGameplayStatics::FinishSpawningActor(TestEnemy.Get(), SpawnAtA);
            bPrepared = true;
            return false;
        }
        AEnemyCharacter* Enemy = TestEnemy.Get();
        if (!Enemy) { Test->AddError(TEXT("Round-trip enemy disappeared")); return true; }

        const double Now = World->GetTimeSeconds();
        if (StartTime < 0) StartTime = Now;
        const FVector Location = Enemy->GetActorLocation();
        const float ToA = FVector::Dist2D(Location, Enemy->PatrolPointA->GetActorLocation());
        const float ToB = FVector::Dist2D(Location, Enemy->PatrolPointB->GetActorLocation());
        LargestSidewaysDistance = FMath::Max(LargestSidewaysDistance, FMath::Abs(Location.X));
        FCollisionQueryParams Query(SCENE_QUERY_STAT(EnemyPatrolCollisionTest), false, Enemy);
        const bool bBlocked=World->OverlapBlockingTestByChannel(Location, Enemy->GetActorQuat(), ECC_Pawn,
            FCollisionShape::MakeCapsule(Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius(),
                                        Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), Query);
        if(bBlocked)
        {
            TArray<FOverlapResult> Hits;
            World->OverlapMultiByChannel(Hits,Location,Enemy->GetActorQuat(),ECC_Pawn,
                FCollisionShape::MakeCapsule(Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius(),Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),Query);
            bool FoundBlocker=false;
            for(const auto& Hit:Hits)if(Hit.bBlockingHit)
            {
                FoundBlocker=true;
                FMTDResult Penetration;
                const bool HasMTD=Hit.GetComponent()&&Hit.GetComponent()->ComputePenetration(Penetration,
                    FCollisionShape::MakeCapsule(Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius(),Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),Location,Enemy->GetActorQuat());
                if(!bLoggedContact)Test->AddInfo(FString::Printf(TEXT("Patrol raw contact at %s: actor %s component %s, MTD=%d depth=%.9f"),*Location.ToString(),*GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()),HasMTD,Penetration.Distance));
                // A failed MTD call is accepted only for the positively-probed
                // fixture. Null or unsupported blockers remain a failure.
                bEnteredBlockingGeometry|=(HasMTD&&Penetration.Distance>0.f)||(!HasMTD&&Hit.GetComponent()!=ValidatedObstacle.Get());
            }
            bEnteredBlockingGeometry|=!FoundBlocker;bLoggedContact=true;
        }
        if (FMath::Abs(Location.Y) < 30)
        {
            bCrossedObstaclePlane = true;
            // The fixture obstacle is 300 units wide. At its middle, the whole capsule must clear its side.
            MinimumSideClearance = FMath::Min(MinimumSideClearance,
                FMath::Abs(Location.X) - 150.f - Enemy->GetSimpleCollisionRadius());
        }
        if (ToB < 110)
        {
            VisitedB = true;
            if (Enemy->GetVelocity().Size2D() < 2)
            {
                if (PauseStarted < 0) PauseStarted = Now;
                LongestPause = FMath::Max(LongestPause, Now - PauseStarted);
            }
            else PauseStarted = -1;
        }
        if (VisitedB && ToA < 110 && Now - StartTime > 2)
        {
            Test->AddInfo(FString::Printf(TEXT("Measured maximum sideways displacement: %.2f; capsule radius: %.2f"),
                LargestSidewaysDistance, Enemy->GetSimpleCollisionRadius()));
            Test->TestTrue(TEXT("Enemy crosses the obstacle plane"), bCrossedObstaclePlane);
            Test->TestTrue(TEXT("Whole enemy capsule clears the obstacle side"), MinimumSideClearance >= -.5f);
            Test->TestFalse(TEXT("Enemy never positively penetrates blocking geometry during the route"), bEnteredBlockingGeometry);
            Test->TestTrue(TEXT("Enemy pauses at a patrol point"), LongestPause >= .3);
            Test->TestTrue(TEXT("Enemy remains on the floor"), FMath::Abs(Location.Z - InitialGroundZ) < 20);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir() / TEXT("Saved/Screenshots/EnemyPatrol.png"), false, false);
            return true;
        }
        if (InitialGroundZ == 0) InitialGroundZ = Location.Z;
        if (Now - StartTime > 16)
        {
            Test->AddError(FString::Printf(TEXT("Enemy must reach B and return to A. VisitedB=%d; distance to B=%.0f, to A=%.0f"), VisitedB, ToB, ToA));
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase* Test;
    TWeakObjectPtr<AEnemyCharacter> TestEnemy;
    TWeakObjectPtr<UPrimitiveComponent> ValidatedObstacle;
    bool bPrepared = false;
    double StartTime = -1;
    double PauseStarted = -1;
    double LongestPause = 0;
    float LargestSidewaysDistance = 0;
    double InitialGroundZ = 0;
    bool VisitedB = false;
    bool bCrossedObstaclePlane = false;
    bool bEnteredBlockingGeometry = false;
    bool bLoggedContact = false;
    double MinimumSideClearance = TNumericLimits<double>::Max();
};

class FCheckInvalidPatrol : public IAutomationLatentCommand
{
public:
    explicit FCheckInvalidPatrol(FAutomationTestBase* InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = FindPatrolTestWorld();
        if (!World) { Test->AddError(TEXT("Game world missing")); return true; }
        if (!bSpawned)
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Enemy = World->SpawnActor<AEnemyCharacter>(FVector(-650, -650, 150), FRotator::ZeroRotator, Params);
            bSpawned = true;
            if (!Enemy.IsValid()) { Test->AddError(TEXT("Could not spawn missing-points test enemy")); return true; }
            StartTime = World->GetTimeSeconds();
            return false;
        }
        if (!Enemy.IsValid()) { Test->AddError(TEXT("Enemy was unexpectedly destroyed with missing patrol points")); return true; }
        if (World->GetTimeSeconds() - StartTime < 1) return false;
        Test->TestTrue(TEXT("Missing patrol points do not cause horizontal movement"),
            FVector::Dist2D(Enemy->GetActorLocation(), FVector(-650, -650, 0)) < 10);
        Test->TestTrue(TEXT("Enemy stays valid with missing points"), IsValid(Enemy.Get()));
        Enemy->Destroy();
        return true;
    }
private:
    FAutomationTestBase* Test;
    TWeakObjectPtr<AEnemyCharacter> Enemy;
    double StartTime = 0;
    bool bSpawned = false;
};

class FCheckPathRecovery : public IAutomationLatentCommand
{
public:
    explicit FCheckPathRecovery(FAutomationTestBase* InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = FindPatrolTestWorld();
        if (!World) { Test->AddError(TEXT("Game world missing")); return true; }
        const double Now = World->GetTimeSeconds();
        if (StartTime < 0) StartTime = Now;
        if (Now - StartTime > 8) { Test->AddError(TEXT("Failed path did not recover within the test deadline")); Cleanup(); return true; }
        if (Phase == 0)
        {
            auto* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, FVector(-650, 0, 0), FVector(-650, 350, 0));
            if (!Path || !Path->IsValid() || Path->IsPartial()) return false;
            PointA = World->SpawnActor<ATargetPoint>(FVector(-650, 0, 5), FRotator::ZeroRotator);
            PointB = World->SpawnActor<ATargetPoint>(FVector(-650, 3000, 5), FRotator::ZeroRotator);
            Enemy = World->SpawnActorDeferred<AEnemyCharacter>(AEnemyCharacter::StaticClass(), FTransform(FVector(-650, 0, 90)),
                nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if (!Enemy.IsValid() || !PointA.IsValid() || !PointB.IsValid()) { Test->AddError(TEXT("Recovery fixture failed to spawn")); Cleanup(); return true; }
            Enemy->PatrolPointA = PointA.Get();
            Enemy->PatrolPointB = PointB.Get();
            Enemy->WaitAtPoint = 0;
            UGameplayStatics::FinishSpawningActor(Enemy.Get(), FTransform(FVector(-650, 0, 90)));
            Phase = 1;
            return false;
        }
        if (!Enemy.IsValid()) { Test->AddError(TEXT("Recovery test enemy disappeared")); Cleanup(); return true; }
        if (Phase == 1 && Enemy->PatrolStatus.Contains(TEXT("retrying")))
        {
            Test->TestTrue(TEXT("Unreachable goal does not move the enemy away from A"),
                FVector::Dist2D(Enemy->GetActorLocation(), PointA->GetActorLocation()) < 10);
            PointB->SetActorLocation(FVector(-650, 350, 5));
            RepairedAt = Now;
            Phase = 2;
        }
        if (Phase == 2 && Now - RepairedAt >= .5)
        {
            Test->TestTrue(TEXT("Retry waits instead of issuing a move every frame"),
                FVector::Dist2D(Enemy->GetActorLocation(), PointA->GetActorLocation()) < 10);
            Phase = 3;
        }
        if (Phase == 3 && FVector::Dist2D(Enemy->GetActorLocation(), PointB->GetActorLocation()) < 110)
        {
            Test->TestTrue(TEXT("Patrol recovers after the goal becomes reachable"), Now - RepairedAt >= .8);
            Cleanup();
            return true;
        }
        return false;
    }
private:
    void Cleanup()
    {
        if (Enemy.IsValid()) Enemy->Destroy();
        if (PointA.IsValid()) PointA->Destroy();
        if (PointB.IsValid()) PointB->Destroy();
    }
    FAutomationTestBase* Test;
    TWeakObjectPtr<AEnemyCharacter> Enemy;
    TWeakObjectPtr<ATargetPoint> PointA, PointB;
    double StartTime = -1, RepairedAt = 0;
    int32 Phase = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyPatrolRoundTripTest, "EscapeTheDungeon.Enemy.PatrolRoundTrip",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FEnemyPatrolRoundTripTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCheckPatrol(this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyMissingPointsTest, "EscapeTheDungeon.Enemy.MissingPatrolPoints",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FEnemyMissingPointsTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCheckInvalidPatrol(this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyRecoveryTest, "EscapeTheDungeon.Enemy.FailedPathRecovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FEnemyRecoveryTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCheckPathRecovery(this));
    return true;
}
#endif
