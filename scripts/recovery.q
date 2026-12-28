// SPDX-License-Identifier: GPL-3.0-or-later
// The module keeps physical connection truth; this script owns only menus and user intent.
gcr_ready = 0
gcr_ui_open = 0
gcr_input_active = 0
gcr_input_locked = 0
gcr_cursor = 0
gcr_first = 0
gcr_rows = []
gcr_notice = ''
gcr_screen = overview
gcr_selected_slot = -1
gcr_pending_kind = 0
gcr_last_ack = 0
gcr_last_native = -1
gcr_seen_loss = 0
gcr_last_proposal = 0
gcr_last_cookie = 0
gcr_manual = 0
gcr_opening = 0
gcr_resume_wait = 0
gcr_resume_loss = 0
gcr_focus_return = None
gcr_episode_loss = 0
gcr_proposal_loss = 0
gcr_proposal_topology = 0
gcr_proposal_list = 0
gcr_proposal_token = 0
gcr_proposal_slot = -1
gcr_weights = [1 2 4 8]
gcr_heartbeat_start = 0
gcr_popup_owned = 0
gcr_page = 0
gcr_episode_topology = 0
gcr_native_view = {}
gcr_drawn_view = {}
gcr_dialog_generation = 0
gcr_ui_session = 0

script GHWTDEControllerRecovery_Load
    KillSpawnedScript Name = gcr_monitor
    change gcr_ready = 0
    #"0xf8ae4073" id = gcr_after_mods type = #"0xc8d2d44f"
endscript

script gcr_after_mods
    if ($gcr_ready = 1)
        return
    endif
    RegisterState { name = uistate_gcr_recovery Task = { name = task_menu params = { base_name = 'gcr_recovery' pakname = 'select_controller' focus_id = pu_warning_vmenu } } }
    change gcr_ready = 1
    KillSpawnedScript Name = gcr_monitor
    SpawnScriptNow gcr_monitor
    printf '[BackOnStage] Script monitor loaded.'
endscript

// A queued UI callback may run after the native module has lost its bridge.
script gcr_bridge_valid
    if GlobalExists name = gcr_bridge type = structure
        if ($gcr_bridge.schema = 1)
            return TRUE
        endif
    endif
    return FALSE
endscript

script gcr_change_bridge
    if gcr_bridge_valid
        gcr_apply_bridge_fields <...>
    endif
endscript

script gcr_clear_proposal
    change gcr_proposal_loss = 0
    change gcr_proposal_topology = 0
    change gcr_proposal_list = 0
    change gcr_proposal_token = 0
    change gcr_proposal_slot = -1
    change gcr_selected_slot = -1
    change gcr_last_proposal = 0
    if gcr_bridge_valid
        change gcr_last_proposal = ($gcr_bridge.proposal_seq)
    endif
endscript

script gcr_publish_players
    c0 = -1
    c1 = -1
    c2 = -1
    c3 = -1
    b0 = 0
    b1 = 0
    b2 = 0
    b3 = 0
    i = 0
    begin
        if (<i> < $current_num_players)
            RemoveParameter controller
            GetPlayerInfo (<i> + 1) controller
            if NOT GotParam controller
                controller = -1
            endif
            FormatText checksumName = status 'player%n_status' n = (<i> + 1)
            bot = ($<status>.bot_play)
            if (<bot> = 1)
                controller = ($<status>.bot_original_controller)
            endif
            switch <i>
                case 0
                c0 = <controller>
                b0 = <bot>
                case 1
                c1 = <controller>
                b1 = <bot>
                case 2
                c2 = <controller>
                b2 = <bot>
                case 3
                c3 = <controller>
                b3 = <bot>
            endswitch
        endif
        i = (<i> + 1)
    repeat 4
    // Permission to pause is separate from permission to change the screen.
    // A transient UI event must never delay score protection in ordinary play.
    eligible = 1
    if ($is_attract_mode = 1 || $is_changing_levels = 1 || $current_playing_transition = songwon || $end_credits = 1 || $shutdown_game_for_signin_change_flag = 1)
        eligible = 0
    endif
    if ScriptIsRunning Name = GuitarEvent_SongWon_Spawned
        eligible = 0
    endif
    if NOT ($MemcardDoneScript = nullscript)
        eligible = 0
    endif
    if ($paused_for_hardware = 1 || $g_tutorial_pause_is_up = 1 || $g_connection_loss_dialogue = 1)
        eligible = 0
    endif
    GetArraySize ($sysnotify_paused_controllers)
    if (<array_size> > 0)
        eligible = 0
    endif
    if ($playing_song = 0 || $is_network_game = 1)
        eligible = 0
    endif
    if (<eligible> = 1)
        if ObjectExists id = UI
            UI ::menustack_getstackcontents
            if (<stack_size> > 0)
                i = 0
                begin
                    state = (<stack> [<i>].base_name)
                    if (<state> = 'fail_song' || <state> = 'song_breakdown' || <state> = 'controller_disconnect' || <state> = 'options_calibrate_lag' || <state> = 'options_calibrate_lag_warning' || <state> = 'encore_confirmation' || <state> = 'pausemenu_quit_warning')
                        eligible = 0
                        break
                    endif
                    if (<state> = 'gameplay')
                        break
                    endif
                    i = (<i> + 1)
                repeat <stack_size>
            endif
        else
            eligible = 0
        endif
    endif
    safe = <eligible>
    if Is_ui_event_running
        safe = 0
    endif
    if ScreenElementExists id = popup_warning_container
        safe = 0
    endif
    // Avoid entering the write adapter at all when context is unchanged.
    if ($gcr_bridge.playing != ($playing_song) || $gcr_bridge.network != ($is_network_game) || $gcr_bridge.practice != ($practice_enabled) || $gcr_bridge.active_mask != 0 || $gcr_bridge.player_count != ($current_num_players) || $gcr_bridge.p0_controller != <c0> || $gcr_bridge.p1_controller != <c1> || $gcr_bridge.p2_controller != <c2> || $gcr_bridge.p3_controller != <c3> || $gcr_bridge.p0_bot != <b0> || $gcr_bridge.p1_bot != <b1> || $gcr_bridge.p2_bot != <b2> || $gcr_bridge.p3_bot != <b3> || $gcr_bridge.pause_eligible != <eligible> || $gcr_bridge.ui_safe != <safe>)
        gcr_change_bridge playing = ($playing_song) network = ($is_network_game) practice = ($practice_enabled) active_mask = 0 player_count = ($current_num_players) p0_controller = <c0> p1_controller = <c1> p2_controller = <c2> p3_controller = <c3> p0_bot = <b0> p1_bot = <b1> p2_bot = <b2> p3_bot = <b3> pause_eligible = <eligible> ui_safe = <safe>
    endif
endscript

script gcr_monitor
    SetScriptCannotPause
    begin
        if gcr_bridge_valid
            gcr_publish_players
            if NOT ($gcr_bridge.native_cookie = $gcr_last_cookie)
                change gcr_last_cookie = ($gcr_bridge.native_cookie)
                change gcr_pending_kind = 0
                change gcr_last_ack = 0
                gcr_clear_proposal
                change gcr_page = 0
                change gcr_native_view = {}
                change gcr_drawn_view = {}
                change gcr_resume_wait = 0
                change gcr_resume_loss = 0
                phase = 0
                if ($gcr_ui_open = 1)
                    phase = 1
                endif
                gcr_change_bridge request_seq = 0 request_kind = 0 ui_phase = <phase> resume_loss_seq = 0
                if ($gcr_ui_open = 1)
                    change gcr_notice = 'Recovery restarted. Choose the missing player again.'
                    change gcr_screen = overview
                endif
            endif
            GetElapsedTime starttime = ($gcr_heartbeat_start)
            if (<elapsedtime> >= 100 || <elapsedtime> < 0 || $gcr_bridge.script_seq = 0 || $gcr_bridge.script_cookie != $gcr_bridge.native_cookie)
                GetStartTime
                change gcr_heartbeat_start = <starttime>
                seq = ($gcr_bridge.script_seq + 1)
                if (<seq> > 1000000000)
                    seq = 1
                endif
                gcr_change_bridge script_cookie = ($gcr_bridge.native_cookie) observed_native_seq = ($gcr_bridge.native_seq) script_seq = <seq>
            endif
            if ($gcr_pending_kind > 0 && $gcr_bridge.ack_seq = $gcr_bridge.request_seq)
                gcr_receive_ack
            endif
            if ($gcr_ui_open = 1)
                if ($gcr_bridge.loss_seq != $gcr_episode_loss)
                    change gcr_episode_loss = ($gcr_bridge.loss_seq)
                    change gcr_resume_wait = 0
                    change gcr_pending_kind = 0
                    gcr_clear_proposal
                    change gcr_page = 0
                    change gcr_screen = overview
                    gcr_change_bridge ui_phase = 1 resume_loss_seq = 0
                    change gcr_notice = 'A controller disconnected again. Review the current missing players.'
                endif
                if ($gcr_episode_topology != $gcr_bridge.topology_seq)
                    change gcr_episode_topology = ($gcr_bridge.topology_seq)
                    if ($gcr_screen = proposal || $gcr_screen = challenge || $gcr_screen = candidates)
                        change gcr_pending_kind = 0
                        gcr_clear_proposal
                        change gcr_screen = overview
                        change gcr_page = 0
                        gcr_change_bridge ui_phase = 1
                        change gcr_notice = 'The controller list changed. Choose the missing player again.'
                    endif
                endif
                if (($gcr_screen = challenge || $gcr_screen = proposal) && $gcr_bridge.challenge_error != 0)
                    change gcr_screen = overview
                    gcr_clear_proposal
                    change gcr_page = 0
                    gcr_change_bridge ui_phase = 1
                    change gcr_notice = 'That input also belongs to another controller, or more than one controller responded. Retry using one unassigned controller.'
                    change gcr_cursor = 0
                    change gcr_page = 0
                    gcr_rebuild_rows
                endif
                if ($gcr_bridge.challenge_error = 0 && $gcr_bridge.proposal_token > 0 && $gcr_bridge.proposal_seq != $gcr_last_proposal)
                    change gcr_last_proposal = ($gcr_bridge.proposal_seq)
                    change gcr_proposal_loss = ($gcr_bridge.loss_seq)
                    change gcr_proposal_topology = ($gcr_bridge.topology_seq)
                    change gcr_proposal_list = ($gcr_bridge.candidate_list_seq)
                    change gcr_proposal_token = ($gcr_bridge.proposal_token)
                    change gcr_proposal_slot = ($gcr_bridge.proposal_slot)
                    change gcr_screen = proposal
                    gcr_change_bridge ui_phase = 3
                    change gcr_notice = 'Controller identified. Confirm the player assignment below.'
                    change gcr_cursor = 0
                    change gcr_page = 0
                    gcr_rebuild_rows
                endif
                if ($gcr_bridge.native_seq != $gcr_last_native)
                    change gcr_last_native = ($gcr_bridge.native_seq)
                    view = { loss = ($gcr_bridge.loss_seq) topology = ($gcr_bridge.topology_seq) missing = ($gcr_bridge.missing_mask) ambiguous = ($gcr_bridge.ambiguous_mask) phase = ($gcr_bridge.phase) pause_owned = ($gcr_bridge.pause_owned) blocked = ($gcr_bridge.claim_blocked_mask) candidate_count = ($gcr_bridge.candidate_count) candidate_list = ($gcr_bridge.candidate_list_seq) proposal = ($gcr_bridge.proposal_seq) error = ($gcr_bridge.challenge_error) p0 = ($gcr_bridge.p0_sio) p1 = ($gcr_bridge.p1_sio) p2 = ($gcr_bridge.p2_sio) p3 = ($gcr_bridge.p3_sio) }
                    if ($gcr_screen = candidates)
                        gcr_candidate_snapshot
                        view = { <view> candidates = <candidate_view> }
                    endif
                    if NOT CompareStructs struct1 = ($gcr_native_view) struct2 = <view>
                        change gcr_native_view = <view>
                        gcr_rebuild_rows
                    endif
                endif
            endif
            if ($gcr_resume_wait = 1)
                if ($gcr_bridge.loss_seq != $gcr_resume_loss)
                    // A later loss cannot borrow an earlier permission to resume.
                    change gcr_resume_wait = 0
                    gcr_change_bridge resume_loss_seq = 0 ui_phase = 0
                elseif NOT GameIsPaused
                    if ($winport_in_countdown = 0)
                        gcr_change_bridge resume_loss_seq = ($gcr_resume_loss) ui_phase = 0
                        change gcr_resume_wait = 0
                    endif
                endif
            endif
        endif
        Wait 1 gameframe
    repeat
endscript

script gcr_open
    change gcr_manual = 1
    gcr_begin_open <...>
endscript

script gcr_open_automatic
    // Kept as a harmless compatibility callback. Native loss handling opens
    // the ordinary pause menu; only the user opens the recovery tools.
    return
endscript

script gcr_begin_open
    if NOT gcr_bridge_valid
        return
    endif
    if ($gcr_ready = 0 || $gcr_ui_open = 1 || $gcr_opening = 1 || $gcr_bridge.schema != 1)
        return
    endif
    if ($playing_song = 1)
        if NOT GameIsPaused
            // Recovery-only mode never silently pauses an unpaused song.
            printf '[BackOnStage] Pause the song before opening Back on Stage.'
            return
        endif
    endif
    if Is_ui_event_running
        return
    endif
    if ScreenElementExists id = popup_warning_container
        printf '[BackOnStage] Close the other dialog before opening recovery.'
        return
    endif
    change gcr_opening = 1
    if GotParam device_num
        change last_start_pressed_device = <device_num>
    endif
    ui_event_wait event = menu_change data = { state = uistate_gcr_recovery is_popup }
endscript

script ui_init_gcr_recovery
    KillSpawnedScript Name = gcr_abort_open
    change gcr_ui_session = ($gcr_ui_session + 1)
    change gcr_input_locked = 0
    change gcr_opening = 0
    change gcr_ui_open = 1
    change gcr_screen = overview
    if NOT gcr_bridge_valid
        SpawnScriptNow gcr_abort_open params = { session = ($gcr_ui_session) }
        return
    endif
    change gcr_episode_loss = ($gcr_bridge.loss_seq)
    change gcr_episode_topology = ($gcr_bridge.topology_seq)
    gcr_clear_proposal
    change gcr_native_view = {}
    change gcr_drawn_view = {}
    change gcr_cursor = 0
    change gcr_page = 0
    change gcr_notice = ''
    if ($playing_song = 1)
        disable_pause
    endif
    gcr_change_bridge ui_phase = 1
endscript

script ui_create_gcr_recovery
    if NOT gcr_bridge_valid
        SpawnScriptNow gcr_abort_open params = { session = ($gcr_ui_session) }
        return
    endif
    if ScreenElementExists id = popup_warning_container
        printf '[BackOnStage] Another dialog owns the screen; returning without replacing it.'
        SpawnScriptNow gcr_abort_open params = { session = ($gcr_ui_session) }
        return
    endif
    // Native helpers create all visible roots and focus controls first.
    change gcr_input_active = 1
    gcr_rebuild_rows
    printf '[BackOnStage] Recovery dialog created using native warning-menu widgets.'
endscript

script gcr_destroy_popup
    if ($gcr_popup_owned = 1)
        if ScreenElementExists id = gcr_popup_marker
            destroy_popup_warning_menu
        endif
    endif
    change gcr_popup_owned = 0
endscript

script ui_destroy_gcr_recovery
    gcr_destroy_popup
    if ScreenElementExists id = gcr_root
        DestroyScreenElement id = gcr_root
    endif
    change gcr_input_active = 0
endscript

script ui_deinit_gcr_recovery
    // Native failover must restore navigation even if gcr_bridge was removed.
    gcr_destroy_popup
    if ($playing_song = 1)
        enable_pause
    endif
    if ScreenElementExists id = gcr_root
        DestroyScreenElement id = gcr_root
    endif
    change gcr_ui_open = 0
    change gcr_opening = 0
    change gcr_input_active = 0
    change gcr_input_locked = 0
    change gcr_pending_kind = 0
    gcr_clear_proposal
    change gcr_drawn_view = {}
    if ($gcr_resume_wait = 0)
        gcr_change_bridge ui_phase = 0 resume_loss_seq = 0
    endif
endscript


script gcr_append_row
    AddArrayElement array = ($gcr_rows) element = { text = <text> action = <action> slot = <slot> token = <token> }
    change gcr_rows = <array>
endscript

script gcr_role_label
    label = 'Controller'
    FormatText TextName = label 'Controller slot %n' n = (<slot> + 1)
    i = 0
    begin
        sio = -1
        switch <i>
            case 0
            sio = ($gcr_bridge.p0_sio)
            case 1
            sio = ($gcr_bridge.p1_sio)
            case 2
            sio = ($gcr_bridge.p2_sio)
            case 3
            sio = ($gcr_bridge.p3_sio)
        endswitch
        if (<sio> = <slot> && <i> < $current_num_players)
            GetPlayerInfo (<i> + 1) part
            FormatText TextName = label 'Player %n - %p' n = (<i> + 1) p = <part>
            break
        endif
        i = (<i> + 1)
    repeat 4
    return { label = <label> }
endscript

script gcr_rebuild_rows
    if NOT gcr_bridge_valid
        SpawnScriptNow gcr_abort_open params = { session = ($gcr_ui_session) }
        return
    endif
    change gcr_rows = []
    if ($gcr_bridge.native_cookie = 0 || $gcr_bridge.script_cookie != $gcr_bridge.native_cookie)
        change gcr_notice = 'The native recovery module is not ready. Normal controls are unchanged.'
    elseif ($gcr_screen = proposal)
        gcr_role_label slot = ($gcr_proposal_slot)
        FormatText TextName = label 'Confirm controller for %p' p = <label>
        gcr_append_row text = <label> action = commit slot = ($gcr_proposal_slot) token = ($gcr_proposal_token)
        gcr_append_row text = 'Try a different controller' action = retry slot = ($gcr_proposal_slot) token = 0
    elseif ($gcr_screen = candidates)
        i = 0
        begin
            if (<i> < $gcr_bridge.candidate_count)
                gcr_read_candidate index = <i>
                if (<candidate_token> > 0)
                    if gcr_mask_has mask = <candidate_compatible_mask> slot = ($gcr_selected_slot)
                        FormatText TextName = label 'Returning controller %n - select, then press and release its confirm control' n = (<i> + 1)
                        gcr_append_row text = <label> action = candidate slot = ($gcr_selected_slot) token = <candidate_token>
                    endif
                endif
            endif
            i = (<i> + 1)
        repeat 32
        gcr_append_row text = 'Back to missing players' action = cancel slot = -1 token = 0
    elseif ($gcr_screen = challenge)
        gcr_append_row text = 'Choose a returning controller from the list' action = candidates slot = ($gcr_selected_slot) token = 0
        gcr_append_row text = 'Cancel controller selection' action = cancel slot = -1 token = 0
    else
        i = 0
        begin
            if gcr_mask_has mask = ($gcr_bridge.missing_mask) slot = <i>
                gcr_role_label slot = <i>
                FormatText TextName = label 'Select controller for %p' p = <label>
                gcr_append_row text = <label> action = challenge slot = <i> token = 0
            endif
            i = (<i> + 1)
        repeat 4
        if ($gcr_bridge.missing_mask = 0 && $gcr_bridge.ambiguous_mask = 0)
            if ($playing_song = 1)
                if ($gcr_bridge.pause_owned = 1)
                    gcr_append_row text = 'Continue song (normal countdown)' action = resume slot = -1 token = 0
                else
                    gcr_append_row text = 'Return to pause menu (controllers ready)' action = resume slot = -1 token = 0
                endif
            else
                gcr_append_row text = 'Return to previous menu' action = return slot = -1 token = 0
            endif
        endif
        if ($playing_song = 1)
            gcr_append_row text = 'Open the normal pause menu' action = native_menu slot = -1 token = 0
        else
            gcr_append_row text = 'Back' action = return slot = -1 token = 0
        endif
    endif
    GetArraySize ($gcr_rows)
    if (<array_size> = 0)
        gcr_append_row text = 'Back' action = return slot = -1 token = 0
    endif
    GetArraySize ($gcr_rows)
    if ($gcr_cursor >= <array_size>)
        change gcr_cursor = (<array_size> - 1)
    endif
    if ($gcr_cursor < 0)
        change gcr_cursor = 0
    endif
    gcr_render
endscript

script gcr_render
    if NOT gcr_bridge_valid
        SpawnScriptNow gcr_abort_open params = { session = ($gcr_ui_session) }
        return
    endif
    if ($gcr_ui_open = 0)
        return
    endif
    // A foreign hardware warning must never be destroyed or rebuilt by us.
    if ScreenElementExists id = popup_warning_container
        if NOT ScreenElementExists id = gcr_popup_marker
            printf '[BackOnStage] Another dialog took ownership; recovery redraw skipped.'
            change gcr_popup_owned = 0
            return
        endif
    endif
    text = ($gcr_notice)
    if ($gcr_pending_kind > 0)
        text = 'Waiting for the recovery module...'
    elseif ($gcr_screen = challenge)
        text = 'On the returning controller: release its confirm control, press it once, then release it. No player is reassigned until you confirm.'
    elseif ($gcr_screen = proposal)
        text = 'Confirm this assignment. The player, instrument, bindings and song position are preserved.'
    elseif ($gcr_bridge.missing_mask > 0 && $gcr_notice = '')
        text = 'Your players remain reserved. Reconnect a controller, or select a missing player below.'
    elseif ($gcr_bridge.missing_mask = 0 && $gcr_notice = '')
        text = 'Controllers are ready. Gameplay remains paused until you choose to continue.'
    endif

    GetArraySize ($gcr_rows)
    count = <array_size>
    first = ($gcr_page * 5)
    if (<first> >= <count>)
        change gcr_page = 0
        first = 0
    endif
    draw = { text = <text> rows = ($gcr_rows) page = ($gcr_page) }
    if ($gcr_popup_owned = 1)
        if ScreenElementExists id = gcr_popup_marker
            if CompareStructs struct1 = ($gcr_drawn_view) struct2 = <draw>
                return
            endif
        endif
    endif
    gcr_destroy_popup
    change gcr_drawn_view = <draw>
    change gcr_dialog_generation = ($gcr_dialog_generation + 1)
    options = []
    n = <first>
    begin
        if (<n> < <count>)
            row = ($gcr_rows [<n>])
            AddArrayElement array = <options> element = { text = (<row>.text) func = gcr_popup_choose func_params = { row_index = <n> dialog_generation = ($gcr_dialog_generation) } sound_func = nullscript }
            options = <array>
        endif
        n = (<n> + 1)
    repeat 5
    if ($gcr_page > 0)
        AddArrayElement array = <options> element = { text = 'Previous page' func = gcr_popup_page func_params = { direction = -1 dialog_generation = ($gcr_dialog_generation) } sound_func = nullscript }
        options = <array>
    endif
    if ((<first> + 5) < <count>)
        AddArrayElement array = <options> element = { text = 'Next page' func = gcr_popup_page func_params = { direction = 1 dialog_generation = ($gcr_dialog_generation) } sound_func = nullscript }
        options = <array>
    endif
    // The stock helper otherwise replaces player_device with the primary pad.
    // Its all-controller flag also works when no exclusive-device list exists.
    create_popup_warning_menu { title = 'BACK ON STAGE' textblock = { text = <text> } options = <options> use_all_controllers back_button_script = gcr_popup_back back_button_params = { dialog_generation = ($gcr_dialog_generation) } no_background no_helpers long }
    if ScreenElementExists id = PopupElement
        CreateScreenElement { type = ContainerElement id = gcr_popup_marker parent = PopupElement dims = (1.0, 1.0) }
        change gcr_popup_owned = 1
        if ScreenElementExists id = pu_warning_vmenu
            LaunchEvent type = focus target = pu_warning_vmenu
        else
            gcr_destroy_popup
            printf '[BackOnStage] Native dialog has no focus menu; returning to normal controls.'
            SpawnScriptNow gcr_abort_open params = { session = ($gcr_ui_session) }
        endif
    else
        // The helper may have made only its container. It was absent before
        // our synchronous create call, so this partial root is ours to remove.
        if ScreenElementExists id = popup_warning_container
            CreateScreenElement { type = ContainerElement id = gcr_popup_marker parent = popup_warning_container dims = (1.0, 1.0) }
            change gcr_popup_owned = 1
            gcr_destroy_popup
        endif
        printf '[BackOnStage] Native dialog creation failed; returning to normal controls.'
        SpawnScriptNow gcr_abort_open params = { session = ($gcr_ui_session) }
    endif
endscript

script gcr_abort_open
    SetScriptCannotPause
    SetSpawnInstanceLimits Max = 1 management = ignore_spawn_request
    // Let the current create/transition return before requesting another one.
    Wait 1 gameframe
    if ($gcr_ui_open = 0 || <session> != $gcr_ui_session)
        return
    endif
    // Do not wait for our own dialog to disappear: it needs no live bridge
    // to clean up. Only a foreign warning may hold the escape path open.
    gcr_destroy_popup
    begin
        if ($gcr_ui_open = 0 || <session> != $gcr_ui_session)
            return
        endif
        if NOT ScreenElementExists id = popup_warning_container
            break
        endif
        // An unrelated warning remains under its original owner's control.
        Wait 1 gameframe
    repeat
    ui_event_wait_for_safe
    if ($gcr_ui_open = 1 && <session> = $gcr_ui_session)
        gcr_native_menu session = ($gcr_ui_session)
    endif
endscript

script gcr_popup_choose
    if ($gcr_ui_open = 0 || <dialog_generation> != $gcr_dialog_generation)
        return
    endif
    GetArraySize ($gcr_rows)
    if (<row_index> < 0 || <row_index> >= <array_size>)
        return
    endif
    change gcr_cursor = <row_index>
    gcr_input_event <...> action = choose
endscript

script gcr_popup_page
    if ($gcr_ui_open = 0 || <dialog_generation> != $gcr_dialog_generation || $gcr_pending_kind > 0)
        return
    endif
    change gcr_page = ($gcr_page + <direction>)
    if ($gcr_page < 0)
        change gcr_page = 0
    endif
    gcr_render
endscript

script gcr_popup_back
    if ($gcr_ui_open = 0 || <dialog_generation> != $gcr_dialog_generation)
        return
    endif
    if NOT gcr_bridge_valid
        SpawnScriptNow gcr_abort_open params = { session = ($gcr_ui_session) }
        return
    endif
    if ($gcr_pending_kind > 0)
        gcr_native_menu session = ($gcr_ui_session)
        return
    endif
    gcr_input_event <...> action = back
endscript

script gcr_send_request
    if NOT gcr_bridge_valid
        change gcr_notice = 'The native recovery module is not ready.'
        return FALSE
    endif
    if ($gcr_ui_open = 0 || $gcr_pending_kind > 0)
        return FALSE
    endif
    if ($gcr_bridge.native_cookie = 0 || $gcr_bridge.script_cookie != $gcr_bridge.native_cookie)
        change gcr_notice = 'The native recovery module is not ready.'
        return FALSE
    endif
    gcr_change_bridge request_kind = <kind> request_slot = <slot> request_token = <token> request_loss_seq = ($gcr_bridge.loss_seq) request_topology_seq = ($gcr_bridge.topology_seq) request_candidate_list_seq = ($gcr_bridge.candidate_list_seq) ui_phase = 4
    if (<kind> = $gcr_req_commit)
        gcr_change_bridge request_loss_seq = ($gcr_proposal_loss) request_topology_seq = ($gcr_proposal_topology) request_candidate_list_seq = ($gcr_proposal_list)
    endif
    seq = ($gcr_bridge.request_seq + 1)
    if (<seq> > 1000000000)
        seq = 1
    endif
    change gcr_pending_kind = <kind>
    gcr_change_bridge request_seq = <seq>
    return true
endscript

script gcr_receive_ack
    if ($gcr_ui_open = 0 || $gcr_pending_kind = 0)
        return
    endif
    kind = ($gcr_pending_kind)
    change gcr_pending_kind = 0
    change gcr_last_ack = ($gcr_bridge.ack_seq)
    change gcr_page = 0
    if ($gcr_bridge.ack_result = $gcr_result_success)
        if (<kind> = $gcr_req_resume)
            gcr_finish_resume
            return
        elseif (<kind> = $gcr_req_commit)
            gcr_clear_proposal
            change gcr_screen = overview
            change gcr_notice = 'Controller restored. Choose Continue when ready.'
        elseif (<kind> = $gcr_req_challenge)
            change gcr_screen = challenge
            change gcr_notice = ''
        elseif (<kind> = $gcr_req_cancel)
            gcr_clear_proposal
            change gcr_screen = overview
            change gcr_notice = ''
        endif
    else
        change gcr_screen = overview
        switch ($gcr_bridge.ack_result)
            case 2
            change gcr_notice = 'The controller list changed. Select the missing player again.'
            case 3
            change gcr_notice = 'That selection is no longer valid. Try again.'
            case 4
            change gcr_notice = 'That controller cannot safely use this player profile.'
            case 5
            change gcr_notice = 'That controller already belongs to another player.'
            case 6
            change gcr_notice = 'The controller disconnected again. Reconnect it and retry.'
            case 7
            change gcr_notice = 'The game is busy. Wait briefly, then retry.'
            default
            change gcr_notice = 'Recovery could not complete. Your player remains reserved.'
        endswitch
    endif
    if ($gcr_ui_open = 1)
        gcr_change_bridge ui_phase = 1
        if ($gcr_screen = challenge || $gcr_screen = candidates)
            gcr_change_bridge ui_phase = 2
        endif
        gcr_rebuild_rows
    endif
endscript

script gcr_finish_resume
    if ($gcr_ui_open = 0)
        return
    endif
    if NOT gcr_bridge_valid
        return
    endif
    if ($gcr_bridge.script_cookie != $gcr_bridge.native_cookie || $gcr_bridge.ack_seq != $gcr_bridge.request_seq || $gcr_bridge.request_kind != $gcr_req_resume || $gcr_bridge.ack_result != $gcr_result_success)
        return
    endif
    if ($gcr_bridge.loss_seq != $gcr_bridge.request_loss_seq || $gcr_bridge.missing_mask > 0 || $gcr_bridge.ambiguous_mask > 0)
        change gcr_notice = 'A controller disconnected again. Review the missing players before continuing.'
        gcr_change_bridge ui_phase = 1
        gcr_rebuild_rows
        return
    endif
    GetArraySize ($sysnotify_paused_controllers)
    if (<array_size> > 0)
        change gcr_notice = 'Resolve the other hardware or microphone warning before resuming.'
        gcr_change_bridge ui_phase = 1
        gcr_rebuild_rows
        return
    endif
    change gcr_resume_loss = ($gcr_bridge.request_loss_seq)
    gcr_change_bridge resume_loss_seq = ($gcr_resume_loss)
    if ($playing_song = 1 && $gcr_bridge.pause_owned = 1)
        change gcr_resume_wait = 1
        gcr_change_bridge ui_phase = 5
        unpausegh3 from_handler
    else
        generic_event_back
    endif
endscript

script gcr_unlock_input
    SetScriptCannotPause
    Wait 1 gameframe
    change gcr_input_locked = 0
endscript

script gcr_input_event
    if ($gcr_input_active = 0 || $gcr_input_locked = 1)
        return
    endif
    change gcr_input_locked = 1
    SpawnScriptNow gcr_unlock_input
    if GotParam device_num
        change last_start_pressed_device = <device_num>
    endif
    if ($gcr_pending_kind > 0)
        return
    endif
    if (<action> = up)
        change gcr_cursor = ($gcr_cursor - 1)
    elseif (<action> = down)
        change gcr_cursor = ($gcr_cursor + 1)
    elseif (<action> = back)
        if ($gcr_screen = overview)
            gcr_native_menu session = ($gcr_ui_session)
            return
        endif
        gcr_send_request kind = ($gcr_req_cancel) slot = -1 token = 0
    elseif (<action> = choose)
        row = ($gcr_rows [$gcr_cursor])
        switch (<row>.action)
            case challenge
            change gcr_selected_slot = (<row>.slot)
            gcr_send_request kind = ($gcr_req_challenge) slot = (<row>.slot) token = 0
            case candidate
            gcr_send_request kind = ($gcr_req_challenge) slot = (<row>.slot) token = (<row>.token)
            case candidates
            change gcr_screen = candidates
            change gcr_page = 0
            change gcr_cursor = 0
            gcr_rebuild_rows
            return
            case commit
            gcr_send_request kind = ($gcr_req_commit) slot = (<row>.slot) token = (<row>.token)
            case retry
            gcr_send_request kind = ($gcr_req_challenge) slot = (<row>.slot) token = 0
            case cancel
            gcr_send_request kind = ($gcr_req_cancel) slot = -1 token = 0
            case resume
            gcr_send_request kind = ($gcr_req_resume) slot = -1 token = 0
            case native_menu
            gcr_native_menu session = ($gcr_ui_session)
            return
            case return
            generic_event_back
            return
        endswitch
    endif
    gcr_rebuild_rows
endscript

script gcr_native_menu
    if NOT GotParam session
        return
    endif
    if ($gcr_ui_open = 0 || <session> != $gcr_ui_session)
        return
    endif
    if ScreenElementExists id = popup_warning_container
        if NOT ScreenElementExists id = gcr_popup_marker
            SpawnScriptNow gcr_abort_open params = { session = ($gcr_ui_session) }
            return
        endif
    endif
    if ($playing_song = 1)
        if GameIsPaused
            ui_event_wait event = menu_replace data = {state = Uistate_pausemenu for_practice = ($practice_enabled)}
        elseif ($winport_in_countdown = 0)
            if NOT Is_ui_event_running
                RemoveParameter base_name
                ui_event_get_top
                if GotParam base_name
                    if (<base_name> = 'gcr_recovery')
                        // This is the stock unpausegh3 menu-back operation.
                        // Gameplay already runs; only remove our current task.
                        ui_event_wait event = menu_back data = {state = Uistate_gameplay}
                    endif
                endif
            endif
        endif
    else
        generic_event_back
    endif
endscript
