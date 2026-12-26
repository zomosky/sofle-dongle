# Sofle-Dongle v1 Mini Macintosh 128K Real-Hardware Interference & Clearance Report

- **Result**: **PASS** (90/90 passed, `failed=0`)

| Check Pair | Verification | Overlap Tris | Min Clearance (mm) | Status |
| :--- | :--- | :---: | :---: | :---: |
| `mac_front <-> mac_back` | Front shell <-> Rear shell seam & extended M2 PCB clamping bosses | 0 | 0.040 | **PASS** |
| `mac_front <-> ref_oled_pcb` | Front shell clears 62.0x37.1mm GMT020-02-8P PCB + J_LCD front/rear pins | 0 | 0.750 | **PASS** |
| `mac_back <-> ref_oled_pcb` | Rear shell clears J_LCD 2.5mm rear solder tails behind Carrier PCB | 0 | 3.100 | **PASS** |
| `mac_front <-> ref_oled_glass` | Front shell clears 51.2x35.7mm 2.0in IPS LCD glass & metal frame | 0 | 0.150 | **PASS** |
| `mac_front <-> ref_oled_acrylic` | Front CRT pocket clears 44x34x1.5mm (R2) acrylic lens | 0 | 0.050 | **PASS** |
| `ref_oled_acrylic <-> ref_oled_glass` | Acrylic lens <-> 2.0in IPS glass air gap | 0 | 0.300 | **PASS** |
| `ref_oled_pcb <-> ref_u1_headers` | 2.0in LCD rear SMD <-> ProMicro front 24P solder pin tails (2.2mm) | 0 | 0.802 | **PASS** |
| `ref_oled_pcb <-> ref_pcb` | 2.0in LCD PCB + 8P header + rear SMD/tails <-> Carrier PCB | 0 | 0.050 | **PASS** |
| `ref_oled_pcb <-> ref_sw1_choc` | 35.7mm 2.0in LCD PCB <-> SW1 Choc V1 switch | 0 | 2.191 | **PASS** |
| `ref_oled_pcb <-> ref_sw2` | 35.7mm 2.0in LCD PCB <-> SW2 C26638 switch | 0 | 5.694 | **PASS** |
| `ref_oled_pcb <-> ref_sw3` | 35.7mm 2.0in LCD PCB <-> SW3 C26638 switch | 0 | 5.694 | **PASS** |
| `mac_back <-> ref_u1_promicro_pcb` | Rear shell clears ProMicro PCB + nRF52840 IC | 0 | 8.649 | **PASS** |
| `mac_back <-> ref_u1_headers` | Rear shell clears extended headers + 3.8mm rear pin tails | 0 | 9.262 | **PASS** |
| `mac_back <-> ref_u1_usbc` | Rear shell USB-C bay clears metal USB-C receptacle | 0 | 8.062 | **PASS** |
| `mac_back <-> ref_usbc_plug_inserted` | Rear shell left bay clears inserted USB-C plug boot | 0 | 1.300 | **PASS** |
| `mac_front <-> ref_usbc_plug_inserted` | Front shell clears inserted USB-C plug boot | 0 | 7.928 | **PASS** |
| `ref_u1_promicro_pcb <-> ref_sw1_choc` | ProMicro <-> SW1 Choc rear hot-swap socket | 0 | 11.159 | **PASS** |
| `ref_u1_headers <-> ref_pcb` | ProMicro headers & solder tails clear carrier PCB body | 0 | 0.030 | **PASS** |
| `mac_back <-> mac_battery_shield` | Rear shell slide-in grooves clear 1.2mm anti-puncture shield | 0 | 0.150 | **PASS** |
| `ref_u1_headers <-> mac_battery_shield` | 24 sharp untrimmed rear ProMicro pin tails (3.8mm) <-> anti-puncture shield | 0 | 2.200 | **PASS** |
| `ref_u1_usbc <-> mac_battery_shield` | ProMicro USB-C metal shell <-> anti-puncture shield | 0 | 2.800 | **PASS** |
| `ref_u1_promicro_pcb <-> mac_battery_shield` | ProMicro nRF52840 <-> anti-puncture shield | 0 | 5.100 | **PASS** |
| `ref_u2_w25q128 <-> mac_battery_shield` | W25Q128JVSIQ 16MB SOIC-8 Flash <-> anti-puncture shield | 0 | 9.130 | **PASS** |
| `ref_u2_w25q128 <-> ref_u1_promicro_pcb` | W25Q128JVSIQ 16MB Flash <-> ProMicro nRF52840 PCB | 0 | 2.362 | **PASS** |
| `ref_usbc_plug_inserted <-> mac_battery_shield` | Inserted USB-C plug <-> anti-puncture shield | 0 | 2.332 | **PASS** |
| `mac_battery_shield <-> ref_battery_603450_cell` | Anti-puncture shield smooth face <-> vertical battery cell | 0 | 0.300 | **PASS** |
| `mac_battery_shield <-> ref_battery_pcm_cable` | Anti-puncture shield upper-right notch <-> PCM & JST lead | 0 | 0.900 | **PASS** |
| `ref_u1_usbc <-> ref_battery_603450_cell` | ProMicro USB-C <-> vertical battery cell (incl. shield barrier) | 0 | 4.300 | **PASS** |
| `ref_u1_promicro_pcb <-> ref_battery_603450_cell` | ProMicro nRF52840 <-> vertical battery cell | 0 | 6.600 | **PASS** |
| `ref_u1_promicro_pcb <-> ref_battery_pcm_cable` | ProMicro <-> top PCM & routed JST cable | 0 | 6.113 | **PASS** |
| `mac_back <-> ref_battery_603450_cell` | Rear shell & M2 bosses clear vertical battery up to 804050 (40x50x8.2mm, 2000mAh) | 0 | 0.050 | **PASS** |
| `mac_back <-> ref_battery_pcm_cable` | Rear CRT shell & top handle clear 3mm PCM + CN1 wire | 0 | 1.574 | **PASS** |
| `ref_sw1_choc <-> ref_battery_603450_cell` | SW1 Choc hot-swap <-> vertical LiPo | 0 | 10.750 | **PASS** |
| `mac_front <-> ref_pcb` | Front shell clears 54x56mm vertical PCB | 0 | 0.100 | **PASS** |
| `mac_back <-> ref_pcb` | Rear shell & M2 bosses clear 54x56mm PCB (MH1/MH2) | 0 | 0.100 | **PASS** |
| `mac_back <-> ref_sw1_choc` | Rear shell & M2 bosses clear SW1 bottom hot-swap | 0 | 1.150 | **PASS** |
| `mac_front <-> ref_sw1_choc` | Front chin clears real 5.0mm Kailh Choc V1 switch | 0 | 0.427 | **PASS** |
| `mac_front <-> mac_floppy_cap` | Front floppy slot clears Choc floppy keycap | 0 | 0.151 | **PASS** |
| `mac_front <-> mac_k2` | Front chin clears mini pill K2 | 0 | 0.050 | **PASS** |
| `mac_front <-> mac_k3` | Front chin clears mini pill K3 | 0 | 0.050 | **PASS** |
| `mac_front <-> mac_k4` | Front chin clears mini pill K4 | 0 | 0.050 | **PASS** |
| `mac_k2 <-> ref_sw2` | K2 actuator stem <-> C26638 2.0mm switch | 0 | 0.350 | **PASS** |
| `mac_k3 <-> ref_sw3` | K3 actuator stem <-> C26638 2.0mm switch | 0 | 0.350 | **PASS** |
| `mac_k4 <-> ref_sw4` | K4 actuator stem <-> C26638 2.0mm switch | 0 | 0.350 | **PASS** |
| `mac_back <-> ref_magnets` | Plinth magnet pockets clear Φ6x2mm magnets | 0 | 0.050 | **PASS** |
| `mac_back <-> ref_rear_magnets` | Rear side-column blind pockets clear 4x Φ6x2mm magnets | 0 | 0.050 | **PASS** |
| `ref_battery_603450_cell <-> ref_rear_magnets` | Vertical battery clears 4x rear magnets & bosses | 0 | 1.966 | **PASS** |
| `ref_battery_pcm_cable <-> ref_rear_magnets` | Top PCM & JST cable clear 4x rear magnets | 0 | 4.864 | **PASS** |
| `mac_battery_shield <-> ref_rear_magnets` | Anti-puncture shield clears 4x rear magnets | 0 | 9.110 | **PASS** |
| `mac_back <-> mac_mag_wedge` | Dual-angle magnetic wedge mates flush on rear CRT plane | 0 | 0.050 | **PASS** |
| `mac_front <-> mac_mag_wedge` | Dual-angle magnetic wedge clears front shell | 0 | 22.695 | **PASS** |
| `mac_front <-> ref_sw_pwr` | Front shell clears ALPS SSSS811101 power switch body | 0 | 1.720 | **PASS** |
| `mac_back <-> ref_sw_pwr` | Rear shell right-flank relief clears ALPS power switch | 0 | 2.680 | **PASS** |
| `mac_front <-> ref_rsw1` | Front shell clears C136662 side-actuated reset switch | 0 | 2.490 | **PASS** |
| `mac_back <-> ref_rsw1` | Rear shell right-flank relief clears C136662 side-actuated reset switch | 0 | 3.163 | **PASS** |
| `ref_rsw1 <-> mac_reset_pin` | C136662 side reset plunger <-> finger reset button at rest (must NOT pre-load) | 0 | 0.250 | **PASS** |
| `ref_sw_pwr <-> mac_power_slider` | ALPS power switch nub <-> captive thumb slider fork at rest | 0 | 0.100 | **PASS** |
| `ref_sw_pwr <-> mac_power_slider_pushed` | ALPS power switch <-> thumb slider pushed -0.19mm inward (must bottom on shell first!) | 0 | 0.100 | **PASS** |
| `ref_pcb <-> mac_power_slider` | Carrier PCB right edge <-> captive power slider fork (must stay clear!) | 0 | 0.150 | **PASS** |
| `ref_pcb <-> mac_reset_pin_pressed` | Carrier PCB right edge <-> finger reset plunger at FULL -0.55mm press | 0 | 0.150 | **PASS** |
| `ref_pcb <-> mac_reset_pin_pressed_rot90` | Carrier PCB right edge <-> 90-deg rotated finger reset plunger at FULL -0.55mm press | 0 | 0.150 | **PASS** |
| `mac_front <-> ref_front_leds` | Front shell clears all 9x SK6812MINI-E perimeter LEDs (incl. TOP brow/flank bases) | 0 | 2.454 | **PASS** |
| `mac_back <-> ref_front_leds` | Rear shell clears all 9x SK6812MINI-E LEDs + Q_RGB AO3401A | 0 | 2.828 | **PASS** |
| `mac_battery_shield <-> ref_front_leds` | Anti-puncture battery shield clears all 9x SK6812MINI-E + Q_RGB | 0 | 9.930 | **PASS** |
| `ref_oled_pcb <-> ref_front_leds` | 2.0in LCD PCB & rear SMD clear all 9x SK6812MINI-E LEDs (LED1/2/7/8/9) | 0 | 4.330 | **PASS** |
| `ref_u1_promicro_pcb <-> ref_front_leds` | ProMicro nRF52840 clears all 9x SK6812MINI-E + Q_RGB | 0 | 2.884 | **PASS** |
| `ref_u1_headers <-> ref_front_leds` | ProMicro 24P headers & front pin tails clear all 9x SK6812MINI-E + Q_RGB | 0 | 1.810 | **PASS** |
| `ref_sw1_choc <-> ref_front_leds` | SW1 Choc V1 switch & rear socket clear LED3/LED4 chin LEDs | 0 | 1.900 | **PASS** |
| `ref_sw_pwr <-> ref_front_leds` | ALPS SW_PWR clears LED2/LED3 right-flank LEDs | 0 | 3.200 | **PASS** |
| `mac_floppy_cap_pressed <-> ref_front_leds` | SW1 floppy keycap at FULL +2.8mm travel clears 9x SK6812MINI-E | 0 | 6.834 | **PASS** |
| `mac_k2_pressed <-> ref_front_leds` | K2 pill button at pressed travel clears chin LEDs | 0 | 6.164 | **PASS** |
| `mac_k3_pressed <-> ref_front_leds` | K3 pill button at pressed travel clears chin LEDs | 0 | 4.875 | **PASS** |
| `mac_k4_pressed <-> ref_front_leds` | K4 pill button at pressed travel clears chin LEDs | 0 | 4.973 | **PASS** |
| `ref_u1_promicro_pcb <-> ref_j_exp` | ProMicro nRF52840 clears relocated internal J_EXP header | 0 | 1.400 | **PASS** |
| `mac_front <-> mac_power_slider` | Front shell thumb scallop & slot clear captive power slider at rest | 0 | 0.200 | **PASS** |
| `mac_back <-> mac_power_slider` | Rear shell thumb scallop & slot clear captive power slider at rest | 0 | 0.224 | **PASS** |
| `mac_front <-> mac_power_slider_up` | Power slider full +0.75mm UP travel clears front shell | 0 | 0.200 | **PASS** |
| `mac_back <-> mac_power_slider_up` | Power slider full +0.75mm UP travel clears rear shell | 0 | 0.200 | **PASS** |
| `mac_front <-> mac_power_slider_dn` | Power slider full -0.75mm DOWN travel clears front shell | 0 | 0.200 | **PASS** |
| `mac_back <-> mac_power_slider_dn` | Power slider full -0.75mm DOWN travel clears rear shell | 0 | 0.200 | **PASS** |
| `mac_front <-> mac_reset_pin` | Front shell crater & 45-deg seat clear finger reset button at rest | 0 | 0.280 | **PASS** |
| `mac_back <-> mac_reset_pin` | Rear shell crater & 45-deg seat clear finger reset button at rest | 0 | 0.280 | **PASS** |
| `mac_front <-> mac_reset_pin_pressed` | Front shell crater & bore clear finger reset button at FULL -0.55mm press | 0 | 0.299 | **PASS** |
| `mac_back <-> mac_reset_pin_pressed` | Rear shell crater & bore clear finger reset button at FULL -0.55mm press | 0 | 0.299 | **PASS** |
| `mac_back <-> ref_j_exp` | Sealed rear shell clears internal 8P J_EXP header | 0 | 14.800 | **PASS** |
| `mac_battery_shield <-> ref_j_exp` | Anti-puncture shield clears internal 8P J_EXP header | 0 | 8.580 | **PASS** |
| `mac_front <-> mac_floppy_cap_pressed` | Choc floppy keycap at FULL +2.8mm bottom-out clears front shell | 0 | 0.151 | **PASS** |
| `mac_front <-> mac_k2_pressed` | Mini pill K2 at +0.30mm pressed travel clears front shell | 0 | 0.225 | **PASS** |
| `mac_front <-> mac_k3_pressed` | Mini pill K3 at +0.30mm pressed travel clears front shell | 0 | 0.225 | **PASS** |
| `mac_front <-> mac_k4_pressed` | Mini pill K4 at +0.30mm pressed travel clears front shell | 0 | 0.225 | **PASS** |
