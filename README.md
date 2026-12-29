# DGX Tower — 10-Inch 12U Airflow Case System

> **Fork licensing:** The independently authored extensions that the maintainer
> can license are offered under [MITNC-1.0 (MIT + NO CLAUDE)](LICENSE).
> This is not a blanket license over the original DGX Tower hardware or other
> third-party materials. Existing MIT rights remain intact. See [license scope](LICENSE)
> before reuse. The original project description is preserved below.


**Precision 3D-printable, zero-support cooling architecture** for a **10-inch 12U DeskPi RackMate T2 (`DP-0048`)** housing **4× NVIDIA GB10** (*DGX Spark / ASUS Ascent GX10 / Dell Pro Max GB10 / Lenovo ThinkStation PGX / Acer Veriton GN100 / MSI EdgeXpert / HP ZGX Nano*) + **1× Minisforum MS-A2 Coordinator** + **1× backward TP-Link TL-SG108 2.5GbE Switch** + **1× Noctua NA-FC1 PWM Controller** + **10× ARCTIC P8 PWM PST Black (`80×80×25 mm`)** under **`750.1 W` continuous load**.

> **Website & Printable Plans:** **[dgxtower.com](https://dgxtower.com)**

### ▶ Watch the Launch Video (`1080p @ 24fps`)

https://github.com/JeremiahR/dgxtower/raw/main/media/videos/dgxtower_launch_1080p.mp4

> **[▶ Stream / Download 1080p Launch Video (`media/videos/dgxtower_launch_1080p.mp4`)](https://github.com/JeremiahR/dgxtower/raw/main/media/videos/dgxtower_launch_1080p.mp4)** &nbsp;|&nbsp; **[Full High-Bitrate Master (GitHub Release `v3.2`)](https://github.com/JeremiahR/dgxtower/releases/latest)** &nbsp;|&nbsp; **[3-Column 750W Thermal Saturation Demo (`media/videos/06_VIDEO_SATURATION_THERMAL_SOAK_1080p.mp4`)](https://github.com/JeremiahR/dgxtower/raw/main/media/videos/06_VIDEO_SATURATION_THERMAL_SOAK_1080p.mp4)**

<p align="center">
  <a href="https://dgxtower.com">
    <img src="media/posters/01_FEATURE_POSTER.jpg" alt="DGX Tower Feature Poster — Click to Watch on dgxtower.com" width="100%">
  </a>
</p>

---

## 1. Verified `750.1 W` Thermal Saturation Performance (`10× ARCTIC P8 @ 75% PWM`, `23.8 dBA`)

Real 3D finite-volume Conjugate Heat Transfer (CHT) soak to full thermal saturation (`0 → 120 min`) with closed-loop `85.0°C` NVIDIA GB10 thermal governor modeling and 3D Euler-Bernoulli cantilever FEA:

| Configuration | Saturated Top GB10 Die | Sustained Speed | MS-A2 CPU / NVMe | Noise (`10× P8`) |
| :--- | :---: | :---: | :---: | :---: |
| **1. No Fans (Bare Shelves)** | `85.0°C` *(hits limit @ 24m)* | **`70.2%`** *(-29.8% throttled)* | `77.0°C` / `72.0°C` | Passive |
| **2. Fans Without Shrouds (Open Trays)** | `85.0°C` *(hits limit @ 52m)* | **`86.4%`** *(-13.6% throttled)* | `76.2°C` / `70.0°C` | `24.1 dBA` |
| **3. DGX Tower Sealed Airflow Cases** | **`61.6°C`** *(`23.4°C` headroom)* | **`100.0%`** *(0% throttle)* | **`57.5°C` / `47.5°C`** | **`23.8 dBA`** |

<p align="center">
  <img src="media/posters/02_CLUSTER_SAFETY_AND_THERMALS.jpg" alt="Cluster Safety and Thermal Saturation" width="100%">
</p>

### Key Airflow & Structural Innovations
- **Stepped Left/Right Internal Ridges + Trough-Aligned Diamond Vortex Mixers (`-0.9°C`):** Stiffen the cantilevered shell (`0.005 mm` 1G sag, `140×` 5G safety margin), universally center all 7 GB10 partner models (`150–151 mm` W, `50.5–54.5 mm` H incl. feet), maintain a `10.5–12.3 mm` unobstructed underside airflow plenum, and shed longitudinal micro-vortices onto the hottest center skin — all **100% zero-support FDM**.
- **Aerodynamic Closed-Back C-Gate Rear LockBar (`+0.03°C`):** Snaps onto the rear lip to lock each machine and seal the symmetric top-to-bottom cable chases into **captive 4-sided tunnels** (pull straight off to free any cable), while its open chamfered exhaust aperture preserves clean rear airflow at just **`+0.03°C`** thermal impact.
- **75.2%-Open Linear-Slot Front Guard (`+0.18 dBA`):** Braun-inspired parallel horizontal louvers (`7.2 mm` pitch, `5.6 mm` gap, `5.6 mm` acoustic blade standoff) — **`48/48 (100%)` IEC `12.5 mm` finger-safe**.
- **Tool-Free 1U Clip-In Mounts:** Both the backward U3 2.5GbE switch and the U12 Noctua NA-FC1 controller snap in tool-free behind blind-embossed minimalist front plates.

<p align="center">
  <img src="media/posters/04_STRENGTH_AND_HEAT_TEST.jpg" alt="Cantilever Strength and Heat Flow Cutaways" width="100%">
</p>

---

## 2. Optional Rev 3.2 `40 PPI` Dust Filter Retrofit (Zero Shroud Changes!)

| Behind-the-Fan 40 PPI Retrofit *(Quieter, Stealth)* | Front Slide-Out Cassette *(2-Second Tool-Free Wash)* |
| :---: | :---: |
| <img src="media/renders/25_optional_behindfan_40ppi_dust_filter_retrofit.jpg" alt="Behind-the-Fan 40 PPI Dust Filter Retrofit" width="100%"> | <img src="media/renders/26_optional_front_cassette_40ppi_dust_filter.jpg" alt="Front Slide-Out 40 PPI Dust Filter Cassette" width="100%"> |

Want dust protection without reprinting your GB10 or MS-A2 shroud bodies? Swap **only the front plate** to add cut-to-fit washable **`40 PPI` open-cell reticulated polyurethane foam** (`24.5 × 12 × 0.37 in / 9.4 mm` commodity sheet — 1 ~$23 sheet yields **21+ pads / 2+ full 12U racks**).

Verified via coupled ARCTIC P8 P–Q curve + Darcy-Forchheimer porous-media & CUDA 3D CHT simulation (`0.0000 mm³` collision across all 5 bays, including MS-A2's internal plenum splitter):

| Configuration (`75% PWM` unless noted) | Airflow (`CFM`) | Pressure Drop | Top GB10 Die | Impact vs Bare | Noise | Dust Capture |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| **Baseline (No Filter)** | `30.3 CFM` | `0.0 Pa` | **`61.6°C`** | `—` | `23.8 dBA` | `0%` |
| **Winner: Behind-the-Fan `40 PPI × 9.4 mm` (Clean)** | `22.0 CFM` | `5.0 Pa` | **`66.6°C`** | `+5.0°C` *(18.4°C headroom)* | **`23.5 dBA`** *(-0.3 dBA!)* | **`94.5%`** |
| **Behind-the-Fan `40 PPI × 9.4 mm` (50% Dust / 6 mo)** | `18.8 CFM` | `6.5 Pa` | **`69.5°C`** | `+7.9°C` *(15.5°C headroom)* | **`23.6 dBA`** *(-0.15 dBA)* | **`97.2%`** |
| **Behind-the-Fan `40 PPI × 9.4 mm` (`82% PWM`)** | `24.2 CFM` | `5.8 Pa` | **`65.0°C`** | `+3.4°C` *(20.0°C headroom)* | `24.6 dBA` *(+0.85 dBA)* | **`94.5%`** |
| **Behind-the-Fan `40 PPI × 5.0 mm` (Slim Foam)** | `25.0 CFM` | `3.3 Pa` | **`64.5°C`** | `+2.9°C` *(20.5°C headroom)* | **`23.6 dBA`** *(-0.25 dBA)* | **`89.0%`** |
| **Alt: Front Slide-Out Cassette `40 PPI × 9.4 mm`** | `22.0 CFM` | `5.0 Pa` | **`66.8°C`** | `+5.2°C` *(18.2°C headroom)* | `24.5 dBA` *(+0.70 dBA)* | **`95.0%`** |

- **Why Behind-the-Fan Wins:** Shifting the ARCTIC P8 fans `10 mm` forward inside the drop-in front collar opens a sealed `10 mm` filter chamber directly behind the fans inside the unmodified shroud pocket — fan blades breathe clean laminar air and the rear foam acts as an acoustic swirl-muffler (**`-0.3 dBA` quieter than bare!**) while staying invisible behind the linear-slot front plate.
- **Alt Front Slide-Out Cassette (`OPTIONAL_Front_Plate_FrontCassette_Filter_x5.stl`):** Included as well for builders who prefer 2-second tool-free side-pull washing without unbolting the 6-screw front plate.

---

## 3. Printable STL Inventory (`stls/`) — 100% Zero-Support FDM

Print in **matte-black / dark charcoal ASA** (`Tg = 100°C`, recommended) or **PETG-CF** (`0.20 mm` layers, `3` walls, `15–20%` gyroid infill, **0 supports**). Fits any `220 mm+` build plate.

| STL File | Qty | Role |
| :--- | :---: | :--- |
| [`stls/GB10_Airflow_Case_Body_x4.stl`](stls/GB10_Airflow_Case_Body_x4.stl) | `×4` | Universal 7-model GB10 shroud body (stepped ridges, 45° chevrons, diamond mixers, symmetric rear chases) |
| [`stls/GB10_Airflow_Case_Rear_LockBar_x4.stl`](stls/GB10_Airflow_Case_Rear_LockBar_x4.stl) | `×4` | Aerodynamic closed-back C-gate rear lockbar (`+0.03°C`, captive 4-sided cable tunnels) |
| [`stls/MSA2_Airflow_Case_Body_x1.stl`](stls/MSA2_Airflow_Case_Body_x1.stl) | `×1` | Minisforum MS-A2 dual-plenum shroud body (symmetric top/bottom chases; mounts U1–2 or U10–11) |
| [`stls/MSA2_Airflow_Case_Rear_LockBar_x1.stl`](stls/MSA2_Airflow_Case_Rear_LockBar_x1.stl) | `×1` | MS-A2 closed-back C-gate rear lockbar (`+0.16°C`) |
| [`stls/SHARED_Front_Fan_LockPlate_LinearSlots_x5.stl`](stls/SHARED_Front_Fan_LockPlate_LinearSlots_x5.stl) | `×5` | Standard 6-bolt front fan plate (`75.2%` open Braun linear slots, 100% IEC finger-safe) |
| [`stls/ROUTER_TL-SG108_1U_RackMount_x1.stl`](stls/ROUTER_TL-SG108_1U_RackMount_x1.stl) | `×1` | Tool-free 1U backward mount for TP-Link TL-SG108 switch (U3) |
| [`stls/FAN_CONTROLLER_Noctua_NA-FC1_1U_RackMount_x1.stl`](stls/FAN_CONTROLLER_Noctua_NA-FC1_1U_RackMount_x1.stl) | `×1` | Tool-free 1U crown mount for Noctua NA-FC1 controller (U12) |
| [`stls/OPTIONAL_SHARED_Rear_Rail_Bracket_Left.stl`](stls/OPTIONAL_SHARED_Rear_Rail_Bracket_Left.stl) | *Opt* | Optional rear T2 rail support bracket — Left (for mobile / 4-post builds) |
| [`stls/OPTIONAL_SHARED_Rear_Rail_Bracket_Right.stl`](stls/OPTIONAL_SHARED_Rear_Rail_Bracket_Right.stl) | *Opt* | Optional rear T2 rail support bracket — Right (for mobile / 4-post builds) |
| [`stls/OPTIONAL_Front_Plate_BehindFan_Filter_x5.stl`](stls/OPTIONAL_Front_Plate_BehindFan_Filter_x5.stl) | *Opt* | **Rev 3.2 Winner:** Drop-in behind-the-fan 40 PPI dust-filter front collar (zero shroud changes!) |
| [`stls/OPTIONAL_BehindFan_40PPI_Foam_Cage_x10.stl`](stls/OPTIONAL_BehindFan_40PPI_Foam_Cage_x10.stl) | *Opt* | Companion snap-in rear foam retention cage (`×2` per bay, holds `75×75×9.4 mm` cut-to-fit pad) |
| [`stls/OPTIONAL_Front_Plate_FrontCassette_Filter_x5.stl`](stls/OPTIONAL_Front_Plate_FrontCassette_Filter_x5.stl) | *Opt* | Alternate front-of-fan 2-second tool-free slide-out foam cassette plate (zero shroud changes!) |

---

## 4. Hardware BOM & Engineering Audits
- **Complete DIY Parts List (Everything Except the 4× GB10s):** [`docs/PARTS_LIST_BOM.md`](docs/PARTS_LIST_BOM.md)
- **CUDA 3D CHT & 7-Model Parts Integration Audit:** [`docs/CUDA_THERMAL_AND_INTEGRATION_AUDIT.json`](docs/CUDA_THERMAL_AND_INTEGRATION_AUDIT.json)
- **Rev 3.2 40 PPI Dust Filter Physics & Collision Audit:** [`docs/REV32_DUST_FILTER_AUDIT.json`](docs/REV32_DUST_FILTER_AUDIT.json)
- **Braun Minimalist Monolith & IEC Finger-Safe Audit:** [`docs/BRAUN_MINIMALIST_MONOLITH_AUDIT.json`](docs/BRAUN_MINIMALIST_MONOLITH_AUDIT.json)

---

## 5. Gallery

| Front 12U Monolith | Rear Architecture & Closed QSFP Ring |
| :---: | :---: |
| <img src="media/renders/16_12u_cluster_minimalist_clear_acrylic_front_34.jpg" width="100%"> | <img src="media/renders/23_12u_cluster_all_cabled_architecture.jpg" width="100%"> |

| Volumetric 12U Airflow | Top-Down GB10 Clamshell & Bottom Plenum |
| :---: | :---: |
| <img src="media/renders/12_12u_cluster_8h_volumetric_airflow_side.jpg" width="100%"> | <img src="media/renders/22_internal_cross_section_heatflow_top_iso.jpg" width="100%"> |

---

*© DGX Tower — Printable 3D Plans & Engineering Documentation.*
