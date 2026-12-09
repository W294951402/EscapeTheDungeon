"""Reparent the existing end-screen artwork to bind campaign actions on creation."""
import unreal
for name,victory in [('WBP_WinScreen',True),('WBP_LoseScreen',False)]:
    path='/Game/UI/'+name
    blueprint=unreal.load_asset(path)
    assert blueprint,path
    unreal.BlueprintEditorLibrary.reparent_blueprint(blueprint,unreal.CampaignEndScreenWidget)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cls=unreal.load_class(None,path+'.'+name+'_C')
    default=unreal.get_default_object(cls)
    assert isinstance(default,unreal.CampaignEndScreenWidget),name
    default.set_editor_property('bVictoryScreen',victory)
    default.set_editor_property('bIsFocusable',True)
    assert unreal.EditorAssetLibrary.save_loaded_asset(blueprint,False)
    unreal.log('CAMPAIGN_SCREEN_READY '+name+' victory='+str(victory))
