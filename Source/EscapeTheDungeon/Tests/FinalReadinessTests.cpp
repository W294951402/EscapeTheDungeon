#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

namespace
{
class FRealKeyboardMovement : public IAutomationLatentCommand
{
public:
    explicit FRealKeyboardMovement(FAutomationTestBase* InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World=nullptr;
        for (const auto& Context:GEngine->GetWorldContexts())
            if(Context.WorldType==EWorldType::Game) World=Context.World();
        if(!World) {Test->AddError(TEXT("Run this test in -game on Dungeon_Blockout"));return true;}
        if(World->GetTimeSeconds()<2)return false;
        auto* Player=UGameplayStatics::GetPlayerCharacter(World,0);
        auto* PC=UGameplayStatics::GetPlayerController(World,0);
        if(!Player||!PC){Test->AddError(TEXT("Playable character/controller did not spawn"));return true;}
        const double Now=World->GetTimeSeconds();
        if(Now<Next)return false;
        auto Key=[PC](const FKey& InKey,EInputEvent Event)
        {return PC->InputKey(FInputKeyEventArgs::CreateSimulated(InKey,Event,Event==IE_Released?0.f:1.f));};
        if(Phase==0)
        {
            Origin=Player->GetActorLocation();
            Test->AddInfo(FString::Printf(TEXT("Before keyboard: mode=%d speed=%.0f ignored=%d normal=%s"),
                int32(Player->GetCharacterMovement()->MovementMode),Player->GetCharacterMovement()->MaxWalkSpeed,
                PC->IsMoveInputIgnored(),*Player->GetCharacterMovement()->GetPlaneConstraintNormal().ToString()));
            Key(EKeys::D,IE_Pressed);Next=Now+.6;Phase=1;return false;
        }
        if(Phase==1)
        {
            Key(EKeys::D,IE_Released);
            First=Player->GetActorLocation()-Origin;
            Test->TestTrue(TEXT("Holding D physically moves the player"),First.Size2D()>30);
            Test->AddInfo(TEXT("D movement: ")+First.ToString());
            Origin=Player->GetActorLocation();Key(EKeys::W,IE_Pressed);Next=Now+.6;Phase=2;return false;
        }
        Key(EKeys::W,IE_Released);
        const FVector Second=Player->GetActorLocation()-Origin;
        Test->AddInfo(TEXT("W movement: ")+Second.ToString());
        Test->TestTrue(TEXT("Holding W physically moves the player"),Second.Size2D()>30);
        Test->TestTrue(TEXT("W and D provide independent movement axes"),
            FMath::Abs(FVector::DotProduct(First.GetSafeNormal2D(),Second.GetSafeNormal2D()))<.2);
        return true;
    }
private:
    FAutomationTestBase* Test;
    FVector Origin=FVector::ZeroVector,First=FVector::ZeroVector;
    double Next=0;
    int32 Phase=0;
};
class FRealJump : public IAutomationLatentCommand
{
public:
    explicit FRealJump(FAutomationTestBase* T):Test(T){}
    bool Update() override
    {
        UWorld* W=nullptr;for(const auto& C:GEngine->GetWorldContexts())if(C.WorldType==EWorldType::Game)W=C.World();
        if(!W)return false;auto* P=UGameplayStatics::GetPlayerCharacter(W,0);auto* PC=UGameplayStatics::GetPlayerController(W,0);
        if(!P||!PC){Test->AddError(TEXT("Run jump test on dungeon"));return true;}
        if(W->GetTimeSeconds()<2||W->GetTimeSeconds()<After)return false;
        if(Phase==0){Z=P->GetActorLocation().Z;PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::J,IE_Pressed,1.f));After=W->GetTimeSeconds()+.25;Phase=1;return false;}
        if(Phase==1){Test->TestTrue(TEXT("J raises the actual player above the floor"),P->GetActorLocation().Z>Z+20);PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::J,IE_Released,0.f));After=W->GetTimeSeconds()+2;Phase=2;return false;}
        Test->TestTrue(TEXT("Jump lands on walkable floor"),P->GetCharacterMovement()->IsMovingOnGround());return true;
    }
private:FAutomationTestBase* Test;double After=0;float Z=0;int32 Phase=0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFinalJumpTest,"EscapeTheDungeon.Final.JumpAndLand",EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FFinalJumpTest::RunTest(const FString&){ADD_LATENT_AUTOMATION_COMMAND(FRealJump(this));return true;}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFinalKeyboardTest,"EscapeTheDungeon.Final.RealKeyboardMovement",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FFinalKeyboardTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FRealKeyboardMovement(this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFinalControlsTest,"EscapeTheDungeon.Final.ReleaseControls",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FFinalControlsTest::RunTest(const FString&)
{
    UWorld* World=nullptr;
    for(const auto& C:GEngine->GetWorldContexts()) if(C.WorldType==EWorldType::Game)World=C.World();
    if(!World)return false;
    auto* P=UGameplayStatics::GetPlayerCharacter(World,0);
    auto* PC=UGameplayStatics::GetPlayerController(World,0);
    if(!P||!PC){AddError(TEXT("Run on Dungeon_Blockout"));return false;}
    auto Key=[PC](FKey K,EInputEvent E){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,E,E==IE_Released?0.f:1.f));};
    auto* Health=FindFProperty<FNumericProperty>(P->GetClass(),TEXT("CurrentHealth"));
    if(!Health){AddError(TEXT("Player health property missing"));return false;}
    auto ReadHealth=[&](){return Health->GetFloatingPointPropertyValue(Health->ContainerPtrToValuePtr<void>(P));};
    const double Before=ReadHealth();
    Key(EKeys::K,IE_Pressed);Key(EKeys::K,IE_Released);
    TestEqual(TEXT("Alpha debug damage is disabled in release controls"),ReadHealth(),Before);
    const float Walk=P->GetCharacterMovement()->MaxWalkSpeed;
    Key(EKeys::LeftShift,IE_Pressed);
    TestTrue(TEXT("Shift enables sprint"),P->GetCharacterMovement()->MaxWalkSpeed>Walk);
    Key(EKeys::LeftShift,IE_Released);
    TestEqual(TEXT("Releasing Shift restores walk speed"),P->GetCharacterMovement()->MaxWalkSpeed,Walk);
    Key(EKeys::Escape,IE_Pressed);Key(EKeys::Escape,IE_Released);
    TestTrue(TEXT("Escape pauses the game"),UGameplayStatics::IsGamePaused(World));
    Key(EKeys::Escape,IE_Pressed);Key(EKeys::Escape,IE_Released);
    TestFalse(TEXT("Escape resumes the game"),UGameplayStatics::IsGamePaused(World));
    return true;
}
#endif
