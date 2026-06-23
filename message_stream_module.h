/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#ifndef MESSAGE_STREAM_MODULE_H_
#define MESSAGE_STREAM_MODULE_H_

/**
 * @defgroup fast_pair_sample_message_stream_module Fast Pair sample Message Stream module
 * @brief Fast Pair sample Message Stream over BLE L2CAP module
 *
 * @{
 */

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize the Fast Pair Message Stream over BLE L2CAP module.
 *
 * Registers the LE Credit Based L2CAP server and exposes its PSM through the
 * Fast Pair Message Stream PSM GATT characteristic.
 *
 * @return 0 if the operation was successful. Otherwise, a (negative) error code is returned.
 */
int message_stream_module_init(void);

/** Send the current battery values over the Fast Pair Message Stream.
 *
 * The function is a no-op if the Seeker has not opened the L2CAP Message Stream yet.
 *
 * @return 0 if the update was sent or skipped because the channel is not connected.
 * Otherwise, a (negative) error code is returned.
 */
int message_stream_module_battery_update_send(void);

#ifdef __cplusplus
}
#endif

/**
 * @}
 */

#endif /* MESSAGE_STREAM_MODULE_H_ */
