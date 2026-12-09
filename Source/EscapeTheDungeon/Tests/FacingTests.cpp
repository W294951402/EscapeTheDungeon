#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "PaperCharacter.h"
#include "PaperFlipbookComponent.h"
namespace
{
class FCheckFacing:public IAutomationLatentCommand
{
public:explicit FCheckFacing(FAutomationTestBase* T):Test(T){}
bool Update() override
{
    UWorld* W=nullptr;for(const auto& C:GEngine->GetWorldContexts())if(C.WorldType==EWorldType::Game)W=C.World();
    if(!W)return false;auto* P=Cast<APaperCharacter>(UGameplayStatics::GetPlayerCharacter(W,0));auto* PC=UGameplayStatics::GetPlayerController(W,0);
    if(!P||!PC){Test->AddError(TEXT("Run facing test on dungeon"));return true;}
    if(W->GetTimeSeconds()<2||W->GetTimeSeconds()<After)return false;
    const FKey Keys[]={EKeys::W,EKeys::D,EKeys::S,EKeys::A};
    const FVector Directions[]={FVector(1,0,0),FVector(0,1,0),FVector(-1,0,0),FVector(0,-1,0)};
    if(Phase==0){Origin=P->GetActorLocation();PC->InputKey(FInputKeyEventArgs::CreateSimulated(Keys[Index],IE_Pressed,1));Phase=1;After=W->GetTimeSeconds()+.25;return false;}
    if(Phase==1)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Keys[Index],IE_Released,0));
        const FVector Up=P->GetSprite()->GetUpVector();
        Test->AddInfo(FString::Printf(TEXT("%s spriteUp=%s spriteRotation=%s actorRotation=%s lastInput=%s velocity=%s"),*Keys[Index].ToString(),*Up.ToString(),*P->GetSprite()->GetComponentRotation().ToString(),*P->GetActorRotation().ToString(),*P->GetLastMovementInputVector().ToString(),*P->GetVelocity().ToString()));
        Test->TestTrue(FString::Printf(TEXT("Sprite points in %s movement direction"),*Keys[Index].ToString()),FVector::DotProduct(Up.GetSafeNormal2D(),Directions[Index])>.95);
        Test->TestTrue(TEXT("Sprite remains flat on the dungeon plane"),FMath::Abs(Up.Z)<.01);
        Rotation=P->GetSprite()->GetComponentRotation();Phase=2;After=W->GetTimeSeconds()+.35;return false;
    }
    Test->TestTrue(TEXT("Stopping preserves the last facing direction"),P->GetSprite()->GetComponentRotation().Equals(Rotation,1));
    if(++Index>=4)return true;Phase=0;return false;
}
private:FAutomationTestBase* Test;double After=0;int32 Phase=0,Index=0;FVector Origin;FRotator Rotation;
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFacingTest,"EscapeTheDungeon.Final.SpriteFacing",EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FFacingTest::RunTest(const FString&){ADD_LATENT_AUTOMATION_COMMAND(FCheckFacing(this));return true;}
#endif
