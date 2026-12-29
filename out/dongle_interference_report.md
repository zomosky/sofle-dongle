# Sofle-Dongle v1 Mini Macintosh 128K Real-Hardware Interference & Clearance Report

- **Result**: **PASS** (95/95 passed, `failed=0`)

| Check Pair | Verification | Overlap Tris | Min Clearance (mm) | Status |
| :--- | :--- | :---: | :---: | :---: |
| `mac_front <-> mac_back` | Front shell <-> Rear shell 50/50 seam, forward MH1/MH2 sleeves, MH3/MH4 & alignment tongues | 0 | 0.040 | **PASS** |
| `mac_front <-> ref_standoffs` | Front shell Φ3.25mm teardrop blind sockets clear 2x M2x12xΦ3.0mm brass standoffs | 0 | 0.124 | **PASS** |
| `mac_back <-> ref_standoffs` | Rear shell upper MH3/MH4 clamping faces clear 2x M2x12xΦ3.0mm brass standoffs | 0 | 0.040 | **PASS** |
| `ref_pcb <-> ref_standoffs` | Carrier PCB top edge clears 2x upper M2x12xΦ3.0mm brass standoffs | 0 | 0.958 | **PASS** |
| `ref_oled_pcb <-> ref_standoffs` | 2.0in LCD PCB clears 2x upper M2x12xΦ3.0mm brass standoffs | 0 | 2.285 | **PASS** |
| `mac_front <-> ref_oled_pcb` | Front shell & upper M2 bosses clear 62.0x37.1mm GMT020-02-8P PCB + J_LCD front/rear pins | 0 | 0.500 | **PASS** |
| `mac_back <-> ref_oled_pcb` | Rear shell clears J_LCD 2.5mm rear solder tails behind Carrier PCB | 0 | 3.590 | **PASS** |
| `mac_front <-> ref_oled_glass` | Front shell clears 51.2x35.7mm 2.0in IPS LCD glass & metal frame | 0 | 0.150 | **PASS** |
| `mac_front <-> ref_oled_acrylic` | Front CRT pocket clears 44x34x1.5mm (R2) acrylic lens | 0 | 0.050 | **PASS** |
| `ref_oled_acrylic <-> ref_oled_glass` | Acrylic lens <-> 2.0in IPS glass air gap | 0 | 0.300 | **PASS** |
| `ref_oled_pcb <-> ref_u1_headers` | 2.0in LCD rear SMD <-> ProMicro front 24P trimmed solder pin tails (1.2mm) | 0 | 0.112 | **PASS** |
| `ref_oled_pcb <-> ref_pcb` | 2.0in LCD PCB + 8P header + rear SMD/tails <-> Carrier PCB | 0 | 0.050 | **PASS** |
| `ref_oled_pcb <-> ref_sw1_choc` | 35.7mm 2.0in LCD PCB <-> SW1 Choc V1 switch | 0 | 2.236 | **PASS** |
| `ref_oled_pcb <-> ref_sw2` | 35.7mm 2.0in LCD PCB <-> SW2 C26638 switch | 0 | 5.012 | **PASS** |
| `ref_oled_pcb <-> ref_sw3` | 35.7mm 2.0in LCD PCB <-> SW3 C26638 switch | 0 | 5.012 | **PASS** |
| `mac_back <-> ref_u1_promicro_pcb` | Rear shell clears ProMicro PCB + nRF52840 IC | 0 | 5.938 | **PASS** |
| `mac_back <-> ref_u1_headers` | Rear shell clears 2.54mm headers + real rear pin tails (pcb_back_y+6.2mm) | 0 | 7.461 | **PASS** |
| `mac_front <-> ref_u1_usbc` | Front shell 50/50 USB-C U-notch clears mid-mount metal USB-C receptacle | 0 | 7.433 | **PASS** |
| `mac_back <-> ref_u1_usbc` | Rear shell 50/50 USB-C U-notch clears mid-mount metal USB-C receptacle | 0 | 6.665 | **PASS** |
| `mac_back <-> ref_usbc_plug_inserted` | Rear shell 50/50 USB-C U-notch clears chunky 7.0x12.2mm inserted USB-C plug boot | 0 | 1.000 | **PASS** |
| `mac_front <-> ref_usbc_plug_inserted` | Front shell 50/50 USB-C U-notch clears chunky 7.0x12.2mm inserted USB-C plug boot | 0 | 1.166 | **PASS** |
| `ref_u1_promicro_pcb <-> ref_sw1_choc` | ProMicro <-> SW1 Choc rear hot-swap socket | 0 | 10.750 | **PASS** |
| `ref_u1_headers <-> ref_pcb` | ProMicro headers & solder tails clear carrier PCB body | 0 | 0.030 | **PASS** |
| `mac_back <-> mac_battery_shield` | Rear shell slide-in grooves & upper M2 tubes clear 1.2mm anti-puncture shield | 0 | 0.150 | **PASS** |
| `ref_u1_headers <-> mac_battery_shield` | 24 rear ProMicro pin tails (pcb_back_y+6.2mm) <-> anti-puncture shield | 0 | 1.400 | **PASS** |
| `ref_u1_usbc <-> mac_battery_shield` | ProMicro mid-mount USB-C metal shell <-> anti-puncture shield | 0 | 1.800 | **PASS** |
| `ref_u1_promicro_pcb <-> mac_battery_shield` | ProMicro nRF52840 <-> anti-puncture shield | 0 | 2.560 | **PASS** |
| `ref_u2_w25q128 <-> mac_battery_shield` | W25Q128JVSIQ 16MB SOIC-8 Flash <-> anti-puncture shield | 0 | 5.630 | **PASS** |
| `ref_u2_w25q128 <-> ref_u1_promicro_pcb` | W25Q128JVSIQ 16MB Flash <-> ProMicro nRF52840 PCB | 0 | 1.888 | **PASS** |
| `ref_usbc_plug_inserted <-> mac_battery_shield` | Inserted USB-C plug <-> anti-puncture shield | 0 | 1.900 | **PASS** |
| `mac_battery_shield <-> ref_battery_603450_cell` | Anti-puncture shield smooth face <-> vertical 704050 battery cell | 0 | 0.300 | **PASS** |
| `mac_battery_shield <-> ref_battery_pcm_cable` | Anti-puncture shield upper-right notch <-> PCM & JST lead | 0 | 0.800 | **PASS** |
| `ref_u1_usbc <-> ref_battery_603450_cell` | ProMicro USB-C <-> vertical 704050 battery cell (incl. shield barrier) | 0 | 3.300 | **PASS** |
| `ref_u1_promicro_pcb <-> ref_battery_603450_cell` | ProMicro nRF52840 <-> vertical 704050 battery cell | 0 | 4.060 | **PASS** |
| `ref_u1_promicro_pcb <-> ref_battery_pcm_cable` | ProMicro <-> top PCM & routed JST cable | 0 | 5.935 | **PASS** |
| `mac_back <-> ref_battery_603450_cell` | Rear shell & 4x M2 tunnels clear vertical 704050 battery (40x50x7.4mm, 1800mAh) | 0 | 0.375 | **PASS** |
| `mac_back <-> ref_battery_pcm_cable` | Rear CRT shell, upper M2 tubes & top handle clear 3mm PCM + CN1 wire | 0 | 1.273 | **PASS** |
| `ref_sw1_choc <-> ref_battery_603450_cell` | SW1 Choc hot-swap <-> vertical 704050 LiPo | 0 | 7.250 | **PASS** |
| `mac_front <-> ref_pcb` | Front shell monolithic PCB pocket & bottom M2 bosses clear 54x56mm vertical PCB | 0 | 0.100 | **PASS** |
| `mac_back <-> ref_pcb` | Rear shell forward MH1/MH2 clamping sleeves & upper MH3/MH4 tunnels clear 54x56mm PCB | 0 | 0.100 | **PASS** |
| `mac_back <-> ref_sw1_choc` | Rear shell & M2 bosses clear SW1 bottom hot-swap | 0 | 2.634 | **PASS** |
| `mac_front <-> ref_sw1_choc` | Front chin clears real 5.0mm Kailh Choc V1 switch | 0 | 0.427 | **PASS** |
| `mac_front <-> mac_floppy_cap` | Front floppy slot clears Choc floppy keycap | 0 | 0.151 | **PASS** |
| `mac_front <-> mac_k2` | Front integral guide block clears guided pill K2 at rest | 0 | 0.180 | **PASS** |
| `mac_front <-> mac_k3` | Front integral guide block clears guided pill K3 at rest | 0 | 0.180 | **PASS** |
| `mac_front <-> mac_k4` | Front integral guide block clears guided pill K4 at rest | 0 | 0.180 | **PASS** |
| `mac_k2 <-> ref_sw2` | K2 wide flat anvil <-> C26638 2.0mm switch at rest | 0 | 0.300 | **PASS** |
| `mac_k3 <-> ref_sw3` | K3 wide flat anvil <-> C26638 2.0mm switch at rest | 0 | 0.300 | **PASS** |
| `mac_k4 <-> ref_sw4` | K4 wide flat anvil <-> C26638 2.0mm switch at rest | 0 | 0.300 | **PASS** |
| `mac_back <-> ref_magnets` | Plinth magnet pockets clear Φ6x2mm magnets | 0 | 0.050 | **PASS** |
| `mac_back <-> ref_rear_magnets` | Rear side-column blind pockets clear 4x Φ6x2mm magnets | 0 | 0.050 | **PASS** |
| `ref_battery_603450_cell <-> ref_rear_magnets` | Vertical 704050 battery clears 4x rear magnets & bosses | 0 | 1.879 | **PASS** |
| `ref_battery_pcm_cable <-> ref_rear_magnets` | Top PCM & JST cable clear 4x rear magnets | 0 | 4.562 | **PASS** |
| `mac_battery_shield <-> ref_rear_magnets` | Anti-puncture shield clears 4x rear magnets | 0 | 8.455 | **PASS** |
| `mac_back <-> mac_mag_wedge` | Dual-angle magnetic wedge mates flush on rear CRT plane | 0 | 0.050 | **PASS** |
| `mac_front <-> mac_mag_wedge` | Dual-angle magnetic wedge clears front shell | 0 | 14.215 | **PASS** |
| `mac_front <-> ref_sw_pwr` | Front shell clears ALPS SSSS811101 power switch body | 0 | 1.449 | **PASS** |
| `mac_back <-> ref_sw_pwr` | Rear shell right-flank relief clears ALPS power switch | 0 | 3.595 | **PASS** |
| `mac_front <-> ref_rsw1` | Front shell clears C136662 side-actuated reset switch | 0 | 1.701 | **PASS** |
| `mac_back <-> ref_rsw1` | Rear shell right-flank relief clears C136662 side-actuated reset switch | 0 | 2.933 | **PASS** |
| `ref_rsw1 <-> mac_reset_pin` | C136662 side reset plunger <-> keyed reset anvil at rest (must NOT pre-load) | 0 | 0.250 | **PASS** |
| `ref_sw_pwr <-> mac_power_slider` | ALPS power switch nub <-> tight drop-in slider fork at rest | 0 | 0.075 | **PASS** |
| `ref_sw_pwr <-> mac_power_slider_pushed` | ALPS power switch <-> thumb slider pushed -0.19mm inward (must bottom on PCB stop first!) | 0 | 0.075 | **PASS** |
| `ref_pcb <-> mac_power_slider` | Carrier PCB right edge <-> tight power slider fork & stops at rest | 0 | 0.150 | **PASS** |
| `ref_pcb <-> mac_power_slider_pushed` | Carrier PCB right edge <-> thumb slider pushed -0.19mm inward (just before -0.20mm hard stop) | 0 | 0.010 | **PASS** |
| `ref_pcb <-> mac_reset_pin_pressed` | Carrier PCB right edge <-> keyed reset collar & offset anvil at FULL -0.55mm press | 0 | 0.200 | **PASS** |
| `mac_front <-> ref_front_leds` | Front shell & button guide block clear all 9x SK6812MINI-E perimeter LEDs | 0 | 2.489 | **PASS** |
| `mac_back <-> ref_front_leds` | Rear shell & PCB locating rails clear all 9x SK6812MINI-E LEDs + Q_RGB AO3401A | 0 | 2.229 | **PASS** |
| `mac_battery_shield <-> ref_front_leds` | Anti-puncture battery shield clears all 9x SK6812MINI-E + Q_RGB | 0 | 6.430 | **PASS** |
| `ref_oled_pcb <-> ref_front_leds` | 2.0in LCD PCB & rear SMD clear all 9x SK6812MINI-E LEDs (LED1/2/7/8/9) | 0 | 2.630 | **PASS** |
| `ref_u1_promicro_pcb <-> ref_front_leds` | ProMicro nRF52840 clears all 9x SK6812MINI-E + Q_RGB | 0 | 2.183 | **PASS** |
| `ref_u1_headers <-> ref_front_leds` | ProMicro 24P headers & trimmed front pin tails clear all 9x SK6812MINI-E + Q_RGB | 0 | 1.810 | **PASS** |
| `ref_sw1_choc <-> ref_front_leds` | SW1 Choc V1 switch & rear socket clear LED3/LED4 chin LEDs | 0 | 1.900 | **PASS** |
| `ref_sw_pwr <-> ref_front_leds` | ALPS SW_PWR clears LED2/LED3 right-flank LEDs | 0 | 3.200 | **PASS** |
| `mac_floppy_cap_pressed <-> ref_front_leds` | SW1 floppy keycap at FULL +2.8mm travel clears 9x SK6812MINI-E | 0 | 6.834 | **PASS** |
| `mac_k2_pressed <-> ref_front_leds` | K2 guided pill button at pressed travel clears chin LEDs | 0 | 5.856 | **PASS** |
| `mac_k3_pressed <-> ref_front_leds` | K3 guided pill button at pressed travel clears chin LEDs | 0 | 4.498 | **PASS** |
| `mac_k4_pressed <-> ref_front_leds` | K4 guided pill button at pressed travel clears chin LEDs | 0 | 4.586 | **PASS** |
| `ref_u1_promicro_pcb <-> ref_j_exp` | ProMicro nRF52840 clears relocated internal J_EXP header | 0 | 1.000 | **PASS** |
| `mac_front <-> mac_power_slider` | Front shell unbroken scallop, slot & tight 3.88mm raceway clear power slider at rest | 0 | 0.100 | **PASS** |
| `mac_back <-> mac_power_slider` | Rear shell clears monolithic mac_front power slider at rest | 0 | 1.984 | **PASS** |
| `mac_front <-> mac_power_slider_up` | Power slider full +0.75mm UP travel clears unbroken mac_front slot & raceway | 0 | 0.100 | **PASS** |
| `mac_back <-> mac_power_slider_up` | Power slider full +0.75mm UP travel clears rear shell | 0 | 1.984 | **PASS** |
| `mac_front <-> mac_power_slider_dn` | Power slider full -0.75mm DOWN travel clears unbroken mac_front slot & raceway | 0 | 0.100 | **PASS** |
| `mac_back <-> mac_power_slider_dn` | Power slider full -0.75mm DOWN travel clears rear shell | 0 | 1.984 | **PASS** |
| `mac_front <-> mac_reset_pin` | Front shell unbroken crater, keyed bore & 45-deg seat clear keyed reset button at rest | 0 | 0.180 | **PASS** |
| `mac_back <-> mac_reset_pin` | Rear shell clears monolithic mac_front keyed reset button at rest | 0 | 1.863 | **PASS** |
| `mac_front <-> mac_reset_pin_pressed` | Front shell unbroken crater & keyed bore clear keyed reset button at FULL -0.55mm press | 0 | 0.180 | **PASS** |
| `mac_back <-> mac_reset_pin_pressed` | Rear shell clears keyed reset button at FULL -0.55mm press | 0 | 2.100 | **PASS** |
| `mac_back <-> ref_j_exp` | Sealed rear shell clears internal 8P J_EXP header | 0 | 14.897 | **PASS** |
| `mac_battery_shield <-> ref_j_exp` | Anti-puncture shield clears internal 8P J_EXP header | 0 | 5.080 | **PASS** |
| `mac_front <-> mac_floppy_cap_pressed` | Choc floppy keycap at FULL +2.8mm bottom-out clears front shell | 0 | 0.151 | **PASS** |
| `mac_front <-> mac_k2_pressed` | Deep-guided pill K2 at +0.30mm pressed travel clears front guide block | 0 | 0.180 | **PASS** |
| `mac_front <-> mac_k3_pressed` | Deep-guided pill K3 at +0.30mm pressed travel clears front guide block | 0 | 0.180 | **PASS** |
| `mac_front <-> mac_k4_pressed` | Deep-guided pill K4 at +0.30mm pressed travel clears front guide block | 0 | 0.180 | **PASS** |
