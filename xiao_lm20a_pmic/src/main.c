/*
 * Copyright (c) 2023 Nordic Semiconductor ASA
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 *
 * Adapted for the Seeed Studio XIAO nRF54LM20A battery monitor example.
 */

/*
 * Battery monitor example for the Seeed Studio XIAO nRF54LM20A.
 *
 * The XIAO nRF54LM20A uses an nPM1300 PMIC. This example reads battery and
 * charger information from the nPM1300 charger device.
 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <stdio.h>
#include "battery_monitor.h"

#define NPM13XX_DEVICE(dev) DEVICE_DT_GET(DT_NODELABEL(npm1300_ek_ ## dev))

static const struct device *charger = NPM13XX_DEVICE(charger);

int main(void)
{
	int ret;
	struct battery_monitor_sample sample;

	printf("XIAO nRF54LM20A battery monitor started\n");

	ret = battery_monitor_init(charger);
	if (ret < 0) {
		printf("Battery monitor init failed: %d", ret);
		return 0;
	}

	while (1) {
		ret = battery_monitor_read(charger, &sample);
		if (ret < 0) {
			printf("Battery monitor read failed: %d", ret);
		} else {
			battery_monitor_print(&sample);
		}

		k_sleep(K_SECONDS(1));
	}

	return 0;
}