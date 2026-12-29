"""Patch individual instructions of the linked game code (post-link, like wgp_patch.py).

Each patch names a game function, an offset in it, the expected original word and the new one,
so a wrong match fails the build instead of corrupting code.

usage: game_patch.py <nm-bin> <elf>
"""
import struct
import subprocess
import sys

nm, elf = sys.argv[1:3]

# (function, offset, expected word, new word) - or a branch to a port function: new word given
# as the name of the target symbol.
PATCHES = [
    # LocalisationManager::getText tail-calls Localisation_Template::getText: go through
    # port_loc_gettext (loc_hook.c) for the controller-specific texts.
    ('getText__Q23ITF19LocalisationManagerCFRCQ23ITF14LocalisationId', 0x0C, None, 'port_loc_gettext'),
    # ...which calls the original at this distance from itself
    ('port_loc_template_gettext', 0, 0xDEAD0001, ('addr', 'getText__Q23ITF21Localisation_TemplateCFRCQ23ITF14LocalisationIdQ23ITF12ITF_LANGUAGE')),
    # The chosen language (loc_hook.c): text boxes get their text again when it changes
    ('setData__Q23ITF9UITextBoxFRCQ23ITF5Vec3dfRCQ23ITF8TextInfoffiRCQ23ITF5Vec2dRCQ23ITF5Vec2dUiiRCQ33ITF9UITextBox11BoxPositionRCQ23ITF5Vec2dUifRCQ23ITF10ResourceIDUiUiUi',
     0xE0, 0x80720018, ('bl', 'port_tag_data')),  # lwz r3, 0x18(r18)
    ('setTextAt__Q23ITF9UITextBoxFRCQ23ITF8TextInfoUi', 0x28, 0x80C40018, ('bl', 'port_tag_text')),  # lwz r6, 0x18(r4)
    ('launchAudio__Q23ITF9UITextBoxFv', 0x6C, None, ('bl', 'port_audio_path')),
    ('launchAudio__Q23ITF9UITextBoxFv', 0x7C, None, ('bl', 'port_audio_volume')),
    ('port_string_game', 0, 0xDEAD0008, '__ct__Q23ITF6StringFPCUs'),
    ('port_audio_path_game', 0, 0xDEAD0009, 'getAudioPath__Q23ITF19LocalisationManagerCFRCQ23ITF14LocalisationId'),
    ('port_audio_volume_game', 0, 0xDEAD000A, 'getAudioVolume__Q23ITF21Localisation_TemplateCFRCQ23ITF14LocalisationId'),
    # raki ADPCMStreamSoundNative::postCallback compares the AX voice's current address
    # (nibbles, /2) with stream buffer addresses converted to Wii physical addresses
    # (addis -0x8000). Game memory is at 0x1xxxxxxx here, where that conversion no longer
    # matches the address encoding the voice reports: compare the plain addresses instead.
    ('postCallback__Q24raki22ADPCMStreamSoundNativeFv', 0x54, 0x3CA58000, 0x60000000),  # addis r5,r5,-32768 -> nop
    ('postCallback__Q24raki22ADPCMStreamSoundNativeFv', 0x64, 0x3C848000, 0x60000000),  # addis r4,r4,-32768 -> nop
    # Movies: Bink's memory comes from the Wii U's heap (wii_rad.c). The game's own heap has no room for
    # the PC version's 1280x720 movies.
    # The Wii's GPU has no textures over 1024 pixels wide; this one has.
    ('Create_Bink_textures__3ITFFP4BINKPQ33ITF11videoHandle7BINKSET', 0x58, 0x4081000C, 0x4800000C),  # ble -> b
    # A movie is drawn into the Wii's 640 wide framebuffer first, at its own size: at 640x456 instead, which
    # is 1280x720 pixels here.
    ('Create_Bink_textures__3ITFFP4BINKPQ33ITF11videoHandle7BINKSET', 0x168, 0x80A10034, 0x38A00280),  # li r5, 640
    ('Create_Bink_textures__3ITFFP4BINKPQ33ITF11videoHandle7BINKSET', 0x178, 0x80010044, 0x38000280),  # li r0, 640
    ('Create_Bink_textures__3ITFFP4BINKPQ33ITF11videoHandle7BINKSET', 0x188, 0x8001003C, 0x380001C8),  # li r0, 456
    ('Create_Bink_textures__3ITFFP4BINKPQ33ITF11videoHandle7BINKSET', 0x19C, 0x80C1002C, 0x38C001C8),  # li r6, 456
    ('render__Q23ITF11videoHandleFv', 0x70, 0x80A30000, 0x38A00280),
    ('render__Q23ITF11videoHandleFv', 0x74, 0x80030004, 0x380001C8),
    ('render__Q23ITF11videoHandleFv', 0x158, None, ('bl', 'port_bink_draw')),  # Draw_Bink_textures, with the movie's own size (wii_rad.c)
    ('update__Q23ITF11videoHandleFi', 0xBC, None, ('bl', 'port_bink_do_frame')),
    ('update__Q23ITF11videoHandleFi', 0xEC, None, ('bl', 'port_bink_do_frame')),
    ('port_bink_do_frame_game', 0, 0xDEAD0003, 'BinkDoFrame'),
    ('port_bink_draw_game', 0, 0xDEAD0002, 'Draw_Bink_textures__3ITFFP14BINKTEXTURESETffff'),
    ('BINK_CALLBACK_Alloc__3ITFFUi', 0, None, 'port_bink_alloc'),
    ('BINK_CALLBACK_Free__3ITFFPv', 0, None, 'port_bink_free'),
    # Wii Health & Safety screen: never loaded or shown (a remote's wrist strap; the console has its own warning)
    ('initSplashScreen__Q23ITF17SystemAdapter_WIIFv', 0, 0x9421FFF0, 0x4E800020),  # -> blr
    # Title screen: the first time, "Press any button" and the music wait until 3 seconds after loading.
    # Not any more, as on later visits: the time to wait stays 0 (r0 is 0 here, the low half is already).
    ('onWorldLoaded__Q23ITF23Ray_GameScreen_MainMenuFv', 0x50, 0xD81F0070, 0x901F0070),  # stfd f0 -> stw r0, 0x70(r31)
    # The message about a player's controller (loc_hook.c): r29 is its context, with the player at +4
    ('_buildAndAddMessage__Q23ITF21TRCManagerAdapter_WIIFQ33ITF17TRCManagerAdapter12ErrorContext', 0x440, None, ('bl', 'port_message_text')),  # bl buildText
    ('port_build_text_game', 0, 0xDEAD0006, 'buildText__3ITFFUiQ23ITF16EContextIconTypeUi'),
    # Players switched off, before the game takes out players whose controller is gone (wii_kpad.c)
    ('update__Q23ITF15Ray_GameManagerFf', 0x124, None, ('bl', 'port_players')),  # bl updateDisconnectedPlayersStatus
    ('port_players_game', 0, 0xDEAD0007, 'updateDisconnectedPlayersStatus__Q23ITF15Ray_GameManagerFv'),
    # The Controls page of the pause menus (controls.c)
    ('showMenuPage__Q23ITF13UIMenuManagerFQ33ITF13UIMenuManager12MenuPriorityRCQ23ITF8StringIDiPQ33ITF13UIMenuManager22MenuItemActionListeneri',
     0x104, None, ('bl', 'port_menu_show')),  # bl World::setActive
    ('port_menu_show_game', 0, 0xDEAD0004, 'setActive__Q23ITF5WorldFi'),
    ('port_menu_back_game', 0, 0xDEAD0005, 'showPreviousMenu__Q23ITF13UIMenuManagerFv'),
    ('Update__Q23ITF14UIMenuItemTextFf', 0x94, 0x83DF004C, ('bl', 'port_item_text')),  # lwz r30, 0x4c(r31): the text number
    ('applyMenuItemAction__Q23ITF13UIMenuManagerFv', 0x214, 0x4E800421, ('bl', 'port_menu_item')),  # bctrl: listener->onMenuItemAction
    # The menu sounds of the added buttons and pages (controls.c)
    ('onAction__Q23ITF20UIMenuSoundComponentFRCQ23ITF8StringIDRCQ23ITF8StringIDRCQ23ITF8StringID', 0x24, None, ('bl', 'port_menu_sound')),  # bl getDataFromMenuActionSelection
    ('port_menu_sound_game', 0, 0xDEAD000B, 'getDataFromMenuActionSelection__Q23ITF29UIMenuSoundComponent_TemplateCFRCQ23ITF8StringIDRCQ23ITF8StringIDRCQ23ITF8StringIDRQ23ITF8StringID'),
    # The GamePad's own screen (padscreen.c)
    ('emptyCurrentLevelGameState__Q23ITF15Ray_GameManagerFv', 0x18, None, ('bl', 'port_level_empty')),  # bl GameManager::emptyCurrentLevelGameState
    ('port_level_empty_game', 0, 0xDEAD000C, 'emptyCurrentLevelGameState__Q23ITF11GameManagerFv'),
    ('setState__Q23ITF19Ray_AILums2BehaviorFQ33ITF19Ray_AILums2Behavior7State_t', 0x2DC, None, ('bl', 'port_lum_picked')),  # bl playLumPickingMusic
    ('setState__Q23ITF19Ray_AILums2BehaviorFQ33ITF19Ray_AILums2Behavior7State_t', 0x4C4, None, ('bl', 'port_lum_picked')),
    ('setState__Q23ITF19Ray_AILums2BehaviorFQ33ITF19Ray_AILums2Behavior7State_t', 0x6AC, None, ('bl', 'port_lum_picked')),
    ('port_lum_music_game', 0, 0xDEAD000D, 'playLumPickingMusic__Q23ITF19Ray_AILums2BehaviorFii'),
    ('port_map_config_game', 0, 0xDEAD000E, 'getMapConfig__Q23ITF30Ray_GameManagerConfig_TemplateCFRCQ23ITF8StringID'),
    ('port_mission_game', 0, 0xDEAD000F, 'findMissionConfigByType__Q23ITF15Ray_GameManagerFRCQ23ITF8StringIDi'),
    ('port_lum_goal_game', 0, 0xDEAD0010, 'getLumAttackThreshold__Q23ITF15Ray_GameManagerFRCQ23ITF8StringIDUi'),
    ('port_electoon_mask_game', 0, 0xDEAD0011, 'computeElectoonMask__Q23ITF11Ray_AIUtilsFRCQ23ITF8StringIDPCQ23ITF28Ray_PersistentGameData_LevelPQ23ITF5ActorUiRi'),
    ('port_relic_mask_game', 0, 0xDEAD0012, 'getTakenRelicMask__Q23ITF28Ray_PersistentGameData_LevelCFv'),
    ('port_electoons_game', 0, 0xDEAD0013, 'getElectoonsCount__Q23ITF15Ray_GameManagerCFv'),
    ('port_menu_selected_game', 0, 0xDEAD0014, 'getUIComponentSelected__Q23ITF6UIMenuCFv'),
    ('port_menu_action_game', 0, 0xDEAD0015, 'applyMenuItemAction__Q23ITF13UIMenuManagerFv'),
    # The main menu after the title screen (mainmenu.c)
    ('leave_ShowingPressStart__Q23ITF23Ray_GameScreen_MainMenuFv', 0x1D4, None, ('bl', 'port_title_page')),  # bl showMenuPage: the save slots
    ('update__Q23ITF23Ray_GameScreen_MainMenuFv', 0xE8, None, ('bl', 'port_title_update')),  # bl updatePadStatus
    ('executeMenuPageAction__Q23ITF13UIMenuManagerFRCQ23ITF8StringIDRCQ23ITF8StringID', 0x60, 0x8003001C, ('bl', 'port_pause_back')),  # lwz r0, 0x1c(r3): paused?
    ('executeMenuPageAction__Q23ITF13UIMenuManagerFRCQ23ITF8StringIDRCQ23ITF8StringID', 0x84, None, ('bl', 'port_menu_previous')),  # bl showPreviousMenu
    ('updatePadStatus__Q23ITF23Ray_GameScreen_MainMenuFv', 0x174, None, ('bl', 'port_title_icons')),  # bl show: "Delete file", "Select"
    ('port_title_fill_game', 0, 0xDEAD0034, 'fillSaveGameSlots__Q23ITF23Ray_GameScreen_MainMenuFi'),
    ('port_title_icons_game', 0, 0xDEAD0035, 'show__Q23ITF19ContextIconsManagerFQ23ITF12EContextIconQ23ITF12EContextIconQ23ITF12EContextIconQ23ITF12EContextIcon'),
    ('port_title_page_game', 0, 0xDEAD0030, 'showMenuPage__Q23ITF13UIMenuManagerFQ33ITF13UIMenuManager12MenuPriorityRCQ23ITF8StringIDiPQ33ITF13UIMenuManager22MenuItemActionListeneri'),
    ('port_title_update_game', 0, 0xDEAD0031, 'updatePadStatus__Q23ITF23Ray_GameScreen_MainMenuFv'),
    ('port_menu_hide_game', 0, 0xDEAD0032, 'hideMenu__Q23ITF13UIMenuManagerFQ33ITF13UIMenuManager12MenuPriority'),
    ('port_menu_sound_play', 0, 0xDEAD0033, 'sendActionToSoundPlayer__Q23ITF13UIMenuManagerCFRCQ23ITF8StringIDRCQ23ITF8StringIDRCQ23ITF8StringID'),
    ('update__Q23ITF23Ray_GameScreen_WorldMapFv', 0x140, None, ('bl', 'port_map_join')),  # bl Ray_JoinLeaveGameHandler::update
    ('port_map_join_game', 0, 0xDEAD0036, 'update__Q23ITF24Ray_JoinLeaveGameHandlerFv'),
    ('port_map_can_pause_game', 0, 0xDEAD0037, 'canPause__Q23ITF23Ray_GameScreen_WorldMapFv'),
    ('port_player_off_game', 0, 0xDEAD0038, 'deactivatePlayer__Q23ITF11GameManagerFUi'),
    # The achievements (awards.c)
    ('Action_New__Q23ITF13RewardManagerFUiUif', 0, 0x9421FFE0, 'port_award_new'),
    ('port_award_new_game', 0, 0xDEAD0039, 'Action_New__Q23ITF13RewardManagerFUiUif+4'),
    ('Action_GlobalEvent__Q23ITF13RewardManagerFUiQ23ITF8StringID', 0, 0x9421FFE0, 'port_award_event'),
    ('port_award_event_game', 0, 0xDEAD003A, 'Action_GlobalEvent__Q23ITF13RewardManagerFUiQ23ITF8StringID+4'),
    ('Action_TimerResume__Q23ITF13RewardManagerFUiUii', 0, 0x9421FFE0, 'port_award_resume'),
    ('port_award_resume_game', 0, 0xDEAD003B, 'Action_TimerResume__Q23ITF13RewardManagerFUiUii+4'),
    ('Action_TimerPause__Q23ITF13RewardManagerFUiUii', 0, 0x9421FFE0, 'port_award_pause'),
    ('port_award_pause_game', 0, 0xDEAD003C, 'Action_TimerPause__Q23ITF13RewardManagerFUiUii+4'),
    ('port_award_teeth_game', 0, 0xDEAD003D, 'getTotalTakenToothCount__Q23ITF15Ray_GameManagerCFv'),
    ('port_award_electoons_game', 0, 0xDEAD0040, 'getElectoonsCount__Q23ITF15Ray_GameManagerCFv'),
    ('port_award_level_game', 0, 0xDEAD0041, 'getLevel__Q23ITF27PersistentGameData_UniverseFRCQ23ITF8StringID'),
    ('port_award_part_game', 0, 0xDEAD0042, 'getISD__Q23ITF24PersistentGameData_LevelFRCQ23ITF4Path'),
    # How far a cloud of particles reaches decides whether its object is in the picture: online a fixed size (sync.c)
    ('updateAABB__Q23ITF15FxBankComponentFRQ23ITF10FxInstance', 0x30, None, ('bl', 'port_fx_box_there')),
    ('updateAABB__Q23ITF15FxBankComponentFRQ23ITF10FxInstance', 0x7C, None, ('bl', 'port_fx_box')),
    ('Update__Q23ITF26ParticleGeneratorComponentFf', 0x1F4, None, ('bl', 'port_fx_box_there')),
    ('Update__Q23ITF26ParticleGeneratorComponentFf', 0x234, None, ('bl', 'port_fx_box')),
    ('port_fx_box_game', 0, 0xDEAD0043, 'growRelativeAABB__Q23ITF5ActorFRCQ23ITF4AABB'),
    ('port_fx_box_there_game', 0, 0xDEAD0044, 'growRelativeAABBFromAbsolute__Q23ITF5ActorFRCQ23ITF4AABB'),
    # An enemy goes when the sound of its effect ends: online after a number of frames (sync.c)
    ('onActivate__Q23ITF15AIDestroyActionFv', 0x34, 0x80040074, ('bl', 'port_fx_count_r4')),  # lwz r0, 0x74(r4): effects playing
    ('update__Q23ITF15AIDestroyActionFf', 0x48, 0x80040074, ('bl', 'port_fx_count_r4')),
    ('Update__Q23ITF31PlayAnimOnEventReceiveComponentFf', 0x118, 0x80030074, ('bl', 'port_fx_count_r3')),
    ('Update__Q23ITF24Ray_ShooterStimComponentFf', 0x110, 0x80030074, ('bl', 'port_fx_count_r3')),
    ('Update__Q23ITF22Ray_SkullCoinComponentFf', 0x64C, 0x80030074, ('bl', 'port_fx_count_r3')),
    ('Update__Q23ITF18KeepAliveComponentFf', 0x64, 0x3BA00000, ('bl', 'port_keep_alive')),  # li r29, 0
    ('update__Q23ITF14AIPlayFXActionFf', 0x34, None, ('bl', 'port_fx_playing')),  # bl FXControllerComponent::isPlaying
    ('update__Q23ITF19Ray_AILums2BehaviorFf', 0x514, None, ('bl', 'port_fx_playing')),
    ('port_fx_playing_game', 0, 0xDEAD003E, 'isPlaying__Q23ITF21FXControllerComponentFUi'),
    # Test for online co-op (sync.c)
    ('init__Q23ITF20ApplicationFrameworkFRCQ23ITF6StringRCQ23ITF6StringRCQ23ITF6String', 0xC10, None, ('bl', 'port_boot_map')),
    ('port_string_empty_game', 0, 0xDEAD0016, 'isEmpty__Q23ITF6StringCFv'),
    ('port_string_set_game', 0, 0xDEAD0017, '__ct__Q23ITF6StringFPCc'),
    ('update__Q23ITF20ApplicationFrameworkFv', 0x12C, None, ('bl', 'port_frame')),
    ('port_frame_game', 0, 0xDEAD0018, 'startFrame__Q23ITF12WorldManagerFv'),
    ('update__Q23ITF5ActorFf', 0xF8, None, ('bl', 'port_actor')),
    ('port_actor_game', 0, 0xDEAD0019, 'swapNextAABB__Q23ITF5ActorFv'),
    ('port_main_player_game', 0, 0xDEAD001A, 'setMainIndexPlayer__Q23ITF11GameManagerFUi'),
    ('port_play_mode_game', 0, 0xDEAD001B, 'setInputModeForGamePlay__Q23ITF11GameManagerFi'),
    ('Receive__Q23ITF29Ray_PlayerControllerComponentFUifRCQ23ITF8StringID', 0, 0x8003005C, 'port_receive'),
    ('port_receive_game', 0, 0xDEAD001C, 'Receive__Q23ITF29Ray_PlayerControllerComponentFUifRCQ23ITF8StringID+4'),
    ('getTime__Q23ITF17SystemAdapter_WIIFv', 0, 0x9421FFD0, 'port_game_time'),
    # The beat of the music (beat.c)
    ('update__Q23ITF13MusicInstanceFf', 0x1C8, None, ('bl', 'port_beat_params')),
    ('update__Q23ITF13MusicInstanceFf', 0x354, None, ('bl', 'port_beat_update')),
    ('play__Q23ITF13MusicInstanceFQ23ITF8StringIDffii', 0x33C, None, ('bl', 'port_beat_start')),
    ('stopVoice__Q23ITF13MusicInstanceFv', 0x88, None, ('bl', 'port_beat_reset')),
    ('onMapLoaded__Q23ITF15Ray_GameManagerFPQ23ITF5World', 0x1C, None, ('bl', 'port_map_loaded')),
    ('port_map_loaded_game', 0, 0xDEAD001D, 'onMapLoaded__Q23ITF11GameManagerFPQ23ITF5World'),
    ('updateSceneGraph__Q23ITF12WorldManagerFf', 0x6C, None, ('bl', 'port_physics')),
    ('port_physics_game', 0, 0xDEAD001E, 'update__Q23ITF9PhysWorldFf'),
    # Music and sounds go by the real clock: their choices must not use up the level's chance (sync.c)
    ('updateResult__Q23ITF19MusicTreeNodeRandomFfRCQ23ITF31SafeArray<Q23ITF5Input,8,5,1,1>PQ23ITF19BlendTreeResultBase', 0x48, None, ('bl', 'port_rand_sound')),
    ('onBecomeActive__Q23ITF19MusicTreeNodeRandomFRCQ23ITF31SafeArray<Q23ITF5Input,8,5,1,1>', 0x40, None, ('bl', 'port_rand_sound')),
    ('getSoundIndex__Q23ITF15SoundDescriptorFv', 0x98, None, ('bl', 'port_rand_sound')),
    ('getSoundIndex__Q23ITF15SoundDescriptorFv', 0x13C, None, ('bl', 'port_rand_sound')),
    ('getSoundIndex__Q23ITF15SoundDescriptorFv', 0x18C, None, ('bl', 'port_rand_sound')),
    ('shuffleArray<Ui>__3ITFFRQ23ITF21SafeArray<Ui,8,5,1,1>_v', 0x4C, None, ('bl', 'port_rand_sound')),
    # Is this part of the level in memory? On one console sooner than on the other (sync.c)
    ('isPhysicalReady__Q23ITF5WorldFRCQ23ITF4View', 0, 0x38840024, 'port_view_ready'),
    ('port_view_ready_game', 0, 0xDEAD001F, 'isPhysicalReady__Q23ITF5WorldFRCQ23ITF4AABB'),
    ('isPhysicalReady__Q23ITF5WorldFv', 0, 0x9421FFE0, 'port_world_ready'),
    ('port_world_ready_more', 0, 0xDEAD0020, 'isPhysicalReady__Q23ITF5WorldFv+4'),
    ('isPreloadedMapLoaded__Q23ITF11GameManagerFQ23ITF9ObjectRef', 0, 0x9421FFF0, 'port_map_ready'),
    ('port_map_ready_more', 0, 0xDEAD0053, 'isPreloadedMapLoaded__Q23ITF11GameManagerFQ23ITF9ObjectRef+4'),
    # Objects take part from the same frame on all consoles (sync.c)
    ('updatePhysicalReady__Q23ITF5ActorFv', 0, 0x9421FFF0, 'port_actor_ready'),
    ('port_actor_ready_more', 0, 0xDEAD0053, 'updatePhysicalReady__Q23ITF5ActorFv+4'),
    ('updatePhysicalReady__Q23ITF13SubSceneActorFv', 0, 0x9421FFF0, 'port_scene_ready'),
    ('port_scene_ready_more', 0, 0xDEAD0053, 'updatePhysicalReady__Q23ITF13SubSceneActorFv+4'),
    ('addObjectInGroupForUpdate__Q23ITF8PickableFPQ23ITF11ObjectGroupi', 0, 0x9421FFE0, 'port_add'),
    ('port_add_more', 0, 0xDEAD0053, 'addObjectInGroupForUpdate__Q23ITF8PickableFPQ23ITF11ObjectGroupi+4'),
    ('addObjectInGroupForUpdate__Q23ITF13SubSceneActorFPQ23ITF11ObjectGroupi', 0, 0x9421FFD0, 'port_scene_add'),
    ('port_scene_add_more', 0, 0xDEAD0053, 'addObjectInGroupForUpdate__Q23ITF13SubSceneActorFPQ23ITF11ObjectGroupi+4'),
    ('update__Q23ITF20ApplicationFrameworkFv', 0x340, None, ('bl', 'port_files')),
    ('port_files_game', 0, 0xDEAD0053, 'synchronize__Q23ITF15ResourceManagerFv'),
    ('setActiveForFrame__Q23ITF8PickableFUi', 0, 0x9421FFE0, 'port_active'),
    ('port_active_more', 0, 0xDEAD0053, 'setActiveForFrame__Q23ITF8PickableFUi+4'),
    ('startFrame__Q23ITF5WorldFv', 0xB0, None, ('bl', 'port_build')),
    ('port_start_frame_game', 0, 0xDEAD0053, 'startFrame__Q23ITF5WorldFv'),
    ('port_build_game', 0, 0xDEAD0053, 'buildActiveObjectsList__Q23ITF5WorldFUiRQ23ITF21SafeArray<Us,8,5,1,1>Ui'),
    ('synchronize__Q23ITF15ResourceManagerFv', 0x468, None, ('bl', 'port_res_destroy')),
    ('synchronize__Q23ITF15ResourceManagerFv', 0x470, None, ('bl', 'port_res_tell')),
    ('port_res_destroy_game', 0, 0xDEAD0053, 'manageDestruction__Q23ITF15ResourceManagerFii'),
    ('port_res_tell_game', 0, 0xDEAD0053, 'callResourceCallBack__Q23ITF15ResourceManagerFv'),
    ('port_player_info_game', 0, 0xDEAD0021, 'getPlayerIDInfo__Q23ITF11GameManagerCFRCQ23ITF8StringID'),
    ('port_shooter_code_game', 0, 0xDEAD0054, 'activatePlayerForCurMode__Q23ITF29Ray_ShooterGameModeControllerFPQ23ITF6PlayerRCQ23ITF5Vec3d'),
    # The camera lets go of who has left (sync.c)
    ('port_camera_off_game', 0, 0xDEAD0055, 'unregisterSubject__Q23ITF23CameraControllerManagerFQ23ITF9ObjectRef'),
    ('port_camera_to_game', 0, 0xDEAD0056, 'teleport__Q23ITF23CameraControllerManagerFRCQ23ITF5Vec3d'),
    ('port_player_of_game', 0, 0xDEAD0057, 'getPlayerFromActor__Q23ITF11GameManagerFQ23ITF9ObjectRefi'),
    # A mosquito for the extra characters (sync.c): lwz r0, 0x1C(r3)
    ('createPlayers__Q23ITF29Ray_ShooterGameModeControllerFv', 0x148, 0x8003001C, ('bl', 'port_shooter_id')),
    ('port_player_set_game', 0, 0xDEAD0022, 'setCurrentPlayerIDInfo__Q23ITF6PlayerFPCQ23ITF12PlayerIDInfo'),
    # A costume of the game takes the place of a character of the Workshop (sync.c): bctrl
    ('applyCostume__Q23ITF26Ray_PlayerCostumeComponentFPQ23ITF6PlayerPQ23ITF5Actor', 0x370, 0x4E800421, ('bl', 'port_costume')),
    # The bubbles of the Workshop in the Snoring Tree (sync.c)
    ('onActorLoaded__Q23ITF33Ray_PlayerCostumeManagerComponentFQ33ITF8Pickable13HotReloadType', 0x10, 0x4E800020, 'port_bubbles'),
    ('calculateState__Q23ITF26Ray_PlayerCostumeComponentFv', 0xAC, None, ('bl', 'port_bubble_there')),
    ('updateNewIcon__Q23ITF26Ray_PlayerCostumeComponentFv', 0x40, None, ('bl', 'port_bubble_seen')),
    ('port_bubble_there_game', 0, 0xDEAD0059, 'isCostumeAvailable__Q23ITF33Ray_PlayerCostumeManagerComponentCFRCQ23ITF8StringID'),
    ('port_bubble_seen_game', 0, 0xDEAD005A, 'hasCostumeBeenUsed__Q23ITF15Ray_GameManagerCFRCQ23ITF8StringID'),
    ('port_path_game', 0, 0xDEAD005B, '__ct__Q23ITF4PathFPCc'),
    ('port_path_end_game', 0, 0xDEAD005C, '__dt__Q23ITF4PathFv'),
    ('port_ref_actor_game', 0, 0xDEAD005F, 'getActor__Q23ITF7AIUtilsFQ23ITF9ObjectRef'),
    ('port_scene_game', 0, 0xDEAD005D, 'getScene__Q23ITF8PickableCFv'),
    ('port_spawn_game', 0, 0xDEAD005E, 'spawnActor__Q23ITF13ActorsManagerFRCQ23ITF5Vec3dPQ23ITF5SceneRCQ23ITF4PathiPQ23ITF13ResourceGroup'),
    ('port_costume_game', 0, 0xDEAD0058, 'changePlayerIdInfoForPlayer__Q23ITF15Ray_GameManagerFPQ23ITF6PlayerPCQ23ITF12PlayerIDInfo'),
    ('resetToWorldMap__Q23ITF15Ray_GameManagerFi', 0, 0x9421FF20, 'port_to_map'),
    ('isPowerUpEnabled__Q23ITF29Ray_PlayerControllerComponentCFRCQ23ITF8StringID', 0x40, None, ('bl', 'port_power')),
    ('port_power_game', 0, 0xDEAD004B, 'isEnabled__Q23ITF18Ray_PowerUpManagerCFRCQ23ITF8StringID'),
    ('setParams__Q23ITF13SoundInstanceFQ23ITF9ObjectRefPCQ23ITF15SoundDescriptor', 0, 0x9421FFD0, 'port_seed_sound'),
    ('port_seed_sound_more', 0, 0xDEAD004E, 'setParams__Q23ITF13SoundInstanceFQ23ITF9ObjectRefPCQ23ITF15SoundDescriptor+4'),
    ('onLoaded__Q23ITF5ActorFQ33ITF8Pickable13HotReloadType', 0, 0x9421FFA0, 'port_seed_actor'),
    ('port_seed_actor_more', 0, 0xDEAD004F, 'onLoaded__Q23ITF5ActorFQ33ITF8Pickable13HotReloadType+4'),
    ('port_seed_code_game', 0, 0xDEAD0050, 'computeRandomAnimNumber__Q23ITF11AIComponentFv'),
    # The game waits for the GPU before each vertex buffer it throws away: thousands of them at the end of a level, each
    # with a token through the queue and back. GXDrawDone waits for what is queued, so all but the first cost nothing.
    ('syncGPU__Q23ITF14GFXAdapter_WIIFv', 0, 0x9421FFE0, 'wii_GXDrawDone'),
    ('port_gfx_code_game', 0, 0xDEAD0052, 'CleanupThread__3ITFFPv'),
    ('port_kill_game', 0, 0xDEAD0051, 'processInstantKill__Q23ITF29Ray_PlayerControllerComponentFv'),
    ('port_give_game', 0, 0xDEAD004D, 'processPowerUp__Q23ITF29Ray_PlayerControllerComponentFPCQ23ITF16Ray_EventPowerUp'),
    ('port_back_game', 0, 0xDEAD004C, 'triggerRestoreDeath__Q23ITF15Ray_GameManagerFQ23ITF9ObjectRef'),
    ('port_end_prepare_game', 0, 0xDEAD0046, 'preloadEndLevelMap__Q23ITF15Ray_GameManagerFv'),
    ('port_map_prepared_game', 0, 0xDEAD0049, 'isPreloadedMapLoaded__Q23ITF11GameManagerFQ23ITF9ObjectRef'),
    ('port_end_game', 0, 0xDEAD004A, 'switchToPreloadedEndLevelMap__Q23ITF15Ray_GameManagerFv'),
    ('port_base_map_game', 0, 0xDEAD0047, 'mayLoadBaseMap__Q23ITF11GameManagerFv'),
    ('port_base_map_off_game', 0, 0xDEAD0048, 'mayUnloadBaseMap__Q23ITF11GameManagerFv'),
    ('port_to_map_more', 0, 0xDEAD0045, 'resetToWorldMap__Q23ITF15Ray_GameManagerFi+4'),
    ('port_load_map_game', 0, 0xDEAD0023, 'loadMapThroughLoadingScreen__Q23ITF15Ray_GameManagerFQ23ITF8StringID'),
    # Skipping a cutscene: online both players have to want it (skip.c)
    ('Receive__Q23ITF23SequencePlayerComponentFUifRCQ23ITF8StringID', 0, 0x800300EC, 'port_skip_button'),
    ('skipSequenceRequested__Q23ITF23SequencePlayerComponentFQ23ITF12EContextIcon', 0, 0x9421FFF0, 'port_skip_asked'),
    ('port_icon_type_game', 0, 0xDEAD0024, 'getType__Q23ITF19ContextIconsManagerCFQ23ITF12EContextIcon'),
    ('rand', 0, 0x3C6041C6, 'port_rand'),
    # The bird boss, for a test (sync.c)
    ('Update__Q23ITF23Ray_BossBirdAIComponentFf', 0x1C, None, ('bl', 'port_bird')),
    ('port_bird_event', 0, 0xDEAD0053, 'onEvent__Q23ITF23Ray_BossBirdAIComponentFPQ23ITF5Event'),
    ('port_bird_bubo', 0, 0xDEAD0053, 'triggerBubo__Q23ITF23Ray_BossBirdAIComponentFv'),
    ('port_bird_game', 0, 0xDEAD0053, 'Update__Q23ITF15Ray_AIComponentFf'),
]

syms = {}
for l in subprocess.run([nm, elf], capture_output=True, text=True, check=True).stdout.splitlines():
    p = l.split()
    if len(p) == 3:
        syms[p[2]] = int(p[0], 16)

data = bytearray(open(elf, 'rb').read())
shoff, = struct.unpack('>I', data[0x20:0x24])
shentsize, shnum = struct.unpack('>HH', data[0x2E:0x32])
secs = []
for i in range(shnum):
    sh = data[shoff + i * shentsize:shoff + (i + 1) * shentsize]
    name, typ, flags, addr, off, size = struct.unpack('>IIIIII', sh[:24])
    if typ == 1 and flags & 2:  # PROGBITS, allocated (code and data)
        secs.append((addr, off, size))

# Relocations of the code: the console's loader applies them again, so a patched branch must be patched there
# too, or it goes back to the function it had.
symtab = None
relas = []
for i in range(shnum):
    sh = struct.unpack('>10I', data[shoff + i * shentsize:shoff + i * shentsize + 40])
    if sh[1] == 2:
        symtab = sh
    elif sh[1] == 4:
        relas.append(sh)
index = {}
for i in range(symtab[5] // 16):
    value, kind = struct.unpack_from('>I4xB', data, symtab[4] + i * 16 + 4)
    if kind & 15 in (0, 2) and value:
        index.setdefault(value, i)
rela_at = {}
for sh in relas:
    for o in range(sh[4], sh[4] + sh[5], 12):
        where, info = struct.unpack_from('>II', data, o)
        rela_at.setdefault(where & ~3, []).append((o, info & 255))
moved = 0

for fn, delta, old, new in PATCHES:
    a = syms[fn] + delta
    target = None
    link = 0
    if isinstance(new, tuple) and new[0] == 'bl':  # bl <symbol>
        link, new = 1, new[1]
    if isinstance(new, tuple):  # ('addr', symbol): the symbol's distance from port_loc_gettext
        new = (syms[new[1]] - syms['port_loc_gettext']) & 0xFFFFFFFF
    elif isinstance(new, str):  # b <symbol>
        if new.endswith('+4'):  # past the instruction that was replaced
            syms[new] = syms[new[:-2]] + 4
            index.setdefault(syms[new], None)
        target = syms[new]
        rel = syms[new] - a
        if not -0x2000000 <= rel < 0x2000000:
            sys.exit('game_patch: %s out of branch range' % new)
        new = 0x48000000 | (rel & 0x03FFFFFC) | link
    for o, kind in rela_at.get(a, []):
        if kind == 0:
            continue
        if kind != 10 or target is None:  # R_PPC_REL24
            sys.exit('game_patch: %s+0x%X has relocation %d' % (fn, delta, kind))
        struct.pack_into('>IIi', data, o, a, index[target] << 8 | kind, 0)
        moved += 1
    for addr, off, size in secs:
        if addr <= a < addr + size:
            fo = off + a - addr
            cur, = struct.unpack('>I', data[fo:fo + 4])
            if old is not None and cur != old:
                sys.exit('game_patch: %s+0x%X is %08X, expected %08X' % (fn, delta, cur, old))
            data[fo:fo + 4] = struct.pack('>I', new)
            break
    else:
        sys.exit('game_patch: %s not in code' % fn)
open(elf, 'wb').write(data)
print('game_patch: %d instructions patched, %d relocations moved' % (len(PATCHES), moved))
