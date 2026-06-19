/*
 * Battery monitor example for the Seeed Studio XIAO nRF54L15.
 *
 * The XIAO nRF54L15 measures the LiPo battery voltage using ADC channel 7.
 * The ADC input sees approximately half of VBAT because of the onboard
 * voltage divider, so the measured voltage is multiplied by 2.
 *
 * SOC~ is only a rough voltage-based estimate, not a real fuel-gauge value.
 */
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/regulator.h>
#include <zephyr/drivers/adc.h>

#include <zephyr/net/openthread.h>

#include <openthread/thread.h>
#include <openthread/coap.h>
#include <openthread/message.h>
#include <string.h>



#if !DT_NODE_EXISTS(DT_PATH(zephyr_user)) || \
	!DT_NODE_HAS_PROP(DT_PATH(zephyr_user), io_channels)
#error "No suitable devicetree overlay specified"
#endif

#define DT_SPEC_AND_COMMA(node_id, prop, idx) \
	ADC_DT_SPEC_GET_BY_IDX(node_id, idx),

static const struct adc_dt_spec adc_channels[] = {
	DT_FOREACH_PROP_ELEM(DT_PATH(zephyr_user), io_channels,
			     DT_SPEC_AND_COMMA)
};

static const struct device *const vbat_reg =
	DEVICE_DT_GET(DT_NODELABEL(vbat_pwr));

#define ADC_CHANNEL_ID 7

struct battery_sample {
	int32_t adc_mv;
	int32_t battery_mv;
	int soc_est;
};

/*
 * Rough voltage-based SOC estimate for a single-cell LiPo.
 *
 * This is not a real fuel-gauge state of charge.
 * It is only a simple estimate based on the measured battery voltage.
 */
static int estimate_soc_from_voltage_mv(int32_t voltage_mv)
{
	if (voltage_mv >= 4200) {
		return 100;
	} else if (voltage_mv >= 4100) {
		return 90;
	} else if (voltage_mv >= 4000) {
		return 80;
	} else if (voltage_mv >= 3900) {
		return 65;
	} else if (voltage_mv >= 3800) {
		return 50;
	} else if (voltage_mv >= 3700) {
		return 30;
	} else if (voltage_mv >= 3600) {
		return 15;
	} else if (voltage_mv >= 3500) {
		return 5;
	}

	return 0;
}

static int battery_adc_init(void)
{
	int err;

	if (!device_is_ready(vbat_reg)) {
		printf("VBAT regulator not ready\n");
		return -ENODEV;
	}

	if (!adc_is_ready_dt(&adc_channels[ADC_CHANNEL_ID])) {
		printf("ADC controller device %s not ready\n",
		       adc_channels[ADC_CHANNEL_ID].dev->name);
		return -ENODEV;
	}

	err = adc_channel_setup_dt(&adc_channels[ADC_CHANNEL_ID]);
	if (err < 0) {
		printf("Could not setup ADC channel #%d (%d)\n",
		       ADC_CHANNEL_ID, err);
		return err;
	}

	return 0;
}

static int battery_adc_read(struct battery_sample *sample)
{
	int err;
	uint16_t buf;
	int32_t adc_mv;

	struct adc_sequence sequence = {
		.buffer = &buf,
		.buffer_size = sizeof(buf),
	};

	if (sample == NULL) {
		return -EINVAL;
	}

	err = regulator_enable(vbat_reg);
	if (err < 0) {
		return err;
	}

	k_sleep(K_MSEC(100));

	(void)adc_sequence_init_dt(&adc_channels[ADC_CHANNEL_ID], &sequence);

	err = adc_read_dt(&adc_channels[ADC_CHANNEL_ID], &sequence);
	if (err < 0) {
		regulator_disable(vbat_reg);
		return err;
	}

	if (adc_channels[ADC_CHANNEL_ID].channel_cfg.differential) {
		adc_mv = (int32_t)((int16_t)buf);
	} else {
		adc_mv = (int32_t)buf;
	}

	err = adc_raw_to_millivolts_dt(&adc_channels[ADC_CHANNEL_ID], &adc_mv);
	if (err < 0) {
		regulator_disable(vbat_reg);
		return err;
	}

	/*
	 * The board uses a voltage divider, so the ADC sees approximately
	 * half of the battery voltage.
	 */
	sample->adc_mv = adc_mv;
	sample->battery_mv = adc_mv * 2;
	sample->soc_est = estimate_soc_from_voltage_mv(sample->battery_mv);

	regulator_disable(vbat_reg);

	return 0;
}

static void battery_adc_print(const struct battery_sample *sample)
{
	printf("L15 ADC: ADC=%" PRId32 " mV | V=%.3f V | SOC~%d%%\n",
       sample->adc_mv,
       (double)sample->battery_mv / 1000.0,
       sample->soc_est);
}

#define COAP_URI_PATH "battery"
#define COAP_PAYLOAD_SIZE 96

static void coap_send_response_cb(void *context,
				  otMessage *message,
				  const otMessageInfo *message_info,
				  otError result)
{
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

static void coap_send_battery_request(int32_t battery_mv, int soc_est)
{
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

	snprintf(payload, sizeof(payload),
		 "{\"node\":\"xiao-l15\",\"mv\":%ld,\"soc\":%d}",
		 (long)battery_mv, soc_est);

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
		printf("CoAP battery sent: %s\n", payload);
	}
}


int main(void)
{
	int err;
	struct battery_sample sample;

	printf("XIAO nRF54L15 battery Thread CoAP node started\n");

	k_sleep(K_SECONDS(2));

	coap_client_init();
	

	printf("XIAO nRF54L15 battery ADC monitor started\n");




	err = battery_adc_init();
	if (err < 0) {
		printf("Battery ADC init failed: %d\n", err);
		return 0;
	}

	while (1) {
		err = battery_adc_read(&sample);
		if (err < 0) {
			printf("Battery ADC read failed: %d\n", err);
		} else {
			battery_adc_print(&sample);
			coap_send_battery_request(sample.battery_mv, sample.soc_est);
		}

		k_sleep(K_SECONDS(10));
	}

	return 0;
}