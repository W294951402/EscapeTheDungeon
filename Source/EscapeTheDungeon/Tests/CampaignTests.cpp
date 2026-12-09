#if WITH_DEV_AUTOMATION_TESTS
#include "../FinalPlayerController.h"
#include "../EnemyCharacter.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "UObject/UnrealType.h"

namespace
{
UWorld* CampaignWorld(){for(const auto& C:GEngine->GetWorldContexts())if(C.WorldType==EWorldType::Game)return C.World();return nullptr;}
UUserWidget* Screen(UWorld* W,const TCHAR* Name)
{
    const FString Path=FString::Printf(TEXT("/Game/UI/%s.%s_C"),Name,Name);
    TArray<UUserWidget*> Found;auto* C=LoadClass<UUserWidget>(nullptr,*Path);
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(W,Found,C,true);return Found.Num()==1?Found[0]:nullptr;
}
UButton* Button(UUserWidget* W,const TCHAR* Name){return W?Cast<UButton>(W->GetWidgetFromName(Name)):nullptr;}
FString Label(UButton* B){auto* T=B?Cast<UTextBlock>(B->GetContent()):nullptr;return T?T->GetText().ToString():TEXT("<missing>");}
double Number(const UObject* O,const TCHAR* Name)
{
    auto* P=O?FindFProperty<FNumericProperty>(O->GetClass(),Name):nullptr;if(!P)return -1;
    const void* V=P->ContainerPtrToValuePtr<void>(O);return P->IsFloatingPoint()?P->GetFloatingPointPropertyValue(V):double(P->GetSignedIntPropertyValue(V));
}
UActorComponent* Inventory(ACharacter* P){if(P)for(auto* C:P->GetComponents())if(C->GetClass()->GetName()==TEXT("BPC_Interactor_C"))return C;return nullptr;}
bool Win(UWorld* W)
{
    for(TActorIterator<AActor> It(W);It;++It)if(It->GetClass()->GetName()==TEXT("BP_EndScreenManager_C"))
        if(auto* F=It->FindFunction(TEXT("ShowWinScreen"))){It->ProcessEvent(F,nullptr);return true;}
    return false;
}
class FCampaignFlow:public IAutomationLatentCommand
{
public:explicit FCampaignFlow(FAutomationTestBase* T):Test(T),Start(FPlatformTime::Seconds()){}
bool Update() override
{
    const double Now=FPlatformTime::Seconds();if(Now-Start>60){Test->AddError(FString::Printf(TEXT("Campaign UI flow timed out at %d"),Phase));return true;}
    auto* W=CampaignWorld();if(!W||Now<After)return false;
    const FString Map=UGameplayStatics::GetCurrentLevelName(W,true);
    if(Phase==10)
    {
        if(Map!=TEXT("L_MainMenu"))return false;auto* B=Button(Screen(W,TEXT("WBP_MainMenu")),TEXT("Btn_Play"));
        if(!B)return false;Test->AddInfo(TEXT("Campaign returns to main menu"));Old=W;B->OnClicked.Broadcast();Phase=11;return false;
    }
    auto* P=UGameplayStatics::GetPlayerCharacter(W,0);auto* PC=Cast<AFinalPlayerController>(UGameplayStatics::GetPlayerController(W,0));
    auto* S=W->GetGameInstance<UFinalRunState>();if(!P||!PC||!S||W->GetTimeSeconds()<1)return false;
    if(Phase==0)
    {
        if(Map!=TEXT("Dungeon_Blockout")){Test->AddError(TEXT("Start campaign test on stage1"));return true;}
        S->Capture(P,TEXT("campaign_stage1_probe"));Test->TestTrue(TEXT("Stage1 checkpoint can be created"),S->HasCheckpoint());
        if(!Win(W)){Test->AddError(TEXT("End-screen manager missing"));return true;}
        Phase=1;After=Now+.3;return false;
    }
    if(Phase==1||Phase==6||Phase==8)
    {
        auto* B=Button(Screen(W,TEXT("WBP_WinScreen")),TEXT("Btn_Restart"));if(!B)return false;
        const bool Final=Phase==8;
        if(!Test->TestEqual(Final?TEXT("Final victory offers campaign restart"):TEXT("Non-final exit offers Next Level"),Label(B).ToUpper(),Final?FString(TEXT("RESTART")):FString(TEXT("NEXT LEVEL")))){PC->RestartRun();return true;}
        if(!Final&&!FPackageName::DoesPackageExist(Phase==1?TEXT("/Game/Maps/Dungeon_Depths"):TEXT("/Game/Maps/Dungeon_Keep"))){Test->AddError(TEXT("Next stage asset missing"));PC->RestartRun();return true;}
        Old=W;B->OnClicked.Broadcast();++Phase;return false;
    }
    if(Phase==2||Phase==7||Phase==9||Phase==11)
    {
        const FString Expected=Phase==2?TEXT("Dungeon_Depths"):Phase==7?TEXT("Dungeon_Keep"):TEXT("Dungeon_Blockout");
        if(W==Old.Get()||Map!=Expected)return false;
        Test->TestFalse(TEXT("A new stage starts without an old checkpoint"),S->HasCheckpoint());
        Test->TestEqual(TEXT("A new stage starts without old keys"),Number(Inventory(P),TEXT("KeyCount")),0.0);
        Test->TestEqual(TEXT("A new stage starts at full health"),Number(P,TEXT("CurrentHealth")),Number(P,TEXT("MaxHealth")));
        Test->TestNotNull(TEXT("A new stage creates exactly one health/key HUD"),Screen(W,TEXT("WBP_PlayerHUD")));
        if(Phase==11)return true;
        int32 Enemies=0,Rooms=0;for(TActorIterator<AActor> It(W);It;++It){Enemies+=It->IsA<AEnemyCharacter>();Rooms+=It->ActorHasTag(TEXT("CampaignRoom"));}
        Test->TestEqual(TEXT("Stage enemy count"),Enemies,Phase==2?5:Phase==7?7:3);
        Test->TestEqual(TEXT("Stage room count"),Rooms,Phase==2?6:Phase==7?7:5);
        if(Phase==9){Old=W;PC->ReturnToMenu();Phase=10;return false;}
        if(Phase==7){Win(W);Phase=8;After=Now+.3;return false;}
        S->Capture(P,TEXT("campaign_stage2_probe"));
        UGameplayStatics::ApplyDamage(P,float(Number(P,TEXT("MaxHealth"))+1),PC,nullptr,nullptr);
        auto* Retry=Button(Screen(W,TEXT("WBP_LoseScreen")),TEXT("Btn_Retry"));
        if(!Retry){Test->AddError(TEXT("Death did not create its retry button immediately"));return true;}
        Old=W;Retry->OnClicked.Broadcast();Phase=4;return false;
    }
    if(Phase==3)
    {
        auto* B=Button(Screen(W,TEXT("WBP_LoseScreen")),TEXT("Btn_Retry"));if(!B)return false;
        Old=W;B->OnClicked.Broadcast();Phase=4;return false;
    }
    if(Phase==4)
    {
        if(W==Old.Get())return false;Test->TestEqual(TEXT("Death retry stays on stage2"),Map,FString(TEXT("Dungeon_Depths")));
        Test->TestTrue(TEXT("Retry restores stage2 checkpoint"),S->HasCheckpoint());
        Test->TestEqual(TEXT("Retry restores full health"),Number(P,TEXT("CurrentHealth")),Number(P,TEXT("MaxHealth")));
        Old=W;PC->RestartRun();Phase=5;return false;
    }
    if(Phase==5)
    {
        if(W==Old.Get())return false;Test->TestEqual(TEXT("Pause restart stays on stage2"),Map,FString(TEXT("Dungeon_Depths")));
        Test->TestFalse(TEXT("Fresh stage restart clears its checkpoint"),S->HasCheckpoint());Win(W);Phase=6;After=Now+.3;return false;
    }
    return false;
}
private:FAutomationTestBase* Test;double Start=0,After=0;int32 Phase=0;TWeakObjectPtr<UWorld> Old;
};
class FCampaignNavigation:public IAutomationLatentCommand
{
public:explicit FCampaignNavigation(FAutomationTestBase* T):Test(T),Start(FPlatformTime::Seconds()){}
bool Update() override
{
    if(FPlatformTime::Seconds()-Start>50){Test->AddError(TEXT("Campaign navigation/isolation timed out"));return true;}
    auto* W=CampaignWorld();if(!W||W->GetTimeSeconds()<1)return false;
    auto* P=UGameplayStatics::GetPlayerCharacter(W,0);auto* S=W->GetGameInstance<UFinalRunState>();
    auto* PC=Cast<AFinalPlayerController>(UGameplayStatics::GetPlayerController(W,0));if(!P||!S||!PC)return false;
    const TCHAR* Maps[]={TEXT("Dungeon_Blockout"),TEXT("Dungeon_Depths"),TEXT("Dungeon_Keep")};
    if(W==Old.Get())return false;
    if(Index==3){Test->TestEqual(TEXT("Navigation test returns to stage1"),UGameplayStatics::GetCurrentLevelName(W,true),FString(Maps[0]));return true;}
    if(UGameplayStatics::GetCurrentLevelName(W,true)!=Maps[Index])return false;
    if(!Observing)
    {
        if(Index>0)
        {
            Test->TestFalse(TEXT("Direct map travel discards a different map's checkpoint"),S->HasCheckpoint());
            Test->TestFalse(TEXT("Direct map travel discards stale inventory actor IDs"),S->InitialKeys.Contains(TEXT("stale_campaign_key")));
            Test->TestFalse(TEXT("Direct map travel cancels the old map's pending restore"),S->ResumeCheckpoint);
        }
        Positions.Empty();Distances.Empty();
        for(TActorIterator<AEnemyCharacter> It(W);It;++It)
        {
            auto* E=*It;
            if(!E->PatrolPointA||!E->PatrolPointB){Test->AddError(TEXT("Campaign guard missing patrol points"));continue;}
            auto* Path=UNavigationSystemV1::FindPathToLocationSynchronously(W,E->PatrolPointA->GetActorLocation(),E->PatrolPointB->GetActorLocation(),E);
            Test->TestTrue(TEXT("Every guard has a complete path between its own patrol points"),Path&&Path->IsValid()&&!Path->IsPartial());
            Positions.Add(E,E->GetActorLocation());Distances.Add(E,0.f);
        }
        Test->TestEqual(TEXT("Correct guard count per stage"),Positions.Num(),Index==0?3:Index==1?5:7);
        PhaseTime=W->GetTimeSeconds();Observing=true;return false;
    }
    for(auto& Pair:Positions)if(Pair.Key.IsValid())Distances[Pair.Key]=FMath::Max(Distances[Pair.Key],FVector::Dist2D(Pair.Value,Pair.Key->GetActorLocation()));
    if(W->GetTimeSeconds()-PhaseTime<2)return false;
    for(const auto& Pair:Distances)Test->TestTrue(FString::Printf(TEXT("Stage %d guard %s actually moves"),Index+1,*GetNameSafe(Pair.Key.Get())),Pair.Value>30);
    S->Capture(P,TEXT("cross_map_probe"));S->ResumeCheckpoint=true;S->InitialKeys.Add(TEXT("stale_campaign_key"));
    Old=W;Observing=false;++Index;
    if(Index<3)UGameplayStatics::OpenLevel(W,FName(Maps[Index]));else PC->RestartCampaign();
    return false;
}
private:FAutomationTestBase* Test;double Start=0,PhaseTime=0;int32 Index=0;bool Observing=false;TWeakObjectPtr<UWorld> Old;
    TMap<TWeakObjectPtr<AEnemyCharacter>,FVector> Positions;TMap<TWeakObjectPtr<AEnemyCharacter>,float> Distances;
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCampaignProgressionTest,"EscapeTheDungeon.Campaign.ProgressionAndRetry",EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FCampaignProgressionTest::RunTest(const FString&){ADD_LATENT_AUTOMATION_COMMAND(FCampaignFlow(this));return true;}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCampaignNavigationTest,"EscapeTheDungeon.Campaign.NavigationAndIsolation",EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FCampaignNavigationTest::RunTest(const FString&){ADD_LATENT_AUTOMATION_COMMAND(FCampaignNavigation(this));return true;}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCampaignVictoryProtectionTest,"EscapeTheDungeon.Campaign.VictoryStopsDamage",EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FCampaignVictoryProtectionTest::RunTest(const FString&)
{
    auto* W=CampaignWorld();if(!W)return false;
    auto* P=UGameplayStatics::GetPlayerCharacter(W,0);auto* PC=Cast<AFinalPlayerController>(UGameplayStatics::GetPlayerController(W,0));
    if(!P||!PC||!Win(W)){AddError(TEXT("Start victory protection test on a campaign map"));return false;}
    TestEqual(TEXT("Next Level is ready before the first controller tick"),Label(Button(Screen(W,TEXT("WBP_WinScreen")),TEXT("Btn_Restart"))).ToUpper(),FString(TEXT("NEXT LEVEL")));
    const double Health=Number(P,TEXT("CurrentHealth"));
    UGameplayStatics::ApplyDamage(P,1000,PC,nullptr,nullptr);
    TestEqual(TEXT("A completed level cannot take another guard/trap hit"),Number(P,TEXT("CurrentHealth")),Health);
    TestNull(TEXT("Victory never stacks a lose screen"),Screen(W,TEXT("WBP_LoseScreen")));
    TestTrue(TEXT("The completion screen freezes gameplay"),UGameplayStatics::IsGamePaused(W));
    PC->RestartCampaign();return true;
}
#endif
