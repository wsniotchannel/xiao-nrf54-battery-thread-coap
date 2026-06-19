/*
 * Copyright (c) 2023 Nordic Semiconductor ASA
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 *
 * Adapted from Nordic's nPM1300 fuel gauge / charger sample for use with
 * the Seeed Studio XIAO nRF54LM20A.
 *
 * Battery monitor for the XIAO nRF54LM20A.
 *
 * Reads raw battery and charger information from the nPM1300 PMIC using
 * Zephyr's sensor API.
 *
 * Reported values:
 * - battery voltage
 * - average current
 * - temperature
 * - VBUS status
 * - charger status
 * - rough voltage-based SOC estimate
 *
 * This is not a real fuel-gauge implementation. The SOC value is only a
 * voltage-based estimate. For a real percentage state of charge, Nordic's
 * nrf_fuel_gauge library or another proper fuel-gauge algorithm would be needed.
 */

#include "battery_monitor.h"

#include <stdint.h>
#include <stdbool.h>
#include <errno.h>
#include <stdio.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/sensor/npm13xx_charger.h>



/* nPM13xx CHARGER.BCHGCHARGESTATUS register bitmasks */
#define NPM13XX_CHG_STATUS_COMPLETE_MASK BIT(1)
#define NPM13XX_CHG_STATUS_TRICKLE_MASK  BIT(2)
#define NPM13XX_CHG_STATUS_CC_MASK       BIT(3)
#define NPM13XX_CHG_STATUS_CV_MASK       BIT(4)

static int estimate_soc_from_voltage(float voltage)
{
	if (voltage >= 4.20f) {
		return 100;
	} else if (voltage >= 4.10f) {
		return 90;
	} else if (voltage >= 4.00f) {
		return 80;
	} else if (voltage >= 3.90f) {
		return 65;
	} else if (voltage >= 3.80f) {
		return 50;
	} else if (voltage >= 3.70f) {
		return 30;
	} else if (voltage >= 3.60f) {
		return 15;
	} else if (voltage >= 3.50f) {
		return 5;
	}

	return 0;
}

static const char *charge_status_str(int32_t chg_status)
{
	if (chg_status & NPM13XX_CHG_STATUS_COMPLETE_MASK) {
		return "Complete";
	} else if (chg_status & NPM13XX_CHG_STATUS_TRICKLE_MASK) {
		return "Trickle";
	} else if (chg_status & NPM13XX_CHG_STATUS_CC_MASK) {
		return "CC";
	} else if (chg_status & NPM13XX_CHG_STATUS_CV_MASK) {
		return "CV";
	}

	return "Idle";
}

static const char *charge_state_label(int32_t chg_status)
{
	if (chg_status & NPM13XX_CHG_STATUS_COMPLETE_MASK) {
		return "[FULL]";
	} else if (chg_status & (NPM13XX_CHG_STATUS_TRICKLE_MASK |
				 NPM13XX_CHG_STATUS_CC_MASK |
				 NPM13XX_CHG_STATUS_CV_MASK)) {
		return "[Charging]";
	}

	return "[Not charging]";
}

static int read_sensors(const struct device *charger,
			float *voltage,
			float *current,
			float *temp,
			int32_t *chg_status,
			bool *vbus_connected)
{
	struct sensor_value value;
	int ret;

	ret = sensor_sample_fetch(charger);
	if (ret < 0) {
		return ret;
	}

	ret = sensor_channel_get(charger, SENSOR_CHAN_GAUGE_VOLTAGE, &value);
	if (ret < 0) {
		return ret;
	}
	*voltage = sensor_value_to_float(&value);

	ret = sensor_channel_get(charger, SENSOR_CHAN_GAUGE_TEMP, &value);
	if (ret < 0) {
		return ret;
	}
	*temp = sensor_value_to_float(&value);

	ret = sensor_channel_get(charger, SENSOR_CHAN_GAUGE_AVG_CURRENT, &value);
	if (ret < 0) {
		return ret;
	}
	*current = sensor_value_to_float(&value);

	ret = sensor_channel_get(charger, SENSOR_CHAN_NPM13XX_CHARGER_STATUS, &value);
	if (ret < 0) {
		return ret;
	}
	*chg_status = value.val1;

	ret = sensor_channel_get(charger, SENSOR_CHAN_NPM13XX_CHARGER_VBUS_STATUS, &value);
	if (ret < 0) {
		return ret;
	}
	*vbus_connected = value.val1 != 0;

	return 0;
}

int battery_monitor_init(const struct device *charger)
{
	if (!device_is_ready(charger)) {
		printf("Charger device is not ready");
		return -ENODEV;
	}

	return 0;
}

int battery_monitor_read(const struct device *charger,
			 struct battery_monitor_sample *sample)
{
	float voltage;
	float current;
	float temp;
	int32_t chg_status;
	bool vbus_connected;
	int ret;

	if (sample == NULL) {
		return -EINVAL;
	}

	ret = read_sensors(charger, &voltage, &current, &temp,
			   &chg_status, &vbus_connected);
	if (ret < 0) {
		printf("Could not read from charger device: %d", ret);
		return ret;
	}

	sample->voltage_v = voltage;
	sample->current_ma = current * 1000.0f;
	sample->temperature_c = temp;
	sample->soc_est = estimate_soc_from_voltage(voltage);
	sample->vbus_connected = vbus_connected;
	sample->charge_status = charge_status_str(chg_status);
	sample->charge_label = charge_state_label(chg_status);
	sample->valid_battery_voltage = voltage >= 2.0f;

	return 0;
}

void battery_monitor_print(const struct battery_monitor_sample *sample)
{
	if (sample == NULL) {
		return;
	}

	if (!sample->valid_battery_voltage) {
		printf("LM20A PMIC: No battery detected | V=%.3f V | I=%.3f mA | T=%.2f C | VBUS=%s | Status=%s %s\n",
		       (double)sample->voltage_v,
		       (double)sample->current_ma,
		       (double)sample->temperature_c,
		       sample->vbus_connected ? "connected" : "disconnected",
		       sample->charge_status,
		       sample->charge_label);
		return;
	}

	printf("LM20A PMIC: V=%.3f V | I=%.3f mA | T=%.2f C | SOC~%d%% | VBUS=%s | Status=%s %s\n",
	       (double)sample->voltage_v,
	       (double)sample->current_ma,
	       (double)sample->temperature_c,
	       sample->soc_est,
	       sample->vbus_connected ? "connected" : "disconnected",
	       sample->charge_status,
	       sample->charge_label);
}