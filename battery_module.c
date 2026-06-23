/*
 * Copyright (c) 2022 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include <errno.h>

#include <bluetooth/services/fast_pair/fast_pair.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(fp_sample, LOG_LEVEL_INF);

#include "battery_module.h"
#include "message_stream_module.h"

static struct bt_fast_pair_battery fp_batteries[BT_FAST_PAIR_BATTERY_COMP_COUNT] = {
	[BT_FAST_PAIR_BATTERY_COMP_LEFT_BUD]  = { .charging = true, .level = 67 },
	[BT_FAST_PAIR_BATTERY_COMP_RIGHT_BUD] = { .charging = false, .level = 100 },
	[BT_FAST_PAIR_BATTERY_COMP_BUD_CASE]  = { .charging = false, .level = 1 },
};

int battery_module_init(void)
{
	int err;

	for (size_t i = 0; i < BT_FAST_PAIR_BATTERY_COMP_COUNT; i++) {
		err = bt_fast_pair_battery_set(i, fp_batteries[i]);
		if (err) {
			LOG_ERR("Unable to set battery value (err %d, idx %zu)", err, i);
			return err;
		}
	}

	return 0;
}

int battery_module_set(enum bt_fast_pair_battery_comp battery_comp,
		       struct bt_fast_pair_battery battery)
{
	int err;

	if ((battery_comp < 0) || (battery_comp >= BT_FAST_PAIR_BATTERY_COMP_COUNT)) {
		return -EINVAL;
	}

	err = bt_fast_pair_battery_set(battery_comp, battery);
	if (err) {
		return err;
	}

	fp_batteries[battery_comp] = battery;

	return message_stream_module_battery_update_send();
}

int battery_module_get(struct bt_fast_pair_battery *batteries, size_t battery_count)
{
	if (!batteries || (battery_count < BT_FAST_PAIR_BATTERY_COMP_COUNT)) {
		return -EINVAL;
	}

	for (size_t i = 0; i < BT_FAST_PAIR_BATTERY_COMP_COUNT; i++) {
		batteries[i] = fp_batteries[i];
	}

	return BT_FAST_PAIR_BATTERY_COMP_COUNT;
}
