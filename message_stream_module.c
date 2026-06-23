/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include <errno.h>
#include <string.h>

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/l2cap.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net_buf.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#include <bluetooth/services/fast_pair/fast_pair.h>

#include "battery_module.h"
#include "message_stream_module.h"

LOG_MODULE_DECLARE(fp_sample, LOG_LEVEL_INF);

#define FP_MESSAGE_STREAM_GROUP_DEVICE_INFO		0x03
#define FP_MESSAGE_STREAM_CODE_MODEL_ID			0x01
#define FP_MESSAGE_STREAM_CODE_BLE_ADDRESS_UPDATED	0x02
#define FP_MESSAGE_STREAM_CODE_BATTERY_UPDATED		0x03

#define FP_MESSAGE_STREAM_MODEL_ID_LEN			3
#define FP_MESSAGE_STREAM_BLE_ADDR_LEN			6
#define FP_MESSAGE_STREAM_HEADER_LEN			4
#define FP_MESSAGE_STREAM_BATTERY_MAX_LEN		BT_FAST_PAIR_BATTERY_COMP_COUNT
#define FP_MESSAGE_STREAM_PAYLOAD_MAX_LEN		FP_MESSAGE_STREAM_BLE_ADDR_LEN
#define FP_MESSAGE_STREAM_SDU_MAX_LEN \
	(FP_MESSAGE_STREAM_HEADER_LEN + FP_MESSAGE_STREAM_PAYLOAD_MAX_LEN)

/* This internal Fast Pair helper is used by the existing GATT Model ID characteristic. */
int fp_reg_data_get_model_id(uint8_t *buf, size_t size);

NET_BUF_POOL_DEFINE(message_stream_tx_pool, 3,
		    BT_L2CAP_SDU_BUF_SIZE(FP_MESSAGE_STREAM_SDU_MAX_LEN),
		    CONFIG_BT_CONN_TX_USER_DATA_SIZE, NULL);

static struct bt_l2cap_le_chan message_stream_chan;
static struct bt_l2cap_server message_stream_server;
static struct k_work message_stream_connected_work;
static bool message_stream_connected;
static bool message_stream_channel_active;

static uint8_t battery_encode(struct bt_fast_pair_battery battery)
{
	uint8_t level = battery.level;

	if ((level > 100) && (level != BT_FAST_PAIR_BATTERY_LEVEL_UNKNOWN)) {
		level = BT_FAST_PAIR_BATTERY_LEVEL_UNKNOWN;
	}

	return (battery.charging ? BIT(7) : 0) | (level & BIT_MASK(7));
}

static int message_stream_send(uint8_t msg_code, const uint8_t *payload, uint16_t payload_len)
{
	struct net_buf *buf;
	int err;

	if (!message_stream_connected || !message_stream_chan.chan.conn) {
		return 0;
	}

	if (payload_len > FP_MESSAGE_STREAM_PAYLOAD_MAX_LEN) {
		return -EMSGSIZE;
	}

	buf = net_buf_alloc(&message_stream_tx_pool, K_NO_WAIT);
	if (!buf) {
		return -ENOMEM;
	}

	net_buf_reserve(buf, BT_L2CAP_SDU_CHAN_SEND_RESERVE);
	net_buf_add_u8(buf, FP_MESSAGE_STREAM_GROUP_DEVICE_INFO);
	net_buf_add_u8(buf, msg_code);
	net_buf_add_be16(buf, payload_len);

	if (payload_len) {
		net_buf_add_mem(buf, payload, payload_len);
	}

	err = bt_l2cap_chan_send(&message_stream_chan.chan, buf);
	if (err) {
		net_buf_unref(buf);
		LOG_WRN("Message Stream send failed: code=0x%02x err=%d", msg_code, err);
		return err;
	}

	LOG_DBG("Message Stream sent: code=0x%02x len=%u", msg_code, payload_len);

	return 0;
}

static int message_stream_model_id_send(void)
{
	uint8_t model_id[FP_MESSAGE_STREAM_MODEL_ID_LEN];
	int err;

	err = fp_reg_data_get_model_id(model_id, sizeof(model_id));
	if (err) {
		LOG_WRN("Unable to read Fast Pair Model ID for Message Stream: err=%d", err);
		return err;
	}

	return message_stream_send(FP_MESSAGE_STREAM_CODE_MODEL_ID, model_id, sizeof(model_id));
}

static int message_stream_ble_address_send(void)
{
	struct bt_conn_info conn_info;
	uint8_t addr[FP_MESSAGE_STREAM_BLE_ADDR_LEN];
	int err;

	err = bt_conn_get_info(message_stream_chan.chan.conn, &conn_info);
	if (err) {
		LOG_WRN("Unable to get connection info for Message Stream: err=%d", err);
		return err;
	}

	BUILD_ASSERT(sizeof(conn_info.le.local->a.val) == sizeof(addr));
	sys_memcpy_swap(addr, conn_info.le.local->a.val, sizeof(addr));

	return message_stream_send(FP_MESSAGE_STREAM_CODE_BLE_ADDRESS_UPDATED, addr, sizeof(addr));
}

int message_stream_module_battery_update_send(void)
{
	struct bt_fast_pair_battery batteries[BT_FAST_PAIR_BATTERY_COMP_COUNT];
	uint8_t payload[FP_MESSAGE_STREAM_BATTERY_MAX_LEN];
	int battery_count;

	if (!message_stream_connected) {
		return 0;
	}

	battery_count = battery_module_get(batteries, ARRAY_SIZE(batteries));
	if (battery_count < 0) {
		return battery_count;
	}

	for (size_t i = 0; i < (size_t)battery_count; i++) {
		payload[i] = battery_encode(batteries[i]);
	}

	return message_stream_send(FP_MESSAGE_STREAM_CODE_BATTERY_UPDATED,
				   payload, (uint16_t)battery_count);
}

static void message_stream_connected_work_fn(struct k_work *work)
{
	int err;

	err = message_stream_model_id_send();
	if (err) {
		LOG_WRN("Message Stream Model ID send failed: err=%d", err);
	}

	err = message_stream_ble_address_send();
	if (err) {
		LOG_WRN("Message Stream BLE address send failed: err=%d", err);
	}

	err = message_stream_module_battery_update_send();
	if (err) {
		LOG_WRN("Message Stream battery update send failed: err=%d", err);
	}
}

static void l2cap_connected(struct bt_l2cap_chan *chan)
{
	__ASSERT_NO_MSG(chan == &message_stream_chan.chan);

	message_stream_connected = true;
	LOG_INF("Fast Pair Message Stream L2CAP connected");

	(void)k_work_submit(&message_stream_connected_work);
}

static void l2cap_disconnected(struct bt_l2cap_chan *chan)
{
	__ASSERT_NO_MSG(chan == &message_stream_chan.chan);

	message_stream_connected = false;
	message_stream_channel_active = false;
	LOG_INF("Fast Pair Message Stream L2CAP disconnected");
}

static int l2cap_recv(struct bt_l2cap_chan *chan, struct net_buf *buf)
{
	LOG_HEXDUMP_DBG(buf->data, buf->len, "Fast Pair Message Stream received");

	return 0;
}

static void l2cap_sent(struct bt_l2cap_chan *chan)
{
	LOG_DBG("Fast Pair Message Stream SDU sent");
}

static const struct bt_l2cap_chan_ops l2cap_chan_ops = {
	.connected = l2cap_connected,
	.disconnected = l2cap_disconnected,
	.recv = l2cap_recv,
	.sent = l2cap_sent,
};

static int l2cap_accept(struct bt_conn *conn, struct bt_l2cap_server *server,
			struct bt_l2cap_chan **chan)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(server);

	if (message_stream_connected || message_stream_channel_active) {
		LOG_WRN("Rejecting extra Fast Pair Message Stream L2CAP channel");
		return -ENOMEM;
	}

	memset(&message_stream_chan, 0, sizeof(message_stream_chan));
	message_stream_chan.chan.ops = &l2cap_chan_ops;
	message_stream_channel_active = true;
	*chan = &message_stream_chan.chan;

	LOG_INF("Accepting Fast Pair Message Stream L2CAP channel");

	return 0;
}

int message_stream_module_init(void)
{
	int err;

	k_work_init(&message_stream_connected_work, message_stream_connected_work_fn);

	message_stream_server.accept = l2cap_accept;
	message_stream_server.sec_level = BT_SECURITY_L2;
	message_stream_server.psm = 0;

	err = bt_l2cap_server_register(&message_stream_server);
	if (err) {
		LOG_ERR("Unable to register Fast Pair Message Stream L2CAP server: err=%d", err);
		return err;
	}

	err = bt_fast_pair_message_stream_psm_set(message_stream_server.psm);
	if (err) {
		LOG_ERR("Unable to expose Fast Pair Message Stream PSM 0x%04x: err=%d",
			message_stream_server.psm, err);
		return err;
	}

	LOG_INF("Fast Pair Message Stream L2CAP server registered: psm=0x%04x",
		message_stream_server.psm);

	return 0;
}
