#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "FinalPlayerController.generated.h"

class UAudioComponent;
class UBoxComponent;
class ASwordSwingVisual;
class UUserWidget;

// Checkpoints keep a snapshot of Blueprint-owned progress, not another inventory.
UCLASS()
class ESCAPETHEDUNGEON_API UFinalRunState : public UGameInstance
{
    GENERATED_BODY()
public:
    virtual void Init() override;
    virtual void Shutdown() override;
    void ClearRun();
    void Capture(ACharacter* Player, FName Checkpoint);
    void Restore(ACharacter* Player);
    bool HasCheckpoint() const {return !CheckpointName.IsNone();}
    bool ResumeCheckpoint=false;
    FName CheckpointName;
    TSet<FName> InitialKeys;
private:
    void MapLoaded(UWorld* World);
    FDelegateHandle MapHandle;
    FVector Position=FVector::ZeroVector;
    int32 Keys=0;
    TSet<FName> CollectedKeys, OpenDoors, PulledLevers;
    FName ActiveMap;
};

UCLASS()
class ESCAPETHEDUNGEON_API AFinalCheckpoint : public AActor
{
    GENERATED_BODY()
public:
    AFinalCheckpoint();
    virtual void Tick(float Delta) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Trigger;
    UPROPERTY(EditAnywhere) FString DisplayName=TEXT("Checkpoint");
private:
    bool WasInside=false;
};

UCLASS()
class ESCAPETHEDUNGEON_API AFinalPlayerController : public APlayerController
{
    GENERATED_BODY()
public:
    AFinalPlayerController();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;
    UFUNCTION(BlueprintCallable) void TogglePause();
    UFUNCTION(BlueprintCallable) void RestartRun();
    UFUNCTION(BlueprintCallable) void RetryLevel();
    UFUNCTION(BlueprintCallable) void ContinueCampaign();
    UFUNCTION(BlueprintCallable) void RestartCampaign();
    UFUNCTION(BlueprintCallable) void ReturnToMenu();
    UFUNCTION(BlueprintCallable) void QuitGame();
    FString Objective() const;
    FString InteractionPrompt() const;
    FString LevelLabel() const;
    void ConfigureCampaignEndScreen(UUserWidget* Screen,bool Victory);
    bool HasEnded() const;
    void PlayCue(const TCHAR* Name);
    double CheckpointMessageUntil=0;
private:
    void PrepareRun();
    void ConfigureEndScreen(bool Victory);
    float WalkSpeed=400;
    double LastHealth=-1;
    int32 LastKeys=-1;
    bool WasDead=false,WasWon=false;
    double HurtUntil=0;
    TWeakObjectPtr<ASwordSwingVisual> SwordSwing;
    float ObservationTimer=0;
    TSet<FName> ObservedDoors,ObservedLevers;
    UPROPERTY() TObjectPtr<UAudioComponent> Ambience;
};

UCLASS()
class ESCAPETHEDUNGEON_API AFinalHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
    virtual void NotifyHitBoxClick(FName Name) override;
};
