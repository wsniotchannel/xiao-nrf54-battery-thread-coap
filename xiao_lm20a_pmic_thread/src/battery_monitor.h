/*
 * Copyright (c) 2023 Nordic Semiconductor ASA
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 *
 * Adapted for the Seeed Studio XIAO nRF54LM20A battery monitor example.
 */

#ifndef BATTERY_MONITOR_H_
#define BATTERY_MONITOR_H_

#include <stdbool.h>
#include <zephyr/device.h>

struct battery_monitor_sample {
	float voltage_v;
	float current_ma;
	float temperature_c;
	int soc_est;
	bool vbus_connected;
	const char *charge_status;
	const char *charge_label;
	bool valid_battery_voltage;
};

int battery_monitor_init(const struct device *charger);
int battery_monitor_read(const struct device *charger,
			 struct battery_monitor_sample *sample);
void battery_monitor_print(const struct battery_monitor_sample *sample);

#endif /* BATTERY_MONITOR_H_ */