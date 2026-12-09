#include "CampaignEndScreenWidget.h"
#include "FinalPlayerController.h"

void UCampaignEndScreenWidget::NativeConstruct()
{
    SetIsFocusable(true);
    Super::NativeConstruct();
    // Bind before AddToViewport returns: the copied Blueprint handlers open stage1.
    if(auto* PC=Cast<AFinalPlayerController>(GetOwningPlayer()))
        PC->ConfigureCampaignEndScreen(this,bVictoryScreen);
}
