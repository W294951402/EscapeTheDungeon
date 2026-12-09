#if WITH_DEV_AUTOMATION_TESTS
#include "../EnemyCharacter.h"
#include "../FinalPlayerController.h"
#include "CampaignRouteData.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PaperSpriteComponent.h"
#include "UnrealClient.h"
#include "UObject/UnrealType.h"

namespace
{
using CampaignRoutes::EObjective;
bool WalkFlag(const UObject* O,const TCHAR* Name)
{
    const auto* P=O?FindFProperty<FBoolProperty>(O->GetClass(),Name):nullptr;
    return P&&P->GetPropertyValue_InContainer(O);
}
UUserWidget* WalkScreen(UWorld* W,const TCHAR* Name)
{
    const FString Path=FString::Printf(TEXT("/Game/UI/%s.%s_C"),Name,Name);
    auto* C=LoadClass<UUserWidget>(nullptr,*Path);if(!C)return nullptr;
    TArray<UUserWidget*> Found;UWidgetBlueprintLibrary::GetAllWidgetsOfClass(W,Found,C,true);
    return Found.Num()==1?Found[0]:nullptr;
}
UButton* WalkButton(UUserWidget* W,const TCHAR* Name){return W?Cast<UButton>(W->GetWidgetFromName(Name)):nullptr;}

// Blueprint properties survive cooking; editor actor labels do not.
AActor* WalkObjectiveActor(UWorld* W,EObjective Objective)
{
    const TCHAR* Class=nullptr;
    switch(Objective)
    {
    case EObjective::Key:Class=TEXT("BP_Key_C");break;
    case EObjective::Door1:case EObjective::Door2:Class=TEXT("BP_Door_C");break;
    case EObjective::Lever:Class=TEXT("BP_Lever_C");break;
    case EObjective::Exit:Class=TEXT("BP_ExitGate_C");break;
    default:return nullptr;
    }
    for(TActorIterator<AActor> It(W);It;++It)
    {
        if(It->GetClass()->GetName()!=Class)continue;
        if(Objective==EObjective::Door1&&!WalkFlag(*It,TEXT("RequiresKey")))continue;
        if(Objective==EObjective::Door2&&WalkFlag(*It,TEXT("RequiresKey")))continue;
        return *It;
    }
    return nullptr;
}
bool WalkCompleted(UWorld* W,EObjective O)
{
    AActor* A=WalkObjectiveActor(W,O);
    if(O==EObjective::Key)return A==nullptr;
    if(O==EObjective::Door1||O==EObjective::Door2)return WalkFlag(A,TEXT("IsOpen"));
    if(O==EObjective::Lever)return WalkFlag(A,TEXT("IsPulled"));
    if(O==EObjective::Exit)return WalkScreen(W,TEXT("WBP_WinScreen"))!=nullptr;
    return false;
}

class FWalkCampaign:public IAutomationLatentCommand
{
public:
    FWalkCampaign(FAutomationTestBase* T,bool Full):Test(T),bFullCampaign(Full),StartWall(FPlatformTime::Seconds())
    {
        FParse::Value(FCommandLine::Get(),TEXT("SubmissionCapture="),CaptureDir);
        if(!CaptureDir.IsEmpty())
        {
            IFileManager::Get().MakeDirectory(*CaptureDir,true);
            bPreviousDebug=GEngine->bEnableOnScreenDebugMessages;GEngine->bEnableOnScreenDebugMessages=false;
            bPreviousFixed=FApp::UseFixedTimeStep();PreviousFixedDelta=FApp::GetFixedDeltaTime();
            FApp::SetFixedDeltaTime(1./30.);FApp::SetUseFixedTimeStep(true);
            CaptureHandle=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FWalkCampaign::Capture);
        }
    }
    ~FWalkCampaign()
    {
        ReleaseAll(LastPC.Get());
        if(CaptureHandle.IsValid())
        {
            UGameViewportClient::OnScreenshotCaptured().Remove(CaptureHandle);
            FApp::SetFixedDeltaTime(PreviousFixedDelta);FApp::SetUseFixedTimeStep(bPreviousFixed);
            GEngine->bEnableOnScreenDebugMessages=bPreviousDebug;
            FFileHelper::SaveStringToFile(Events,*(CaptureDir/TEXT("events.csv")));
        }
    }
    bool Update() override
    {
        const double Wall=FPlatformTime::Seconds();UWorld* W=nullptr;
        for(const auto& C:GEngine->GetWorldContexts())if(C.WorldType==EWorldType::Game)W=C.World();
        if(!W){if(Wall-StartWall>600){Test->AddError(TEXT("Physical journey never obtained a game world"));return true;}return false;}
        if(!CaptureDir.IsEmpty())FScreenshotRequest::RequestScreenshot(TEXT("SubmissionFrame"),true,false);
        auto* PC=Cast<AFinalPlayerController>(UGameplayStatics::GetPlayerController(W,0));
        auto* P=UGameplayStatics::GetPlayerCharacter(W,0);
        const FString Map=UGameplayStatics::GetCurrentLevelName(W,true);
        if(PC){LastPC=PC;for(FKey K:ReleaseNext)Input(PC,K,false);ReleaseNext.Empty();}
        if(bWaitingTravel)
        {
            if(W!=PreviousWorld.Get()&&Map==CampaignRoutes::Stages[TravelStage].Map&&PC&&P&&W->GetTimeSeconds()>1)
            {
                bWaitingTravel=false;if(bFinishAfterTravel)return true;
                if(bRetryTravel)
                {
                    auto* S=W->GetGameInstance<UFinalRunState>();Step=S&&S->HasCheckpoint()?ResumeStep(W,P):0;
                    Test->AddInfo(FString::Printf(TEXT("Stage %d retry resumed route step %d at %s"),Stage+1,Step,*P->GetActorLocation().ToString()));
                    bRetryTravel=false;ResetProgress(P,Wall);
                }
                else BeginStage(TravelStage,P,Wall);
            }
            else if(Wall-TravelWall>30)
            {Test->AddError(FString::Printf(TEXT("Journey travel timed out: expected %s, saw %s"),CampaignRoutes::Stages[TravelStage].Map,*Map));return true;}
            return false;
        }
        if(Map==TEXT("L_MainMenu"))
        {
            if(MenuStart<0){MenuStart=W->GetRealTimeSeconds();Cue(TEXT("Menu"));}
            if(W->GetRealTimeSeconds()-MenuStart<5)return false;
            if(auto* B=WalkButton(WalkScreen(W,TEXT("WBP_MainMenu")),TEXT("Btn_Play")))
            {PreviousWorld=W;TravelStage=0;TravelWall=Wall;bWaitingTravel=true;B->OnClicked.Broadcast();}
            else if(Wall-StartWall>30)return Fail(W,PC,P,TEXT("Main menu Play button missing"));
            return false;
        }
        if(!PC||!P||W->GetTimeSeconds()<1)
        {if(Wall-StartWall>600)return Fail(W,PC,P,TEXT("Player/controller did not become ready"));return false;}
        if(!bStarted)
        {
            if(Map!=CampaignRoutes::Stages[0].Map){Travel(W,PC,0,false,false);PC->RestartCampaign();return false;}
            BeginStage(0,P,Wall);
        }
        if(Map!=CampaignRoutes::Stages[Stage].Map)return Fail(W,PC,P,TEXT("Unexpected stage during traversal"));
        const double Now=W->GetRealTimeSeconds();
        if(Wall-StartWall>600||Wall-StageWall>150)return Fail(W,PC,P,TEXT("Physical journey exceeded time budget"));
        if(WalkFlag(P,TEXT("bIsDead")))
        {
            ReleaseAll(PC);
            if(!bDeathSeen){Cue(TEXT("Lose"));bDeathSeen=true;Shot(TEXT("lose"));}
            if(auto* B=WalkButton(WalkScreen(W,TEXT("WBP_LoseScreen")),TEXT("Btn_Retry")))
            {
                if(Retries>=3)return Fail(W,PC,P,TEXT("Stage exceeded three real death retries"));
                ++Retries;Travel(W,PC,Stage,true,false);B->OnClicked.Broadcast();
            }
            return false;
        }
        if(Stage==0&&!CaptureDir.IsEmpty()&&DemoPhase<2)
        {
            if(Now<After)return false;Tap(PC,EKeys::Escape);++DemoPhase;
            ResetProgress(P,Wall);After=Now+(DemoPhase==1?3.0:0.5);return false;
        }
        if(Now<After)return false;
        if(bVictorySeen)
        {
            if(Now<VictoryAfter)return false;
            auto* B=WalkButton(WalkScreen(W,TEXT("WBP_WinScreen")),TEXT("Btn_Restart"));
            if(!B)return Fail(W,PC,P,TEXT("Win button disappeared"));
            if(!bFullCampaign){Travel(W,PC,0,false,true);PC->RestartRun();}
            else
            {
                const bool Final=Stage==UE_ARRAY_COUNT(CampaignRoutes::Stages)-1;
                Travel(W,PC,Final?0:Stage+1,false,Final);B->OnClicked.Broadcast();
            }
            return false;
        }
        if(bInteracting)
        {
            if(WalkCompleted(W,Current().Objective)){CheckObjective(W);Advance(PC,P,Wall);return false;}
            if(Now-InteractStart>4)return Fail(W,PC,P,TEXT("E input did not complete required interaction"));
            if(Now>InteractRetry){Tap(PC,EKeys::E);InteractRetry=Now+.75;}
            return false;
        }
        if(Step>=Route().Count)
        {
            if(!WalkScreen(W,TEXT("WBP_WinScreen")))return Fail(W,PC,P,TEXT("Physical exit did not show win screen"));
            Test->AddInfo(FString::Printf(TEXT("Stage %d physically completed through all required interactions"),Stage+1));
            Cue(TEXT("Win"));Shot(TEXT("win"));ReleaseAll(PC);
            bVictorySeen=true;VictoryAfter=Now+(!CaptureDir.IsEmpty()?5.0:.5);return false;
        }
        AEnemyCharacter* E=NearestEnemy(W,P,210.f);
        if(CombatTarget.IsValid()&&CombatTarget->CurrentHealth>0&&FVector::Dist2D(P->GetActorLocation(),CombatTarget->GetActorLocation())<350
            &&PC->LineOfSightTo(CombatTarget.Get()))E=CombatTarget.Get();
        if(E)
        {
            CombatTarget=E;
            if(!bAppearanceChecked)
            {
                auto* Sprite=E->FindComponentByClass<UPaperSpriteComponent>();
                Test->TestTrue(TEXT("Guard sprite is visible and faces the top-down camera"),Sprite&&Sprite->GetSprite()&&Sprite->IsVisible()&&FMath::Abs(Sprite->GetUpVector().Z)<.01f);
                bAppearanceChecked=true;
            }
            const FVector Direction=(E->GetActorLocation()-P->GetActorLocation()).GetSafeNormal2D();
            FVector Facing=P->GetLastMovementInputVector().GetSafeNormal2D();
            if(const auto* F=FindFProperty<FStructProperty>(P->GetClass(),TEXT("FacingDir")))
                if(F->Struct==TBaseStructure<FVector>::Get())Facing=F->ContainerPtrToValuePtr<FVector>(P)->GetSafeNormal2D();
            const float Distance=FVector::Dist2D(P->GetActorLocation(),E->GetActorLocation());
            // Movement turns Blueprint FacingDir before Space on the next tick.
            Walk(PC,P,E->GetActorLocation(),FVector::DotProduct(Direction,Facing)<.7f?1.f:75.f);
            if(Distance<180&&FVector::DotProduct(Direction,Facing)>=.7f&&Now>AttackAfter&&WalkFlag(P,TEXT("bCanAttack")))
            {Tap(PC,EKeys::SpaceBar);Cue(TEXT("Attack"));AttackAfter=Now+.65;}
            if(LastEnemy.Get()!=E||E->CurrentHealth<LastEnemyHealth){ProgressWall=Wall;LastEnemy=E;LastEnemyHealth=E->CurrentHealth;}
        }
        else
        {
            if(CombatTarget.IsStale()){Cue(TEXT("GuardDefeated"));Shot(TEXT("combat"));}
            CombatTarget.Reset();LastEnemy.Reset();
            if(Walk(PC,P,Current().Target))
            {
                if(Current().bInteract&&!WalkCompleted(W,Current().Objective))
                {
                    if(Current().Objective==EObjective::Exit&&!WalkFlag(WalkObjectiveActor(W,EObjective::Exit),TEXT("IsUnlocked")))
                        return Fail(W,PC,P,TEXT("Exit remained locked after both progression doors"));
                    bInteracting=true;InteractStart=Now;InteractRetry=Now+.75;Tap(PC,EKeys::E);
                }
                else{if(Current().bInteract)CheckObjective(W);Advance(PC,P,Wall);}
            }
        }
        if(FVector::Dist2D(P->GetActorLocation(),ProgressPosition)>40){ProgressPosition=P->GetActorLocation();ProgressWall=Wall;}
        if(Wall-ProgressWall>25)return Fail(W,PC,P,TEXT("No physical route/combat progress for 25 seconds"));
        return false;
    }
private:
    const CampaignRoutes::FStage& Route()const{return CampaignRoutes::Stages[Stage];}
    const CampaignRoutes::FWaypoint& Current()const{return Route().Points[Step];}
    void BeginStage(int32 Index,ACharacter* P,double Wall)
    {
        Stage=Index;Step=0;Retries=0;StageWall=Wall;bStarted=true;bAppearanceChecked=false;
        ResetProgress(P,Wall);Cue(TEXT("StageStart"));Shot(TEXT("start"));
    }
    void ResetProgress(ACharacter* P,double Wall)
    {
        bInteracting=bVictorySeen=bDeathSeen=false;After=AttackAfter=0;CombatTarget.Reset();LastEnemy.Reset();
        ProgressPosition=P->GetActorLocation();ProgressWall=Wall;
    }
    int32 ResumeStep(UWorld* W,ACharacter* P)const
    {
        int32 LastSafe=FMath::Min(Step,Route().Count-1);
        for(int32 I=0;I<LastSafe;++I)
            if(Route().Points[I].bInteract&&!WalkCompleted(W,Route().Points[I].Objective)){LastSafe=I;break;}
        int32 Best=0;float BestDistance=TNumericLimits<float>::Max();
        for(int32 I=0;I<=LastSafe;++I)
        {
            const float Distance=FVector::DistSquared2D(P->GetActorLocation(),Route().Points[I].Target);
            if(Distance<=BestDistance){BestDistance=Distance;Best=I;}
        }
        return Best;
    }
    void CheckObjective(UWorld* W)
    {
        switch(Current().Objective)
        {
        case EObjective::Key:Test->TestTrue(TEXT("E collected the stage key"),WalkCompleted(W,EObjective::Key));Cue(TEXT("Pickup"));break;
        case EObjective::Door1:Test->TestTrue(TEXT("The stage key door is open"),WalkCompleted(W,EObjective::Door1));Cue(TEXT("Door"));break;
        case EObjective::Lever:
            Test->TestTrue(TEXT("E pulled the stage lever"),WalkCompleted(W,EObjective::Lever));
            Test->TestTrue(TEXT("The lever opened its linked second door"),WalkCompleted(W,EObjective::Door2));Cue(TEXT("Lever"));Shot(TEXT("lever"));break;
        case EObjective::Door2:Test->TestTrue(TEXT("The second progression door is open"),WalkCompleted(W,EObjective::Door2));Cue(TEXT("Door"));break;
        case EObjective::Exit:
            Test->TestTrue(TEXT("The stage exit is unlocked"),WalkFlag(WalkObjectiveActor(W,EObjective::Exit),TEXT("IsUnlocked")));
            Test->TestNotNull(TEXT("The physical stage exit shows its win screen"),WalkScreen(W,TEXT("WBP_WinScreen")));break;
        default:break;
        }
    }
    void Advance(APlayerController* PC,ACharacter* P,double Wall)
    {
        ReleaseAll(PC);bInteracting=false;if(Current().Objective==EObjective::PressureGate)Shot(TEXT("pressure-gate"));
        ++Step;ProgressPosition=P->GetActorLocation();ProgressWall=Wall;
        Test->AddInfo(FString::Printf(TEXT("Stage %d route step %d/%d at %s"),Stage+1,Step,Route().Count,*P->GetActorLocation().ToString()));
    }
    void Travel(UWorld* W,APlayerController* PC,int32 Index,bool Retry,bool Finish)
    {
        ReleaseAll(PC);PreviousWorld=W;TravelStage=Index;bRetryTravel=Retry;bFinishAfterTravel=Finish;
        bWaitingTravel=true;TravelWall=FPlatformTime::Seconds();
    }
    bool Fail(UWorld* W,AFinalPlayerController* PC,ACharacter* P,const TCHAR* Reason)
    {
        auto* E=P?NearestEnemy(W,P,100000.f):nullptr;
        Test->AddError(FString::Printf(TEXT("%s; stage=%d step=%d map=%s player=%s enemy=%s enemyHealth=%.1f retries=%d"),Reason,Stage+1,Step,
            *UGameplayStatics::GetCurrentLevelName(W,true),P?*P->GetActorLocation().ToString():TEXT("<missing>"),
            E?*E->GetActorLocation().ToString():TEXT("<none>"),E?E->CurrentHealth:-1,Retries));
        if(!PC)return true;Travel(W,PC,0,false,true);PC->RestartCampaign();return false;
    }
    AEnemyCharacter* NearestEnemy(UWorld* W,ACharacter* P,float Range)const
    {
        AEnemyCharacter* Result=nullptr;auto* PC=P->GetController<APlayerController>();
        for(TActorIterator<AEnemyCharacter> It(W);It;++It)
        {
            const float Distance=FVector::Dist2D(P->GetActorLocation(),It->GetActorLocation());
            if(It->CurrentHealth>0&&Distance<Range&&(!PC||PC->LineOfSightTo(*It))){Result=*It;Range=Distance;}
        }
        return Result;
    }
    void Input(APlayerController* PC,FKey K,bool Down){if(PC)PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));}
    void Tap(APlayerController* PC,FKey K){Input(PC,K,true);ReleaseNext.AddUnique(K);}
    void ReleaseAll(APlayerController* PC)
    {
        if(PC)for(FKey K:{EKeys::W,EKeys::A,EKeys::S,EKeys::D,EKeys::E,EKeys::SpaceBar,EKeys::J,EKeys::Escape})Input(PC,K,false);
        Held.Empty();ReleaseNext.Empty();
    }
    bool Walk(APlayerController* PC,ACharacter* P,FVector Target,float Tolerance=22.f)
    {
        const FVector D=Target-P->GetActorLocation();const bool Done=D.Size2D()<Tolerance;
        const bool X=!Done&&FMath::Abs(D.X)>Tolerance*.6f,Y=!Done&&FMath::Abs(D.Y)>Tolerance*.6f;
        auto Set=[&](FKey K,bool Down)
        {
            if(Held.Contains(K)!=Down||PC->IsInputKeyDown(K)!=Down){Input(PC,K,Down);if(Down)Held.Add(K);else Held.Remove(K);}
        };
        Set(EKeys::W,X&&D.X>0);Set(EKeys::S,X&&D.X<0);Set(EKeys::D,Y&&D.Y>0);Set(EKeys::A,Y&&D.Y<0);return Done;
    }
    void Shot(const TCHAR* Name)
    {
        if(!CaptureDir.IsEmpty())return;
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("SubmissionQA");IFileManager::Get().MakeDirectory(*Dir,true);
        FScreenshotRequest::RequestScreenshot(Dir/FString::Printf(TEXT("CampaignStage%d-%s.png"),Stage+1,Name),true,false);
    }
    void Cue(const TCHAR* Name){Events+=FString::Printf(TEXT("%.3f,%s\n"),Frame/30.,Name);}
    void Capture(int32 Width,int32 Height,const TArray<FColor>& Pixels)
    {
        // Existing thumbnail/JPEG payload with .png filenames: encoder uses mjpeg.
        TArray<uint8> Encoded;FImageUtils::ThumbnailCompressImageArray(Width,Height,Pixels,Encoded);
        if(!FFileHelper::SaveArrayToFile(Encoded,*(CaptureDir/FString::Printf(TEXT("frame-%06d.png"),Frame++))))
            Test->AddError(TEXT("Could not save submission capture frame"));
    }
    FAutomationTestBase* Test;
    bool bFullCampaign=false,bStarted=false,bInteracting=false,bVictorySeen=false,bDeathSeen=false;
    bool bWaitingTravel=false,bRetryTravel=false,bFinishAfterTravel=false,bAppearanceChecked=false,bPreviousFixed=false,bPreviousDebug=true;
    int32 Stage=0,Step=0,Retries=0,TravelStage=0,DemoPhase=0,Frame=0;
    double StartWall=0,StageWall=0,ProgressWall=0,TravelWall=0,After=0,AttackAfter=0,InteractStart=0,InteractRetry=0,VictoryAfter=0,MenuStart=-1,PreviousFixedDelta=0;
    FVector ProgressPosition=FVector::ZeroVector;TSet<FKey> Held;TArray<FKey> ReleaseNext;
    TWeakObjectPtr<UWorld> PreviousWorld;TWeakObjectPtr<AFinalPlayerController> LastPC;
    TWeakObjectPtr<AEnemyCharacter> CombatTarget,LastEnemy;float LastEnemyHealth=-1;
    FString CaptureDir,Events;FDelegateHandle CaptureHandle;
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFinalWalkthroughTest,"EscapeTheDungeon.Final.PhysicalWalkthrough",EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FFinalWalkthroughTest::RunTest(const FString&){ADD_LATENT_AUTOMATION_COMMAND(FWalkCampaign(this,false));return true;}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCampaignPhysicalJourneyTest,"EscapeTheDungeon.Campaign.PhysicalJourney",EAutomationTestFlags::ClientContext|EAutomationTestFlags::EngineFilter)
bool FCampaignPhysicalJourneyTest::RunTest(const FString&){ADD_LATENT_AUTOMATION_COMMAND(FWalkCampaign(this,true));return true;}
#endif
