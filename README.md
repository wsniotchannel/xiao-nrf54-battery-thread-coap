# XIAO nRF54 Battery Monitoring with Thread and CoAP

This repository contains small Zephyr / nRF Connect SDK examples for battery monitoring on Seeed Studio XIAO nRF54 boards.

The examples compare two approaches:

* **XIAO nRF54L15**: battery voltage measurement via ADC
* **XIAO nRF54LM20A**: battery and power monitoring via the nPM1300 PMIC

In the Thread examples, the battery data is sent via CoAP to an nRF54L15 DK receiver.

## Hardware

The examples use:

* Seeed Studio XIAO nRF54L15
* Seeed Studio XIAO nRF54LM20A
* Nordic nRF54L15 DK
* LiPo battery
* USB cable / debugger

## Hardware Links

- Seeed Studio XIAO nRF54LM20A Sense:  
  https://www.seeedstudio.com/Seeed-Studio-XIAO-nRF54LM20A-Sense-p-6840.html

- Seeed Studio XIAO nRF54L15 Sense:  
  https://www.seeedstudio.com/XIAO-nRF54L15-Sense-p-6494.html

- Seeed Studio XIAO nRF54L15:  
  https://www.seeedstudio.com/XIAO-nRF54L15-p-6493.html

- Nordic nRF54L15 DK:  
  https://www.nordicsemi.com/Products/Development-hardware/nRF54L15-DK

## Software

Tested with:

* nRF Connect SDK v3.2.4
* Zephyr from NCS v3.2.4
* Windows 10 / 11
* VS Code with the nRF Connect extension

For the XIAO nRF54LM20A, the Seeed board definitions are required.

## Example Projects

### `xiao_l15_adc`

Local battery voltage measurement on the XIAO nRF54L15.

This example reads the battery measurement input via ADC7. The measured ADC voltage is approximately half of the battery voltage, so the firmware estimates the battery voltage by multiplying the measured value by 2.

Example output:

```text
L15 ADC: ADC=2018 mV | V=4.036 V | SOC~80%
```

### `xiao_lm20a_pmic`

Local nPM1300 PMIC battery monitoring on the XIAO nRF54LM20A.

This example reads battery and power information from the nPM1300 PMIC via Zephyr's sensor API.

Measured values include:

* battery voltage
* battery current
* temperature
* VBUS status
* charger status

Example output:

```text
LM20A PMIC: V=3.940 V | I=-8.758 mA | T=24.59 C | SOC~65% | VBUS=connected | Status=Idle [Not charging]
```

### `nrf54l15dk_thread_receiver`

Thread and CoAP receiver running on the nRF54L15 DK.

The DK becomes the Thread Leader and starts a CoAP server on:

```text
/battery
```

The server adds a fixed mesh-local address using the current mesh-local prefix and interface ID `::1`.

Example received payload:

```json
{"node":"xiao-lm20a","v":3.940,"i":-8.758,"t":24.59,"soc":65,"vbus":true,"status":"Idle"}
```

### `xiao_l15_adc_thread`

XIAO nRF54L15 battery ADC node with Thread and CoAP.

This example combines:

* ADC7 battery voltage measurement
* OpenThread
* CoAP client

It sends battery data to the DK receiver.

Example payload:

```json
{"node":"xiao-l15","mv":4036,"soc":80}
```

### `xiao_lm20a_pmic_thread`

XIAO nRF54LM20A nPM1300 battery node with Thread and CoAP.

This example combines:

* nPM1300 PMIC battery monitoring
* OpenThread
* CoAP client

It sends richer battery and power data to the DK receiver.

Example payload:

```json
{"node":"xiao-lm20a","v":3.940,"i":-8.758,"t":24.59,"soc":65,"vbus":true,"status":"Idle"}
```

## Thread Network Parameters

All Thread examples use the same network parameters:

```text
Network name:  WSN-00
Channel:       11
PAN ID:        0xfb00
Ext PAN ID:    fb:02:fb:02:fb:02:00:00
Network key:   00:11:22:33:44:55:66:77:88:99:aa:bb:cc:dd:ee:ff
```

These values are configured in `prj.conf`.

## Build Commands

### nRF54L15 DK receiver

```powershell
cd C:\nordic\xiao_bat\nrf54l15dk_thread_receiver
west build -p always -b nrf54l15dk/nrf54l15/cpuapp
west flash
```

### XIAO nRF54L15 ADC example

```powershell
cd C:\nordic\xiao_bat\xiao_l15_adc
west build -p always -b xiao_nrf54l15/nrf54l15/cpuapp
west flash
```

### XIAO nRF54L15 ADC + Thread example

```powershell
cd C:\nordic\xiao_bat\xiao_l15_adc_thread
west build -p always -b xiao_nrf54l15/nrf54l15/cpuapp
west flash
```

### XIAO nRF54LM20A PMIC example

```powershell
cd C:\nordic\xiao_bat\xiao_lm20a_pmic
west build -p always -b xiao_nrf54lm20a/nrf54lm20a/cpuapp -- -DBOARD_ROOT=C:/ncs/platform-seeedboards/zephyr
west flash
```

### XIAO nRF54LM20A PMIC + Thread example

```powershell
cd C:\nordic\xiao_bat\xiao_lm20a_pmic_thread
west build -p always -b xiao_nrf54lm20a/nrf54lm20a/cpuapp -- -DBOARD_ROOT=C:/ncs/platform-seeedboards/zephyr
west flash
```

## Notes

### Battery state of charge

The `SOC~` value in these examples is only a rough voltage-based estimate. It is not a real fuel-gauge state of charge.

### XIAO nRF54L15 battery-only startup

For battery-only deployment on the XIAO nRF54L15, the OpenThread shell should be disabled. A debug configuration with shell and console is useful while connected via USB, but a cleaner configuration is recommended for battery-only operation.

### XIAO nRF54LM20A nPM1300 charger configuration

The XIAO nRF54LM20A board devicetree configures the nPM1300 charger. In the tested setup, the resolved charger settings include:

```dts
current-microamp = <150000>;
term-microvolt = <4150000>;
charging-enable;
```

This means:

* charge current: 150 mA
* charge termination voltage: 4.15 V
* charging enabled by the board configuration

For a 500 mAh LiPo, 150 mA corresponds to about 0.3C.

## Disclaimer

These examples are intended for experimentation and demonstration. They are not optimized low-power Thread sensor nodes yet. The next step would be to investigate MTD / Sleepy End Device operation and longer send intervals.
