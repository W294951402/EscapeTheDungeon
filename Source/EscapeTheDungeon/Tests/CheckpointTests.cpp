#if WITH_DEV_AUTOMATION_TESTS

#include "../FinalPlayerController.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
UWorld* CheckpointTestWorld()
{
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game) return Context.World();
    return nullptr;
}

double ReadNumber(const UObject* Object, FName Name)
{
    const auto* Property = Object ? FindFProperty<FNumericProperty>(Object->GetClass(), Name) : nullptr;
    if (!Property) return -1;
    const void* Value = Property->ContainerPtrToValuePtr<void>(Object);
    return Property->IsFloatingPoint() ? Property->GetFloatingPointPropertyValue(Value)
        : double(Property->GetSignedIntPropertyValue(Value));
}

bool ReadFlag(const UObject* Object, FName Name)
{
    const auto* Property = Object ? FindFProperty<FBoolProperty>(Object->GetClass(), Name) : nullptr;
    return Property && Property->GetPropertyValue_InContainer(Object);
}

UActorComponent* PlayerInteractor(ACharacter* Player)
{
    if (Player) for (auto* Component : Player->GetComponents())
        if (Component->GetClass()->GetFName() == TEXT("BPC_Interactor_C")) return Component;
    return nullptr;
}

AActor* ActorNamed(UWorld* World, FName Name)
{
    for (TActorIterator<AActor> It(World); It; ++It)
        if (It->GetFName() == Name) return *It;
    return nullptr;
}

TArray<UUserWidget*> Widgets(UWorld* World, const TCHAR* Path)
{
    TArray<UUserWidget*> Result;
    if (auto* Class = LoadClass<UUserWidget>(nullptr, Path))
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Result, Class, true);
    return Result;
}

bool Interact(AActor* Object, ACharacter* Player)
{
    UFunction* Function = Object ? Object->FindFunction(TEXT("Interact")) : nullptr;
    if (!Function) return false;
    FStructOnScope Arguments(Function);
    bool HasActorArgument = false;
    for (TFieldIterator<FProperty> It(Function); It; ++It)
    {
        if (!It->HasAnyPropertyFlags(CPF_Parm) || It->HasAnyPropertyFlags(CPF_ReturnParm)) continue;
        auto* ObjectArgument = CastField<FObjectProperty>(*It);
        if (!ObjectArgument || !Player->IsA(ObjectArgument->PropertyClass)) return false;
        ObjectArgument->SetObjectPropertyValue_InContainer(Arguments.GetStructMemory(), Player);
        HasActorArgument = true;
    }
    if (!HasActorArgument) return false;
    Object->ProcessEvent(Function, Arguments.GetStructMemory());
    return true;
}

class FCheckpointDeathRetry : public IAutomationLatentCommand
{
public:
    explicit FCheckpointDeathRetry(FAutomationTestBase* InTest)
        : Test(InTest), StartedAt(FPlatformTime::Seconds()) {}

    virtual bool Update() override
    {
        UWorld* World = CheckpointTestWorld();
        const double Now = FPlatformTime::Seconds();
        if (Now - StartedAt > 25)
        {
            Test->AddError(FString::Printf(TEXT("Checkpoint/retry test timed out in phase %d"), Phase));
            Reset(World);
            return true;
        }
        if (!World) return false;
        auto* Player = UGameplayStatics::GetPlayerCharacter(World, 0);
        auto* PC = Cast<AFinalPlayerController>(UGameplayStatics::GetPlayerController(World, 0));
        auto* Run = World->GetGameInstance<UFinalRunState>();
        if (!Player || !PC || !Run)
        {
            if (Phase != 0) return false; // Travel briefly has no possessed player.
            return Fail(World, TEXT("Run on Dungeon_Blockout with the final controller and run state"));
        }
        if (Phase == 0)
        {
            if (World->GetTimeSeconds() < 1) return false;
            // Start from a clean world even if another test ran before this one.
            PreviousWorld = World;
            PC->RestartRun();
            Phase = 1;
            return false;
        }
        if (Phase == 1)
        {
            if (PreviousWorld.Get() == World || World->GetTimeSeconds() < 1) return false;
            AActor* Key = nullptr;
            TArray<AActor*> Doors;
            AFinalCheckpoint* Entrance = nullptr;
            for (TActorIterator<AActor> It(World); It; ++It)
            {
                if (It->GetClass()->GetFName() == TEXT("BP_Key_C")) Key = *It;
                if (It->GetClass()->GetFName() == TEXT("BP_Door_C")) Doors.Add(*It);
                if (auto* Checkpoint = Cast<AFinalCheckpoint>(*It))
                    if (!Entrance || Checkpoint->GetActorLocation().X < Entrance->GetActorLocation().X) Entrance = Checkpoint;
            }
            if (!Key || Doors.Num() != 2 || !Entrance || !PlayerInteractor(Player))
                return Fail(World, TEXT("Dungeon key, two doors, entrance checkpoint and interactor must exist"));
            Doors.Sort([](const AActor& A, const AActor& B) { return A.GetActorLocation().X < B.GetActorLocation().X; });
            KeyName = Key->GetFName();
            DoorName = Doors[0]->GetFName();
            if (!Interact(Key, Player) || ReadNumber(PlayerInteractor(Player), TEXT("KeyCount")) != 1)
                return Fail(World, TEXT("Actual key interaction must add one key before the snapshot"));
            // The entrance room west of its checkpoint is clear of guards and spikes.
            SavedPosition = Entrance->GetActorLocation() - FVector(200, 0, 0);
            SavedPosition.Z = Player->GetActorLocation().Z;
            if (!Player->TeleportTo(SavedPosition, Player->GetActorRotation(), false, true))
                return Fail(World, TEXT("Could not place player at the safe entrance snapshot position"));
            Run->Capture(Player, Entrance->GetFName());
            Test->TestTrue(TEXT("Snapshot records the checkpoint"), Run->HasCheckpoint());
            if (!Interact(Doors[0], Player) || !ReadFlag(Doors[0], TEXT("IsOpen"))
                || ReadNumber(PlayerInteractor(Player), TEXT("KeyCount")) != 0)
                return Fail(World, TEXT("Opening the actual key door must spend the key after the snapshot"));
            UGameplayStatics::ApplyDamage(Player, float(ReadNumber(Player, TEXT("MaxHealth")) + 1), PC, nullptr, nullptr);
            Phase = 2;
            return false;
        }
        if (Phase == 2)
        {
            auto Lose = Widgets(World, TEXT("/Game/UI/WBP_LoseScreen.WBP_LoseScreen_C"));
            if (!Run->ResumeCheckpoint || Lose.Num() != 1) return false;
            Test->TestTrue(TEXT("Actual lethal damage sets the dead state"), ReadFlag(Player, TEXT("bIsDead")));
            UFunction* Retry = Lose[0]->FindFunction(TEXT("BndEvt__WBP_MainMenu_Btn_Play_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature"));
            if (!Retry || Retry->ParmsSize != 0) return Fail(World, TEXT("Existing lose-screen Retry handler is missing or has parameters"));
            PreviousWorld = World;
            Lose[0]->ProcessEvent(Retry, nullptr);
            Phase = 3;
            return false;
        }
        if (Phase == 3)
        {
            if (PreviousWorld.Get() == World || World->GetTimeSeconds() < 1) return false;
            Test->TestTrue(TEXT("Retry restores the saved position"), Player->GetActorLocation().Equals(SavedPosition, 5));
            Test->TestEqual(TEXT("Retry restores the unspent snapshot key"), ReadNumber(PlayerInteractor(Player), TEXT("KeyCount")), 1.0);
            Test->TestNull(TEXT("Retry keeps the already collected key absent"), ActorNamed(World, KeyName));
            auto* Door = ActorNamed(World, DoorName);
            Test->TestNotNull(TEXT("Snapshot key door exists after reload"), Door);
            Test->TestFalse(TEXT("Door opened after the snapshot becomes closed on Retry"), ReadFlag(Door, TEXT("IsOpen")));
            Test->TestEqual(TEXT("Retry restores full health"), ReadNumber(Player, TEXT("CurrentHealth")), ReadNumber(Player, TEXT("MaxHealth")));
            Test->TestFalse(TEXT("Retry restores a living player"), ReadFlag(Player, TEXT("bIsDead")));
            Test->TestEqual(TEXT("Retry creates exactly one player HUD"), Widgets(World, TEXT("/Game/UI/WBP_PlayerHUD.WBP_PlayerHUD_C")).Num(), 1);
            Test->TestFalse(TEXT("Retry resumes game time"), UGameplayStatics::IsGamePaused(World));
            PreviousWorld = World;
            PC->RestartRun();
            Phase = 4;
            return false;
        }
        if (PreviousWorld.Get() == World || World->GetTimeSeconds() < 1) return false;
        Test->TestEqual(TEXT("Full restart clears inventory"), ReadNumber(PlayerInteractor(Player), TEXT("KeyCount")), 0.0);
        Test->TestNotNull(TEXT("Full restart respawns the key"), ActorNamed(World, KeyName));
        Test->TestFalse(TEXT("Full restart clears the checkpoint"), Run->HasCheckpoint());
        Test->TestFalse(TEXT("Full restart clears pending checkpoint restore"), Run->ResumeCheckpoint);
        int32 DoorCount = 0;
        for (TActorIterator<AActor> It(World); It; ++It)
            if (It->GetClass()->GetFName() == TEXT("BP_Door_C"))
            {
                ++DoorCount;
                Test->TestFalse(TEXT("Full restart closes every progression door"), ReadFlag(*It, TEXT("IsOpen")));
            }
        Test->TestEqual(TEXT("Full restart retains both progression doors"), DoorCount, 2);
        return true;
    }

private:
    bool Fail(UWorld* World, const TCHAR* Message)
    {
        Test->AddError(Message);
        Reset(World);
        return true;
    }
    void Reset(UWorld* World)
    {
        if (World) if (auto* PC = Cast<AFinalPlayerController>(UGameplayStatics::GetPlayerController(World, 0))) PC->RestartRun();
    }
    FAutomationTestBase* Test;
    TWeakObjectPtr<UWorld> PreviousWorld;
    FName KeyName, DoorName;
    FVector SavedPosition = FVector::ZeroVector;
    double StartedAt = 0;
    int32 Phase = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCheckpointDeathRetryTest, "EscapeTheDungeon.Final.CheckpointDeathRetry",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FCheckpointDeathRetryTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FCheckpointDeathRetry(this));
    return true;
}

#endif
