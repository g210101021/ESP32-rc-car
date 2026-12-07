# 3D-Printable Mechanical Parts (`cad/`)

All parts were modeled 1:1 against caliper measurements of the donor SUV toy chassis and sliced for **Bambu Lab P1P (0.4 mm nozzle, PLA)** with BrickLayers support.

## 1. Front Proportional Steering Assembly (v6 — `MG90S` Horizontal Mount)

Replaces the original bang-bang DC steering motor and sector gear with a zero-clash proportional steering mechanism (`±27°` servo / `±33.6°` wheel sweep, `+5.17 mm` ground clearance under outer kingpin lugs).

| File | Role | Recommended Print Orientation |
| :--- | :--- | :--- |
| `stl/PLA_Braket_Ust.stl` | Upper chassis mount & `MG90S` cradle (`Ø7.40 mm` chassis boss pockets, `Ø5.00 mm` upper kingpin bearings) | Upside down (Tree Auto support from build plate) |
| `stl/PLA_Alt_Kapak.stl` | Lower skid cover & sliding track (`6.40 mm` slider rail, `Ø5.00 mm` lower kingpin bearings) | Upright (clean top rail surface, Tree Auto from build plate) |
| `stl/PLA_Kizak.stl` | Steering slider bar with rounded capsule tie-rod slots (`4.50 × 6.25 mm`) and `3.40 mm` servo pin slot | Flat, support-free (5 walls, 100% infill) |
| `stl/PLA_Servo_Kolu.stl` | Custom `MG90S` horn (`R = 12.5 mm`, `Ø3.00 mm` drive pin, `Ø5.10 mm` spline hub) | Front flat face down, support-free (5 walls, 100% infill) |
| `3mf/rc_car_pla_bricklayers.3mf` | Ready-to-slice Bambu Studio project with all 4 v6 parts (~20.6 g PLA) | Pre-arranged |

## 2. 2-Tier Electronics Platform (Zero-Support)

| File | Role | Specs |
| :--- | :--- | :--- |
| `stl/PLA_Elektronik_Platform.stl` | Single-piece 2-tier electronics tray over the 2S 18650 battery bay | `67.0 × 85.0 × 26.0 mm`, 94× `3.5 × 3.5 mm` grid holes, 2 cable slots, ~19.7 g PLA, pre-flipped 180° for **0 supports** |
| `3mf/PLA_Elektronik_Platform_bricklayers.3mf` | Ready-to-slice Bambu Studio project | Pre-arranged |
