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
#include <zephyr/net/openthread.h>

#include <openthread/thread.h>
#include <openthread/coap.h>
#include <openthread/message.h>

#include <string.h>
#include "battery_monitor.h"

#define NPM13XX_DEVICE(dev) DEVICE_DT_GET(DT_NODELABEL(npm1300_ek_ ## dev))

static const struct device *charger = NPM13XX_DEVICE(charger);

static bool coap_request_pending;

#define COAP_URI_PATH "battery"
#define COAP_PAYLOAD_SIZE 192

static void coap_send_response_cb(void *context,
				  otMessage *message,
				  const otMessageInfo *message_info,
				  otError result)
{
	coap_request_pending = false;

	if (result == OT_ERROR_NONE) {
		printf("CoAP delivery confirmed\n");
	} else {
		printf("CoAP delivery not confirmed: %d\n", result);
	}
}

static void coap_client_init(void)
{
	otInstance *instance = openthread_get_default_instance();
	otError error;

	error = otCoapStart(instance, OT_DEFAULT_COAP_PORT);

	if (error == OT_ERROR_NONE) {
		printf("OpenThread CoAP client started\n");
	} else if (error == OT_ERROR_ALREADY) {
		printf("OpenThread CoAP client already started\n");
	} else {
		printf("otCoapStart error: %d\n", error);
	}
}

static bool thread_is_ready(void)
{
	otInstance *instance = openthread_get_default_instance();
	otDeviceRole role = otThreadGetDeviceRole(instance);

	return role == OT_DEVICE_ROLE_CHILD ||
	       role == OT_DEVICE_ROLE_ROUTER ||
	       role == OT_DEVICE_ROLE_LEADER;
}

static void coap_send_battery_request(const struct battery_monitor_sample *sample)
{
	if (!thread_is_ready()) {
		printf("Thread not ready, skip CoAP send\n");
		return;
	}

	if (coap_request_pending) {
		printf("Previous CoAP request still pending, skip\n");
		return;
	}

	otInstance *instance = openthread_get_default_instance();
	const otMeshLocalPrefix *ml_prefix = otThreadGetMeshLocalPrefix(instance);

	otMessage *message;
	otMessageInfo message_info;
	otError error = OT_ERROR_NONE;

	uint8_t server_interface_id[8] = {
		0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x01
	};

	char payload[COAP_PAYLOAD_SIZE];

	if (sample == NULL) {
		return;
	}

	snprintf(payload, sizeof(payload),
		 "{\"node\":\"xiao-lm20a\","
		 "\"v\":%.3f,"
		 "\"i\":%.3f,"
		 "\"t\":%.2f,"
		 "\"soc\":%d,"
		 "\"vbus\":%s,"
		 "\"status\":\"%s\"}",
		 (double)sample->voltage_v,
		 (double)sample->current_ma,
		 (double)sample->temperature_c,
		 sample->soc_est,
		 sample->vbus_connected ? "true" : "false",
		 sample->charge_status);

	message = otCoapNewMessage(instance, NULL);
	if (message == NULL) {
		printf("Failed to allocate CoAP message\n");
		return;
	}

	do {
		otCoapMessageInit(message,
				  OT_COAP_TYPE_CONFIRMABLE,
				  OT_COAP_CODE_PUT);

		error = otCoapMessageAppendUriPathOptions(message, COAP_URI_PATH);
		if (error != OT_ERROR_NONE) {
			break;
		}

		error = otCoapMessageAppendContentFormatOption(
			message,
			OT_COAP_OPTION_CONTENT_FORMAT_JSON);
		if (error != OT_ERROR_NONE) {
			break;
		}

		error = otCoapMessageSetPayloadMarker(message);
		if (error != OT_ERROR_NONE) {
			break;
		}

		error = otMessageAppend(message, payload, strlen(payload));
		if (error != OT_ERROR_NONE) {
			break;
		}

		memset(&message_info, 0, sizeof(message_info));

		memcpy(&message_info.mPeerAddr.mFields.m8[0], ml_prefix, 8);
		memcpy(&message_info.mPeerAddr.mFields.m8[8], server_interface_id, 8);

		message_info.mPeerPort = OT_DEFAULT_COAP_PORT;

		error = otCoapSendRequest(instance,
					  message,
					  &message_info,
					  coap_send_response_cb,
					  NULL);

	} while (false);

	if (error != OT_ERROR_NONE) {
		printf("Failed to send CoAP request: %d\n", error);
		otMessageFree(message);
	} else {
		coap_request_pending = true;
		printf("CoAP battery sent: %s\n", payload);
	}
}



int main(void)
{
	int ret;
	struct battery_monitor_sample sample;
	
	printf("XIAO nRF54LM20A battery Thread CoAP node started\n");

	k_sleep(K_SECONDS(2));

	coap_client_init();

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
			coap_send_battery_request(&sample);
		}

		k_sleep(K_SECONDS(10));
	}

	return 0;
}