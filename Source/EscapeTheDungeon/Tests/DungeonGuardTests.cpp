#if WITH_DEV_AUTOMATION_TESTS
#include "../EnemyCharacter.h"
#include "../FinalPlayerController.h"
#include "AIController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "PaperSpriteComponent.h"
#include "UObject/UnrealType.h"

namespace
{
double GuardTestHealth(ACharacter* P)
{
    const auto* H=FindFProperty<FNumericProperty>(P->GetClass(),TEXT("CurrentHealth"));
    return H?H->GetFloatingPointPropertyValue(H->ContainerPtrToValuePtr<void>(P)):-1;
}
class FActualDungeonGuard : public IAutomationLatentCommand
{
public:
    explicit FActualDungeonGuard(FAutomationTestBase* T):Test(T),Started(FPlatformTime::Seconds()){}
    bool Update() override
    {
        UWorld* W=nullptr;for(const auto& C:GEngine->GetWorldContexts())if(C.WorldType==EWorldType::Game)W=C.World();
        if(FPlatformTime::Seconds()-Started>30){Test->AddError(FString::Printf(TEXT("Actual guard test timed out in phase %d"),Phase));return true;}
        if(!W)return false;
        if(Phase==5)return W!=OldWorld.Get()&&W->GetTimeSeconds()>1;
        auto* P=UGameplayStatics::GetPlayerCharacter(W,0);
        auto* PC=Cast<AFinalPlayerController>(UGameplayStatics::GetPlayerController(W,0));
        if(!P||!PC){Test->AddError(TEXT("Run this test on the actual Dungeon_Blockout"));return true;}
        const double Now=W->GetTimeSeconds();if(Now<2)return false;
        if(Phase==0)
        {
            for(TActorIterator<AEnemyCharacter> It(W);It;++It){Enemy=*It;break;}
            if(!Enemy.IsValid()){Test->AddError(TEXT("Actual dungeon guard is missing"));return true;}
            auto* Nav=UNavigationSystemV1::GetCurrent(W);
            Test->AddInfo(FString::Printf(TEXT("Runtime navigation system=%s main data=%s"),*GetNameSafe(Nav),*GetNameSafe(Nav?Nav->GetDefaultNavDataInstance():nullptr)));
            if(Nav){Test->AddInfo(FString::Printf(TEXT("Runtime build locked=%d in progress=%d bounds=%d"),Nav->IsNavigationBuildingLocked(),Nav->IsNavigationBuildInProgress(),Nav->GetNavigationBounds().Num()));for(const auto& B:Nav->GetNavigationBounds())Test->AddInfo(TEXT("Registered nav bounds ")+B.AreaBox.ToString());}
            for(TActorIterator<ANavigationData> It(W);It;++It)Test->AddInfo(FString::Printf(TEXT("Runtime nav actor %s agent radius %.1f height %.1f generation %d"),*It->GetName(),It->GetConfig().AgentRadius,It->GetConfig().AgentHeight,int32(It->GetRuntimeGenerationMode())));
            for(TActorIterator<AActor> It(W);It;++It)
            {
                FVector O,E;It->GetActorBounds(false,O,E);
                if(It->IsA<ANavMeshBoundsVolume>())Test->AddInfo(FString::Printf(TEXT("Runtime nav bounds %s origin %s extent %s"),*It->GetName(),*O.ToString(),*E.ToString()));
                if(O.Z<10&&E.X>250&&E.Y>250)
                    for(auto* C:It->GetComponents())if(auto* M=Cast<UStaticMeshComponent>(C))Test->AddInfo(FString::Printf(TEXT("Floor %s mesh %s collision %d can nav %d is nav %d pawn response %d origin %s extent %s"),*It->GetName(),*GetNameSafe(M->GetStaticMesh()),int32(M->GetCollisionEnabled()),M->CanEverAffectNavigation(),M->IsNavigationRelevant(),int32(M->GetCollisionResponseToChannel(ECC_Pawn)),*O.ToString(),*E.ToString()));
            }
            auto* Path=UNavigationSystemV1::FindPathToLocationSynchronously(W,Enemy->GetActorLocation(),Enemy->PatrolPointB->GetActorLocation(),Enemy.Get());
            Test->TestTrue(TEXT("The actual dungeon has a complete guard navigation path"),Path&&Path->IsValid()&&!Path->IsPartial());
            PatrolOrigin=Enemy->GetActorLocation();PhaseTime=Now;Phase=1;return false;
        }
        if(!Enemy.IsValid()){Test->AddError(TEXT("Dungeon guard disappeared"));return true;}
        if(Phase==1)
        {
            PatrolDistance=FMath::Max(PatrolDistance,FVector::Dist2D(PatrolOrigin,Enemy->GetActorLocation()));
            if(Now-PhaseTime<3)return false;
            Test->TestTrue(TEXT("The placed dungeon guard actually patrols"),PatrolDistance>150);
            if(auto* AI=Cast<AAIController>(Enemy->GetController()))AI->StopMovement();
            Enemy->TeleportTo(FVector(1500,-80,88.15),FRotator::ZeroRotator,false,true);
            P->TeleportTo(FVector(1608,-80,32.15),P->GetActorRotation(),false,true);
            P->GetCharacterMovement()->DisableMovement();HealthBefore=GuardTestHealth(P);
            PhaseTime=Now;Phase=2;return false;
        }
        if(Phase==2)
        {
            if(Now-PhaseTime<1.6)return false;
            auto* Sprite=Enemy->FindComponentByClass<UPaperSpriteComponent>();
            const FVector Toward=(P->GetActorLocation()-Enemy->GetActorLocation()).GetSafeNormal2D();
            // This guard artwork faces DOWN in its texture, unlike the north-facing player.
            Test->TestTrue(TEXT("The guard's face points toward the nearby player"),Sprite&&FVector::DotProduct(-Sprite->GetUpVector().GetSafeNormal2D(),Toward)>.95);
            Test->TestTrue(TEXT("A stationary player inside horizontal melee range is attacked without a reach dead zone"),GuardTestHealth(P)<HealthBefore);
            Test->AddInfo(FString::Printf(TEXT("Placed guard: patrol %.1f, status %s, horizontal %.1f, center distance %.1f, health %.0f -> %.0f, velocity %s"),PatrolDistance,*Enemy->PatrolStatus,FVector::Dist2D(P->GetActorLocation(),Enemy->GetActorLocation()),FVector::Dist(P->GetActorLocation(),Enemy->GetActorLocation()),HealthBefore,GuardTestHealth(P),*Enemy->GetVelocity().ToString()));
            PursuitOrigin=Enemy->GetActorLocation();P->TeleportTo(FVector(1850,-80,32.15),P->GetActorRotation(),false,true);
            PhaseTime=Now;Phase=3;return false;
        }
        if(Phase==3)
        {
            PursuitDistance=FMath::Max(PursuitDistance,FVector::Dist2D(PursuitOrigin,Enemy->GetActorLocation()));
            if(Now-PhaseTime<2.8)return false;
            Test->TestTrue(TEXT("The actual guard resumes moving when the player retreats"),PursuitDistance>100);
            Test->AddInfo(FString::Printf(TEXT("Placed guard pursuit: %.1f, status %s"),PursuitDistance,*Enemy->PatrolStatus));
            const FVector Corridor(1000,0,32.15);
            auto* Path=UNavigationSystemV1::FindPathToLocationSynchronously(W,Enemy->GetActorLocation(),Corridor,Enemy.Get());
            Test->TestTrue(TEXT("Navigation covers the connected entrance corridor, not only the guard room"),Path&&Path->IsValid()&&!Path->IsPartial());
            CorridorOrigin=Enemy->GetActorLocation();P->TeleportTo(Corridor,P->GetActorRotation(),false,true);
            PhaseTime=Now;Phase=4;return false;
        }
        CorridorDistance=FMath::Max(CorridorDistance,FVector::Dist2D(CorridorOrigin,Enemy->GetActorLocation()));
        if(Now-PhaseTime<3)return false;
        Test->TestTrue(TEXT("The guard follows a retreating player toward the entrance corridor"),CorridorDistance>200);
        Test->AddInfo(FString::Printf(TEXT("Corridor pursuit: %.1f, status %s"),CorridorDistance,*Enemy->PatrolStatus));
        OldWorld=W;PC->RestartRun();Phase=5;return false;
    }
private:
    FAutomationTestBase* Test;double Started=0,PhaseTime=0,HealthBefore=0;int32 Phase=0;
    TWeakObjectPtr<AEnemyCharacter> Enemy;TWeakObjectPtr<UWorld> OldWorld;
    FVector PatrolOrigin,PursuitOrigin,CorridorOrigin;float PatrolDistance=0,PursuitDistance=0,CorridorDistance=0;
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FActualGuardTest,"EscapeTheDungeon.Final.ActualDungeonGuard",EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FActualGuardTest::RunTest(const FString&){ADD_LATENT_AUTOMATION_COMMAND(FActualDungeonGuard(this));return true;}
#endif
