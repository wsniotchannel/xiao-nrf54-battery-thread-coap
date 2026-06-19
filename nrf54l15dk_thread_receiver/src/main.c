#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/net/openthread.h>

#include <openthread/thread.h>
#include <openthread/ip6.h>
#include <openthread/coap.h>

#include <string.h>

#define SLEEP_TIME_MS 1000
#define TEXTBUFFER_SIZE 128

static char rx_text[TEXTBUFFER_SIZE];

static void battery_request_cb(void *context,
			       otMessage *message,
			       const otMessageInfo *message_info);

static void battery_response_send(otMessage *request_message,
				  const otMessageInfo *message_info);

static otCoapResource battery_resource = {
	.mUriPath = "battery",
	.mHandler = battery_request_cb,
	.mContext = NULL,
	.mNext = NULL,
};

static void add_ipv6_address(void)
{
	otInstance *instance = openthread_get_default_instance();
	otNetifAddress address;
	const otMeshLocalPrefix *ml_prefix = otThreadGetMeshLocalPrefix(instance);

	uint8_t interface_id[8] = {
		0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x01
	};

	memset(&address, 0, sizeof(address));

	memcpy(&address.mAddress.mFields.m8[0], ml_prefix, 8);
	memcpy(&address.mAddress.mFields.m8[8], interface_id, 8);

	address.mPrefixLength = 64;
	address.mPreferred = true;
	address.mValid = true;

	otError error = otIp6AddUnicastAddress(instance, &address);

	if (error == OT_ERROR_NONE) {
		printk("Added CoAP server address: mesh-local-prefix::1\n");
	} else if (error == OT_ERROR_ALREADY) {
		printk("CoAP server address already exists\n");
	} else {
		printk("add_ipv6_address error: %d\n", error);
	}
}

static void battery_request_cb(void *context,
			       otMessage *message,
			       const otMessageInfo *message_info)
{
	otCoapCode code = otCoapMessageGetCode(message);
	otCoapType type = otCoapMessageGetType(message);

	if (type != OT_COAP_TYPE_CONFIRMABLE &&
	    type != OT_COAP_TYPE_NON_CONFIRMABLE) {
		return;
	}

	if (code != OT_COAP_CODE_PUT && code != OT_COAP_CODE_POST) {
		return;
	}

	uint16_t payload_len = otMessageGetLength(message) - otMessageGetOffset(message);

	if (payload_len >= TEXTBUFFER_SIZE) {
		payload_len = TEXTBUFFER_SIZE - 1;
	}

	otMessageRead(message, otMessageGetOffset(message), rx_text, payload_len);
	rx_text[payload_len] = '\0';

	printk("CoAP /battery received: %s\n", rx_text);

	if (type == OT_COAP_TYPE_CONFIRMABLE) {
		battery_response_send(message, message_info);
	}
}

static void battery_response_send(otMessage *request_message,
				  const otMessageInfo *message_info)
{
	otInstance *instance = openthread_get_default_instance();
	otMessage *response;
	otError error;

	response = otCoapNewMessage(instance, NULL);
	if (response == NULL) {
		printk("Failed to allocate CoAP response\n");
		return;
	}

	error = otCoapMessageInitResponse(response,
					  request_message,
					  OT_COAP_TYPE_ACKNOWLEDGMENT,
					  OT_COAP_CODE_CHANGED);
	if (error != OT_ERROR_NONE) {
		printk("otCoapMessageInitResponse error: %d\n", error);
		otMessageFree(response);
		return;
	}

	error = otCoapSendResponse(instance, response, message_info);
	if (error != OT_ERROR_NONE) {
		printk("otCoapSendResponse error: %d\n", error);
		otMessageFree(response);
	}
}

static void coap_init(void)
{
	otInstance *instance = openthread_get_default_instance();
	otError error;

	battery_resource.mContext = instance;

	error = otCoapStart(instance, OT_DEFAULT_COAP_PORT);
	if (error != OT_ERROR_NONE && error != OT_ERROR_ALREADY) {
		printk("otCoapStart error: %d\n", error);
		return;
	}

	otCoapAddResource(instance, &battery_resource);

	printk("OpenThread CoAP server started on /battery\n");
}

int main(void)
{
	printk("nRF54L15 DK Thread CoAP receiver started\n");

	k_sleep(K_SECONDS(2));

	add_ipv6_address();
	coap_init();

	while (1) {
		k_msleep(SLEEP_TIME_MS);
	}

	return 0;
}