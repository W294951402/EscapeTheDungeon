#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CampaignEndScreenWidget.generated.h"

UCLASS(Abstract, Blueprintable)
class ESCAPETHEDUNGEON_API UCampaignEndScreenWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Campaign") bool bVictoryScreen=false;
protected:
    virtual void NativeConstruct() override;
};
