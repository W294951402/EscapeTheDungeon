#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "UObject/UnrealType.h"

namespace
{
UWorld* FindDungeonActorTestWorld()
{
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE)
            return Context.World();
    return nullptr;
}

// Uses the actual BP_Player damage receiver; no test-only methods on gameplay actors.
class FDungeonActorFixture : public IAutomationLatentCommand
{
public:
    explicit FDungeonActorFixture(FAutomationTestBase* InTest) : Test(InTest) {}

protected:
    bool Prepare(UWorld* World, const TCHAR* ClassPath)
    {
        Player = UGameplayStatics::GetPlayerCharacter(World, 0);
        if (!Test->TestNotNull(TEXT("Playable character exists"), Player.Get())) return false;
        UClass* Class = LoadClass<AActor>(nullptr, ClassPath);
        if (!Test->TestNotNull(TEXT("Dungeon gameplay actor class exists"), Class)) return false;
        Health = FindFProperty<FNumericProperty>(Player->GetClass(), TEXT("CurrentHealth"));
        if (!Test->TestTrue(TEXT("BP_Player exposes numeric CurrentHealth"), Health && Health->IsFloatingPoint())) return false;
        OriginalTransform = Player->GetActorTransform();
        InitialHealth = ReadHealth();
        MovementMode = Player->GetCharacterMovement()->MovementMode;
        CustomMode = Player->GetCharacterMovement()->CustomMovementMode;
        Player->GetCharacterMovement()->DisableMovement();
        bPrepared = true;
        Player->SetActorLocation(Origin + FVector(600, 0, 88), false, nullptr, ETeleportType::TeleportPhysics);
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Actor = World->SpawnActor<AActor>(Class, Origin, FRotator::ZeroRotator, Params);
        return Test->TestNotNull(TEXT("Dungeon gameplay actor spawns"), Actor.Get());
    }

    double ReadHealth() const
    {
        return Health->GetFloatingPointPropertyValue(Health->ContainerPtrToValuePtr<void>(Player.Get()));
    }

    void MovePlayer(const FVector& Offset)
    {
        Player->SetActorLocation(Origin + Offset, false, nullptr, ETeleportType::TeleportPhysics);
    }

    void Cleanup()
    {
        if (ExtraOverlap.IsValid()) ExtraOverlap->DestroyComponent();
        if (Actor.IsValid()) Actor->Destroy();
        if (bPrepared && Player.IsValid())
        {
            Health->SetFloatingPointPropertyValue(Health->ContainerPtrToValuePtr<void>(Player.Get()), InitialHealth);
            Player->SetActorTransform(OriginalTransform, false, nullptr, ETeleportType::TeleportPhysics);
            Player->GetCharacterMovement()->SetMovementMode(MovementMode, CustomMode);
        }
    }

    FAutomationTestBase* Test;
    TWeakObjectPtr<ACharacter> Player;
    TWeakObjectPtr<AActor> Actor;
    TWeakObjectPtr<UBoxComponent> ExtraOverlap;
    FNumericProperty* Health = nullptr;
    FTransform OriginalTransform;
    const FVector Origin = FVector(100000, 100000, 10000);
    double InitialHealth = 0;
    double NextCheck = 0;
    EMovementMode MovementMode = MOVE_Walking;
    uint8 CustomMode = 0;
    int32 Phase = 0;
    bool bPrepared = false;
};

// Catches missing continuous damage, per-component duplicate damage, and cooldown bypass on re-entry.
class FSpikeDamageCooldown : public FDungeonActorFixture
{
public:
    using FDungeonActorFixture::FDungeonActorFixture;

    virtual bool Update() override
    {
        UWorld* World = FindDungeonActorTestWorld();
        if (!World) { Test->AddError(TEXT("Run in a game world with BP_Player")); return true; }
        const double Now = World->GetTimeSeconds();
        if (Now < NextCheck) return false;
        if (Phase == 0)
        {
            if (!Prepare(World, TEXT("/Script/EscapeTheDungeon.SpikeHazard"))) { Cleanup(); return true; }
            ExtraOverlap = NewObject<UBoxComponent>(Player.Get(), TEXT("SpikeTestExtraOverlap"));
            ExtraOverlap->SetupAttachment(Player->GetRootComponent());
            ExtraOverlap->InitBoxExtent(FVector(20));
            ExtraOverlap->SetRelativeLocation(FVector(0, 0, -50));
            ExtraOverlap->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            ExtraOverlap->SetCollisionObjectType(ECC_Pawn);
            ExtraOverlap->SetCollisionResponseToAllChannels(ECR_Overlap);
            ExtraOverlap->SetGenerateOverlapEvents(true);
            ExtraOverlap->RegisterComponent();
            MovePlayer(FVector(0, 0, 88));
            NextCheck = Now + .2; ++Phase; return false;
        }
        if (!Player.IsValid() || !Actor.IsValid()) { Test->AddError(TEXT("Spike fixture disappeared")); Cleanup(); return true; }
        if (Phase == 1)
        {
            Test->TestEqual(TEXT("Overlapping multiple player components causes exactly ten damage"), ReadHealth(), InitialHealth - 10.0);
            NextCheck = Now + .35; ++Phase; return false;
        }
        if (Phase == 2)
        {
            Test->TestEqual(TEXT("Continuous overlap does not bypass the one-second cooldown"), ReadHealth(), InitialHealth - 10.0);
            NextCheck = Now + .65; ++Phase; return false;
        }
        if (Phase == 3)
        {
            Test->TestEqual(TEXT("Remaining in the spikes causes another ten damage after one second"), ReadHealth(), InitialHealth - 20.0);
            MovePlayer(FVector(600, 0, 88));
            NextCheck = Now + .2; ++Phase; return false;
        }
        if (Phase == 4)
        {
            Test->TestEqual(TEXT("Leaving the spikes stops damage"), ReadHealth(), InitialHealth - 20.0);
            MovePlayer(FVector(0, 0, 88));
            NextCheck = Now + .15; ++Phase; return false;
        }
        Test->TestEqual(TEXT("Quick re-entry preserves the damage cooldown"), ReadHealth(), InitialHealth - 20.0);
        Cleanup();
        return true;
    }
};

// Catches a nonopening plate, early closing, and restoring collision around an occupying player.
class FPressureGateSafeClose : public FDungeonActorFixture
{
public:
    using FDungeonActorFixture::FDungeonActorFixture;

    virtual bool Update() override
    {
        UWorld* World = FindDungeonActorTestWorld();
        if (!World) { Test->AddError(TEXT("Run in a game world with BP_Player")); return true; }
        const double Now = World->GetTimeSeconds();
        if (Now < NextCheck) return false;
        if (Phase == 0)
        {
            if (!Prepare(World, TEXT("/Script/EscapeTheDungeon.PressureGate"))) { Cleanup(); return true; }
            GateMesh = FindObject<UStaticMeshComponent>(Actor.Get(), TEXT("GateMesh"));
            if (!Test->TestNotNull(TEXT("Gate has visible blocking mesh"), GateMesh.Get())) { Cleanup(); return true; }
            Test->TestTrue(TEXT("Gate begins with collision"), GateMesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
            ClosedLocation = GateMesh->GetRelativeLocation();
            MovePlayer(FVector(-180, 0, 88));
            NextCheck = Now + .2; ++Phase; return false;
        }
        if (!Player.IsValid() || !Actor.IsValid() || !GateMesh.IsValid()) { Test->AddError(TEXT("Gate fixture disappeared")); Cleanup(); return true; }
        if (Phase == 1)
        {
            Test->TestTrue(TEXT("Left plate disables gate collision"), GateMesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
            Test->TestTrue(TEXT("Open gate rises visibly"), GateMesh->GetRelativeLocation().Z > ClosedLocation.Z + 150);
            MovePlayer(FVector(0, 0, 88));
            NextCheck = Now + 1.8; ++Phase; return false;
        }
        if (Phase == 2)
        {
            Test->TestTrue(TEXT("Gate cannot close onto a player inside its closed footprint"), GateMesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
            MovePlayer(FVector(600, 0, 88));
            NextCheck = Now + .2; ++Phase; return false;
        }
        if (Phase == 3)
        {
            Test->TestTrue(TEXT("Gate restores collision once its footprint clears"), GateMesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
            Test->TestTrue(TEXT("Closed gate returns to its original position"), GateMesh->GetRelativeLocation().Equals(ClosedLocation, .1));
            MovePlayer(FVector(180, 0, 88));
            NextCheck = Now + .2; ++Phase; return false;
        }
        if (Phase == 4)
        {
            Test->TestTrue(TEXT("Right plate also opens the gate"), GateMesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
            MovePlayer(FVector(600, 0, 88));
            NextCheck = Now + .5; ++Phase; return false;
        }
        if (Phase == 5)
        {
            Test->TestTrue(TEXT("Gate remains open during the departure grace period"), GateMesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
            NextCheck = Now + 1.2; ++Phase; return false;
        }
        Test->TestTrue(TEXT("Gate closes after the 1.5 second grace period"), GateMesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
        Cleanup();
        return true;
    }

private:
    TWeakObjectPtr<UStaticMeshComponent> GateMesh;
    FVector ClosedLocation = FVector::ZeroVector;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFinalSpikeDamageCooldownTest, "EscapeTheDungeon.Final.SpikeDamageCooldown",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FFinalSpikeDamageCooldownTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FSpikeDamageCooldown(this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFinalPressureGateSafeCloseTest, "EscapeTheDungeon.Final.PressureGateSafeClose",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FFinalPressureGateSafeCloseTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FPressureGateSafeClose(this));
    return true;
}
#endif
