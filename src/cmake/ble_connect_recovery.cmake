# Recover from BLE connection attempts that never complete.
#
# Bluepad32 calls gap_connect() for an advertising controller and deletes its
# device slot after 20 seconds, but it never calls gap_connect_cancel(). BTstack
# then keeps le_connecting_request set, so every later gap_connect() returns
# COMMAND_DISALLOWED (a status that Bluepad32 ignores) and no BLE controller can
# pair until reboot. If the first controller comes back, it connects to a slot
# that no longer exists and stays linked without input.
#
# Apply after xbox_nano_support.cmake, on the build-owned overlay only.
function(dc_ogx_prepare_ble_connect_recovery bluepad_dir)
    set(base "${bluepad_dir}/src/components/bluepad32")
    set(le_file "${base}/bt/uni_bt_le.c")
    set(le_header "${base}/include/bt/uni_bt_le.h")
    set(device_file "${base}/uni_hid_device.c")
    file(READ "${le_file}" le)
    file(READ "${le_header}" header)
    file(READ "${device_file}" device)

    set(old [==[void uni_bt_le_disconnect(uni_hid_device_t* d);]==])
    set(new [==[void uni_bt_le_disconnect(uni_hid_device_t* d);
// Cancels this device's outgoing connection if it has not completed yet.
void uni_bt_le_cancel_pending_connect(uni_hid_device_t* d);]==])
    dc_ogx_nano_replace(header "${old}" "${new}" "BLE cancel declaration")

    set(old [==[static void hog_connect(bd_addr_t addr, bd_addr_type_t addr_type) {
    // Stop scan/inquiry, otherwise HOGP GATT can stall on Pico W / ESP32.
    hog_stop_radio_contention();

    gap_connect(addr, addr_type);
}]==])
    set(new [==[static uint8_t hog_connect(bd_addr_t addr, bd_addr_type_t addr_type) {
    // Stop scan/inquiry, otherwise HOGP GATT can stall on Pico W / ESP32.
    hog_stop_radio_contention();

    return gap_connect(addr, addr_type);
}]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "BLE connect status")

    set(old [==[    hog_connect(addr, addr_type);
}]==])
    set(new [==[    uint8_t connect_status = hog_connect(addr, addr_type);
    if (connect_status != ERROR_CODE_SUCCESS) {
        // Another attempt is still being cancelled. Free the slot and keep
        // scanning; the next advertisement retries.
        logi("BLE connect refused, status=%#x\n", connect_status);
        uni_hid_device_delete(d);
        resume_scanning_hint();
    }
}]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "BLE connect refusal")

    set(old [==[        case HCI_SUBEVENT_LE_CONNECTION_COMPLETE:
            hci_subevent_le_connection_complete_get_peer_address(packet, event_addr);
            device = uni_hid_device_get_instance_for_address(event_addr);
            if (!device) {
                loge("uni_bt_le_on_connection_complete: Device not found for addr: %s\n", bd_addr_to_str(event_addr));
                break;
            }]==])
    set(new [==[        case HCI_SUBEVENT_LE_CONNECTION_COMPLETE:
            hci_subevent_le_connection_complete_get_peer_address(packet, event_addr);
            device = uni_hid_device_get_instance_for_address(event_addr);
            if (hci_subevent_le_connection_complete_get_status(packet) != ERROR_CODE_SUCCESS) {
                uint8_t failure = hci_subevent_le_connection_complete_get_status(packet);
                logi("BLE connection attempt ended, status=%#x\n", failure);
                // UNKNOWN_CONNECTION_IDENTIFIER confirms our own cancel, whose
                // caller already owns the cleanup. The handle is not valid.
                if (device && failure != ERROR_CODE_UNKNOWN_CONNECTION_IDENTIFIER) {
                    uni_hid_device_disconnect(device);
                    uni_hid_device_delete(device);
                }
                break;
            }
            if (!device) {
                loge("uni_bt_le_on_connection_complete: Device not found for addr: %s\n", bd_addr_to_str(event_addr));
                // The slot timed out while the link was being established. Drop
                // the orphan so the controller can advertise again. Incoming
                // links belong to the configuration service, not to Bluepad32.
                if (hci_subevent_le_connection_complete_get_role(packet) == HCI_ROLE_MASTER)
                    gap_disconnect(hci_subevent_le_connection_complete_get_connection_handle(packet));
                break;
            }]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "BLE connection result")

    set(old [==[void uni_bt_le_disconnect(uni_hid_device_t* d) {]==])
    set(new [==[void uni_bt_le_cancel_pending_connect(uni_hid_device_t* d) {
    static const bd_addr_type_t types[] = {BD_ADDR_TYPE_LE_PUBLIC, BD_ADDR_TYPE_LE_RANDOM};
    if (d->conn.handle != UNI_BT_CONN_HANDLE_INVALID)
        return;
    for (unsigned i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
        // Match the address: a different controller may own the attempt.
        hci_connection_t* pending = hci_connection_for_bd_addr_and_type(d->conn.btaddr, types[i]);
        if (pending && (pending->state == SEND_CREATE_CONNECTION || pending->state == SENT_CREATE_CONNECTION)) {
            logi("BLE: cancelling unfinished connection to %s\n", bd_addr_to_str(d->conn.btaddr));
            gap_connect_cancel();
            break;
        }
    }
    resume_scanning_hint();
}

void uni_bt_le_disconnect(uni_hid_device_t* d) {]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "BLE cancel implementation")

    # With the security gate, HOGP never starts after a failed pairing. Without a
    # disconnect the link idles, with scanning off, until the 20-second timeout.
    set(old [==[                    /* Some pads reject SC+Bonding; retry Just Works once. */]==])
    set(new [==[                    if (dc_ogx_ms_xbox_security_gate(device)) {
                        logi("Xbox BLE: pairing rejected; disconnecting to retry\n");
                        hog_disconnect(con_handle);
                        break;
                    }
                    /* Some pads reject SC+Bonding; retry Just Works once. */]==])
    dc_ogx_nano_replace(le "${old}" "${new}" "Xbox pairing rejection")

    set(old [==[        /* Link may already be gone; free HIDS so reconnect matches first connect. */
        if (IS_ENABLED(UNI_ENABLE_BLE) && was_ble) {]==])
    set(new [==[        /* Link may already be gone; free HIDS so reconnect matches first connect. */
        if (IS_ENABLED(UNI_ENABLE_BLE) && was_ble) {
            uni_bt_le_cancel_pending_connect(d);]==])
    dc_ogx_nano_replace(device "${old}" "${new}" "BLE cancel on teardown")

    # Leave the enclosing condition intact: xbox_nano_support.cmake matches it
    # to detect that its own edit is present when CMake runs again.
    set(old [==[                gap_delete_bonding(BD_ADDR_TYPE_LE_PUBLIC, d->conn.btaddr);
                gap_delete_bonding(BD_ADDR_TYPE_LE_RANDOM, d->conn.btaddr);]==])
    set(new [==[#if !DC_OGX_XBOX_BLE_RETAIN_BOND
                gap_delete_bonding(BD_ADDR_TYPE_LE_PUBLIC, d->conn.btaddr);
                gap_delete_bonding(BD_ADDR_TYPE_LE_RANDOM, d->conn.btaddr);
#endif]==])
    dc_ogx_nano_replace(device "${old}" "${new}" "Xbox bond retention")

    dc_ogx_nano_write_if_changed("${le_file}" "${le}")
    dc_ogx_nano_write_if_changed("${le_header}" "${header}")
    dc_ogx_nano_write_if_changed("${device_file}" "${device}")
    message(STATUS "dc-ogx-w: BLE connection recovery verified")
endfunction()
