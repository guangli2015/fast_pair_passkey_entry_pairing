/*
 * Copyright (c) 2022 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#ifndef BATTERY_MODULE_H_
#define BATTERY_MODULE_H_

#include <stddef.h>

#include <bluetooth/services/fast_pair/fast_pair.h>

/**
 * @defgroup fast_pair_sample_battery_module Fast Pair sample battery module
 * @brief Fast Pair sample battery module
 *
 * @{
 */

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize battery module.
 *
 * @return 0 if the operation was successful. Otherwise, a (negative) error code is returned.
 */
int battery_module_init(void);

/** Set or update a battery component.
 *
 * @param battery_comp Battery component.
 * @param battery Battery value and charging state.
 *
 * @return 0 if the operation was successful. Otherwise, a (negative) error code is returned.
 */
int battery_module_set(enum bt_fast_pair_battery_comp battery_comp,
		       struct bt_fast_pair_battery battery);

/** Get the current battery component values.
 *
 * @param batteries Destination array.
 * @param battery_count Number of elements available in @p batteries.
 *
 * @return Number of battery values copied, or a negative error code.
 */
int battery_module_get(struct bt_fast_pair_battery *batteries, size_t battery_count);

#ifdef __cplusplus
}
#endif

/**
 * @}
 */

#endif /* BATTERY_MODULE_H_ */
