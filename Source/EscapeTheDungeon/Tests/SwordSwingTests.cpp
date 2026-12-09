#if WITH_DEV_AUTOMATION_TESTS
#include "../EnemyCharacter.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "PaperCharacter.h"
#include "PaperFlipbookComponent.h"

namespace
{
class FCheckSwordSwing : public IAutomationLatentCommand
{
public:
    explicit FCheckSwordSwing(FAutomationTestBase* T):Test(T){}
    bool Update() override
    {
        UWorld* W=nullptr;for(const auto& C:GEngine->GetWorldContexts())if(C.WorldType==EWorldType::Game)W=C.World();
        if(!W)return false;
        auto* P=Cast<APaperCharacter>(UGameplayStatics::GetPlayerCharacter(W,0));auto* PC=UGameplayStatics::GetPlayerController(W,0);
        if(!P||!PC){Test->AddError(TEXT("Sword test needs dungeon player"));return true;}
        const double Now=W->GetTimeSeconds();if(Now<2||Now<After)return false;
        auto Key=[PC](FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
        TArray<AActor*> Swords;UGameplayStatics::GetAllActorsWithTag(W,TEXT("PlayerSwordSwing"),Swords);
        if(Phase==0){Key(EKeys::W,true);After=Now+.12;Phase=1;return false;}
        if(Phase==1){Key(EKeys::W,false);After=Now+.2;Phase=2;return false;}
        if(Phase==2)
        {
            FTransform At(FRotator::ZeroRotator,P->GetActorLocation()+FVector(105,0,56));
            Enemy=W->SpawnActorDeferred<AEnemyCharacter>(AEnemyCharacter::StaticClass(),At,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            Enemy->AutoPossessAI=EAutoPossessAI::Disabled;UGameplayStatics::FinishSpawningActor(Enemy.Get(),At);
            Enemy->GetCharacterMovement()->DisableMovement();
            Z=P->GetActorLocation().Z;Key(EKeys::SpaceBar,true);After=Now+.06;Phase=3;return false;
        }
        if(Phase==3)
        {
            Key(EKeys::SpaceBar,false);
            Test->TestEqual(TEXT("Space creates one visible sword swing"),Swords.Num(),1);
            if(Swords.Num()==1){Sword=Swords[0];FirstAngle=Sword->GetActorRotation().Yaw;Test->TestFalse(TEXT("Sword is visible"),Sword->IsHidden());}
            Test->TestTrue(TEXT("Attacking keeps the player on the ground"),FMath::Abs(P->GetActorLocation().Z-Z)<2);
            Test->TestTrue(TEXT("Attacking leaves the character sprite at its normal scale"),P->GetSprite()->GetRelativeScale3D().Equals(FVector::OneVector,.01));
            Test->TestEqual(TEXT("The existing melee attack deals 25 damage once"),Enemy->CurrentHealth,35.f);
            After=Now+.1;Phase=4;return false;
        }
        if(Phase==4)
        {
            Test->TestTrue(TEXT("Sword sweeps through a visible arc"),Sword.IsValid()&&FMath::Abs(FMath::FindDeltaAngleDegrees(FirstAngle,Sword->GetActorRotation().Yaw))>30);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("SubmissionQA/sword-swing.png"),true,false);
            Key(EKeys::SpaceBar,true);After=Now+.03;Phase=5;return false;
        }
        if(Phase==5)
        {
            Key(EKeys::SpaceBar,false);
            bool NoNewSwing=true;for(AActor* Visual:Swords)NoNewSwing&=Visual==Sword.Get();
            Test->TestTrue(TEXT("Cooldown does not create a new swing, including after the original visual expires"),NoNewSwing);
            Test->TestEqual(TEXT("Cooldown blocks duplicate damage"),Enemy->CurrentHealth,35.f);
            After=Now+.4;Phase=6;return false;
        }
        Test->TestTrue(TEXT("Completed swing removes its temporary visual"),!Sword.IsValid()||Sword->IsActorBeingDestroyed());
        Enemy->Destroy();return true;
    }
private:FAutomationTestBase* Test;double After=0;int32 Phase=0;float Z=0,FirstAngle=0;TWeakObjectPtr<AEnemyCharacter> Enemy;TWeakObjectPtr<AActor> Sword;
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSwordSwingTest,"EscapeTheDungeon.Final.SwordSwing",EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FSwordSwingTest::RunTest(const FString&){ADD_LATENT_AUTOMATION_COMMAND(FCheckSwordSwing(this));return true;}
#endif
