# Apply on the build-owned, already security-patched Bluepad32 overlay, never
# on FetchContent's checked-out source. Reconfiguration is idempotent.
function(dc_ogx_nano_replace var old new context)
    set(s "${${var}}")
    string(FIND "${s}" "${new}" done)
    if(NOT done EQUAL -1)
        return()
    endif()
    string(FIND "${s}" "${old}" pos)
    if(pos EQUAL -1)
        message(FATAL_ERROR "Xbox Nano: unexpected pinned Bluepad32 ${context}")
    endif()
    string(LENGTH "${old}" old_len)
    math(EXPR end "${pos}+${old_len}")
    string(SUBSTRING "${s}" ${end} -1 tail)
    string(FIND "${tail}" "${old}" duplicate)
    if(NOT duplicate EQUAL -1)
        message(FATAL_ERROR "Xbox Nano: ambiguous Bluepad32 ${context}")
    endif()
    string(REPLACE "${old}" "${new}" s "${s}")
    set(${var} "${s}" PARENT_SCOPE)
endfunction()

function(dc_ogx_nano_write_if_changed path content)
    file(READ "${path}" original)
    string(SHA256 old_sha "${original}")
    string(SHA256 new_sha "${content}")
    if(NOT old_sha STREQUAL new_sha)
        file(WRITE "${path}" "${content}")
    endif()
endfunction()

function(dc_ogx_prepare_xbox_nano bluepad_dir)
    set(base "${bluepad_dir}/src/components/bluepad32")
    set(list_file "${base}/include/controller/uni_controller_list.h")
    set(le_file "${base}/bt/uni_bt_le.c")
    set(parser_file "${base}/parser/uni_hid_parser_xboxone.c")
    file(READ "${list_file}" ids)
    file(READ "${le_file}" le)
    file(READ "${parser_file}" parser)
    set(old [==[	{ MAKE_CONTROLLER_ID( 0x045e, 0x0b13 ), k_eControllerType_XBoxOneController, "Xbox Series X Controller" },]==])
    set(new [==[	{ MAKE_CONTROLLER_ID( 0x045e, 0x0b4f ), k_eControllerType_XBoxOneController, "Xbox Nano Controller" }, // dc-ogx-w Nano BLE
	{ MAKE_CONTROLLER_ID( 0x045e, 0x0b13 ), k_eControllerType_XBoxOneController, "Xbox Series X Controller" },]==])
    dc_ogx_nano_replace(ids "${old}" "${new}" "controller ID")
    set(old [==[#include "parser/uni_hid_parser_xboxone.h"]==])
    set(new [==[#include "parser/uni_hid_parser_xboxone.h"
#include "Gamepad/Protocols/XboxNanoBluepad.h"]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "BLE decoder include")
    set(old [==[    if (ogxm_device_is_xbox_ble(device) || device->vendor_id == 0x045e) {
        uint16_t desc_len = 0;]==])
    set(new [==[    /* HIDS on CYW43 hangs on the long Report Map read on Xbox-family
     * devices. Nano uses its own RAW report decoder below; this descriptor
     * seeds BTstack's HOGP discovery only and is never used for Nano parsing. */
    if (xbox_nano_is_ble(device->vendor_id, device->product_id)) {
        uint16_t desc_len = 0;
        const uint8_t* desc = uni_hid_parser_xboxone_ble_hid_descriptor(&desc_len);
        hids_host_set_seed_hid_descriptor(device->conn.handle, desc, desc_len);
        logi("Xbox Nano BLE: seeded HOGP report map (%u bytes); RAW decoder stays separate\n", desc_len);
    } else if (ogxm_device_is_xbox_ble(device) || device->vendor_id == 0x045e) {
        uint16_t desc_len = 0;]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Nano descriptor selection")
    set(old [==[    report_len = gattservice_subevent_hid_report_get_report_len(packet);

    if (uni_hid_parser_xboxone_is_ble_hids(device) && report_len > 0)]==])
    set(new [==[    report_len = gattservice_subevent_hid_report_get_report_len(packet);

    /* Nano notifications are report-ID-prefixed by BTstack HIDS. Never feed
     * these to the Series parser's GET/rumble/connection-update state machine. */
    if (xbox_nano_is_ble(device->vendor_id, device->product_id)) {
        if (dc_ogx_nano_ble_decode(device, report_data, report_len))
            uni_hid_device_process_controller(device);
        return;
    }

    if (uni_hid_parser_xboxone_is_ble_hids(device) && report_len > 0)]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "BLE report dispatch")
    # The Series startup path sends Exit Suspend, periodic GET 0x01 requests,
    # and a zero-rumble write. Nano needs none of those to receive HOGP
    # notifications, and attempting them can interfere with its link.
    set(old [==[                    if (uni_hid_parser_xboxone_is_ble_hids(device))
                        uni_hid_parser_xboxone_ble_on_hid_connected(device);
                    else
                        resume_scanning_hint();]==])
    set(new [==[                    if (xbox_nano_is_ble(device->vendor_id, device->product_id)) {
                        logi("Xbox Nano BLE: HID ready; waiting for CCCD input notifications\n");
                    } else if (uni_hid_parser_xboxone_is_ble_hids(device))
                        uni_hid_parser_xboxone_ble_on_hid_connected(device);
                    else
                        resume_scanning_hint();]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Nano bypass Series startup commands")

    set(old [==[uint8_t uni_hid_parser_xboxone_ble_keepalive_status(uni_hid_device_t* d) {
    if (d == NULL || !uni_hid_parser_xboxone_is_ble_hids(d))]==])
    set(new [==[uint8_t uni_hid_parser_xboxone_ble_keepalive_status(uni_hid_device_t* d) {
    /* Nano has no standard rumble output report. Do not send zero-rumble writes. */
    if (d && d->vendor_id == 0x045e && d->product_id == 0x0b4f)
        return ERROR_CODE_UNSUPPORTED_FEATURE_OR_PARAMETER_VALUE;
    if (d == NULL || !uni_hid_parser_xboxone_is_ble_hids(d))]==])
    dc_ogx_nano_replace(parser "${old}" "${new}" "Nano no-rumble keepalive")
    set(old [==[                              uint8_t strong_magnitude) {
    if (d == NULL) {
        loge("Xbox: Invalid device\n");]==])
    set(new [==[                              uint8_t strong_magnitude) {
    if (d && d->vendor_id == 0x045e && d->product_id == 0x0b4f)
        return;
    if (d == NULL) {
        loge("Xbox: Invalid device\n");]==])
    dc_ogx_nano_replace(parser "${old}" "${new}" "Nano no-rumble guard")
    # Nano gets its own link behavior. The Series helper is still responsible
    # for the initial input poll teardown, but must not renegotiate Nano timing.
    set(old [==[    uni_hid_parser_xboxone_ble_teardown(d);
    gap_request_connection_parameter_update(d->conn.handle, 7, 9, 0, 600);]==])
    set(new [==[    uni_hid_parser_xboxone_ble_teardown(d);
    if (d->vendor_id == 0x045e && d->product_id == 0x0b4f) {
        logi("Xbox Nano BLE: first input; preserve negotiated connection parameters\n");
        return;
    }
    gap_request_connection_parameter_update(d->conn.handle, 7, 9, 0, 600);]==])
    dc_ogx_nano_replace(parser "${old}" "${new}" "Nano preserve negotiated link")
    # Phase 2: discovery is a setup operation, not a live-link maintenance
    # operation. Guard only the verified Nano identity, not other Xbox pads.
    set(old [==[static void start_hogp_gatt_now(uni_hid_device_t* device) {]==])
    set(new [==[static bool dc_ogx_nano_hids_started(const uni_hid_device_t* d) {
    return d && xbox_nano_is_ble(d->vendor_id, d->product_id) &&
           (uni_bt_conn_get_state(&d->conn) == UNI_BT_CONN_STATE_DEVICE_READY ||
            (d->hids_cid != 0 && d->hids_cid != 0xffff));
}

static void start_hogp_gatt_now(uni_hid_device_t* device) {
    if (dc_ogx_nano_hids_started(device))
        return;]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Phase 2 HOGP start guard")
    set(old [==[static void start_hogp_gatt(void* context) {
    uni_hid_device_t* device = (uni_hid_device_t*)context;]==])
    set(new [==[static void start_hogp_gatt(void* context) {
    uni_hid_device_t* device = (uni_hid_device_t*)context;
    if (dc_ogx_nano_hids_started(device) ||
        (device && xbox_nano_is_ble(device->vendor_id, device->product_id) &&
         s_hogp_pending_device == device))
        return;]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Phase 2 deferred HOGP guard")
    set(old [==[static void hogp_ready_timer_cb(btstack_timer_source_t* ts) {
    uni_hid_device_t* device = s_hogp_pending_device;
    ARG_UNUSED(ts);]==])
    set(new [==[static void hogp_ready_timer_cb(btstack_timer_source_t* ts) {
    uni_hid_device_t* device = s_hogp_pending_device;
    ARG_UNUSED(ts);
    if (dc_ogx_nano_hids_started(device)) {
        s_hogp_pending_device = NULL;
        return;
    }]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Phase 2 stale discovery timer guard")
    set(old [==[        if (s_dis_query_handle == con_handle) {
            logi("DIS already requested for handle %#x — skip duplicate\n", con_handle);]==])
    set(new [==[        uni_hid_device_t* nano_session = uni_hid_device_get_instance_for_connection_handle(con_handle);
        if (dc_ogx_nano_hids_started(nano_session) ||
            (nano_session && xbox_nano_is_ble(nano_session->vendor_id, nano_session->product_id) &&
             s_hogp_pending_device == nano_session)) {
            logi("Xbox Nano BLE: duplicate security completion; preserve HOGP session\n");
            return;
        }
        if (s_dis_query_handle == con_handle) {
            logi("DIS already requested for handle %#x — skip duplicate\n", con_handle);]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Phase 2 duplicate DIS guard")
    set(old [==[                    uni_hid_device_guess_controller_type_from_pid_vid(device);

                    {
                        const uint8_t* dd = hids_host_descriptor_storage_get_descriptor_data(hids_cid, 0);]==])
    set(new [==[                    if (xbox_nano_is_ble(device->vendor_id, device->product_id) &&
                        uni_bt_conn_get_state(&device->conn) == UNI_BT_CONN_STATE_DEVICE_READY) {
                        logi("Xbox Nano BLE: duplicate HIDS ready; preserve active input\n");
                        break;
                    }
                    uni_hid_device_guess_controller_type_from_pid_vid(device);

                    {
                        const uint8_t* dd = hids_host_descriptor_storage_get_descriptor_data(hids_cid, 0);]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Phase 2 duplicate ready guard")
    # A late timeout notification from the security manager must not tear down
    # an already READY encrypted session. Genuine encryption loss, key errors,
    # explicit disconnects and HCI link loss still use their original paths.
    set(old [==[                case ERROR_CODE_CONNECTION_TIMEOUT:
                    logi("Re-encryption failed, timeout\n");
                    hog_disconnect(con_handle);]==])
    set(new [==[                case ERROR_CODE_CONNECTION_TIMEOUT: {
                    uni_hid_device_t* active = uni_hid_device_get_instance_for_connection_handle(con_handle);
                    if (active && xbox_nano_is_ble(active->vendor_id, active->product_id) &&
                        uni_bt_conn_get_state(&active->conn) == UNI_BT_CONN_STATE_DEVICE_READY &&
                        gap_get_connection_type(con_handle) == GAP_CONNECTION_LE &&
                        gap_encryption_key_size(con_handle) != 0) {
                        printf("[Nano BLE] late re-encryption timeout on active encrypted link\n");
                        break;
                    }
                    logi("Re-encryption failed, timeout\n");
                    hog_disconnect(con_handle);
                    }]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Phase 2 late re-encryption timeout guard")
    # Record real link parameters and host teardown requests without altering
    # any negotiated parameter or scheduling periodic traffic.
    set(old [==[        case HCI_SUBEVENT_LE_ADVERTISING_REPORT:
            // Safely ignore it, we handle the GAP advertising report instead]==])
    set(new [==[        case HCI_SUBEVENT_LE_CONNECTION_UPDATE_COMPLETE: {
            if (size < 12) break;
            const hci_con_handle_t h = hci_subevent_le_connection_update_complete_get_connection_handle(packet);
            uni_hid_device_t* d = uni_hid_device_get_instance_for_connection_handle(h);
            if (d && xbox_nano_is_ble(d->vendor_id, d->product_id)) {
                printf("[Nano BLE] link update handle=%#x status=%#x interval=%u latency=%u supervision=%u (10ms units)\n",
                     (unsigned)h, (unsigned)hci_subevent_le_connection_update_complete_get_status(packet),
                     (unsigned)hci_subevent_le_connection_update_complete_get_conn_interval(packet),
                     (unsigned)hci_subevent_le_connection_update_complete_get_conn_latency(packet),
                     (unsigned)hci_subevent_le_connection_update_complete_get_supervision_timeout(packet));
            }
            break;
        }
        case HCI_SUBEVENT_LE_ADVERTISING_REPORT:
            // Safely ignore it, we handle the GAP advertising report instead]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Phase 2 link update trace")
    set(old [==[    device = uni_hid_device_get_instance_for_connection_handle(con_handle);
    if (device) {
        if (device->hids_cid != 0 && device->hids_cid != 0xffff) {]==])
    set(new [==[    device = uni_hid_device_get_instance_for_connection_handle(con_handle);
    if (device) {
        if (xbox_nano_is_ble(device->vendor_id, device->product_id))
            printf("[Nano BLE] HOGP teardown handle=%#x state=%u hids=%u\n",
                 (unsigned)con_handle, (unsigned)uni_bt_conn_get_state(&device->conn), (unsigned)device->hids_cid);
        if (device->hids_cid != 0 && device->hids_cid != 0xffff) {]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Phase 2 teardown trace")

    # A DIS result can arrive after HOGP already started. Do not re-enter
    # discovery or run the inherited bonded-session teardown in that case.
    set(old [==[                    /* Keep BR/LE quiet during GATT. */
                    hog_stop_radio_contention();
                    uni_hid_device_kick_connection_timeout(device);]==])
    set(new [==[                    if (dc_ogx_nano_hids_started(device)) {
                        logi("Xbox Nano BLE: late DIS result; preserve HOGP session\n");
                        break;
                    }
                    /* Keep BR/LE quiet during GATT. */
                    hog_stop_radio_contention();
                    uni_hid_device_kick_connection_timeout(device);]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Phase 2 late DIS completion guard")

    set(bt_file "${base}/bt/uni_bt.c")
    file(READ "${bt_file}" bt)
    set(old [==[        // Get type before it gets destroyed.
        type = gap_get_connection_type(d->conn.handle);]==])
    set(new [==[        // Get type before it gets destroyed.
        type = gap_get_connection_type(d->conn.handle);
        if (d->vendor_id == 0x045e && d->product_id == 0x0b4f)
            printf("[Nano BLE] HCI disconnect handle=%#x reason=%#x status=%u state=%u\n",
                   (unsigned)handle, (unsigned)reason, (unsigned)status,
                   (unsigned)uni_bt_conn_get_state(&d->conn));]==])
    dc_ogx_nano_replace(bt "${old}" "${new}" "Phase 2 HCI reason trace")

    # The project's security gate deliberately bonds Xbox LE, but the pinned
    # device cleanup assumes all Microsoft pads use unbonded Just Works.
    # Keep only Nano's keys. Existing stale-key handling remains responsible
    # for deleting invalid bonds; other controller behavior is unchanged.
    set(device_file "${base}/uni_hid_device.c")
    file(READ "${device_file}" hid_device)
    set(old [==[            /* Xbox uses Just Works (no bond); drop host keys so we never re-encrypt. */
            if (d->vendor_id == 0x045e) {]==])
    set(new [==[            /* Nano uses the project's bonded SMP path. Retain valid keys
             * for normal reconnect; explicit key clearing and mismatch recovery
             * still delete stale keys. Other Xbox behavior is unchanged. */
            if (d->vendor_id == 0x045e && d->product_id != 0x0b4f) {]==])
    dc_ogx_nano_replace(hid_device "${old}" "${new}" "Phase 2 Nano bond retention")

    # Validate all edits before writing any file. Keep timestamp unchanged if
    # no edit was necessary to avoid needless recompilation on configure.
    dc_ogx_nano_write_if_changed("${list_file}" "${ids}")
    dc_ogx_nano_write_if_changed("${le_file}" "${le}")
    dc_ogx_nano_write_if_changed("${parser_file}" "${parser}")
    dc_ogx_nano_write_if_changed("${device_file}" "${hid_device}")
    dc_ogx_nano_write_if_changed("${bt_file}" "${bt}")
    message(STATUS "dc-ogx-w: Xbox Nano BLE decoder and Phase 2 session guards verified")
endfunction()
