#include "FinalPlayerController.h"
#include "EnemyCharacter.h"
#include "SwordSwingVisual.h"
#include "NavigationSystem.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/AudioComponent.h"
#include "Components/Button.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Sound/SoundWave.h"
#include "PaperCharacter.h"
#include "PaperFlipbookComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"

namespace
{
const TCHAR* CampaignMaps[]={TEXT("Dungeon_Blockout"),TEXT("Dungeon_Depths"),TEXT("Dungeon_Keep")};
const TCHAR* CampaignTitles[]={TEXT("Outer Dungeon"),TEXT("The Catacombs"),TEXT("The Citadel")};
int32 StageIndex(const UObject* Context)
{
    const FString Map=UGameplayStatics::GetCurrentLevelName(Context,true);
    for(int32 I=0;I<3;++I)if(Map==CampaignMaps[I])return I;
    return 0;
}
double Number(const UObject* O,FName Name)
{
    if(!O)return 0;
    const auto* P=FindFProperty<FNumericProperty>(O->GetClass(),Name);
    if(!P)return 0;
    const void* V=P->ContainerPtrToValuePtr<void>(O);
    return P->IsFloatingPoint()?P->GetFloatingPointPropertyValue(V):double(P->GetSignedIntPropertyValue(V));
}
bool Flag(const UObject* O,FName Name)
{
    if(!O)return false;
    const auto* P=FindFProperty<FBoolProperty>(O->GetClass(),Name);
    return P&&P->GetPropertyValue_InContainer(O);
}
UActorComponent* Interactor(const AActor* P)
{
    if(P)for(auto* C:P->GetComponents())if(C->GetClass()->GetFName()==TEXT("BPC_Interactor_C"))return C;
    return nullptr;
}
bool IsClass(const AActor* A,const TCHAR* Name){return A&&A->GetClass()->GetName()==Name;}
void Call(UObject* O,FName Name,void* Args=nullptr)
{
    if(O)if(auto* F=O->FindFunction(Name))O->ProcessEvent(F,Args);
}
UUserWidget* FindScreen(UWorld* W,const TCHAR* Path)
{
    auto* C=LoadClass<UUserWidget>(nullptr,Path,nullptr,LOAD_NoWarn);
    if(!C)return nullptr;
    TArray<UUserWidget*> Widgets;UWidgetBlueprintLibrary::GetAllWidgetsOfClass(W,Widgets,C,true);
    return Widgets.IsEmpty()?nullptr:Widgets[0];
}
bool WidgetOnScreen(UWorld* W,const TCHAR* Path){return FindScreen(W,Path)!=nullptr;}
void SetScreenText(UUserWidget* Screen,const TCHAR* Name,const FString& Text)
{if(Screen)if(auto* T=Cast<UTextBlock>(Screen->GetWidgetFromName(Name)))T->SetText(FText::FromString(Text));}
}

void UFinalRunState::Init()
{
    Super::Init();MapHandle=FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this,&UFinalRunState::MapLoaded);
}
void UFinalRunState::Shutdown()
{
    FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MapHandle);Super::Shutdown();
}
void UFinalRunState::MapLoaded(UWorld* World)
{
    if(!World)return;
    const FName Map(*UGameplayStatics::GetCurrentLevelName(World,true));
    if(Map==TEXT("L_MainMenu")){ClearRun();ActiveMap=NAME_None;return;}
    if(ActiveMap!=Map)ClearRun();
    ActiveMap=Map;
}
void UFinalRunState::ClearRun()
{
    CheckpointName=NAME_None;ResumeCheckpoint=false;InitialKeys.Empty();CollectedKeys.Empty();OpenDoors.Empty();PulledLevers.Empty();Keys=0;
}
void UFinalRunState::Capture(ACharacter* Player,FName Checkpoint)
{
    if(!Player||Flag(Player,TEXT("bIsDead")))return;
    Position=Player->GetActorLocation();Keys=int32(Number(Interactor(Player),TEXT("KeyCount")));
    CheckpointName=Checkpoint;CollectedKeys=InitialKeys;OpenDoors.Empty();PulledLevers.Empty();
    for(TActorIterator<AActor> It(Player->GetWorld());It;++It)
    {
        if(IsClass(*It,TEXT("BP_Key_C")))CollectedKeys.Remove(It->GetFName());
        if(IsClass(*It,TEXT("BP_Door_C"))&&Flag(*It,TEXT("IsOpen")))OpenDoors.Add(It->GetFName());
        if(IsClass(*It,TEXT("BP_Lever_C"))&&Flag(*It,TEXT("IsPulled")))PulledLevers.Add(It->GetFName());
    }
}
void UFinalRunState::Restore(ACharacter* Player)
{
    if(!ResumeCheckpoint||!HasCheckpoint()||!Player)return;
    ResumeCheckpoint=false;
    for(TActorIterator<AActor> It(Player->GetWorld());It;++It)
    {
        if(IsClass(*It,TEXT("BP_Key_C"))&&CollectedKeys.Contains(It->GetFName()))It->Destroy();
        if(IsClass(*It,TEXT("BP_Door_C"))&&OpenDoors.Contains(It->GetFName()))Call(*It,TEXT("OpenDoor"));
        if(IsClass(*It,TEXT("BP_Lever_C"))&&PulledLevers.Contains(It->GetFName()))
        {struct{AActor* Interactor;}Args{Player};Call(*It,TEXT("Interact"),&Args);}
    }
    if(auto* C=Interactor(Player))
    {
        if(auto* P=FindFProperty<FIntProperty>(C->GetClass(),TEXT("KeyCount")))P->SetPropertyValue_InContainer(C,Keys);
        Call(C,TEXT("UpdateKeyHUD"));
    }
    Player->TeleportTo(Position,Player->GetActorRotation(),false,true);
    Player->GetCharacterMovement()->StopMovementImmediately();
}

AFinalCheckpoint::AFinalCheckpoint()
{
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickInterval=.15f;
    Trigger=CreateDefaultSubobject<UBoxComponent>(TEXT("CheckpointTrigger"));SetRootComponent(Trigger);
    Trigger->SetBoxExtent(FVector(80,100,100));Trigger->SetCollisionProfileName(TEXT("Trigger"));
    auto* Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CheckpointMarker"));Visual->SetupAttachment(Trigger);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if(Shape.Succeeded())Visual->SetStaticMesh(Shape.Object);
    Visual->SetRelativeLocation(FVector(0,0,-90));Visual->SetRelativeScale3D(FVector(1.1,1.1,.04));
    Visual->SetCollisionProfileName(TEXT("NoCollision"));
}
void AFinalCheckpoint::Tick(float Delta)
{
    Super::Tick(Delta);
    auto* P=UGameplayStatics::GetPlayerCharacter(this,0);
    const bool Inside=P&&Trigger->IsOverlappingActor(P);
    if(Inside&&!WasInside)
        if(auto* S=GetGameInstance<UFinalRunState>())
        {
            const bool Different=S->CheckpointName!=GetFName();
            S->Capture(P,GetFName());
            if(Different)if(auto* PC=Cast<AFinalPlayerController>(P->GetController()))
            {PC->PlayCue(TEXT("Checkpoint"));PC->CheckpointMessageUntil=GetWorld()->GetRealTimeSeconds()+3;}
        }
    WasInside=Inside;
}

AFinalPlayerController::AFinalPlayerController()
{
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.bTickEvenWhenPaused=true;bShouldPerformFullTickWhenPaused=true;
}
void AFinalPlayerController::BeginPlay()
{
    Super::BeginPlay();
    FTimerHandle T;GetWorldTimerManager().SetTimer(T,this,&AFinalPlayerController::PrepareRun,.3f,false);
}
void AFinalPlayerController::PrepareRun()
{
    auto* P=Cast<ACharacter>(GetPawn());if(!P)return;
    WalkSpeed=P->GetCharacterMovement()->MaxWalkSpeed;
    // This authored map has no baked navigation tiles. Build after level components
    // register, including on retry, so dynamic navigation is usable in cooked games.
    if(auto* Navigation=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))Navigation->Build();
    if(auto* S=GetGameInstance<UFinalRunState>())
    {
        if(S->InitialKeys.IsEmpty())for(TActorIterator<AActor> It(GetWorld());It;++It)
            if(IsClass(*It,TEXT("BP_Key_C")))S->InitialKeys.Add(It->GetFName());
        S->Restore(P);
    }
    SetInputMode(FInputModeGameOnly());bShowMouseCursor=false;
    if(auto* Sound=LoadObject<USoundWave>(nullptr,TEXT("/Game/Audio/Ambience.Ambience"),nullptr,LOAD_NoWarn))
        Ambience=UGameplayStatics::SpawnSound2D(this,Sound,.45f);
    LastHealth=Number(P,TEXT("CurrentHealth"));LastKeys=int32(Number(Interactor(P),TEXT("KeyCount")));
}
void AFinalPlayerController::PlayCue(const TCHAR* Name)
{
    const FString Path=FString::Printf(TEXT("/Game/Audio/%s.%s"),Name,Name);
    if(auto* S=LoadObject<USoundWave>(nullptr,*Path,nullptr,LOAD_NoWarn))UGameplayStatics::PlaySound2D(this,S,.7f);
}
bool AFinalPlayerController::HasEnded() const
{
    return Flag(GetPawn(),TEXT("bIsDead"))||WidgetOnScreen(GetWorld(),TEXT("/Game/UI/WBP_WinScreen.WBP_WinScreen_C"));
}
void AFinalPlayerController::Tick(float Delta)
{
    Super::Tick(Delta);APawn* P=GetPawn();if(!P)return;
    const double Health=Number(P,TEXT("CurrentHealth"));
    const int32 Keys=int32(Number(Interactor(P),TEXT("KeyCount")));
    if(LastHealth>=0&&Health<LastHealth){PlayCue(TEXT("Hurt"));HurtUntil=GetWorld()->GetTimeSeconds()+.2;}LastHealth=Health;
    if(auto* Paper=Cast<APaperCharacter>(P))
    {
        const double Time=GetWorld()->GetTimeSeconds();
        const FVector Direction=P->GetLastMovementInputVector().GetSafeNormal2D();
        if(!Direction.IsNearlyZero())
            Paper->GetSprite()->SetWorldRotation(FRotator(0,Direction.Rotation().Yaw-90.f,90.f));
        Paper->GetSprite()->SetSpriteColor(Time<HurtUntil?FLinearColor(1,.35f,.35f):FLinearColor::White);
        const float Bob=P->GetVelocity().Size2D()>10?FMath::Sin(Time*16)*.025f:0;
        Paper->GetSprite()->SetRelativeScale3D(FVector(1+Bob,1,1-Bob));
    }
    if(LastKeys>=0&&Keys>LastKeys)PlayCue(TEXT("Pickup"));LastKeys=Keys;
    const bool Dead=Flag(P,TEXT("bIsDead"));
    if(Dead&&!WasDead)
    {PlayCue(TEXT("Lose"));if(auto* S=GetGameInstance<UFinalRunState>())S->ResumeCheckpoint=S->HasCheckpoint();ConfigureEndScreen(false);}
    WasDead=Dead;
    const bool Won=!Dead&&WidgetOnScreen(GetWorld(),TEXT("/Game/UI/WBP_WinScreen.WBP_WinScreen_C"));
    if(Won&&!WasWon){PlayCue(TEXT("Win"));if(auto* S=GetGameInstance<UFinalRunState>())S->ClearRun();ConfigureEndScreen(true);}WasWon=Won;
    ObservationTimer+=Delta;if(ObservationTimer<.2f)return;ObservationTimer=0;
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        if(IsClass(*It,TEXT("BP_Door_C"))&&Flag(*It,TEXT("IsOpen"))&&!ObservedDoors.Contains(It->GetFName()))
        {ObservedDoors.Add(It->GetFName());PlayCue(TEXT("Door"));}
        if(IsClass(*It,TEXT("BP_Lever_C"))&&Flag(*It,TEXT("IsPulled"))&&!ObservedLevers.Contains(It->GetFName()))
        {ObservedLevers.Add(It->GetFName());PlayCue(TEXT("Lever"));}
    }
}
bool AFinalPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
    const FKey K=Params.Key;const bool Pressed=Params.Event==IE_Pressed;
    if(K==EKeys::K)return true; // Alpha debug key must never damage a release player.
    if(K==EKeys::Escape){if(Pressed)TogglePause();return true;}
    if(UGameplayStatics::IsGamePaused(this))
    {
        if(Pressed){if(K==EKeys::Enter)TogglePause();if(K==EKeys::R)RestartRun();if(K==EKeys::M)ReturnToMenu();if(K==EKeys::Q)QuitGame();}
        return true;
    }
    if(!HasEnded())if(auto* P=Cast<ACharacter>(GetPawn()))
    {
        if(K==EKeys::LeftShift||K==EKeys::RightShift){P->GetCharacterMovement()->MaxWalkSpeed=Pressed?WalkSpeed*1.5f:WalkSpeed;return true;}
        if(K==EKeys::J){if(Pressed)P->Jump();else P->StopJumping();return true;}
        if(K==EKeys::SpaceBar&&Pressed&&Flag(P,TEXT("bCanAttack"))&&!SwordSwing.IsValid())
        {
            FVector Direction=P->GetLastMovementInputVector().GetSafeNormal2D();
            if(auto* Facing=FindFProperty<FStructProperty>(P->GetClass(),TEXT("FacingDir")))
                if(Facing->Struct==TBaseStructure<FVector>::Get())Direction=Facing->ContainerPtrToValuePtr<FVector>(P)->GetSafeNormal2D();
            if(Direction.IsNearlyZero())Direction=FVector::ForwardVector;
            FActorSpawnParameters Spawn;Spawn.Owner=P;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            SwordSwing=GetWorld()->SpawnActor<ASwordSwingVisual>(P->GetActorLocation()+FVector(0,0,12),FRotator(0,Direction.Rotation().Yaw,0),Spawn);
            PlayCue(TEXT("Attack"));
        }
    }
    return Super::InputKey(Params);
}
void AFinalPlayerController::TogglePause()
{
    if(HasEnded())return;
    const bool Pause=!UGameplayStatics::IsGamePaused(this);
    SetPause(Pause);bShowMouseCursor=Pause;
    if(Pause)SetInputMode(FInputModeGameAndUI());else SetInputMode(FInputModeGameOnly());
    if(auto* P=Cast<ACharacter>(GetPawn()))P->GetCharacterMovement()->MaxWalkSpeed=WalkSpeed;
}
void AFinalPlayerController::RestartRun()
{
    if(auto* S=GetGameInstance<UFinalRunState>())S->ClearRun();
    SetPause(false);UGameplayStatics::OpenLevel(this,FName(*UGameplayStatics::GetCurrentLevelName(this,true)));
}
void AFinalPlayerController::RetryLevel()
{
    SetPause(false);UGameplayStatics::OpenLevel(this,FName(*UGameplayStatics::GetCurrentLevelName(this,true)));
}
void AFinalPlayerController::ContinueCampaign()
{
    const int32 Index=StageIndex(this);
    if(Index>=2){RestartCampaign();return;}
    if(auto* S=GetGameInstance<UFinalRunState>())S->ClearRun();
    SetPause(false);UGameplayStatics::OpenLevel(this,FName(CampaignMaps[Index+1]));
}
void AFinalPlayerController::RestartCampaign()
{
    if(auto* S=GetGameInstance<UFinalRunState>())S->ClearRun();
    SetPause(false);UGameplayStatics::OpenLevel(this,FName(CampaignMaps[0]));
}
FString AFinalPlayerController::LevelLabel() const
{
    const int32 Index=StageIndex(this);return FString::Printf(TEXT("LEVEL %d / 3  -  %s"),Index+1,CampaignTitles[Index]);
}
void AFinalPlayerController::ConfigureEndScreen(bool Victory)
{
    auto* Screen=FindScreen(GetWorld(),Victory?TEXT("/Game/UI/WBP_WinScreen.WBP_WinScreen_C"):TEXT("/Game/UI/WBP_LoseScreen.WBP_LoseScreen_C"));
    ConfigureCampaignEndScreen(Screen,Victory);
}
void AFinalPlayerController::ConfigureCampaignEndScreen(UUserWidget* Screen,bool Victory)
{
    if(!Screen)return;
    if(auto* P=GetPawn().Get())P->SetCanBeDamaged(false);
    if(auto* S=GetGameInstance<UFinalRunState>())
    {if(Victory)S->ClearRun();else S->ResumeCheckpoint=S->HasCheckpoint();}
    SetPause(true);
    const int32 Index=StageIndex(this);
    if(auto* Main=Cast<UButton>(Screen->GetWidgetFromName(TEXT("Btn_MainMenu"))))
    {Main->OnClicked.Clear();Main->OnClicked.AddDynamic(this,&AFinalPlayerController::ReturnToMenu);}
    if(!Victory)
    {
        if(auto* Retry=Cast<UButton>(Screen->GetWidgetFromName(TEXT("Btn_Retry"))))
        {Retry->OnClicked.Clear();Retry->OnClicked.AddDynamic(this,&AFinalPlayerController::RetryLevel);}
        SetScreenText(Screen,TEXT("TextBlock_411"),FString::Printf(TEXT("%s - retry this level or return to the menu."),CampaignTitles[Index]));
        return;
    }
    const bool Final=Index==2;
    if(auto* Play=Cast<UButton>(Screen->GetWidgetFromName(TEXT("Btn_Restart"))))
    {
        Play->OnClicked.Clear();
        if(Final)Play->OnClicked.AddDynamic(this,&AFinalPlayerController::RestartCampaign);
        else Play->OnClicked.AddDynamic(this,&AFinalPlayerController::ContinueCampaign);
        if(auto* Text=Cast<UTextBlock>(Play->GetContent()))Text->SetText(FText::FromString(Final?TEXT("RESTART"):TEXT("NEXT LEVEL")));
    }
    SetScreenText(Screen,TEXT("DungeonEscape"),Final?TEXT("YOU ESCAPED!"):TEXT("LEVEL COMPLETE"));
    if(auto* Title=Cast<UTextBlock>(Screen->GetWidgetFromName(TEXT("DungeonEscape"))))
    {auto Font=Title->GetFont();Font.Size=Final?64:44;Title->SetFont(Font);}
    SetScreenText(Screen,TEXT("TextBlock_411"),Final?TEXT("All three dungeons cleared. You escaped!"):FString::Printf(TEXT("Level %d of 3 cleared. Next: %s."),Index+1,CampaignTitles[Index+1]));
}
void AFinalPlayerController::ReturnToMenu()
{
    if(auto* S=GetGameInstance<UFinalRunState>())S->ClearRun();
    SetPause(false);UGameplayStatics::OpenLevel(this,TEXT("L_MainMenu"));
}
void AFinalPlayerController::QuitGame(){UKismetSystemLibrary::QuitGame(this,this,EQuitPreference::Quit,false);}
FString AFinalPlayerController::Objective() const
{
    AActor* Exit=nullptr;int32 Closed=0;bool KeyRemains=false;
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        if(IsClass(*It,TEXT("BP_Key_C")))KeyRemains=true;
        if(IsClass(*It,TEXT("BP_Door_C"))&&!Flag(*It,TEXT("IsOpen")))++Closed;
        if(IsClass(*It,TEXT("BP_ExitGate_C")))Exit=*It;
    }
    if(Exit&&Flag(Exit,TEXT("IsUnlocked")))return StageIndex(this)<2?TEXT("REACH THE EXIT  |  Press E at the gate to complete this level"):TEXT("REACH THE EXIT  |  Press E at the final gate to escape");
    if(KeyRemains)return TEXT("FIND THE KEY  |  Explore the rooms, then open the locked passage");
    if(Closed>=2)return TEXT("OPEN THE KEY DOOR  |  Approach the locked passage and press E");
    return TEXT("PULL THE LEVER  |  Explore the rooms; watch the guards and spikes");
}
FString AFinalPlayerController::InteractionPrompt() const
{
    const APawn* P=GetPawn();if(!P)return FString();float Closest=220;FString Result;
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        FString Label;
        if(IsClass(*It,TEXT("BP_Key_C")))Label=TEXT("E  Collect key");
        if(IsClass(*It,TEXT("BP_Door_C"))&&!Flag(*It,TEXT("IsOpen")))Label=TEXT("E  Open door");
        if(IsClass(*It,TEXT("BP_Lever_C")))Label=Flag(*It,TEXT("IsPulled"))?TEXT("Lever activated"):TEXT("E  Pull lever");
        if(IsClass(*It,TEXT("BP_ExitGate_C")))Label=Flag(*It,TEXT("IsUnlocked"))?(StageIndex(this)<2?TEXT("E  Complete level"):TEXT("E  Escape the dungeon")):TEXT("Exit locked: open both doors");
        const float D=FVector::Dist2D(P->GetActorLocation(),It->GetActorLocation());
        if(!Label.IsEmpty()&&D<Closest){Closest=D;Result=Label;}
    }
    return Result;
}

void AFinalHUD::DrawHUD()
{
    Super::DrawHUD();auto* PC=Cast<AFinalPlayerController>(GetOwningPlayerController());if(!PC||!Canvas)return;
    const float W=Canvas->ClipX,H=Canvas->ClipY,Scale=FMath::Clamp(W/1280.f,.65f,1.6f);
    auto Text=[&](const FString& S,float X,float Y,FLinearColor C,float Size=1.f)
    {DrawText(S,C,X,Y,GEngine->GetMediumFont(),Size*Scale*1.4f,false);};
    if(PC->HasEnded()){DrawRect(FLinearColor(0,0,0,.55f),0,0,W,H);return;}
    Text(PC->LevelLabel(),W*.32f,22*Scale,FLinearColor(1,.82f,.45f),.9f);
    DrawRect(FLinearColor(.012f,.018f,.03f,.92f),0,H-104*Scale,W,104*Scale);
    Text(PC->Objective(),22*Scale,H-94*Scale,FLinearColor(1,.8f,.37f));
    Text(TEXT("WASD  Move    Shift  Sprint    J  Jump    Space  Attack    E  Interact    Esc  Pause"),22*Scale,H-60*Scale,FLinearColor::White,.85f);
    Text(TEXT("Find the key. Open the key door. Pull the lever. Escape through the final gate."),22*Scale,H-32*Scale,FLinearColor(.65f,.75f,.85f),.8f);
    const FString Prompt=PC->InteractionPrompt();
    if(!Prompt.IsEmpty())Text(Prompt,W*.35f,H-150*Scale,FLinearColor(1,1,.6f),1.15f);
    for(TActorIterator<AEnemyCharacter> It(GetWorld());It;++It)
    {
        const FVector Point=Project(It->GetActorLocation()+FVector(0,0,70));
        if(Point.Z>0&&Point.X>0&&Point.X<W&&Point.Y>100&&Point.Y<H-170*Scale)
        {DrawRect(FLinearColor(.03f,.02f,.02f,.95f),Point.X-27,Point.Y-3,54,7);DrawRect(FLinearColor(.85f,.12f,.1f),Point.X-25,Point.Y-1,50*It->GetHealthFraction(),3);}
    }
    if(PC->CheckpointMessageUntil>GetWorld()->GetRealTimeSeconds())Text(TEXT("CHECKPOINT SAVED  |  Retry returns here with your progress"),W*.2f,110*Scale,FLinearColor(.4f,1,.75f));
    if(UGameplayStatics::IsGamePaused(this))
    {
        DrawRect(FLinearColor(0,0,0,.86f),0,0,W,H);
        Text(TEXT("PAUSED"),W*.38f,H*.22f,FLinearColor(1,.8f,.37f),2.f);
        const TCHAR* Labels[]={TEXT("Enter / Esc   Resume"),TEXT("R   Restart this level"),TEXT("M   Main menu"),TEXT("Q   Quit")};
        const FName Names[]={TEXT("Resume"),TEXT("Restart"),TEXT("Menu"),TEXT("Quit")};
        for(int32 I=0;I<4;++I)
        {const FVector2D Pos(W*.3f,H*.37f+I*55*Scale),Size(W*.4f,44*Scale);DrawRect(FLinearColor(.1f,.17f,.23f,1),Pos.X,Pos.Y,Size.X,Size.Y);Text(Labels[I],Pos.X+20*Scale,Pos.Y+10*Scale,FLinearColor::White);AddHitBox(Pos,Size,Names[I],true);}
    }
}
void AFinalHUD::NotifyHitBoxClick(FName Name)
{
    Super::NotifyHitBoxClick(Name);auto* PC=Cast<AFinalPlayerController>(GetOwningPlayerController());if(!PC)return;
    if(Name==TEXT("Resume"))PC->TogglePause();else if(Name==TEXT("Restart"))PC->RestartRun();else if(Name==TEXT("Menu"))PC->ReturnToMenu();else if(Name==TEXT("Quit"))PC->QuitGame();
}
